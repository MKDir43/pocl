/* SPDX-License-Identifier: MIT
 *
 * デバイスの中のコピー。CPU の memcpy と DMA の 2 通りを用意し、速さを比べる。
 *
 * DMA は、1 サイクルに 32 ビットの読み出しと書き込みを 1 回ずつ行える（データシート 12.6 節）。
 * 1 つのチャネルだけを使い、チェーン（CHAIN_TO）と中断（CHAN_ABORT）は使わない。
 * そのため、正誤表の RP2350-E5 と E8 には当たらない。
 */
#include "copy.h"

#include <string.h>

#include "hardware/dma.h"
#include "hardware/timer.h"

#include "protocol.h"

static int dma_ch;

void
copy_init (void)
{
  dma_ch = dma_claim_unused_channel (true);
}

static void
dma_copy (uint32_t dst, uint32_t src, uint32_t len)
{
  /* 3 つとも 4 の倍数なら 32 ビットずつ、そうでなければ 8 ビットずつ転送する */
  bool word = ((dst | src | len) & 3) == 0;
  dma_channel_config c = dma_channel_get_default_config (dma_ch);
  channel_config_set_transfer_data_size (&c, word ? DMA_SIZE_32 : DMA_SIZE_8);
  channel_config_set_read_increment (&c, true);
  channel_config_set_write_increment (&c, true);
  /* 既定の設定：DREQ_FORCE（待たずに転送する）、チェーンなし */
  dma_channel_configure (dma_ch, &c, (void *)dst, (const void *)src, word ? len / 4 : len,
                         true);
  dma_channel_wait_for_finish_blocking (dma_ch);
}

uint32_t
copy_mem (uint32_t dst, uint32_t src, uint32_t len, uint32_t method)
{
  if (len == 0)
    return 0; /* 長さ 0 では、DMA のチャネルを動かさない */
  uint32_t t0 = time_us_32 ();
  if (method == POCL_PICO_COPY_DMA)
    dma_copy (dst, src, len);
  else
    memcpy ((void *)dst, (const void *)src, len);
  return time_us_32 () - t0;
}
