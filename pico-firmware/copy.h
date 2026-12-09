/* SPDX-License-Identifier: MIT
 *
 * デバイスの中のコピー（clEnqueueCopyBuffer に使う）
 */
#ifndef POCL_PICO_COPY_H
#define POCL_PICO_COPY_H

#include <stdint.h>

void copy_init (void);

/* dst に src から len バイトをコピーし、かかった時間（マイクロ秒）を返す。
 * method は enum pocl_pico_copy_method。2 つの領域は重ならないこと */
uint32_t copy_mem (uint32_t dst, uint32_t src, uint32_t len, uint32_t method);

#endif
