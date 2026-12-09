/* SPDX-License-Identifier: MIT
 *
 * pico.c - Raspberry Pi Pico 2（RP2350）の PoCL ドライバ
 *
 * cpu-minimal（basic/basic.c）を雛形にする。コマンドを受け付けて実行する
 * 構成は basic と同じにし、バッファの読み書きを、USB 越しのファームウェアの
 * コマンド（第 8 章）に置き換える。カーネルのビルドと実行は、第 10 章以降で
 * 加える。
 */

#include "pico.h"
#include "pico_usb.h"

#include "config.h" /* POCL_DEBUG_MESSAGES などの設定 */

#include "bufalloc.h"
#include "common.h"
#include "common_driver.h"
#include "devices.h"
#include "pocl_util.h"
#include "utlist.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* カーネルのスタック（12 KB）のうち、core0 の割り込みのために残す大きさ。
 * 第 8 章の測定では、割り込みが積んだのは最大 84 バイト、ファームウェアの
 * スタックの使用量は最大 328 バイトだった */
#define PICO_IRQ_STACK_RESERVE 1024

typedef struct
{
  /* basic と同じ：すぐに実行できるコマンドと、依存を待つコマンドのリスト */
  _cl_command_node *ready_list;
  _cl_command_node *command_list;
  pocl_lock_t cq_lock;

  pico_usb_t usb;             /* USB の接続 */
  struct pocl_pico_info info; /* GET_INFO で受け取った SRAM の割り当て */
  memory_region_t *heap;      /* グローバルメモリ（bufalloc の領域） */
  char name[64];              /* CL_DEVICE_NAME */
  cl_bool available;
} pico_device_data_t;

void
pocl_pico_init_device_ops (struct pocl_device_ops *ops)
{
  ops->device_name = "pico";

  /* デバイスの検出、初期化、終了 */
  ops->probe = pocl_pico_probe;
  ops->init = pocl_pico_init;
  ops->uninit = pocl_pico_uninit;
  ops->reinit = pocl_pico_reinit;
  ops->build_hash = pocl_pico_build_hash;

  /* グローバルメモリの確保と解放 */
  ops->alloc_mem_obj = pocl_pico_alloc_mem_obj;
  ops->free = pocl_pico_free;

  /* コマンドの受け付け。basic と同じ構成 */
  ops->submit = pocl_pico_submit;
  ops->notify = pocl_pico_notify;
  ops->flush = pocl_pico_flush;
  ops->join = pocl_pico_join;
  ops->broadcast = pocl_broadcast;

  /* コマンドごとのコールバック。pocl_exec_command() から呼ばれる */
  ops->read = pocl_pico_read;
  ops->write = pocl_pico_write;
  ops->copy = pocl_pico_copy;
  ops->memfill = pocl_pico_memfill;
  ops->read_rect = pocl_pico_read_rect;
  ops->write_rect = pocl_pico_write_rect;
  ops->copy_rect = pocl_pico_copy_rect;
  ops->map_mem = pocl_pico_map_mem;
  ops->unmap_mem = pocl_pico_unmap_mem;
  ops->get_mapping_ptr = pocl_driver_get_mapping_ptr;
  ops->free_mapping_ptr = pocl_driver_free_mapping_ptr;
}

/* コールバックは誤りを返せない。cuda ドライバと同じく、転送に失敗したら止まる */
#define PICO_CHECK(d, r, what)                                                \
  do                                                                          \
    {                                                                         \
      int r_ = (r);                                                           \
      if (r_ != 0)                                                            \
        POCL_ABORT ("pico %s: %s failed: %s\n", (d)->usb.path, what,          \
                    pico_usb_strerror (r_));                                  \
    }                                                                         \
  while (0)

/* バッファの SRAM の番地。alloc_mem_obj() が mem_ptr に入れたもの */
static inline uint32_t
pico_addr (pocl_mem_identifier *mem_id, size_t offset)
{
  return (uint32_t)((uintptr_t)mem_id->mem_ptr + offset);
}

