// SPDX-License-Identifier: MIT
// プラットフォームとデバイスの一覧を表示する（clinfo の縮小版）。
// 第3章では、cl::Platform::get が呼ぶ clGetPlatformIDs が
// ICD ローダーを経て PoCL の lib/CL/clGetPlatformIDs.c に届く様子を追う。
#include "common.hpp"

static const char *type_name(cl_device_type t)
{
  if (t & CL_DEVICE_TYPE_CPU)
    return "CPU";
  if (t & CL_DEVICE_TYPE_GPU)
    return "GPU";
  if (t & CL_DEVICE_TYPE_ACCELERATOR)
    return "ACCELERATOR";
  if (t & CL_DEVICE_TYPE_CUSTOM)
    return "CUSTOM";
  return "UNKNOWN";
}

static void print_device(const cl::Device &dev)
{
  // getInfo は clGetDeviceInfo を呼ぶ
  std::cout << "  Device: " << dev.getInfo<CL_DEVICE_NAME>() << "\n"
            << "    Type:                "
            << type_name(dev.getInfo<CL_DEVICE_TYPE>()) << "\n"
            << "    Version:             " << dev.getInfo<CL_DEVICE_VERSION>()
            << "\n"
            << "    Profile:             " << dev.getInfo<CL_DEVICE_PROFILE>()
            << "\n"
            << "    Compute units:       "
            << dev.getInfo<CL_DEVICE_MAX_COMPUTE_UNITS>() << "\n"
            << "    Max work-group size: "
            << dev.getInfo<CL_DEVICE_MAX_WORK_GROUP_SIZE>() << "\n"
            << "    Global memory:       "
            << dev.getInfo<CL_DEVICE_GLOBAL_MEM_SIZE>() << " bytes\n"
            << "    Max allocation:      "
            << dev.getInfo<CL_DEVICE_MAX_MEM_ALLOC_SIZE>() << " bytes\n"
            << "    Local memory:        "
            << dev.getInfo<CL_DEVICE_LOCAL_MEM_SIZE>() << " bytes\n";
}

int main()
{
  return book::run([] {
    std::vector<cl::Platform> platforms;
    cl::Platform::get(&platforms); // clGetPlatformIDs
    std::cout << "Platforms: " << platforms.size() << "\n";

    for (size_t p = 0; p < platforms.size(); p++) {
      std::cout << "Platform " << p << ": "
                << platforms[p].getInfo<CL_PLATFORM_NAME>() << "\n"
                << "  Version: " << platforms[p].getInfo<CL_PLATFORM_VERSION>()
                << "\n";

      std::vector<cl::Device> devices;
      try {
        platforms[p].getDevices(CL_DEVICE_TYPE_ALL, &devices);
      } catch (const cl::Error &e) {
        if (e.err() == CL_DEVICE_NOT_FOUND)
          continue;
        throw;
      }
      for (const auto &dev : devices)
        print_device(dev);
    }
    return EXIT_SUCCESS;
  });
}
