# 第8章：ファームウェアを Arm と RISC-V の両方でビルドするための環境
# 第7章のイメージ（picotool、Pico SDK 2.3.1、arm-none-eabi-gcc）に、
# Raspberry Pi が配っている RISC-V のツールチェーン（pico-sdk-tools）を足す
FROM pico-tools:2.3.1
ARG RISCV_TOOLCHAIN=https://github.com/raspberrypi/pico-sdk-tools/releases/download/v2.3.1-0/riscv-toolchain-16-x86_64-lin.tar.gz
ADD ${RISCV_TOOLCHAIN} /tmp/riscv-toolchain.tar.gz
RUN mkdir -p /opt/riscv-toolchain \
 && tar -xzf /tmp/riscv-toolchain.tar.gz -C /opt/riscv-toolchain \
 && rm /tmp/riscv-toolchain.tar.gz
ENV PATH=/opt/riscv-toolchain/bin:$PATH
