# SPDX-License-Identifier: MIT
# 第9章のサンプル。pico ドライバを入れた PoCL（build-pico/）で動かす。
cmake_minimum_required(VERSION 3.16)
project(book_ch09 CXX)

find_package(OpenCL REQUIRED)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_options(-Wall -Wextra)

foreach(name 09_buffers 09_speed 09_reopen)
  add_executable(${name} ${name}.cpp)
  target_link_libraries(${name} PRIVATE OpenCL::OpenCL)
endforeach()
