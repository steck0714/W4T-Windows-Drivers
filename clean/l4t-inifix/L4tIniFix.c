/* SPDX-License-Identifier: BSD-2-Clause-Patent
 *
 * L4tIniFix.efi - if the SD card was repartitioned, the "rootdev=mmcblk0pN" in the hekate L4T ini files points at the
 * wrong partition. This finds the ext4 whose label is the entry's id= (this is how switchroot's initramfs finds it
 * too), and corrects only the number after "mmcblk0p". A backup of each file is written once (<name>.bak).
 * Nothing is written without a key press. Not tested on a console.
 */
#include <Uefi.h>
#include <Protocol/BlockIo.h>
#include <Protocol/SimpleFileSystem.h>
#include <Protocol/DevicePath.h>
#include <Guid/FileInfo.h>
#include "core.h"

static EFI_GUID gBio  = { 0x964E5B21, 0x6459, 0x11D2, { 0x8E, 0x39, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B } };
static EFI_GUID gSfs  = { 0x964E5B22, 0x6459, 0x11D2, { 0x8E, 0x39, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B } };
static EFI_GUID gDp   = { 0x09576E91, 0x6D3F, 0x11D2, { 0x8E, 0x39, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B } };
static EFI_GUID gFi   = { 0x09576E92, 0x6D3F, 0x11D2, { 0x8E, 0x39, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B } };

/* freestanding: the compiler may emit these */
void *memcpy(void *d, const void *s, size_t n) { unsigned char *a = d; const unsigned char *b = s; while (n--) *a++ = *b++; return d; }
void *memmove(void *d, const void *s, size_t n)
{
  unsigned char *a = d; const unsigned char *b = s;
  if (a < b) while (n--) *a++ = *b++; else { a += n; b += n; while (n--) *--a = *--b; }
  return d;
}
void *memset(void *d, int c, size_t n) { unsigned char *a = d; while (n--) *a++ = (unsigned char)c; return d; }
int memcmp(const void *x, const void *y, size_t n)
{
  const unsigned char *a = x, *b = y;
  while (n--) { if (*a != *b) return *a - *b; a++; b++; }
  return 0;
}

static EFI_SYSTEM_TABLE *ST;
static EFI_BOOT_SERVICES *BS;

static void say(const char *s)
{
  CHAR16 buf[160]; UINTN i = 0;
  for (;;) {
    char c = *s++;
    if (c == '\n') { if (i > 156) { buf[i] = 0; ST->ConOut->OutputString(ST->ConOut, buf); i = 0; } buf[i++] = '\r'; buf[i++] = '\n'; }
    else if (c) buf[i++] = (CHAR16)(unsigned char)c;
    if (!c || i > 156) { buf[i] = 0; ST->ConOut->OutputString(ST->ConOut, buf); i = 0; if (!c) break; }
  }
}
static void sayn(UINT64 v) { char t[24]; int n = 22; t[23] = 0; do { t[n--] = (char)('0' + v % 10); v /= 10; } while (v); say(t + n + 1); }
static void saywide(const CHAR16 *w) { char t[160]; int i = 0; while (*w && i < 150) t[i++] = (char)*w++; t[i] = 0; say(t); }

static UINT16 dplen(const EFI_DEVICE_PATH_PROTOCOL *n) { return (UINT16)(n->Length[0] | (n->Length[1] << 8)); }
static int dpend(const EFI_DEVICE_PATH_PROTOCOL *n) { return n->Type == 0x7F && n->SubType == 0xFF; }
static const EFI_DEVICE_PATH_PROTOCOL *dpnext(const EFI_DEVICE_PATH_PROTOCOL *n) { return (const EFI_DEVICE_PATH_PROTOCOL *)((const UINT8 *)n + dplen(n)); }
static UINTN dpsize(const EFI_DEVICE_PATH_PROTOCOL *n) { UINTN s = 0; while (!dpend(n)) { s += dplen(n); n = dpnext(n); } return s + dplen(n); }

typedef struct {
  EFI_HANDLE h;
  EFI_BLOCK_IO_PROTOCOL *bio;
  const EFI_DEVICE_PATH_PROTOCOL *dp;
  const HARDDRIVE_DEVICE_PATH *hd;
  UINTN prefix;               /* bytes of device path before the hard drive node */
  EFI_FILE_PROTOCOL *root;    /* FAT with bootloader\ if any */
} Part;

#define MAXP 64
static Part parts[MAXP]; static int nparts;
static EFI_HANDLE disks[MAXP]; static EFI_BLOCK_IO_PROTOCOL *diskbio[MAXP]; static const EFI_DEVICE_PATH_PROTOCOL *diskdp[MAXP]; static int ndisks;

