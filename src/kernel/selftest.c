/* src/kernel/selftest.c - tests that must run INSIDE the kernel because
 * they need the real CPU state (GDT, segment registers, memory map...).
 *
 * Boot with the word "test" on the command line (GRUB menu entry 2, or
 * `make test`). The result goes to the serial port and QEMU exits with a
 * status code, so a script can tell pass from fail without a human. */
#include <stdint.h>
#include "console.h"
#include "cmdline.h"
#include "cpu.h"
#include "desktop.h"
#include "display.h"
#include "heap.h"
#include "wm.h"
#include "mouse.h"
#include "screen.h"
#include "format.h"
#include "fault.h"
#include "gdt.h"
#include "heap.h"
#include "idt.h"
#include "irq.h"
#include "input.h"
#include "irqflags.h"
#include "isr.h"
#include "keymap.h"
#include "paging.h"
#include "pic.h"
#include "pmm.h"
#include "io.h"
#include "multiboot.h"
#include "selftest.h"
#include "string.h"
#include "timer.h"
#include "pci.h"
#include "ramfs.h"
#include "random.h"
#include "theme.h"
#include "vga.h"
#include "vmm.h"

extern char kernel_start[], kernel_end[];
extern char stack_bottom[], stack_top[];

static int passed, failed;

static void check(int ok, const char *expr, const char *file, int line)
{
    if (ok) {
        passed++;
    } else {
        failed++;
        klog(LOG_ERROR, "FAILED: %s  (%s:%d)", expr, file, line);
    }
}
#define CHECK(cond) check((cond) != 0, #cond, __FILE__, __LINE__)

static void test_string(void)
{
    char buf[16];

    memset(buf, 'x', sizeof buf);
    CHECK(buf[0] == 'x' && buf[15] == 'x');
    CHECK(strlen("Paul OS") == 7);
    CHECK(strcmp("abc", "abc") == 0);
    CHECK(strcmp("abc", "abd") < 0);
    CHECK(strncmp("kernel", "kernal", 4) == 0);
    CHECK(memcmp("\x01\x02", "\x01\x03", 2) < 0);

    /* memmove with overlap, both directions */
    strncpy(buf, "abcdefgh", sizeof buf);
    memmove(buf + 2, buf, 6);          /* dst above src: copy backwards */
    CHECK(memcmp(buf, "ababcdef", 8) == 0);
    strncpy(buf, "abcdefgh", sizeof buf);
    memmove(buf, buf + 2, 6);          /* dst below src: copy forwards  */
    CHECK(memcmp(buf, "cdefghgh", 8) == 0);

    CHECK(strchr("paulos", 'l') != 0 && *strchr("paulos", 'l') == 'l');
    CHECK(strchr("paulos", 'z') == 0);
}

static void test_format(void)
{
    char buf[64];

    ksnprintf(buf, sizeof buf, "%d|%5d|%-5d|%05d", 42, 42, 42, -42);
    CHECK(strcmp(buf, "42|   42|42   |-0042") == 0);
    ksnprintf(buf, sizeof buf, "%x %X %#x %08b", 0xbeefu, 0xbeefu, 255u, 5u);
    CHECK(strcmp(buf, "beef BEEF 0xff 00000101") == 0);
    ksnprintf(buf, sizeof buf, "%llu", 18446744073709551615ULL);
    CHECK(strcmp(buf, "18446744073709551615") == 0);  /* needs libgcc */
    ksnprintf(buf, sizeof buf, "[%.3s][%c][%%]", "kernel", 'K');
    CHECK(strcmp(buf, "[ker][K][%]") == 0);
    CHECK(ksnprintf(buf, 4, "%s", "truncated") == 9 && strcmp(buf, "tru") == 0);
}

