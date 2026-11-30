/* src/include/io.h - x86 port I/O and a few one-instruction CPU helpers.
 *
 * x86 has TWO address spaces: memory (what pointers reach) and a separate
 * 64 Ki "I/O port" space reached only by the IN and OUT instructions.
 * C has no syntax for ports, so we wrap the instructions in tiny inline
 * functions using GCC "extended asm".
 *
 *   asm volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
 *                  |              | |
 *                  template       | inputs: "a" = put val in AL/AX/EAX,
 *                                 |         "Nd" = port as an 8-bit
 *                                 |         immediate if it fits, else DX
 *                                 outputs (none here)
 *
 * "volatile" stops GCC deleting or moving the instruction: talking to a
 * device is a side effect GCC cannot see.
 */
#ifndef PAULOS_IO_H
#define PAULOS_IO_H

#include <stdint.h>

#ifdef PAULOS_HOST_TEST
/* Host unit tests (tests/host) supply fake versions that just record. */
void    outb(uint16_t port, uint8_t val);
uint8_t inb(uint16_t port);
static inline void io_wait(void) {}
#else

static inline void outb(uint16_t port, uint8_t val)
{
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

static inline uint8_t inb(uint16_t port)
{
    uint8_t ret;
    __asm__ volatile ("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

static inline void outw(uint16_t port, uint16_t val)
{
    __asm__ volatile ("outw %0, %1" : : "a"(val), "Nd"(port));
}

static inline uint16_t inw(uint16_t port)
{
    uint16_t ret;
    __asm__ volatile ("inw %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

static inline void outl(uint16_t port, uint32_t val)
{
    __asm__ volatile ("outl %0, %1" : : "a"(val), "Nd"(port));
}

static inline uint32_t inl(uint16_t port)
{
    uint32_t ret;
    __asm__ volatile ("inl %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

/* Write to an unused port (0x80, the POST-code port) to waste ~1 us.
 * Old devices need a short pause between consecutive accesses. */
static inline void io_wait(void)
{
    outb(0x80, 0);
}

/* Interrupts: CLI clears EFLAGS.IF (maskable interrupts off), STI sets it.
 * We have no IDT yet (Week 3), so interrupts must stay OFF. */
static inline void cli(void) { __asm__ volatile ("cli" ::: "memory"); }
static inline void sti(void) { __asm__ volatile ("sti" ::: "memory"); }
static inline void hlt(void) { __asm__ volatile ("hlt"); }

/* Stop this CPU for good: interrupts off, then sleep in a loop
 * (an NMI can still wake HLT, hence the loop). */
static inline __attribute__((noreturn)) void halt_forever(void)
{
    cli();
    for (;;)
        hlt();
}

#endif /* PAULOS_HOST_TEST */
#endif /* PAULOS_IO_H */
