# SPDX-License-Identifier: MIT
# 第9章：pico ドライバを入れた PoCL をビルドし、Pico 2 と USB で通信するイメージ。
# 第4章のイメージ（book/ch04/docker/Dockerfile）から CUDA を除き、libusb を足したもの。
# 最初の 2 つの RUN は第4章と同じ内容なので、同じ UBUNTU_MIRROR を渡せば、
# 第4章でビルドした層をそのまま使える。
FROM ubuntu:24.04
ENV DEBIAN_FRONTEND=noninteractive

ARG UBUNTU_MIRROR=
RUN if [ -n "${UBUNTU_MIRROR}" ]; then \
      sed -i "s|http://archive.ubuntu.com/ubuntu|${UBUNTU_MIRROR}|" \
        /etc/apt/sources.list.d/ubuntu.sources; \
    fi

ARG LLVM_VERSION=20
RUN apt-get update && apt-get install -y --no-install-recommends \
      ca-certificates wget gdb \
      build-essential cmake ninja-build git pkg-config \
      python3-dev libpython3-dev zlib1g-dev libxml2-dev libhwloc-dev \
      clang-${LLVM_VERSION} llvm-${LLVM_VERSION} llvm-${LLVM_VERSION}-dev \
      libclang-${LLVM_VERSION}-dev \
      libclang-cpp${LLVM_VERSION} libclang-cpp${LLVM_VERSION}-dev \
      ocl-icd-libopencl1 ocl-icd-dev ocl-icd-opencl-dev opencl-headers \
      opencl-clhpp-headers clinfo \
 && rm -rf /var/lib/apt/lists/*

# pico ドライバが使う libusb と、機器を確かめる lsusb
RUN apt-get update && apt-get install -y --no-install-recommends \
      libusb-1.0-0-dev usbutils \
 && rm -rf /var/lib/apt/lists/*
