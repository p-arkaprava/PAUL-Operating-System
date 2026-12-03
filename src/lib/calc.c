/* src/lib/calc.c - integer expression evaluator (Day 32). See calc.h. */
#include <stddef.h>
#include "calc.h"

struct parser {
    const char *start, *p;
    const char *error;
    const char *error_at;
};

static void skip_spaces(struct parser *ps)
{
    while (*ps->p == ' ' || *ps->p == '\t')
        ps->p++;
}

static int fail(struct parser *ps, const char *msg)
{
    if (!ps->error) {                     /* keep the FIRST error */
        ps->error = msg;
        ps->error_at = ps->p;
    }
    return 0;
}

/* Is the next token `op`? If so, consume it. "<<" must not match "<" etc. */
static int accept(struct parser *ps, const char *op)
{
    skip_spaces(ps);
    size_t n = 0;
    while (op[n]) {
        if (ps->p[n] != op[n])
            return 0;
        n++;
    }
    /* '*' must not eat the first half of '**', '<' of '<<'... */
    if (n == 1 && (op[0] == '*' || op[0] == '<' || op[0] == '>') && ps->p[1] == op[0])
        return 0;
    ps->p += n;
    return 1;
}

static int64_t expr(struct parser *ps);
static int64_t unary(struct parser *ps);

static int digit_value(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return 99;
}

static int64_t number(struct parser *ps)
{
    int base = 10;
    if (ps->p[0] == '\'' && ps->p[1] && ps->p[2] == '\'') {   /* 'A' = 65 */
        int64_t v = (unsigned char)ps->p[1];
        ps->p += 3;
        return v;
    }
    if (ps->p[0] == '0' && (ps->p[1] == 'x' || ps->p[1] == 'X')) {
        base = 16;
        ps->p += 2;
    } else if (ps->p[0] == '0' && (ps->p[1] == 'b' || ps->p[1] == 'B')) {
        base = 2;
        ps->p += 2;
    }
    if (digit_value(*ps->p) >= base)
        return fail(ps, "expected a number");
    uint64_t v = 0;
    while (digit_value(*ps->p) < base)
        v = v * (uint64_t)base + (uint64_t)digit_value(*ps->p++);
    return (int64_t)v;
}

static int64_t primary(struct parser *ps)
{
    skip_spaces(ps);
    if (accept(ps, "(")) {
        int64_t v = expr(ps);
        if (!accept(ps, ")"))
            return fail(ps, "missing ')'");
        return v;
    }
    return number(ps);
}

static int64_t power(struct parser *ps)
{
    int64_t base = primary(ps);
    if (!accept(ps, "**"))
        return base;
    int64_t e = unary(ps);                /* right-assoc: 2**3**2 = 2**9 */
    if (e < 0)
        return fail(ps, "negative exponent");
    int64_t r = 1;
    while (e-- > 0 && !ps->error)
        r *= base;
    return r;
}

static int64_t unary(struct parser *ps)
{
    if (accept(ps, "-")) return -unary(ps);
    if (accept(ps, "+")) return unary(ps);
    if (accept(ps, "~")) return ~unary(ps);
    return power(ps);
}

static int64_t product(struct parser *ps)
{
    int64_t v = unary(ps);
    for (;;) {
        if (accept(ps, "*")) {
            v *= unary(ps);
        } else if (accept(ps, "/") || accept(ps, "%")) {
            char op = ps->p[-1];
            skip_spaces(ps);
            const char *at = ps->p;              /* where the divisor starts */
            int64_t d = unary(ps);
            if (d == 0) {
                ps->p = at;
                return fail(ps, "division by zero");
            }
            v = op == '/' ? v / d : v % d;
        } else {
            return v;
        }
    }
}

static int64_t sum(struct parser *ps)
{
    int64_t v = product(ps);
    for (;;) {
        if (accept(ps, "+"))      v += product(ps);
        else if (accept(ps, "-")) v -= product(ps);
        else return v;
    }
}

static int64_t shift(struct parser *ps)
{
    int64_t v = sum(ps);
    for (;;) {
        if (accept(ps, "<<"))      v = (int64_t)((uint64_t)v << (sum(ps) & 63));
        else if (accept(ps, ">>")) v >>= sum(ps) & 63;
        else return v;
    }
}

static int64_t and_(struct parser *ps)
{
    int64_t v = shift(ps);
    while (accept(ps, "&"))
        v &= shift(ps);
    return v;
}

static int64_t xor_(struct parser *ps)
{
    int64_t v = and_(ps);
    while (accept(ps, "^"))
        v ^= and_(ps);
    return v;
}

static int64_t expr(struct parser *ps)
{
    int64_t v = xor_(ps);
    while (accept(ps, "|"))
        v |= xor_(ps);
    return v;
}

int calc_eval(const char *text, int64_t *result, const char **error, int *error_pos)
{
    struct parser ps = { text, text, NULL, NULL };
    int64_t v = expr(&ps);
    skip_spaces(&ps);
    if (!ps.error && *ps.p)
        fail(&ps, *ps.p == ')' ? "unexpected ')'" : "unexpected character");
    if (ps.error) {
        *error = ps.error;
        *error_pos = (int)(ps.error_at - ps.start);
        return -1;
    }
    *result = v;
    return 0;
}