static void test_gdt(void)
{
    struct gdt_ptr p;
    sgdt(&p);
    CHECK(p.limit == GDT_ENTRIES * 8 - 1);
    CHECK(read_cs() == GDT_KERNEL_CODE_SEL);
    CHECK(read_ds() == GDT_KERNEL_DATA_SEL);
    CHECK(read_ss() == GDT_KERNEL_DATA_SEL);

    /* Mask bit 0 (Accessed): the CPU sets it in memory the first time a
     * segment is loaded, so 0x9A may legitimately read back as 0x9B. */
    const struct gdt_entry *t = (const struct gdt_entry *)(uintptr_t)p.base;
    CHECK((t[1].access & 0xFE) == 0x9A && (t[2].access & 0xFE) == 0x92);
    CHECK((t[3].access & 0xFE) == 0xFA && (t[4].access & 0xFE) == 0xF2);
    CHECK(t[1].flags_limit == 0xCF && t[2].flags_limit == 0xCF);
}

static void test_idt(void)
{
    struct idt_ptr p;
    sidt(&p);
    CHECK(p.limit == IDT_ENTRIES * 8 - 1);

    const struct idt_entry *t = (const struct idt_entry *)(uintptr_t)p.base;
    int ok = 1;
    for (unsigned v = 0; v < 32; v++)
        if (t[v].selector != GDT_KERNEL_CODE_SEL ||
            t[v].type_attr != IDT_GATE_INT32 ||
            (t[v].offset_low | (uint32_t)t[v].offset_high << 16) != isr_stub_table[v])
            ok = 0;
    CHECK(ok);                                   /* gates 0-31 correct */
    CHECK(!(t[0x80].type_attr & 0x80));          /* 0x80: not present  */
}

/* Run fn under a fault catcher; return the vector it raised (-1: none). */
static int fault_of(void (*fn)(void), uint32_t *err)
{
    struct fault_catcher fc;
    fault_arm(&fc);
    if (ksetjmp(&fc.jb) == 0) {
        fn();
        fault_disarm();
        return -1;
    }
    if (err)
        *err = fc.err_code;
    return (int)fc.vector;
}

/* In asm, not C: "1 / z" lets GCC -O2 assume z != 0 (division by zero is
 * undefined) and replace the divide with a branchless cmov - no #DE. */
static void do_div0(void) { __asm__ volatile ("xor %%ecx, %%ecx\n\tdiv %%ecx" : : : "eax", "ecx", "edx"); }
static void do_ud(void)   { __asm__ volatile ("ud2"); }
static void do_gpf(void)  { __asm__ volatile ("mov %0, %%es" : : "r"((uint32_t)0x48)); }
static void do_np(void)   { __asm__ volatile ("int $0x80"); }
static void do_nothing(void) { }

static void test_exceptions(void)
{
    uint32_t err = 0xFFFF;
    CHECK(fault_of(do_div0, 0) == 0);
    CHECK(fault_of(do_ud, 0) == 6);
    CHECK(fault_of(do_gpf, &err) == 13 && err == 0x48);
    CHECK(fault_of(do_np, &err) == 11 && err == ((0x80u << 3) | 2));
    CHECK(fault_of(do_nothing, 0) == -1);
    CHECK(read_ds() == GDT_KERNEL_DATA_SEL);     /* state intact after */

    /* int3 is a trap: the handler returns and we carry on. */
    uint32_t before = interrupt_counts[3];
    __asm__ volatile ("int3");
    CHECK(interrupt_counts[3] == before + 1);
}

