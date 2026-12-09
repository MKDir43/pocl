#!/usr/bin/env python3
"""PICOBOOTの32バイトのコマンドを、picotoolを使わずに直接送る。

RP2350データシート 5.6 USB PICOBOOT interface に従う。
  - READ  (0x84): ROMの0x10番地から4バイト（'M', 'u', 0x02, バージョン）
  - WRITE (0x05): SRAMの各領域の先頭と末尾に印を書き、READで読み戻す
"""
import struct
import sys

import usb.core
import usb.util

MAGIC = 0x431FD10B
PC_EXCLUSIVE_ACCESS = 0x01
PC_WRITE = 0x05
PC_READ = 0x84
IF_RESET = 0x41

dev = usb.core.find(idVendor=0x2E8A, idProduct=0x000F)
if dev is None:
    sys.exit("BOOTSELモードのRP2350（2e8a:000f）が見つかりません")

cfg = dev.get_active_configuration()
intf = usb.util.find_descriptor(cfg, bInterfaceClass=0xFF, bInterfaceSubClass=0, bInterfaceProtocol=0)
ep_out = usb.util.find_descriptor(
    intf, custom_match=lambda e: usb.util.endpoint_direction(e.bEndpointAddress) == usb.util.ENDPOINT_OUT)
ep_in = usb.util.find_descriptor(
    intf, custom_match=lambda e: usb.util.endpoint_direction(e.bEndpointAddress) == usb.util.ENDPOINT_IN)
print(f"interface {intf.bInterfaceNumber}: OUT 0x{ep_out.bEndpointAddress:02x}, IN 0x{ep_in.bEndpointAddress:02x}")

if dev.is_kernel_driver_active(intf.bInterfaceNumber):
    dev.detach_kernel_driver(intf.bInterfaceNumber)
usb.util.claim_interface(dev, intf)
# INTERFACE_RESET: bmRequestType = vendor | interface | OUT (0x41)
dev.ctrl_transfer(0x41, IF_RESET, 0, intf.bInterfaceNumber, None)

token = 1
verbose = True


def send_cmd(cmd_id, args, transfer_length):
    global token
    pkt = struct.pack("<IIBBHI", MAGIC, token, cmd_id, len(args), 0, transfer_length) + args.ljust(16, b"\0")
    assert len(pkt) == 32
    if verbose:
        print(f"  cmd  {pkt[:16].hex(' ')}")
        print(f"       {pkt[16:].hex(' ')}")
    token += 1
    ep_out.write(pkt, timeout=3000)


def ack_in():
    # データの向きがOUTか、データがないコマンドは、空のINパケットで完了する
    data = ep_in.read(64, timeout=3000)
    assert len(data) == 0, data


def ack_out():
    # データの向きがINのコマンドは、空のOUTパケットで完了する
    ep_out.write(b"", timeout=3000)


def exclusive(on):
    send_cmd(PC_EXCLUSIVE_ACCESS, bytes([1 if on else 0]), 0)
    ack_in()


def read(addr, size):
    send_cmd(PC_READ, struct.pack("<II", addr, size), size)
    data = bytes(ep_in.read(size, timeout=3000))
    ack_out()
    return data


def write(addr, data):
    send_cmd(PC_WRITE, struct.pack("<II", addr, len(data)), len(data))
    ep_out.write(data, timeout=3000)
    ack_in()


print("== READ ROM 0x00000010 (4 bytes)")
rom = read(0x00000010, 4)
print(f"  data {rom.hex(' ')}  -> {rom[:2]!r}, 0x{rom[2]:02x}, version {rom[3]}")

print("== WRITE/READ SRAM (first and last 16 bytes of each region)")
regions = [
    ("firmware", 0x20000000, 0x20010000),
    ("core0 stack", 0x20010000, 0x20014000),
    ("kernel code", 0x20014000, 0x2001C000),
    ("global heap", 0x2001C000, 0x2007C000),
    ("core1 stack", 0x2007C000, 0x20080000),
    ("core0 local (SRAM8)", 0x20080000, 0x20081000),
    ("core1 local (SRAM9)", 0x20081000, 0x20082000),
]
verbose = False
exclusive(True)
ok = True
for name, lo, hi in regions:
    for addr in (lo, hi - 16):
        pat = struct.pack("<IIII", addr, ~addr & 0xFFFFFFFF, 0x600DC0DE, token)
        write(addr, pat)
        back = read(addr, 16)
        match = back == pat
        ok &= match
        print(f"  {name:20s} 0x{addr:08x}  {'OK' if match else 'NG ' + back.hex()}")
exclusive(False)
print("SRAM regions:", "all OK" if ok else "MISMATCH")
