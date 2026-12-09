/* SPDX-License-Identifier: MIT
 *
 * Pico 2 で動く、PoCL の pico ドライバのファームウェア。
 * ホストから USB でコマンドを受け、SRAM を読み書きする。
 */
#include <string.h>

#include "hardware/clocks.h"
#include "hardware/structs/sysinfo.h"
#include "pico/bootrom.h"

#include "copy.h"
#include "exec.h"
#include "memmap.h"
#include "protocol.h"
#include "usb_dev.h"

/* リンカスクリプトが決める番地（SDK の section_end.incl ほか） */
extern char __logical_binary_start[], __end__[], __HeapLimit[];
extern char __StackBottom[], __StackTop[], __StackOneBottom[], __StackOneTop[];

static bool
in_range (uint32_t addr, uint32_t size, uint32_t start, uint32_t end)
{
  return addr >= start && addr <= end && size <= end - addr;
}

/* ホストが書き込んでよい領域：カーネルの機械語、ヒープ、ローカルメモリ */
static bool
writable (uint32_t addr, uint32_t size)
{
  return in_range (addr, size, POCL_PICO_CODE_START, POCL_PICO_HEAP_END)
         || in_range (addr, size, POCL_PICO_LOCAL0_START,
                      POCL_PICO_LOCAL1_START + POCL_PICO_LOCAL_SIZE);
}

/* ホストが読んでよい領域：SRAM の全体（ファームウェアとスタックを含む） */
static bool
readable (uint32_t addr, uint32_t size)
{
  return in_range (addr, size, SRAM_BASE, SRAM_END);
}

static void
fill_info (struct pocl_pico_info *info)
{
  memset (info, 0, sizeof (*info));
  info->magic = POCL_PICO_MAGIC;
  info->protocol_version = POCL_PICO_PROTOCOL_VERSION;
#if defined(__riscv)
  info->arch = 1;
#endif
  info->chip_rev = sysinfo_hw->chip_id >> SYSINFO_CHIP_ID_REVISION_LSB;
  info->clk_sys_hz = clock_get_hz (clk_sys);
  info->fw_start = (uint32_t)__logical_binary_start;
  info->fw_used_end = (uint32_t)__end__;
  info->fw_limit = (uint32_t)__HeapLimit;
  info->stack0_bottom = (uint32_t)__StackBottom;
  info->stack0_top = (uint32_t)__StackTop;
  info->stack1_bottom = (uint32_t)__StackOneBottom;
  info->stack1_top = (uint32_t)__StackOneTop;
  info->code_start = POCL_PICO_CODE_START;
  info->code_end = POCL_PICO_CODE_END;
  info->heap_start = POCL_PICO_HEAP_START;
  info->heap_end = POCL_PICO_HEAP_END;
  info->local0_start = POCL_PICO_LOCAL0_START;
  info->local1_start = POCL_PICO_LOCAL1_START;
  info->local_size = POCL_PICO_LOCAL_SIZE;
  info->kstack_size = POCL_PICO_KSTACK_SIZE;
}

static bool
send_status (const struct pocl_pico_cmd *cmd, uint32_t status, uint32_t result,
             uint32_t aux)
{
  struct pocl_pico_status_packet st = { cmd->token, status, result, aux };
  return usbd_bulk_write (&st, sizeof (st));
}

/* データの段を必ず transfer_length バイトで終えてから、状態を返す。
 * 誤りのときも、ホストとの送受信の順番がずれないように、データを捨てるか 0 を送る */