static void test_pic(void)
{
    struct idt_ptr p;
    sidt(&p);
    const struct idt_entry *t = (const struct idt_entry *)(uintptr_t)p.base;
    int ok = 1;
    for (unsigned i = 0; i < IRQ_COUNT; i++)
        if (t[IRQ_BASE_VECTOR + i].type_attr != IDT_GATE_INT32 ||
            (t[IRQ_BASE_VECTOR + i].offset_low |
             (uint32_t)t[IRQ_BASE_VECTOR + i].offset_high << 16) != irq_stub_table[i])
            ok = 0;
    CHECK(ok);                                   /* gates 32-47 correct  */

    uint16_t masks = pic_get_masks();
    CHECK(!(masks & (1u << IRQ_CASCADE)));       /* cascade open         */
    CHECK(!(masks & (1u << IRQ_TIMER)));         /* timer unmasked       */
    CHECK(!(masks & (1u << IRQ_MOUSE)));         /* Day 36: mouse driver */
    CHECK(masks & (1u << 11));                   /* nothing on IRQ 11    */

    /* The timer must really be interrupting us. HLT sleeps until the
     * next interrupt; a few of them must include IRQ0. */
    uint32_t before = irq_count(IRQ_TIMER);
    for (int i = 0; i < 50 && irq_count(IRQ_TIMER) < before + 2; i++)
        hlt();
    CHECK(irq_count(IRQ_TIMER) >= before + 2);
}

static void test_timer(void)
{
    CHECK(timer_hz() == TIMER_HZ);
    uint64_t t0 = timer_ticks();
    uint64_t m0 = timer_uptime_ms();
    timer_sleep_ms(50);
    uint64_t t1 = timer_ticks();
    CHECK(t1 >= t0 + 5);                         /* 50 ms = 5 ticks      */
    CHECK(t1 <= t0 + 25);                        /* ...and not 'forever' */
    CHECK(timer_uptime_ms() >= m0 + 50);
}

static void test_input(void)
{
    /* Interrupts off: a real keypress must not mix into our bytes. */
    uint32_t flags = irq_save();
    while (input_trygetc() >= 0)
        ;                                        /* start empty          */
    input_push('o');
    input_push('k');
    input_push(KEY_UP);
    CHECK(input_pending() == 3);
    CHECK(input_trygetc() == 'o' && input_trygetc() == 'k');
    CHECK(input_trygetc() == KEY_UP && input_trygetc() == -1);
    irq_restore(flags);
    CHECK(irqs_enabled());                       /* restored correctly   */

    /* nesting: an inner save/restore must NOT re-enable interrupts */
    uint32_t outer = irq_save();
    uint32_t inner = irq_save();
    irq_restore(inner);
    CHECK(!irqs_enabled());
    irq_restore(outer);
    CHECK(irqs_enabled());

    /* the same decoder the IRQ handler uses, inside the kernel */
    struct kbd_state st = { 0, 0, 0 };
    struct key_event ev;
    kbd_decode(&st, 0x2A, &ev);                  /* Shift down */
    CHECK(kbd_decode(&st, 0x19, &ev) && ev.ascii == 'P');
}

static void test_pmm(void)
{
    CHECK(pmm_total_frames() > 1000);            /* QEMU: 128 MiB = 32k   */
    CHECK(!pmm_is_free(0));                      /* frame 0 never handed  */
    CHECK(!pmm_is_free((uint32_t)(uintptr_t)kernel_start));
    CHECK(!pmm_is_free((uint32_t)(uintptr_t)kernel_end - 1));

    uint32_t before = pmm_free_frames();
    uint32_t a = pmm_alloc(), b = pmm_alloc();
    CHECK(a != 0 && b != 0 && a != b);
    CHECK((a & 0xFFF) == 0 && (b & 0xFFF) == 0); /* frame aligned         */
    CHECK(a >= (uint32_t)(uintptr_t)kernel_end); /* not inside the kernel */
    CHECK(!pmm_is_free(a) && pmm_free_frames() == before - 2);
    pmm_free(a);
    pmm_free(b);
    CHECK(pmm_free_frames() == before && pmm_is_free(a));

    uint32_t run = pmm_alloc_contig(16);        /* 64 KiB in one piece   */
    CHECK(run != 0 && (run & 0xFFF) == 0);
    int all_used = 1;
    for (uint32_t i = 0; i < 16; i++)
        if (pmm_is_free(run + i * FRAME_SIZE)) all_used = 0;
    CHECK(all_used);
    pmm_free_contig(run, 16);
    CHECK(pmm_free_frames() == before);
}

