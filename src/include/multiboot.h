/* src/include/multiboot.h - the information GRUB (or QEMU -kernel) gives us.
 * Layout from the Multiboot 0.6.96 specification, section 3.3.
 * EBX points at struct multiboot_info when the kernel starts. */
#ifndef PAULOS_MULTIBOOT_H
#define PAULOS_MULTIBOOT_H

#include <stdint.h>

#define MULTIBOOT_BOOTLOADER_MAGIC 0x2BADB002

/* Bits of multiboot_info.flags: a field is valid only if its bit is set. */
#define MBI_FLAG_MEM      (1u << 0)   /* mem_lower / mem_upper          */
#define MBI_FLAG_BOOTDEV  (1u << 1)   /* boot_device                    */
#define MBI_FLAG_CMDLINE  (1u << 2)   /* cmdline                        */
#define MBI_FLAG_MODS     (1u << 3)   /* mods_count / mods_addr         */
#define MBI_FLAG_MMAP     (1u << 6)   /* mmap_length / mmap_addr        */
#define MBI_FLAG_LOADER   (1u << 9)   /* boot_loader_name               */

struct multiboot_info {
    uint32_t flags;
    uint32_t mem_lower;          /* KiB of memory below 1 MiB (max 640)  */
    uint32_t mem_upper;          /* KiB of memory from 1 MiB up to the   */
                                 /* first hole                           */
    uint32_t boot_device;
    uint32_t cmdline;            /* physical address of a C string       */
    uint32_t mods_count;
    uint32_t mods_addr;
    uint32_t syms[4];            /* a.out or ELF symbol info (unused)    */
    uint32_t mmap_length;        /* size of the memory map in bytes      */
    uint32_t mmap_addr;          /* physical address of the first entry  */
    uint32_t drives_length;
    uint32_t drives_addr;
    uint32_t config_table;
    uint32_t boot_loader_name;   /* physical address of a C string       */
    uint32_t apm_table;
    /* VBE / framebuffer fields follow; Paul OS does not use them yet. */
} __attribute__((packed));

/* One memory-map entry. 'size' does NOT count itself, so the next entry
 * starts at (address of entry) + size + 4. Entries may be bigger than
 * this struct in future versions; always step by 'size'. */
struct multiboot_mmap_entry {
    uint32_t size;
    uint64_t addr;
    uint64_t len;
    uint32_t type;               /* 1 = usable RAM, everything else: don't */
} __attribute__((packed));

#define MMAP_AVAILABLE        1
#define MMAP_RESERVED         2
#define MMAP_ACPI_RECLAIMABLE 3
#define MMAP_ACPI_NVS         4
#define MMAP_BAD              5

void     multiboot_print_info(const struct multiboot_info *mbi);
uint64_t multiboot_usable_bytes(const struct multiboot_info *mbi);

#endif
