#!/bin/sh
# コンテナの中で、引数のコマンドを実行する（第 7 章の pico-docker.sh と同じ）。
# USB の機器のファイルは root しか書き込めないため、コンテナの中では root で動かす。
# フォークのソースの全体を、ホストと同じパスに渡す。
# ファームウェア（pico-firmware/）と本章のスクリプト（book/ch08/）を、どちらも使うため
set -e
IMAGE=pico-tools-rv:2.3.1  # docker/Dockerfile（第 7 章のイメージに RISC-V のツールチェーンを足したもの）
SRC=$(cd "$(dirname "$0")/../.." && pwd)
TTY=; [ -t 0 ] && [ -t 1 ] && TTY=-it
exec docker run --rm $TTY -e PYTHONDONTWRITEBYTECODE=1 \
  -v /dev/bus/usb:/dev/bus/usb --device-cgroup-rule='c 189:* rmw' \
  -v "$SRC:$SRC" -w "$PWD" \
  "$IMAGE" "$@"