static void do_pf(void) { volatile uint32_t x = *(volatile uint32_t *)0xA0000000u; (void)x; }

static void test_paging(void)
{
    CHECK(paging_enabled());

    /* The recursive window: the directory, seen through itself. */
    uint32_t *pd = pd_view();
    CHECK((pd[RECURSIVE_SLOT] & PAGE_MASK) == read_cr3());
    CHECK(pd[0] & PG_PRESENT);                   /* identity map present */
    CHECK(!(pd[PD_INDEX(0xA0000000u)] & PG_PRESENT));

    /* PTE for the VGA buffer: identity, writable */
    uint32_t *pte = (uint32_t *)pte_vaddr(0xB8000);
    CHECK((*pte & PAGE_MASK) == 0xB8000 && (*pte & PG_WRITE));

    /* After we wrote to the screen, the CPU set Dirty + Accessed. */
    CHECK((*pte & (PG_ACCESSED | PG_DIRTY)) == (PG_ACCESSED | PG_DIRTY));

    /* An unmapped read: #PF, CR2 = the address, error code 0 =
     * "not present, read, kernel mode". */
    struct fault_catcher fc;
    fault_arm(&fc);
    if (ksetjmp(&fc.jb) == 0) {
        do_pf();
        fault_disarm();
        CHECK(0 && "no page fault");
    } else {
        CHECK(fc.vector == 14 && fc.cr2 == 0xA0000000u && fc.err_code == 0);
    }
}

/* Did fn fault with this vector and error code? */
static int faults_with(void (*fn)(void), uint32_t vector, uint32_t err,
                       uint32_t cr2)
{
    struct fault_catcher fc;
    fault_arm(&fc);
    if (ksetjmp(&fc.jb) == 0) {
        fn();
        fault_disarm();
        return 0;
    }
    return fc.vector == vector && fc.err_code == err && fc.cr2 == cr2;
}

static volatile int *volatile null_ptr;      /* = 0; volatile so GCC */
static void do_null(void)   { volatile int x = null_ptr[1]; (void)x; }  /* can't see it */
static void do_wcode(void)  { *(volatile uint8_t *)(uintptr_t)kernel_start = 0; }
static volatile uint32_t *test_va = (volatile uint32_t *)0xD0000000u;
static void do_touch(void)  { volatile uint32_t x = *test_va; (void)x; }
static void do_write(void)  { *test_va = 1; }

