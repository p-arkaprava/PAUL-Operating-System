/* src/kernel/kernel.c - Paul OS kernel (Week 2, Day 10): kprintf. */
#include <stdint.h>
#include "console.h"
#include "vga.h"

#if defined(__linux__)
#error "Compiled with the host compiler: use the i686-elf cross-compiler"
#endif

#define MULTIBOOT_BOOTLOADER_MAGIC 0x2BADB002

void kernel_main(uint32_t magic, uint32_t mbi_addr)
{
    console_init();

    vga_set_color(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK);
    kprintf("Paul OS - Day 10: kprintf\n\n");
    vga_set_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);

    kprintf("magic        = %#010x %s\n", (unsigned)magic,
            magic == MULTIBOOT_BOOTLOADER_MAGIC ? "[OK]" : "[BAD]");
    kprintf("mbi address  = %p\n", (void *)(uintptr_t)mbi_addr);

    kprintf("\n%-12s|%-12s|%s\n", "format", "argument", "output");
    kprintf("------------+------------+---------------\n");
    kprintf("%-12s|%-12s|[%d]\n",   "%d",   "-42",   -42);
    kprintf("%-12s|%-12s|[%5d]\n",  "%5d",  "42",    42);
    kprintf("%-12s|%-12s|[%-5d]\n", "%-5d", "42",    42);
    kprintf("%-12s|%-12s|[%05d]\n", "%05d", "42",    42);
    kprintf("%-12s|%-12s|[%u]\n",   "%u",   "-1",    (unsigned)-1);
    kprintf("%-12s|%-12s|[%x]\n",   "%x",   "48879", 48879u);
    kprintf("%-12s|%-12s|[%#X]\n",  "%#X",  "48879", 48879u);
    kprintf("%-12s|%-12s|[%08b]\n", "%08b", "0x9A",  0x9Au);
    kprintf("%-12s|%-12s|[%o]\n",   "%o",   "8",     8u);
    kprintf("%-12s|%-12s|[%c]\n",   "%c",   "'P'",   'P');
    kprintf("%-12s|%-12s|[%.4s]\n", "%.4s", "\"kernel\"", "kernel");
    kprintf("%-12s|%-12s|[%llu]\n", "%llu", "2^40",  1ULL << 40);
    kprintf("%-12s|%-12s|[%p]\n",   "%p",   "0xB8000", (void *)0xB8000);

    kprintf("\nDay 10 complete. CPU halting.\n");
}