/*************************** デバイスの検出と初期化 ***************************/

unsigned int
pocl_pico_probe (struct pocl_device_ops *ops)
{
  int env_count = pocl_device_get_env_count (ops->device_name);

  /* POCL_DEVICES に pico が無ければ、USB を探さない */
  if (env_count == 0)
    return 0;

  unsigned found = pico_usb_count ();
  /* POCL_DEVICES が無ければ、見つかった全ての Pico 2 を使う */
  if (env_count < 0)
    return found;
  if ((unsigned)env_count > found)
    POCL_MSG_WARN ("pico: %d devices requested, but %u found\n", env_count,
                   found);
  return min ((unsigned)env_count, found);
}

/* ファームウェアを開き、SRAM の割り当てを受け取る。init と reinit で使う */
static cl_int
pico_open (unsigned j, pico_device_data_t *d)
{
  int r = pico_usb_open (j, &d->usb);
  /* POCL_RETURN_ERROR は 2 つの文に展開されるので、波括弧で囲む */
  if (r != 0)
    {
      POCL_RETURN_ERROR (CL_DEVICE_NOT_FOUND,
                         "pico: cannot open device %u: %s\n", j,
                         pico_usb_strerror (r));
    }

  r = pico_usb_get_info (&d->usb, &d->info);
  if (r != 0 || d->info.magic != POCL_PICO_MAGIC
      || d->info.protocol_version != POCL_PICO_PROTOCOL_VERSION)
    {
      pico_usb_close (&d->usb);
      POCL_RETURN_ERROR (CL_DEVICE_NOT_FOUND,
                         "pico: device %u does not answer GET_INFO: %s\n", j,
                         pico_usb_strerror (r));
    }

  /* グローバルメモリは、ヒープの全体を bufalloc で切り分ける */
  d->heap = calloc (1, sizeof (memory_region_t));
  if (d->heap == NULL)
    return CL_OUT_OF_HOST_MEMORY;
  pocl_init_mem_region (d->heap, d->info.heap_start,
                        d->info.heap_end - d->info.heap_start);
  d->heap->alignment = MAX_EXTENDED_ALIGNMENT;

  POCL_MSG_PRINT_INFO ("pico %s: %s, heap %08x-%08x\n", d->usb.path,
                       d->info.arch ? "RISC-V" : "Arm", d->info.heap_start,
                       d->info.heap_end);
  return CL_SUCCESS;
}

static void
pico_close (pico_device_data_t *d)
{
  pico_usb_close (&d->usb);
  POCL_MEM_FREE (d->heap);
}

/* GET_INFO の値と、第 6 章で決めた値から、デバイス情報を作る */
static void
pico_setup_device_info (cl_device_id dev, pico_device_data_t *d)
{
  struct pocl_pico_info *info = &d->info;
  uint32_t heap_size = info->heap_end - info->heap_start;

  pocl_init_default_device_infos (dev, "");
  SETUP_DEVICE_CL_VERSION (dev, 3, 0);
  dev->profile = "EMBEDDED_PROFILE";
  dev->type = CL_DEVICE_TYPE_ACCELERATOR;
  dev->vendor_id = CL_KHRONOS_VENDOR_ID_POCL;
  snprintf (d->name, sizeof (d->name), "RP2350 %s",
            info->arch ? "Hazard3" : "Cortex-M33");
  dev->long_name = d->name;
  dev->short_name = "pico";

  dev->max_compute_units = 2;
  dev->max_clock_frequency = info->clk_sys_hz / 1000000;
  dev->address_bits = 32;
  dev->endian_little = CL_TRUE;

  /* メモリ（第 6 章の表） */
  dev->global_mem_size = heap_size;
  dev->max_mem_alloc_size = heap_size;
  dev->max_constant_buffer_size = heap_size;
  dev->global_mem_cache_type = CL_NONE;
  dev->host_unified_memory = CL_FALSE;
  dev->local_mem_type = CL_LOCAL;
  dev->local_mem_size = info->local_size;
  dev->device_alloca_locals = 0;
  dev->max_parameter_size = 1024;
  dev->printf_buffer_size = 4096;
  dev->work_group_stack_size = info->kstack_size - PICO_IRQ_STACK_RESERVE;

  /* まだ持たない機能 */
  dev->image_support = CL_FALSE;
  dev->execution_capabilities = CL_EXEC_KERNEL;
  dev->compiler_available = CL_FALSE; /* 第 10 章で CL_TRUE にする */
  dev->linker_available = CL_FALSE;

  /* OpenCL 3.0 の任意の機能は、1 つも持たない */
  dev->features = "";
  pocl_setup_opencl_c_with_version (dev, CL_TRUE);
  pocl_setup_features_with_version (dev);
  pocl_setup_extensions_with_version (dev);
  pocl_setup_builtin_kernels_with_version (dev);
}

