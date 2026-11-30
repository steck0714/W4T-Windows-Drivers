/* W4T-CREDIT-BEGIN
 * Origin : hayato41200/Windows-for-Switch-Drivers, branch gpu-h3 (ebe0b13), mesa/buildenv/deps (H3 build environment).
 * Authors: hayato41200 (and contributors). The upstream file has no author or copyright line,
 *          so per-file authorship is not recorded here.
 * License: GPL-2.0, from the LICENSE of the upstream repository (the file has no SPDX tag of its own).
 * Credit block added by W4T (2026-11-30); full table in CREDITS.md.
 * W4T-CREDIT-END */
/* H3 compat for Windows: drm-uapi/drm.h includes <sys/ioccom.h> on non-Linux.
 * BSD-style encodings; these ioctl numbers are never sent to a kernel here. */
#ifndef H3_COMPAT_SYS_IOCCOM_H
#define H3_COMPAT_SYS_IOCCOM_H
#define IOCPARM_MASK 0x1fffu
#define IOC_VOID     0x20000000u
#define IOC_OUT      0x40000000u
#define IOC_IN       0x80000000u
#define IOC_INOUT    (IOC_IN | IOC_OUT)
#define _IOC(inout, group, num, len) \
   ((unsigned long)((inout) | (((len) & IOCPARM_MASK) << 16) | ((group) << 8) | (num)))
#define _IO(g, n)        _IOC(IOC_VOID, (g), (n), 0)
#define _IOR(g, n, t)    _IOC(IOC_OUT, (g), (n), sizeof(t))
#define _IOW(g, n, t)    _IOC(IOC_IN, (g), (n), sizeof(t))
#define _IOWR(g, n, t)   _IOC(IOC_INOUT, (g), (n), sizeof(t))
#endif