typedef struct { EFI_BLOCK_IO_PROTOCOL *bio; UINT8 *buf; } RdCtx;
static UINT8 iobuf[8192 + 64];
static UINT8 *aligned(EFI_BLOCK_IO_PROTOCOL *b) { UINTN a = b->Media->IoAlign ? b->Media->IoAlign : 1; UINTN p = (UINTN)iobuf; return (UINT8 *)((p + a - 1) / a * a); }

static int rd_disk(void *c, uint64_t lba, uint32_t cnt, void *out)
{
  EFI_BLOCK_IO_PROTOCOL *b = c; UINT8 *tmp = aligned(b); UINTN n = (UINTN)cnt * b->Media->BlockSize;
  if (n > 4096) return -1;
  if (b->ReadBlocks(b, b->Media->MediaId, lba, n, tmp)) return -1;
  memcpy(out, tmp, n); return 0;
}

#define IOMAX 262144
static char inbuf[IOMAX], outbuf[IOMAX + 1024];

static int fread_all(EFI_FILE_PROTOCOL *dir, const CHAR16 *name, char *buf, UINTN *len)
{
  EFI_FILE_PROTOCOL *f; UINTN tot = 0;
  if (dir->Open(dir, &f, (CHAR16 *)name, EFI_FILE_MODE_READ, 0)) return -1;
  for (;;) {
    UINTN n = IOMAX - tot;
    if (!n) { f->Close(f); return -2; }
    if (f->Read(f, &n, buf + tot)) { f->Close(f); return -1; }
    if (!n) break;
    tot += n;
  }
  f->Close(f); *len = tot; return 0;
}

static int fwrite_new(EFI_FILE_PROTOCOL *dir, const CHAR16 *name, const char *buf, UINTN len, int create)
{
  EFI_FILE_PROTOCOL *f; UINTN n = len; UINT8 infobuf[600]; UINTN isz = sizeof infobuf;
  if (dir->Open(dir, &f, (CHAR16 *)name, EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | (create ? EFI_FILE_MODE_CREATE : 0), 0)) return -1;
  /* A file we were creating must not survive a failed write: the next run would take it for a valid backup. */
  if (f->SetPosition(f, 0) || f->Write(f, &n, (void *)buf) || n != len) { if (create) f->Delete(f); else f->Close(f); return -1; }
  if (f->GetInfo(f, &gFi, &isz, infobuf) == 0) {
    EFI_FILE_INFO *fi = (EFI_FILE_INFO *)infobuf;
    if (fi->FileSize != len) { fi->FileSize = len; if (f->SetInfo(f, &gFi, isz, infobuf)) { if (create) f->Delete(f); else f->Close(f); return -1; } }
  }
  if (f->Flush(f) && create) { f->Delete(f); return -1; }
  f->Close(f); return 0;
}

static int key_confirm(void)
{
  EFI_INPUT_KEY k; UINTN idx;
  for (;;) {
    BS->WaitForEvent(1, &ST->ConIn->WaitForKey, &idx);
    if (ST->ConIn->ReadKeyStroke(ST->ConIn, &k)) continue;
    return k.UnicodeChar == L'y' || k.UnicodeChar == L'Y' || k.UnicodeChar == L'\r';
  }
}
static void key_any(void)
{
  EFI_INPUT_KEY k; UINTN idx;
  say("\nPress any key to exit.\n");
  for (;;) { BS->WaitForEvent(1, &ST->ConIn->WaitForKey, &idx); if (!ST->ConIn->ReadKeyStroke(ST->ConIn, &k)) return; }
}

/* one ini file that needs a change */
typedef struct { CHAR16 path[64]; UINTN len, newlen; char *data_in, *data_out; } Change;

static int ini_name(const CHAR16 *n)
{
  UINTN l = 0; while (n[l]) l++;
  return l > 4 && n[l - 4] == L'.' && (n[l - 3] | 32) == L'i' && (n[l - 2] | 32) == L'n' && (n[l - 1] | 32) == L'i';
}

static void show_report(const CHAR16 *path, const IxReport *r)
{
  int i;
  for (i = 0; i < r->n; i++) {
    const IxItem *it = &r->item[i];
    say("  "); saywide(path); say(" ["); say(it->section); say("] id="); say(it->id); say(": ");
    switch (it->st) {
    case IX_SAME: say("rootdev=mmcblk0p"); sayn(it->oldnum); say(" is correct\n"); break;
    case IX_FIX: say("rootdev mmcblk0p"); sayn(it->oldnum); say(" -> mmcblk0p"); sayn(it->newnum); say("\n"); break;
    case IX_NOMATCH: say("no ext4 labeled "); say(it->id); say(" on this card, left alone\n"); break;
    case IX_AMBIG: say("ambiguous (several matches), left alone\n"); break;
    }
  }
}

