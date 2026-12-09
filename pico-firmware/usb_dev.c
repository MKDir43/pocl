/* SPDX-License-Identifier: MIT
 *
 * RP2350 の USB コントローラを、TinyUSB を使わずに直接操作するデバイス層。
 *
 * pico-examples の usb/device/dev_lowlevel（BSD-3-Clause）を手本に、次の点を変えた。
 *   - bulk の 2 つのエンドポイントは割り込みを使わず、AVAILABLE ビットをポーリングする
 *   - 64 バイトより長いデータを、パケットに分けて送受信する
 *   - 知らない制御要求には STALL を返す
 * 参照：RP2350 データシート 12.7 節、USB 2.0 仕様 9 章
 */
#include "usb_dev.h"

#include <string.h>

#include "hardware/irq.h"
#include "hardware/regs/usb.h"
#include "hardware/resets.h"
#include "hardware/structs/usb.h"
#include "hardware/sync.h"
#include "pico/platform.h"

#include "protocol.h"

#define usb_hw_set ((usb_hw_t *)hw_set_alias_untyped (usb_hw))
#define usb_hw_clear ((usb_hw_t *)hw_clear_alias_untyped (usb_hw))

#define PKT 64 /* Full Speed の bulk の最大パケット長 */

/* ---- 記述子（USB 2.0 仕様 9.6 節） ---- */

static const uint8_t device_desc[18] = {
  18, 0x01,             /* bLength, DEVICE */
  0x00, 0x02,           /* bcdUSB 2.00 */
  0x00, 0x00, 0x00,     /* クラスはインターフェースで決める */
  64,                   /* bMaxPacketSize0 */
  POCL_PICO_USB_VID & 0xff, POCL_PICO_USB_VID >> 8,
  POCL_PICO_USB_PID & 0xff, POCL_PICO_USB_PID >> 8,
  0x00, 0x01,           /* bcdDevice 1.00 */
  1, 2, 0,              /* 製造者、製品の文字列。シリアル番号はなし */
  1,                    /* bNumConfigurations */
};

static const uint8_t config_desc[9 + 9 + 7 + 7] = {
  /* 構成 */
  9, 0x02, sizeof (config_desc), 0, 1, 1, 0, 0x80, 50, /* バスパワー、100 mA */
  /* インターフェース：vendor specific（0xff）、エンドポイント 2 つ */
  9, 0x04, 0, 0, 2, 0xff, 0x00, 0x00, 0,
  /* bulk OUT と bulk IN、最大パケット長 64 バイト */
  7, 0x05, POCL_PICO_EP_OUT, 0x02, PKT, 0, 0,
  7, 0x05, POCL_PICO_EP_IN, 0x02, PKT, 0, 0,
};

static const char *const strings[] = {
  "pocl-pico",
#if defined(__riscv)
  "Pico 2 OpenCL device (RISC-V)",
#else
  "Pico 2 OpenCL device (Arm)",
#endif
};

/* ---- DPSRAM のバッファ（データシートの表 1303） ---- */

#define EP_OUT_BUF (&usb_dpram->epx_data[0])   /* DPSRAM の 0x180 */
#define EP_IN_BUF (&usb_dpram->epx_data[2 * PKT]) /* DPSRAM の 0x200 */
#define EP_OUT_CTRL (usb_dpram->ep_ctrl[0].out)   /* EP1 OUT */
#define EP_IN_CTRL (usb_dpram->ep_ctrl[1].in)     /* EP2 IN */
#define EP_OUT_BUFCTRL (usb_dpram->ep_buf_ctrl[1].out)
#define EP_IN_BUFCTRL (usb_dpram->ep_buf_ctrl[2].in)

static volatile uint32_t epoch;
static volatile bool configured;
static uint8_t pending_address; /* SET_ADDRESS の状態の段の後で設定する */
static bool ep0_in_is_data;     /* EP0 IN の完了が、データの段か状態の段か */
static uint32_t pid_out, pid_in; /* bulk の次の DATA0/DATA1 */

/* バッファ制御レジスタに書く。AVAILABLE ビットは、残りのビットの後で別に立てる
 * （データシート 12.7.3.7.1 節。clk_sys 150 MHz と clk_usb 48 MHz の比から 4 サイクル待つ） */
static inline void
set_buf_ctrl (io_rw_32 *reg, uint32_t val)
{
  *reg = val & ~USB_BUF_CTRL_AVAIL;
  __asm volatile ("nop\n nop\n nop\n nop\n");
  *reg = val;
}

/* ---- EP0 ---- */

