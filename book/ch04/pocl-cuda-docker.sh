#!/bin/sh
# SPDX-License-Identifier: MIT
# CUDA Toolkit入りのコンテナ（pocl-cuda:7.2）で、コマンドを実行する。
# 引数がなければ、bashを起動する。
#  - GPUのデバイスファイルと、ホストのNVIDIAドライバのライブラリを渡す
#    （NVIDIA Container Toolkitは使わない）
#  - PoCLのソースを、ホストと同じパスにマウントする
#    （ビルドディレクトリに書かれるパスを、ホストとそろえるため）
set -eu
SRC=$(cd "$(dirname "$0")/../.." && pwd)
LIB=/usr/lib/x86_64-linux-gnu
VER=$(cat /sys/module/nvidia/version)
TTY=""
[ -t 0 ] && TTY="-it"
[ $# -eq 0 ] && set -- bash

# ホストのドライバのライブラリを、コンテナの同じ場所に渡す
DRV=""
for f in libcuda.so.1 libnvidia-ptxjitcompiler.so.1 libnvidia-gpucomp.so.$VER
do
  DRV="$DRV -v $LIB/$f:$LIB/$f:ro"
done

exec docker run --rm $TTY \
  --user "$(id -u):$(id -g)" -e HOME=/tmp \
  --device /dev/nvidia0 --device /dev/nvidiactl \
  --device /dev/nvidia-uvm --device /dev/nvidia-uvm-tools \
  $DRV -v "$SRC:$SRC" -w "$SRC" \
  pocl-cuda:7.2 "$@"
