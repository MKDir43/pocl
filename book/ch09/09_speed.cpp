// SPDX-License-Identifier: MIT
// OpenCL の API で、pico ドライバの転送の速さを測る。
// 第 8 章の fw_speed.py と同じく、384 KB を、1 回の大きさを変えて読み書きする。
// 続けて、デバイスの中のコピーにかかる時間を、イベントの時刻で測る。
#include "../ch02/common.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>

static constexpr size_t TOTAL = 384 * 1024;

template <typename F> static double seconds(F body)
{
  auto t0 = std::chrono::steady_clock::now();
  body();
  auto t1 = std::chrono::steady_clock::now();
  return std::chrono::duration<double>(t1 - t0).count();
}

// コマンドのキューに入ってから、終わるまでの時間（マイクロ秒）
static double event_us(const cl::Event &ev)
{
  return (ev.getProfilingInfo<CL_PROFILING_COMMAND_END>() -
          ev.getProfilingInfo<CL_PROFILING_COMMAND_QUEUED>()) /
         1000.0;
}

int main()
{
  return book::run([] {
    cl::Platform platform = book::find_platform();
    cl::Device dev = book::find_device(platform);
    cl::Context ctx(dev);
    cl::CommandQueue queue(ctx, dev, CL_QUEUE_PROFILING_ENABLE);
    std::cout << "device: " << dev.getInfo<CL_DEVICE_NAME>() << "\n";

    std::vector<uint8_t> host(TOTAL), back(TOTAL);
    for (size_t i = 0; i < TOTAL; i++)
      host[i] = (uint8_t)(i * 7);

    {
      // ヒープの全体（384 KB）を 1 つのバッファにする
      cl::Buffer buf(ctx, CL_MEM_READ_WRITE, TOTAL);
      std::printf("%8s %8s %12s %12s\n", "size", "commands", "write kB/s",
                  "read kB/s");
      for (size_t size : {64, 512, 4096, 65536, (int)TOTAL}) {
        size_t n = TOTAL / size;
        double tw = seconds([&] {
          for (size_t i = 0; i < n; i++)
            queue.enqueueWriteBuffer(buf, CL_TRUE, i * size, size,
                                     &host[i * size]);
        });
        double tr = seconds([&] {
          for (size_t i = 0; i < n; i++)
            queue.enqueueReadBuffer(buf, CL_TRUE, i * size, size,
                                    &back[i * size]);
        });
        if (back != host)
          throw std::runtime_error("read back differs");
        std::printf("%8zu %8zu %12.0f %12.0f\n", size, n, TOTAL / 1000.0 / tw,
                    TOTAL / 1000.0 / tr);
      }
    }

    // デバイスの中のコピー。192 KB のバッファを 2 つ。
    // 最後の 1 つは、第 8 章と同じく、読み出し元だけを 1 バイトずらす
    const size_t half = TOTAL / 2;
    cl::Buffer src(ctx, CL_MEM_READ_WRITE, half), dst(ctx, CL_MEM_READ_WRITE, half);
    queue.enqueueWriteBuffer(src, CL_TRUE, 0, half, host.data());
    struct Case { const char *name; size_t dst_off, src_off, size; };
    for (const Case &c : {Case{"192 KB", 0, 0, half}, Case{"64 KB", 0, 0, 65536},
                          Case{"64 KB, src+1", 0, 1, 65536}}) {
      double best = 1e30;
      for (int r = 0; r < 5; r++) {
        cl::Event ev;
        queue.enqueueCopyBuffer(src, dst, c.src_off, c.dst_off, c.size, nullptr,
                                &ev);
        ev.wait();
        best = std::min(best, event_us(ev));
      }
      queue.enqueueReadBuffer(dst, CL_TRUE, c.dst_off, c.size, back.data());
      if (!std::equal(back.begin(), back.begin() + c.size,
                      host.begin() + c.src_off))
        throw std::runtime_error("copy differs");
      std::printf("copy %-13s %6.0f us (best of 5)\n", c.name, best);
    }
    return 0;
  });
}
