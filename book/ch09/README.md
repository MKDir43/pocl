# 第9章 PoCLデバイスドライバの実装

PC側の `pico` ドライバ（`lib/CL/devices/pico/`）を作ります。
`cpu-minimal`（`basic`）を雛形にし、バッファの読み書きを、第8章のファームウェアのコマンドに置き換えます。
カーネルのビルドと実行は、第10章以降で加えます。

## ファイル

| ファイル | 内容 |
|---|---|
| `docker/Dockerfile` | 第4章のイメージからCUDAを除き、libusbを足したイメージ |
| `pocl-pico-docker.sh` | コンテナの中でコマンドを実行する。`--usb` を付けると、USBの機器を渡してrootで動かす |
| `build.sh` | pico ドライバを入れたPoCL（`build-pico/`）と、第2章と本章のサンプルをビルドする |
| `09_buffers.cpp` | 書き込み、読み出し、コピー、埋める、マップ、サブバッファ、矩形の読み出しを確かめる |
| `09_speed.cpp` | OpenCLのAPIで、転送とデバイスの中のコピーの速さを測る |
| `09_reopen.cpp` | コンテキストを作り直し、`uninit` と `reinit` を確かめる |

## 手順

```
$ docker build --build-arg UBUNTU_MIRROR=http://jp.archive.ubuntu.com/ubuntu \
    -t pocl-pico:7.2 book/ch09/docker
$ ./book/ch09/build.sh
$ (cd book/ch08 && ./load_fw.sh arm)     # 第8章のファームウェアを動かしておく
$ D=./book/ch09/pocl-pico-docker.sh
$ $D --usb env POCL_DEVICES=pico ./build-pico/book-ch02/01_query
$ $D --usb env POCL_DEVICES=pico ./build-pico/book-ch09/09_buffers
$ $D --usb env POCL_DEVICES=pico POCL_DEBUG=memory ./build-pico/book-ch09/09_buffers
$ $D --usb env POCL_DEVICES=pico ./build-pico/book-ch09/09_speed
$ $D --usb env POCL_DEVICES=pico POCL_ENABLE_UNINIT=1 POCL_DEBUG=general \
    ./build-pico/book-ch09/09_reopen
```

`POCL_DEVICES` を付けなければ、PoCLは、見つかった全てのPico 2とCPUのデバイスを使います。
