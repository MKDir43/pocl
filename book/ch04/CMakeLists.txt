# SPDX-License-Identifier: MIT
# 第4章のサンプル。第2章と同じく、PoCLのビルドとは独立にビルドする。
cmake_minimum_required(VERSION 3.16)
project(book_ch04 CXX)

find_package(OpenCL REQUIRED)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_options(-Wall -Wextra)

foreach(name 04_where 04_stack)
  add_executable(${name} ${name}.cpp)
  target_link_libraries(${name} PRIVATE OpenCL::OpenCL)
  # カーネルのソース（*.cl）をソースディレクトリから読む
  target_compile_definitions(${name} PRIVATE
    KERNEL_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
endforeach()
