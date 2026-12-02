#include <stddef.h>
/*
 * JarOS 0.4.1 - Interactive live shell.
 *
 * Line editor with backspace, blinking cursor and history navigation
 * (arrow up/down); everything is real keyboard input decoded by the
 * PS/2 driver. The CPU sleeps (hlt) while waiting for keys.
 */
#include "shell.h"
#include "parser.h"
#include "history.h"
#include "commands.h"
#include "../kernel/console/console.h"
#include "../kernel/drivers/keyboard.h"
#include "../kernel/drivers/serial.h"
#include "../kernel/arch/x86_64/pit.h"
#include "../kernel/mm/pmm.h"
#include "jaros/version.h"

#define LINE_MAX 256
#define BLINK_TICKS 50   /* 50 ticks = 0.5 s at 100 Hz */

/* owned by commands.c, assigned by the shell */
extern struct command_history *shell_hist_ptr;

static struct command_history *hist;
static int hist_nav;    /* history position while navigating */

/* banner card drawn with the embedded box-drawing glyphs (bytes 128+).
 * Fixed 44-column card: fits 64-col terminals (largest font) and up. */
#define CARD_W 44

static void banner_hline(char l, char m, char r)
{
    char buf[CARD_W + 1];
    buf[0] = l;
    for (int i = 1; i < CARD_W - 1; i++)
        buf[i] = m;
    buf[CARD_W - 1] = r;
    buf[CARD_W] = 0;
    console_write(buf);
    console_write("\n");
}

static void banner_row(const char *text, uint32_t color)
{
    console_write_len("\x80", 1);            /* │ left border  */
    console_set_color(color, JCOL_BG);
    kprintf(" %-42s ", text);
    console_set_color(JCOL_AMBER, JCOL_BG);
    console_write_len("\x80", 1);            /* │ right border */
    console_set_color(JCOL_WHITE, JCOL_BG);
    console_write("\n");
}

/* the JarOS logo: one open jam jar (lid off), with the word "JarOS"
 * right next to it. Amber glass, cream label with red jam drawn with
 * the shade glyph (byte 151 = ▓), white wordmark.
 * 46 columns wide - fits 64-col terminals (largest font) and up. */
static void banner_jar(void)
{
    /* the lid, tilted off the jar */
    console_set_color(JCOL_AMBER, JCOL_BG);
    console_write("      ____\n");
    console_write("     /____\\\n");
    console_write("\n");                          /* the open gap */
    /* the jar */
    console_write(" .-~~~~~~~~~~~~-.\n");
    console_write("/                \\\n");
    console_write("|");
    console_set_color(JCOL_WHITE, JCOL_BG);
    console_write("   ~ JarOS ~    ");             /* the label */
    console_set_color(JCOL_AMBER, JCOL_BG);
    console_write("|\n");
    console_write("|  ~~~~~~~~~~~~  |\n");         /* jam surface */
    console_write("|  ");
    console_set_color(JCOL_RED, JCOL_BG);
    console_write("\x97\x97\x97\x97\x97\x97\x97\x97\x97\x97\x97\x97");
    console_set_color(JCOL_AMBER, JCOL_BG);
    console_write("  |\n");
    console_write("|  ");
    console_set_color(JCOL_RED, JCOL_BG);
    console_write("\x97\x97\x97\x97\x97\x97\x97\x97\x97\x97\x97\x97");
    console_set_color(JCOL_AMBER, JCOL_BG);
    console_write("  |\n");
    console_write("|________________|\n");
    console_write(" \\______________/\n");
    /* the wordmark right next to the jar */
    console_write("\n");
    console_set_color(JCOL_WHITE, JCOL_BG);
    console_write("        J a r O S\n");
    console_set_color(JCOL_GRAY, JCOL_BG);
    console_write("   a tiny OS in an open jar\n");
    console_set_color(JCOL_WHITE, JCOL_BG);
}

static void banner(void)
{
    console_clear();
    console_write("\n");

    banner_jar();
    console_write("\n");

    console_set_color(JCOL_AMBER, JCOL_BG);
    banner_hline('\x82', '\x80', '\x83');    /* ┌ ─ ┐ */
    banner_row("J A R O S   L I V E   S Y S T E M", JCOL_AMBER);
    {
        char mid[80];
        int n = 0;
        const char *v = JAROS_VERSION_STRING;
        const char *c = JAROS_CODENAME;
        for (const char *p = "version "; *p; p++) mid[n++] = *p;
        for (const char *p = v; *p; p++) mid[n++] = *p;
        mid[n++] = ' '; mid[n++] = ' ';
        mid[n++] = '"'; mid[n++] = '"';
        for (const char *p = c; *p; p++) mid[n++] = *p;
        mid[n++] = '"';
        mid[n] = 0;
        banner_row(mid, JCOL_WHITE);
    }
    banner_hline('\x84', '\x80', '\x85');    /* └ ─ ┘ */

    console_write("\n");
    console_set_color(JCOL_GRAY, JCOL_BG);
    console_write("Welcome to JarOS - a small, professional OS you fully control.\n\n");
    console_write("  'help'       command reference\n");
    console_write("  'install'    put JarOS on this machine's hard disk\n");
    console_write("  'br' / 'sr'  bigger / smaller terminal font\n\n");
    console_set_color(JCOL_WHITE, JCOL_BG);
}

