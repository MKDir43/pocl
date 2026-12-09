/* SPDX-License-Identifier: MIT */
/* ワークグループごとに、4つのメモリ領域に置いた変数のアドレスを
 * out[グループ番号 * 4 + 0〜3] に書く。
 *   0: グローバル（out自身）
 *   1: ローカル（引数で受け取ったもの）
 *   2: ローカル（カーネルの中で宣言したもの）
 *   3: プライベート（ワークアイテムの変数） */
__kernel void where(__global ulong *out, __local int *arg_local)
{
  __local int auto_local[16];
  int priv;
  size_t lid = get_local_id(0);

  arg_local[lid] = (int)lid;
  auto_local[lid] = (int)lid;
  if (lid == 0) {
    __global ulong *p = out + get_group_id(0) * 4;
    p[0] = (ulong)out;
    p[1] = (ulong)arg_local;
    p[2] = (ulong)auto_local;
    p[3] = (ulong)&priv;
  }
}
