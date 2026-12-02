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

static const struct {
    const char *word;
    void (*fn)(void);
    const char *what;
} demos[] = {
    { "div0", demo_div0, "integer division by zero -> #DE (vector 0)" },
};

void demos_run(const char *cmdline)
{
    for (unsigned i = 0; i < sizeof demos / sizeof demos[0]; i++)
        if (cmdline_has(cmdline, demos[i].word)) {
            klog(LOG_INFO, "demo '%s': %s", demos[i].word, demos[i].what);
            demos[i].fn();
        }
}

void demos_list(void)
{
    for (unsigned i = 0; i < sizeof demos / sizeof demos[0]; i++)
        kprintf("  %-6s %s\n", demos[i].word, demos[i].what);
}
