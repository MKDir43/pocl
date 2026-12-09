#!/usr/bin/env python3
"""本書のファームウェアに、USB でコマンドを送る（pyusb）。

コマンドの形式は pico-firmware/protocol.h のとおり。
  1. 32 バイトのコマンドを bulk OUT で送る
  2. transfer_length が 0 でなければ、データを送るか受け取る
  3. 16 バイトの状態を bulk IN で受け取る
"""
import struct
import sys

import usb.core
import usb.util

VID, PID = 0x1209, 0x0001
EP_OUT, EP_IN = 0x01, 0x82
MAGIC = 0x4C434F50

CMD_REBOOT = 0x02
CMD_WRITE = 0x05
CMD_EXEC = 0x08
CMD_COPY = 0x10
CMD_READ = 0x84
CMD_GET_INFO = 0x8B

COPY_CPU, COPY_DMA = 0, 1

STATUS = {0: "OK", 1: "ERR_MAGIC", 2: "ERR_COMMAND", 3: "ERR_ADDRESS", 4: "ERR_LENGTH", 5: "ERR_FAULT"}

INFO_FIELDS = ("magic protocol_version arch chip_rev clk_sys_hz fw_start fw_used_end fw_limit "
               "stack0_bottom stack0_top stack1_bottom stack1_top code_start code_end "
               "heap_start heap_end local0_start local1_start local_size kstack_size").split()


class PicoError(Exception):
    pass


class PicoDevice:
    def __init__(self, timeout=3000):
        self.dev = usb.core.find(idVendor=VID, idProduct=PID)
        if self.dev is None:
            sys.exit(f"本書のファームウェア（{VID:04x}:{PID:04x}）が見つかりません")
        # バスリセットで、ファームウェアの送受信の状態とデータの PID を初めに戻す
        self.dev.reset()
        self.dev.set_configuration()
        usb.util.claim_interface(self.dev, 0)
        self.timeout = timeout
        self.token = 1

    def command(self, cmd_id, args=(), data=None, in_len=0):
        """コマンドを 1 つ実行し、(状態, 結果の値, 受け取ったデータ) を返す"""
        length = len(data) if data is not None else in_len
        argb = struct.pack(f"<{len(args)}I", *args)
        pkt = struct.pack("<IIBBHI", MAGIC, self.token, cmd_id, len(argb), 0, length) + argb.ljust(16, b"\0")
        self.token += 1
        self.dev.write(EP_OUT, pkt, self.timeout)
        received = b""
        if length:
            if cmd_id & 0x80:
                received = bytes(self.dev.read(EP_IN, length, self.timeout))
            else:
                self.dev.write(EP_OUT, data, self.timeout)
        st = bytes(self.dev.read(EP_IN, 64, self.timeout))
        token, status, result, aux = struct.unpack("<IIII", st)
        if token != self.token - 1:
            raise PicoError(f"token {token} != {self.token - 1}")
        self.aux = aux
        return status, result, received

    def checked(self, *a, **kw):
        status, result, data = self.command(*a, **kw)
        if status:
            raise PicoError(STATUS.get(status, status))
        return result, data

    def info(self):
        _, data = self.checked(CMD_GET_INFO, in_len=4 * len(INFO_FIELDS))
        return dict(zip(INFO_FIELDS, struct.unpack(f"<{len(INFO_FIELDS)}I", data)))

    def read(self, addr, size):
        return self.checked(CMD_READ, (addr, size), in_len=size)[1]

    def write(self, addr, data):
        self.checked(CMD_WRITE, (addr, len(data)), data=data)

    def exec(self, fn, core=0, a0=0, a1=0):
        """fn(a0, a1) を呼び、(状態, 結果の値, aux) を返す"""
        status, result, _ = self.command(CMD_EXEC, (fn, core, a0, a1))
        return status, result, self.aux

    def copy(self, dst, src, size, method=COPY_DMA):
        """デバイスの中でコピーし、かかった時間（マイクロ秒）を返す"""
        return self.checked(CMD_COPY, (dst, src, size, method))[0]

    def reboot_bootsel(self):
        self.checked(CMD_REBOOT)
