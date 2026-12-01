/* src/include/gdt.h - Global Descriptor Table (x86 segmentation). */
#ifndef PAULOS_GDT_H
#define PAULOS_GDT_H

#include <stdint.h>

/* Selector = (index << 3) | TI | RPL.  TI = 0 (GDT), RPL = ring.
 * Index 1 -> 0x08, index 2 -> 0x10, index 3 -> 0x18 | 3 = 0x1B, ... */
#define GDT_KERNEL_CODE_SEL 0x08
#define GDT_KERNEL_DATA_SEL 0x10
#define GDT_USER_CODE_SEL   (0x18 | 3)
#define GDT_USER_DATA_SEL   (0x20 | 3)
#define GDT_ENTRIES         5

/* One 8-byte segment descriptor. Its strange layout (base and limit
 * chopped into pieces) is a leftover from the 80286, which only had
 * 24-bit bases; the 80386 squeezed the extra bits into spare bytes. */
struct gdt_entry {
    uint16_t limit_low;     /* limit bits 0-15                         */
    uint16_t base_low;      /* base  bits 0-15                         */
    uint8_t  base_mid;      /* base  bits 16-23                        */
    uint8_t  access;        /* P | DPL(2) | S | Type(4)                */
    uint8_t  flags_limit;   /* G | D/B | L | AVL | limit bits 16-19    */
    uint8_t  base_high;     /* base  bits 24-31                        */
} __attribute__((packed));

/* The 6-byte operand of LGDT / SGDT. */
struct gdt_ptr {
    uint16_t limit;         /* size of the table in bytes, minus 1     */
    uint32_t base;          /* linear address of entry 0               */
} __attribute__((packed));

_Static_assert(sizeof(struct gdt_entry) == 8, "GDT entry must be 8 bytes");
_Static_assert(sizeof(struct gdt_ptr) == 6, "GDTR operand must be 6 bytes");

void gdt_init(void);
void gdt_dump(void);

static inline void sgdt(struct gdt_ptr *out)
{
    __asm__ volatile ("sgdt %0" : "=m"(*out));
}

#endif
