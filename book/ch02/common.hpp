// SPDX-License-Identifier: MIT
// 第2章のサンプルで共通に使う補助関数
#ifndef BOOK_CH02_COMMON_HPP
#define BOOK_CH02_COMMON_HPP

// Picoのデバイスは OpenCL 3.0（任意の機能なし）として報告する。
// サンプルも OpenCL 3.0 の API を使う。
#define CL_HPP_TARGET_OPENCL_VERSION 300
#define CL_HPP_MINIMUM_OPENCL_VERSION 300
// OpenCLの関数が失敗したら、cl::Error 例外を投げる
#define CL_HPP_ENABLE_EXCEPTIONS
#include <CL/opencl.hpp>

#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace book {

// PoCLのプラットフォーム（名前が "Portable Computing Language"）を探す。
// 見つからなければ最初のプラットフォームを返す。
inline cl::Platform find_platform()
{
  std::vector<cl::Platform> platforms;
  cl::Platform::get(&platforms); // clGetPlatformIDs
  for (const auto &p : platforms) {
    if (p.getInfo<CL_PLATFORM_NAME>().find("Portable Computing Language") !=
        std::string::npos)
      return p;
  }
  return platforms.at(0);
}

// 最初のデバイスを返す。CL_DEVICE_TYPE_ALL を使い、
// CL_DEVICE_TYPE_ACCELERATOR や CUSTOM のデバイスも対象にする。
// どのデバイスを使うかは、環境変数 POCL_DEVICES で選ぶ。
inline cl::Device find_device(const cl::Platform &platform)
{
  std::vector<cl::Device> devices;
  platform.getDevices(CL_DEVICE_TYPE_ALL, &devices); // clGetDeviceIDs
  return devices.at(0);
}

// ファイル全体を文字列として読み込む
inline std::string read_file(const std::string &path)
{
  std::ifstream ifs(path);
  if (!ifs)
    throw std::runtime_error("cannot open " + path);
  std::stringstream ss;
  ss << ifs.rdbuf();
  return ss.str();
}

// カーネルのソースを読み込んでビルドする。失敗したらビルドログを表示する
inline cl::Program build_program(const cl::Context &ctx,
                                 const cl::Device &dev,
                                 const std::string &path)
{
  cl::Program prog(ctx, read_file(path)); // clCreateProgramWithSource
  try {
    prog.build(dev); // clBuildProgram
  } catch (const cl::BuildError &e) {
    for (const auto &log : e.getBuildLog())
      std::cerr << log.second << "\n";
    throw;
  }
  return prog;
}

// main の本体を呼び、OpenCL のエラーを表示する
template <typename F> int run(F body)
{
  try {
    return body();
  } catch (const cl::Error &e) {
    std::cerr << e.what() << " failed: " << e.err() << "\n";
    if (e.err() == CL_PLATFORM_NOT_FOUND_KHR)
      // ICDローダーが、ベンダーの .icd ファイルを1つも見つけられなかった
      std::cerr << "no OpenCL platform "
                   "(check /etc/OpenCL/vendors or OCL_ICD_VENDORS)\n";
    return EXIT_FAILURE;
  } catch (const std::exception &e) {
    std::cerr << e.what() << "\n";
    return EXIT_FAILURE;
  }
}

} // namespace book

#endif
