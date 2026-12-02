/* src/mm/pmm.c - bitmap physical frame allocator.
 *
 * The bitmap: bit i describes frame i, i.e. physical bytes
 * [i * 4096, i * 4096 + 4095]. 32 bits per uint32_t word:
 *
 *     frame 37  ->  word 37 / 32 = 1,  bit 37 % 32 = 5
 *
 * Size for the whole 32-bit address space: 2^20 frames / 8 = 128 KiB.
 * We simply reserve that much in .bss. (A bigger system would size the
 * bitmap from the memory map and place it in free RAM - see the guide's
 * stretch goals.)
 *
 * Rule for every region we are told about:
 *   RAM regions    -> shrink INWARD to whole frames (a partial frame is
 *                     not safe to hand out)
 *   reserved areas -> grow OUTWARD to whole frames (never hand out a
 *                     frame that holds even one reserved byte)
 */
#include <stdint.h>
#include "pmm.h"
#include "panic.h"
#ifndef PAULOS_HOST_TEST
#include "console.h"
#endif

#define WORDS (PMM_MAX_FRAMES / 32)

static uint32_t bitmap[WORDS];
static uint32_t total_frames;      /* usable RAM frames                 */
static uint32_t free_frames;

/* Day 23 speed-ups. Both keep the result IDENTICAL to a full first-fit
 * scan; they only skip words that cannot contain a free frame:
 *   first_free_word - no free frame exists in any word below this one
 *   end_word        - no RAM was ever added at or above this word      */
static uint32_t first_free_word;
static uint32_t end_word;

static inline void set_used(uint32_t f) { bitmap[f / 32] |=  (1u << (f % 32)); }
static inline void set_free(uint32_t f) { bitmap[f / 32] &= ~(1u << (f % 32)); }
static inline int  is_used(uint32_t f)  { return (bitmap[f / 32] >> (f % 32)) & 1; }

void pmm_reset(void)
{
    for (uint32_t i = 0; i < WORDS; i++)
        bitmap[i] = 0xFFFFFFFFu;     /* "used" until proven to be RAM */
    total_frames = free_frames = 0;
    first_free_word = end_word = 0;
}

void pmm_add_region(uint64_t base, uint64_t len)
{
    uint64_t start = (base + FRAME_SIZE - 1) / FRAME_SIZE;    /* round up   */
    uint64_t end   = (base + len) / FRAME_SIZE;               /* round down */
    if (end > PMM_MAX_FRAMES)
        end = PMM_MAX_FRAMES;        /* RAM above 4 GiB: we can't reach it */
    if (start >= end)
        return;
    for (uint64_t f = start; f < end; f++)
        if (is_used((uint32_t)f)) {
            set_free((uint32_t)f);
            total_frames++;
            free_frames++;
        }
    if ((uint32_t)(start / 32) < first_free_word)
        first_free_word = (uint32_t)(start / 32);
    if ((uint32_t)((end + 31) / 32) > end_word)
        end_word = (uint32_t)((end + 31) / 32);
}

void pmm_reserve_region(uint64_t base, uint64_t len)
{
    uint64_t start = base / FRAME_SIZE;                        /* round down */
    uint64_t end   = (base + len + FRAME_SIZE - 1) / FRAME_SIZE; /* round up */
    if (end > PMM_MAX_FRAMES)
        end = PMM_MAX_FRAMES;
    for (uint64_t f = start; f < end; f++)
        if (!is_used((uint32_t)f)) {
            set_used((uint32_t)f);
            free_frames--;
        }
}

/* First fit: the lowest free frame. Whole words of 0xFFFFFFFF (32 used
 * frames) are skipped with one comparison, and the scan starts at the
 * first word that can have a free bit. */
uint32_t pmm_alloc(void)
{
    for (uint32_t w = first_free_word; w < end_word; w++) {
        if (bitmap[w] == 0xFFFFFFFFu) {
            first_free_word = w + 1;   /* everything below w+1 is full */
            continue;
        }
        uint32_t bit = (uint32_t)__builtin_ctz(~bitmap[w]);  /* lowest 0 bit */
        uint32_t f = w * 32 + bit;
        set_used(f);
        free_frames--;
        return f * FRAME_SIZE;
    }
    return 0;      /* frame 0 is always reserved, so 0 can mean "none" */
}

