/* SPDX-License-Identifier: MIT
 *
 * pico ドライバとファームウェアの間のコマンドの形式。
 * ファームウェア（Pico 2）とホスト（PoCL の pico ドライバ、テスト用のスクリプト）の両方が使う。
 *
 * 形式は PICOBOOT（RP2350 データシート 5.6 節）に合わせる。
 *   1. ホストは、32 バイトのコマンドを bulk OUT で送る
 *   2. transfer_length が 0 でなければ、データを送る（cmd_id の最上位ビットが 0 なら OUT、1 なら IN）
 *   3. ファームウェアは、16 バイトの状態を bulk IN で返す
 * PICOBOOT は 3 で空のパケットを返し、誤りを STALL と制御転送で知らせる。
 * 本書の形式は、状態と結果の値を 3 の 16 バイトで返す。
 */
#ifndef POCL_PICO_PROTOCOL_H
#define POCL_PICO_PROTOCOL_H

#include <stdint.h>

/* USB の機器 ID。pid.codes の「社内でのテスト用」の PID で、配布する機器には使えない */
#define POCL_PICO_USB_VID 0x1209
#define POCL_PICO_USB_PID 0x0001

/* bulk のエンドポイントの番号 */
#define POCL_PICO_EP_OUT 0x01
#define POCL_PICO_EP_IN 0x82

#define POCL_PICO_MAGIC 0x4c434f50u /* "POCL" */
#define POCL_PICO_PROTOCOL_VERSION 1

/* コマンドの番号。PICOBOOT と同じ番号を、同じ意味のコマンドに使う。
 * 最上位ビットは、データの向き（1 なら IN、デバイスからホストへ）を表す */
enum pocl_pico_cmd_id
{
  POCL_PICO_CMD_REBOOT = 0x02,   /* BOOTSEL モードに戻る（SRAM は消える） */
  POCL_PICO_CMD_WRITE = 0x05,    /* args: 番地、大きさ。データは OUT */
  POCL_PICO_CMD_EXEC = 0x08,     /* args: 関数の番地、コア、引数 2 つ。データなし */
  POCL_PICO_CMD_COPY = 0x10,     /* args: 書き込み先、読み出し元、大きさ、方法。データなし */
  POCL_PICO_CMD_READ = 0x84,     /* args: 番地、大きさ。データは IN */
  POCL_PICO_CMD_GET_INFO = 0x8b, /* データは IN（struct pocl_pico_info） */
};

enum pocl_pico_status
{
  POCL_PICO_OK = 0,
  POCL_PICO_ERR_MAGIC = 1,   /* magic が違う */
  POCL_PICO_ERR_COMMAND = 2, /* 知らないコマンド */
  POCL_PICO_ERR_ADDRESS = 3, /* 番地の範囲が、許した領域の外にある */
  POCL_PICO_ERR_LENGTH = 4,  /* transfer_length が、コマンドの引数と合わない */
  POCL_PICO_ERR_FAULT = 5,   /* EXEC の関数が例外を起こした。result と aux に詳細 */
};

/* COPY の方法 */
enum pocl_pico_copy_method
{
  POCL_PICO_COPY_CPU = 0, /* memcpy */
  POCL_PICO_COPY_DMA = 1,
};

struct pocl_pico_cmd
{
  uint32_t magic;
  uint32_t token;           /* ホストが付ける番号。状態にそのまま返る */
  uint8_t cmd_id;
  uint8_t cmd_size;         /* args のうち使うバイト数 */
  uint16_t reserved;
  uint32_t transfer_length; /* データの段で送るバイト数 */
  uint32_t args[4];
};

struct pocl_pico_status_packet
{
  uint32_t token;
  uint32_t status; /* enum pocl_pico_status */
  uint32_t result; /* コマンドの結果の値（EXEC なら関数の返り値） */
  uint32_t aux;    /* EXEC：使ったスタックのバイト数。例外のときは例外を起こした番地 */
};

/* GET_INFO の返す値。番地は、ファームウェアのリンカスクリプトが決めたもの */
struct pocl_pico_info
{
  uint32_t magic;
  uint32_t protocol_version;
  uint32_t arch;       /* 0: Arm（Cortex-M33）、1: RISC-V（Hazard3） */
  uint32_t chip_rev;   /* RP2350 の版（2 なら A2） */
  uint32_t clk_sys_hz;
  uint32_t fw_start, fw_used_end, fw_limit; /* ファームウェアの先頭、使った末尾、領域の末尾 */
  uint32_t stack0_bottom, stack0_top; /* core0 のスタック */
  uint32_t stack1_bottom, stack1_top; /* core1 のスタック */
  uint32_t code_start, code_end;      /* カーネルの機械語と定数 */
  uint32_t heap_start, heap_end;      /* グローバルメモリ */
  uint32_t local0_start, local1_start, local_size; /* ローカルメモリ */
  uint32_t kstack_size; /* スタックのうち、EXEC の関数が使える大きさ */
};

#ifdef __cplusplus
static_assert (sizeof (struct pocl_pico_cmd) == 32, "command is 32 bytes");
static_assert (sizeof (struct pocl_pico_status_packet) == 16, "status is 16 bytes");
#else
_Static_assert (sizeof (struct pocl_pico_cmd) == 32, "command is 32 bytes");
_Static_assert (sizeof (struct pocl_pico_status_packet) == 16, "status is 16 bytes");
#endif

#endif