cl_int
pocl_pico_init (unsigned j, cl_device_id device, const char *parameters)
{
  pico_device_data_t *d = calloc (1, sizeof (pico_device_data_t));
  if (d == NULL)
    return CL_OUT_OF_HOST_MEMORY;

  cl_int err = pico_open (j, d);
  if (err != CL_SUCCESS)
    {
      free (d);
      return err;
    }
  POCL_INIT_LOCK (d->cq_lock);
  d->available = CL_TRUE;

  device->data = d;
  device->available = &d->available;
  pico_setup_device_info (device, d);
  return CL_SUCCESS;
}

/* コンテキストが 1 つも残っていないときに呼ばれる（POCL_ENABLE_UNINIT=1）。
 * USB の機器を手放し、他のプロセスが使えるようにする */
cl_int
pocl_pico_uninit (unsigned j, cl_device_id device)
{
  pico_device_data_t *d = device->data;
  pico_close (d);
  POCL_MSG_PRINT_INFO ("pico: device %u released\n", j);
  return CL_SUCCESS;
}

/* uninit の後に、新しいコンテキストを作るときに呼ばれる。
 * デバイス情報は残っているので、USB の機器を開き直すだけ */
cl_int
pocl_pico_reinit (unsigned j, cl_device_id device, const char *parameters)
{
  pico_device_data_t *d = device->data;
  cl_int err = pico_open (j, d);
  if (err == CL_SUCCESS)
    POCL_MSG_PRINT_INFO ("pico %s: device %u reopened\n", d->usb.path, j);
  return err;
}

char *
pocl_pico_build_hash (cl_device_id device)
{
  pico_device_data_t *d = device->data;
  return strdup (d->info.arch ? "pico-hazard3" : "pico-cortex-m33");
}

/******************************* グローバルメモリ *******************************/

cl_int
pocl_pico_alloc_mem_obj (cl_device_id device, cl_mem mem, void *host_ptr)
{
  pico_device_data_t *d = device->data;
  pocl_mem_identifier *p = &mem->device_ptrs[device->global_mem_id];

  /* CL_MEM_ALLOC_HOST_PTR では、clCreateBuffer() が、ホストから見える
   * メモリをドライバに求める。Pico 2 の SRAM はホストから見えないので断り、
   * PoCL の共通部分に malloc() で確保させる */
  if ((mem->flags & CL_MEM_ALLOC_HOST_PTR) && (mem->mem_host_ptr == NULL))
    return CL_MEM_OBJECT_ALLOCATION_FAILURE;

  chunk_info_t *chunk = pocl_alloc_buffer_from_region (d->heap, mem->size);
  if (chunk == NULL)
    {
      POCL_MSG_PRINT_MEMORY ("pico: cannot allocate %zu bytes\n", mem->size);
      return CL_MEM_OBJECT_ALLOCATION_FAILURE;
    }

  /* mem_ptr には SRAM の番地を入れる。ホストでは参照しない。
   * サブバッファの mem_ptr は、PoCL が「親の mem_ptr + origin」で作る */
  p->mem_ptr = (void *)(uintptr_t)chunk->start_address;
  p->device_addr = p->mem_ptr;
  p->extra_ptr = chunk; /* 解放のために覚えておく */
  /* 中身はまだ無い。ホストに中身があれば、PoCL が write で転送する */
  p->version = 0;

  POCL_MSG_PRINT_MEMORY ("pico: ALLOC %08x / size %zu\n",
                         pico_addr (p, 0), mem->size);
  return CL_SUCCESS;
}

