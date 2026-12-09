# 第7章：Pico 2に低レイヤのコマンドで触るための環境
# picotoolとPico SDKを、本書が使う版（2.3.1）でビルドして入れる
FROM ubuntu:24.04
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
      build-essential cmake ninja-build pkg-config git ca-certificates \
      python3 python3-usb libusb-1.0-0-dev usbutils xxd \
      gcc-arm-none-eabi libnewlib-arm-none-eabi libstdc++-arm-none-eabi-newlib \
    && rm -rf /var/lib/apt/lists/*

ARG SDK_VERSION=2.3.1
RUN git clone -q --depth 1 --branch ${SDK_VERSION} https://github.com/raspberrypi/pico-sdk.git /opt/pico-sdk \
 && git -C /opt/pico-sdk submodule update -q --init --depth 1 lib/tinyusb \
 && git clone -q --depth 1 --branch ${SDK_VERSION} https://github.com/raspberrypi/picotool.git /tmp/picotool \
 && cmake -S /tmp/picotool -B /tmp/picotool/build -G Ninja -DPICO_SDK_PATH=/opt/pico-sdk -DCMAKE_BUILD_TYPE=Release \
 && cmake --build /tmp/picotool/build \
 && cmake --install /tmp/picotool/build \
 && rm -rf /tmp/picotool
ENV PICO_SDK_PATH=/opt/pico-sdk
