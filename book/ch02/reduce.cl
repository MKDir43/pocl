/* SPDX-License-Identifier: MIT */
/* ワークグループごとに in の総和を求め、partial[グループ番号] に書く。
 * ワークグループのサイズは2のべき乗とする。
 * barrier() で、全ワークアイテムが scratch に書き終えるのを待つ。 */
__kernel void reduce_sum(__global const int *in, __global int *partial,
                         __local int *scratch)
{
  size_t lid = get_local_id(0);
  size_t lsize = get_local_size(0);

  scratch[lid] = in[get_global_id(0)];
  barrier(CLK_LOCAL_MEM_FENCE);

  for (size_t s = lsize / 2; s > 0; s >>= 1) {
    if (lid < s)
      scratch[lid] += scratch[lid + s];
    barrier(CLK_LOCAL_MEM_FENCE);
  }

  if (lid == 0)
    partial[get_group_id(0)] = scratch[0];
}
