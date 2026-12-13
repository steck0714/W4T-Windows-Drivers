/* SPDX-License-Identifier: GPL-2.0-only */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "winxpath.h"

static int is(const char *s)
{
    unsigned short w[128];
    unsigned int i, n = (unsigned int)strlen(s);
    for (i = 0; i < n; i++) w[i] = (unsigned char)s[i];
    return winx_is_root_efi(w, n);
}

int main(void)
{
    assert(is("\\EFI") && is("\\efi") && is("\\EFI\\") && is("\\Efi\\Microsoft\\Boot\\BCD"));
    assert(!is("") && !is("\\") && !is("\\EF") && !is("\\EFIX") && !is("\\EFI.bak") && !is("EFI\\a"));
    assert(!is("\\switchroot\\winx\\windows\\EFI\\Microsoft"));   /* already redirected: must not loop */
    assert(!is("\\foo\\EFI") && !is("\\ EFI"));
    puts("winxpath test PASS");
    return 0;
}
