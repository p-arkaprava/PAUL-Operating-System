/* src/kernel/console.c - fan-out of kernel output to VGA and serial,
 * plus kprintf and a small levelled logger (klog).
 *
 * Colour: on VGA we change the attribute byte; on serial we send ANSI
 * escape sequences (ESC [ 3x m), which your Linux terminal turns into
 * colours.
 *
 * Week 5 (Day 29):
 *   - the VGA driver understands ANSI escapes itself, so a string like
 *     "\033[92mok\033[0m" is green on BOTH outputs
 *   - colours set with vga_set_color() are MIRRORED to the serial port as
 *     ANSI codes, so the terminal shows the same colours as the screen
 *   - characters 0x80-0xFF are code page 437 (box lines, blocks) on VGA;
 *     on serial they are sent as UTF-8 so Linux shows the same symbol
 *   - everything printed during boot, and every klog() line after it, is
 *     also kept in a 16 KiB ring: the KERNEL LOG, read back with `dmesg`.
 *     (Like Linux: dmesg holds kernel messages, not your shell session.)
 */
#include "console.h"
#include "heap.h"
#include "format.h"
#include "serial.h"
#include "vga.h"

static int serial_enabled;
static enum log_level min_level = LOG_DEBUG;

/* ---- the kernel log ring (dmesg) -------------------------------------- */
#define LOG_SIZE 16384
static char     log_ring[LOG_SIZE];
static uint32_t log_written;          /* total bytes ever written        */
static int      log_capture = 1;      /* boot: everything; later: klog   */
static int      log_in_escape;        /* ANSI codes are not stored       */

static void log_byte(char c)
{
    if (!log_capture)
        return;
    if (c == '\033' || log_in_escape) {
        log_in_escape = !(c >= 0x40 && c <= 0x7E && c != '[');
        return;
    }
    log_ring[log_written++ % LOG_SIZE] = c;
}

void console_log_boot_done(void)
{
    log_capture = 0;
}

void console_dmesg(void)
{
    uint32_t start = log_written > LOG_SIZE ? log_written - LOG_SIZE : 0;
    uint32_t end = log_written;
    int was = log_capture;
    log_capture = 0;                  /* don't log the replay itself */
    for (uint32_t i = start; i < end; i++)
        kputc(log_ring[i % LOG_SIZE]);
    log_capture = was;
}

uint32_t console_log_bytes(void)
{
    return log_written;
}

/* ---- serial: colours and characters ------------------------------------ */
static const uint16_t cp437_unicode[128] = {
    0x00C7, 0x00FC, 0x00E9, 0x00E2, 0x00E4, 0x00E0, 0x00E5, 0x00E7,
    0x00EA, 0x00EB, 0x00E8, 0x00EF, 0x00EE, 0x00EC, 0x00C4, 0x00C5,
    0x00C9, 0x00E6, 0x00C6, 0x00F4, 0x00F6, 0x00F2, 0x00FB, 0x00F9,
    0x00FF, 0x00D6, 0x00DC, 0x00A2, 0x00A3, 0x00A5, 0x20A7, 0x0192,
    0x00E1, 0x00ED, 0x00F3, 0x00FA, 0x00F1, 0x00D1, 0x00AA, 0x00BA,
    0x00BF, 0x2310, 0x00AC, 0x00BD, 0x00BC, 0x00A1, 0x00AB, 0x00BB,
    0x2591, 0x2592, 0x2593, 0x2502, 0x2524, 0x2561, 0x2562, 0x2556,
    0x2555, 0x2563, 0x2551, 0x2557, 0x255D, 0x255C, 0x255B, 0x2510,
    0x2514, 0x2534, 0x252C, 0x251C, 0x2500, 0x253C, 0x255E, 0x255F,
    0x255A, 0x2554, 0x2569, 0x2566, 0x2560, 0x2550, 0x256C, 0x2567,
    0x2568, 0x2564, 0x2565, 0x2559, 0x2558, 0x2552, 0x2553, 0x256B,
    0x256A, 0x2518, 0x250C, 0x2588, 0x2584, 0x258C, 0x2590, 0x2580,
    0x03B1, 0x00DF, 0x0393, 0x03C0, 0x03A3, 0x03C3, 0x00B5, 0x03C4,
    0x03A6, 0x0398, 0x03A9, 0x03B4, 0x221E, 0x03C6, 0x03B5, 0x2229,
    0x2261, 0x00B1, 0x2265, 0x2264, 0x2320, 0x2321, 0x00F7, 0x2248,
    0x00B0, 0x2219, 0x00B7, 0x221A, 0x207F, 0x00B2, 0x25A0, 0x00A0,
};

