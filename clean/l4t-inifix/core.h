/* SPDX-License-Identifier: BSD-2-Clause-Patent
 * L4tIniFix core: pure logic, no libc, no UEFI. Built for the EFI app and for host tests. */
#ifndef L4TINIFIX_CORE_H
#define L4TINIFIX_CORE_H
#include <stdint.h>
#include <stddef.h>

/* read `count` logical blocks (of the whole disk) starting at `lba` into buf; 0 = ok */
typedef int (*IxReadFn)(void *ctx, uint64_t lba, uint32_t count, void *buf);

/* Linux partition number (the N of mmcblk0pN) of the partition that starts at part_start.
 * GPT: entry index + 1. MBR: primary slot 1..4, logical partitions 5.. in EBR chain order.
 * returns 0 and sets *num, or -1 if not found / unreadable. bs = 512..4096 */
int ix_linux_partnum(IxReadFn rd, void *ctx, uint32_t bs, uint64_t part_start, uint32_t *num);

/* label of an ext2/3/4 filesystem from the first 2048 bytes of the partition. 0 = ext fs found */
int ix_ext_label(const uint8_t *first2k, char label[17]);

typedef struct { uint32_t num; char label[17]; } IxExt;

typedef enum {
  IX_SAME = 1,   /* rootdev already points at the ext4 whose label is id */
  IX_FIX,        /* rootdev will be changed */
  IX_NOMATCH,    /* no ext4 with label == id: left alone */
  IX_AMBIG,      /* several ext4 with label == id, or several rootdev lines: left alone */
} IxStatus;

typedef struct {
  char section[32];
  char id[24];
  uint32_t oldnum, newnum;
  IxStatus st;
} IxItem;

#define IX_MAXITEMS 32
typedef struct { IxItem item[IX_MAXITEMS]; int n; int nfix; } IxReport;

/* Rewrites only the digits of `rootdev=mmcblk0pN` in [section]s that have l4t=1, id=<label>, no emmc=1.
 * Everything else (line endings, comments, order) is copied byte for byte.
 * returns the output length, -1 if out is too small, -2 if the file has too many sections. */
long ix_fix(const char *in, size_t len, const IxExt *ext, int next, char *out, size_t outcap, IxReport *rep);

#endif
