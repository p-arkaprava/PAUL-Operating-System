/* src/drivers/serial.c - driver for the 16550 UART on COM1 (I/O port 0x3F8).
 *
 * Why a serial port in a 2020s OS? Because it is the simplest output device
 * there is, it works before anything else does, and QEMU can send it
 * straight to your terminal or a file (-serial stdio / -serial file:x).
 * Every serious kernel (Linux: console=ttyS0) logs over serial when
 * debugging early boot.
 *
 * The UART has 8 registers at base+0 .. base+7. Some ports mean different
 * things depending on the DLAB bit (bit 7 of the Line Control Register).
 */
#include "serial.h"
#include "input.h"
#include "io.h"
#include "irq.h"
#include "pic.h"

#define COM1 0x3F8

/* Register offsets from the base port */
#define UART_DATA        0   /* DLAB=0: read RX buffer / write TX holding  */
#define UART_DLL         0   /* DLAB=1: divisor latch, low byte            */
#define UART_IER         1   /* DLAB=0: interrupt enable                   */
#define UART_DLM         1   /* DLAB=1: divisor latch, high byte           */
#define UART_FCR         2   /* write: FIFO control                        */
#define UART_LCR         3   /* line control (data bits, parity, DLAB)     */
#define UART_MCR         4   /* modem control (DTR, RTS, OUT2, loopback)   */
#define UART_LSR         5   /* line status (data ready, TX empty, ...)    */

#define LCR_DLAB         0x80
#define LCR_8N1          0x03   /* 8 data bits, no parity, 1 stop bit     */
#define IER_RX_AVAILABLE 0x01   /* interrupt when a byte has arrived      */
#define LSR_DATA_READY   0x01
#define LSR_TX_EMPTY     0x20   /* transmit holding register empty        */
#define MCR_DTR_RTS_OUT2 0x0B
#define MCR_LOOPBACK     0x10

static int serial_ready;

int serial_init(void)
{
    outb(COM1 + UART_IER, 0x00);          /* 1. no UART interrupts (no IDT yet!)  */

    outb(COM1 + UART_LCR, LCR_DLAB);      /* 2. DLAB=1 to reach the divisor       */
    outb(COM1 + UART_DLL, 0x01);          /*    divisor 1 -> 115200 / 1 = 115200  */
    outb(COM1 + UART_DLM, 0x00);          /*    baud (bits per second)            */
    outb(COM1 + UART_LCR, LCR_8N1);       /* 3. DLAB=0, frame format 8N1          */

    outb(COM1 + UART_FCR, 0xC7);          /* 4. enable + clear FIFOs, 14-byte     */
                                          /*    trigger level                     */
    /* 5. Self-test: in loopback mode, whatever we send comes straight back. */
    outb(COM1 + UART_MCR, MCR_LOOPBACK | MCR_DTR_RTS_OUT2);
    outb(COM1 + UART_DATA, 0xAE);
    if (inb(COM1 + UART_DATA) != 0xAE) {
        serial_ready = 0;                 /* no UART, or a broken one     */
        return -1;
    }

    outb(COM1 + UART_MCR, MCR_DTR_RTS_OUT2);  /* 6. normal operation      */
    serial_ready = 1;
    return 0;
}

static void serial_send_raw(char c)
{
    /* POLLING: ask "may I send?" until the answer is yes. A spin limit
     * stops a dead UART from hanging the kernel forever. */
    for (int spins = 0; spins < 100000; spins++)
        if (inb(COM1 + UART_LSR) & LSR_TX_EMPTY)
            break;
    outb(COM1 + UART_DATA, (uint8_t)c);
}

void serial_putc(char c)
{
    if (!serial_ready)
        return;
    if (c == '\n')
        serial_send_raw('\r');            /* terminals expect CR+LF */
    serial_send_raw(c);
}

void serial_write(const char *s)
{
    while (*s)
        serial_putc(*s++);
}

int serial_received(void)
{
    return serial_ready && (inb(COM1 + UART_LSR) & LSR_DATA_READY);
}

/* Day 20: typing in the terminal that runs QEMU (-serial stdio) now
 * reaches the kernel too. The UART raises IRQ 4 when a byte arrives;
 * OUT2 in the MCR (set in serial_init) connects the UART's interrupt
 * line to the PIC on PC hardware. */
static void serial_irq(struct regs *r)
{
    (void)r;
    while (inb(COM1 + UART_LSR) & LSR_DATA_READY) {
        uint8_t c = inb(COM1 + UART_DATA);
        if (c == '\r')
            c = '\n';                       /* terminals send CR for Enter */
        input_push(c);
    }
}

void serial_enable_rx_irq(void)
{
    if (!serial_ready)
        return;
    irq_install(IRQ_COM1, serial_irq);
    outb(COM1 + UART_IER, IER_RX_AVAILABLE);
}

char serial_getc(void)
{
    while (!serial_received())
        ;
    return (char)inb(COM1 + UART_DATA);
}
