// SPDX-License-Identifier: MIT
// Vector Add。第3章では、このプログラムを題材に以下を追う。
//  - オブジェクトの生存期間     POCL_DEBUG=refcounts
//  - バッファの確保のタイミング POCL_DEBUG=memory
//  - コマンドとイベントの流れ   POCL_DEBUG=events
// POCL_DEVICES=cpu-minimal と POCL_DEVICES=cpu で、enqueue直後の
// イベントの状態が変わることも確かめる。
//
// C++ API のオブジェクトは、デストラクタで clRelease* を呼ぶ。
// ローカル変数は宣言と逆の順に破棄されるため、作成と逆の順に解放される。
#include "common.hpp"

static constexpr cl_uint N = 1024;

static const char *status_name(cl_int s)
{
  switch (s) {
  case CL_QUEUED:
    return "QUEUED";
  case CL_SUBMITTED:
    return "SUBMITTED";
  case CL_RUNNING:
    return "RUNNING";
  case CL_COMPLETE:
    return "COMPLETE";
  default:
    return s < 0 ? "ERROR" : "UNKNOWN";
  }
}

static void print_status(const char *label, const cl::Event &ev)
{
  // clGetEventInfo
  cl_int s = ev.getInfo<CL_EVENT_COMMAND_EXECUTION_STATUS>();
  std::printf("  %-8s %s\n", label, status_name(s));
}

int main()
{
  return book::run([] {
    std::vector<float> a(N), b(N), c(N, 0.0f);
    for (cl_uint i = 0; i < N; i++) {
      a[i] = static_cast<float>(i);
      b[i] = static_cast<float>(2 * i);
    }

    // 1. プラットフォーム、デバイス、コンテキスト、コマンドキュー
    cl::Platform platform = book::find_platform();
    cl::Device dev = book::find_device(platform);
    cl::Context ctx(dev);              // clCreateContext
    cl::CommandQueue queue(ctx, dev);  // clCreateCommandQueueWithProperties

    // 2. バッファ。PoCLは、この時点ではデバイスのメモリを確保しない
    const size_t bytes = sizeof(float) * N;
    cl::Buffer buf_a(ctx, CL_MEM_READ_ONLY, bytes);  // clCreateBuffer
    cl::Buffer buf_b(ctx, CL_MEM_READ_ONLY, bytes);
    cl::Buffer buf_c(ctx, CL_MEM_WRITE_ONLY, bytes);

    // 3. プログラムとカーネル
    cl::Program prog = book::build_program(ctx, dev, KERNEL_DIR "/vecadd.cl");
    cl::Kernel kernel(prog, "vecadd"); // clCreateKernel
    kernel.setArg(0, buf_a);           // clSetKernelArg
    kernel.setArg(1, buf_b);
    kernel.setArg(2, buf_c);
    kernel.setArg(3, N);

    // 4. コマンドの投入。全て非ブロッキングで投入し、イベントで依存をつなぐ
    std::vector<cl::Event> ev_write(2);
    cl::Event ev_kernel, ev_read;
    queue.enqueueWriteBuffer(buf_a, CL_FALSE, 0, bytes, a.data(), nullptr,
                             &ev_write[0]); // clEnqueueWriteBuffer
    queue.enqueueWriteBuffer(buf_b, CL_FALSE, 0, bytes, b.data(), nullptr,
                             &ev_write[1]);
    queue.enqueueNDRangeKernel(kernel, cl::NullRange, cl::NDRange(N),
                               cl::NullRange, &ev_write,
                               &ev_kernel); // clEnqueueNDRangeKernel
    std::vector<cl::Event> wait_kernel{ev_kernel};
    queue.enqueueReadBuffer(buf_c, CL_FALSE, 0, bytes, c.data(), &wait_kernel,
                            &ev_read); // clEnqueueReadBuffer

    std::printf("after enqueue:\n");
    print_status("write a", ev_write[0]);
    print_status("write b", ev_write[1]);
    print_status("kernel", ev_kernel);
    print_status("read c", ev_read);

    // 5. 投入したコマンドの実行を促し、全ての完了を待つ
    queue.flush();  // clFlush
    queue.finish(); // clFinish

    std::printf("after clFinish:\n");
    print_status("read c", ev_read);

    // 6. 結果の確認
    for (cl_uint i = 0; i < N; i++) {
      if (c[i] != a[i] + b[i]) {
        std::printf("mismatch at %u: %f != %f\n", i, c[i], a[i] + b[i]);
        std::printf("FAIL\n");
        return EXIT_FAILURE;
      }
    }
    std::printf("OK\n");
    return EXIT_SUCCESS;
    // 7. ここでローカル変数が破棄され、clRelease* が呼ばれる
  });
}
