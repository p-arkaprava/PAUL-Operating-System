/* src/include/pic.h - the two 8259A Programmable Interrupt Controllers.
 *
 *  devices --IRQ0..7--> [ master PIC ] --INTR--> CPU
 *                            ^ IRQ2
 *  devices --IRQ8..15-> [ slave PIC  ] (cascaded into the master's IRQ2)
 *
 * Each PIC turns "a device raised line N" into "CPU, please run vector
 * (offset + N)". We choose the offsets: 0x20 for the master, 0x28 for the
 * slave, so IRQ 0..15 become vectors 32..47.
 */
#ifndef PAULOS_PIC_H
#define PAULOS_PIC_H

#include <stdint.h>

#define PIC1_OFFSET 0x20      /* IRQ 0-7  -> vectors 32-39 */
#define PIC2_OFFSET 0x28      /* IRQ 8-15 -> vectors 40-47 */

#define IRQ_TIMER     0       /* PIT channel 0                 */
#define IRQ_KEYBOARD  1       /* PS/2 keyboard (8042)          */
#define IRQ_CASCADE   2       /* the slave PIC, never a device */
#define IRQ_COM1      4
#define IRQ_SPURIOUS1 7
#define IRQ_RTC       8
#define IRQ_MOUSE     12
#define IRQ_SPURIOUS2 15

void     pic_remap(uint8_t offset1, uint8_t offset2);   /* all IRQs masked */
void     pic_mask(uint8_t irq);                         /* block one line  */
void     pic_unmask(uint8_t irq);                       /* allow one line  */
uint16_t pic_get_masks(void);        /* bit n set = IRQ n masked         */
uint16_t pic_get_isr(void);          /* bit n set = IRQ n being serviced */
uint16_t pic_get_irr(void);          /* bit n set = IRQ n raised, waiting */
void     pic_send_eoi(uint8_t irq);  /* "done with this IRQ"             */
void     pic_disable(void);          /* mask everything (for APIC users) */

#endif
