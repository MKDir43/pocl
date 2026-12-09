/* SPDX-License-Identifier: MIT
 *
 * EXEC で呼ぶテスト用の関数。ファームウェアとは別にビルドし、
 * カーネルの機械語の領域（0x20014000）に書き込んで呼ぶ。
 * どの関数も、引数を 2 つ受け取り、32 ビットの値を返す。
 * 引数と返り値のレジスタは、Arm（AAPCS32）では r0、r1、r0、RISC-V（psABI）では a0、a1、a0。
 */
#include <stdint.h>

#define SIO_CPUID (*(volatile uint32_t *)0xd0000000u) /* データシート 3.1.2 節 */

uint32_t
add (uint32_t a, uint32_t b)
{
  return a + b;
}

/* 実行しているコアの番号（0 か 1） */
uint32_t
core_id (uint32_t a, uint32_t b)
{
  (void)a, (void)b;
  return SIO_CPUID;
}

/* ヒープに置いた n 語の和 */
uint32_t
sum_words (uint32_t addr, uint32_t n)
{
  const uint32_t *p = (const uint32_t *)addr;
  uint32_t s = 0;
  for (uint32_t i = 0; i < n; i++)
    s += p[i];
  return s;
}

/* 浮動小数点の演算（Cortex-M33 は FPU、Hazard3 は libgcc のソフトウェアの演算を使う） */
uint32_t
float_ratio (uint32_t a, uint32_t b)
{
  float x = (float)a / (float)b;
  return (uint32_t)(x * 1000.0f + 0.5f);
}

/* 1 段ごとに約 256 バイトのスタックを使う再帰 */
uint32_t
recurse (uint32_t depth, uint32_t b)
{
  volatile uint8_t buf[256];
  buf[0] = (uint8_t)depth;
  buf[255] = (uint8_t)b;
  if (depth == 0)
    return buf[0] + buf[255];
  return recurse (depth - 1, b) + buf[0];
}

/* 未定義の命令（Arm は UsageFault の UNDEFINSTR、RISC-V は mcause 2） */
uint32_t
undefined_insn (uint32_t a, uint32_t b)
{
  (void)a, (void)b;
#if defined(__riscv)
  __asm volatile ("unimp");
#else
  __asm volatile ("udf #0");
#endif
  return 0;
}

/* 何もない番地からの読み出し（Arm は BusFault、RISC-V は mcause 5） */
uint32_t
bad_load (uint32_t a, uint32_t b)
{
  (void)a, (void)b;
  return *(volatile uint32_t *)0x30000000u;
}

/* n 回まわって b を返す。スタックを使わない。
 * 実行中に USB の割り込みが入ったとき、割り込みがどのスタックを使うかを見る */
uint32_t
spin (uint32_t n, uint32_t b)
{
  while (n--)
    __asm volatile ("" : : : "memory");
  return b;
}
