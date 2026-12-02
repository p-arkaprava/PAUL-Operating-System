/* src/mm/kheap.c - connect the heap core to the page allocator.
 *
 * The kernel heap lives at virtual 0xC0000000. Nothing is mapped there at
 * first; each time the heap needs to grow, we map just enough fresh,
 * zeroed pages right at its end. Physical frames come from the pmm and
 * can be ANYWHERE in RAM - the heap still looks contiguous, because only
 * its virtual addresses have to be consecutive. That is the whole point
 * of paging.
 */
#include <stddef.h>
#include <stdint.h>
#include "console.h"
#include "heap.h"
#include "paging.h"
#include "vmm.h"

static size_t kheap_grow(uintptr_t at, size_t bytes)
{
    uint32_t first = PAGE_ALIGN_UP(at);           /* pages already mapped */
    uint32_t end   = PAGE_ALIGN_UP(at + bytes);   /* end at a page edge   */
    if (end > first && vmm_alloc(first, (end - first) / PAGE_SIZE,
                                 PG_WRITE) != VMM_OK)
        return 0;
    return end - at;     /* everything up to the page edge is usable now */
}

void kheap_init(void)
{
    heap_init(KHEAP_START, KHEAP_MAX, kheap_grow);
    klog(LOG_OK, "kernel heap at %#x (max %u MiB), grows on demand",
         (unsigned)KHEAP_START, (unsigned)((KHEAP_MAX - KHEAP_START) >> 20));
}
