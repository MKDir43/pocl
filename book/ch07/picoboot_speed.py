#!/usr/bin/env python3
"""PICOBOOTのREADとWRITEの速さを、1回のコマンドの大きさを変えて測る。"""
import os
import struct
import sys
import time

import usb.core
import usb.util

MAGIC = 0x431FD10B
PC_EXCLUSIVE_ACCESS, PC_WRITE, PC_READ = 0x01, 0x05, 0x84
IF_RESET, IF_CMD_STATUS = 0x41, 0x42
STATUS = ["OK", "UNKNOWN_CMD", "INVALID_CMD_LENGTH", "INVALID_TRANSFER_LENGTH", "INVALID_ADDRESS",
          "BAD_ALIGNMENT", "INTERLEAVED_WRITE", "REBOOTING", "UNKNOWN_ERROR", "INVALID_STATE",
          "NOT_PERMITTED", "INVALID_ARG", "BUFFER_TOO_SMALL", "PRECONDITION_NOT_MET"]

dev = usb.core.find(idVendor=0x2E8A, idProduct=0x000F)
if dev is None:
    sys.exit("BOOTSELモードのRP2350（2e8a:000f）が見つかりません")
intf = usb.util.find_descriptor(dev.get_active_configuration(), bInterfaceClass=0xFF)
ifn = intf.bInterfaceNumber
ep_out = usb.util.find_descriptor(
    intf, custom_match=lambda e: usb.util.endpoint_direction(e.bEndpointAddress) == usb.util.ENDPOINT_OUT)
ep_in = usb.util.find_descriptor(
    intf, custom_match=lambda e: usb.util.endpoint_direction(e.bEndpointAddress) == usb.util.ENDPOINT_IN)
usb.util.claim_interface(dev, intf)
token = 0x100


def reset():
    for ep in (ep_in, ep_out):
        try:
            dev.clear_halt(ep)
        except usb.core.USBError:
            pass
    dev.ctrl_transfer(0x41, IF_RESET, 0, ifn, None)


def status():
    # bmRequestType = vendor | interface | IN (0xC1)
    r = bytes(dev.ctrl_transfer(0xC1, IF_CMD_STATUS, 0, ifn, 16))
    tok, code, cmd, busy = struct.unpack("<IIBB", r[:10])
    return f"token=0x{tok:x} status={code}({STATUS[code] if code < len(STATUS) else '?'}) cmd=0x{cmd:02x} in_progress={busy}"


def send_cmd(cmd_id, args, length):
    global token
    token += 1
    ep_out.write(struct.pack("<IIBBHI", MAGIC, token, cmd_id, len(args), 0, length) + args.ljust(16, b"\0"), 3000)


def read(addr, size):
    send_cmd(PC_READ, struct.pack("<II", addr, size), size)
    data = bytes(ep_in.read(size, 10000))
    ep_out.write(b"", 3000)
    return data


def write(addr, data):
    send_cmd(PC_WRITE, struct.pack("<II", addr, len(data)), len(data))
    ep_out.write(data, 10000)
    assert len(ep_in.read(64, 3000)) == 0


def expect_error(label, fn):
    try:
        fn()
        print(f"  {label}: 成功してしまった")
    except usb.core.USBError as e:
        print(f"  {label}: USBError({e.errno}, {e.strerror})")
        print(f"    GET_COMMAND_STATUS: {status()}")
        reset()


reset()
send_cmd(PC_EXCLUSIVE_ACCESS, b"\x01", 0)
ep_in.read(64, 3000)

print("== 転送の速さ（0x2001c000から、グローバルメモリのヒープの範囲）")
for chunk in (64, 512, 4096, 65536, 0x60000):
    total = 0x60000  # 384 KB
    buf = os.urandom(total)
    t0 = time.perf_counter()
    for off in range(0, total, chunk):
        write(0x2001C000 + off, buf[off:off + chunk])
    tw = time.perf_counter() - t0
    t0 = time.perf_counter()
    back = b"".join(read(0x2001C000 + off, chunk) for off in range(0, total, chunk))
    tr = time.perf_counter() - t0
    ok = "一致" if back == buf else "不一致"
    print(f"  {chunk:7d} B/コマンド x {total // chunk:5d}: WRITE {total / tw / 1e3:7.1f} kB/s,"
          f" READ {total / tr / 1e3:7.1f} kB/s, {ok}")

send_cmd(PC_EXCLUSIVE_ACCESS, b"\x00", 0)
ep_in.read(64, 3000)
