/* src/include/pmm.h - physical memory manager: which 4 KiB frames of RAM
 * are free?
 *
 * Physical memory is cut into FRAMES of 4 KiB (the same size as a page,
 * so one frame holds exactly one page). The PMM keeps one BIT per frame:
 *     0 = free, 1 = used (or reserved, or not RAM at all)
 * and hands out / takes back frames by their physical address.
 */
#ifndef PAULOS_PMM_H
#define PAULOS_PMM_H

#include <stdint.h>
#include "multiboot.h"

#define FRAME_SIZE   4096u
#define FRAME_SHIFT  12
#define PMM_MAX_FRAMES (1u << 20)          /* 2^20 frames x 4 KiB = 4 GiB */

/* Build the bitmap from the Multiboot memory map, then reserve what is
 * already in use: the first MiB, the kernel image, Multiboot data. */
void     pmm_init(const struct multiboot_info *mbi);

uint32_t pmm_alloc(void);                  /* one frame; 0 = out of memory */
void     pmm_free(uint32_t phys);          /* panics on a double free      */
uint32_t pmm_alloc_contig(uint32_t count); /* COUNT adjacent frames; 0=none */
void     pmm_free_contig(uint32_t phys, uint32_t count);

uint32_t pmm_free_frames(void);
uint32_t pmm_used_frames(void);            /* of the usable ones           */
uint32_t pmm_total_frames(void);           /* usable RAM, in frames        */
int      pmm_is_free(uint32_t phys);

void     pmm_print_stats(void);
void     pmm_print_map(void);              /* RAM as a picture             */

/* ---- building blocks (used by pmm_init, and by the host tests) -------- */
void     pmm_reset(void);                  /* everything "used", 0 usable  */
void     pmm_add_region(uint64_t base, uint64_t len);     /* mark RAM free */
void     pmm_reserve_region(uint64_t base, uint64_t len); /* mark used     */

#endif
