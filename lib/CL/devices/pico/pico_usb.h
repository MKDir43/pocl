/* SPDX-License-Identifier: MIT
 *
 * pico_usb.h - pico ドライバと Pico 2 のファームウェアの間の USB の層
 *
 * ファームウェア（第 8 章）のコマンドを、libusb の bulk 転送で送る。
 * 1 つのコマンドは、コマンド、データ、状態の 3 段で 1 往復する。
 */

#ifndef POCL_PICO_USB_H
#define POCL_PICO_USB_H

#include <stdint.h>

#include "pocl_threads.h"
#include "protocol.h" /* pico-firmware/protocol.h：ファームウェアと共有する */

struct libusb_device_handle;

typedef struct
{
  struct libusb_device_handle *handle;
  /* 3 段の途中に、他のスレッドのコマンドが割り込まないようにする */
  pocl_lock_t lock;
  uint32_t token; /* コマンドごとに 1 ずつ増やす */
  char path[32];  /* 「バス番号-ポート番号」。メッセージに使う */
} pico_usb_t;

/* ファームウェアが動いていて、開ける Pico 2 の数を返す */
unsigned pico_usb_count (void);

/* index 番目の Pico 2 を開く。0 なら成功、負なら libusb の誤り */
int pico_usb_open (unsigned index, pico_usb_t *u);
void pico_usb_close (pico_usb_t *u);

/* コマンドを 1 つ実行する。data は、cmd_id の最上位ビットが 0 なら送り、
 * 1 なら受け取る。返り値は、0 なら成功、負なら libusb の誤り、
 * 正ならファームウェアの状態（enum pocl_pico_status） */
int pico_usb_command (pico_usb_t *u, uint8_t cmd_id, const uint32_t *args,
                      unsigned num_args, void *data, uint32_t length,
                      struct pocl_pico_status_packet *status);

int pico_usb_get_info (pico_usb_t *u, struct pocl_pico_info *info);
int pico_usb_read (pico_usb_t *u, uint32_t addr, void *dst, uint32_t size);
int pico_usb_write (pico_usb_t *u, uint32_t addr, const void *src,
                    uint32_t size);
/* デバイスの中でコピーする。*time_us に、ファームウェアが測った時間を返す */
int pico_usb_copy (pico_usb_t *u, uint32_t dst, uint32_t src, uint32_t size,
                   uint32_t method, uint32_t *time_us);

/* 返り値を、メッセージ用の文字列にする */
const char *pico_usb_strerror (int err);

#endif /* POCL_PICO_USB_H */
