/* src/include/paging.h - x86 32-bit paging (two-level, 4 KiB pages).
 *
 * A 32-bit VIRTUAL address is split into three parts:
 *
 *    31          22 21          12 11            0
 *   +--------------+--------------+---------------+
 *   |  PD index    |  PT index    |  offset       |
 *   |  (10 bits)   |  (10 bits)   |  (12 bits)    |
 *   +--------------+--------------+---------------+
 *
 *   CR3 -> page DIRECTORY (1024 entries) --PD index--> one PDE
 *       PDE -> page TABLE (1024 entries) --PT index--> one PTE
 *       PTE -> physical FRAME            + offset   -> the byte
 *
 * 1024 x 1024 x 4096 = 4 GiB. Every table is exactly one 4 KiB frame.
 */
#ifndef PAULOS_PAGING_H
#define PAULOS_PAGING_H

#include <stdint.h>

#define PAGE_SIZE   4096u
#define PAGE_MASK   0xFFFFF000u           /* keeps the frame address bits */

/* Bits of a PDE / PTE (Intel SDM Vol. 3, 4.3). */
#define PG_PRESENT  0x001   /* P:   the entry is valid                       */
#define PG_WRITE    0x002   /* R/W: writes allowed (else read-only)          */
#define PG_USER     0x004   /* U/S: ring 3 may access (else kernel only)     */
#define PG_PWT      0x008   /* write-through caching                         */
#define PG_PCD      0x010   /* cache disabled (memory-mapped devices)        */
#define PG_ACCESSED 0x020   /* set BY THE CPU when the page is used          */
#define PG_DIRTY    0x040   /* set BY THE CPU when the page is written (PTE) */
#define PG_HUGE     0x080   /* PS in a PDE: maps a 4 MiB page directly       */
#define PG_GLOBAL   0x100   /* keep in the TLB across CR3 reloads            */

#define PD_INDEX(v)    ((uint32_t)(v) >> 22)
#define PT_INDEX(v)    (((uint32_t)(v) >> 12) & 0x3FF)
#define PAGE_OFFSET(v) ((uint32_t)(v) & 0xFFF)

#define PAGE_ALIGN_DOWN(x) ((uint32_t)(x) & PAGE_MASK)
#define PAGE_ALIGN_UP(x)   (((uint32_t)(x) + PAGE_SIZE - 1) & PAGE_MASK)

/* ---- the recursive mapping ---------------------------------------------
 * The LAST directory entry (1023) points at the page directory itself.
 * Then, for the CPU's page walk, the directory also plays the role of a
 * page table, and every page table becomes visible as an ordinary page:
 *
 *   page table i      is at  0xFFC00000 + i * 4096
 *   the directory     is at  0xFFFFF000            (i = 1023: itself)
 *
 * So the kernel can read and change any PDE/PTE through normal pointers,
 * wherever in physical memory the tables live. The price: the top 4 MiB
 * of virtual memory are used up by this window. */
#define RECURSIVE_SLOT     1023u
#define PAGE_TABLES_VADDR  0xFFC00000u
#define PAGE_DIR_VADDR     0xFFFFF000u

static inline uint32_t *pd_view(void)
{
    return (uint32_t *)(uintptr_t)PAGE_DIR_VADDR;
}

static inline uint32_t *pt_view(uint32_t pd_index)
{
    return (uint32_t *)(uintptr_t)(PAGE_TABLES_VADDR + pd_index * PAGE_SIZE);
}

/* The address of the PTE that maps virtual address v (through the window). */
static inline uint32_t pte_vaddr(uint32_t v)
{
    return PAGE_TABLES_VADDR + PD_INDEX(v) * PAGE_SIZE + PT_INDEX(v) * 4;
}

/* ---- control registers and the TLB ------------------------------------- */
#define CR0_WP 0x00010000u    /* ring 0 must respect read-only pages too */
#define CR0_PG 0x80000000u    /* paging on                               */

#ifndef PAULOS_HOST_TEST
static inline uint32_t read_cr3(void)
{
    uint32_t v;
    __asm__ volatile ("mov %%cr3, %0" : "=r"(v));
    return v;
}

static inline void write_cr3(uint32_t v)
{
    __asm__ volatile ("mov %0, %%cr3" : : "r"(v) : "memory");
}

static inline void write_cr0(uint32_t v)
{
    __asm__ volatile ("mov %0, %%cr0" : : "r"(v) : "memory");
}

/* Drop ONE page's cached translation from the TLB. Needed after
 * changing or removing a PTE that may be cached. */
static inline void invlpg(uint32_t vaddr)
{
    __asm__ volatile ("invlpg (%0)" : : "r"(vaddr) : "memory");
}
#endif

#define IDENTITY_MAP_MB 16u     /* paging_init identity-maps 0..16 MiB */

void paging_init(void);
int  paging_enabled(void);
void paging_dump(void);         /* list the present directory entries */

#endif