void pmm_free(uint32_t phys)
{
    uint32_t f = phys / FRAME_SIZE;
    if (phys % FRAME_SIZE)
        panic("pmm_free(%#x): not the start of a frame", (unsigned)phys);
    if (!is_used(f))
        panic("pmm_free(%#x): frame is already free (double free?)",
              (unsigned)phys);
    set_free(f);
    free_frames++;
    if (f / 32 < first_free_word)
        first_free_word = f / 32;
}

/* COUNT physically consecutive frames - needed by hardware that does DMA
 * (it sees physical memory, not our pages) and handy for big buffers.
 * Plain first fit over bits; slower than pmm_alloc, used rarely. */
uint32_t pmm_alloc_contig(uint32_t count)
{
    if (count == 0)
        return 0;
    uint32_t run = 0;
    for (uint32_t f = first_free_word * 32; f < end_word * 32; f++) {
        if (is_used(f)) {
            run = 0;
            continue;
        }
        if (++run == count) {
            uint32_t first = f + 1 - count;
            for (uint32_t i = first; i <= f; i++)
                set_used(i);
            free_frames -= count;
            return first * FRAME_SIZE;
        }
    }
    return 0;
}

void pmm_free_contig(uint32_t phys, uint32_t count)
{
    for (uint32_t i = 0; i < count; i++)
        pmm_free(phys + i * FRAME_SIZE);
}

int pmm_is_free(uint32_t phys)
{
    return !is_used(phys / FRAME_SIZE);
}

uint32_t pmm_free_frames(void)  { return free_frames; }
uint32_t pmm_total_frames(void) { return total_frames; }
uint32_t pmm_used_frames(void)  { return total_frames - free_frames; }

#ifndef PAULOS_HOST_TEST
extern char kernel_start[], kernel_end[];

void pmm_init(const struct multiboot_info *mbi)
{
    pmm_reset();

    if (!(mbi->flags & MBI_FLAG_MMAP))
        panic("no memory map from the bootloader: can't manage memory");

    /* 1. Every "available" region of the map becomes free frames. */
    for (uint32_t p = mbi->mmap_addr; p < mbi->mmap_addr + mbi->mmap_length;) {
        const struct multiboot_mmap_entry *e =
            (const struct multiboot_mmap_entry *)(uintptr_t)p;
        if (e->type == MMAP_AVAILABLE)
            pmm_add_region(e->addr, e->len);
        p += e->size + 4;
    }

    /* 2. Take back what is already in use. */
    pmm_reserve_region(0, 0x100000);    /* first MiB: BIOS data, VGA,   */
                                        /* option ROMs, frame 0 = "none" */
    pmm_reserve_region((uintptr_t)kernel_start,
                       (uintptr_t)kernel_end - (uintptr_t)kernel_start);
    /* GRUB may put its data above 1 MiB, right after the kernel. */
    pmm_reserve_region((uintptr_t)mbi, sizeof *mbi);
    pmm_reserve_region(mbi->mmap_addr, mbi->mmap_length);
    if (mbi->flags & MBI_FLAG_CMDLINE)
        pmm_reserve_region(mbi->cmdline, 4096);  /* string: length unknown */
                                                 /* cheaply; 1 page is plenty */
}

/* A picture of RAM: each character is a slice of physical memory.
 *   '.' all free   '#' all used   'o' partly used */
void pmm_print_map(void)
{
    uint32_t frames = end_word * 32;
    if (frames == 0)
        return;
    uint32_t per_char = (frames + 127) / 128;
    kprintf("physical memory map, 1 char = %u KiB:\n", (unsigned)(per_char * 4));
    for (uint32_t row = 0; row < 2; row++) {
        kprintf("  %08x ", (unsigned)(row * 64 * per_char * FRAME_SIZE));
        for (uint32_t col = 0; col < 64; col++) {
            uint32_t first = (row * 64 + col) * per_char, used = 0, n = 0;
            for (uint32_t f = first; f < first + per_char && f < frames; f++, n++)
                used += (uint32_t)is_used(f);
            kputc(n == 0 ? ' ' : used == 0 ? '.' : used == n ? '#' : 'o');
        }
        kputc('\n');
    }
}

void pmm_print_stats(void)
{
    kprintf("physical memory: %u frames usable (%u MiB), %u used, %u free (%u KiB)\n",
            (unsigned)total_frames, (unsigned)(total_frames / 256),
            (unsigned)pmm_used_frames(), (unsigned)free_frames,
            (unsigned)(free_frames * 4));
}
#endif
