/*
 * JarOS 0.4.1 - Kernel text console over the linear framebuffer.
 */
#ifndef JAROS_CONSOLE_H
#define JAROS_CONSOLE_H

#include <stdint.h>
#include <stdarg.h>

struct jaros_boot_info;
struct pt_regs;

/* JarOS terminal palette (matches the bootloader identity) */
#define JCOL_BG      0x0A0A0A   /* dark charcoal          */
#define JCOL_AMBER   0xFFB000   /* primary amber          */
#define JCOL_AMBER_D 0xC88000   /* dim amber              */
#define JCOL_GRAY    0x9E9E9E   /* secondary gray          */
#define JCOL_WHITE   0xE8E8E8   /* input white            */
#define JCOL_GREEN   0x33C355   /* success                */
#define JCOL_RED     0xF25454   /* error                  */
#define JCOL_CYAN    0x58C7E0

int console_init(struct jaros_boot_info *bi);

/* terminal zoom (br / sr shell commands): 0..4 = font size index,
 * five real sizes ~25% apart (8x16, 10x20, 12x24, 14x28, 16x32) */
int console_get_scale(void);
int console_set_scale(int size);
int console_cell_w(void);
int console_cell_h(void);

void console_clear(void);
void console_putc(char c);
void console_write(const char *s);
void console_write_len(const char *s, int n);
void console_set_color(uint32_t fg, uint32_t bg);
void console_get_color(uint32_t *fg, uint32_t *bg);

/* printf-style, prints to the console and mirrors to COM1 */
void kprintf(const char *fmt, ...);
void kvprintf(const char *fmt, va_list ap);
/* printf-style into a caller buffer (no output) */
void kformat(char *out, unsigned long outsz, const char *fmt,
             __builtin_va_list ap);

/* cursor */
void console_cursor_show(int on);
int console_cols(void);
int console_rows(void);

/* kernel panic screen (CPU exception dump) - never returns */
void console_panic(struct pt_regs *r, const char *reason) __attribute__((noreturn));

#endif /* JAROS_CONSOLE_H */
