/* src/include/serial.h - COM1 serial port (16550 UART), polled. */
#ifndef PAULOS_SERIAL_H
#define PAULOS_SERIAL_H

int  serial_init(void);          /* 0 = OK, -1 = no working UART found */
void serial_putc(char c);        /* '\n' is sent as "\r\n"              */
void serial_write(const char *s);
int  serial_received(void);      /* 1 if a byte is waiting              */
char serial_getc(void);          /* waits for a byte                    */
void serial_enable_rx_irq(void); /* received bytes -> input queue (IRQ4) */

#endif
