// SPDX-License-Identifier: MIT
// __local と barrier を使う、ワークグループ内の総和。
// 第3章では、POCL_LEAVE_KERNEL_COMPILER_TEMP_FILES=1 で中間ファイルを残し、
// カーネルコンパイラが barrier をどう扱うかを読む。
#include "common.hpp"

static constexpr size_t N = 4096;
static constexpr size_t LOCAL_SIZE = 64;
static constexpr size_t NUM_GROUPS = N / LOCAL_SIZE;

int main()
{
  return book::run([] {
    std::vector<cl_int> in(N), partial(NUM_GROUPS);
    long expected = 0;
    for (size_t i = 0; i < N; i++) {
      in[i] = static_cast<cl_int>(i % 100);
      expected += in[i];
    }

    cl::Platform platform = book::find_platform();
    cl::Device dev = book::find_device(platform);
    cl::Context ctx(dev);
    cl::CommandQueue queue(ctx, dev);

    cl::Buffer buf_in(ctx, CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR,
                      sizeof(cl_int) * N, in.data());
    cl::Buffer buf_partial(ctx, CL_MEM_WRITE_ONLY,
                           sizeof(cl_int) * NUM_GROUPS);

    cl::Program prog = book::build_program(ctx, dev, KERNEL_DIR "/reduce.cl");
    cl::Kernel kernel(prog, "reduce_sum");
    kernel.setArg(0, buf_in);
    kernel.setArg(1, buf_partial);
    // __local の引数は、サイズだけを渡す（clSetKernelArg の値は NULL）
    kernel.setArg(2, cl::Local(sizeof(cl_int) * LOCAL_SIZE));

    // ワークグループのサイズを明示する
    queue.enqueueNDRangeKernel(kernel, cl::NullRange, cl::NDRange(N),
                               cl::NDRange(LOCAL_SIZE));
    queue.enqueueReadBuffer(buf_partial, CL_TRUE, 0,
                            sizeof(cl_int) * NUM_GROUPS, partial.data());

    long sum = 0;
    for (cl_int v : partial)
      sum += v;
    std::printf("sum = %ld, expected = %ld\n", sum, expected);
    std::printf("%s\n", sum == expected ? "OK" : "FAIL");
    return sum == expected ? EXIT_SUCCESS : EXIT_FAILURE;
  });
}
