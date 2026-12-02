/* tests/host/test_paging.c - address splitting and the recursive window.
 *
 * Also a SOFTWARE page walk: we build a directory and tables in ordinary
 * arrays ("fake physical memory") and translate addresses the way the
 * MMU does, to check our understanding of the format. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "paging.h"

static int passed, failed;
#define CHECK(cond)                                                       \
    do {                                                                  \
        if (cond) passed++;                                               \
        else { failed++; printf("FAIL line %d: %s\n", __LINE__, #cond); } \
    } while (0)

/* 64 frames of fake RAM; "physical address" = offset into it. */
static uint32_t ram[64][1024] __attribute__((aligned(4096)));
#define PHYS(frame) ((uint32_t)(frame) * PAGE_SIZE)
static uint32_t *frame_ptr(uint32_t phys) { return ram[phys / PAGE_SIZE]; }

/* What the MMU does on every access (no TLB, no huge pages). */
static int walk(uint32_t cr3, uint32_t virt, uint32_t *phys, uint32_t *flags)
{
    uint32_t pde = frame_ptr(cr3)[PD_INDEX(virt)];
    if (!(pde & PG_PRESENT))
        return -1;
    uint32_t pte = frame_ptr(pde & PAGE_MASK)[PT_INDEX(virt)];
    if (!(pte & PG_PRESENT))
        return -1;
    *phys  = (pte & PAGE_MASK) | PAGE_OFFSET(virt);
    *flags = pde & pte & (PG_WRITE | PG_USER);   /* both levels must allow */
    return 0;
}

int main(void)
{
    /* splitting an address */
    CHECK(PD_INDEX(0xC0101234u) == 0x300);
    CHECK(PT_INDEX(0xC0101234u) == 0x101);
    CHECK(PAGE_OFFSET(0xC0101234u) == 0x234);
    CHECK(PD_INDEX(0xFFFFFFFFu) == 1023 && PT_INDEX(0xFFFFFFFFu) == 1023);
    CHECK(PAGE_ALIGN_DOWN(0x12345) == 0x12000 && PAGE_ALIGN_UP(0x12345) == 0x13000);
    CHECK(PAGE_ALIGN_UP(0x12000) == 0x12000);

    /* the recursive window */
    CHECK((uint32_t)(uintptr_t)pd_view() == 0xFFFFF000u);
    CHECK((uint32_t)(uintptr_t)pt_view(0) == 0xFFC00000u);
    CHECK((uint32_t)(uintptr_t)pt_view(1023) == PAGE_DIR_VADDR);  /* the PD */
    CHECK(pte_vaddr(0x00000000u) == 0xFFC00000u);
    CHECK(pte_vaddr(0x000B8000u) == 0xFFC00000u + 0xB8 * 4);
    CHECK(pte_vaddr(0xD0000000u) == 0xFFC00000u + 0x340 * 4096);
    /* the window maps itself: the PTE of a PTE address is a PDE address */
    CHECK(pte_vaddr(0xFFC00000u + 5 * 4096) == 0xFFFFF000u + 5 * 4);

    /* A tiny address space in fake RAM:
     *   frame 0: page directory, frame 1: page table for 0-4 MiB,
     *   frame 2: page table for 0xD0000000; data frames 10 and 11. */
    memset(ram, 0, sizeof ram);
    uint32_t cr3 = PHYS(0);
    ram[0][0]     = PHYS(1) | PG_PRESENT | PG_WRITE;
    ram[0][0x340] = PHYS(2) | PG_PRESENT | PG_WRITE;
    ram[0][1023]  = PHYS(0) | PG_PRESENT | PG_WRITE;        /* recursive */
    ram[1][0xB8]  = 0xB8000 | PG_PRESENT | PG_WRITE;        /* identity  */
    ram[2][0]     = PHYS(10) | PG_PRESENT | PG_WRITE;
    ram[2][1]     = PHYS(11) | PG_PRESENT;                  /* read-only */
    ram[2][2]     = PHYS(10) | PG_PRESENT;                  /* alias of 0 */

    uint32_t phys, flags;
    CHECK(walk(cr3, 0x000B8123, &phys, &flags) == 0 && phys == 0xB8123);
    CHECK(walk(cr3, 0xD0000010, &phys, &flags) == 0 && phys == PHYS(10) + 0x10);
    CHECK(flags & PG_WRITE);
    CHECK(walk(cr3, 0xD0001FFF, &phys, &flags) == 0 && phys == PHYS(11) + 0xFFF);
    CHECK(!(flags & PG_WRITE));
    CHECK(walk(cr3, 0xD0002000, &phys, &flags) == 0 && phys == PHYS(10));
    CHECK(walk(cr3, 0xD0003000, &phys, &flags) == -1);      /* no PTE    */
    CHECK(walk(cr3, 0xA0000000, &phys, &flags) == -1);      /* no PDE    */
    CHECK(walk(cr3, 0x00000000, &phys, &flags) == -1);      /* page 0    */

    /* through the recursive slot, the walk reaches the tables themselves */
    CHECK(walk(cr3, 0xFFFFF000, &phys, &flags) == 0 && phys == PHYS(0));
    CHECK(walk(cr3, (uint32_t)(uintptr_t)pt_view(0x340), &phys, &flags) == 0 &&
          phys == PHYS(2));
    CHECK(walk(cr3, pte_vaddr(0xD0001000), &phys, &flags) == 0 &&
          phys == PHYS(2) + 1 * 4);                         /* the PTE itself */

    printf("paging: %d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
