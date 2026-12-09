#!/usr/bin/env python3
"""EXEC で、SRAM に書いた関数を core0 と core1 で呼ぶ。

build_funcs.sh で作った test_funcs.bin を、カーネルの機械語の領域に書き込む。
例外を起こす関数を呼んだ後も、ファームウェアが続けてコマンドを受けられることを確かめる。
"""
import os
import struct
import time

from pico_dev import CMD_EXEC, STATUS, PicoDevice

HERE = os.path.dirname(os.path.abspath(__file__))
sym = dict(line.split() for line in open(os.path.join(HERE, "build/test_funcs.sym")))
sym = {k: int(v, 16) for k, v in sym.items()}
code = open(os.path.join(HERE, "build/test_funcs.bin"), "rb").read()

# Armv8-M の CFSR のビット（例外の要因）
CFSR = {0: "IACCVIOL", 1: "DACCVIOL", 4: "MSTKERR", 7: "MMARVALID", 8: "IBUSERR", 9: "PRECISERR",
        10: "IMPRECISERR", 12: "STKERR", 15: "BFARVALID", 16: "UNDEFINSTR", 17: "INVSTATE", 18: "INVPC",
        19: "NOCP", 20: "STKOF", 24: "UNALIGNED", 25: "DIVBYZERO"}
PAINT = 0xA5A5A5A5  # ファームウェアが、使っていないスタックに書く印（exec.c）

d = PicoDevice()
info = d.info()
assert sym["add"] == info["code_start"]
d.write(info["code_start"], code)
print(f"wrote {len(code)} bytes at {info['code_start']:08x}")

words = list(range(1, 1001))
d.write(info["heap_start"], struct.pack(f"<{len(words)}I", *words))


def call(name, a0=0, a1=0, core=0):
    status, result, aux = d.exec(sym[name], core, a0, a1)
    if status == 0:
        return f"result {result:10d} (0x{result:08x}), stack {aux:5d} bytes"
    bits = [n for b, n in CFSR.items() if result >> b & 1]
    return f"{STATUS[status]} cfsr 0x{result:08x} {'|'.join(bits)}, pc 0x{aux:08x}"


for core in (0, 1):
    print(f"core{core}:")
    print(f"  add(40, 2)          {call('add', 40, 2, core)}")
    print(f"  core_id()           {call('core_id', core=core)}")
    print(f"  sum_words(1..1000)  {call('sum_words', info['heap_start'], len(words), core)}")
    print(f"  float_ratio(1, 3)   {call('float_ratio', 1, 3, core)}")
    for depth in (0, 10, 40):
        print(f"  recurse({depth:3d})        {call('recurse', depth, 0, core)}")
    print(f"  recurse(100)        {call('recurse', 100, 0, core)}")
    print(f"  undefined_insn()    {call('undefined_insn', core=core)}")
    print(f"  bad_load()          {call('bad_load', core=core)}")
    print(f"  add(1, 2) again     {call('add', 1, 2, core)}")

# EXEC 1 回にかかる時間（USB のコマンドと状態の往復を含む）
for core in (0, 1):
    n = 1000
    t0 = time.perf_counter()
    for _ in range(n):
        d.exec(sym["add"], core, 1, 2)
    print(f"EXEC add on core{core}: {(time.perf_counter() - t0) / n * 1e6:.0f} us per command ({n} commands)")

# ファームウェアが使った MSP の最大量。上の 4 KB のうち、印が消えた部分を数える
for core in (0, 1):
    lo = info[f"stack{core}_bottom"] + info["kstack_size"]
    hi = info[f"stack{core}_top"]
    words = struct.unpack(f"<{(hi - lo) // 4}I", d.read(lo, hi - lo))
    unused = next((i for i, w in enumerate(words) if w != PAINT), len(words)) * 4
    print(f"core{core} MSP {lo:08x}-{hi:08x}: used {hi - lo - unused} of {hi - lo} bytes")
