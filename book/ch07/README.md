# 第7章 低レイヤのコマンドでPicoに触る

BOOTSELモードのPico 2に、picotoolとPICOBOOTの生のコマンドで触ります。
フラッシュには何も書きません。

## ファイル

| ファイル | 内容 |
|---|---|
| `docker/Dockerfile` | picotool 2.3.1とPico SDK 2.3.1を入れたイメージ |
| `pico-docker.sh` | USBを渡してコンテナの中でコマンドを実行する |
| `serial.sh` | ファームウェアのUSBシリアルの出力を数秒だけ表示する |
| `sram_test.sh` | picotoolで、ROMの先頭とSRAMの520 KBを読み書きする |
| `picoboot_raw.py` | 32バイトのコマンドを自分で組み立て、READとWRITEを送る |
| `picoboot_probe.py` | 誤ったコマンドの返り方を調べる |
| `picoboot_speed.py` | 1回のコマンドの大きさを変えて、転送の速さを測る |
| `sram_hello/` | SRAMだけで動くファームウェア（`no_flash`） |

## 手順

```
$ docker build -t pico-tools:2.3.1 docker
# BOOTSELボタンを押したまま、Pico 2をつなぐ
$ ./pico-docker.sh ./sram_test.sh
$ ./pico-docker.sh python3 -I picoboot_raw.py
$ ./pico-docker.sh python3 -I picoboot_probe.py
$ ./pico-docker.sh python3 -I picoboot_speed.py
# ファームウェアをビルドし、SRAMに書いて起動する
$ docker run --rm --user $(id -u):$(id -g) -v $PWD:/ch07 -w /ch07/sram_hello pico-tools:2.3.1 \
    sh -c 'cmake -B build -G Ninja && cmake --build build'
$ ./pico-docker.sh picotool load -v -x sram_hello/build/sram_hello.elf
$ ./serial.sh
# BOOTSELモードに戻す（SRAMは0で消える）
$ ./pico-docker.sh picotool reboot -u -f
```
