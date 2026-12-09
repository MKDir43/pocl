// SPDX-License-Identifier: MIT
// pico ドライバで、バッファの操作を一通り確かめる。
// 書き込み、読み出し、デバイスの中のコピー、埋める、マップ、サブバッファ、
// 矩形の読み出しを、ホストで計算した値と比べる。
// POCL_DEBUG=memory を付けると、ドライバが SRAM を割り当てる時点が分かる。
#include "../ch02/common.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>

static constexpr size_t N = 16384; // int の数（64 KB）
static constexpr size_t BYTES = N * sizeof(cl_int);

static void check(const char *what, bool ok)
{
  std::cout << "  " << what << ": " << (ok ? "OK" : "NG") << "\n";
  if (!ok)
    throw std::runtime_error(what);
}

int main()
{
  std::cout << std::unitbuf; // PoCL のメッセージ（標準エラー）と順番をそろえる
  return book::run([] {
    cl::Platform platform = book::find_platform();
    cl::Device dev = book::find_device(platform);
    cl::Context ctx(dev);
    cl::CommandQueue queue(ctx, dev);
    std::cout << "device: " << dev.getInfo<CL_DEVICE_NAME>() << "\n";

    std::vector<cl_int> host(N), out(N);
    for (size_t i = 0; i < N; i++)
      host[i] = (cl_int)(i * 3 + 1);

    // a はホストの値で初期化する。b は中身なし
    std::cout << "create a (COPY_HOST_PTR) and b\n";
    cl::Buffer a(ctx, CL_MEM_READ_WRITE | CL_MEM_COPY_HOST_PTR, BYTES,
                 host.data());
    cl::Buffer b(ctx, CL_MEM_READ_WRITE, BYTES);

    std::cout << "copy a -> b, read b\n";
    queue.enqueueCopyBuffer(a, b, 0, 0, BYTES);
    queue.enqueueReadBuffer(b, CL_TRUE, 0, BYTES, out.data());
    check("copy", out == host);

    std::cout << "fill b[1024..3071] with 0x5a5a5a5a\n";
    queue.enqueueFillBuffer(b, (cl_int)0x5a5a5a5a, 4096, 8192);
    queue.enqueueReadBuffer(b, CL_TRUE, 0, BYTES, out.data());
    std::vector<cl_int> expect = host;
    for (size_t i = 1024; i < 3072; i++)
      expect[i] = 0x5a5a5a5a;
    check("fill", out == expect);

    std::cout << "copy 1001 bytes from a+1 to b+3 (not 4-byte aligned)\n";
    queue.enqueueCopyBuffer(a, b, 1, 3, 1001);
    queue.enqueueReadBuffer(b, CL_TRUE, 0, BYTES, out.data());
    std::memcpy((char *)expect.data() + 3, (char *)host.data() + 1, 1001);
    check("unaligned copy", out == expect);

    std::cout << "map b for writing, unmap, read b\n";
    auto *p = (cl_int *)queue.enqueueMapBuffer(
      b, CL_TRUE, CL_MAP_WRITE_INVALIDATE_REGION, 0, BYTES);
    for (size_t i = 0; i < N; i++)
      p[i] = (cl_int)(N - i);
    queue.enqueueUnmapMemObject(b, p);
    queue.enqueueReadBuffer(b, CL_TRUE, 0, BYTES, out.data());
    bool ok = true;
    for (size_t i = 0; i < N; i++)
      ok &= out[i] == (cl_int)(N - i);
    check("map", ok);

    std::cout << "sub-buffer of a at 4096, read it\n";
    cl_buffer_region region = {4096, 4096};
    cl::Buffer sub =
      a.createSubBuffer(CL_MEM_READ_WRITE, CL_BUFFER_CREATE_TYPE_REGION,
                        &region);
    std::vector<cl_int> sub_out(1024);
    queue.enqueueReadBuffer(sub, CL_TRUE, 0, 4096, sub_out.data());
    check("sub-buffer",
          std::equal(sub_out.begin(), sub_out.end(), host.begin() + 1024));

    std::cout << "read a 16 x 4 block of a (row pitch 256 bytes)\n";
    std::array<cl::size_type, 3> origin = {32, 2, 0}, host_origin = {0, 0, 0},
                                 rect = {16, 4, 1};
    std::vector<uint8_t> block(16 * 4);
    queue.enqueueReadBufferRect(a, CL_TRUE, origin, host_origin, rect, 256, 0,
                                16, 0, block.data());
    ok = true;
    for (size_t y = 0; y < 4; y++)
      ok &= std::memcmp(&block[y * 16],
                        (char *)host.data() + (2 + y) * 256 + 32, 16) == 0;
    check("read rect", ok);

    // 384 KB のヒープに、128 KB を 3 つ。a と b の 128 KB が先にあるので、
    // 3 つ目は割り当てられない。clCreateBuffer は成功し、enqueue で失敗する
    std::cout << "create three 128 KB buffers\n";
    std::vector<cl::Buffer> big;
    std::vector<uint8_t> zero(128 * 1024);
    for (int i = 0; i < 3; i++) {
      big.emplace_back(ctx, CL_MEM_READ_WRITE, zero.size());
      try {
        queue.enqueueWriteBuffer(big.back(), CL_TRUE, 0, zero.size(),
                                 zero.data());
        std::cout << "  write big[" << i << "]: OK\n";
      } catch (const cl::Error &e) {
        std::cout << "  write big[" << i << "]: " << e.what() << " "
                  << e.err() << "\n";
      }
    }
    return 0;
  });
}
