/*
 * JarOS 0.4.1 - Kernel text console over the linear framebuffer.
 *
 * The embedded font carries five cell sizes (8x16 .. 16x32); the
 * `br` / `sr` shell commands step through them one at a time so the
 * terminal zooms smoothly instead of jumping. 24-bit colours composed
 * through the framebuffer masks, amber-on-charcoal by default.
 */
#include <stddef.h>
#include "console.h"
#include "font.h"
#include "fb.h"
#include "jaros/version.h"
#include "../arch/x86_64/idt.h"
#include "../drivers/serial.h"

static int con_ready = 0;
static int cx, cy;
static uint32_t fg = JCOL_AMBER, bg = JCOL_BG;

/* which entry of jaros_font_specs is active (0 = smallest 8x16) */
static int font_size = 0;

static const struct jaros_font_spec *spec(void)
{
    return &jaros_font_specs[font_size];
}

int console_get_scale(void)          /* 0..4 = the active font size index */
{
    return font_size;
}

int console_set_scale(int s)
{
    if (s < 0 || s >= FONT_SIZES)
        return -1;
    font_size = s;
    /* keep the cursor on a valid cell after a resize */
    if (cx >= console_cols())
        cx = console_cols() - 1;
    if (cy >= console_rows())
        cy = console_rows() - 1;
    if (cx < 0) cx = 0;
    if (cy < 0) cy = 0;
    return 0;
}

int console_cell_w(void) { return spec()->w; }
int console_cell_h(void) { return spec()->h; }

/* resolve a byte to its glyph index inside one size block */
static uint32_t glyph_index(uint8_t ch)
{
    if (ch >= FONT_BOX_FIRST && ch < FONT_BOX_FIRST + 26)
        return 96 + (ch - FONT_BOX_FIRST);         /* box/progress set */
    if (ch < FONT_FIRST || ch >= 127)
        return '?' - FONT_FIRST;                   /* unknown -> '?'    */
    return ch - FONT_FIRST;
}

static void draw_cell(int col, int row, char ch, uint32_t fgc, uint32_t bgc)
{
    const struct jaros_font_spec *sp = spec();
    const uint8_t *glyph = jaros_font_data + sp->offset +
                           (uint32_t)glyph_index((uint8_t)ch) * sp->stride;

    uint32_t fpx = fb_pixel(fgc);
    uint32_t bpx = fb_pixel(bgc);

    uint8_t *base = fb_base_raw();
    int pitch = (int)fb_pitch_raw();
    int fw = sp->w;
    int fh = sp->h;
    int bits = sp->bpr * 8;                        /* 8 or 16 */
    uint8_t *dst = base + (size_t)row * fh * pitch + (size_t)col * fw * 4;

    for (int y = 0; y < fh; y++) {
        const uint8_t *src = glyph + (size_t)y * sp->bpr;
        uint32_t *line = (uint32_t *)(dst + (size_t)y * pitch);
        for (int x = 0; x < fw; x++) {
            /* MSB-first bit packing across the whole row: bit index
             * (bpr*8 - 1 - x) lives in byte bit_i/8, at 7 - bit_i%8 */
            int bit_i = bits - 1 - x;
            int on = (src[bit_i >> 3] >> (7 - (bit_i & 7))) & 1;
            line[x] = on ? fpx : bpx;
        }
    }
}

static void scroll_if_needed(void)
{
    if (cy < console_rows())
        return;
    fb_scroll_up(spec()->h);
    cy = console_rows() - 1;
    /* blank the freed line */
    fb_rect(0, cy * spec()->h, (int)fb_width(), spec()->h, bg);
}

int console_init(struct jaros_boot_info *bi)
{
    if (fb_init(bi) != 0)
        return -1;
    cx = cy = 0;
    con_ready = 1;
    console_clear();
    return 0;
}

void console_clear(void)
{
    fb_clear(bg);
    cx = cy = 0;
}

void console_set_color(uint32_t f, uint32_t b)
{
    fg = f;
    bg = b;
}

void console_get_color(uint32_t *f, uint32_t *b)
{
    *f = fg;
    *b = bg;
}

