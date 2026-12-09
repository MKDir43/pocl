// SRAMから起動したことと、SDKの既定のメモリ配置を、USBのシリアルで報告する
#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/clocks.h"
#include "hardware/structs/sio.h"

// リンカスクリプトが定義するシンボル。アドレスだけを使う
extern char __logical_binary_start, __data_start__;
extern char __bss_start__, __bss_end__, __end__, __HeapLimit;
extern char __StackLimit, __StackTop;
extern char __StackOneBottom, __StackOneTop;

int main(void) {
    stdio_init_all();
    uint32_t sp;
    for (int n = 0;; n++) {
        __asm volatile ("mov %0, sp" : "=r"(sp));
        printf("[%d] hello from SRAM: core%lu, clk_sys %lu Hz, pc %p\n", n,
               (unsigned long)sio_hw->cpuid,
               (unsigned long)clock_get_hz(clk_sys), (void *)main);
        printf("  image   %p-%p (data %p, bss %p-%p)\n", &__logical_binary_start,
               &__end__, &__data_start__, &__bss_start__, &__bss_end__);
        printf("  heap    %p-%p\n", &__end__, &__HeapLimit);
        printf("  stack0  %p-%p (sp 0x%08lx)\n", &__StackLimit, &__StackTop,
               (unsigned long)sp);
        printf("  stack1  %p-%p\n", &__StackOneBottom, &__StackOneTop);
        sleep_ms(1000);
    }
}
