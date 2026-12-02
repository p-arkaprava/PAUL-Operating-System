/* src/include/vmm.h - virtual memory manager: map pages to frames.
 *
 *   pmm  answers "which PHYSICAL frames are free?"
 *   vmm  answers "which VIRTUAL page shows which frame, with which rights?"
 */
#ifndef PAULOS_VMM_H
#define PAULOS_VMM_H

#include <stdint.h>
#include "paging.h"

#define VMM_OK      0
#define VMM_EEXIST -1     /* the page is already mapped                   */
#define VMM_ENOMEM -2     /* no free frame for a new page table / page    */
#define VMM_EINVAL -3     /* misaligned, or inside the recursive window   */

int      vmm_map(uint32_t virt, uint32_t phys, uint32_t flags);
uint32_t vmm_unmap(uint32_t virt);            /* returns the frame, or 0 */
int      vmm_translate(uint32_t virt, uint32_t *phys);   /* 0 if mapped  */
uint32_t vmm_flags(uint32_t virt);            /* PTE flags, 0 if unmapped */
int      vmm_set_flags(uint32_t virt, uint32_t set, uint32_t clear);

/* Back PAGES pages starting at VIRT with fresh, ZEROED frames. */
int      vmm_alloc(uint32_t virt, uint32_t pages, uint32_t flags);
void     vmm_free(uint32_t virt, uint32_t pages);  /* unmap + free frames */

/* Kernel code and constants read-only; page 0 unmapped (NULL guard). */
void     vmm_protect_kernel(void);

#endif
