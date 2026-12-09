#!/usr/bin/env python3
"""デバイスの中のコピーの速さを、memcpy と DMA で比べる。

時間は、ファームウェアがタイマー（1 マイクロ秒単位）で測る。USB の往復は含まない。
読み出し元はヒープの先頭、書き込み先はその 192 KB 先。
"""
import os

from pico_dev import COPY_CPU, COPY_DMA, PicoDevice

d = PicoDevice()
info = d.info()
src = info["heap_start"]
dst = src + 192 * 1024
data = os.urandom(192 * 1024 + 4)
d.write(src, data)

print(f"clk_sys {info['clk_sys_hz'] // 1000000} MHz, src {src:08x}, dst {dst:08x}")
print(f"{'size':>7s} {'offset':>6s} {'method':6s} {'time':>8s} {'speed':>11s}")
for size, offset in ((4096, 0), (65536, 0), (196608, 0), (65536, 1)):
    for method, name in ((COPY_CPU, "memcpy"), (COPY_DMA, "DMA")):
        d.write(dst, bytes(size))
        us = min(d.copy(dst, src + offset, size, method) for _ in range(5))
        ok = d.read(dst, size) == data[offset:offset + size]
        print(f"{size:7d} {offset:6d} {name:6s} {us:5d} us {size / us:7.1f} MB/s"
              f"  {'OK' if ok else 'MISMATCH'}")
