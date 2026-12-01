/* src/kernel/kernel.c - Paul OS kernel (Week 2, Day 13): our own GDT + CPUID. */
#include <stdint.h>
#include "cmdline.h"
#include "console.h"
#include "cpu.h"
#include "gdt.h"
#include "io.h"
#include "multiboot.h"
#include "panic.h"
#include "vga.h"

#if defined(__linux__)
#error "Compiled with the host compiler: use the i686-elf cross-compiler"
#endif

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
    kprintf("Paul OS - Day 13: GDT and CPUID\n");
    vga_set_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);

    if (magic != MULTIBOOT_BOOTLOADER_MAGIC)
        panic("bad Multiboot magic %#x", (unsigned)magic);

    /* Segment registers BEFORE: whatever GRUB (or QEMU) left behind. */
    klog(LOG_INFO, "before: CS=%#04x DS=%#04x SS=%#04x",
         read_cs(), read_ds(), read_ss());
    gdt_init();
    klog(LOG_OK, "GDT loaded: CS=%#04x DS=%#04x SS=%#04x",
         read_cs(), read_ds(), read_ss());

    cpu_print_info();

    const char *cmdline = multiboot_cmdline(mbi);
    if (cmdline_has(cmdline, "gdt"))
        gdt_dump();
    if (cmdline_has(cmdline, "panic"))
        demo_level1(20);

    kassert(read_cs() == GDT_KERNEL_CODE_SEL);
    klog(LOG_OK, "Day 13 complete. CPU halting.");
    halt_forever();
}
