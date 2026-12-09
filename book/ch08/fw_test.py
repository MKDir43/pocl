#!/usr/bin/env python3
"""ファームウェアのコマンドを確かめる。

  - GET_INFO で、ファームウェアが報告する SRAM の割り当てを表示する
  - 書き込んでよい 3 つの領域（カーネルの機械語、ヒープ、ローカルメモリ）に書き、読み戻す
  - 誤ったコマンドに、どの状態が返るかを確かめる
"""
import os

from pico_dev import CMD_COPY, CMD_EXEC, CMD_READ, CMD_WRITE, STATUS, PicoDevice

d = PicoDevice()
info = d.info()
print(f"arch {'RISC-V' if info['arch'] else 'Arm'}, chip rev {info['chip_rev']}, "
      f"clk_sys {info['clk_sys_hz']} Hz, protocol {info['protocol_version']}")
for name in ("fw", "stack0", "kstack0", "code", "heap", "stack1", "kstack1"):
    if name == "fw":
        lo, hi = info["fw_start"], info["fw_limit"]
        print(f"  {name:7s} {lo:08x}-{hi:08x} ({(hi - lo) // 1024:3d} KB), used up to {info['fw_used_end']:08x}"
              f" ({info['fw_used_end'] - lo} bytes)")
        continue
    if name.startswith("kstack"):
        # カーネルのスタックは、ファームウェアのスタック（リンカが置いた 4 KB）のすぐ上
        lo = info[f"stack{name[-1]}_top"]
        hi = lo + info["kstack_size"]
        print(f"  {name:7s} {lo:08x}-{hi:08x} ({(hi - lo) // 1024:3d} KB)")
        continue
    lo = info[f"{name}_bottom" if name.startswith("stack") else f"{name}_start"]
    hi = info[f"{name}_top" if name.startswith("stack") else f"{name}_end"]
    print(f"  {name:7s} {lo:08x}-{hi:08x} ({(hi - lo) // 1024:3d} KB)")
for core in (0, 1):
    lo = info[f"local{core}_start"]
    print(f"  local{core}  {lo:08x}-{lo + info['local_size']:08x} ({info['local_size'] // 1024:3d} KB)")

print("write and read back:")
for name, addr, size in (("code", info["code_start"], info["code_end"] - info["code_start"]),
                         ("heap", info["heap_start"], info["heap_end"] - info["heap_start"]),
                         ("local0", info["local0_start"], info["local_size"]),
                         ("local1", info["local1_start"], info["local_size"])):
    data = os.urandom(size)
    d.write(addr, data)
    ok = d.read(addr, size) == data
    print(f"  {name:7s} {addr:08x} {size:6d} bytes: {'OK' if ok else 'MISMATCH'}")

print("errors:")
cases = (("WRITE into firmware", CMD_WRITE, (info["fw_start"], 64), bytes(64), 0),
         ("WRITE into stack0", CMD_WRITE, (info["stack0_bottom"], 64), bytes(64), 0),
         ("WRITE into kstack1", CMD_WRITE, (info["stack1_top"], 64), bytes(64), 0),
         ("WRITE past heap end", CMD_WRITE, (info["heap_end"] - 32, 64), bytes(64), 0),
         ("READ past SRAM end", CMD_READ, (0x20081FF0, 64), None, 64),
         ("READ with wrong length", CMD_READ, (info["heap_start"], 64), None, 32),
         ("EXEC outside code", CMD_EXEC, (info["heap_start"], 0, 0, 0), None, 0),
         ("EXEC on core 2", CMD_EXEC, (info["code_start"], 2, 0, 0), None, 0),
         ("COPY into firmware", CMD_COPY, (info["fw_start"], info["heap_start"], 64, 1), None, 0),
         ("unknown command 0x7f", 0x7F, (), None, 0))
for label, cmd, args, data, in_len in cases:
    status, _, got = d.command(cmd, args, data=data, in_len=in_len)
    print(f"  {label:24s} -> {STATUS[status]}")
# 誤りの後も、続けてコマンドを受けられる
print("after errors:", "OK" if d.read(info["heap_start"], 4) is not None else "NG")
