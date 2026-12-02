/* tests/host/test_heap.c - the heap allocator on Linux.
 *
 * The "grow" callback hands out pieces of a static array, in whole 4 KiB
 * pages like the kernel's version, so the heap behaves exactly as it does
 * inside Paul OS. panic() jumps back here so errors can be tested. */
#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "heap.h"

static int passed, failed;
#define CHECK(cond)                                                       \
    do {                                                                  \
        if (cond) passed++;                                               \
        else { failed++; printf("FAIL line %d: %s\n", __LINE__, #cond); } \
    } while (0)

static jmp_buf on_panic;
static int     panics;
void panic_at(const char *file, int line, const char *fmt, ...)
{
    (void)file; (void)line; (void)fmt;
    panics++;
    longjmp(on_panic, 1);
}
#define PANICS(stmt) (setjmp(on_panic) == 0 ? ((stmt), 0) : 1)

#define ARENA (1 << 20)
static uint8_t   arena[ARENA] __attribute__((aligned(4096)));
static uintptr_t mapped_end;          /* like the kernel: pages so far */
static int       grow_calls;

static size_t fake_grow(uintptr_t at, size_t bytes)
{
    grow_calls++;
    uintptr_t end = (at + bytes + 4095) & ~(uintptr_t)4095;
    if (end > (uintptr_t)arena + ARENA)
        return 0;
    mapped_end = end;
    return end - at;
}

static void fresh_heap(void)
{
    memset(arena, 0, sizeof arena);
    grow_calls = 0;
    heap_init((uintptr_t)arena, (uintptr_t)arena + ARENA, fake_grow);
}

static int aligned(void *p) { return ((uintptr_t)p % HEAP_ALIGN) == 0; }
static int inside(void *p, size_t n)
{
    return (uint8_t *)p >= arena && (uint8_t *)p + n <= arena + ARENA;
}

int main(void)
{
    struct heap_stats st;
    fresh_heap();

    /* basics */
    CHECK(kmalloc(0) == NULL);
    char *a = kmalloc(10), *b = kmalloc(100), *c = kmalloc(1);
    CHECK(a && b && c && aligned(a) && aligned(b) && aligned(c));
    CHECK(inside(a, 10) && inside(b, 100) && inside(c, 1));
    CHECK(b >= a + 16 && c >= b + 112);          /* no overlap, sizes rounded */
    CHECK(grow_calls == 1);                      /* one page was enough      */
    memset(a, 'A', 10); memset(b, 'B', 100); memset(c, 'C', 1);
    CHECK(a[9] == 'A' && b[0] == 'B' && b[99] == 'B' && c[0] == 'C');

    /* stats: 3 used + the free rest of the page */
    heap_get_stats(&st);
    CHECK(st.used_blocks == 3 && st.free_blocks == 1 && st.heap_bytes == 4096);
    CHECK(st.used_bytes == 16 + 112 + 16);

    /* free + same-size alloc reuses the hole (first fit) */
    kfree(b);
    CHECK(kmalloc(100) == b);
    kfree(b);
    char *small = kmalloc(32);                   /* fits in b's hole: split  */
    CHECK(small == b);
    char *small2 = kmalloc(32);
    CHECK(small2 > b && small2 < c);             /* the rest of the hole     */
    CHECK(c[0] == 'C' && a[0] == 'A');           /* neighbours untouched     */

    /* big allocation: the heap grows by whole pages */
    char *big = kmalloc(10000);
    CHECK(big && aligned(big) && inside(big, 10000));
    heap_get_stats(&st);
    CHECK(st.heap_bytes % 4096 == 0 && st.heap_bytes >= 10000);
    memset(big, 0x5A, 10000);
    CHECK(c[0] == 'C' && small2[0] != 0x5A);

    /* out of memory: NULL, and the heap still works afterwards */
    CHECK(kmalloc(ARENA) == NULL);
    CHECK(kmalloc((size_t)-1) == NULL);
    void *ok = kmalloc(64);
    CHECK(ok != NULL);

    /* bad frees are caught */
    kfree(NULL);                                 /* allowed, does nothing   */
    CHECK(PANICS(kfree(a + 4)) == 1);            /* not a block start       */
    kfree(a);
    CHECK(PANICS(kfree(a)) == 1);                /* double free             */
    CHECK(panics == 2);

    printf("heap: %d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
