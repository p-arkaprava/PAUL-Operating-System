/* src/kernel/kernel.c - Paul OS kernel entry point (Week 3).
 *
 * kernel_main is a short list of "bring up X" steps; each subsystem
 * lives in its own file. Boot order matters:
 *   1. console first  - so everything after it can report problems
 *   2. GDT            - replace GRUB's table before anything relies on it
 *   3. IDT            - from here on, a CPU exception gives a report,
 *                       not a silent reboot
 *   4. PIC + IRQs     - remap IRQs to vectors 32-47, then STI
 *   5. information    - Multiboot data, CPU, clock
 */
#include <stdint.h>
#include "console.h"
#include "cmdline.h"
#include "cpu.h"
#include "demos.h"
#include "gdt.h"
#include "idt.h"
#include "io.h"
#include "irq.h"
#include "isr.h"
#include "multiboot.h"
#include "panic.h"
#include "pic.h"
#include "rtc.h"
#include "selftest.h"
#include "vga.h"

#if defined(__linux__)
#error "Compiled with the host compiler: use the i686-elf cross-compiler"
#endif

#define PAULOS_VERSION "0.0.3-week3"

static void print_banner(void)
{
    vga_set_color(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK);
    kprintf("Paul OS %s", PAULOS_VERSION);
    vga_set_color(VGA_COLOR_DARK_GREY, VGA_COLOR_BLACK);
    kprintf("  (built %s %s)\n", __DATE__, __TIME__);
    vga_set_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
}

/* Day 17: the PIT is ALREADY ticking - the BIOS programmed it to about
 * 18.2 Hz decades ago (for the MS-DOS clock) and nobody turned it off.
 * Until Day 18 reprograms it, we just count what arrives. */
static volatile uint32_t early_ticks;
static void early_tick(struct regs *r)
{
    (void)r;
    early_ticks++;
}

static void watch_irq0(void)
{
    for (int round = 1; round <= 3; round++) {
        uint32_t target = early_ticks + 18;    /* ~1 second at 18.2 Hz */
        while (early_ticks < target)
            hlt();                             /* sleep until an IRQ  */
        klog(LOG_INFO, "IRQ0 has fired %u times (~%d s)",
             (unsigned)early_ticks, round);
    }
}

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

    /* 1. Output first. */
    console_init();
    print_banner();
    klog(LOG_OK, "VGA text console %dx%d", VGA_WIDTH, VGA_HEIGHT);
    if (console_has_serial())
        klog(LOG_OK, "serial COM1 at 115200 baud (8N1)");
    else
        klog(LOG_WARN, "no serial port found");

    /* 2. Are we really booted by a Multiboot loader? */
    if (magic != MULTIBOOT_BOOTLOADER_MAGIC)
        panic("bad Multiboot magic %#x (expected %#x)",
              (unsigned)magic, (unsigned)MULTIBOOT_BOOTLOADER_MAGIC);

    /* 3. Our own GDT. */
    gdt_init();
    klog(LOG_OK, "GDT loaded: CS=%#04x DS=%#04x SS=%#04x",
         read_cs(), read_ds(), read_ss());

    /* 4. Our IDT: CPU exceptions 0-31 now reach isr.asm -> isr_dispatch. */
    idt_init();
    exceptions_init();
    klog(LOG_OK, "IDT loaded: 32 exception handlers");

    /* 5. Hardware interrupts: remap the PIC, install gates 32-47, and
     * only THEN set IF. Order matters: an IRQ arriving before its gate
     * exists would be a #NP; before the remap, it would look like a
     * CPU exception. */
    irq_init();
    irq_install(IRQ_TIMER, early_tick);
    sti();
    klog(LOG_OK, "PIC remapped (IRQ 0-15 -> vectors 32-47), interrupts ON");

    /* 6. What did the bootloader and the hardware give us? */
    multiboot_print_info(mbi);
    cpu_print_info();

    struct rtc_time now;
    rtc_read(&now);
    klog(LOG_INFO, "RTC: %04u-%02u-%02u %02u:%02u:%02u (UTC in QEMU)",
         now.year, now.month, now.day, now.hour, now.minute, now.second);

    /* 7. Optional modes chosen on the kernel command line. */
    const char *cmdline = multiboot_cmdline(mbi);
    if (cmdline_has(cmdline, "gdt"))
        gdt_dump();
    if (cmdline_has(cmdline, "idt"))
        idt_dump(0, 34);
    if (cmdline_has(cmdline, "test")) {
        int failures = selftest_run(mbi);
        qemu_exit(failures ? 0x11 : 0x10);   /* QEMU exit status 35 / 33 */
    }
    if (cmdline_has(cmdline, "panic"))
        demo_level1(20);
    demos_run(cmdline);

    watch_irq0();
    irq_print_stats();

    kassert(read_cs() == GDT_KERNEL_CODE_SEL);
    klog(LOG_OK, "Week 3, Day 17: interrupts flowing. Idle.");

    /* The idle loop: sleep until the next interrupt, handle it, sleep
     * again. Unlike halt_forever() this keeps interrupts ON. */
    for (;;)
        hlt();
}