static void
ep0_in_start (const void *data, uint32_t len, bool is_data)
{
  if (len)
    memcpy (usb_dpram->ep0_buf_a, data, len);
  ep0_in_is_data = is_data;
  /* 制御転送のデータの段と状態の段は、どちらも DATA1 で始まる */
  set_buf_ctrl (&usb_dpram->ep_buf_ctrl[0].in,
                len | USB_BUF_CTRL_FULL | USB_BUF_CTRL_DATA1_PID | USB_BUF_CTRL_AVAIL);
}

static void
ep0_status_in (void)
{
  ep0_in_start (NULL, 0, false);
}

static void
ep0_stall (void)
{
  /* EP0 の STALL は、EP_STALL_ARM とバッファ制御の両方で立てる（12.7.3.8.1 節）。
   * 次の SETUP パケットで、EP_STALL_ARM はハードウェアが 0 に戻す */
  usb_hw_set->ep_stall_arm = USB_EP_STALL_ARM_EP0_IN_BITS | USB_EP_STALL_ARM_EP0_OUT_BITS;
  usb_dpram->ep_buf_ctrl[0].in = USB_BUF_CTRL_STALL;
  usb_dpram->ep_buf_ctrl[0].out = USB_BUF_CTRL_STALL;
}

static void
reset_bulk (void)
{
  pid_out = pid_in = 0;
  epoch++;
}

static void
send_string (uint8_t index, uint16_t max_len)
{
  uint8_t buf[64];
  uint32_t len;
  if (index == 0)
    {
      buf[2] = 0x09; /* 英語（米国）0x0409 */
      buf[3] = 0x04;
      len = 4;
    }
  else if (index <= count_of (strings))
    {
      const char *s = strings[index - 1];
      len = 2;
      while (*s && len + 2 <= sizeof (buf))
        {
          buf[len++] = (uint8_t)*s++; /* ASCII を UTF-16LE にする */
          buf[len++] = 0;
        }
    }
  else
    {
      ep0_stall ();
      return;
    }
  buf[0] = (uint8_t)len;
  buf[1] = 0x03; /* STRING */
  ep0_in_start (buf, MIN (len, max_len), true);
}

static void
handle_setup (void)
{
  const volatile uint8_t *s = usb_dpram->setup_packet;
  uint8_t bm_request_type = s[0], b_request = s[1];
  uint16_t w_value = s[2] | (s[3] << 8);
  uint16_t w_index = s[4] | (s[5] << 8);
  uint16_t w_length = s[6] | (s[7] << 8);
  static const uint8_t zero2[2] = { 0, 0 };

  switch (bm_request_type << 8 | b_request)
    {
    case 0x8006: /* GET_DESCRIPTOR */
      switch (w_value >> 8)
        {
        case 0x01:
          ep0_in_start (device_desc, MIN (sizeof (device_desc), w_length), true);
          return;
        case 0x02:
          ep0_in_start (config_desc, MIN (sizeof (config_desc), w_length), true);
          return;
        case 0x03:
          send_string (w_value & 0xff, w_length);
          return;
        }
      break;
    case 0x0005: /* SET_ADDRESS：状態の段を、アドレス 0 のまま返してから設定する */
      pending_address = w_value & 0x7f;
      ep0_status_in ();
      return;
    case 0x0009: /* SET_CONFIGURATION */
      configured = (w_value & 0xff) != 0;
      reset_bulk ();
      ep0_status_in ();
      return;
    case 0x8008: /* GET_CONFIGURATION */
      {
        uint8_t c = configured ? 1 : 0;
        ep0_in_start (&c, 1, true);
        return;
      }
    case 0x8000: /* GET_STATUS（デバイス、インターフェース、エンドポイント） */
    case 0x8100:
    case 0x8200:
      ep0_in_start (zero2, 2, true);
      return;
    case 0x010b: /* SET_INTERFACE：代替設定は 0 だけ */
      if (w_value != 0)
        break;
      reset_bulk ();
      ep0_status_in ();
      return;
    case 0x0201: /* CLEAR_FEATURE(ENDPOINT_HALT)：データの PID を DATA0 に戻す */
      if ((w_index & 0xff) == POCL_PICO_EP_OUT)
        pid_out = 0;
      else if ((w_index & 0xff) == POCL_PICO_EP_IN)
        pid_in = 0;
      ep0_status_in ();
      return;
    }
  ep0_stall ();
}

