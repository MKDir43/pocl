/* SPDX-License-Identifier: MIT
 *
 * pico_usb.c - pico ドライバと Pico 2 のファームウェアの間の USB の層
 */

#include "pico_usb.h"

#include <libusb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "pocl_debug.h"

#define PICO_USB_INTERFACE 0
#define PICO_USB_TIMEOUT_MS 5000
#define PICO_USB_MAX_DEVICES 16

static libusb_context *usb_ctx;

static int
init_context (void)
{
  if (usb_ctx != NULL)
    return 0;
  return libusb_init (&usb_ctx);
}

/* バス番号とポートの番号の列で比べる。抜き差ししない限り、順番は変わらない */
static int
compare_location (const void *a, const void *b)
{
  libusb_device *da = *(libusb_device *const *)a;
  libusb_device *db = *(libusb_device *const *)b;
  uint8_t pa[8], pb[8];
  int na, nb, i;

  if (libusb_get_bus_number (da) != libusb_get_bus_number (db))
    return libusb_get_bus_number (da) - libusb_get_bus_number (db);
  na = libusb_get_port_numbers (da, pa, sizeof (pa));
  nb = libusb_get_port_numbers (db, pb, sizeof (pb));
  for (i = 0; i < na && i < nb; i++)
    if (pa[i] != pb[i])
      return pa[i] - pb[i];
  return na - nb;
}

/* VID:PID が本書のファームウェアと同じ機器を、場所の順に並べて返す */
static unsigned
find_picos (libusb_device **all, ssize_t n, libusb_device **found)
{
  unsigned k = 0;
  for (ssize_t i = 0; i < n && k < PICO_USB_MAX_DEVICES; i++)
    {
      struct libusb_device_descriptor desc;
      if (libusb_get_device_descriptor (all[i], &desc) == 0
          && desc.idVendor == POCL_PICO_USB_VID
          && desc.idProduct == POCL_PICO_USB_PID)
        found[k++] = all[i];
    }
  qsort (found, k, sizeof (found[0]), compare_location);
  return k;
}

/* 機器の場所を "バス-ポート.ポート" の形で書く。lsusb -t と同じ番号 */
static void
device_path (libusb_device *dev, char *buf, size_t size)
{
  uint8_t ports[8];
  int np = libusb_get_port_numbers (dev, ports, sizeof (ports));
  int len = snprintf (buf, size, "%u-", libusb_get_bus_number (dev));
  for (int i = 0; i < np && len < (int)size; i++)
    len += snprintf (buf + len, size - len, i ? ".%u" : "%u", ports[i]);
}

/* 開いてインターフェースを手に入れる。他のプロセスが使っていれば、
 * libusb_claim_interface() が LIBUSB_ERROR_BUSY を返す */
static int
open_and_claim (libusb_device *dev, libusb_device_handle **h)
{
  int r = libusb_open (dev, h);
  if (r != 0)
    return r;
  r = libusb_claim_interface (*h, PICO_USB_INTERFACE);
  if (r != 0)
    {
      libusb_close (*h);
      *h = NULL;
    }
  return r;
}

/* probe で使えた機器の場所。init の index は、この表の添字 */
static char usable[PICO_USB_MAX_DEVICES][32];
static unsigned num_usable;

unsigned
pico_usb_count (void)
{
  libusb_device **all, *found[PICO_USB_MAX_DEVICES];

  num_usable = 0;
  if (init_context () != 0)
    return 0;
  ssize_t n = libusb_get_device_list (usb_ctx, &all);
  if (n < 0)
    return 0;

  unsigned k = find_picos (all, n, found);
  for (unsigned i = 0; i < k; i++)
    {
      /* init で開けない機器を数えると、PoCL の初期化の全体が失敗する。
       * そのため、ここで一度インターフェースを手に入れてみて、使える機器だけを数える */
      char path[32];
      libusb_device_handle *h;
      device_path (found[i], path, sizeof (path));
      int r = open_and_claim (found[i], &h);
      if (r == 0)
        {
          libusb_release_interface (h, PICO_USB_INTERFACE);
          libusb_close (h);
          memcpy (usable[num_usable++], path, sizeof (path));
        }
      else
        POCL_MSG_WARN ("pico %s: skipped: %s\n", path, libusb_error_name (r));
    }
  libusb_free_device_list (all, 1);
  return num_usable;
}

