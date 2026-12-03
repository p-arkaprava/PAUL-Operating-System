/* tests/host/test_string.c - test src/lib/string.c on Linux.
 *
 * Problem: our functions are called memset, memcpy... exactly like glibc's.
 * Solution: the Makefile compiles with -Dmemset=k_memset (and so on), so in
 * THIS program our versions are renamed and cannot clash with glibc. */
#include <stdio.h>
#include "string.h"        /* ours (found through -iquote src/include) */

static int passed, failed;
#define CHECK(cond)                                                       \
    do {                                                                  \
        if (cond) passed++;                                               \
        else { failed++; printf("FAIL line %d: %s\n", __LINE__, #cond); } \
    } while (0)

int main(void)
{
    char a[32], b[32];

    /* memset / memcmp */
    memset(a, 0x5A, sizeof a);
    CHECK(a[0] == 0x5A && a[31] == 0x5A);
    CHECK(memset(a, 0, 4) == a);                 /* returns dst */
    CHECK(a[3] == 0 && a[4] == 0x5A);
    CHECK(memcmp("abc", "abc", 3) == 0);
    CHECK(memcmp("abc", "abd", 3) < 0);
    CHECK(memcmp("\xff", "\x01", 1) > 0);       /* compares as UNSIGNED */
    CHECK(memcmp("x", "y", 0) == 0);

    /* memcpy */
    CHECK(memcpy(b, "kernel", 7) == b);
    CHECK(strcmp(b, "kernel") == 0);

    /* memmove: every overlap case */
    strncpy(a, "0123456789", sizeof a);
    memmove(a + 3, a, 5);                         /* forward overlap  */
    CHECK(memcmp(a, "0120123489", 10) == 0);
    strncpy(a, "0123456789", sizeof a);
    memmove(a, a + 3, 5);                         /* backward overlap */
    CHECK(memcmp(a, "3456756789", 10) == 0);
    strncpy(a, "0123456789", sizeof a);
    memmove(a, a, 10);                            /* same place       */
    CHECK(memcmp(a, "0123456789", 10) == 0);
    memmove(a, a + 1, 0);                         /* zero length      */
    CHECK(a[0] == '0');

    /* strlen / strcmp / strncmp */
    CHECK(strlen("") == 0);
    CHECK(strlen("Paul OS") == 7);
    CHECK(strcmp("", "") == 0);
    CHECK(strcmp("a", "") > 0);
    CHECK(strcmp("abc", "abcd") < 0);
    CHECK(strcmp("\xe9", "a") > 0);              /* unsigned compare */
    CHECK(strncmp("hello", "help", 3) == 0);
    CHECK(strncmp("hello", "help", 4) != 0);
    CHECK(strncmp("ab", "ab", 10) == 0);
    CHECK(strncmp("x", "y", 0) == 0);

    /* strncpy pads with zeros, and does NOT terminate when src is too long */
    memset(a, 'Z', sizeof a);
    strncpy(a, "hi", 5);
    CHECK(a[0] == 'h' && a[2] == 0 && a[4] == 0 && a[5] == 'Z');
    memset(a, 'Z', sizeof a);
    strncpy(a, "toolong", 3);
    CHECK(a[0] == 't' && a[2] == 'o' && a[3] == 'Z');

    /* strchr */
    const char *s = "paulos";
    CHECK(strchr(s, 'l') == s + 3);
    CHECK(strchr(s, 'q') == NULL);
    CHECK(strchr(s, '\0') == s + 6);            /* the terminator counts */

    /* Week 6: strrchr, strcpy, strcspn */
    CHECK(strrchr("/a/b/c.txt", '/') != NULL && strcmp(strrchr("/a/b/c.txt", '/'), "/c.txt") == 0);
    CHECK(strrchr("abc", 'z') == NULL);
    CHECK(*strrchr("abc", '\0') == '\0');
    char cp[8];
    CHECK(strcpy(cp, "hey") == cp && strcmp(cp, "hey") == 0);
    CHECK(strcspn("edit file", " ") == 4 && strcspn("ls", " ") == 2 && strcspn("", "x") == 0);

    printf("string: %d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