static void test_vmm(void)
{
    uint32_t free0 = pmm_free_frames();
    uint32_t va = (uint32_t)(uintptr_t)test_va, phys;

    /* map: a new page table is needed for 0xD0000000 (frame from pmm) */
    uint32_t frame = pmm_alloc();
    CHECK(vmm_map(va, frame, PG_WRITE) == VMM_OK);
    CHECK(vmm_map(va, frame, PG_WRITE) == VMM_EEXIST);
    CHECK(vmm_map(va + 1, frame, PG_WRITE) == VMM_EINVAL);
    CHECK(vmm_map(0xFFC00000u, frame, PG_WRITE) == VMM_EINVAL);
    CHECK(vmm_translate(va + 0x123, &phys) == 0 && phys == frame + 0x123);
    *test_va = 0xCAFEF00D;
    CHECK(*test_va == 0xCAFEF00D);

    /* alias: same frame at a second address sees the same data */
    CHECK(vmm_map(va + 0x10000, frame, 0) == VMM_OK);      /* read-only */
    CHECK(*(volatile uint32_t *)(uintptr_t)(va + 0x10000) == 0xCAFEF00D);
    CHECK(!(vmm_flags(va + 0x10000) & PG_WRITE));
    CHECK(vmm_unmap(va + 0x10000) == frame);

    /* read-only via flags: write faults, error = present|write = 3 */
    CHECK(vmm_set_flags(va, 0, PG_WRITE) == 0);
    CHECK(faults_with(do_write, 14, 0x3, va));
    vmm_set_flags(va, PG_WRITE, 0);

    /* unmap: the TLB was flushed, so the next access faults */
    CHECK(vmm_unmap(va) == frame);
    CHECK(vmm_translate(va, &phys) == -1);
    CHECK(faults_with(do_touch, 14, 0x0, va));
    pmm_free(frame);

    /* vmm_alloc: zeroed pages, freed again by vmm_free */
    CHECK(vmm_alloc(va, 4, PG_WRITE) == VMM_OK);
    int zero = 1;
    for (uint32_t i = 0; i < 4 * 1024; i++)
        if (test_va[i] != 0) zero = 0;
    CHECK(zero);
    vmm_free(va, 4);
    CHECK(vmm_translate(va, &phys) == -1);
    /* one frame is still in use: the page table at 0xD0000000 */
    CHECK(pmm_free_frames() == free0 - 1);

    /* the protections set at boot */
    CHECK(faults_with(do_null, 14, 0x0, 4));              /* NULL guard */
    CHECK(faults_with(do_wcode, 14, 0x3,                  /* R/O code   */
                      (uint32_t)(uintptr_t)kernel_start));
    CHECK(!(vmm_flags((uint32_t)(uintptr_t)kernel_start) & PG_WRITE));
    CHECK(vmm_flags((uint32_t)(uintptr_t)stack_bottom) & PG_WRITE);
}

static void test_heap(void)
{
    struct heap_stats st0, st;
    heap_get_stats(&st0);

    char *a = kmalloc(24), *b = kmalloc(3000), *c = kcalloc(10, 100);
    CHECK(a && b && c);
    CHECK(((uintptr_t)a & 15) == 0 && ((uintptr_t)b & 15) == 0);
    CHECK((uintptr_t)a >= KHEAP_START && (uintptr_t)b < KHEAP_MAX);
    strncpy(a, "kernel heap", 24);
    memset(b, 0x42, 3000);
    CHECK(strcmp(a, "kernel heap") == 0 && b[2999] == 0x42);
    CHECK(c[0] == 0 && c[999] == 0);

    /* the heap's pages really are mapped, to frames from the pmm */
    uint32_t phys;
    CHECK(vmm_translate((uint32_t)(uintptr_t)b, &phys) == 0);
    CHECK(!pmm_is_free(phys & PAGE_MASK));

    /* a 20 KiB block spans pages that need not be physically adjacent,
     * yet it is one contiguous range of virtual addresses */
    char *big = kmalloc(20000);
    CHECK(big != 0);
    memset(big, 0x7E, 20000);
    CHECK(big[0] == 0x7E && big[19999] == 0x7E);

    a = krealloc(a, 4000);
    CHECK(a && strcmp(a, "kernel heap") == 0);
    CHECK(heap_check() == 0);

    kfree(a); kfree(b); kfree(c); kfree(big);
    heap_get_stats(&st);
    CHECK(st.used_blocks == st0.used_blocks);    /* all returned          */
    CHECK(heap_check() == 0);
}

static void test_cpu_state(void)
{
    CHECK(read_cr0() & 1u);                      /* PE: protected mode on  */
    CHECK(read_cr0() & 0x80000000u);             /* PG: paging ON          */
    CHECK(read_cr0() & 0x00010000u);             /* WP: kernel obeys R/O   */
    CHECK(read_eflags() & 0x200u);               /* IF: interrupts ON now  */

    uint32_t esp = read_esp();                   /* we run on OUR stack    */
    CHECK(esp > (uint32_t)(uintptr_t)stack_bottom &&
          esp <= (uint32_t)(uintptr_t)stack_top);
}