static void
handle (const struct pocl_pico_cmd *cmd)
{
  uint32_t len = cmd->transfer_length;
  bool in = cmd->cmd_id & 0x80;
  uint32_t status = POCL_PICO_OK, result = 0, aux = 0;
  bool exec = false, copy = false;
  const void *src = NULL; /* IN のデータ */
  void *dst = NULL;       /* OUT のデータの書き込み先 */
  struct pocl_pico_info info;

  if (cmd->magic != POCL_PICO_MAGIC)
    {
      /* transfer_length も信用できないので、データの段を省いて誤りを返す */
      send_status (cmd, POCL_PICO_ERR_MAGIC, 0, 0);
      return;
    }

  switch (cmd->cmd_id)
    {
    case POCL_PICO_CMD_READ:
      if (cmd->args[1] != len)
        status = POCL_PICO_ERR_LENGTH;
      else if (!readable (cmd->args[0], len))
        status = POCL_PICO_ERR_ADDRESS;
      else
        src = (const void *)cmd->args[0];
      break;
    case POCL_PICO_CMD_WRITE:
      if (cmd->args[1] != len)
        status = POCL_PICO_ERR_LENGTH;
      else if (!writable (cmd->args[0], len))
        status = POCL_PICO_ERR_ADDRESS;
      else
        dst = (void *)cmd->args[0];
      break;
    case POCL_PICO_CMD_GET_INFO:
      if (len != sizeof (info))
        status = POCL_PICO_ERR_LENGTH;
      else
        {
          fill_info (&info);
          src = &info;
        }
      break;
    case POCL_PICO_CMD_REBOOT:
      if (len)
        status = POCL_PICO_ERR_LENGTH;
      break;
    case POCL_PICO_CMD_EXEC: /* args: 関数の番地、コア（0 か 1）、引数 2 つ */
      if (len)
        status = POCL_PICO_ERR_LENGTH;
      else if (!in_range (cmd->args[0], 2, POCL_PICO_CODE_START, POCL_PICO_CODE_END))
        status = POCL_PICO_ERR_ADDRESS;
      else if (cmd->args[1] > 1)
        status = POCL_PICO_ERR_COMMAND;
      else
        exec = true;
      break;
    case POCL_PICO_CMD_COPY: /* args: 書き込み先、読み出し元、大きさ、方法 */
      if (len)
        status = POCL_PICO_ERR_LENGTH;
      else if (!writable (cmd->args[0], cmd->args[2]) || !readable (cmd->args[1], cmd->args[2]))
        status = POCL_PICO_ERR_ADDRESS;
      else if (cmd->args[3] > POCL_PICO_COPY_DMA)
        status = POCL_PICO_ERR_COMMAND;
      else
        copy = true;
      break;
    default:
      status = POCL_PICO_ERR_COMMAND;
      break;
    }

  if (len)
    {
      bool ok = in ? usbd_bulk_write (src, len) : usbd_bulk_read (dst, len);
      if (!ok)
        return; /* ホストが接続をやり直した */
    }
  if (exec)
    {
      struct exec_result r
          = cmd->args[1] ? exec_on_core1 (cmd->args[0], cmd->args[2], cmd->args[3])
                         : exec_here (cmd->args[0], cmd->args[2], cmd->args[3]);
      status = r.status;
      result = r.result;
      aux = r.aux;
    }
  if (copy)
    result = copy_mem (cmd->args[0], cmd->args[1], cmd->args[2], cmd->args[3]);
  if (!send_status (cmd, status, result, aux))
    return;

  if (cmd->cmd_id == POCL_PICO_CMD_REBOOT && status == POCL_PICO_OK)
    /* ブート ROM の機能で BOOTSEL モードに入る。SRAM は 0 で消える（第 7 章） */
    rom_reset_usb_boot_extra (-1, 0, false);
}

int
main (void)
{
  exec_init_core ();    /* core0 の例外とスタックの準備 */
  exec_launch_core1 (); /* core1 を起動する */
  copy_init ();         /* DMA のチャネルを 1 つ確保する */
  usbd_init ();
  for (;;)
    {
      struct pocl_pico_cmd cmd;
      if (usbd_bulk_read (&cmd, sizeof (cmd)))
        handle (&cmd);
    }
}
