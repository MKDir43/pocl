# SPDX-License-Identifier: MIT
# PoCL の pico ドライバのファームウェア（Pico 2、SRAM だけで動く）
cmake_minimum_required(VERSION 3.13)
set(PICO_BOARD pico2)
include(pico_sdk_import.cmake)
project(pocl_pico_fw C CXX ASM)
pico_sdk_init()

add_executable(pocl_pico_fw main.c usb_dev.c exec.c copy.c)
# カーネルを呼ぶ部分と例外ハンドラだけは、アーキテクチャごとにアセンブリで書く
if(PICO_PLATFORM STREQUAL "rp2350-riscv")
  target_sources(pocl_pico_fw PRIVATE exec_riscv.S)
else()
  target_sources(pocl_pico_fw PRIVATE exec_arm.S)
endif()
target_include_directories(pocl_pico_fw PRIVATE ${CMAKE_CURRENT_LIST_DIR})
target_link_libraries(pocl_pico_fw
  pico_runtime pico_multicore hardware_clocks hardware_dma hardware_timer hardware_irq hardware_resets hardware_sync
  pico_bootrom)

# フラッシュを使わず、SRAM に置いて SRAM から実行する（第 7 章）
pico_set_binary_type(pocl_pico_fw no_flash)

# SRAM の割り当てを memmap.h から読み、SDK のリンカスクリプトの変数に渡す
file(STRINGS memmap.h _defs REGEX "^#define POCL_PICO_[A-Z0-9_]+ 0x[0-9a-f]+u")
foreach(_line ${_defs})
  string(REGEX REPLACE "^#define (POCL_PICO_[A-Z0-9_]+) (0x[0-9a-f]+)u.*" "\\1;\\2" _kv "${_line}")
  list(GET _kv 0 _name)
  list(GET _kv 1 _value)
  set(${_name} ${_value})
endforeach()
# RAM：ファームウェアの機械語、データ、bss
pico_set_linker_script_var(pocl_pico_fw RAM_ORIGIN ${POCL_PICO_FW_START})
pico_set_linker_script_var(pocl_pico_fw RAM_LENGTH ${POCL_PICO_FW_SIZE})
# SCRATCH_Y：core0 のファームウェアのスタック。SCRATCH_X：core1 のファームウェアのスタック。
# SDK の既定は、SRAM8 と SRAM9 をこの 2 つに使う。本書では、ローカルメモリに空けておく。
# 各コアの 16 KB のうち、リンカに渡すのは下の 4 KB だけ。上の 12 KB はカーネルのスタック（exec.c）
pico_set_linker_script_var(pocl_pico_fw SCRATCH_Y_ORIGIN ${POCL_PICO_STACK0_START})
pico_set_linker_script_var(pocl_pico_fw SCRATCH_Y_LENGTH ${POCL_PICO_FWSTACK_SIZE})
pico_set_linker_script_var(pocl_pico_fw SCRATCH_X_ORIGIN ${POCL_PICO_STACK1_START})
pico_set_linker_script_var(pocl_pico_fw SCRATCH_X_LENGTH ${POCL_PICO_FWSTACK_SIZE})
# スタックの大きさ。リンカは、この大きさの領域を SCRATCH_Y と SCRATCH_X に確保する
target_compile_definitions(pocl_pico_fw PRIVATE
  PICO_STACK_SIZE=${POCL_PICO_FWSTACK_SIZE}
  PICO_CORE1_STACK_SIZE=${POCL_PICO_FWSTACK_SIZE})

pico_add_extra_outputs(pocl_pico_fw)
target_link_options(pocl_pico_fw PRIVATE "LINKER:--print-memory-usage")
