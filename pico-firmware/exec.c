/* SPDX-License-Identifier: MIT
 *
 * SRAM に書いた機械語の関数を、カーネル用のスタックで呼ぶ。
 *
 * 各コアの 16 KB のスタックを、次のように分ける（第 6 章）。
 *   下の 4 KB：ファームウェア自身の関数呼び出しと割り込み用
 *   上の 12 KB：カーネル用（work_group_stack_size）
 * カーネルのスタックが溢れると、すぐ下のファームウェアのスタックに入る。そこで例外にする。
 *   Cortex-M33：カーネルは PSP を使い、PSPLIM でスタックの上限を検査する（exec_arm.S）
 *   Hazard3：カーネルの実行中だけ、ファームウェアのスタックを PMP で読み書きできなくする
 *            （exec_riscv.S）
 */
#include "exec.h"

#include "hardware/sync.h"
#include "pico/bootrom.h"
#include "pico/multicore.h"
#if defined(__riscv)
#include "hardware/regs/rvcsr.h"
#else
#include "hardware/structs/scb.h"
#endif

#include "memmap.h"
#include "protocol.h"

#define PAINT 0xa5a5a5a5u /* 使っていないスタックの印 */

struct fault_record
{
  volatile uint32_t valid, cause, pc;
};
static struct fault_record fault[2];
uint32_t *pico_saved_sp[2]; /* 例外から戻るときの、ファームウェアの SP */

uint32_t pico_call_on_kstack (uint32_t fn, uint32_t a0, uint32_t a1, uint32_t sp_top,
                              uint32_t sp_limit, uint32_t **saved_sp);

static uint32_t
stack_base (uint32_t core)
{
  return core ? POCL_PICO_STACK1_START : POCL_PICO_STACK0_START;
}

static inline __attribute__ ((always_inline)) void
paint (uint32_t lo, uint32_t hi)
{
  for (volatile uint32_t *p = (uint32_t *)lo; p < (uint32_t *)hi; p++)
    *p = PAINT;
}

/* 下から数えて、印が残っていない最初の語より上を「使った」とみなす */
static uint32_t
used_bytes (uint32_t lo, uint32_t hi)
{
  const uint32_t *p = (const uint32_t *)lo;
  while (p < (const uint32_t *)hi && *p == PAINT)
    p++;
  return hi - (uint32_t)p;
}

void
exec_init_core (void)
{
  uint32_t base = stack_base (get_core_num ());
  uint32_t sp;
#if defined(__riscv)
  __asm volatile ("mv %0, sp" : "=r"(sp));
  /* PMP の領域 0 を、ファームウェアのスタック（4 KB）に合わせる。
   * NAPOT 形式：番地を 2 ビット右にずらし、下位に「大きさ / 8 - 1」の 1 を並べる（3.8.3.1 節） */
  uint32_t pmpaddr = (base >> 2) | ((POCL_PICO_FWSTACK_SIZE >> 3) - 1);
  uint32_t cfg;
  __asm volatile ("csrw pmpaddr0, %0" : : "r"(pmpaddr));
  __asm volatile ("csrr %0, pmpcfg0" : "=r"(cfg));
  /* R、W、X は全て 0（読み書きも実行もさせない）。L も 0 で、ロックしない。
   * 全て 0 なので、R と X の並びの違い（RP2350-E6）は影響しない。
   * PMPCFGM0 のビットが 0 の間は、M モードのファームウェアには効かない */
  cfg = (cfg & ~0xffu) | (RVCSR_PMPCFG0_R0_A_VALUE_NAPOT << RVCSR_PMPCFG0_R0_A_LSB);
  __asm volatile ("csrw pmpcfg0, %0" : : "r"(cfg));
#else
  __asm volatile ("mov %0, sp" : "=r"(sp));
  /* MemManage、BusFault、UsageFault を、HardFault にまとめずに個別に受ける */
  scb_hw->shcsr |= M33_SHCSR_MEMFAULTENA_BITS | M33_SHCSR_BUSFAULTENA_BITS
                   | M33_SHCSR_USGFAULTENA_BITS;
  /* ファームウェアの MSP は、下の 4 KB の中に限る */
  __asm volatile ("msr msplim, %0" : : "r"(base));
#endif
  paint (base + POCL_PICO_FWSTACK_SIZE, base + POCL_PICO_STACK_SIZE);
  /* ファームウェアのスタックは、今の SP の 32 バイト下まで塗る。最大の使用量をホストが数える */
  paint (base, sp - 32);
}

