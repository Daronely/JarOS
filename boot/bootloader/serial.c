/*
 * JarOS 0.3.0 - Bootloader COM1 serial logging.
 */
#include "serial.h"
#include "util.h"

#include <stdarg.h>

#define COM1 0x3F8

static void io_outb(uint16_t port, uint8_t val)
{
    __asm__ volatile("outb %0, %1" : : "a"(val), "Nd"(port));
}

static uint8_t io_inb(uint16_t port)
{
    uint8_t v;
    __asm__ volatile("inb %1, %0" : "=a"(v) : "Nd"(port));
    return v;
}

static void serial_raw(char c)
{
    /* Bounded wait: never hang if the UART is absent or wedged. */
    for (int i = 0; i < 4096; i++) {
        if (io_inb(COM1 + 5) & 0x20) {  /* transmit holding empty */
            io_outb(COM1, (uint8_t)c);
            return;
        }
    }
}

void serial_init(void)
{
    io_outb(COM1 + 1, 0x00);  /* disable interrupts */
    io_outb(COM1 + 3, 0x80);  /* DLAB on */
    io_outb(COM1 + 0, 0x01);  /* divisor low: 115200 baud */
    io_outb(COM1 + 1, 0x00);
    io_outb(COM1 + 3, 0x03);  /* 8N1 */
    io_outb(COM1 + 2, 0xC7);  /* FIFO on, clear */
    io_outb(COM1 + 4, 0x03);  /* DTR + RTS */
}

void serial_putc(char c)
{
    if (c == '\n')
        serial_raw('\r');
    serial_raw(c);
}

void serial_puts(const char *s)
{
    while (*s)
        serial_putc(*s++);
}

void serial_printf(const char *fmt, ...)
{
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    bl_vformat(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    serial_puts(buf);
}
