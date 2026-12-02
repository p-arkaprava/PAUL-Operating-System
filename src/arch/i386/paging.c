/* src/arch/i386/paging.c - turn paging on.
 *
 * The moment CR0.PG is set, EVERY address the CPU uses - the next
 * instruction, the stack, the VGA buffer, our own variables - goes
 * through the page tables. So before flipping the bit, the tables must
 * already map everything the kernel is using, at the SAME address it is
 * using now. Mapping virtual X to physical X is called IDENTITY MAPPING.
 *
 * We identity-map the first 16 MiB: the BIOS area and VGA memory
 * (0xB8000), the kernel at 1 MiB, its stack and bitmap, and the Multiboot
 * data. These boot page tables are static arrays in .bss: while paging is
 * off, an array's address IS its physical address, which is exactly what
 * a PDE needs.
 */
#include <stdint.h>
#include "console.h"
#include "cpu.h"
#include "paging.h"
#include "panic.h"

#define BOOT_TABLES (IDENTITY_MAP_MB / 4)        /* one table maps 4 MiB */

static uint32_t page_directory[1024] __attribute__((aligned(PAGE_SIZE)));
static uint32_t boot_tables[BOOT_TABLES][1024] __attribute__((aligned(PAGE_SIZE)));

extern char kernel_end[];

void paging_init(void)
{
    if ((uintptr_t)kernel_end > IDENTITY_MAP_MB * 1024u * 1024u)
        panic("kernel ends at %p, beyond the %u MiB identity map",
              (void *)kernel_end, IDENTITY_MAP_MB);

    /* 1. Page tables: entry i of table t maps page (t*1024 + i). */
    for (uint32_t t = 0; t < BOOT_TABLES; t++) {
        for (uint32_t i = 0; i < 1024; i++) {
            uint32_t phys = (t * 1024 + i) * PAGE_SIZE;
            boot_tables[t][i] = phys | PG_PRESENT | PG_WRITE;
        }
        /* 2. Directory entry t -> table t. */
        page_directory[t] = (uint32_t)(uintptr_t)boot_tables[t]
                            | PG_PRESENT | PG_WRITE;
    }
    /* Entries BOOT_TABLES..1022 stay 0: not present. Touching those
     * 4 MiB areas is a page fault, which is what we want. */

    /* 3. The recursive slot: the directory maps itself. */
    page_directory[RECURSIVE_SLOT] = (uint32_t)(uintptr_t)page_directory
                                     | PG_PRESENT | PG_WRITE;

    /* 4. CR3 <- physical address of the directory. */
    write_cr3((uint32_t)(uintptr_t)page_directory);

    /* 5. The switch. WP makes the kernel obey read-only pages as well
     * (without it, ring 0 may write anywhere: no protection for us). */
    write_cr0(read_cr0() | CR0_PG | CR0_WP);

    /* We are still alive: the instruction after the MOV to CR0 was
     * fetched through the identity map. */
}

int paging_enabled(void)
{
    return (read_cr0() & CR0_PG) != 0;
}

/* Walk the live directory (through the recursive window) and print
 * runs of present entries. */
void paging_dump(void)
{
    const uint32_t *pd = pd_view();
    kprintf("CR3=%#010x  page directory at virtual %#010x\n",
            (unsigned)read_cr3(), (unsigned)PAGE_DIR_VADDR);
    kprintf(" PDE   virtual range            -> table/frame  flags\n");
    for (uint32_t i = 0; i < 1024; i++) {
        uint32_t e = pd[i];
        if (!(e & PG_PRESENT))
            continue;
        uint32_t used = 0;
        if (i != RECURSIVE_SLOT) {
            const uint32_t *pt = pt_view(i);
            for (uint32_t j = 0; j < 1024; j++)
                used += pt[j] & PG_PRESENT;
        }
        kprintf(" %4u  %#010x-%#010x  -> %#010x  %c%c%c  %s\n", (unsigned)i,
                (unsigned)(i << 22), (unsigned)((i << 22) + 0x3FFFFF),
                (unsigned)(e & PAGE_MASK),
                (e & PG_WRITE) ? 'W' : 'r', (e & PG_USER) ? 'U' : 'k',
                (e & PG_ACCESSED) ? 'A' : '-',
                i == RECURSIVE_SLOT ? "(recursive: the page tables)" : "");
        if (i != RECURSIVE_SLOT)
            kprintf("        %u of 1024 pages present\n", (unsigned)used);
    }
}
