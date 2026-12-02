/* src/kernel/multiboot.c - read what the bootloader told us.
 *
 * Before paging, a physical address IS a usable pointer: we can cast
 * mbi->cmdline straight to (const char *). Since Week 4 (paging on) this
 * still works only because paging_init identity-maps the first 16 MiB,
 * where the bootloader puts this data. */
#include <stdint.h>
#include "console.h"
#include "cmdline.h"
#include "multiboot.h"

extern char kernel_start[];      /* from linker.ld */
extern char kernel_end[];

static const char *mmap_type_name(uint32_t type)
{
    switch (type) {
    case MMAP_AVAILABLE:        return "available";
    case MMAP_RESERVED:         return "reserved";
    case MMAP_ACPI_RECLAIMABLE: return "ACPI reclaimable";
    case MMAP_ACPI_NVS:         return "ACPI NVS";
    case MMAP_BAD:              return "bad RAM";
    default:                    return "unknown";
    }
}

#define MMAP_FOR_EACH(mbi, e)                                                  \
    for (const struct multiboot_mmap_entry *e =                               \
             (const struct multiboot_mmap_entry *)(uintptr_t)(mbi)->mmap_addr; \
         (uintptr_t)e < (mbi)->mmap_addr + (mbi)->mmap_length;               \
         e = (const struct multiboot_mmap_entry *)((uintptr_t)e + e->size + 4))

uint64_t multiboot_usable_bytes(const struct multiboot_info *mbi)
{
    uint64_t total = 0;
    if (!(mbi->flags & MBI_FLAG_MMAP))
        return 0;
    MMAP_FOR_EACH(mbi, e)
        if (e->type == MMAP_AVAILABLE)
            total += e->len;
    return total;
}

void multiboot_print_info(const struct multiboot_info *mbi)
{
    klog(LOG_INFO, "Multiboot info at %p, flags = %#x", (const void *)mbi, (unsigned)mbi->flags);

    if (mbi->flags & MBI_FLAG_LOADER)
        kprintf("        boot loader : %s\n",
                (const char *)(uintptr_t)mbi->boot_loader_name);
    kprintf("        command line: \"%s\"\n", multiboot_cmdline(mbi));

    if (mbi->flags & MBI_FLAG_MEM)
        kprintf("        lower memory: %u KiB, upper memory: %u KiB (%u MiB)\n",
                (unsigned)mbi->mem_lower, (unsigned)mbi->mem_upper,
                (unsigned)(mbi->mem_upper / 1024));

    kprintf("        kernel image: %p - %p (%u KiB)\n",
            (void *)kernel_start, (void *)kernel_end,
            (unsigned)((kernel_end - kernel_start + 1023) / 1024));

    if (!(mbi->flags & MBI_FLAG_MMAP)) {
        klog(LOG_WARN, "no memory map from the bootloader");
        return;
    }

    kprintf("        memory map (%u bytes):\n", (unsigned)mbi->mmap_length);
    MMAP_FOR_EACH(mbi, e) {
        kprintf("          0x%09llx - 0x%09llx  %8llu KiB  %s\n",
                e->addr, e->addr + e->len - 1, e->len / 1024,
                mmap_type_name(e->type));
    }
    uint64_t usable = multiboot_usable_bytes(mbi);
    kprintf("        usable RAM: %llu KiB (%llu MiB)\n",
            usable / 1024, usable / (1024 * 1024));
}
