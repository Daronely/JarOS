#include <stdint.h>
#include <stddef.h>
/*
 * JarOS 0.4.1 - Kernel COM1 serial logging.
 *
 * The UART was already programmed by the bootloader; here we only
 * write. Writes never block: if the transmitter is wedged the byte is
 * dropped, so a missing COM port can never hang the kernel.
 */
#include "serial.h"

/* shared formatter from kernel/console/console.c */
extern void kformat(char *out, unsigned long outsz, const char *fmt,
                    __builtin_va_list ap);
#include <stdarg.h>

#define COM1 0x3F8

static inline void outb(uint16_t port, uint8_t v)
{
    __asm__ volatile("outb %0, %1" : : "a"(v), "Nd"(port));
}

static inline uint8_t inb(uint16_t port)
{
    uint8_t v;
    __asm__ volatile("inb %1, %0" : "=a"(v) : "Nd"(port));
    return v;
}

static int io_ready(void)
{
    return (inb(COM1 + 5) & 0x20) != 0;
}

static void serial_raw(char c)
{
    for (int i = 0; i < 4096 && !io_ready(); i++)
        ;
    if (io_ready())
        outb(COM1, (uint8_t)c);
}

static void serial_char(char c)
{
    if (c == '\n')
        serial_raw('\r');
    serial_raw(c);
}

void serial_write(const char *s)
{
    while (*s)
        serial_char(*s++);
}

/* tiny formatter (same subset as the console) */

void klog(const char *fmt, ...)
{
    char buf[512];
    __builtin_va_list ap;
    __builtin_va_start(ap, fmt);
    kformat(buf, sizeof(buf), fmt, ap);
    __builtin_va_end(ap);
    serial_write(buf);
}
