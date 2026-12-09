#!/bin/sh
# test_funcs.c を、カーネルの機械語の領域（0x20014000）に置く機械語にする。
# 出力：build/test_funcs.bin（そのまま書き込む）と build/test_funcs.sym（関数の番地）
set -e
cd "$(dirname "$0")"
mkdir -p build
arm-none-eabi-gcc -mcpu=cortex-m33 -mthumb -mfloat-abi=hard -mfpu=fpv5-sp-d16 \
  -O2 -ffreestanding -nostdlib -fno-builtin -fno-optimize-sibling-calls \
  -Wl,-Ttext=0x20014000 -Wl,-e,add -Wl,--no-warn-rwx-segments \
  -o build/test_funcs.elf test_funcs.c
arm-none-eabi-objcopy -O binary build/test_funcs.elf build/test_funcs.bin
arm-none-eabi-nm build/test_funcs.elf | awk '$2 == "T" { print $3, $1 }' > build/test_funcs.sym
cat build/test_funcs.sym
