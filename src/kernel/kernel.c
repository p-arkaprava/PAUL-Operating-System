/* src/kernel/kernel.c - Paul OS kernel entry point (Week 4).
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
#include "serial.h"
#include "format.h"
#include "timer.h"
#include "vmm.h"
#include "vga.h"

#if defined(__linux__)
#error "Compiled with the host compiler: use the i686-elf cross-compiler"
#endif

#define PAULOS_VERSION "0.0.4-week4"

static void print_banner(void)
{
    vga_set_color(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK);
    kprintf("Paul OS %s", PAULOS_VERSION);
    vga_set_color(VGA_COLOR_DARK_GREY, VGA_COLOR_BLACK);
    kprintf("  (built %s %s)\n", __DATE__, __TIME__);
    vga_set_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
}

/* Runs on every timer tick, inside the IRQ0 handler: redraw the
 * status line 10 times a second. It writes cells directly (vga_write_at)
 * so it never disturbs the text cursor of the code it interrupted. */
static void status_line_tick(uint64_t ticks)
{
    uint32_t hz = timer_hz();
    if (ticks % (hz / 10 ? hz / 10 : 1) != 0)
        return;

    uint64_t ms = ticks * 1000 / hz;
    unsigned secs = (unsigned)(ms / 1000);
    char buf[48];
    ksnprintf(buf, sizeof buf, " up %02u:%02u:%02u.%u  ticks %-8llu",
              secs / 3600, secs / 60 % 60, secs % 60,
              (unsigned)(ms % 1000 / 100), (unsigned long long)ticks);
    vga_write_at(VGA_WIDTH - 36, 0, buf,
                 vga_attr(VGA_COLOR_BLACK, VGA_COLOR_LIGHT_GREY));
}

/* Reserve row 0 before printing anything, so no boot message is lost
 * under the bar. The clock part starts once the timer runs. */
static void status_line_init(void)
{
    vga_reserve_status_line();
    vga_write_at(1, 0, "Paul OS " PAULOS_VERSION,
                 vga_attr(VGA_COLOR_BLUE, VGA_COLOR_LIGHT_GREY));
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
    status_line_init();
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
    serial_enable_rx_irq();
    sti();
    timer_set_tick_hook(status_line_tick);
    klog(LOG_OK, "interrupts ON");

    /* 6. What did the bootloader and the hardware give us? */
    multiboot_print_info(mbi);
    cpu_print_info();

    /* 7. Physical memory: which frames of RAM are free? */
    pmm_init(mbi);
    pmm_print_stats();
    pmm_print_map();
    uint32_t a = pmm_alloc(), b = pmm_alloc(), c = pmm_alloc();
    klog(LOG_INFO, "pmm_alloc x3: %#x %#x %#x", (unsigned)a, (unsigned)b, (unsigned)c);
    pmm_free(b);
    uint32_t d = pmm_alloc();
    klog(LOG_INFO, "freed %#x; next pmm_alloc gives %#x (first fit)",
         (unsigned)b, (unsigned)d);
    pmm_free(a);
    pmm_free(c);
    pmm_free(d);

    /* 8. Virtual memory: from here on every address is translated. */
    paging_init();
    klog(LOG_OK, "paging ON: CR0=%#x CR3=%#x, first %u MiB identity-mapped",
         (unsigned)read_cr0(), (unsigned)read_cr3(), IDENTITY_MAP_MB);
    vmm_protect_kernel();
    klog(LOG_OK, "kernel code read-only, page 0 unmapped (NULL guard)");

    /* 9. Kernel heap: small objects of any size. */
    kheap_init();
    char *s1 = kmalloc(10), *s2 = kmalloc(100), *s3 = kmalloc(5000);
    klog(LOG_INFO, "kmalloc(10)=%p kmalloc(100)=%p kmalloc(5000)=%p",
         (void *)s1, (void *)s2, (void *)s3);
    kfree(s2);
    char *s4 = kmalloc(50);
    klog(LOG_INFO, "kfree(%p); kmalloc(50) reuses the hole: %p",
         (void *)s2, (void *)s4);
    kfree(s1);
    kfree(s3);
    kfree(s4);

    struct rtc_time now;
    rtc_read(&now);
    klog(LOG_INFO, "RTC: %04u-%02u-%02u %02u:%02u:%02u (UTC in QEMU)",
         now.year, now.month, now.day, now.hour, now.minute, now.second);

    /* 10. Optional modes chosen on the kernel command line. */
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
    demos_run(cmdline);

    if (cpu_has_tsc()) {
        uint64_t tsc_hz = timer_measure_tsc_hz(100);
        klog(LOG_INFO, "CPU clock (TSC vs PIT, 100 ms): ~%u MHz",
             (unsigned)(tsc_hz / 1000000));
    }

    kassert(read_cs() == GDT_KERNEL_CODE_SEL);
    klog(LOG_OK, "Week 4, Day 27: heap with coalescing and poisoning.");

    /* From here on the kernel only reacts: it sleeps in input_getc()
     * (sti; hlt) and wakes for every interrupt. */
    monitor_run(mbi);
}
