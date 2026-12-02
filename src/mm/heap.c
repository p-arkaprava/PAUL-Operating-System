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
 * kfree(p):   the header sits right before p; mark the block free and
 *             MERGE it with free neighbours (Day 27), so freed space can
 *             serve big requests again.
 *
 * Day 27 debugging aids (cheap insurance, like Linux's SLUB debug):
 *   - magic numbers in every header: kfree spots bad pointers and
 *     double frees
 *   - free memory is POISONED with 0xDE bytes; kmalloc checks the poison
 *     is intact, so a write through a dangling pointer (use after free)
 *     is reported at the next allocation of that memory
 *   - heap_check() walks every block and verifies all the links
 */
#include <stddef.h>
#include <stdint.h>
#include "heap.h"
#include "panic.h"
#include "string.h"

#define MAGIC_USED 0xA110CA7Eu      /* "allocate" */
#define MAGIC_FREE 0xF4EEB10Cu      /* "free block" */
#define POISON     0xDE             /* every byte of free memory        */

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

static void poison(struct block *b)
{
    memset(payload(b), POISON, b->size);
}

static void check_poison(struct block *b)
{
    const uint8_t *p = payload(b);
    for (uint32_t i = 0; i < b->size; i++)
        if (p[i] != POISON)
            panic("heap: free block %p modified at +%u (%#x): "
                  "use after free?", payload(b), (unsigned)i, p[i]);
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
        memset((void *)heap_end, POISON, got);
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
        poison(b);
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
    check_poison(b);                              /* 4. still untouched? */
    b->magic = MAGIC_USED;
    return payload(b);
}

/* Join b with the block after it (both must be free). The next block's
 * header becomes part of b's payload. */
static void merge_with_next(struct block *b)
{
    struct block *n = b->next;
    b->size += (uint32_t)(HDR + n->size);
    b->next  = n->next;
    if (n->next)
        n->next->prev = b;
    else
        last = b;
    n->magic = 0;              /* a stale pointer to n must not look valid */
}

void kfree(void *p)
{
    if (!p)
        return;
    struct block *b = header(p);
    if (b->magic == MAGIC_FREE)
        panic("kfree(%p): double free", p);
    if (b->magic != MAGIC_USED)
        panic("kfree(%p): not a heap pointer, or its header was "
              "overwritten (magic %#x)", p, (unsigned)b->magic);

    b->magic = MAGIC_FREE;
    /* Coalesce: without this, 64 freed 64-byte blocks stay 64 separate
     * holes and a 4000-byte request can use none of them. */
    if (b->next && b->next->magic == MAGIC_FREE)
        merge_with_next(b);
    if (b->prev && b->prev->magic == MAGIC_FREE) {
        b = b->prev;
        merge_with_next(b);
    }
    poison(b);
}

void *kcalloc(size_t count, size_t size)
{
    if (size && count > (size_t)-1 / size)
        return 0;                  /* count * size would overflow */
    void *p = kmalloc(count * size);
    if (p)
        memset(p, 0, count * size);
    return p;
}

void *krealloc(void *p, size_t n)
{
    if (!p)
        return kmalloc(n);
    if (n == 0) {
        kfree(p);
        return 0;
    }
    struct block *b = header(p);
    if (b->magic != MAGIC_USED)
        panic("krealloc(%p): not an allocated block", p);
    size_t size = round_up(n);

    /* Grow in place if the next block is free and big enough together. */
    if (size > b->size && b->next && b->next->magic == MAGIC_FREE &&
        b->size + HDR + b->next->size >= size) {
        check_poison(b->next);
        merge_with_next(b);
    }
    if (size <= b->size) {         /* shrink, or the in-place growth worked */
        struct block *old_next = b->next;
        split(b, size);
        if (b->next != old_next) { /* a tail was cut off: free + merge it */
            struct block *t = b->next;
            if (t->next && t->next->magic == MAGIC_FREE)
                merge_with_next(t);
            poison(t);
        }
        return p;
    }

    void *q = kmalloc(n);          /* move: allocate, copy, free */
    if (!q)
        return 0;                  /* the old block stays valid */
    memcpy(q, p, b->size);
    kfree(p);
    return q;
}

/* Walk the heap and check every invariant. Returns the number of
 * problems found (0 = healthy). */
int heap_check(void)
{
    int bad = 0;
    struct block *prev = 0;
    uintptr_t expect = heap_start;

    for (struct block *b = first; b; prev = b, b = b->next) {
        if ((uintptr_t)b != expect)             bad++;  /* gap / overlap  */
        if (b->magic != MAGIC_USED && b->magic != MAGIC_FREE)
            return bad + 1;                             /* can't go on    */
        if (b->prev != prev)                    bad++;  /* broken link    */
        if (b->size % HEAP_ALIGN)               bad++;
        if (prev && prev->magic == MAGIC_FREE && b->magic == MAGIC_FREE)
            bad++;                                      /* not coalesced  */
        expect = (uintptr_t)payload(b) + b->size;
    }
    if (last != prev)                           bad++;
    if (expect != heap_end)                     bad++;
    return bad;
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
    kprintf("heap %p-%p: %u bytes, %u blocks (%u used, %u free), check: %s\n",
            (void *)heap_start, (void *)heap_end, (unsigned)st.heap_bytes,
            st.blocks, st.used_blocks, st.free_blocks,
            heap_check() == 0 ? "OK" : "CORRUPT");
    kprintf("  in use %u bytes, free %u bytes, largest free block %u\n",
            (unsigned)st.used_bytes, (unsigned)st.free_bytes,
            (unsigned)st.largest_free);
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
