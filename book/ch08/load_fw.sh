#!/bin/sh
# ファームウェアを SRAM に書いて起動する。
# 使い方：./load_fw.sh [arm|riscv]
# 本書のファームウェアが動いていれば、REBOOT コマンドで BOOTSEL モードに戻してから書く。
# ホストで実行する（中で pico-docker.sh を呼ぶ）
set -e
cd "$(dirname "$0")"
case ${1:-arm} in
  arm)   ELF=../../pico-firmware/build/pocl_pico_fw.elf ;;
  riscv) ELF=../../pico-firmware/build-riscv/pocl_pico_fw.elf ;;
  *)     ELF=$1 ;;
esac
wait_for() {
  for i in $(seq 50); do lsusb -d "$1" >/dev/null && return 0; sleep 0.1; done
  echo "$1 が見つかりません" >&2; return 1
}
if lsusb -d 1209:0001 >/dev/null; then
  ./pico-docker.sh python3 -c 'from pico_dev import PicoDevice; PicoDevice().reboot_bootsel()'
fi
wait_for 2e8a:000f
./pico-docker.sh picotool load -x "$ELF" | tail -1
wait_for 1209:0001
lsusb -d 1209:0001
