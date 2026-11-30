/* tests/host/test_format.c - run the kernel's printf engine on Linux and
 * compare every result with glibc's snprintf.
 *
 * Why this works: src/lib/format.c only does arithmetic and calls a
 * callback. It never touches hardware, so the same C file compiles and
 * runs as a normal Linux program.
 *
 * Build + run:   make host-test
 */
#include <stdio.h>
#include <string.h>
#include <limits.h>
#include <stdint.h>
#include "format.h"

static int passed, failed;

/* Compare ksnprintf against snprintf for the same format + arguments. */
#define SAME(...)                                                          \
    do {                                                                   \
        char want[256], got[256];                                          \
        int wn = snprintf(want, sizeof want, __VA_ARGS__);                 \
        int gn = ksnprintf(got, sizeof got, __VA_ARGS__);                  \
        if (wn == gn && strcmp(want, got) == 0) {                          \
            passed++;                                                      \
        } else {                                                           \
            failed++;                                                      \
            printf("FAIL line %d: %s\n   glibc  [%s] (%d)\n   kernel [%s] (%d)\n", \
                   __LINE__, #__VA_ARGS__, want, wn, got, gn);             \
        }                                                                  \
    } while (0)

/* For our extensions (%b, kernel-style %p): compare with a fixed string. */
#define EXPECT(expected, ...)                                              \
    do {                                                                   \
        char got[256];                                                     \
        ksnprintf(got, sizeof got, __VA_ARGS__);                           \
        if (strcmp(got, expected) == 0) {                                  \
            passed++;                                                      \
        } else {                                                           \
            failed++;                                                      \
            printf("FAIL line %d: %s\n   want [%s]\n   got  [%s]\n",       \
                   __LINE__, #__VA_ARGS__, expected, got);                 \
        }                                                                  \
    } while (0)

int main(void)
{
    /* plain text and %% */
    SAME("hello");
    SAME("100%% sure");
    SAME("");

    /* integers */
    SAME("%d", 0);
    SAME("%d", 42);
    SAME("%d", -42);
    SAME("%d", INT_MAX);
    SAME("%d", INT_MIN);
    SAME("%i", -7);
    SAME("%u", 3000000000u);
    SAME("%x", 0xdeadbeef);
    SAME("%X", 0xdeadbeef);
    SAME("%o", 8);
    SAME("%#x", 255);
    SAME("%#X", 255);
    SAME("%#x", 0);

    /* width, flags, precision */
    SAME("[%5d]", 42);
    SAME("[%-5d]", 42);
    SAME("[%05d]", 42);
    SAME("[%05d]", -42);
    SAME("[%+d]", 42);
    SAME("[% d]", 42);
    SAME("[%+d]", -42);
    SAME("[%08x]", 0xbeef);
    SAME("[%#010x]", 0xbeef);
    SAME("[%.3d]", 7);
    SAME("[%8.3d]", -7);
    SAME("[%-8.3d]", 7);
    SAME("[%.0d]", 0);
    SAME("[%05.2d]", 3);
    SAME("[%*d]", 6, 12);
    SAME("[%-*d]", 6, 12);
    SAME("[%*d]", -6, 12);
    SAME("[%2d]", 12345);

    /* length modifiers */
    SAME("%hhd", 300);
    SAME("%hhu", 300);
    SAME("%hd", 70000);
    SAME("%ld", -123456789L);
    SAME("%lu", 4000000000UL);
    SAME("%lld", -9000000000LL);
    SAME("%llu", 18446744073709551615ULL);
    SAME("%llx", 0x123456789abcdefULL);
    SAME("%lld", LLONG_MIN);
    SAME("%zu", (size_t)12345);

    /* chars and strings */
    SAME("%c%c%c", 'P', 'O', 'S');
    SAME("[%3c]", 'x');
    SAME("[%-3c]", 'x');
    SAME("%s", "Paul OS");
    SAME("[%10s]", "OS");
    SAME("[%-10s]", "OS");
    SAME("[%.3s]", "abcdef");
    SAME("[%.*s]", 2, "abcdef");
    SAME("[%8.3s]", "abcdef");

    /* mixed */
    SAME("%s v%d.%d.%d built %s", "Paul OS", 0, 0, 2, "today");
    SAME("mem: %u KiB, map at %#x, %d entries", 523904u, 0x9000, 6);

    /* our extensions */
    EXPECT("10011010", "%b", 0x9A);
    EXPECT("0b101", "%#b", 5);
    EXPECT("00001111", "%08b", 15);
    EXPECT(sizeof(void *) == 8 ? "0x00000000000b8000" : "0x000b8000",
           "%p", (void *)0xB8000);
    EXPECT("(null)", "%s", (char *)NULL);
    EXPECT("%q", "%q");
    EXPECT("abc%", "abc%");

    /* truncation: returns the FULL length, buffer always terminated */
    {
        char small[6];
        int n = ksnprintf(small, sizeof small, "%s", "Hello, Paul OS");
        if (n == 14 && strcmp(small, "Hello") == 0) passed++;
        else { failed++; printf("FAIL truncation: n=%d buf=[%s]\n", n, small); }
        n = ksnprintf(NULL, 0, "%d", 12345);
        if (n == 5) passed++;
        else { failed++; printf("FAIL size-0 call: n=%d\n", n); }
    }

    printf("format: %d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
