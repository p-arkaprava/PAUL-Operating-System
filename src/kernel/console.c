/* src/kernel/console.c - kprintf on top of the VGA driver (Day 10).
 *
 * kvformat() (src/lib/format.c) does the formatting and calls
 * emit_console() once per finished character. */
#include "console.h"
#include "format.h"
#include "vga.h"

void console_init(void)
{
    vga_init();
}

void kputc(char c)
{
    vga_putc(c);
}

void kputs(const char *s)
{
    while (*s)
        kputc(*s++);
}

static void emit_console(char c, void *ctx)
{
    (void)ctx;
    kputc(c);
}

int kvprintf(const char *fmt, va_list ap)
{
    return kvformat(emit_console, 0, fmt, ap);
}

int kprintf(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = kvprintf(fmt, ap);
    va_end(ap);
    return n;
}