/* Day 29: the palette really is in the hardware. */
static uint8_t ac_read(uint8_t index)
{
    (void)inb(0x3DA);                            /* flip-flop -> "index" */
    outb(0x3C0, index | 0x20);                   /* keep the video on    */
    uint8_t v = inb(0x3C1);
    (void)inb(0x3DA);
    return v;
}

static void test_display(void)
{
    uint8_t r, g, b;
    CHECK(ac_read(6) == 6 && ac_read(15) == 15); /* identity: colour i = DAC i */
    CHECK(!(ac_read(0x10) & 0x08));              /* blink off: 16 backgrounds  */

    const struct theme *before = theme_current();
    CHECK(theme_set("classic") == 0);
    vga_get_rgb(VGA_COLOR_BLUE, &r, &g, &b);
    CHECK(r == 0 && g == 0 && b == 0xA8);        /* 0xAA keeps its top 6 bits */
    vga_get_rgb(VGA_COLOR_BROWN, &r, &g, &b);
    CHECK(r == 0xA8 && g == 0x54 && b == 0);
    CHECK(theme_set("no-such-theme") == -1);
    CHECK(theme_current() == theme_find("classic"));
    CHECK(theme_set(before->name) == 0);
    CHECK(theme_count() >= 8 && theme_get(theme_count()) == 0);

    CHECK(console_log_bytes() > 100);            /* the boot log was kept */
}

/* Day 31: the filesystem on the REAL kernel heap, and output capture. */
static void test_files(void)
{
    struct heap_stats st0, st;
    heap_get_stats(&st0);

    fs_init();
    struct fs_node *r = fs_root(), *f;
    CHECK(fs_create(r, "a", FS_DIR, NULL) == FS_OK);
    CHECK(fs_write_file(r, "a/b.txt", "kernel file") == FS_OK);
    f = fs_lookup(r, "/a/../a/./b.txt");
    CHECK(f && f->size == 11 && memcmp(f->data, "kernel file", 11) == 0);
    CHECK((uintptr_t)f >= KHEAP_START);          /* nodes come from kmalloc */
    CHECK(fs_remove(r, "a") == FS_ENOTEMPTY);
    CHECK(fs_remove(r, "a/b.txt") == FS_OK && fs_remove(r, "a") == FS_OK);
    heap_get_stats(&st);
    CHECK(st.used_blocks == st0.used_blocks);    /* everything given back */

    size_t len;
    console_capture_begin();
    kprintf("\033[92mcaptured %d\033[0m", 42);   /* colours are dropped */
    char *out = console_capture_end(&len);
    CHECK(out && len == 11 && memcmp(out, "captured 42", 11) == 0);
    kfree(out);
}

/* Day 32: QEMU's PC has a 440FX host bridge and the Bochs/QEMU VGA. */
static void test_devices(void)
{
    struct pci_device d;
    CHECK(pci_find(0x8086, 0x1237, &d) == 0 && d.bus == 0 && d.dev == 0);
    CHECK(d.class_code == 0x06 && d.subclass == 0x00);      /* host bridge */
    CHECK(pci_find(0x1234, 0x1111, &d) == 0);
    CHECK(d.class_code == 0x03 && (d.bar[0] & ~15u) != 0);  /* VGA + framebuffer */
    CHECK(pci_find(0xDEAD, 0xBEEF, &d) == -1);
    struct pci_device all[32];
    CHECK(pci_scan(all, 32) >= 2);

    uint32_t a = krandom(), b = krandom();
    CHECK(a != b);
    CHECK(cpu_has_tsc() ? cpu_mhz() > 0 : 1);
}

