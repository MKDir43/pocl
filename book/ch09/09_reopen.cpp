// SPDX-License-Identifier: MIT
// コンテキストを作って使い、全て解放してから、もう一度作る。
// POCL_ENABLE_UNINIT=1 なら、コンテキストが 0 個のときの
// clUnloadPlatformCompiler で、PoCL がドライバの uninit を呼ぶ。
// 次のコンテキストを作るときには、reinit を呼ぶ。
// 引数の秒数だけ、2 回の間で待つ。その間に、別のプロセスが Pico 2 を使えるかを試す。
#include "../ch02/common.hpp"

#include <chrono>
#include <cstdlib>
#include <thread>

static void round_trip(const cl::Device &dev, int round)
{
  cl::Context ctx(dev);
  cl::CommandQueue queue(ctx, dev);
  cl_int in = 1234 + round, out = 0;
  cl::Buffer buf(ctx, CL_MEM_READ_WRITE, sizeof(cl_int));
  queue.enqueueWriteBuffer(buf, CL_TRUE, 0, sizeof(in), &in);
  queue.enqueueReadBuffer(buf, CL_TRUE, 0, sizeof(out), &out);
  std::cout << "round " << round << ": wrote " << in << ", read " << out
            << "\n";
} // ここで、バッファ、キュー、コンテキストが解放される

int main(int argc, char **argv)
{
  std::cout << std::unitbuf;
  int wait_s = argc > 1 ? std::atoi(argv[1]) : 0;
  return book::run([&] {
    cl::Platform platform = book::find_platform();
    cl::Device dev = book::find_device(platform);
    round_trip(dev, 1);
    platform.unloadCompiler(); // clUnloadPlatformCompiler
    std::cout << "waiting " << wait_s << " s\n";
    std::this_thread::sleep_for(std::chrono::seconds(wait_s));
    round_trip(dev, 2);
    return 0;
  });
}
