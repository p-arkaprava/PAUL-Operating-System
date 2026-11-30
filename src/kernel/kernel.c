/* src/kernel/kernel.c - Paul OS kernel (Week 2, Day 11): serial + klog. */
#include <stdint.h>
#include "console.h"
#include "vga.h"

#if defined(__linux__)
#error "Compiled with the host compiler: use the i686-elf cross-compiler"
#endif

#define MULTIBOOT_BOOTLOADER_MAGIC 0x2BADB002

void kernel_main(uint32_t magic, uint32_t mbi_addr)
{
    console_init();                      /* VGA + COM1 */

    vga_set_color(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK);
    kprintf("Paul OS - Day 11: serial port + logging\n");
    vga_set_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);

    klog(LOG_OK, "VGA text console %dx%d", VGA_WIDTH, VGA_HEIGHT);
    if (console_has_serial())
        klog(LOG_OK, "serial COM1 at 115200 baud (8N1)");
    else
        klog(LOG_WARN, "no serial port found");

    if (magic == MULTIBOOT_BOOTLOADER_MAGIC)
        klog(LOG_OK, "Multiboot magic %#x, info at %p",
             (unsigned)magic, (void *)(uintptr_t)mbi_addr);
    else
        klog(LOG_ERROR, "bad Multiboot magic %#x", (unsigned)magic);

    klog(LOG_DEBUG, "this is a DEBUG message");
    klog(LOG_INFO,  "this is an INFO message");
    klog(LOG_WARN,  "this is a WARN message");
    klog(LOG_ERROR, "this is an ERROR message");

    klog_set_min_level(LOG_INFO);
    klog(LOG_DEBUG, "you should NOT see this (below the minimum level)");
    klog_set_min_level(LOG_DEBUG);

    klog(LOG_OK, "Day 11 complete. CPU halting.");
}
