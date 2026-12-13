/* SPDX-License-Identifier: GPL-2.0-only
 * Which paths WinxRemapFlt redirects. No Windows headers here, so it can be tested on any host. */
#pragma once

#define WINX_PREFIX      L"\\switchroot\\winx\\windows"     /* put in front of a redirected path */
#define WINX_REAL_EFI    L"\\switchroot\\winx\\windows\\EFI"
#define WINX_ROOT_EFI    L"\\EFI"

/* rest = the path after the volume name, e.g. \EFI\Microsoft\Boot\BCD ; chars = its length in UTF-16 units.
 * True only for \EFI itself and things below it (not \EFIX, not \foo\EFI). */
static __inline int winx_is_root_efi(const unsigned short *rest, unsigned int chars)
{
    if (chars < 4 || rest[0] != '\\') return 0;
    if ((rest[1] | 0x20) != 'e' || (rest[2] | 0x20) != 'f' || (rest[3] | 0x20) != 'i') return 0;
    return chars == 4 || rest[4] == '\\';
}
