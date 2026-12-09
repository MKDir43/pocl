# SPDX-License-Identifier: MIT
# 第4章：cuda のドライバを含めて PoCL 7.2 をビルドするための環境。
# NVIDIA のドライバはホストのものを使い、コンテナには CUDA Toolkit だけを入れる。
# ビルドと実行の手順は ../README.md を参照。
FROM ubuntu:24.04
ENV DEBIAN_FRONTEND=noninteractive

# 近くのミラーを使う場合に指定する（例：http://jp.archive.ubuntu.com/ubuntu）
ARG UBUNTU_MIRROR=
RUN if [ -n "${UBUNTU_MIRROR}" ]; then \
      sed -i "s|http://archive.ubuntu.com/ubuntu|${UBUNTU_MIRROR}|" \
        /etc/apt/sources.list.d/ubuntu.sources; \
    fi

# 第2章と同じパッケージ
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

# CUDA Toolkit（nvcc、libdevice、cuda.h、libcudart）
ARG CUDA_PKG=12-9
RUN wget -q https://developer.download.nvidia.com/compute/cuda/repos/ubuntu2404/x86_64/cuda-keyring_1.1-1_all.deb \
 && dpkg -i cuda-keyring_1.1-1_all.deb && rm cuda-keyring_1.1-1_all.deb \
 && apt-get update && apt-get install -y --no-install-recommends \
      cuda-nvcc-${CUDA_PKG} cuda-cudart-dev-${CUDA_PKG} \
      cuda-driver-dev-${CUDA_PKG} \
 && rm -rf /var/lib/apt/lists/*
ENV PATH=/usr/local/cuda/bin:${PATH}
