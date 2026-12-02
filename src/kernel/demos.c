/* src/kernel/demos.c - "break it on purpose" demos chosen at boot.
 *
 *   make run-kernel ARGS="div0"
 *
 * Each word on the kernel command line that matches a demo runs it.
 * Most demos crash the kernel ON PURPOSE so you can see what the
 * exception handlers print. */
#include <stdint.h>
#include "cmdline.h"
#include "console.h"
#include "demos.h"
#include "fault.h"
#include "isr.h"
#include "string.h"

/* 'volatile' stops GCC from seeing "1 / 0" at compile time: dividing by
 * a constant zero is undefined behaviour and GCC may delete it or warn.
 * With volatile it must load the value at run time and really divide. */
static void demo_div0(void)
{
    volatile int zero = 0;
    klog(LOG_WARN, "demo: dividing by zero...");
    int x = 100 / zero;
    kprintf("not reached (x = %d)\n", x);
}

/* UD2 is an instruction that exists only to be invalid (0F 0B). */
static void demo_ud(void)
{
    klog(LOG_WARN, "demo: executing ud2...");
    __asm__ volatile ("ud2");
}

/* Our GDT has 5 entries (limit 39). Selector 0x48 = index 9: beyond the
 * end of the table, so loading it into a segment register is a #GP whose
 * error code is the selector itself. */
static void demo_gpf(void)
{
    klog(LOG_WARN, "demo: loading selector 0x48 into ES...");
    __asm__ volatile ("mov %0, %%es" : : "r"((uint32_t)0x48));
}

/* Only vectors 0-31 have gates so far. INT 0x80 finds a not-present
 * gate -> #NP, error code = (0x80 << 3) | 2  (the "IDT" bit). */
static void demo_np(void)
{
    klog(LOG_WARN, "demo: int 0x80 (no gate installed yet)...");
    __asm__ volatile ("int $0x80");
}

/* Day 24: with paging on, 0xA0000000 is not mapped (only 0-16 MiB is). */
static void demo_pf(void)
{
    volatile uint32_t *p = (volatile uint32_t *)0xA0000000u;
    klog(LOG_WARN, "demo: reading unmapped address %p...", (void *)p);
    uint32_t v = *p;
    kprintf("not reached (%u)\n", (unsigned)v);
}

/* A trap that RETURNS: the kernel keeps running afterwards. */
static void demo_int3(void)
{
    __asm__ volatile ("int3" : : "a"(0x1234));
    klog(LOG_OK, "demo: still alive after int3 (breakpoints so far: %u)",
         (unsigned)interrupt_counts[3]);
}

/* Trigger each fault under a fault catcher and survive all of them. */
static void try_one(const char *name, void (*fn)(void))
{
    struct fault_catcher fc;
    fault_arm(&fc);
    if (ksetjmp(&fc.jb) == 0) {
        fn();
        fault_disarm();
        kprintf("  %-5s no fault?!\n", name);
    } else {
        kprintf("  %-5s caught vector %2u %-32s err=%#06x eip=%p\n", name,
                (unsigned)fc.vector, exception_name(fc.vector),
                (unsigned)fc.err_code, (void *)fc.eip);
    }
}

static void demo_catch(void)
{
    try_one("div0", demo_div0);
    try_one("ud", demo_ud);
    try_one("gpf", demo_gpf);
    try_one("np", demo_np);
    try_one("pf", demo_pf);
    klog(LOG_OK, "demo: survived five exceptions");
}

static const struct {
    const char *word;
    void (*fn)(void);
    const char *what;
} demos[] = {
    { "div0",  demo_div0,  "integer division by zero -> #DE (vector 0)" },
    { "ud",    demo_ud,    "invalid opcode (ud2) -> #UD (vector 6)" },
    { "gpf",   demo_gpf,   "bad segment selector -> #GP (vector 13)" },
    { "np",    demo_np,    "int 0x80 with no gate -> #NP (vector 11)" },
    { "pf",    demo_pf,    "read an unmapped address -> #PF (vector 14)" },
    { "int3",  demo_int3,  "breakpoint trap -> #BP (vector 3), then continue" },
    { "catch", demo_catch, "cause 5 faults, recover from each one" },
};

void demos_run(const char *cmdline)
{
    for (unsigned i = 0; i < sizeof demos / sizeof demos[0]; i++)
        if (cmdline_has(cmdline, demos[i].word)) {
            klog(LOG_INFO, "demo '%s': %s", demos[i].word, demos[i].what);
            demos[i].fn();
        }
}

int demos_run_one(const char *word)
{
    for (unsigned i = 0; i < sizeof demos / sizeof demos[0]; i++)
        if (strcmp(word, demos[i].word) == 0) {
            klog(LOG_INFO, "demo '%s': %s", demos[i].word, demos[i].what);
            demos[i].fn();
            return 0;
        }
    return -1;
}

void demos_list(void)
{
    for (unsigned i = 0; i < sizeof demos / sizeof demos[0]; i++)
        kprintf("  %-6s %s\n", demos[i].word, demos[i].what);
}
