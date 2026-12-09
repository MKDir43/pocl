/* SPDX-License-Identifier: MIT
 *
 * Hazard3：関数をカーネル用のスタックで呼び、例外が起きたら呼び出し元へ戻る。
 *
 * Hazard3 には、Cortex-M33 の PSPLIM のようなスタックの上限レジスタがない。
 * そこで、カーネルのスタックのすぐ下にあるファームウェアのスタック（4 KB）を、
 * カーネルの実行中だけ PMP の領域 0 で読み書きできなくする（番人の領域）。
 * 領域 0 の番地と権限は exec_init_core() が設定し、ここでは PMPCFGM0 のビット 0 で
 * M モードへの適用を切り替える（データシート 3.8.3 節、3.8.6.2 節）。
 *
 * mscratch には、カーネルの実行中だけ、ファームウェアの SP を入れる。0 ならカーネルの外。
 * 例外ハンドラは、スタックを使う前に mscratch と sp を入れ替える。
 */
#include "pico.h" /* アセンブリでも、レジスタの定義の _u() を使えるようにする */
#include "hardware/regs/rvcsr.h"

#define FRAME 64        /* ra、s0〜s11、mstatus、meicontext と詰め物。16 バイトの倍数 */
#define OFF_MSTATUS 52
#define OFF_MEICONTEXT 56

/* uint32_t pico_call_on_kstack(uint32_t fn, uint32_t a0, uint32_t a1,
 *                              uint32_t sp_top, uint32_t sp_limit, uint32_t **saved_sp)
 * a0〜a5 で渡る。sp_limit は使わない（番人の領域は exec_init_core() が決める） */
        .section .text.pico_call_on_kstack, "ax"
        .global pico_call_on_kstack
        .type pico_call_on_kstack, %function
pico_call_on_kstack:
        addi    sp, sp, -FRAME
        sw      ra, 0(sp)
        sw      s0, 4(sp)
        sw      s1, 8(sp)
        sw      s2, 12(sp)
        sw      s3, 16(sp)
        sw      s4, 20(sp)
        sw      s5, 24(sp)
        sw      s6, 28(sp)
        sw      s7, 32(sp)
        sw      s8, 36(sp)
        sw      s9, 40(sp)
        sw      s10, 44(sp)
        sw      s11, 48(sp)
        csrr    t0, mstatus
        sw      t0, OFF_MSTATUS(sp)
        csrr    t0, RVCSR_MEICONTEXT_OFFSET
        sw      t0, OFF_MEICONTEXT(sp)
        sw      sp, 0(a5)
        csrw    mscratch, sp            /* 例外のときは、この SP に戻る */
        mv      t0, a0
        mv      a0, a1
        mv      a1, a2
        mv      sp, a3                  /* カーネルのスタックに切り替える */
        csrsi   RVCSR_PMPCFGM0_OFFSET, 1 /* 番人の領域を、M モードにも効かせる */
        jalr    t0
        csrci   RVCSR_PMPCFGM0_OFFSET, 1 /* 番人の領域を外す */
        csrrw   sp, mscratch, zero      /* sp = ファームウェアの SP、mscratch = 0 */
        /* そのまま pico_call_abort へ進む */

/* 例外から戻る先。sp は、pico_call_on_kstack が退避した直後の値に戻っている */
        .global pico_call_abort
        .type pico_call_abort, %function
pico_call_abort:
        lw      ra, 0(sp)
        lw      s0, 4(sp)
        lw      s1, 8(sp)
        lw      s2, 12(sp)
        lw      s3, 16(sp)
        lw      s4, 20(sp)
        lw      s5, 24(sp)
        lw      s6, 28(sp)
        lw      s7, 32(sp)
        lw      s8, 36(sp)
        lw      s9, 40(sp)
        lw      s10, 44(sp)
        lw      s11, 48(sp)
        addi    sp, sp, FRAME
        ret
        .size pico_call_on_kstack, . - pico_call_on_kstack
        .size pico_call_abort, . - pico_call_abort

/* 例外（割り込みを除く）のハンドラ。SDK の crt0_riscv.S の弱いシンボルを置き換える。
 * ベクタテーブルは、スタックに触らずにここへ飛ぶ */
        .section .text.pico_fault_handler, "ax"
        .global isr_riscv_machine_exception
        .type isr_riscv_machine_exception, %function
isr_riscv_machine_exception:
        csrrw   sp, mscratch, sp        /* sp = ファームウェアの SP（カーネルの外なら 0） */
        beqz    sp, 1f
        csrci   RVCSR_PMPCFGM0_OFFSET, 1 /* 番人の領域を外し、ファームウェアのスタックを使えるようにする */
        csrw    mscratch, zero
        .option push
        .option norelax
        la      gp, __global_pointer$   /* カーネルが gp を変えていても、C の関数を呼べるようにする */
        .option pop
        csrr    a0, mcause
        csrr    a1, mepc
        call    pico_kernel_fault       /* 例外を記録する */
        /* mret で pico_call_abort へ戻る。MIE（割り込みの許可）は、カーネルを呼ぶ前の値に戻す */
        lw      t0, OFF_MSTATUS(sp)
        andi    t0, t0, RVCSR_MSTATUS_MIE_BITS
        slli    t0, t0, 4               /* MIE（ビット 3）を MPIE（ビット 7）の位置へ */
        li      t1, RVCSR_MSTATUS_MPP_BITS
        or      t0, t0, t1              /* MPP = 3：M モードへ戻る */
        li      t1, RVCSR_MSTATUS_MPP_BITS | RVCSR_MSTATUS_MPIE_BITS
        csrc    mstatus, t1
        csrs    mstatus, t0
        /* 割り込みハンドラの途中で起きた例外でも、割り込みの状態を呼ぶ前に戻す */
        lw      t0, OFF_MEICONTEXT(sp)
        csrw    RVCSR_MEICONTEXT_OFFSET, t0
        la      t0, pico_call_abort
        csrw    mepc, t0
        li      a0, 0                   /* 関数の返り値は 0 */
        mret
1:
        /* ファームウェア自身の例外。sp と mscratch を元に戻してから、C の関数で処理する */
        csrrw   sp, mscratch, sp
        csrr    a0, mcause
        j       pico_fatal_fault