struct exec_result
exec_here (uint32_t fn, uint32_t a0, uint32_t a1)
{
  uint32_t core = get_core_num ();
  uint32_t lo = stack_base (core) + POCL_PICO_FWSTACK_SIZE;
  uint32_t hi = stack_base (core) + POCL_PICO_STACK_SIZE;
  struct exec_result r;

  paint (lo, hi);
  fault[core].valid = 0;
  /* 書き込んだ機械語を実行する前に、書き込みの完了を待ち、先読みした命令を捨てる（第 6 章）。
   * SDK の __isb() は、Cortex-M33 では ISB、Hazard3 では fence.i になる */
  __dsb ();
  __isb ();
  r.result = pico_call_on_kstack (fn, a0, a1, hi, lo, &pico_saved_sp[core]);
  if (fault[core].valid)
    {
      r.status = POCL_PICO_ERR_FAULT;
      r.result = fault[core].cause;
      r.aux = fault[core].pc;
    }
  else
    {
      r.status = POCL_PICO_OK;
      r.aux = used_bytes (lo, hi);
    }
  return r;
}

#if defined(__riscv)
/* カーネルの例外。exec_riscv.S が、ファームウェアのスタックに戻してから呼ぶ。
 * Hazard3 の mtval は常に 0 なので、要因（mcause）と番地（mepc）だけを記録する */
void
pico_kernel_fault (uint32_t mcause, uint32_t mepc)
{
  uint32_t core = get_core_num ();
  fault[core].cause = mcause;
  fault[core].pc = mepc;
  fault[core].valid = 1;
}
#else
/* カーネルの例外。ハンドラモードで、MSP の上で呼ばれる。
 * 例外を記録し、例外の前に保存した MSP の値を返す。
 * exec_arm.S が、その下に pico_call_abort へ戻るための偽の例外フレームを作る */
uint32_t *
pico_kernel_fault (const uint32_t *psp)
{
  uint32_t core = get_core_num ();
  uint32_t cfsr = scb_hw->cfsr, hfsr = scb_hw->hfsr;
  /* スタックへの積み込みに失敗した例外では、PSP の上のフレームは正しくない。
   * MMFSR の MSTKERR（ビット 4）と MLSPERR（ビット 5）は、SDK に個別の定義がない */
  const uint32_t no_frame = M33_CFSR_UFSR_STKOF_BITS | M33_CFSR_BFSR_STKERR_BITS
                            | M33_CFSR_BFSR_LSPERR_BITS | 0x10u | 0x20u;

  fault[core].cause = cfsr ? cfsr : hfsr;
  fault[core].pc = (cfsr & no_frame) ? 0 : psp[6];
  fault[core].valid = 1;
  scb_hw->cfsr = cfsr; /* 1 を書いて消す */
  scb_hw->hfsr = hfsr;
  /* 浮動小数点のレジスタの遅延退避（lazy stacking）を取り消す */
  *(volatile uint32_t *)(PPB_BASE + M33_FPCCR_OFFSET) &= ~M33_FPCCR_LSPACT_BITS;
  return pico_saved_sp[core];
}
#endif

/* ファームウェア自身の例外。回復できないので、BOOTSEL モードに戻す。
 * ホストは、ファームウェアを書き込み直す */
void
pico_fatal_fault (uint32_t cause)
{
  (void)cause;
  rom_reset_usb_boot_extra (-1, 0, false);
}

static void
core1_main (void)
{
  exec_init_core ();
  for (;;)
    {
      uint32_t fn = multicore_fifo_pop_blocking ();
      uint32_t a0 = multicore_fifo_pop_blocking ();
      uint32_t a1 = multicore_fifo_pop_blocking ();
      struct exec_result r = exec_here (fn, a0, a1);
      multicore_fifo_push_blocking (r.status);
      multicore_fifo_push_blocking (r.result);
      multicore_fifo_push_blocking (r.aux);
    }
}

void
exec_launch_core1 (void)
{
  multicore_launch_core1 (core1_main);
}

struct exec_result
exec_on_core1 (uint32_t fn, uint32_t a0, uint32_t a1)
{
  struct exec_result r;
  /* core0 が書いた機械語とデータを、FIFO で知らせる前に書き終える */
  __dmb ();
  multicore_fifo_push_blocking (fn);
  multicore_fifo_push_blocking (a0);
  multicore_fifo_push_blocking (a1);
  r.status = multicore_fifo_pop_blocking ();
  r.result = multicore_fifo_pop_blocking ();
  r.aux = multicore_fifo_pop_blocking ();
  return r;
}
