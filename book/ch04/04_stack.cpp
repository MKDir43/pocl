// SPDX-License-Identifier: MIT
// プライベートの配列が、ワークグループの大きさの上限をどう変えるかを調べる。
// PoCLのドライバが work_group_stack_size を設定していれば、
// CL_KERNEL_WORK_GROUP_SIZE が CL_DEVICE_MAX_WORK_GROUP_SIZE より小さくなる。
#include "../ch02/common.hpp"

int main()
{
  return book::run([] {
    cl::Platform platform = book::find_platform();
    cl::Device dev = book::find_device(platform);
    cl::Context ctx(dev);
    cl::CommandQueue queue(ctx, dev);

    cl::Program prog = book::build_program(ctx, dev, KERNEL_DIR "/stack.cl");
    cl::Kernel kernel(prog, "big_private");
    size_t dev_max = dev.getInfo<CL_DEVICE_MAX_WORK_GROUP_SIZE>();
    size_t kern_max =
        kernel.getWorkGroupInfo<CL_KERNEL_WORK_GROUP_SIZE>(dev);
    std::printf("device: %s\n", dev.getInfo<CL_DEVICE_NAME>().c_str());
    std::printf("CL_DEVICE_MAX_WORK_GROUP_SIZE: %zu\n", dev_max);
    std::printf("CL_KERNEL_WORK_GROUP_SIZE:     %zu\n", kern_max);

    // 上限の大きさのワークグループを1つだけ実行する
    cl::Buffer buf(ctx, CL_MEM_WRITE_ONLY, sizeof(cl_float) * kern_max);
    kernel.setArg(0, buf);
    queue.enqueueNDRangeKernel(kernel, cl::NullRange, cl::NDRange(kern_max),
                               cl::NDRange(kern_max));
    queue.finish();
    std::printf("ran 1 work-group of %zu work-items\n", kern_max);
    return EXIT_SUCCESS;
  });
}
