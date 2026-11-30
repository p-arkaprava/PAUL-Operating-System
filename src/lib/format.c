/* src/lib/format.c - the printf engine behind kprintf and ksnprintf.
 *
 * How a conversion spec is parsed:
 *
 *     %  -0#+   12   .5   ll   x
 *        flags  width prec len conversion
 *
 * Integers are converted by repeated division (value % base gives the
 * lowest digit), so digits come out in REVERSE; we collect them in a small
 * buffer and emit them backwards.
 */
#include <stdint.h>
#include "format.h"

#define F_LEFT  0x01   /* '-'  pad on the right instead of the left */
#define F_ZERO  0x02   /* '0'  pad numbers with zeros               */
#define F_ALT   0x04   /* '#'  0x / 0X / 0b prefix                  */
#define F_PLUS  0x08   /* '+'  always print a sign                  */
#define F_SPACE 0x10   /* ' '  space where a '+' would go           */

enum length { LEN_DEFAULT, LEN_HH, LEN_H, LEN_L, LEN_LL, LEN_Z };

struct out {
    format_emit_fn emit;
    void *ctx;
    int count;
};

static void put(struct out *o, char c)
{
    o->emit(c, o->ctx);
    o->count++;
}

static void pad(struct out *o, char c, int n)
{
    while (n-- > 0)
        put(o, c);
}

static void format_number(struct out *o, unsigned long long value, int negative,
                          unsigned base, int upper, int flags,
                          int width, int precision)
{
    const char *set = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    char digits[64];                 /* 64 binary digits is the worst case */
    int n = 0;

    /* C rule: precision 0 and value 0 prints no digits at all. */
    if (value == 0 && precision != 0)
        digits[n++] = '0';
    while (value) {
        digits[n++] = set[value % base];
        value /= base;
    }

    /* Sign or prefix. "0x" is only added for a non-zero value (like glibc). */
    char prefix[3];
    int plen = 0;
    if (negative)
        prefix[plen++] = '-';
    else if (flags & F_PLUS)
        prefix[plen++] = '+';
    else if (flags & F_SPACE)
        prefix[plen++] = ' ';
    if ((flags & F_ALT) && n > 0 && !(n == 1 && digits[0] == '0')) {
        if (base == 16) {
            prefix[plen++] = '0';
            prefix[plen++] = upper ? 'X' : 'x';
        } else if (base == 2) {
            prefix[plen++] = '0';
            prefix[plen++] = 'b';
        }
    }

    /* Leading zeros: from the precision, or from '0' + width
     * (the '0' flag is ignored when a precision is given, as in C). */
    int zeros = (precision > n) ? precision - n : 0;
    int len = plen + zeros + n;
    if ((flags & F_ZERO) && !(flags & F_LEFT) && precision < 0 && width > len) {
        zeros += width - len;
        len = width;
    }

    if (!(flags & F_LEFT))
        pad(o, ' ', width - len);
    for (int i = 0; i < plen; i++)
        put(o, prefix[i]);
    pad(o, '0', zeros);
    while (n--)
        put(o, digits[n]);
    if (flags & F_LEFT)
        pad(o, ' ', width - len);
}

static void format_string(struct out *o, const char *s, int flags,
                          int width, int precision)
{
    if (!s)
        s = "(null)";
    int len = 0;
    while (s[len] && (precision < 0 || len < precision))
        len++;
    if (!(flags & F_LEFT))
        pad(o, ' ', width - len);
    for (int i = 0; i < len; i++)
        put(o, s[i]);
    if (flags & F_LEFT)
        pad(o, ' ', width - len);
}

/* Fetch an unsigned argument of the right size. Note: char and short are
 * promoted to int when passed through '...', so we read an int and cast. */
static unsigned long long get_unsigned(va_list *ap, enum length len)
{
    switch (len) {
    case LEN_HH: return (unsigned char)va_arg(*ap, unsigned int);
    case LEN_H:  return (unsigned short)va_arg(*ap, unsigned int);
    case LEN_L:  return va_arg(*ap, unsigned long);
    case LEN_LL: return va_arg(*ap, unsigned long long);
    case LEN_Z:  return va_arg(*ap, size_t);
    default:     return va_arg(*ap, unsigned int);
    }
}

static long long get_signed(va_list *ap, enum length len)
{
    switch (len) {
    case LEN_HH: return (signed char)va_arg(*ap, int);
    case LEN_H:  return (short)va_arg(*ap, int);
    case LEN_L:  return va_arg(*ap, long);
    case LEN_LL: return va_arg(*ap, long long);
    case LEN_Z:  return (long long)va_arg(*ap, size_t);
    default:     return va_arg(*ap, int);
    }
}

