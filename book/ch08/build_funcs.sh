#!/bin/sh
# test_funcs.c を、カーネルの機械語の領域（0x20014000）に置く機械語にする。
# 使い方：./build_funcs.sh arm|riscv
# 出力：build/<arch>/test_funcs.bin（そのまま書き込む）と test_funcs.sym（関数の番地）
set -e
cd "$(dirname "$0")"
ARCH=${1:-arm}
case $ARCH in
  arm)   CC=arm-none-eabi-gcc; PREFIX=arm-none-eabi-
         CFLAGS="-mcpu=cortex-m33 -mthumb -mfloat-abi=hard -mfpu=fpv5-sp-d16" ;;
  riscv) CC=riscv32-pico-elf-gcc; PREFIX=riscv32-pico-elf-
         CFLAGS="-march=rv32ima_zicsr_zifencei_zba_zbb_zbs_zbkb_zca_zcb_zcmp -mabi=ilp32" ;;
  *) echo "usage: $0 arm|riscv" >&2; exit 1 ;;
esac
OUT=build/$ARCH
mkdir -p $OUT
# -lgcc：Hazard3 には FPU がないので、float の演算は libgcc の関数になる
$CC $CFLAGS -O2 -ffreestanding -nostdlib -fno-builtin -fno-optimize-sibling-calls \
  -Wl,-Ttext=0x20014000 -Wl,-e,add -Wl,--no-warn-rwx-segments \
  -o $OUT/test_funcs.elf test_funcs.c -lgcc
${PREFIX}objcopy -O binary $OUT/test_funcs.elf $OUT/test_funcs.bin
${PREFIX}nm $OUT/test_funcs.elf | awk '$2 == "T" { print $3, $1 }' > $OUT/test_funcs.sym
echo "$OUT/test_funcs.bin: $(wc -c < $OUT/test_funcs.bin) bytes"
