/* src/kernel/console.c - fan-out of kernel output to VGA and serial,
 * plus kprintf and a small levelled logger (klog).
 *
 * Colour: on VGA we change the attribute byte; on serial we send ANSI
 * escape sequences (ESC [ 3x m), which your Linux terminal turns into
 * colours. The VGA driver never sees the escape codes.
 */
#include "console.h"
#include "format.h"
#include "serial.h"
#include "vga.h"

static int serial_enabled;
static enum log_level min_level = LOG_DEBUG;

void console_init(void)
{
    vga_init();
    serial_enabled = (serial_init() == 0);
}

int console_has_serial(void)
{
    return serial_enabled;
}

void kputc(char c)
{
    vga_putc(c);
    if (serial_enabled)
        serial_putc(c);
}

void kputs(const char *s)
{
    while (*s)
        kputc(*s++);
}

static void serial_only(const char *s)
{
    if (serial_enabled)
        serial_write(s);
}

static void emit_console(char c, void *ctx)
{
    (void)ctx;                       /* unused: the console has no state */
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

/* ---- klog ------------------------------------------------------------ */
static const struct {
    const char *tag;
    uint8_t     vga_fg;
    const char *ansi;
} level_style[] = {
    [LOG_DEBUG] = { "DEBUG", VGA_COLOR_DARK_GREY,   "\033[90m" },
    [LOG_INFO]  = { "INFO ", VGA_COLOR_LIGHT_CYAN,  "\033[36m" },
    [LOG_OK]    = { " OK  ", VGA_COLOR_LIGHT_GREEN, "\033[32m" },
    [LOG_WARN]  = { "WARN ", VGA_COLOR_YELLOW,      "\033[33m" },
    [LOG_ERROR] = { "ERROR", VGA_COLOR_LIGHT_RED,   "\033[31m" },
};

void klog_set_min_level(enum log_level level)
{
    min_level = level;
}

void klog(enum log_level level, const char *fmt, ...)
{
    if (level < min_level)
        return;

    uint8_t saved = vga_get_color();

    kputc('[');
    vga_set_color(level_style[level].vga_fg, VGA_COLOR_BLACK);
    serial_only(level_style[level].ansi);
    kputs(level_style[level].tag);
    serial_only("\033[0m");          /* ANSI reset */
    vga_set_attr(saved);
    kputs("] ");

    va_list ap;
    va_start(ap, fmt);
    kvprintf(fmt, ap);
    va_end(ap);
    kputc('\n');
}
