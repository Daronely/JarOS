/*
 * JarOS 0.4.1 - Bootloader console / UI.
 *
 * Amber-on-black engineering UI drawn through the UEFI text protocol.
 * Every element reflects real state - a step line is only shown as
 * [ OK ] after the corresponding operation has actually succeeded.
 */
#ifndef JAROS_BL_CONSOLE_H
#define JAROS_BL_CONSOLE_H

#include "efi.h"

/* palette (UEFI text attribute foregrounds) */
#define COL_BG        EFI_BG_BLACK
#define COL_AMBER     EFI_FG_YELLOW
#define COL_TEXT      EFI_FG_LIGHTGRAY
#define COL_DIM       EFI_FG_DARKGRAY
#define COL_OK        EFI_FG_LIGHTGREEN
#define COL_WARN      EFI_FG_BROWN
#define COL_FAIL      EFI_FG_LIGHTRED
#define COL_WHITE     EFI_FG_WHITE

void console_init(EFI_SYSTEM_TABLE *st);
void con_clear(void);
void con_attr(int fg, int bg);
void con_print(const char *s);          /* ASCII -> UEFI text + serial */
void con_print_len(const char *s, int n);
void con_putc(char c);
void con_goto(int col, int row);
void con_get_size(int *cols, int *rows);

/* UI helpers */
void con_center(int row, const char *s);
void con_center_attr(int row, const char *s, int fg);

/* printf-style: formats to screen AND serial */
void con_printf(const char *fmt, ...);

#endif /* JAROS_BL_CONSOLE_H */
