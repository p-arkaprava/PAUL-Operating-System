/* src/mm/vmm.c - create and change mappings through the recursive window.
 *
 * Every function here edits page tables with ordinary C pointers:
 *   pd_view()[i]        = directory entry i         (at 0xFFFFF000)
 *   pt_view(i)[j]       = entry j of page table i   (at 0xFFC00000 + i*4K)
 * That works for ANY table, wherever pmm_alloc() put it in physical RAM,
 * because the directory's last entry points at the directory itself.
 *
 * The TLB rule: the CPU caches translations. After changing or removing
 * a PRESENT entry, the old translation may still be cached, so we must
 * INVLPG that page. (Making a not-present entry present needs no flush
 * on x86 - not-present entries are never cached - but flushing anyway is
 * cheap and keeps the code obviously correct.)
 */
#include <stdint.h>
#include "paging.h"
#include "pmm.h"
#include "string.h"
#include "vmm.h"

static uint32_t *pte_ptr(uint32_t virt)      /* 0 if no page table */
{
    if (!(pd_view()[PD_INDEX(virt)] & PG_PRESENT))
        return 0;
    return &pt_view(PD_INDEX(virt))[PT_INDEX(virt)];
}

int vmm_map(uint32_t virt, uint32_t phys, uint32_t flags)
{
    if ((virt | phys) & 0xFFF || PD_INDEX(virt) == RECURSIVE_SLOT)
        return VMM_EINVAL;

    uint32_t *pd  = pd_view();
    uint32_t  pdi = PD_INDEX(virt);

    if (!(pd[pdi] & PG_PRESENT)) {
        /* No page table covers this 4 MiB yet: make one. */
        uint32_t table = pmm_alloc();
        if (!table)
            return VMM_ENOMEM;
        /* The PDE is permissive (W, and U if asked); the PTEs decide.
         * The CPU applies the STRICTER of the two levels. */
        pd[pdi] = table | PG_PRESENT | PG_WRITE | (flags & PG_USER);
        uint32_t *pt = pt_view(pdi);
        invlpg((uint32_t)(uintptr_t)pt);   /* the window page is new      */
        memset(pt, 0, PAGE_SIZE);          /* old frame contents = garbage */
    } else if ((flags & PG_USER) && !(pd[pdi] & PG_USER)) {
        pd[pdi] |= PG_USER;
    }

    uint32_t *pte = &pt_view(pdi)[PT_INDEX(virt)];
    if (*pte & PG_PRESENT)
        return VMM_EEXIST;
    *pte = phys | (flags & 0xFFF) | PG_PRESENT;
    invlpg(virt);
    return VMM_OK;
}

uint32_t vmm_unmap(uint32_t virt)
{
    uint32_t *pte = pte_ptr(virt);
    if (!pte || !(*pte & PG_PRESENT))
        return 0;
    uint32_t phys = *pte & PAGE_MASK;
    *pte = 0;
    invlpg(virt);           /* REQUIRED: the old translation may be cached */
    return phys;
}

int vmm_translate(uint32_t virt, uint32_t *phys)
{
    uint32_t *pte = pte_ptr(virt);
    if (!pte || !(*pte & PG_PRESENT))
        return -1;
    *phys = (*pte & PAGE_MASK) | PAGE_OFFSET(virt);
    return 0;
}

uint32_t vmm_flags(uint32_t virt)
{
    uint32_t *pte = pte_ptr(virt);
    return (pte && (*pte & PG_PRESENT)) ? (*pte & 0xFFF) : 0;
}

int vmm_set_flags(uint32_t virt, uint32_t set, uint32_t clear)
{
    uint32_t *pte = pte_ptr(virt);
    if (!pte || !(*pte & PG_PRESENT))
        return -1;
    *pte = (*pte | (set & 0xFFF)) & ~(clear & 0xFFE);  /* never clear P */
    invlpg(virt);
    return 0;
}

int vmm_alloc(uint32_t virt, uint32_t pages, uint32_t flags)
{
    for (uint32_t i = 0; i < pages; i++) {
        uint32_t va = virt + i * PAGE_SIZE;
        uint32_t frame = pmm_alloc();
        int err = frame ? vmm_map(va, frame, flags | PG_WRITE) : VMM_ENOMEM;
        if (err != VMM_OK) {
            if (frame)
                pmm_free(frame);
            vmm_free(virt, i);          /* undo the pages already done */
            return err;
        }
        /* Never give out a frame with someone else's old data in it. */
        memset((void *)(uintptr_t)va, 0, PAGE_SIZE);
        if (!(flags & PG_WRITE))
            vmm_set_flags(va, 0, PG_WRITE);   /* read-only after zeroing */
    }
    return VMM_OK;
}

void vmm_free(uint32_t virt, uint32_t pages)
{
    for (uint32_t i = 0; i < pages; i++) {
        uint32_t frame = vmm_unmap(virt + i * PAGE_SIZE);
        if (frame)
            pmm_free(frame);
    }
}

extern char kernel_start[], kernel_ro_end[];

void vmm_protect_kernel(void)
{
    /* .text and .rodata: nobody should ever write there. With CR0.WP
     * set, a stray write (a bad pointer, a buffer overflow) now faults
     * at the guilty instruction instead of silently corrupting code. */
    for (uint32_t va = (uint32_t)(uintptr_t)kernel_start;
         va < (uint32_t)(uintptr_t)kernel_ro_end; va += PAGE_SIZE)
        vmm_set_flags(va, 0, PG_WRITE);

    /* Page 0 (addresses 0x000-0xFFF): unmapped, so *NULL faults.
     * Frame 0 is reserved in the pmm anyway; nothing to free. */
    vmm_unmap(0);
}
