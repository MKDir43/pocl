/* SPDX-License-Identifier: MIT
 *
 * RP2350 の USB コントローラを、TinyUSB を使わずに直接操作するデバイス層。
 * EP0 は割り込みで処理し、bulk の 2 つのエンドポイントはポーリングで読み書きする。
 */
#ifndef POCL_PICO_USB_DEV_H
#define POCL_PICO_USB_DEV_H

#include <stdbool.h>
#include <stdint.h>

void usbd_init (void);

/* バスリセットと SET_CONFIGURATION のたびに増える。
 * 送受信の途中で値が変わったら、ホストが接続をやり直したことを示す */
uint32_t usbd_epoch (void);

/* bulk OUT から len バイトを受け取る。途中でバスリセットがあれば false を返す。
 * buf が NULL なら、受け取ったデータを捨てる */
bool usbd_bulk_read (void *buf, uint32_t len);

/* bulk IN に len バイトを送る。src が NULL なら 0 を送る */
bool usbd_bulk_write (const void *src, uint32_t len);

#endif
