/* SPDX-License-Identifier: MIT
 *
 * Cortex-M33：関数をカーネル用のスタック（PSP）で呼び、例外が起きたら呼び出し元へ戻る。
 *
 * ファームウェアと割り込みは MSP を使い、カーネルは PSP を使う。
 * PSPLIM を設定しておくと、PSP が上限を下回ったときに UsageFault（STKOF）が起きる。
 * 例外ハンドラは MSP で動くため、カーネルのスタックが溢れても、ファームウェアは動き続けられる。
 * 参照：Armv8-M Architecture Reference Manual のスタックの上限の検査と、例外の入口と出口の節
 */
        .syntax unified
        .cpu cortex-m33
        .fpu fpv5-sp-d16
        .thumb

/* uint32_t pico_call_on_kstack(uint32_t fn, uint32_t a0, uint32_t a1,
 *                              uint32_t sp_top, uint32_t sp_limit, uint32_t **saved_msp)
 * r0〜r3 に fn、a0、a1、sp_top。sp_limit と saved_msp はスタックで渡る */
        .section .text.pico_call_on_kstack, "ax"
        .global pico_call_on_kstack
        .type pico_call_on_kstack, %function
        .thumb_func
pico_call_on_kstack:
        push    {r3-r11, lr}            /* 10 語。r3 は、MSP を 8 バイト境界に保つための詰め物 */
        vpush   {s16-s31}               /* 浮動小数点の callee-saved レジスタ */
        ldr     r4, [sp, #104]          /* sp_limit（40 + 64 バイト上） */
        ldr     r5, [sp, #108]          /* saved_msp */
        mov     r6, sp
        str     r6, [r5]                /* 例外のときは、この MSP に戻る */
        msr     psplim, r4
        msr     psp, r3
        mrs     r4, control
        orr     r4, r4, #2              /* CONTROL.SPSEL = 1：スレッドモードで PSP を使う */
        /* CONTROL.FPCA = 0：浮動小数点の文脈を持たずに始める。上の vpush で 1 になっている。
         * 1 のままだと、割り込みのたびに PSP へ積む例外フレームが 32 バイトから 104 バイトになる */
        bic     r4, r4, #4
        msr     control, r4
        isb
        orr     r4, r0, #1              /* Thumb 命令の関数として呼ぶ（最下位ビットを 1 にする） */
        mov     r0, r1
        mov     r1, r2
        blx     r4
        mrs     r4, control
        bic     r4, r4, #2              /* MSP に戻す */
        msr     control, r4
        isb
        /* そのまま pico_call_abort へ進む */

/* 例外から戻る先。MSP は、pico_call_on_kstack が退避した直後の値に戻っている */
        .global pico_call_abort
        .type pico_call_abort, %function
        .thumb_func
pico_call_abort:
        vpop    {s16-s31}
        pop     {r3-r11, pc}
        .size pico_call_on_kstack, . - pico_call_on_kstack
        .size pico_call_abort, . - pico_call_abort

/* HardFault、MemManage、BusFault、UsageFault の共通のハンドラ。
 * SDK の crt0.S の弱いシンボルを置き換える */
        .section .text.pico_fault_handler, "ax"
        .global isr_hardfault, isr_memmanage, isr_busfault, isr_usagefault
        .type isr_hardfault, %function
        .type isr_memmanage, %function
        .type isr_busfault, %function
        .type isr_usagefault, %function
        .thumb_func
isr_hardfault:
        .thumb_func
isr_memmanage:
        .thumb_func
isr_busfault:
        .thumb_func
isr_usagefault:
        tst     lr, #4                  /* EXC_RETURN.SPSEL：1 なら PSP（カーネル）で起きた */
        beq     1f
        mov     r4, lr                  /* カーネルの r4 は捨てる。pico_call_abort が元に戻す */
        mrs     r0, psp
        bl      pico_kernel_fault       /* 例外を記録し、保存した MSP の値を返す */
        /* 偽の例外フレーム（r0〜r3、r12、lr、pc、xPSR の 8 語）を、保存した MSP のすぐ下に作る。
         * C の関数から戻った後なので、このハンドラが使ったスタックとは重ならない */
        sub     r0, r0, #32
        movs    r1, #0
        movs    r2, #0
        strd    r1, r2, [r0, #0]        /* r0 = 0（関数の返り値）、r1 */
        strd    r1, r2, [r0, #8]        /* r2、r3 */
        strd    r1, r2, [r0, #16]       /* r12、lr */
        ldr     r1, =pico_call_abort
        bic     r1, r1, #1              /* 例外フレームの pc は、最下位ビットを 0 にする */
        mov     r2, #0x01000000         /* xPSR：T ビット（Thumb）だけを 1 にする */
        strd    r1, r2, [r0, #24]
        msr     msp, r0
        orr     r4, r4, #0x10           /* EXC_RETURN.FType = 1：浮動小数点のレジスタのないフレーム */
        bic     r4, r4, #0x4            /* EXC_RETURN.SPSEL = 0：MSP のフレームから戻る */
        bx      r4                      /* スレッドモードの pico_call_abort へ戻る */
1:
        /* ファームウェア自身の例外。MSP の上限を外してから、C の関数で処理する */
        movs    r0, #0
        msr     msplim, r0
        mov     r0, lr
        b       pico_fatal_fault
