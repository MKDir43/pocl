#!/bin/sh
# ファームウェアのUSBシリアルの出力を、数秒だけ表示する。
# /dev/ttyACM0はrootとdialoutグループだけが読めるため、コンテナに渡して読む
DEV=${1:-/dev/ttyACM0}
SEC=${2:-3}
exec docker run --rm --device "$DEV" pico-tools:2.3.1 \
  sh -c "stty -F $DEV raw -echo && timeout $SEC cat $DEV | tr -d '\r'; true"
