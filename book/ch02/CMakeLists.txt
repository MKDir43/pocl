# SPDX-License-Identifier: MIT
# 第2章のサンプル。PoCLのビルドとは独立にビルドする。
# ICDローダー（libOpenCL.so）にリンクし、PoCLはICD経由で読み込む。
# OpenCLのC++ API（CL/opencl.hpp）を使う。
cmake_minimum_required(VERSION 3.16)
project(book_ch02 CXX)

find_package(OpenCL REQUIRED)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_options(-Wall -Wextra)

foreach(name 01_query 02_vecadd 03_reduce)
  add_executable(${name} ${name}.cpp)
  target_link_libraries(${name} PRIVATE OpenCL::OpenCL)
  # カーネルのソース（*.cl）をソースディレクトリから読む
  target_compile_definitions(${name} PRIVATE
    KERNEL_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
endforeach()