/* Day 33: boot options and screen save/restore. */
static void test_options(void)
{
    char v[16];
    CHECK(cmdline_value("test theme=paper x=1", "theme", v, sizeof v) && strcmp(v, "paper") == 0);
    CHECK(cmdline_value("x=1", "x", v, sizeof v) && strcmp(v, "1") == 0);
    CHECK(!cmdline_value("themes=a theme", "theme", v, sizeof v));   /* whole key only */
    CHECK(cmdline_value("k=0123456789abcdefXYZ", "k", v, 8) && strlen(v) == 7);

    static uint16_t screen[VGA_WIDTH * VGA_HEIGHT];
    vga_save_screen(screen);
    uint16_t before = vga_read_cell(5, 5);
    vga_put_at(5, 5, '#', 0x4F);
    CHECK(vga_read_cell(5, 5) == (uint16_t)('#' | 0x4F << 8));
    vga_restore_screen(screen);
    CHECK(vga_read_cell(5, 5) == before);
}

/* Day 34: into graphics mode and back, nothing lost. */
static void test_graphics(void)
{
    CHECK(display_available());
    if (!display_available())
        return;
    const uint8_t *f = display_font();
    CHECK(f['A' * FONT_H + 5] != 0 && f[' ' * FONT_H + 5] == 0);  /* 'A' has ink */

    vga_put_at(70, 20, 'Z', 0x1E);
    struct framebuffer fb;
    CHECK(display_graphics(640, 480, &fb) == 0 && display_is_graphics());
    CHECK(fb.width == 640 && fb.height == 480 && fb.pitch >= 640);
    fb.pixels[0] = 0x00123456;
    fb.pixels[479 * fb.pitch + 639] = 0x00ABCDEF;
    CHECK(fb.pixels[0] == 0x00123456 && fb.pixels[479 * fb.pitch + 639] == 0x00ABCDEF);
    uint32_t phys;
    CHECK(vmm_translate((uint32_t)(uintptr_t)fb.pixels, &phys) == 0 && phys == fb.phys);
    vga_put_at(71, 20, 'Y', 0x1E);                /* text output: to the shadow */
    display_text();
    CHECK(!display_is_graphics());
    CHECK(vga_read_cell(70, 20) == (uint16_t)('Z' | 0x1E << 8));
    CHECK(vga_read_cell(71, 20) == (uint16_t)('Y' | 0x1E << 8));
    CHECK(display_font_intact());                 /* letters still have shapes */
    CHECK(ac_read(6) == 6 && !(ac_read(0x10) & 0x08));   /* our palette setup too */

    /* Day 35/36: the double-buffered screen and the pointer */
    CHECK(screen_open(800, 600) == 0);
    struct canvas *back = screen_back(), *front = screen_front();
    gfx_fill(back, 0, 0, back->w, back->h, 0x336699);
    CHECK(gfx_get(front, 400, 300) != 0x336699);        /* not shown yet */
    screen_present();
    CHECK(gfx_get(front, 400, 300) == 0x336699);
    screen_pointer(100, 100, CURSOR_ARROW, 1);
    CHECK(gfx_get(front, 100, 100) != 0x336699);        /* outline at hot spot */
    screen_pointer(300, 300, CURSOR_ARROW, 1);
    CHECK(gfx_get(front, 100, 100) == 0x336699);        /* erased from old spot */
    screen_close();
    CHECK(!display_is_graphics() && vga_read_cell(70, 20) == (uint16_t)('Z' | 0x1E << 8));

    CHECK(mouse_present());                             /* QEMU has a PS/2 mouse */
    mouse_set_bounds(640, 480);
    int mx, my;
    uint8_t mb;
    mouse_position(&mx, &my, &mb);
    CHECK(mx == 320 && my == 240 && mb == 0);
}

/* Day 40: the desktop, driven from inside its own loop. A test window's
 * tick runs one step per frame - like a user who clicks very fast - and
 * finally quits the desktop. */
static struct window *probe;
static int            gui_step, gui_frames_ok;

