/* src/kernel/kernel.c - Paul OS kernel (Week 2, Day 12): panic + stack traces. */
#include <stdint.h>
#include "cmdline.h"
#include "console.h"
#include "io.h"
#include "multiboot.h"
#include "panic.h"
#include "vga.h"

#if defined(__linux__)
#error "Compiled with the host compiler: use the i686-elf cross-compiler"
#endif

/* A few nested calls so the panic demo shows a multi-frame stack trace. */
static void __attribute__((noinline)) demo_level3(int x)
{
    panic("panic demo requested (x = %d)", x);
}
static void __attribute__((noinline)) demo_level2(int x) { demo_level3(x * 2); }
static void __attribute__((noinline)) demo_level1(int x) { demo_level2(x + 1); }

void kernel_main(uint32_t magic, uint32_t mbi_addr)
{
    const struct multiboot_info *mbi =
        (const struct multiboot_info *)(uintptr_t)mbi_addr;

    console_init();
    vga_set_color(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK);
    kprintf("Paul OS - Day 12: panic, assertions, stack traces\n");
    vga_set_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
    klog(LOG_OK, "console: VGA%s", console_has_serial() ? " + serial" : "");

    if (magic != MULTIBOOT_BOOTLOADER_MAGIC)
        panic("bad Multiboot magic %#x (expected %#x)",
              (unsigned)magic, (unsigned)MULTIBOOT_BOOTLOADER_MAGIC);

    const char *cmdline = multiboot_cmdline(mbi);
    klog(LOG_INFO, "command line: \"%s\"", cmdline);

    if (cmdline_has(cmdline, "panic"))
        demo_level1(20);
    if (cmdline_has(cmdline, "assert"))
        kassert(magic == 0x12345678);      /* deliberately false */

    klog(LOG_INFO, "boot with -append \"panic\" or \"assert\" (or make panic)");
    klog(LOG_OK, "Day 12 complete. CPU halting.");
    halt_forever();
}