void shell_print_prompt(void)
{
    console_set_color(JCOL_AMBER, JCOL_BG);
    console_write("jaros@live");
    console_set_color(JCOL_GRAY, JCOL_BG);
    console_write(":~$ ");
    console_set_color(JCOL_WHITE, JCOL_BG);
}

/* redraw the editable part of the line at the current cursor position */
static void redraw_input(const char *buf, int pos)
{
    (void)pos;
    console_write(buf);
}

/* erase the visible input line back to its start (cursor is at its end) */
static void erase_input(int shown)
{
    for (int i = 0; i < shown; i++)
        console_putc('\b');
}

void shell_run(void)
{
    char line[LINE_MAX];
    char prev[LINE_MAX];
    char *argv[JAROS_MAX_ARGS + 1];
    uint64_t last_blink = 0;
    int blink_on = 0;
    int cursor_off_col;

    hist = (struct command_history *)pmm_alloc(sizeof(struct command_history));
    if (!hist) {
        static struct command_history static_hist;
        hist = &static_hist;
        klog("[shell] WARNING: history fell back to static buffer\n");
    }
    history_init(hist);
    shell_hist_ptr = hist;   /* visible to the `history` command */

    banner();
    klog("[shell] ready - interactive prompt is up\n");

    for (;;) {
        int len = 0;
        int shown = 0;
        int hist_saved = 0;
        prev[0] = 0;
        hist_nav = 0;

        shell_print_prompt();
        cursor_off_col = -1;

        for (;;) {
            /* blink while idle */
            uint64_t now = pit_ticks();
            if (now - last_blink >= BLINK_TICKS) {
                last_blink = now;
                blink_on = !blink_on;
                console_cursor_show(blink_on);
                if (blink_on)
                    cursor_off_col = -2;   /* remember it is drawn */
            }

            if (!kbd_available()) {
                __asm__ volatile("hlt");   /* sleep until an interrupt */
                continue;
            }

            /* hide cursor before touching the line */
            if (blink_on) {
                console_cursor_show(0);
                blink_on = 0;
                cursor_off_col = -1;
            }

            int k = kbd_getkey();
            if (k == -127)
                continue;    /* spurious wake */
            if (k == '\n') {
                if (cursor_off_col == -2)
                    console_cursor_show(0);
                console_putc('\n');
                break;
            }
            if (k == '\b') {
                if (len > 0) {
                    console_putc('\b');
                    len--;
                    shown--;
                    line[len] = 0;
                }
                continue;
            }
            if (k == KKEY_UP || k == KKEY_DOWN) {
                const char *h = NULL;
                if (k == KKEY_UP) {
                    if (hist_nav < history_count(hist) &&
                        hist_nav < JAROS_HISTORY_MAX)
                        hist_nav++;
                    h = history_get(hist, hist_nav - 1);
                } else {
                    if (hist_nav > 0)
                        hist_nav--;
                    h = hist_nav > 0 ? history_get(hist, hist_nav - 1) : NULL;
                }
                if (!hist_saved) {
                    for (int i = 0; i < len; i++)
                        prev[i] = line[i];
                    prev[len] = 0;
                    hist_saved = 1;
                }
                erase_input(shown);
                shown = 0;
                len = 0;
                line[0] = 0;
                const char *src = h ? h : prev;
                if (src && src[0]) {
                    while (src[shown] && shown < LINE_MAX - 1) {
                        line[shown] = src[shown];
                        shown++;
                    }
                    line[shown] = 0;
                    len = shown;
                    redraw_input(line, 0);
                }
                continue;
            }
            if (k < 0)
                continue;    /* other special keys unused by the line editor */
            if (k == '\r')
                continue;
            if (k == '\t')
                k = ' ';
            if (len < LINE_MAX - 1) {
                line[len++] = (char)k;
                line[len] = 0;
                shown++;
                console_putc((char)k);
            }
        }

        line[len] = 0;

        if (len > 0)
            klog("[shell] exec: %s\n", line);

        history_push(hist, line);

        int argc = parse_line(line, argv, JAROS_MAX_ARGS);
        if (argc == 0)
            continue;

        commands_dispatch(argc, argv, line);
    }
}
