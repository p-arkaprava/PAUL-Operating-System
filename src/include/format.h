/* src/include/format.h - printf-style formatting, independent of any device.
 *
 * The formatter never touches the screen or the serial port. It hands each
 * finished character to an "emit" callback. That one design choice gives us:
 *   kprintf   -> emit = console (VGA + serial)
 *   ksnprintf -> emit = "store into a char buffer"
 *   host unit tests -> same code compiled on Linux and compared to glibc
 *
 * Supported:  %c %s %d %i %u %x %X %o %b %p %%
 *   flags:     -  (left-justify)   0 (zero-pad)   # (0x / 0b prefix)
 *              +  (always sign)    space (space before positive numbers)
 *   width:     a number or *      precision: .number or .*
 *   length:    hh h l ll z        (ll = 64-bit, needs libgcc on i386)
 *   %b (binary) is an extension; C23 later standardised it.
 */
#ifndef PAULOS_FORMAT_H
#define PAULOS_FORMAT_H

#include <stdarg.h>
#include <stddef.h>

typedef void (*format_emit_fn)(char c, void *ctx);

/* Core engine. Returns the number of characters emitted. */
int kvformat(format_emit_fn emit, void *ctx, const char *fmt, va_list ap);

/* Like C99 snprintf: writes at most size-1 chars plus '\0', and returns
 * the length the full output WOULD have had (so you can detect truncation). */
int kvsnprintf(char *buf, size_t size, const char *fmt, va_list ap);
int ksnprintf(char *buf, size_t size, const char *fmt, ...)
    __attribute__((format(printf, 3, 4)));

#endif
