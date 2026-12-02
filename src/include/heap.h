/* src/include/heap.h - the kernel heap: kmalloc / kfree.
 *
 * pmm gives out whole 4 KiB frames; vmm maps whole pages. But kernel code
 * mostly wants SMALL objects of any size: a 24-byte struct, a 100-byte
 * string. The heap carves pages into blocks of exactly the requested size.
 *
 * The allocator core (heap.c) knows nothing about paging: when it runs
 * out of space it asks a GROW callback for more bytes at the end of the
 * heap. In the kernel, that callback maps fresh pages (kheap.c); in the
 * host tests, it hands out part of a plain array.
 */
#ifndef PAULOS_HEAP_H
#define PAULOS_HEAP_H

#include <stddef.h>
#include <stdint.h>

#define HEAP_ALIGN 16          /* every pointer kmalloc returns is 16-aligned */

/* Make [at, at + bytes) usable. Return how many bytes were really added
 * (may be more, e.g. rounded up to whole pages), or 0 on failure. */
typedef size_t (*heap_grow_fn)(uintptr_t at, size_t bytes);

void   heap_init(uintptr_t start, uintptr_t max, heap_grow_fn grow);

void  *kmalloc(size_t size);   /* NULL if out of memory, or size == 0      */
void   kfree(void *ptr);       /* kfree(NULL) does nothing                 */
void  *kcalloc(size_t count, size_t size);   /* zeroed; NULL on overflow  */
void  *krealloc(void *ptr, size_t size);     /* like C's realloc          */
int    heap_check(void);       /* 0 = every block and link is consistent   */

struct heap_stats {
    size_t heap_bytes;         /* from heap start to current end           */
    size_t used_bytes;         /* payload bytes in allocated blocks        */
    size_t free_bytes;         /* payload bytes in free blocks             */
    size_t largest_free;       /* biggest single free block                */
    unsigned blocks, used_blocks, free_blocks;
};
void   heap_get_stats(struct heap_stats *st);
void   heap_dump(void);        /* every block, in address order            */

/* Kernel heap at 0xC0000000, up to 64 MiB, pages mapped on demand. */
#define KHEAP_START 0xC0000000u
#define KHEAP_MAX   0xC4000000u
void   kheap_init(void);

#endif
