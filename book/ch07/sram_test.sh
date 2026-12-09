#!/bin/bash
# BOOTSELモードのPico 2で、picotoolを使って、ROMとSRAMをPICOBOOTのREAD/WRITEで読み書きする。
# ./pico-docker.sh ./sram_test.sh で実行する。フラッシュには書かない
set -euo pipefail
cd "$(mktemp -d)"
echo '$ picotool info -a';                      picotool info -a
echo '$ picotool save -r 0x0 0x20 rom.bin';     picotool save -r 0x00000000 0x00000020 rom.bin >/dev/null
echo '$ xxd rom.bin';                           xxd rom.bin
SIZE=$((0x82000))   # SRAM0〜SRAM9の520 KB
head -c $SIZE /dev/urandom > pat.bin
echo "\$ picotool load pat.bin -t bin -o 0x20000000   # $SIZE bytes"
time picotool load pat.bin -t bin -o 0x20000000 >/dev/null
echo '$ picotool save -r 0x20000000 0x20082000 back.bin'
time picotool save -r 0x20000000 0x20082000 back.bin >/dev/null
echo '$ cmp pat.bin back.bin'
cmp pat.bin back.bin && echo "SRAM: $SIZE bytes match"
