/* src/kernel/input.c - one queue of typed bytes, filled by interrupts.
 *
 * PRODUCERS (interrupt handlers, interrupts off while they run):
 *     keyboard IRQ 1  -> input_push('a')
 *     serial   IRQ 4  -> input_push('a')    (typing in your terminal)
 * CONSUMER (normal kernel code):
 *     input_getc()    -> waits until something is there
 *
 * Two producers into a single-producer queue is still safe HERE because
 * interrupt handlers never interrupt each other (interrupt gates clear IF)
 * and there is only one CPU. With SMP this would need a spinlock.
 */
#include "input.h"
#include "irqflags.h"
#include "panic.h"
#include "ringbuf.h"

static uint8_t        storage[256];
static struct ringbuf queue = { storage, sizeof storage, 0, 0 };
static uint32_t       dropped;

void input_push(uint8_t byte)
{
    if (!rb_put(&queue, byte))
        dropped++;                  /* nobody is reading: lose it */
}

int input_trygetc(void)
{
    uint8_t c;
    return rb_get(&queue, &c) ? c : -1;
}

/* The LOST-WAKEUP race, and why this loop is written the way it is:
 *
 *   while (queue empty)       <- (1) check: empty
 *                             <- (2) the key IRQ arrives HERE, pushes 'a'
 *       hlt();                <- (3) sleep... until the NEXT interrupt,
 *                                    up to 10 ms later (or forever if the
 *                                    timer were off). 'a' waits unseen.
 *
 * Fix: check with interrupts OFF, then use "sti; hlt". STI takes effect
 * only after the following instruction, so no interrupt can slip in
 * between (1) and (3): a pending one wakes the HLT immediately. */
int input_getc(void)
{
    kassert(irqs_enabled());        /* otherwise nothing could ever arrive */
    for (;;) {
        cli();
        int c = input_trygetc();
        if (c >= 0) {
            sti();
            return c;
        }
        sti_hlt();
    }
}

uint32_t input_pending(void)
{
    return rb_count(&queue);
}

uint32_t input_dropped(void)
{
    return dropped;
}