void
pocl_pico_free (cl_device_id device, cl_mem mem)
{
  pocl_mem_identifier *p = &mem->device_ptrs[device->global_mem_id];

  POCL_MSG_PRINT_MEMORY ("pico: FREE %08x / size %zu\n", pico_addr (p, 0),
                         mem->size);
  pocl_free_chunk (p->extra_ptr);
  p->extra_ptr = NULL;
  p->mem_ptr = NULL;
  p->device_addr = NULL;
  p->version = 0;
}

/***************************** コマンドの受け付け *****************************/

/* すぐに実行できるコマンドを、呼んだスレッドの中で順に実行する。
 * cq_lock を取った状態で呼ぶ */
static void
pico_command_scheduler (pico_device_data_t *d)
{
  _cl_command_node *node;

  while ((node = d->ready_list))
    {
      assert (pocl_command_is_ready (node->sync.event.event));
      assert (node->sync.event.event->status == CL_SUBMITTED);
      CDL_DELETE (d->ready_list, node);
      POCL_UNLOCK (d->cq_lock);
      pocl_exec_command (node); /* read、write などのコールバックを呼ぶ */
      POCL_LOCK (d->cq_lock);
    }
}

void
pocl_pico_submit (_cl_command_node *node, cl_command_queue cq)
{
  pico_device_data_t *d = node->device->data;

  node->state = POCL_COMMAND_READY;
  POCL_LOCK (d->cq_lock);
  /* 依存が解消していれば ready_list に、残っていれば command_list に入れる */
  pocl_command_push (node, &d->ready_list, &d->command_list);

  POCL_UNLOCK_OBJ (node->sync.event.event);
  pico_command_scheduler (d);
  POCL_UNLOCK (d->cq_lock);
}

void
pocl_pico_flush (cl_device_id device, cl_command_queue cq)
{
  pico_device_data_t *d = device->data;

  POCL_LOCK (d->cq_lock);
  pico_command_scheduler (d);
  POCL_UNLOCK (d->cq_lock);
}

void
pocl_pico_join (cl_device_id device, cl_command_queue cq)
{
  pico_device_data_t *d = device->data;

  POCL_LOCK (d->cq_lock);
  pico_command_scheduler (d);
  POCL_UNLOCK (d->cq_lock);
}

/* event が待っていたイベント（finished）が終わったときに呼ばれる */
void
pocl_pico_notify (cl_device_id device, cl_event event, cl_event finished)
{
  pico_device_data_t *d = device->data;
  _cl_command_node *volatile node = event->command;

  if (finished->status < CL_COMPLETE)
    {
      /* 待っていたコマンドが失敗したので、このコマンドも失敗にする */
      pocl_unlock_events_inorder (event, finished);
      pocl_update_event_failed (CL_FAILED, NULL, 0, event, NULL);
      pocl_lock_events_inorder (finished, event);
      return;
    }

  if (node->state != POCL_COMMAND_READY)
    return;

  if (pocl_command_is_ready (event) && event->status == CL_QUEUED)
    {
      pocl_update_event_submitted (event);
      POCL_LOCK (d->cq_lock);
      CDL_DELETE (d->command_list, node);
      CDL_PREPEND (d->ready_list, node);
      POCL_UNLOCK_OBJ (event);
      pico_command_scheduler (d);
      POCL_LOCK_OBJ (event);
      POCL_UNLOCK (d->cq_lock);
    }
}

