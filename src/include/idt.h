/* src/include/idt.h - Interrupt Descriptor Table.
 *
 * The IDT is the CPU's "who do I call?" table. When interrupt or exception
 * number N happens (N = the VECTOR, 0..255), the CPU reads entry N of the
 * IDT, finds a code address there, and jumps to it - after saving enough
 * state (EFLAGS, CS, EIP) to come back later with IRET.
 *
 *   vectors  0..31   CPU exceptions (fixed by Intel: 0 = divide error, ...)
 *   vectors 32..47   hardware IRQs, once we remap the PIC (Day 17)
 *   vectors 48..255  free: software interrupts (int 0x80 syscalls, Phase 5)
 */
#ifndef PAULOS_IDT_H
#define PAULOS_IDT_H

#include <stdint.h>

#define IDT_ENTRIES 256

/* Type/attribute byte of a gate:  P | DPL(2) | 0 | Type(4)
 *   0x8E = 1000 1110 : present, ring 0, 32-bit INTERRUPT gate (IF cleared)
 *   0x8F = 1000 1111 : present, ring 0, 32-bit TRAP gate (IF unchanged)
 *   0xEE = 1110 1110 : like 0x8E, but ring 3 code may use "int n" on it */
#define IDT_GATE_INT32   0x8E
#define IDT_GATE_TRAP32  0x8F
#define IDT_GATE_USER    0x60   /* OR this in to set DPL = 3 */

/* One 8-byte gate descriptor. Like the GDT entry, the handler address
 * is split in two halves (an 80286 legacy). */
struct idt_entry {
    uint16_t offset_low;    /* handler address bits 0-15               */
    uint16_t selector;      /* code segment to run it in (0x08)        */
    uint8_t  zero;          /* always 0                                */
    uint8_t  type_attr;     /* P | DPL | 0 | gate type                 */
    uint16_t offset_high;   /* handler address bits 16-31              */
} __attribute__((packed));

/* The 6-byte operand of LIDT / SIDT (same shape as the GDTR). */
struct idt_ptr {
    uint16_t limit;
    uint32_t base;
} __attribute__((packed));

_Static_assert(sizeof(struct idt_entry) == 8, "IDT entry must be 8 bytes");
_Static_assert(sizeof(struct idt_ptr) == 6, "IDTR operand must be 6 bytes");

void idt_init(void);
void idt_set_gate(uint8_t vector, uint32_t handler, uint16_t selector,
                  uint8_t type_attr);
void idt_dump(unsigned first, unsigned count);

static inline void sidt(struct idt_ptr *out)
{
    __asm__ volatile ("sidt %0" : "=m"(*out));
}

#endif
