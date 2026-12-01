/* src/kernel/selftest.c - tests that must run INSIDE the kernel because
 * they need the real CPU state (GDT, segment registers, memory map...).
 *
 * Boot with the word "test" on the command line (GRUB menu entry 2, or
 * `make test`). The result goes to the serial port and QEMU exits with a
 * status code, so a script can tell pass from fail without a human. */
#include <stdint.h>
#include "console.h"
#include "cpu.h"
#include "format.h"
#include "gdt.h"
#include "io.h"
#include "multiboot.h"
#include "selftest.h"
#include "string.h"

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

static void test_cpu_state(void)
{
    CHECK(read_cr0() & 1u);                      /* PE: protected mode on  */
    CHECK(!(read_cr0() & 0x80000000u));          /* PG: paging still off   */
    CHECK(!(read_eflags() & 0x200u));            /* IF: interrupts off     */

    uint32_t esp = read_esp();                   /* we run on OUR stack    */
    CHECK(esp > (uint32_t)(uintptr_t)stack_bottom &&
          esp <= (uint32_t)(uintptr_t)stack_top);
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
    test_cpu_state();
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