/************************** コマンドごとのコールバック **************************/

void
pocl_pico_read (void *data, void *__restrict__ dst_host_ptr,
                pocl_mem_identifier *src_mem_id, cl_mem src_buf,
                size_t offset, size_t size)
{
  pico_device_data_t *d = data;
  if (size == 0)
    return;
  POCL_MSG_PRINT_MEMORY ("pico: READ %08x / size %zu\n",
                         pico_addr (src_mem_id, offset), size);
  PICO_CHECK (d,
              pico_usb_read (&d->usb, pico_addr (src_mem_id, offset),
                             dst_host_ptr, size),
              "READ");
}

void
pocl_pico_write (void *data, const void *__restrict__ src_host_ptr,
                 pocl_mem_identifier *dst_mem_id, cl_mem dst_buf,
                 size_t offset, size_t size)
{
  pico_device_data_t *d = data;
  if (size == 0)
    return;
  POCL_MSG_PRINT_MEMORY ("pico: WRITE %08x / size %zu\n",
                         pico_addr (dst_mem_id, offset), size);
  PICO_CHECK (d,
              pico_usb_write (&d->usb, pico_addr (dst_mem_id, offset),
                              src_host_ptr, size),
              "WRITE");
}

/* デバイスの中のコピーの方法（第 8 章の測定から決める）。
 * 番地と大きさが 4 の倍数なら、どちらのアーキテクチャでも DMA が速い。
 * そうでなければ、Arm 版は memcpy、RISC-V 版は DMA が速い */
static uint32_t
pico_copy_method (pico_device_data_t *d, uint32_t dst, uint32_t src,
                  uint32_t size)
{
  if (((dst | src | size) & 3) == 0)
    return POCL_PICO_COPY_DMA;
  return d->info.arch ? POCL_PICO_COPY_DMA : POCL_PICO_COPY_CPU;
}

static void
pico_copy (pico_device_data_t *d, uint32_t dst, uint32_t src, uint32_t size)
{
  uint32_t us = 0;
  if (size == 0)
    return;
  PICO_CHECK (d,
              pico_usb_copy (&d->usb, dst, src, size,
                             pico_copy_method (d, dst, src, size), &us),
              "COPY");
  POCL_MSG_PRINT_MEMORY ("pico: COPY %08x <- %08x / size %u, %u us\n", dst,
                         src, size, us);
}

void
pocl_pico_copy (void *data, pocl_mem_identifier *dst_mem_id, cl_mem dst_buf,
                pocl_mem_identifier *src_mem_id, cl_mem src_buf,
                size_t dst_offset, size_t src_offset, size_t size)
{
  pico_copy (data, pico_addr (dst_mem_id, dst_offset),
             pico_addr (src_mem_id, src_offset), size);
}

/* 埋める値は、ホストで並べてから WRITE で送る */
void
pocl_pico_memfill (void *data, pocl_mem_identifier *dst_mem_id,
                   cl_mem dst_buf, size_t size, size_t offset,
                   const void *__restrict__ pattern, size_t pattern_size)
{
  char *buf = malloc (size);
  if (buf == NULL)
    POCL_ABORT ("pico: out of host memory\n");
  for (size_t i = 0; i < size; i += pattern_size)
    memcpy (buf + i, pattern, pattern_size);
  pocl_pico_write (data, buf, dst_mem_id, dst_buf, offset, size);
  free (buf);
}

