/* SPDX-License-Identifier: MIT */
/* 4 KBのプライベートの配列を持つカーネル。
 * PoCLは、1つのワークアイテムが使うスタックの量を見積もり、
 * ワークグループの大きさの上限（CL_KERNEL_WORK_GROUP_SIZE）を決める。 */
__kernel void big_private(__global float *out)
{
  float buf[1024];
  size_t gid = get_global_id(0);

  for (int i = 0; i < 1024; i++)
    buf[i] = (float)(gid + i);
  float s = 0.0f;
  for (int i = 0; i < 1024; i++)
    s += buf[(i * 7) & 1023];
  out[gid] = s;
}
