// SPDX-License-Identifier: MIT
// OpenCLの4つのメモリ領域が、デバイスのどこに置かれるかを調べる。
// カーネル where が、ワークグループごとに変数のアドレスを記録する。
// 第4章では、ドライバごとに結果を比べる。
#include "../ch02/common.hpp"

#include <cinttypes>

static constexpr size_t NUM_GROUPS = 8;
static constexpr size_t LOCAL_SIZE = 4;
static constexpr size_t NUM_FIELDS = 4;

int main()
{
  return book::run([] {
    cl::Platform platform = book::find_platform();
    cl::Device dev = book::find_device(platform);
    cl::Context ctx(dev);
    cl::CommandQueue queue(ctx, dev);

    bool local_is_local =
        dev.getInfo<CL_DEVICE_LOCAL_MEM_TYPE>() == CL_LOCAL;
    std::printf("device: %s\n", dev.getInfo<CL_DEVICE_NAME>().c_str());
    std::printf("local memory: %s, %" PRIu64 " bytes\n",
                local_is_local ? "CL_LOCAL" : "CL_GLOBAL",
                static_cast<uint64_t>(dev.getInfo<CL_DEVICE_LOCAL_MEM_SIZE>()));

    std::vector<cl_ulong> out(NUM_GROUPS * NUM_FIELDS);
    cl::Buffer buf(ctx, CL_MEM_WRITE_ONLY, sizeof(cl_ulong) * out.size());

    cl::Program prog = book::build_program(ctx, dev, KERNEL_DIR "/where.cl");
    cl::Kernel kernel(prog, "where");
    kernel.setArg(0, buf);
    kernel.setArg(1, cl::Local(sizeof(cl_int) * LOCAL_SIZE));

    queue.enqueueNDRangeKernel(kernel, cl::NullRange,
                               cl::NDRange(NUM_GROUPS * LOCAL_SIZE),
                               cl::NDRange(LOCAL_SIZE));
    queue.enqueueReadBuffer(buf, CL_TRUE, 0, sizeof(cl_ulong) * out.size(),
                            out.data());

    std::printf("group %14s %14s %14s %14s\n", "global", "local(arg)",
                "local(auto)", "private");
    for (size_t g = 0; g < NUM_GROUPS; g++) {
      const cl_ulong *p = &out[g * NUM_FIELDS];
      std::printf("%5zu %#14" PRIx64 " %#14" PRIx64 " %#14" PRIx64
                  " %#14" PRIx64 "\n",
                  g, static_cast<uint64_t>(p[0]), static_cast<uint64_t>(p[1]),
                  static_cast<uint64_t>(p[2]), static_cast<uint64_t>(p[3]));
    }
    return EXIT_SUCCESS;
  });
}