EFI_STATUS EFIAPI EfiMain(EFI_HANDLE image, EFI_SYSTEM_TABLE *st)
{
  EFI_HANDLE *hs; UINTN nh, i, j; int fatidx, total_fix = 0, nchg = 0, errors = 0;
  static Change chg[16];
  EFI_FILE_PROTOCOL *sdroot = NULL;   /* the volume that was analysed; the only one we write to */
  static IxExt ext[32]; int next = 0;
  (void)image; ST = st; BS = st->BootServices;

  say("L4tIniFix: checks rootdev= in the hekate L4T ini files against the ext4 label (id=)\n\n");
  if (BS->LocateHandleBuffer(ByProtocol, &gBio, NULL, &nh, &hs)) { say("no block devices\n"); key_any(); return EFI_NOT_FOUND; }

  for (i = 0; i < nh && nparts < MAXP && ndisks < MAXP; i++) {
    EFI_BLOCK_IO_PROTOCOL *b; const EFI_DEVICE_PATH_PROTOCOL *dp, *n, *hdn = NULL, *hd1 = NULL;
    if (BS->HandleProtocol(hs[i], &gBio, (void **)&b) || !b->Media->MediaPresent) continue;
    if (BS->HandleProtocol(hs[i], &gDp, (void **)&dp)) continue;
    if (!b->Media->LogicalPartition) { disks[ndisks] = hs[i]; diskbio[ndisks] = b; diskdp[ndisks] = dp; ndisks++; continue; }
    /* a logical partition is a child of its extended partition: HD(2,..)/HD(1,..). The disk is what comes before the
     * FIRST hard drive node; the partition start (absolute LBA) is in the LAST one. */
    for (n = dp; !dpend(n); n = dpnext(n)) if (n->Type == 4 && n->SubType == 1) { if (!hd1) hd1 = n; hdn = n; }
    if (!hdn) continue;
    parts[nparts].h = hs[i]; parts[nparts].bio = b; parts[nparts].dp = dp; parts[nparts].hd = (const HARDDRIVE_DEVICE_PATH *)hdn;
    parts[nparts].prefix = (UINTN)((const UINT8 *)hd1 - (const UINT8 *)dp); parts[nparts].root = NULL;
    nparts++;
  }

  fatidx = 0;
  for (i = 0; i < (UINTN)nparts; i++) {
    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *sfs; EFI_FILE_PROTOCOL *root, *bl;
    if (BS->HandleProtocol(parts[i].h, &gSfs, (void **)&sfs) || sfs->OpenVolume(sfs, &root)) continue;
    if (root->Open(root, &bl, L"\\bootloader", EFI_FILE_MODE_READ, 0)) { root->Close(root); continue; }
    bl->Close(bl); parts[i].root = root; fatidx++;
  }
  if (!fatidx) { say("No FAT partition with \\bootloader found.\n"); key_any(); return EFI_NOT_FOUND; }

  for (i = 0; i < (UINTN)nparts; i++) {
    EFI_BLOCK_IO_PROTOCOL *dsk = NULL; IxReport *rep; CHAR16 *dirs[2]; int d;
    static IxReport reports[1];
    if (!parts[i].root) continue;
    for (j = 0; j < (UINTN)ndisks; j++)
      if (dpsize(diskdp[j]) == parts[i].prefix + 4 && !memcmp(diskdp[j], parts[i].dp, parts[i].prefix)) dsk = diskbio[j];
    if (!dsk) { say("Cannot find the disk that holds the FAT partition.\n"); errors++; continue; }
    sdroot = parts[i].root;

    next = 0;
    for (j = 0; j < (UINTN)nparts; j++) {
      UINT8 *buf; UINTN need; uint32_t num; char lab[17];
      if (j == i || parts[j].prefix != parts[i].prefix || memcmp(parts[j].dp, parts[i].dp, parts[i].prefix)) continue;
      need = (2048 + parts[j].bio->Media->BlockSize - 1) / parts[j].bio->Media->BlockSize * parts[j].bio->Media->BlockSize;
      if (need > 4096) continue;
      buf = aligned(parts[j].bio);
      if (parts[j].bio->ReadBlocks(parts[j].bio, parts[j].bio->Media->MediaId, 0, need, buf)) continue;
      if (ix_ext_label(buf, lab)) continue;
      if (ix_linux_partnum(rd_disk, dsk, dsk->Media->BlockSize, parts[j].hd->PartitionStart, &num)) { say("Cannot work out the Linux partition number of an ext partition.\n"); errors++; continue; }
      if (next < 32) { ext[next].num = num; memcpy(ext[next].label, lab, 17); next++; }
      say("  ext4 \""); say(lab); say("\" = mmcblk0p"); sayn(num); say("\n");
    }
    if (!next) say("  (no ext2/3/4 partitions on this card)\n");

    dirs[0] = L"\\bootloader"; dirs[1] = L"\\bootloader\\ini";
    for (d = 0; d < 2; d++) {
      EFI_FILE_PROTOCOL *dir; static UINT8 ib[1024];
      CHAR16 names[24][40]; int nn = 0, k;
      if (d == 0) { memcpy(names[0], L"hekate_ipl.ini", sizeof(L"hekate_ipl.ini")); nn = 1; }
      else {
        if (parts[i].root->Open(parts[i].root, &dir, dirs[1], EFI_FILE_MODE_READ, 0)) continue;
        for (;;) {
          UINTN sz = sizeof ib; EFI_FILE_INFO *fi = (EFI_FILE_INFO *)ib;
          if (dir->Read(dir, &sz, ib) || !sz) break;
          if (!(fi->Attribute & EFI_FILE_DIRECTORY) && ini_name(fi->FileName) && nn < 24) {
            UINTN l = 0; while (fi->FileName[l] && l < 39) { names[nn][l] = fi->FileName[l]; l++; } names[nn][l] = 0; nn++;
          }
        }
        dir->Close(dir);
      }
      for (k = 0; k < nn && nchg < 16; k++) {
        CHAR16 path[64]; UINTN l = 0, m = 0, len = 0; long out; int rc;
        for (; dirs[d][l] && l < 40; l++) path[l] = dirs[d][l];
        path[l++] = L'\\'; while (names[k][m] && l < 62) path[l++] = names[k][m++]; path[l] = 0;
        rc = fread_all(parts[i].root, path, inbuf, &len);
        if (rc) { if (rc == -2) { say("  too big, skipped: "); saywide(path); say("\n"); } continue; }
        rep = &reports[0];
        out = ix_fix(inbuf, len, ext, next, outbuf, sizeof outbuf, rep);
        if (out < 0) { say("  cannot process "); saywide(path); say("\n"); errors++; continue; }
        show_report(path, rep);
        if (rep->nfix) {
          Change *c = &chg[nchg++]; UINTN q;
          memcpy(c->path, path, sizeof path); c->len = len; c->newlen = (UINTN)out;
          (void)q; BS->AllocatePool(EfiLoaderData, len + 1, (void **)&c->data_in); BS->AllocatePool(EfiLoaderData, (UINTN)out + 1, (void **)&c->data_out);
          memcpy(c->data_in, inbuf, len); memcpy(c->data_out, outbuf, (UINTN)out);
          total_fix += rep->nfix;
        }
      }
    }
    break;   /* one SD card */
  }

  if (!total_fix) { say("\nNothing to change.\n"); key_any(); return errors ? EFI_ABORTED : EFI_SUCCESS; }

  say("\n"); sayn((UINT64)total_fix); say(" entr"); say(total_fix == 1 ? "y" : "ies"); say(" in "); sayn((UINT64)nchg); say(" file(s) will be changed. Only the number after mmcblk0p is edited.\n");
  say("The original of each file is kept as <name>.bak.\nPress Y or Enter to apply, any other key to cancel.\n");
  if (!key_confirm()) { say("\nCancelled. Nothing was changed.\n"); key_any(); return EFI_ABORTED; }

  for (i = 0; i < (UINTN)nchg; i++) {
    EFI_FILE_PROTOCOL *root = sdroot, *probe; CHAR16 bak[72]; UINTN l = 0; char *chk; UINTN clen = 0; int ok = 0;
    while (chg[i].path[l]) { bak[l] = chg[i].path[l]; l++; }
    bak[l++] = L'.'; bak[l++] = L'b'; bak[l++] = L'a'; bak[l++] = L'k'; bak[l] = 0;
    if (root->Open(root, &probe, bak, EFI_FILE_MODE_READ, 0) == 0) { probe->Close(probe); say("  backup already exists, kept: "); }
    else if (fwrite_new(root, bak, chg[i].data_in, chg[i].len, 1)) { say("  cannot write backup, skipping: "); saywide(chg[i].path); say("\n"); errors++; continue; }
    else say("  backup written: ");
    saywide(bak); say("\n");
    if (fwrite_new(root, chg[i].path, chg[i].data_out, chg[i].newlen, 0)) { say("  WRITE FAILED: "); saywide(chg[i].path); say("\n"); errors++; continue; }
    BS->AllocatePool(EfiLoaderData, IOMAX, (void **)&chk);
    if (fread_all(root, chg[i].path, chk, &clen) == 0 && clen == chg[i].newlen && !memcmp(chk, chg[i].data_out, clen)) ok = 1;
    BS->FreePool(chk);
    say(ok ? "  fixed and verified: " : "  VERIFY FAILED: "); saywide(chg[i].path); say("\n");
    if (!ok) errors++;
  }
  say(errors ? "\nFinished with errors.\n" : "\nDone.\n");
  key_any();
  return errors ? EFI_DEVICE_ERROR : EFI_SUCCESS;
}
