# 第8章 デバイスランタイムの実装

Pico 2のSRAMだけで動くファームウェア（`pico-firmware/`）を作ります。
PCとはUSBの独自のプロトコル（`pico-firmware/protocol.h`）で話します。
Arm版とRISC-V版を、同じソースからビルドします。

## ファイル

| ファイル | 内容 |
|---|---|
| `docker/Dockerfile` | 第7章のイメージに、RISC-Vのツールチェーン（pico-sdk-tools）を足したイメージ |
| `pico-docker.sh` | USBを渡してコンテナの中でコマンドを実行する |
| `build.sh` | ファームウェア（Arm版、RISC-V版）と、テスト用の関数をビルドする |
| `build_funcs.sh` | `test_funcs.c` を、カーネルの機械語の領域（0x20014000）に置く機械語にする |
| `load_fw.sh` | ファームウェアをSRAMに書いて起動する（`arm` か `riscv`） |
| `pico_dev.py` | ファームウェアにコマンドを送るPythonのクラス |
| `fw_test.py` | SRAMの割り当ての報告、読み書き、誤ったコマンドへの応答を確かめる |
| `fw_speed.py` | 1回のコマンドの大きさを変えて、転送の速さを測る |
| `fw_exec.py` | 書き込んだ関数を2つのコアで呼ぶ。スタックの溢れと例外からの回復を確かめる |
| `fw_copy.py` | デバイスの中のコピーの速さを、memcpyとDMAで比べる |
| `test_funcs.c` | EXECで呼ぶテスト用の関数 |

## 手順

```
$ docker build -t pico-tools-rv:2.3.1 docker   # 先に第7章のイメージを作っておく
$ ./build.sh
# BOOTSELボタンを押したまま、Pico 2をつなぐ
$ ./load_fw.sh arm        # RISC-V版は ./load_fw.sh riscv
$ ./pico-docker.sh python3 fw_test.py
$ ./pico-docker.sh python3 fw_speed.py
$ ./pico-docker.sh python3 fw_exec.py
$ ./pico-docker.sh python3 fw_copy.py
```

`load_fw.sh` は、本書のファームウェアが動いていれば、REBOOTコマンドでBOOTSELモードに戻してから書き込みます。

## USBのVIDとPID

`protocol.h` の1209:0001は、pid.codesの試験用のPIDです。
pid.codesは、このPIDを手元の試験だけに使い、配布する機器には使わないように定めています。
