/* src/kernel/irq.c - route hardware interrupts to drivers.
 *
 *   device -> PIC -> CPU -> IDT gate 32+n -> isr.asm stub (irqN)
 *          -> isr_dispatch -> irq_entry -> driver handler -> EOI -> IRET
 */
#include <stdint.h>
#include "console.h"
#include "gdt.h"
#include "idt.h"
#include "irq.h"
#include "pic.h"

static isr_handler_t irq_handlers[IRQ_COUNT];
static uint32_t      spurious;

/* A SPURIOUS interrupt: the PIC raised its INTR line, but by the time the
 * CPU asked "which IRQ?", the request had gone away (electrical noise, a
 * device that dropped its line, a race with masking). The PIC then
 * answers with its lowest-priority line: 7 (or 15 on the slave). The
 * In-Service Register tells the truth: a REAL IRQ 7 has ISR bit 7 set. */
static int is_spurious(uint8_t irq)
{
    if (irq == 7 && !(pic_get_isr() & (1u << 7)))
        return 1;
    if (irq == 15 && !(pic_get_isr() & (1u << 15))) {
        pic_send_eoi(0);   /* the MASTER did see a real IRQ 2: ack only it */
        return 1;
    }
    return 0;
}

static void irq_entry(struct regs *r)
{
    uint8_t irq = (uint8_t)(r->vector - IRQ_BASE_VECTOR);

    if ((irq == 7 || irq == 15) && is_spurious(irq)) {
        spurious++;
        interrupt_counts[r->vector]--;     /* don't count it as a real one */
        return;                            /* and NO EOI for the slave     */
    }

    if (irq_handlers[irq])
        irq_handlers[irq](r);
    else
        klog(LOG_WARN, "unexpected IRQ %u (no handler)", irq);

    pic_send_eoi(irq);
}

void irq_init(void)
{
    pic_remap(PIC1_OFFSET, PIC2_OFFSET);
    for (unsigned i = 0; i < IRQ_COUNT; i++) {
        idt_set_gate((uint8_t)(IRQ_BASE_VECTOR + i), irq_stub_table[i],
                     GDT_KERNEL_CODE_SEL, IDT_GATE_INT32);
        isr_register((uint8_t)(IRQ_BASE_VECTOR + i), irq_entry);
    }
}

void irq_install(uint8_t irq, isr_handler_t handler)
{
    irq_handlers[irq] = handler;
    pic_unmask(irq);
}

uint32_t irq_count(uint8_t irq)
{
    return interrupt_counts[IRQ_BASE_VECTOR + irq];
}

uint32_t irq_spurious_count(void)
{
    return spurious;
}

void irq_print_stats(void)
{
    static const char *const names[IRQ_COUNT] = {
        "timer", "keyboard", "cascade", "COM2", "COM1", "LPT2", "floppy",
        "LPT1/spur", "RTC", "free", "free", "free", "mouse", "FPU",
        "ATA1", "ATA2/spur",
    };
    uint16_t masks = pic_get_masks();
    kprintf("IRQ  vector  name        count       state\n");
    for (unsigned i = 0; i < IRQ_COUNT; i++) {
        if (irq_count((uint8_t)i) == 0 && (masks & (1u << i)))
            continue;                       /* masked and silent: skip */
        kprintf("%2u   %3u     %-10s  %-10u  %s\n", i, IRQ_BASE_VECTOR + i,
                names[i], (unsigned)irq_count((uint8_t)i),
                (masks & (1u << i)) ? "masked" : "enabled");
    }
    kprintf("spurious IRQs ignored: %u\n", (unsigned)spurious);
}
