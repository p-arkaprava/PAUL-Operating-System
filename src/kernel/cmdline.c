/* src/kernel/cmdline.c - boot options from the kernel command line.
 *
 * Whatever follows the kernel path in grub.cfg ("multiboot /boot/paulos.bin
 * panic") or in QEMU's -append "..." reaches us as a C string whose
 * physical address is in the Multiboot info structure.
 *
 * Paging is still OFF, so a physical address IS a usable pointer. */
#include <stdint.h>
#include "cmdline.h"
#include "string.h"

const char *multiboot_cmdline(const struct multiboot_info *mbi)
{
    if (mbi->flags & MBI_FLAG_CMDLINE)
        return (const char *)(uintptr_t)mbi->cmdline;
    return "";
}

/* GRUB gives "/boot/paulos.bin panic", QEMU gives "build/paulos.bin panic".
 * We split on spaces and compare whole words, so "panicky" != "panic". */
int cmdline_has(const char *cmdline, const char *word)
{
    size_t wlen = strlen(word);
    const char *p = cmdline;
    while (*p) {
        while (*p == ' ')
            p++;
        const char *start = p;
        while (*p && *p != ' ')
            p++;
        if ((size_t)(p - start) == wlen && strncmp(start, word, wlen) == 0)
            return 1;
    }
    return 0;
}