static int gui_probe_tick(struct window *w, uint64_t now)
{
    (void)now;
    struct window *a, *n1;
    switch (gui_step++) {
    case 0:
        CHECK(wm_focused() == w && wm_window_count() == 1);
        app_launch(app_find("about"));
        a = wm_find("about");
        CHECK(a && wm_focused() == a && wm_window_count() == 2);
        app_launch(app_find("about"));                 /* one About only:   */
        CHECK(wm_window_count() == 2);                 /* it is focused     */
        app_launch(app_find("notepad"));               /* Notepad: many     */
        app_launch(app_find("notepad"));
        CHECK(wm_window_count() == 4);
        n1 = wm_find("notepad");
        CHECK(n1 && wm_focused() == n1);
        wm_focus(w);
        CHECK(wm_focused() == w && wm_window_at(3) == w);   /* top of the stack */
        a->flags |= WIN_MINIMIZED;                     /* minimized: not focusable */
        CHECK(wm_focused() == w);
        wm_focus(a);
        CHECK(!(a->flags & WIN_MINIMIZED) && wm_focused() == a);
        wm_close(a);                                   /* deferred to frame end */
        CHECK(wm_window_count() == 3);
        break;
    case 1:
        CHECK(!wm_find("about") && wm_window_count() == 3);
        CHECK(app_find("terminal") && app_find("paint") && app_find("settings") && !app_find("x"));
        gui_frames_ok = wm_frame_count() > 0;
        app_launch(app_find("sysmon"));
        app_launch(app_find("calc"));
        app_launch(app_find("snake"));
        app_launch(app_find("clock"));
        app_launch(app_find("files"));
        app_launch(app_find("paint"));
        break;
    case 2:
        CHECK(wm_window_count() == 9);                 /* all drew one frame */
        wm_quit();
        break;
    }
    return 1;
}

static void gui_probe_start(void)
{
    probe = wm_open("probe", "self-test", ICON_LOGO, 200, 100);
    if (probe)
        probe->tick = gui_probe_tick;
}

static void test_desktop(void)
{
    if (!display_available())
        return;
    struct heap_stats before, after;
    heap_get_stats(&before);
    gui_step = 0;
    CHECK(wm_run(gui_probe_start) == 0);
    CHECK(gui_step == 3 && gui_frames_ok);
    CHECK(!display_is_graphics() && !wm_running());
    heap_get_stats(&after);
    CHECK(after.used_bytes == before.used_bytes);      /* every window freed */
    CHECK(heap_check() == 0);
}

static void test_memory(const struct multiboot_info *mbi)
{
    CHECK((uintptr_t)kernel_start == 0x100000);
    CHECK((uintptr_t)kernel_end > (uintptr_t)kernel_start);
    CHECK(((uintptr_t)kernel_end & 0xFFF) == 0); /* linker.ld aligns to 4K */
    CHECK(mbi->flags & MBI_FLAG_MMAP);
    CHECK(multiboot_usable_bytes(mbi) > 1024 * 1024);
}

int selftest_run(const struct multiboot_info *mbi)
{
    passed = failed = 0;
    klog(LOG_INFO, "running self-tests...");
    test_string();
    test_format();
    test_gdt();
    test_idt();
    test_exceptions();
    test_pic();
    test_timer();
    test_input();
    test_pmm();
    test_paging();
    test_vmm();
    test_heap();
    test_cpu_state();
    test_display();
    test_files();
    test_devices();
    test_options();
    test_graphics();
    test_desktop();
    test_memory(mbi);
    klog(failed ? LOG_ERROR : LOG_OK, "self-test: %d passed, %d failed",
         passed, failed);
    return failed;
}

/* QEMU's isa-debug-exit device (enabled in `make test`) turns a write to
 * port 0xF4 into "exit QEMU with status (value << 1) | 1".
 * On real hardware nothing listens on 0xF4, so we fall through and halt. */
void qemu_exit(uint32_t code)
{
    outl(0xF4, code);
    halt_forever();
}
