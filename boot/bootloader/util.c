/*
 * JarOS 0.4.1 - Bootloader string helpers.
 */
#include "util.h"

void bl_vformat(char *out, unsigned long outsz, const char *fmt,
                __builtin_va_list ap)
{
    unsigned long o = 0;
    const char *p = fmt;

    while (*p && o < outsz - 1) {
        if (*p != '%') {
            out[o++] = *p++;
            continue;
        }
        p++;
        int left = 0;
        if (*p == '-') { left = 1; p++; }
        char pad = ' ';
        if (*p == '0') { pad = '0'; p++; }
        int width = 0;
        while (*p >= '0' && *p <= '9') { width = width * 10 + (*p - '0'); p++; }
        int prec = -1;
        if (*p == '.') {
            p++;
            prec = 0;
            while (*p >= '0' && *p <= '9') { prec = prec * 10 + (*p - '0'); p++; }
        }
        int lcount = 0;
        while (*p == 'l') { lcount++; p++; }

        char num[72];
        int n = 0;
        int len = 0;

        switch (*p) {
        case '%':
            out[o++] = '%';
            break;
        case 'c':
            out[o++] = (char)__builtin_va_arg(ap, int);
            break;
        case 's': {
            const char *s = __builtin_va_arg(ap, const char *);
            if (!s) s = "(null)";
            while (*s && o < outsz - 1 && (prec < 0 || len < prec)) {
                out[o++] = *s++;
                len++;
            }
            while (left && len < width && o < outsz - 1) { out[o++] = ' '; len++; }
            break;
        }
        case 'd': {
            long long v = (lcount >= 2) ? __builtin_va_arg(ap, long long)
                        : (long long)__builtin_va_arg(ap, int);
            unsigned long long u;
            if (v < 0) {
                if (o < outsz - 1) out[o++] = '-';
                u = (unsigned long long)(-(v + 1)) + 1;
            } else {
                u = (unsigned long long)v;
            }
            n = 0;
            do { num[n++] = (char)('0' + (u % 10)); u /= 10; } while (u);
            if (left) {
                while (n > 0 && o < outsz - 1) out[o++] = num[--n];
                while (n < width && o < outsz - 1) { out[o++] = ' '; n++; }
            } else {
                { int pads = width - n; while (pads-- > 0 && o < outsz - 1) out[o++] = pad; }
                while (n > 0 && o < outsz - 1) out[o++] = num[--n];
            }
            break;
        }
        case 'u':
        case 'x':
        case 'X': {
            unsigned long long v = (lcount >= 2)
                ? __builtin_va_arg(ap, unsigned long long)
                : (unsigned long long)__builtin_va_arg(ap, unsigned int);
            unsigned base = (*p == 'u') ? 10 : 16;
            const char *digits = (*p == 'X') ? "0123456789ABCDEF"
                                             : "0123456789abcdef";
            n = 0;
            do { num[n++] = digits[v % base]; v /= base; } while (v);
            if (left) {
                while (n > 0 && o < outsz - 1) out[o++] = num[--n];
                while (n < width && o < outsz - 1) { out[o++] = ' '; n++; }
            } else {
                { int pads = width - n; while (pads-- > 0 && o < outsz - 1) out[o++] = pad; }
                while (n > 0 && o < outsz - 1) out[o++] = num[--n];
            }
            break;
        }
        case 'p': {
            unsigned long long v = (unsigned long long)
                __builtin_va_arg(ap, void *);
            out[o++] = '0'; if (o < outsz - 1) out[o++] = 'x';
            n = 0;
            do { num[n++] = "0123456789abcdef"[v % 16]; v /= 16; } while (v);
            while (n < 16) num[n++] = '0';
            while (n > 0 && o < outsz - 1) out[o++] = num[--n];
            break;
        }
        default:
            out[o++] = '%';
            if (*p && o < outsz - 1) out[o++] = *p;
            break;
        }
        if (*p) p++;
    }
    out[o] = 0;
}

void bl_snprintf(char *out, unsigned long outsz, const char *fmt, ...)
{
    __builtin_va_list ap;
    __builtin_va_start(ap, fmt);
    bl_vformat(out, outsz, fmt, ap);
    __builtin_va_end(ap);
}

void bl_copy_utf16_ascii(const CHAR16 *src, char *dst, int max)
{
    int i;
    for (i = 0; i < max - 1 && src[i]; i++)
        dst[i] = (src[i] < 128) ? (char)src[i] : '?';
    dst[i] = 0;
}
