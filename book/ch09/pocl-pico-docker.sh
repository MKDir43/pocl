#!/bin/sh
# SPDX-License-Identifier: MIT
# libusb 入りのコンテナ（pocl-pico:7.2）で、コマンドを実行する。
# 引数がなければ、bash を起動する。
#  - PoCL のソースを、ホストと同じパスに渡す
#    （ビルドディレクトリに書かれるパスを、ホストとそろえるため）
#  - ビルドした PoCL（build-pico/）を、ICD ローダーが読むようにする
#  - 先頭に --usb を付けると、USB の機器を渡し、root で動かす。
#    USB の機器のファイルは、root しか書き込めないため（第 7 章）。
#    付けなければ、ホストの利用者で動かす（ビルドに使う）
set -eu
IMAGE=pocl-pico:7.2
SRC=$(cd "$(dirname "$0")/../.." && pwd)
TTY=""
[ -t 0 ] && [ -t 1 ] && TTY="-it"
ENV="-e OCL_ICD_VENDORS=$SRC/build-pico/ocl-vendors -e POCL_BUILDING=1"

if [ "${1:-}" = "--usb" ]; then
  shift
  [ $# -eq 0 ] && set -- bash
  exec docker run --rm $TTY $ENV \
    -v /dev/bus/usb:/dev/bus/usb --device-cgroup-rule='c 189:* rmw' \
    -v "$SRC:$SRC" -w "$PWD" "$IMAGE" "$@"
fi
[ $# -eq 0 ] && set -- bash
exec docker run --rm $TTY $ENV --user "$(id -u):$(id -g)" -e HOME=/tmp \
  -v "$SRC:$SRC" -w "$PWD" "$IMAGE" "$@"
