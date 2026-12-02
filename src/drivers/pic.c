/* src/drivers/pic.c - 8259A PIC driver: remap, mask, acknowledge.
 *
 * Why REMAP? After boot the BIOS leaves the master PIC at vector 8, so
 * IRQ0 (the timer) arrives as vector 8 = Double Fault, IRQ1 as vector 9,
 * and so on. In protected mode vectors 0-31 belong to CPU exceptions, so
 * we must move the IRQs out of the way before turning interrupts on.
 *
 * The only way to change the offset is to re-initialise each chip with a
 * fixed sequence of four Initialisation Command Words (ICW1..ICW4).
 */
#include "pic.h"
#include "io.h"

#define PIC1_CMD   0x20
#define PIC1_DATA  0x21
#define PIC2_CMD   0xA0
#define PIC2_DATA  0xA1

#define ICW1_INIT  0x10   /* "start initialisation"                    */
#define ICW1_ICW4  0x01   /* ICW4 will follow                          */
#define ICW4_8086  0x01   /* 8086 mode (not the ancient 8080 mode)     */

#define OCW2_EOI   0x20   /* non-specific End Of Interrupt             */
#define OCW3_READ_IRR 0x0A
#define OCW3_READ_ISR 0x0B

void pic_remap(uint8_t offset1, uint8_t offset2)
{
    /* ICW1: begin initialisation, edge-triggered, cascade mode, ICW4. */
    outb(PIC1_CMD, ICW1_INIT | ICW1_ICW4);  io_wait();
    outb(PIC2_CMD, ICW1_INIT | ICW1_ICW4);  io_wait();

    /* ICW2: the vector offsets (must be multiples of 8). */
    outb(PIC1_DATA, offset1);               io_wait();
    outb(PIC2_DATA, offset2);               io_wait();

    /* ICW3: wiring. The master gets a BIT MASK of the line the slave
     * hangs on (bit 2 -> 0x04); the slave gets its cascade IDENTITY (2). */
    outb(PIC1_DATA, 1u << IRQ_CASCADE);     io_wait();
    outb(PIC2_DATA, IRQ_CASCADE);           io_wait();

    /* ICW4: 8086 mode, normal (not automatic) EOI. */
    outb(PIC1_DATA, ICW4_8086);             io_wait();
    outb(PIC2_DATA, ICW4_8086);             io_wait();

    /* OCW1 = the mask register. Start with every line blocked except the
     * cascade; drivers unmask their own IRQ once a handler exists. */
    outb(PIC1_DATA, (uint8_t)~(1u << IRQ_CASCADE));
    outb(PIC2_DATA, 0xFF);
}

void pic_mask(uint8_t irq)
{
    uint16_t port = irq < 8 ? PIC1_DATA : PIC2_DATA;
    outb(port, inb(port) | (uint8_t)(1u << (irq & 7)));
}

void pic_unmask(uint8_t irq)
{
    uint16_t port = irq < 8 ? PIC1_DATA : PIC2_DATA;
    outb(port, inb(port) & (uint8_t)~(1u << (irq & 7)));
}

uint16_t pic_get_masks(void)
{
    return (uint16_t)(inb(PIC1_DATA) | inb(PIC2_DATA) << 8);
}

static uint16_t read_ocw3(uint8_t ocw3)
{
    outb(PIC1_CMD, ocw3);
    outb(PIC2_CMD, ocw3);
    return (uint16_t)(inb(PIC1_CMD) | inb(PIC2_CMD) << 8);
}

uint16_t pic_get_isr(void) { return read_ocw3(OCW3_READ_ISR); }
uint16_t pic_get_irr(void) { return read_ocw3(OCW3_READ_IRR); }

/* The PIC will not deliver another interrupt of the same or lower
 * priority until we say we're done. An IRQ from the slave went through
 * BOTH chips, so both need an EOI (slave first). */
void pic_send_eoi(uint8_t irq)
{
    if (irq >= 8)
        outb(PIC2_CMD, OCW2_EOI);
    outb(PIC1_CMD, OCW2_EOI);
}

void pic_disable(void)
{
    outb(PIC1_DATA, 0xFF);
    outb(PIC2_DATA, 0xFF);
}
