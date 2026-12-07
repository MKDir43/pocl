# 開発環境の構築手順

本書のコードを動かすための手順です。
Ubuntu 24.04 LTS（x86-64）で確認しています。

各章で必要になったものを、その章の節に追記していきます。

| 節 | 内容 | 使う章 |
|---|---|---|
| 1 | LLVMとOpenCLの開発パッケージ | 第2章以降 |
| 2 | PoCLのビルド | 第2章以降 |
| 3 | 第2章のサンプルのビルドと実行 | 第2章、第3章 |
| 4 | Pico 2のツール（picotool、Pico SDK、GCC） | 第7章以降（未記入） |

## 1. LLVMとOpenCLの開発パッケージ

PoCL 7.2は、LLVM 18〜23に対応します。
本書では、Ubuntu 24.04の標準リポジトリにあるLLVM 20を使います。
apt.llvm.orgを追加しなくて済むため、再現しやすいからです。

パッケージの一覧は、PoCLの `doc/sphinx/source/install.rst` の手順に従います。
本書では、サンプルのビルドに使う `opencl-headers` と `opencl-clhpp-headers` を加えています。
`opencl-clhpp-headers` は、OpenCLのC++ API（`CL/opencl.hpp`）を提供します。

```sh
export LLVM_VERSION=20
sudo apt update
sudo apt install -y build-essential cmake ninja-build git pkg-config \
  python3-dev libpython3-dev zlib1g-dev libxml2-dev libhwloc-dev \
  clang-${LLVM_VERSION} llvm-${LLVM_VERSION} llvm-${LLVM_VERSION}-dev \
  libclang-${LLVM_VERSION}-dev \
  libclang-cpp${LLVM_VERSION} libclang-cpp${LLVM_VERSION}-dev \
  ocl-icd-libopencl1 ocl-icd-dev ocl-icd-opencl-dev opencl-headers \
  opencl-clhpp-headers clinfo
```

LLVMが、Pico 2の2つのCPU（ArmとRISC-V）向けのコードを生成できることを確かめます。

```sh
llvm-config-20 --version
llvm-config-20 --targets-built   # ARM と RISCV が含まれていること
```

## 2. PoCLのビルド

### 環境変数の確認

既に別のPoCLを使っている環境では、以下の環境変数が結果に影響します。
本書の手順を実行する前に、設定を外してください。

```sh
env | grep -E '^(POCL|OCL)_'      # 設定されているものを確認する
unset POCL_DEBUG POCL_EXTRA_BUILD_FLAGS POCL_DEVICES OCL_ICD_VENDORS
```

| 環境変数 | 影響 |
|---|---|
| `OCL_ICD_VENDORS` | ICDローダーが、別のPoCLを読み込む |
| `POCL_DEBUG` | デバッグメッセージが大量に表示される |
| `POCL_EXTRA_BUILD_FLAGS` | カーネルのビルドオプションが変わる（例：`-cl-opt-disable`） |
| `POCL_DEVICES` | 使うデバイスが変わる |

`CC`/`CXX` が存在しないコンパイラ（例：導入していないccache）を指していると、`cmake` が失敗します。
その場合は、`CC=gcc CXX=g++ cmake ...` のように指定してください。

### ビルド

本書のフォークを取得し、章のブランチに切り替えます。

```sh
git clone https://github.com/MKDir43/pocl.git pocl-pico
cd pocl-pico
git switch book/ch02
```

ホストのCPUデバイス（`cpu`、`cpu-minimal`）を有効にしてビルドします。
インストールはせず、ビルドディレクトリのまま使います。

```sh
cmake -S . -B build -G Ninja \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DWITH_LLVM_CONFIG=/usr/bin/llvm-config-20 \
  -DENABLE_ICD=ON
ninja -C build
```

ビルドしたPoCLをICDローダーに使わせるため、以下の環境変数を設定します。

```sh
export OCL_ICD_VENDORS=$PWD/build/ocl-vendors   # build/ocl-vendors/pocl-tests.icd を読ませる
export POCL_BUILDING=1                          # カーネルライブラリをビルドディレクトリから探す
```

## 3. 第2章のサンプルのビルドと実行

サンプルは、PoCLとは別にビルドします。
ICDローダー（`libOpenCL.so`）にリンクし、PoCLはICD経由で読み込まれます。

サンプルは、OpenCLのC++ API（`CL/opencl.hpp`）とC++17で書いています。
C++ APIは、C APIの薄いラッパーです。
各関数が呼ぶC APIの関数名を、ソースのコメントに記載しています。
また、`CL_HPP_TARGET_OPENCL_VERSION` を `300` とし、OpenCL 3.0のAPIを使います。

```sh
cmake -S book/ch02 -B build-book/ch02 -G Ninja
ninja -C build-book/ch02
```

動作確認として、以下を実行します。

```sh
./build-book/ch02/01_query                          # "Portable Computing Language" が表示される
POCL_DEVICES=cpu-minimal ./build-book/ch02/02_vecadd # 最後に OK と表示される
POCL_DEVICES=cpu ./build-book/ch02/02_vecadd         # 同上
./build-book/ch02/03_reduce                         # 同上
```

`02_vecadd` は、enqueueした直後のイベントの状態を表示します。
デバイスによって、以下のように結果が変わります。

| イベント | `cpu-minimal` | `cpu` |
|---|---|---|
| write a | COMPLETE | SUBMITTED |
| write b | COMPLETE | QUEUED |
| kernel | COMPLETE | QUEUED |
| read c | COMPLETE | QUEUED |

`cpu-minimal` は、`clEnqueue*` を呼んだスレッドの中でコマンドを実行します。
`cpu` は、別のスレッドで実行します（第3章）。
`cpu` の表示は、実行のタイミングによって変わります（例：write a が RUNNING になる）。

`01_query` が `Platforms: 0` と表示する場合は、ICDローダーがPoCLを見つけていません。
`OCL_ICD_VENDORS` が `build/ocl-vendors` を指しているかを確認してください。

## 4. Pico 2のツール

第7章以降で追記します。
picotool、libusb、Pico SDK 2.3.1、Arm用とRISC-V用のGCCを導入する予定です。

## 確認した環境

2026-12-07に、第1節から第3節までの手順を確認しました。

| 項目 | バージョン |
|---|---|
| OS | Ubuntu 24.04.5 LTS（x86-64、Intel Core i9-14900K） |
| GCC | 13.3.0 |
| CMake | 3.28.3 |
| Ninja | 1.11.1 |
| LLVM | 20.1.2（Ubuntuの `noble-updates`。ARMとRISCVのバックエンドを含む） |
| ocl-icd | 2.3.2 |
| OpenCL C++ API | `opencl-clhpp-headers` 3.0~2023.12.14 |
| PoCL | 7.2（タグ `v7.2`）。`basic` と `pthread` のドライバを有効にしてビルド |
