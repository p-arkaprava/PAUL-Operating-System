/* src/kernel/kernel.c - Paul OS kernel entry point (Week 5).
 *
 * kernel_main is a short list of "bring up X" steps; each subsystem
 * lives in its own file. Boot order matters:
 *   1. console first  - so everything after it can report problems
 *   2. GDT            - replace GRUB's table before anything relies on it
 *   3. IDT            - from here on, a CPU exception gives a report,
 *                       not a silent reboot
 *   4. PIC + IRQs     - remap IRQs to vectors 32-47, timer, then STI
 *   5. information    - Multiboot data, CPU, clock
 *   6. memory         - frame allocator, paging, kernel heap (Week 4)
 */
#include <stdint.h>
#include "console.h"
#include "cmdline.h"
#include "cpu.h"
#include "demos.h"
#include "display.h"
#include "mouse.h"
#include "gdt.h"
#include "heap.h"
#include "idt.h"
#include "io.h"
#include "irq.h"
#include "isr.h"
#include "keyboard.h"
#include "monitor.h"
#include "multiboot.h"
#include "paging.h"
#include "panic.h"
#include "pic.h"
#include "pmm.h"
#include "rtc.h"
#include "selftest.h"
#include "splash.h"
#include "statusbar.h"
#include "theme.h"
#include "version.h"
#include "serial.h"
#include "format.h"
#include "timer.h"
#include "vmm.h"
#include "vga.h"

#if defined(__linux__)
#error "Compiled with the host compiler: use the i686-elf cross-compiler"
#endif

static void print_banner(void)
{
    vga_set_color(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK);
    kprintf("Paul OS %s", PAULOS_VERSION);
    vga_set_color(VGA_COLOR_DARK_GREY, VGA_COLOR_BLACK);
    kprintf("  (built %s %s)\n", __DATE__, __TIME__);
    vga_set_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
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
    theme_init();                    /* Day 29: our palette, no blinking */
    statusbar_init();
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
    klog(LOG_OK, "PIC remapped: IRQ 0-15 -> vectors 32-47");
    timer_init(TIMER_HZ);
    kbd_init();
    mouse_init();
    serial_enable_rx_irq();
    sti();
    klog(LOG_OK, "interrupts ON");

    /* 6. What did the bootloader and the hardware give us? */
    multiboot_print_info(mbi);
    cpu_print_info();

    /* 7. Physical memory: which frames of RAM are free? */
    pmm_init(mbi);
    pmm_print_stats();

    /* 8. Virtual memory: from here on every address is translated. */
    paging_init();
    klog(LOG_OK, "paging ON: CR0=%#x CR3=%#x, first %u MiB identity-mapped",
         (unsigned)read_cr0(), (unsigned)read_cr3(), IDENTITY_MAP_MB);
    vmm_protect_kernel();
    klog(LOG_OK, "kernel code read-only, page 0 unmapped (NULL guard)");

    /* 9. Kernel heap: small objects of any size. */
    kheap_init();

    /* 10. Graphics card (Week 6): found on the PCI bus, font saved. */
    if (display_init() == 0)
        klog(LOG_OK, "graphics: Bochs/QEMU VGA (BGA %#x), framebuffer ready",
             (unsigned)display_bga_version());
    else
        klog(LOG_WARN, "graphics: no BGA-compatible card, text mode only");

    struct rtc_time now;
    rtc_read(&now);
    klog(LOG_INFO, "RTC: %04u-%02u-%02u %02u:%02u:%02u (UTC in QEMU)",
         now.year, now.month, now.day, now.hour, now.minute, now.second);
    statusbar_start_clock();

    /* How fast is the CPU? Count TSC cycles during 100 ms of PIT ticks. */
    if (cpu_has_tsc()) {
        uint64_t tsc_hz = timer_measure_tsc_hz(100);
        cpu_set_mhz((unsigned)(tsc_hz / 1000000));
        klog(LOG_INFO, "CPU clock (TSC vs PIT, 100 ms): ~%u MHz",
             (unsigned)(tsc_hz / 1000000));
    }

    /* 11. Optional modes chosen on the kernel command line. */
    const char *cmdline = multiboot_cmdline(mbi);
    if (cmdline_has(cmdline, "gdt"))
        gdt_dump();
    if (cmdline_has(cmdline, "idt"))
        idt_dump(0, 48);
    if (cmdline_has(cmdline, "paging"))
        paging_dump();
    if (cmdline_has(cmdline, "test")) {
        int failures = selftest_run(mbi);
        qemu_exit(failures ? 0x11 : 0x10);   /* QEMU exit status 35 / 33 */
    }
    if (cmdline_has(cmdline, "panic"))
        demo_level1(20);
    if (cmdline_has(cmdline, "showkeys")) {
        kbd_set_showkeys(1);
        klog(LOG_INFO, "showkeys: every scancode byte is printed in hex");
    }
    char theme[16];
    if (cmdline_value(cmdline, "theme", theme, sizeof theme) && theme_set(theme) != 0)
        klog(LOG_WARN, "unknown theme '%s' on the command line", theme);
    demos_run(cmdline);

    kassert(read_cs() == GDT_KERNEL_CODE_SEL);
    klog(LOG_OK, "boot complete: %u bytes of kernel log ('dmesg' shows them again)",
         (unsigned)console_log_bytes());

    /* From here on the kernel only reacts: it sleeps in input_getc()
     * (sti; hlt) and wakes for every interrupt. */
    monitor_run(mbi);
}
