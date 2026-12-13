/* SPDX-License-Identifier: MIT */
/*
 * Copyright (c) 2014, NVIDIA CORPORATION. All rights reserved.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation files (the "Software"),
 * to deal in the Software without restriction, including without limitation
 * the rights to use, copy, modify, merge, publish, distribute, sublicense,
 * and/or sell copies of the Software, and to permit persons to whom the
 * Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL
 * THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
 * DEALINGS IN THE SOFTWARE.
 */
/* The register sequence of gk20a_privring_init_privring_ring() from Linux
 * drivers/gpu/drm/nouveau/nvkm/subdev/privring/gk20a.c, rewritten for the gp_io callbacks of GpuPing. */
#include "gpuping.h"

#define BAR0 0x57000000u
#define WR(off, v) do { io->log(io->ctx, "ring: write " #off, (v)); io->write32(io->ctx, BAR0 + (off), (v)); } while (0)
#define RD(off)    io->read32(io->ctx, BAR0 + (off))

void gp_privring_init(const gp_io *io)
{
    WR(0x137250, RD(0x137250) & ~0x3fu);

    WR(0x000200, RD(0x000200) & ~0x20u);
    io->delay_us(io->ctx, 20);
    WR(0x000200, RD(0x000200) | 0x20u);

    WR(0x12004c, 0x4);
    WR(0x122204, 0x2);
    (void)RD(0x122204);

    /* longer clock timeout */
    WR(0x122354, 0x800);
    WR(0x128328, 0x800);
    WR(0x124320, 0x800);

    io->delay_us(io->ctx, 100);
    io->log(io->ctx, "ring: status 0x120058", RD(0x120058));
}