/* 矩形の読み書きとコピーは、1 行ずつ READ、WRITE、COPY にする */
void
pocl_pico_read_rect (void *data, void *__restrict__ dst_host_ptr,
                     pocl_mem_identifier *src_mem_id, cl_mem src_buf,
                     const size_t *buffer_origin, const size_t *host_origin,
                     const size_t *region, size_t buffer_row_pitch,
                     size_t buffer_slice_pitch, size_t host_row_pitch,
                     size_t host_slice_pitch)
{
  size_t b = buffer_origin[2] * buffer_slice_pitch
             + buffer_origin[1] * buffer_row_pitch + buffer_origin[0];
  size_t h = host_origin[2] * host_slice_pitch
             + host_origin[1] * host_row_pitch + host_origin[0];
  for (size_t z = 0; z < region[2]; z++)
    for (size_t y = 0; y < region[1]; y++)
      pocl_pico_read (data,
                      (char *)dst_host_ptr + h + z * host_slice_pitch
                        + y * host_row_pitch,
                      src_mem_id, src_buf,
                      b + z * buffer_slice_pitch + y * buffer_row_pitch,
                      region[0]);
}

void
pocl_pico_write_rect (void *data, const void *__restrict__ src_host_ptr,
                      pocl_mem_identifier *dst_mem_id, cl_mem dst_buf,
                      const size_t *buffer_origin, const size_t *host_origin,
                      const size_t *region, size_t buffer_row_pitch,
                      size_t buffer_slice_pitch, size_t host_row_pitch,
                      size_t host_slice_pitch)
{
  size_t b = buffer_origin[2] * buffer_slice_pitch
             + buffer_origin[1] * buffer_row_pitch + buffer_origin[0];
  size_t h = host_origin[2] * host_slice_pitch
             + host_origin[1] * host_row_pitch + host_origin[0];
  for (size_t z = 0; z < region[2]; z++)
    for (size_t y = 0; y < region[1]; y++)
      pocl_pico_write (data,
                       (const char *)src_host_ptr + h + z * host_slice_pitch
                         + y * host_row_pitch,
                       dst_mem_id, dst_buf,
                       b + z * buffer_slice_pitch + y * buffer_row_pitch,
                       region[0]);
}

void
pocl_pico_copy_rect (void *data, pocl_mem_identifier *dst_mem_id,
                     cl_mem dst_buf, pocl_mem_identifier *src_mem_id,
                     cl_mem src_buf, const size_t *dst_origin,
                     const size_t *src_origin, const size_t *region,
                     size_t dst_row_pitch, size_t dst_slice_pitch,
                     size_t src_row_pitch, size_t src_slice_pitch)
{
  uint32_t dst = pico_addr (dst_mem_id, dst_origin[2] * dst_slice_pitch
                                          + dst_origin[1] * dst_row_pitch
                                          + dst_origin[0]);
  uint32_t src = pico_addr (src_mem_id, src_origin[2] * src_slice_pitch
                                          + src_origin[1] * src_row_pitch
                                          + src_origin[0]);
  for (size_t z = 0; z < region[2]; z++)
    for (size_t y = 0; y < region[1]; y++)
      pico_copy (data, dst + z * dst_slice_pitch + y * dst_row_pitch,
                 src + z * src_slice_pitch + y * src_row_pitch, region[0]);
}

/* マップ：ホストの写し（map->host_ptr）に読む。
 * host_ptr は、PoCL が get_mapping_ptr で用意する */
cl_int
pocl_pico_map_mem (void *data, pocl_mem_identifier *src_mem_id,
                   cl_mem src_buf, mem_mapping_t *map)
{
  /* 上書きするだけのマップなら、読まなくてよい */
  if (map->map_flags & CL_MAP_WRITE_INVALIDATE_REGION)
    return CL_SUCCESS;
  pocl_pico_read (data, map->host_ptr, src_mem_id, src_buf, map->offset,
                  map->size);
  return CL_SUCCESS;
}

/* アンマップ：書き込み用のマップなら、ホストの写しを書き戻す */
cl_int
pocl_pico_unmap_mem (void *data, pocl_mem_identifier *dst_mem_id,
                     cl_mem dst_buf, mem_mapping_t *map)
{
  if (map->map_flags != CL_MAP_READ)
    pocl_pico_write (data, map->host_ptr, dst_mem_id, dst_buf, map->offset,
                     map->size);
  return CL_SUCCESS;
}
