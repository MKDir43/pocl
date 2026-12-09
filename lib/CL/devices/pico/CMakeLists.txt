# SPDX-License-Identifier: MIT
# Raspberry Pi Pico 2（RP2350）の PoCL ドライバ。
# ENABLE_PICO=ON のときに、トップレベルの CMakeLists.txt から読まれる。

add_pocl_device_library("pocl-devices-pico" pico.c pico.h pico_usb.c pico_usb.h)

# ファームウェアと共有するコマンドの形式（pico-firmware/protocol.h）
target_include_directories("pocl-devices-pico" PRIVATE
  "${CMAKE_SOURCE_DIR}/pico-firmware")

# libusb のヘッダとライブラリ。libpocl に組み込むときは、
# 上の階層の CMakeLists.txt が libpocl にリンクする
target_link_libraries("pocl-devices-pico" PRIVATE PkgConfig::LIBUSB)
