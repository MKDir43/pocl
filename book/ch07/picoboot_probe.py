#!/usr/bin/env python3
"""誤ったPICOBOOTのコマンドが、どう返るかを調べる（RP2350データシート 5.6.4、5.6.5）。"""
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
    name = STATUS[code] if code < len(STATUS) else "?"
    return f"token=0x{tok:x} status={code} ({name}) cmd=0x{cmd:02x}"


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
    print(label)
    try:
        fn()
        print("  -> 成功してしまった")
    except usb.core.USBError as e:
        print(f"  -> USBError({e.errno}, {e.strerror})")
        print(f"  -> GET_COMMAND_STATUS: {status()}")
        reset()


reset()
send_cmd(PC_EXCLUSIVE_ACCESS, b"\x01", 0)
ep_in.read(64, 3000)

print("== 正しいコマンドの後のGET_COMMAND_STATUS")
read(0x00000010, 4)
print(f"READ 0x00000010 +4\n  -> {status()}")

print("== 誤ったコマンド")
expect_error("READ  0x20081ff0 +32  SRAMの終わりをまたぐ", lambda: read(0x20081FF0, 32))
expect_error("WRITE 0x00000010 +4   ROMへの書き込み", lambda: write(0x00000010, b"\0\0\0\0"))
expect_error("READ  0x40000000 +4   周辺回路", lambda: read(0x40000000, 4))

send_cmd(PC_EXCLUSIVE_ACCESS, b"\x00", 0)
ep_in.read(64, 3000)
