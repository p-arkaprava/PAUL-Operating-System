/* tests/host/test_calc.c - the calculator and calendar maths (Day 32). */
#include <stdio.h>
#include <string.h>
#include "calc.h"
#include "datetime.h"

static int passed, failed;
#define CHECK(cond)                                                       \
    do {                                                                  \
        if (cond) passed++;                                               \
        else { failed++; printf("FAIL line %d: %s\n", __LINE__, #cond); } \
    } while (0)

static int ok(const char *s, int64_t want)
{
    int64_t v;
    const char *err;
    int pos;
    if (calc_eval(s, &v, &err, &pos) != 0) {
        printf("  '%s': error %s at %d\n", s, err, pos);
        return 0;
    }
    if (v != want)
        printf("  '%s' = %lld, wanted %lld\n", s, (long long)v, (long long)want);
    return v == want;
}

static int bad(const char *s, const char *want_err, int want_pos)
{
    int64_t v;
    const char *err = NULL;
    int pos = -1;
    if (calc_eval(s, &v, &err, &pos) == 0)
        return 0;
    if (strcmp(err, want_err) != 0 || pos != want_pos)
        printf("  '%s': got '%s' at %d\n", s, err, pos);
    return strcmp(err, want_err) == 0 && pos == want_pos;
}

int main(void)
{
    /* precedence and associativity, as in C */
    CHECK(ok("2+3*4", 14));
    CHECK(ok("(2+3)*4", 20));
    CHECK(ok("10-4-3", 3));                 /* left-assoc */
    CHECK(ok("100/10/5", 2));
    CHECK(ok("2**3**2", 512));              /* right-assoc power */
    CHECK(ok("-2**2", -4));                 /* power binds tighter than minus */
    CHECK(ok("7%3", 1));
    CHECK(ok("-7/2", -3));                  /* C: truncate toward zero */
    CHECK(ok("1<<10", 1024));
    CHECK(ok("1<<2+1", 8));                 /* + before << */
    CHECK(ok("6&3|8", 10));
    CHECK(ok("5^1", 4));
    CHECK(ok("~0", -1));
    CHECK(ok("--5", 5));
    CHECK(ok("  ( 1 + 2 ) * ( 3 + 4 )  ", 21));
    /* number formats */
    CHECK(ok("0xff", 255));
    CHECK(ok("0b1010", 10));
    CHECK(ok("'A'", 65));
    CHECK(ok("0x10 + 0b1 + 'a'", 16 + 1 + 97));
    CHECK(ok("4294967296*2", 8589934592LL)); /* 64-bit */
    CHECK(ok("1193182/100", 11931));         /* truncates (the PIT code rounds) */
    /* errors and where they are */
    CHECK(bad("1/0", "division by zero", 2));
    CHECK(bad("5 % (2-2)", "division by zero", 4));
    CHECK(bad("2+", "expected a number", 2));
    CHECK(bad("(1+2", "missing ')'", 4));
    CHECK(bad("1+2)", "unexpected ')'", 3));
    CHECK(bad("3 $ 4", "unexpected character", 2));
    CHECK(bad("0x", "expected a number", 2));
    CHECK(bad("", "expected a number", 0));
    CHECK(bad("2**-1", "negative exponent", 5));

    /* calendar */
    CHECK(is_leap_year(2024) && !is_leap_year(2023));
    CHECK(!is_leap_year(1900) && is_leap_year(2000));
    CHECK(days_in_month(2024, 2) == 29 && days_in_month(2026, 2) == 28);
    CHECK(days_in_month(2026, 12) == 31 && days_in_month(2026, 4) == 30);
    CHECK(days_in_month(2026, 13) == 0);
    CHECK(day_of_week(1970, 1, 1) == 4);    /* Thursday: the Unix epoch */
    CHECK(day_of_week(2000, 1, 1) == 6);    /* Saturday */
    CHECK(day_of_week(2026, 12, 3) == 4);   /* Thursday */
    CHECK(day_of_week(2024, 2, 29) == 4);   /* leap day 2024: Thursday */
    CHECK(day_of_week(1969, 7, 20) == 0);   /* Sunday: the Moon landing */
    CHECK(strcmp(month_name(12), "December") == 0);
    CHECK(strcmp(weekday_name(0), "Sunday") == 0 && strcmp(month_name(0), "?") == 0);

    printf("calc: %d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
