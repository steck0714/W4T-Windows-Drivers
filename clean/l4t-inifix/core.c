/* SPDX-License-Identifier: BSD-2-Clause-Patent */
#include "core.h"

static uint32_t rd16(const uint8_t *p) { return p[0] | (p[1] << 8); }
static uint32_t rd32(const uint8_t *p) { return p[0] | (p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static uint64_t rd64(const uint8_t *p) { return rd32(p) | ((uint64_t)rd32(p + 4) << 32); }

/* ---------- partition numbers ---------- */
static int gpt_num(IxReadFn rd, void *ctx, uint32_t bs, uint64_t start, const uint8_t *hdr, uint32_t *num)
{
  uint8_t sec[4096];
  uint64_t elba = rd64(hdr + 72);
  uint32_t cnt = rd32(hdr + 80), esz = rd32(hdr + 84), i;
  uint64_t cur = ~0ull;
  if (esz < 128 || esz > bs || (bs % esz) || cnt == 0 || cnt > 4096) return -1;
  for (i = 0; i < cnt; i++) {
    uint64_t off = (uint64_t)i * esz, lba = elba + off / bs;
    const uint8_t *e;
    uint32_t k;
    int empty = 1;
    if (lba != cur) { if (rd(ctx, lba, 1, sec)) return -1; cur = lba; }
    e = sec + (off % bs);
    for (k = 0; k < 16; k++) if (e[k]) { empty = 0; break; }
    if (!empty && rd64(e + 32) == start) { *num = i + 1; return 0; }
  }
  return -1;
}

static int is_ext_type(uint8_t t) { return t == 0x05 || t == 0x0F || t == 0x85; }

static int mbr_num(IxReadFn rd, void *ctx, uint64_t start, const uint8_t *mbr, uint32_t *num)
{
  uint8_t ebr[4096];
  uint64_t ext_start = 0, cur;
  uint32_t i, n = 5, guard;
  for (i = 0; i < 4; i++) {
    const uint8_t *e = mbr + 446 + 16 * i;
    uint32_t s = rd32(e + 8), sz = rd32(e + 12);
    if (e[4] == 0 || sz == 0) continue;
    if (is_ext_type(e[4])) { if (!ext_start) ext_start = s; continue; }
    if (s == start) { *num = i + 1; return 0; }
  }
  if (!ext_start) return -1;
  cur = ext_start;
  for (guard = 0; guard < 128; guard++) {
    const uint8_t *e0, *e1;
    if (rd(ctx, cur, 1, ebr)) return -1;
    if (rd16(ebr + 510) != 0xAA55) return -1;
    e0 = ebr + 446; e1 = ebr + 446 + 16;
    if (e0[4] != 0 && rd32(e0 + 12) != 0) {
      if (cur + rd32(e0 + 8) == start) { *num = n; return 0; }
      n++;
    }
    if (!is_ext_type(e1[4]) || rd32(e1 + 8) == 0) break;
    cur = ext_start + rd32(e1 + 8);
  }
  return -1;
}

int ix_linux_partnum(IxReadFn rd, void *ctx, uint32_t bs, uint64_t part_start, uint32_t *num)
{
  uint8_t sec[4096];
  static const char sig[8] = { 'E','F','I',' ','P','A','R','T' };
  uint32_t i;
  int gpt = 1;
  if (bs < 512 || bs > 4096) return -1;
  /* GPT first: Linux and UEFI both prefer it over a (hybrid) MBR */
  if (rd(ctx, 1, 1, sec) == 0) {
    for (i = 0; i < 8; i++) if ((char)sec[i] != sig[i]) gpt = 0;
    if (gpt) return gpt_num(rd, ctx, bs, part_start, sec, num);
  }
  if (rd(ctx, 0, 1, sec)) return -1;
  if (rd16(sec + 510) != 0xAA55) return -1;
  return mbr_num(rd, ctx, part_start, sec, num);
}

/* ---------- ext label ---------- */
int ix_ext_label(const uint8_t *b, char label[17])
{
  const uint8_t *sb = b + 1024;
  uint32_t i;
  if (rd16(sb + 0x38) != 0xEF53) return -1;
  for (i = 0; i < 16 && sb[0x78 + i]; i++) label[i] = (char)sb[0x78 + i];
  label[i] = 0;
  return 0;
}

/* ---------- ini ---------- */
typedef struct {
  size_t hdr, hdr_end;           /* the [name] line */
  int l4t, emmc;
  char id[24]; int has_id;
  int nroot; size_t dstart, dend; uint32_t rootnum; int root_ok;
} Sec;

#define MAXSEC 64
typedef struct { size_t pos, end; uint32_t num; } Edit;

static int starts(const char *p, const char *e, const char *key)
{
  while (*key) { if (p >= e || *p != *key) return 0; p++; key++; }
  return 1;
}

static size_t trim_end(const char *s, size_t a, size_t b)
{
  while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t')) b--;
  return b;
}

static int u2s(uint32_t v, char *d)
{
  char t[12]; int n = 0, i;
  do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v);
  for (i = 0; i < n; i++) d[i] = t[n - 1 - i];
  return n;
}

static void sec_reset(Sec *s) { char *p = (char *)s; size_t i; for (i = 0; i < sizeof *s; i++) p[i] = 0; }

long ix_fix(const char *in, size_t len, const IxExt *ext, int next, char *out, size_t outcap, IxReport *rep)
{
  Sec secs[MAXSEC];
  Edit ed[MAXSEC];
  int nsec = 0, ned = 0, cur = -1, i;
  size_t p = 0, o = 0, prev = 0;

  rep->n = 0; rep->nfix = 0;
  while (p < len) {
    size_t ls = p, le = p, eol;
    const char *a, *e;
    while (le < len && in[le] != '\n' && in[le] != '\r') le++;
    eol = le;
    if (eol < len && in[eol] == '\r') eol++;
    if (eol < len && in[eol] == '\n') eol++;
    p = eol;
    a = in + ls; e = in + le;
    if (le > ls && *a == '[') {
      if (nsec == MAXSEC) return -2;
      cur = nsec++; sec_reset(&secs[cur]);
      secs[cur].hdr = ls; secs[cur].hdr_end = le;
      continue;
    }
    if (cur < 0 || le == ls) continue;
    if (*a == ';' || *a == '#') continue;
    {
      Sec *s = &secs[cur];
      size_t vs, ve;
      if (starts(a, e, "l4t=")) { vs = ls + 4; ve = trim_end(in, vs, le); if (ve - vs == 1 && in[vs] == '1') s->l4t = 1; }
      else if (starts(a, e, "emmc=")) { vs = ls + 5; ve = trim_end(in, vs, le); if (ve - vs == 1 && in[vs] == '1') s->emmc = 1; }
      else if (starts(a, e, "id=")) {
        size_t n, k;
        vs = ls + 3; ve = trim_end(in, vs, le); n = ve - vs;
        if (n > 0 && n < sizeof s->id) { for (k = 0; k < n; k++) s->id[k] = in[vs + k]; s->id[n] = 0; s->has_id = 1; }
        else s->has_id = 0;
      }
      else if (starts(a, e, "rootdev=")) {
        vs = ls + 8; ve = trim_end(in, vs, le);
        s->nroot++;
        if (starts(in + vs, in + ve, "mmcblk0p") && ve > vs + 8) {
          size_t k; uint32_t v = 0; int ok = 1;
          for (k = vs + 8; k < ve; k++) {
            if (in[k] < '0' || in[k] > '9') { ok = 0; break; }
            v = v * 10 + (uint32_t)(in[k] - '0');
            if (v > 99999) { ok = 0; break; }
          }
          s->root_ok = ok; s->dstart = vs + 8; s->dend = ve; s->rootnum = v;
        } else s->root_ok = 0;
      }
    }
  }

  for (i = 0; i < nsec; i++) {
    Sec *s = &secs[i];
    IxItem *it;
    int k, match = 0; uint32_t target = 0;
    if (!s->l4t || !s->has_id || s->emmc || s->nroot == 0 || (s->nroot == 1 && !s->root_ok)) continue;
    if (rep->n == IX_MAXITEMS) break;
    it = &rep->item[rep->n++];
    {
      size_t k2, n = s->hdr_end - s->hdr - 1;
      if (n > 0 && in[s->hdr + n] == ']') n--;           /* drop ']' */
      if (n > sizeof it->section - 1) n = sizeof it->section - 1;
      for (k2 = 0; k2 < n; k2++) it->section[k2] = in[s->hdr + 1 + k2];
      it->section[n] = 0;
    }
    for (k = 0; k < 24; k++) it->id[k] = s->id[k];
    it->oldnum = s->rootnum; it->newnum = s->rootnum;
    if (s->nroot > 1) { it->st = IX_AMBIG; continue; }
    for (k = 0; k < next; k++) {
      int j = 0, eq = 1;
      for (;; j++) { if (ext[k].label[j] != s->id[j]) { eq = 0; break; } if (!s->id[j]) break; }
      if (eq) { match++; target = ext[k].num; }
    }
    if (match == 0) it->st = IX_NOMATCH;
    else if (match > 1) it->st = IX_AMBIG;
    else if (target == s->rootnum) it->st = IX_SAME;
    else {
      it->st = IX_FIX; it->newnum = target; rep->nfix++;
      ed[ned].pos = s->dstart; ed[ned].end = s->dend; ed[ned].num = target; ned++;
    }
  }

  for (i = 0; i < ned; i++) {
    char dig[12]; int nd = u2s(ed[i].num, dig), k;
    size_t seg = ed[i].pos - prev;
    if (o + seg + (size_t)nd > outcap) return -1;
    for (size_t j = 0; j < seg; j++) out[o + j] = in[prev + j];
    o += seg;
    for (k = 0; k < nd; k++) out[o++] = dig[k];
    prev = ed[i].end;
  }
  if (o + (len - prev) > outcap) return -1;
  for (size_t j = 0; j < len - prev; j++) out[o + j] = in[prev + j];
  o += len - prev;
  return (long)o;
}
