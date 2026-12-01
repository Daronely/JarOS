/*
 * JarOS 0.3.0 - Bootloader COM1 serial logging.
 *
 * Everything the bootloader does is mirrored to the serial port so a
 * boot log can be captured (QEMU -serial file:..., or a VM serial port
 * configured to a file). If no UART is present the writes are dropped
 * safely - boot never depends on the serial port.
 */
#ifndef JAROS_BL_SERIAL_H
#define JAROS_BL_SERIAL_H

#include "efi.h"

void serial_init(void);
void serial_putc(char c);
void serial_puts(const char *s);

/* printf-style, serial only (used for the machine readable boot log) */
void serial_printf(const char *fmt, ...);

#endif /* JAROS_BL_SERIAL_H */
