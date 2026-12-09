#!/bin/sh
# コンテナの中で、引数のコマンドを実行する。
# /dev/bus/usbを渡し、USB機器（キャラクタデバイスのメジャー番号189）の読み書きを許す。
# ホストにudevの規則を足さずに、BOOTSELモードのPico 2を使える
set -e
IMAGE=pico-tools:2.3.1
TTY=; [ -t 0 ] && [ -t 1 ] && TTY=-it
exec docker run --rm $TTY \
  -v /dev/bus/usb:/dev/bus/usb --device-cgroup-rule='c 189:* rmw' \
  -v "$(cd "$(dirname "$0")" && pwd)":/ch07 -w /ch07 \
  "$IMAGE" "$@"
