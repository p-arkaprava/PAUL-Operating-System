/* src/mm/heap.c - a first-fit heap allocator with block headers.
 *
 * The heap is one contiguous range of virtual memory, cut into BLOCKS.
 * Every block starts with a small header, followed by the payload the
 * caller gets a pointer to:
 *
 *   heap start                                                  heap end
 *   | hdr | payload (used) | hdr | payload (free)  | hdr | payload (used) |
 *         ^ kmalloc returned this
 *
 * The headers form a doubly linked list in ADDRESS order, so we can walk
 * the whole heap, and find a block's neighbours.
 *
 * kmalloc(n): walk the list, take the FIRST free block that is big enough
 *             (first fit), SPLIT off the unused tail as a new free block.
 *             Nothing fits? Ask grow() for more memory at the end.
 * kfree(p):   the header sits right before p; mark the block free.
 */
#include <stddef.h>
#include <stdint.h>
#include "heap.h"
#include "panic.h"

#define MAGIC_USED 0xA110CA7Eu      /* "allocate" */
#define MAGIC_FREE 0xF4EEB10Cu      /* "free block" */

struct block {
    uint32_t      magic;            /* MAGIC_USED or MAGIC_FREE           */
    uint32_t      size;             /* payload bytes, multiple of 16      */
    struct block *prev;             /* neighbour below (0 = first block)  */
    struct block *next;             /* neighbour above (0 = last block)   */
};

/* 16 bytes on i386. Rounded up to HEAP_ALIGN so payloads stay aligned
 * (on a 64-bit host it is 24 -> 32). */
#define HDR (((sizeof(struct block)) + HEAP_ALIGN - 1) & ~(size_t)(HEAP_ALIGN - 1))
#define MIN_SPLIT HEAP_ALIGN        /* smallest payload worth splitting off */

static uintptr_t     heap_start, heap_end, heap_max;
static heap_grow_fn  grow;
static struct block *first, *last;

static inline void *payload(struct block *b) { return (char *)b + HDR; }
static inline struct block *header(void *p)  { return (struct block *)((char *)p - HDR); }

static size_t round_up(size_t n)
{
    return (n + HEAP_ALIGN - 1) & ~(size_t)(HEAP_ALIGN - 1);
}

void heap_init(uintptr_t start, uintptr_t max, heap_grow_fn fn)
{
    heap_start = heap_end = (start + HEAP_ALIGN - 1) & ~(uintptr_t)(HEAP_ALIGN - 1);
    heap_max   = max;
    grow       = fn;
    first = last = 0;
}

/* Cut b down to 'size' bytes; the rest becomes a new free block after it. */
static void split(struct block *b, size_t size)
{
    if (b->size < size + HDR + MIN_SPLIT)
        return;                          /* leftover too small: keep it */
    struct block *n = (struct block *)((char *)payload(b) + size);
    n->magic = MAGIC_FREE;
    n->size  = (uint32_t)(b->size - size - HDR);
    n->prev  = b;
    n->next  = b->next;
    if (b->next)
        b->next->prev = n;
    else
        last = n;
    b->next = n;
    b->size = (uint32_t)size;
}

/* Add at least 'need' bytes at the end of the heap. The new space joins
 * the last block if that one is free, else becomes a new free block. */
static struct block *extend(size_t need)
{
    if (heap_end + need > heap_max || heap_end + need < heap_end)
        return 0;
    size_t got = grow(heap_end, need);
    if (got < need)
        return 0;

    struct block *b;
    if (last && last->magic == MAGIC_FREE) {
        last->size += (uint32_t)got;     /* the free tail just got longer */
        b = last;
    } else {
        b = (struct block *)heap_end;
        b->magic = MAGIC_FREE;
        b->size  = (uint32_t)(got - HDR);
        b->prev  = last;
        b->next  = 0;
        if (last)
            last->next = b;
        else
            first = b;
        last = b;
    }
    heap_end += got;
    return b;
}

void *kmalloc(size_t n)
{
    if (n == 0 || n > heap_max - heap_start)
        return 0;
    size_t size = round_up(n);

    struct block *b;
    for (b = first; b; b = b->next)               /* 1. first fit */
        if (b->magic == MAGIC_FREE && b->size >= size)
            break;

    if (!b) {                                     /* 2. grow the heap */
        size_t need = size + HDR;
        if (last && last->magic == MAGIC_FREE)
            need -= last->size + HDR;             /* reuse the free tail */
        b = extend(need);
        if (!b)
            return 0;
    }

    split(b, size);                               /* 3. trim to size */
    b->magic = MAGIC_USED;
    return payload(b);
}

void kfree(void *p)
{
    if (!p)
        return;
    struct block *b = header(p);
    if (b->magic != MAGIC_USED)
        panic("kfree(%p): not an allocated block (magic %#x)", p,
              (unsigned)b->magic);
    b->magic = MAGIC_FREE;
}

void heap_get_stats(struct heap_stats *st)
{
    *st = (struct heap_stats){ 0 };
    st->heap_bytes = heap_end - heap_start;
    for (struct block *b = first; b; b = b->next) {
        st->blocks++;
        if (b->magic == MAGIC_USED) {
            st->used_blocks++;
            st->used_bytes += b->size;
        } else {
            st->free_blocks++;
            st->free_bytes += b->size;
            if (b->size > st->largest_free)
                st->largest_free = b->size;
        }
    }
}

#ifndef PAULOS_HOST_TEST
#include "console.h"

void heap_dump(void)
{
    struct heap_stats st;
    heap_get_stats(&st);
    kprintf("heap %p-%p: %u bytes, %u blocks (%u used, %u free)\n",
            (void *)heap_start, (void *)heap_end, (unsigned)st.heap_bytes,
            st.blocks, st.used_blocks, st.free_blocks);
    unsigned shown = 0;
    for (struct block *b = first; b; b = b->next) {
        if (++shown > 20) {
            kprintf("  ... (%u more)\n", st.blocks - 20);
            break;
        }
        kprintf("  %p  %-4s %7u bytes\n", payload(b),
                b->magic == MAGIC_USED ? "used" : "free", (unsigned)b->size);
    }
}
#endif
