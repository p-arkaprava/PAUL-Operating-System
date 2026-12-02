/* src/arch/i386/idt.c - build and load the Interrupt Descriptor Table.
 *
 * Until Week 3 the IDT register still pointed at whatever the BIOS/GRUB
 * left behind (usually a real-mode table that means nothing in protected
 * mode). Any exception would have made the CPU read garbage, fail again
 * (double fault), fail again (triple fault) and RESET the machine. That is
 * why Week 2 kept interrupts off and every bug looked like a reboot loop.
 */
#include "idt.h"
#include "console.h"
#include "gdt.h"
#include "isr.h"

/* Aligned to 8 bytes: the CPU reads entries faster when they don't
 * straddle cache lines (Intel SDM Vol. 3, 6.10). */
static struct idt_entry idt[IDT_ENTRIES] __attribute__((aligned(8)));
static struct idt_ptr   idtr;

void idt_set_gate(uint8_t vector, uint32_t handler, uint16_t selector,
                  uint8_t type_attr)
{
    idt[vector].offset_low  = (uint16_t)(handler & 0xFFFF);
    idt[vector].selector    = selector;
    idt[vector].zero        = 0;
    idt[vector].type_attr   = type_attr;
    idt[vector].offset_high = (uint16_t)(handler >> 16);
}

void idt_init(void)
{
    /* Entries we don't fill are valid 32-bit interrupt gates with P = 0,
     * "not present". Using such a vector raises #NP (exception 11), which
     * we DO handle - so an unexpected "int 0x80" gives a clear report
     * instead of a reboot. (An ALL-ZERO entry would not do: type 0 is not
     * a valid gate type, and the CPU checks the type before P -> #GP.) */
    for (unsigned v = 0; v < IDT_ENTRIES; v++)
        idt_set_gate((uint8_t)v, 0, GDT_KERNEL_CODE_SEL, IDT_GATE_INT32 & 0x7F);
    for (unsigned v = 0; v < 32; v++)
        idt_set_gate((uint8_t)v, isr_stub_table[v], GDT_KERNEL_CODE_SEL,
                     IDT_GATE_INT32);

    idtr.limit = sizeof(idt) - 1;            /* 256 * 8 - 1 = 2047 */
    idtr.base  = (uint32_t)(uintptr_t)&idt[0];
    __asm__ volatile ("lidt %0" : : "m"(idtr));
}

/* Decode a few live entries, like gdt_dump() does for the GDT. */
void idt_dump(unsigned first, unsigned count)
{
    struct idt_ptr cur;
    sidt(&cur);
    kprintf("IDTR: base=0x%08x limit=%u (%u entries)\n",
            (unsigned)cur.base, cur.limit, (cur.limit + 1u) / 8u);
    kprintf(" vec  handler     sel   type  P DPL  gate\n");

    const struct idt_entry *t = (const struct idt_entry *)(uintptr_t)cur.base;
    for (unsigned v = first; v < first + count && v < IDT_ENTRIES; v++) {
        const struct idt_entry *e = &t[v];
        uint32_t handler = e->offset_low | (uint32_t)e->offset_high << 16;
        unsigned type = e->type_attr & 0x0F;
        kprintf(" %3u  0x%08x  0x%02x  0x%02x  %u  %u   %s\n",
                v, (unsigned)handler, e->selector, e->type_attr,
                e->type_attr >> 7, (e->type_attr >> 5) & 3,
                !(e->type_attr & 0x80) ? "-"
                : type == 0xE ? "interrupt" : type == 0xF ? "trap" : "other");
    }
}
