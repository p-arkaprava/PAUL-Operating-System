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
    CHECK(heap_check() == 0);

    /* ---- Day 27: coalescing ------------------------------------------ */
    fresh_heap();
    void *p[64];
    for (int i = 0; i < 64; i++)
        p[i] = kmalloc(64);
    heap_get_stats(&st);
    size_t before = st.heap_bytes;
    for (int i = 0; i < 64; i += 2)              /* free every other one   */
        kfree(p[i]);
    heap_get_stats(&st);
    CHECK(st.free_blocks == 32 + 1);             /* holes can't merge yet  */
    for (int i = 1; i < 64; i += 2)
        kfree(p[i]);                             /* now they all can       */
    heap_get_stats(&st);
    CHECK(st.blocks == 1 && st.free_blocks == 1);/* one big free block     */
    CHECK(heap_check() == 0);
    void *bigger = kmalloc(4000);
    heap_get_stats(&st);
    CHECK(bigger == p[0] && st.heap_bytes == before);   /* reused, no growth */
    kfree(bigger);

    /* merge with the PREVIOUS block too */
    a = kmalloc(32); b = kmalloc(32); c = kmalloc(32);
    kfree(a); kfree(b);                          /* b merges into a        */
    heap_get_stats(&st);
    CHECK(st.blocks == 3 && heap_check() == 0);  /* [a+b free][c][rest]    */
    kfree(c);
    heap_get_stats(&st);
    CHECK(st.blocks == 1);

    /* ---- kcalloc / krealloc ------------------------------------------ */
    fresh_heap();
    int *z = kcalloc(100, sizeof(int));
    int allzero = 1;
    for (int i = 0; i < 100; i++)
        if (z[i]) allzero = 0;
    CHECK(z && allzero);
    CHECK(kcalloc((size_t)-1 / 2, 4) == NULL);   /* overflow detected      */

    char *r = kmalloc(16);
    strcpy(r, "paul os");
    char *r2 = krealloc(r, 200);                 /* next block is free:    */
    CHECK(r2 == r && strcmp(r2, "paul os") == 0);/* grows in place         */
    char *blocker = kmalloc(16);                 /* right after r2         */
    char *r3 = krealloc(r2, 1000);               /* can't grow: moves      */
    CHECK(r3 != r2 && strcmp(r3, "paul os") == 0);
    char *r4 = krealloc(r3, 20);                 /* shrink: stays put      */
    CHECK(r4 == r3 && strcmp(r4, "paul os") == 0);
    CHECK(heap_check() == 0);
    CHECK(krealloc(r4, 0) == NULL);              /* = kfree                */
    char *r5 = krealloc(NULL, 10);               /* = kmalloc              */
    CHECK(r5 != NULL);
    kfree(r5); kfree(blocker); kfree(z);
    CHECK(heap_check() == 0);

    /* ---- use after free is detected ----------------------------------- */
    fresh_heap();
    char *uaf = kmalloc(64);
    kmalloc(64);                                 /* keep it from merging   */
    kfree(uaf);
    uaf[10] = 'X';                               /* the bug                */
    panics = 0;
    CHECK(PANICS(kmalloc(64)) == 1 && panics == 1);

    /* ---- stress: random kmalloc/kfree/krealloc against a shadow -------- */
    fresh_heap();
    enum { SLOTS = 200 };
    static char   *ptr[SLOTS];
    static size_t  len[SLOTS];
    memset(ptr, 0, sizeof ptr);
    srand(12345);
    int corrupt = 0, check_errors = 0, ooms = 0;
    for (int step = 0; step < 20000; step++) {
        int i = rand() % SLOTS;
        int op = rand() % 3;
        if (ptr[i]) {                            /* verify its pattern     */
            for (size_t k = 0; k < len[i]; k++)
                if ((uint8_t)ptr[i][k] != (uint8_t)(i + k)) { corrupt++; break; }
        }
        if (op == 0 && ptr[i]) {
            kfree(ptr[i]);
            ptr[i] = NULL;
        } else if (op == 1 && ptr[i]) {
            size_t n = 1 + rand() % 3000;
            char *q = krealloc(ptr[i], n);
            if (!q) { ooms++; continue; }
            size_t keep = n < len[i] ? n : len[i];
            for (size_t k = 0; k < keep; k++)
                if ((uint8_t)q[k] != (uint8_t)(i + k)) { corrupt++; break; }
            ptr[i] = q; len[i] = n;
            for (size_t k = 0; k < n; k++) q[k] = (char)(i + k);
        } else if (!ptr[i]) {
            size_t n = 1 + rand() % (rand() % 4 ? 200 : 5000);
            char *q = kmalloc(n);
            if (!q) { ooms++; continue; }
            if (!aligned(q) || !inside(q, n)) corrupt++;
            ptr[i] = q; len[i] = n;
            for (size_t k = 0; k < n; k++) q[k] = (char)(i + k);
        }
        if (step % 50 == 0 && heap_check() != 0)
            check_errors++;
    }
    CHECK(corrupt == 0);
    CHECK(check_errors == 0);
    CHECK(ooms == 0);
    for (int i = 0; i < SLOTS; i++)
        kfree(ptr[i]);
    heap_get_stats(&st);
    CHECK(st.blocks == 1 && st.used_blocks == 0 && heap_check() == 0);
    printf("  stress: 20000 random operations, heap grew to %zu KiB\n",
           st.heap_bytes / 1024);

    printf("heap: %d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