void console_putc(char c)
{
    if (!con_ready)
        return;

    switch (c) {
    case '\n':
        cx = 0;
        cy++;
        break;
    case '\r':
        cx = 0;
        break;
    case '\b':
        if (cx > 0)
            cx--;
        draw_cell(cx, cy, ' ', fg, bg);
        break;
    case '\t':
        do {
            console_putc(' ');
        } while (cx % 4);
        return;
    default:
        /* bytes 128..153 are the box/progress glyphs and arrive as
         * NEGATIVE chars (x86-64 char is signed) - compare unsigned */
        if ((uint8_t)c < 32 && c >= 0)
            break;
        draw_cell(cx, cy, c, fg, bg);
        cx++;
        if (cx >= console_cols()) {
            cx = 0;
            cy++;
        }
        break;
    }
    scroll_if_needed();
}

void console_write(const char *s)
{
    while (*s)
        console_putc(*s++);
}

void console_write_len(const char *s, int n)
{
    for (int i = 0; i < n && s[i]; i++)
        console_putc(s[i]);
}

/* ---- mini printf ------------------------------------------------- */

void kformat(char *out, unsigned long outsz, const char *fmt,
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

void kvprintf(const char *fmt, va_list ap)
{
    char buf[512];
    kformat(buf, sizeof(buf), fmt, ap);
    console_write(buf);
    serial_write(buf);
}

void kprintf(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    kvprintf(fmt, ap);
    va_end(ap);
}

/* ---- cursor ------------------------------------------------------- */

void console_cursor_show(int on)
{
    if (!con_ready)
        return;
    int col = cx, row = cy;
    if (col >= console_cols() || row >= console_rows())
        return;
    int fw = spec()->w;
    int fh = spec()->h;
    if (on)
        fb_rect(col * fw, row * fh + fh / 2, fw, fh / 2, fg);
    else
        fb_rect(col * fw, row * fh, fw, fh, bg);
}

int console_cols(void)
{
    return (int)(fb_width() / spec()->w);
}

int console_rows(void)
{
    return (int)(fb_height() / spec()->h);
}

/* ---- panic ---------------------------------------------------------- */

void console_panic(struct pt_regs *r, const char *reason)
{
    console_clear();
    console_set_color(JCOL_RED, 0x0A0A0A);

    kprintf("\n\n");
    kprintf("     P A N I C   -   J a r O S   K e r n e l\n");
    kprintf("     =======================================\n\n");
    console_set_color(JCOL_GRAY, 0x0A0A0A);
    kprintf("  The kernel hit a CPU exception and has been halted.\n");
    kprintf("  This is a bug in JarOS %s, not a hardware fault.\n\n", JAROS_VERSION_STRING);
    console_set_color(JCOL_AMBER, 0x0A0A0A);
    kprintf("  exception : %lu (%s)\n", (unsigned long)r->int_no, reason);
    kprintf("  error code: 0x%lx\n", (unsigned long)r->err_code);
    kprintf("  RIP       : 0x%016lx   CS : 0x%lx\n",
            (unsigned long)r->rip, (unsigned long)r->cs);
    kprintf("  RFLAGS    : 0x%016lx\n", (unsigned long)r->rflags);
    kprintf("  RSP       : 0x%016lx   SS : 0x%lx\n",
            (unsigned long)r->rsp, (unsigned long)r->ss);
    kprintf("  RAX : 0x%016lx  RBX : 0x%016lx  RCX : 0x%016lx\n",
            (unsigned long)r->rax, (unsigned long)r->rbx,
            (unsigned long)r->rcx);
    kprintf("  RDX : 0x%016lx  RSI : 0x%016lx  RDI : 0x%016lx\n",
            (unsigned long)r->rdx, (unsigned long)r->rsi,
            (unsigned long)r->rdi);
    kprintf("  RBP : 0x%016lx  R8  : 0x%016lx  R9  : 0x%016lx\n",
            (unsigned long)r->rbp, (unsigned long)r->r8,
            (unsigned long)r->r9);
    kprintf("  R10 : 0x%016lx  R11 : 0x%016lx  R12 : 0x%016lx\n",
            (unsigned long)r->r10, (unsigned long)r->r11,
            (unsigned long)r->r12);
    kprintf("  R13 : 0x%016lx  R14 : 0x%016lx  R15 : 0x%016lx\n",
            (unsigned long)r->r13, (unsigned long)r->r14,
            (unsigned long)r->r15);
    console_set_color(JCOL_GRAY, 0x0A0A0A);
    kprintf("\n  System halted. It is safe to power off the machine.\n");
    console_set_color(JCOL_AMBER, 0x0A0A0A);

    /* freeze with cursor off */
    __asm__ volatile("cli");
    for (;;)
        __asm__ volatile("hlt");
}
