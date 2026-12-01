/*
 * JarOS 0.2.0 - Bootloader console / UI.
 */
#include "console.h"
#include "serial.h"
#include "util.h"

static EFI_SYSTEM_TABLE *gST;
static int g_cols = 80;
static int g_rows = 25;

static CHAR16 u16buf[2048];

void console_init(EFI_SYSTEM_TABLE *st)
{
    gST = st;
    st->ConOut->Reset(st->ConOut, FALSE);
    st->ConOut->SetAttribute(st->ConOut, EFI_TEXT_ATTR(COL_TEXT, COL_BG));
    st->ConOut->EnableCursor(st->ConOut, FALSE);

    UINTN cols = 0, rows = 0;
    EFI_STATUS s = st->ConOut->QueryMode(st->ConOut,
                                         (UINTN)st->ConOut->Mode->Mode,
                                         &cols, &rows);
    if (!EFI_ERROR(s) && cols >= 40 && rows >= 20) {
        g_cols = (int)cols;
        g_rows = (int)rows;
    }
    st->ConOut->ClearScreen(st->ConOut);
}

void con_clear(void)
{
    gST->ConOut->SetAttribute(gST->ConOut, EFI_TEXT_ATTR(COL_TEXT, COL_BG));
    gST->ConOut->ClearScreen(gST->ConOut);
}

void con_attr(int fg, int bg)
{
    gST->ConOut->SetAttribute(gST->ConOut, EFI_TEXT_ATTR(fg, bg));
}

static void raw16(const char *s)
{
    CHAR16 *p = u16buf;
    while (*s && p < u16buf + 2046)
        *p++ = (CHAR16)(uint8_t)*s++;
    *p = 0;
    gST->ConOut->OutputString(gST->ConOut, u16buf);
}

/* UI text goes to the firmware console only. On OVMF the console itself
 * mirrors to the serial line; explicit serial_printf lines are the
 * machine readable log. */
void con_print(const char *s)
{
    raw16(s);
}

void con_print_len(const char *s, int n)
{
    char tmp[256];
    if (n > 255) n = 255;
    for (int i = 0; i < n; i++) tmp[i] = s[i];
    tmp[n] = 0;
    con_print(tmp);
}

void con_putc(char c)
{
    char s[2] = { c, 0 };
    raw16(s);
    serial_putc(c);
}

void con_goto(int col, int row)
{
    gST->ConOut->SetCursorPosition(gST->ConOut, (UINTN)col, (UINTN)row);
}

void con_get_size(int *cols, int *rows)
{
    *cols = g_cols;
    *rows = g_rows;
}

void con_center(int row, const char *s)
{
    int len = 0;
    while (s[len]) len++;
    int col = (g_cols - len) / 2;
    if (col < 0) col = 0;
    con_goto(col, row);
    con_print(s);
}

void con_center_attr(int row, const char *s, int fg)
{
    int len = 0;
    while (s[len]) len++;
    int col = (g_cols - len) / 2;
    if (col < 0) col = 0;
    con_attr(fg, COL_BG);
    con_goto(col, row);
    con_print(s);
    con_attr(COL_TEXT, COL_BG);
}

void con_printf(const char *fmt, ...)
{
    char buf[512];
    __builtin_va_list ap;
    __builtin_va_start(ap, fmt);
    bl_vformat(buf, sizeof(buf), fmt, ap);
    __builtin_va_end(ap);
    con_print(buf);
}
