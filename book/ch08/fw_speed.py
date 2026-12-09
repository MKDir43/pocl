#!/usr/bin/env python3
"""ファームウェアの WRITE と READ の速さを測る（第 7 章の picoboot_speed.py と同じ条件）。

グローバルメモリのヒープ（384 KB）を、1 回のコマンドで送る大きさを変えて読み書きする。
"""
import os
import sys
import time

from pico_dev import PicoDevice

REPEAT = int(sys.argv[1]) if len(sys.argv) > 1 else 3
d = PicoDevice()
info = d.info()
base, total = info["heap_start"], info["heap_end"] - info["heap_start"]
data = os.urandom(total)

print(f"{'chunk':>8} {'cmds':>6} {'WRITE kB/s':>12} {'READ kB/s':>12}")
for chunk in (64, 512, 4096, 65536, total):
    w, r = [], []
    for _ in range(REPEAT):
        t = time.perf_counter()
        for off in range(0, total, chunk):
            d.write(base + off, data[off:off + chunk])
        w.append(total / (time.perf_counter() - t) / 1000)
        t = time.perf_counter()
        got = b"".join(d.read(base + off, chunk) for off in range(0, total, chunk))
        r.append(total / (time.perf_counter() - t) / 1000)
        assert got == data
    print(f"{chunk:8d} {total // chunk:6d} {min(w):5.0f}-{max(w):<6.0f} {min(r):5.0f}-{max(r):<6.0f}")
