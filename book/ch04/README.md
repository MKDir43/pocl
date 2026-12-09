# 第4章 既存ドライバを読む

CPUの2つのドライバ（`cpu-minimal`、`cpu`）と `cuda` で、OpenCLのメモリ領域がどこに置かれるかを比べます。

## ファイル

| ファイル | 内容 |
|---|---|
| `where.cl`、`04_where.cpp` | ワークグループごとに、4つのメモリ領域に置いた変数のアドレスを記録する |
| `stack.cl`、`04_stack.cpp` | 4 KBのプライベートの配列を持つカーネルで、ワークグループの大きさの上限を調べる |
| `docker/Dockerfile` | LLVM 20とCUDA Toolkit 12.9を入れたイメージ（`cuda` のドライバのビルド用） |
| `pocl-cuda-docker.sh` | GPUとホストのNVIDIAドライバのライブラリを渡して、コンテナでコマンドを実行する |

## 手順

`cpu-minimal` と `cpu` は、第2章でビルドしたPoCL（`build/`）で動かします。

```
$ cmake -S book/ch04 -B build-book/ch04 -G Ninja
$ ninja -C build-book/ch04
$ POCL_DEVICES=cpu-minimal ./build-book/ch04/04_where
$ POCL_DEVICES=cpu ./build-book/ch04/04_where
$ POCL_DEVICES=cpu ./build-book/ch04/04_stack   # 既定のビルドでは、スタックが溢れて止まる
```

`cuda` は、コンテナの中でビルドしたPoCL（`build-cuda/`）で動かします。
NVIDIAのドライバは、ホストに入っているものを使います。
NVIDIA Container Toolkitは不要です。

```
$ docker build -t pocl-cuda:7.2 book/ch04/docker
$ ./book/ch04/pocl-cuda-docker.sh
# 以降はコンテナの中
$ cmake -S . -B build-cuda -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DWITH_LLVM_CONFIG=/usr/bin/llvm-config-20 -DENABLE_ICD=ON \
    -DENABLE_CUDA=ON -DHOST_CPU_ENABLE_STACK_SIZE_CHECK=ON
$ ninja -C build-cuda
$ cmake -S book/ch04 -B build-cuda/book-ch04 -G Ninja
$ ninja -C build-cuda/book-ch04
$ export OCL_ICD_VENDORS=$PWD/build-cuda/ocl-vendors POCL_BUILDING=1
$ POCL_DEVICES=cuda ./build-cuda/book-ch04/04_where
$ for d in cpu-minimal cpu cuda; do POCL_DEVICES=$d ./build-cuda/book-ch04/04_stack; done
```