void
isr_usbctrl (void)
{
  uint32_t status = usb_hw->ints;

  if (status & USB_INTS_SETUP_REQ_BITS)
    {
      usb_hw_clear->sie_status = USB_SIE_STATUS_SETUP_REC_BITS;
      handle_setup ();
    }

  if (status & USB_INTS_BUFF_STATUS_BITS)
    {
      uint32_t done = usb_hw->buf_status;
      usb_hw_clear->buf_status = done;
      if (done & 1u) /* EP0 IN が送り終わった */
        {
          if (ep0_in_is_data)
            /* データの段の後は、ホストから空の OUT パケット（状態の段）を受ける */
            set_buf_ctrl (&usb_dpram->ep_buf_ctrl[0].out,
                          USB_BUF_CTRL_DATA1_PID | USB_BUF_CTRL_AVAIL);
          else if (pending_address)
            {
              usb_hw->dev_addr_ctrl = pending_address;
              pending_address = 0;
            }
        }
    }

  if (status & USB_INTS_BUS_RESET_BITS)
    {
      usb_hw_clear->sie_status = USB_SIE_STATUS_BUS_RESET_BITS;
      usb_hw->dev_addr_ctrl = 0;
      pending_address = 0;
      configured = false;
      reset_bulk ();
    }
}

void
usbd_init (void)
{
  reset_unreset_block_num_wait_blocking (RESET_USBCTRL);
  memset (usb_dpram, 0, sizeof (*usb_dpram));

  usb_hw->muxing = USB_USB_MUXING_TO_PHY_BITS | USB_USB_MUXING_SOFTCON_BITS;
  /* VBUS の検出を固定する。Pico 2 は USB の電源で動くため、つながっているとみなす */
  usb_hw->pwr = USB_USB_PWR_VBUS_DETECT_BITS | USB_USB_PWR_VBUS_DETECT_OVERRIDE_EN_BITS;
  /* MAIN_CTRL を丸ごと書くので、RP2350 で必要な PHY_ISO の解除も同時に行う（12.7.2 節） */
  usb_hw->main_ctrl = USB_MAIN_CTRL_CONTROLLER_EN_BITS;
  usb_hw->sie_ctrl = USB_SIE_CTRL_EP0_INT_1BUF_BITS;
  usb_hw->inte = USB_INTS_BUFF_STATUS_BITS | USB_INTS_BUS_RESET_BITS
                 | USB_INTS_SETUP_REQ_BITS;

  /* bulk のエンドポイントは、割り込みを出さない（ポーリングで完了を見る） */
  EP_OUT_CTRL = EP_CTRL_ENABLE_BITS | (2u << EP_CTRL_BUFFER_TYPE_LSB)
                | ((uint32_t)EP_OUT_BUF - USBCTRL_DPRAM_BASE);
  EP_IN_CTRL = EP_CTRL_ENABLE_BITS | (2u << EP_CTRL_BUFFER_TYPE_LSB)
               | ((uint32_t)EP_IN_BUF - USBCTRL_DPRAM_BASE);

  irq_set_enabled (USBCTRL_IRQ, true);
  /* D+ をプルアップして、Full Speed のデバイスとして現れる */
  usb_hw_set->sie_ctrl = USB_SIE_CTRL_PULLUP_EN_BITS;
}

uint32_t
usbd_epoch (void)
{
  return epoch;
}

bool
usbd_bulk_read (void *buf, uint32_t len)
{
  uint32_t e = epoch;
  uint8_t *dst = buf;
  while (!configured)
    __wfi ();
  if (e != epoch)
    return false;
  while (len)
    {
      set_buf_ctrl (&EP_OUT_BUFCTRL,
                    PKT | (pid_out ? USB_BUF_CTRL_DATA1_PID : 0) | USB_BUF_CTRL_AVAIL);
      uint32_t bc;
      while ((bc = EP_OUT_BUFCTRL) & USB_BUF_CTRL_AVAIL)
        if (e != epoch)
          return false;
      pid_out ^= 1;
      uint32_t n = MIN (bc & USB_BUF_CTRL_LEN_MASK, len);
      if (dst)
        {
          memcpy (dst, (const void *)EP_OUT_BUF, n);
          dst += n;
        }
      len -= n;
      if ((bc & USB_BUF_CTRL_LEN_MASK) < PKT && len)
        return false; /* 短いパケットで、転送が予定より早く終わった */
    }
  return true;
}

bool
usbd_bulk_write (const void *src, uint32_t len)
{
  uint32_t e = epoch;
  const uint8_t *p = src;
  while (!configured)
    __wfi ();
  if (e != epoch)
    return false;
  do
    {
      uint32_t n = MIN (len, PKT);
      if (p)
        {
          memcpy ((void *)EP_IN_BUF, p, n);
          p += n;
        }
      else
        memset ((void *)EP_IN_BUF, 0, n);
      set_buf_ctrl (&EP_IN_BUFCTRL, n | USB_BUF_CTRL_FULL
                                        | (pid_in ? USB_BUF_CTRL_DATA1_PID : 0)
                                        | USB_BUF_CTRL_AVAIL);
      while (EP_IN_BUFCTRL & USB_BUF_CTRL_AVAIL)
        if (e != epoch)
          return false;
      pid_in ^= 1;
      len -= n;
    }
  while (len);
  return true;
}
