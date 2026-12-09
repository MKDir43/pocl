#!/bin/sh
# SPDX-License-Identifier: MIT
# コンテナの中で、pico ドライバを入れた PoCL（build-pico/）をビルドし、
# 第 2 章と本章のサンプルをビルドする
set -eu
cd "$(dirname "$0")/../.."
exec ./book/ch09/pocl-pico-docker.sh sh -c '
set -e
cmake -S . -B build-pico -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DWITH_LLVM_CONFIG=/usr/bin/llvm-config-20 -DENABLE_ICD=ON -DENABLE_PICO=ON
ninja -C build-pico
for ch in ch02 ch09; do
  cmake -S book/$ch -B build-pico/book-$ch -G Ninja
  ninja -C build-pico/book-$ch
done'