/* UTF-8: code points up to 0x7FF take 2 bytes, up to 0xFFFF take 3. */
static void serial_utf8(uint16_t cp)
{
    if (cp < 0x800) {
        serial_putc((char)(0xC0 | cp >> 6));
        serial_putc((char)(0x80 | (cp & 0x3F)));
    } else {
        serial_putc((char)(0xE0 | cp >> 12));
        serial_putc((char)(0x80 | ((cp >> 6) & 0x3F)));
        serial_putc((char)(0x80 | (cp & 0x3F)));
    }
}

/* VGA colour number -> ANSI colour number (they are in different orders). */
static const uint8_t vga_to_ansi[8] = { 0, 4, 2, 6, 1, 5, 3, 7 };
static uint8_t serial_attr = 0x07;    /* what the terminal currently shows */
static int     in_escape;             /* inside an ESC [ ... sequence      */

static void serial_color(uint8_t attr)
{
    char seq[24];
    uint8_t fg = attr & 0x0F, bg = attr >> 4;
    unsigned f = fg == VGA_COLOR_LIGHT_GREY ? 39u            /* default fg */
               : (fg & 8 ? 90u : 30u) + vga_to_ansi[fg & 7];
    unsigned b = bg == VGA_COLOR_BLACK ? 49u                 /* default bg */
               : (bg & 8 ? 100u : 40u) + vga_to_ansi[bg & 7];
    ksnprintf(seq, sizeof seq, "\033[0;%u;%um", f, b);
    serial_write(seq);
    serial_attr = attr;
}

static void serial_out(char c)
{
    unsigned char u = (unsigned char)c;
    if (c == '\033')
        in_escape = 1;                /* raw ANSI from the caller: pass it */
    if (in_escape) {
        serial_putc(c);
        if (u >= 0x40 && u <= 0x7E && c != '[')
            in_escape = 0;
        if (c == 'm')                 /* the caller changed colours: the   */
            serial_attr = vga_get_color();  /* VGA parser already followed */
        return;
    }
    if (vga_get_color() != serial_attr && c != '\n')
        serial_color(vga_get_color());
    if (u >= 0x80)
        serial_utf8(cp437_unicode[u - 0x80]);
    else
        serial_putc(c);
}

void console_init(void)
{
    vga_init();
    serial_enabled = (serial_init() == 0);
}

int console_has_serial(void)
{
    return serial_enabled;
}

/* ---- output capture (Day 31): how `cmd > file` works ------------------
 * While capturing, kputc appends to a growing buffer instead of the
 * screen. The command doesn't know or care: it just prints. That is the
 * idea behind Unix's "standard output": a program writes to stdout, and
 * the SHELL decides whether that is the terminal or a file. */
static char  *cap_buf;
static size_t cap_len, cap_size;
static int    capturing, cap_escape;

void console_capture_begin(void)
{
    cap_buf = NULL;
    cap_len = cap_size = 0;
    cap_escape = 0;
    capturing = 1;
}

char *console_capture_end(size_t *len)
{
    capturing = 0;
    *len = cap_len;
    return cap_buf;                   /* the caller kfree()s it */
}

static void capture_byte(char c)
{
    if (c == '\033' || cap_escape) {  /* colours mean nothing in a file */
        cap_escape = !(c >= 0x40 && c <= 0x7E && c != '[');
        return;
    }
    if (cap_len == cap_size) {
        size_t n = cap_size ? cap_size * 2 : 256;
        char *p = krealloc(cap_buf, n);
        if (!p)
            return;                   /* out of memory: drop the byte */
        cap_buf = p;
        cap_size = n;
    }
    cap_buf[cap_len++] = c;
}

void kputc(char c)
{
    if (capturing) {
        capture_byte(c);
        return;
    }
    log_byte(c);
    vga_putc(c);
    if (serial_enabled)
        serial_out(c);
}

void kputs(const char *s)
{
    while (*s)
        kputc(*s++);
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
} level_style[] = {
    [LOG_DEBUG] = { "DEBUG", VGA_COLOR_DARK_GREY   },
    [LOG_INFO]  = { "INFO ", VGA_COLOR_LIGHT_CYAN  },
    [LOG_OK]    = { " OK  ", VGA_COLOR_LIGHT_GREEN },
    [LOG_WARN]  = { "WARN ", VGA_COLOR_YELLOW      },
    [LOG_ERROR] = { "ERROR", VGA_COLOR_LIGHT_RED   },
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
    int was = log_capture;
    log_capture = 1;                  /* klog lines always reach dmesg */

    kputc('[');
    vga_set_color(level_style[level].vga_fg, saved >> 4);
    kputs(level_style[level].tag);  /* the colour reaches serial too */
    vga_set_attr(saved);
    kputs("] ");

    va_list ap;
    va_start(ap, fmt);
    kvprintf(fmt, ap);
    va_end(ap);
    kputc('\n');
    log_capture = was;
}