int
pico_usb_open (unsigned index, pico_usb_t *u)
{
  libusb_device **all, *found[PICO_USB_MAX_DEVICES];
  int r;

  memset (u, 0, sizeof (*u));
  if (index >= num_usable)
    return LIBUSB_ERROR_NO_DEVICE;
  if ((r = init_context ()) != 0)
    return r;
  ssize_t n = libusb_get_device_list (usb_ctx, &all);
  if (n < 0)
    return (int)n;

  /* probe で数えた場所の機器を開く */
  unsigned k = find_picos (all, n, found);
  r = LIBUSB_ERROR_NO_DEVICE;
  for (unsigned i = 0; i < k; i++)
    {
      device_path (found[i], u->path, sizeof (u->path));
      if (strcmp (u->path, usable[index]) == 0)
        {
          r = open_and_claim (found[i], &u->handle);
          break;
        }
    }
  libusb_free_device_list (all, 1);
  if (r != 0)
    return r;

  /* 前のプロセスが、コマンドの 3 段の途中で終わったかもしれない。
   * バスリセットで、ファームウェアの送受信の状態を初めに戻す（第 8 章）。
   * インターフェースを手に入れてから送るので、他のプロセスの邪魔はしない */
  r = libusb_reset_device (u->handle);
  if (r != 0)
    {
      libusb_release_interface (u->handle, PICO_USB_INTERFACE);
      libusb_close (u->handle);
      u->handle = NULL;
      return r;
    }
  POCL_INIT_LOCK (u->lock);
  return 0;
}

void
pico_usb_close (pico_usb_t *u)
{
  if (u->handle == NULL)
    return;
  libusb_release_interface (u->handle, PICO_USB_INTERFACE);
  libusb_close (u->handle);
  u->handle = NULL;
  POCL_DESTROY_LOCK (u->lock);
}

int
pico_usb_command (pico_usb_t *u, uint8_t cmd_id, const uint32_t *args,
                  unsigned num_args, void *data, uint32_t length,
                  struct pocl_pico_status_packet *status)
{
  struct pocl_pico_cmd cmd;
  struct pocl_pico_status_packet st;
  int r, n = 0;

  memset (&cmd, 0, sizeof (cmd));
  cmd.magic = POCL_PICO_MAGIC;
  cmd.cmd_id = cmd_id;
  cmd.cmd_size = (uint8_t)(num_args * 4);
  cmd.transfer_length = length;
  if (num_args > 0)
    memcpy (cmd.args, args, num_args * 4);

  POCL_LOCK (u->lock);
  cmd.token = ++u->token;

  /* 1. コマンドの 32 バイト */
  r = libusb_bulk_transfer (u->handle, POCL_PICO_EP_OUT, (uint8_t *)&cmd,
                            sizeof (cmd), &n, PICO_USB_TIMEOUT_MS);
  /* 2. データ。cmd_id の最上位ビットが向きを表す */
  if (r == 0 && length > 0)
    {
      uint8_t ep = (cmd_id & 0x80) ? POCL_PICO_EP_IN : POCL_PICO_EP_OUT;
      r = libusb_bulk_transfer (u->handle, ep, data, (int)length, &n,
                                PICO_USB_TIMEOUT_MS);
      if (r == 0 && (uint32_t)n != length)
        r = LIBUSB_ERROR_IO;
    }
  /* 3. 状態の 16 バイト */
  if (r == 0)
    r = libusb_bulk_transfer (u->handle, POCL_PICO_EP_IN, (uint8_t *)&st,
                              sizeof (st), &n, PICO_USB_TIMEOUT_MS);
  POCL_UNLOCK (u->lock);

  if (r != 0)
    return r;
  if (n != sizeof (st) || st.token != cmd.token)
    return LIBUSB_ERROR_OTHER;
  if (status != NULL)
    *status = st;
  return (int)st.status;
}

int
pico_usb_get_info (pico_usb_t *u, struct pocl_pico_info *info)
{
  return pico_usb_command (u, POCL_PICO_CMD_GET_INFO, NULL, 0, info,
                           sizeof (*info), NULL);
}

int
pico_usb_read (pico_usb_t *u, uint32_t addr, void *dst, uint32_t size)
{
  uint32_t args[2] = { addr, size };
  return pico_usb_command (u, POCL_PICO_CMD_READ, args, 2, dst, size, NULL);
}

int
pico_usb_write (pico_usb_t *u, uint32_t addr, const void *src, uint32_t size)
{
  uint32_t args[2] = { addr, size };
  return pico_usb_command (u, POCL_PICO_CMD_WRITE, args, 2, (void *)src,
                           size, NULL);
}

int
pico_usb_copy (pico_usb_t *u, uint32_t dst, uint32_t src, uint32_t size,
               uint32_t method, uint32_t *time_us)
{
  uint32_t args[4] = { dst, src, size, method };
  struct pocl_pico_status_packet st;
  int r = pico_usb_command (u, POCL_PICO_CMD_COPY, args, 4, NULL, 0, &st);
  if (r == 0 && time_us != NULL)
    *time_us = st.result;
  return r;
}

const char *
pico_usb_strerror (int err)
{
  static const char *const names[] = {
    "OK", "ERR_MAGIC", "ERR_COMMAND", "ERR_ADDRESS", "ERR_LENGTH", "ERR_FAULT",
  };
  if (err < 0)
    return libusb_error_name (err);
  if ((unsigned)err < sizeof (names) / sizeof (names[0]))
    return names[err];
  return "unknown status";
}
