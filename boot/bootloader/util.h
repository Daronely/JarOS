/*
 * JarOS 0.4.2 - Bootloader string helpers.
 */
#ifndef JAROS_BL_UTIL_H
#define JAROS_BL_UTIL_H

#include "efi.h"

/* printf-style formatting into a buffer (no CRT).
 * Supported: %c %s %d %u %x %X %p %%, width + zero-pad, 'll' length. */
void bl_vformat(char *out, unsigned long outsz, const char *fmt,
                __builtin_va_list ap);
void bl_snprintf(char *out, unsigned long outsz, const char *fmt, ...);

void bl_copy_utf16_ascii(const CHAR16 *src, char *dst, int max);

#endif /* JAROS_BL_UTIL_H */
