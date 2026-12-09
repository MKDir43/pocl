#!/bin/sh
# ファームウェア（Arm 版と RISC-V 版）と、EXEC のテスト用の関数をビルドする。
# ホストで実行する。コンテナの中は、ホストと同じユーザーで動かす
set -e
cd "$(dirname "$0")"
SRC=$(cd ../.. && pwd)
IMAGE=pico-tools-rv:2.3.1
run() {
  docker run --rm --user "$(id -u):$(id -g)" -v "$SRC:$SRC" -w "$1" "$IMAGE" sh -c "$2"
}
FW=$SRC/pico-firmware
run "$FW" 'cmake -B build -G Ninja >/dev/null && cmake --build build | { grep -E "RAM:|error" || true; }'
run "$FW" 'cmake -B build-riscv -G Ninja -DPICO_PLATFORM=rp2350-riscv >/dev/null &&
           cmake --build build-riscv | { grep -E "RAM:|error" || true; }'
run "$PWD" './build_funcs.sh arm && ./build_funcs.sh riscv'
