/* SPDX-License-Identifier: MIT
 *
 * SRAM に書いた機械語の関数を、カーネル用のスタックで呼ぶ。
 */
#ifndef POCL_PICO_EXEC_H
#define POCL_PICO_EXEC_H

#include <stdint.h>

struct exec_result
{
  uint32_t status; /* POCL_PICO_OK か POCL_PICO_ERR_FAULT */
  uint32_t result; /* 関数の返り値。例外のときは例外の要因（Arm は CFSR、RISC-V は mcause） */
  uint32_t aux;    /* 使ったスタックのバイト数。例外のときは例外を起こした番地 */
};

/* 各コアで 1 回呼ぶ。例外を有効にし、スタックの上限を設定し、スタックを塗る */
void exec_init_core (void);

/* 実行中のコアで、fn(a0, a1) をカーネル用のスタックで呼ぶ */
struct exec_result exec_here (uint32_t fn, uint32_t a0, uint32_t a1);

/* core1 を起動する。core1 は FIFO で関数を受け取り、exec_here で呼ぶ */
void exec_launch_core1 (void);

/* core1 で fn(a0, a1) を呼び、終わるまで待つ */
struct exec_result exec_on_core1 (uint32_t fn, uint32_t a0, uint32_t a1);

#endif
