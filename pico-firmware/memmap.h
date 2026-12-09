/* SPDX-License-Identifier: MIT
 *
 * SRAM の割り当て（第 6 章の表 ch06-sram-layout）。
 * CMakeLists.txt はこのファイルから値を読み、リンカスクリプトの変数に渡す。
 * 値は「#define 名前 0x16進数u」の形で書く。
 */
#ifndef POCL_PICO_MEMMAP_H
#define POCL_PICO_MEMMAP_H

#define POCL_PICO_FW_START 0x20000000u     /* ファームウェア 64 KB */
#define POCL_PICO_FW_SIZE 0x00010000u
#define POCL_PICO_STACK0_START 0x20010000u /* core0 のスタック 16 KB */
#define POCL_PICO_STACK_SIZE 0x00004000u
#define POCL_PICO_FWSTACK_SIZE 0x00001000u /* 下の 4 KB：ファームウェアと割り込み */
#define POCL_PICO_KSTACK_SIZE 0x00003000u  /* 上の 12 KB：カーネル（work_group_stack_size） */
#define POCL_PICO_CODE_START 0x20014000u   /* カーネルの機械語と定数 32 KB */
#define POCL_PICO_CODE_END 0x2001c000u
#define POCL_PICO_HEAP_START 0x2001c000u   /* グローバルメモリ 384 KB */
#define POCL_PICO_HEAP_END 0x2007c000u
#define POCL_PICO_STACK1_START 0x2007c000u /* core1 のスタック 16 KB */
#define POCL_PICO_LOCAL0_START 0x20080000u /* core0 のローカルメモリ（SRAM8） */
#define POCL_PICO_LOCAL1_START 0x20081000u /* core1 のローカルメモリ（SRAM9） */
#define POCL_PICO_LOCAL_SIZE 0x00001000u

#endif
