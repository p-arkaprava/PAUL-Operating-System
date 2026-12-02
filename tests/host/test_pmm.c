/* tests/host/test_pmm.c - the frame allocator against fake memory maps.
 *
 * pmm.c is compiled with -DPAULOS_HOST_TEST, which leaves out the parts
 * that read real Multiboot data. panic() is replaced by our version below,
 * which jumps back into the test instead of halting, so we can check that
 * a double free IS detected. */
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include "pmm.h"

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

/* 1 if fn-like statement panics */
#define PANICS(stmt) (setjmp(on_panic) == 0 ? ((stmt), 0) : 1)

int main(void)
{
    /* A QEMU-like machine with 128 MiB:
     *   0x00000000 - 0x0009FBFF  available (639 KiB)
     *   0x0009FC00 - 0x0009FFFF  reserved  (EBDA)
     *   0x000F0000 - 0x000FFFFF  reserved  (BIOS ROM)
     *   0x00100000 - 0x07FDFFFF  available
     *   0xFFFC0000 - 0xFFFFFFFF  reserved                              */
    pmm_reset();
    CHECK(pmm_total_frames() == 0 && pmm_alloc() == 0);   /* no RAM yet */

    pmm_add_region(0x0, 0x9FC00);
    CHECK(pmm_total_frames() == 159);        /* 639 KiB -> 159 whole frames */
    pmm_add_region(0x100000, 0x7EE0000);
    uint32_t ram = pmm_total_frames();
    CHECK(ram == 159 + 0x7EE0);              /* + 32480 frames              */

    /* adding the same RAM twice must not count it twice */
    pmm_add_region(0x100000, 0x1000);
    CHECK(pmm_total_frames() == ram);

    /* reserve the first MiB and a "kernel" at 1 MiB of 0x25000 bytes */
    pmm_reserve_region(0, 0x100000);
    pmm_reserve_region(0x100000, 0x25000);
    CHECK(pmm_free_frames() == ram - 159 - 0x25);
    CHECK(!pmm_is_free(0) && !pmm_is_free(0x9E000));
    CHECK(!pmm_is_free(0x124000) && pmm_is_free(0x125000));

    /* first fit: the first frame after the kernel */
    uint32_t a = pmm_alloc(), b = pmm_alloc(), c = pmm_alloc();
    CHECK(a == 0x125000 && b == 0x126000 && c == 0x127000);
    CHECK(pmm_used_frames() == 159 + 0x25 + 3);
    pmm_free(b);
    CHECK(pmm_is_free(b) && pmm_alloc() == b);   /* the hole is reused */

    /* partial frames: RAM rounds inward, reservations round outward */
    pmm_reset();
    pmm_add_region(0x1800, 0x3000);          /* 0x1800-0x47FF: only 0x2000, 0x3000 */
    CHECK(pmm_total_frames() == 2);
    CHECK(!pmm_is_free(0x1000) && pmm_is_free(0x2000) && pmm_is_free(0x3000));
    CHECK(!pmm_is_free(0x4000));
    pmm_reserve_region(0x3FFF, 2);           /* 2 bytes across a boundary */
    CHECK(!pmm_is_free(0x3000) && pmm_free_frames() == 1);

    /* RAM beyond 4 GiB is ignored, not wrapped around */
    pmm_reset();
    pmm_add_region(0xFFFFE000ull, 0x10000ull);
    CHECK(pmm_total_frames() == 2);
    pmm_add_region(0x100000000ull, 0x100000ull);
    CHECK(pmm_total_frames() == 2);

    /* errors are caught */
    pmm_reset();
    pmm_add_region(0x100000, 0x10000);
    uint32_t f = pmm_alloc();
    pmm_free(f);
    CHECK(PANICS(pmm_free(f)) == 1);         /* double free  */
    CHECK(PANICS(pmm_free(f + 8)) == 1);     /* misaligned   */
    CHECK(panics == 2);

    /* exhaustion: 16 frames, then 0 */
    int got = 0;
    while (pmm_alloc() != 0)
        got++;
    CHECK(got == 16 && pmm_free_frames() == 0);

    /* contiguous runs (Day 23) */
    pmm_reset();
    pmm_add_region(0x100000, 0x20000);       /* 32 frames: 0x100000-0x11F000 */
    uint32_t x[8];
    for (int i = 0; i < 8; i++)
        x[i] = pmm_alloc();                  /* 0x100000 .. 0x107000         */
    pmm_free(x[1]);                          /* holes of 1, 2 and 3 frames   */
    pmm_free(x[3]); pmm_free(x[4]);
    pmm_free(x[6]); pmm_free(x[7]);          /* x[6], x[7] + rest: big run   */
    CHECK(pmm_alloc_contig(1) == x[1]);      /* first fit: the 1-hole        */
    CHECK(pmm_alloc_contig(2) == x[3]);      /* exactly fits the 2-hole      */
    uint32_t big = pmm_alloc_contig(5);
    CHECK(big == x[6]);                      /* 6,7 then 8,9,10              */
    CHECK(!pmm_is_free(big) && !pmm_is_free(big + 4 * 4096));
    CHECK(pmm_is_free(big + 5 * 4096));
    CHECK(pmm_alloc_contig(100) == 0);       /* bigger than all RAM          */
    CHECK(pmm_alloc_contig(0) == 0);
    uint32_t before = pmm_free_frames();
    pmm_free_contig(big, 5);
    CHECK(pmm_free_frames() == before + 5 && pmm_is_free(big));

    /* the speed-up hint must not change first-fit results */
    pmm_reset();
    pmm_add_region(0x200000, 0x100000);      /* 256 frames */
    for (int i = 0; i < 100; i++)
        pmm_alloc();                         /* hint moves up */
    pmm_free(0x200000 + 5 * 4096);           /* a hole far below the hint */
    CHECK(pmm_alloc() == 0x200000 + 5 * 4096);
    CHECK(pmm_alloc() == 0x200000 + 100 * 4096);

    printf("pmm: %d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