int kvformat(format_emit_fn emit, void *ctx, const char *fmt, va_list ap_in)
{
    struct out o = { emit, ctx, 0 };
    va_list ap;
    va_copy(ap, ap_in);   /* we pass &ap to helpers; a copy keeps that portable */

    for (const char *p = fmt; *p; p++) {
        if (*p != '%') {
            put(&o, *p);
            continue;
        }
        const char *spec_start = p++;   /* remember where the % was */

        /* 1. flags */
        int flags = 0;
        for (;; p++) {
            if      (*p == '-') flags |= F_LEFT;
            else if (*p == '0') flags |= F_ZERO;
            else if (*p == '#') flags |= F_ALT;
            else if (*p == '+') flags |= F_PLUS;
            else if (*p == ' ') flags |= F_SPACE;
            else break;
        }

        /* 2. width */
        int width = 0;
        if (*p == '*') {
            width = va_arg(ap, int);
            if (width < 0) {            /* C rule: negative * width means '-' */
                flags |= F_LEFT;
                width = -width;
            }
            p++;
        } else {
            while (*p >= '0' && *p <= '9')
                width = width * 10 + (*p++ - '0');
        }

        /* 3. precision (-1 = not given) */
        int precision = -1;
        if (*p == '.') {
            p++;
            precision = 0;
            if (*p == '*') {
                precision = va_arg(ap, int);
                if (precision < 0)
                    precision = -1;
                p++;
            } else {
                while (*p >= '0' && *p <= '9')
                    precision = precision * 10 + (*p++ - '0');
            }
        }

        /* 4. length modifier */
        enum length len = LEN_DEFAULT;
        if (*p == 'h') {
            len = LEN_H;
            if (*++p == 'h') { len = LEN_HH; p++; }
        } else if (*p == 'l') {
            len = LEN_L;
            if (*++p == 'l') { len = LEN_LL; p++; }
        } else if (*p == 'z') {
            len = LEN_Z;
            p++;
        }

        /* 5. conversion */
        switch (*p) {
        case 'd':
        case 'i': {
            long long v = get_signed(&ap, len);
            /* -(v+1)+1 avoids overflow for the most negative number */
            unsigned long long mag = v < 0 ? (unsigned long long)(-(v + 1)) + 1
                                           : (unsigned long long)v;
            format_number(&o, mag, v < 0, 10, 0, flags, width, precision);
            break;
        }
        case 'u':
            format_number(&o, get_unsigned(&ap, len), 0, 10, 0,
                          flags & ~(F_PLUS | F_SPACE), width, precision);
            break;
        case 'x':
        case 'X':
            format_number(&o, get_unsigned(&ap, len), 0, 16, *p == 'X',
                          flags & ~(F_PLUS | F_SPACE), width, precision);
            break;
        case 'o':
            format_number(&o, get_unsigned(&ap, len), 0, 8, 0,
                          flags & ~(F_PLUS | F_SPACE | F_ALT), width, precision);
            break;
        case 'b':
            format_number(&o, get_unsigned(&ap, len), 0, 2, 0,
                          flags & ~(F_PLUS | F_SPACE), width, precision);
            break;
        case 'p': {
            /* Kernel style: always 0x + every hex digit of the pointer. */
            uintptr_t v = (uintptr_t)va_arg(ap, void *);
            put(&o, '0');
            put(&o, 'x');
            format_number(&o, v, 0, 16, 0, F_ZERO, (int)sizeof(void *) * 2, -1);
            break;
        }
        case 'c': {
            char c = (char)va_arg(ap, int);
            if (!(flags & F_LEFT))
                pad(&o, ' ', width - 1);
            put(&o, c);
            if (flags & F_LEFT)
                pad(&o, ' ', width - 1);
            break;
        }
        case 's':
            format_string(&o, va_arg(ap, const char *), flags, width, precision);
            break;
        case '%':
            put(&o, '%');
            break;
        case '\0':                       /* format ended in the middle of a spec */
            for (const char *q = spec_start; q < p; q++)
                put(&o, *q);
            p--;                         /* let the for-loop see the '\0' */
            break;
        default:                         /* unknown: print the spec literally */
            for (const char *q = spec_start; q <= p; q++)
                put(&o, *q);
            break;
        }
    }
    va_end(ap);
    return o.count;
}

/* ---- ksnprintf: emit into a buffer ----------------------------------- */
struct buf_ctx {
    char  *buf;
    size_t size;
    size_t pos;
};

static void emit_to_buffer(char c, void *ctx)
{
    struct buf_ctx *b = ctx;
    if (b->pos + 1 < b->size)   /* always leave room for the '\0' */
        b->buf[b->pos] = c;
    b->pos++;                   /* keep counting even when full */
}

int kvsnprintf(char *buf, size_t size, const char *fmt, va_list ap)
{
    struct buf_ctx b = { buf, size, 0 };
    int n = kvformat(emit_to_buffer, &b, fmt, ap);
    if (size > 0)
        buf[b.pos < size ? b.pos : size - 1] = '\0';
    return n;
}

int ksnprintf(char *buf, size_t size, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = kvsnprintf(buf, size, fmt, ap);
    va_end(ap);
    return n;
}
