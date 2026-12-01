#include <stdint.h>
/*
 * JarOS 0.3.0 - PS/2 keyboard driver (interrupt driven).
 *
 * The i8042 controller is initialised by the kernel (translation enabled
 * so we get classic set-1 scancodes), IRQ1 pushes decoded keys into a
 * ring buffer, and the shell reads from it.
 */
#include "keyboard.h"
#include "serial.h"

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

#define PS2_DATA 0x60
#define PS2_STAT 0x64
#define PS2_CMD  0x64

#define KBD_RING 128

static volatile int ring[KBD_RING];
static volatile int rhead = 0, rtail = 0;

static int shift_l, shift_r, ctrl, capslock;
static int ext_e0;      /* next scancode is E0-prefixed */

/* set-1 scancode -> ASCII, unshifted / shifted */
static const char map_lo[128] = {
    0, 27, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', '\b',
    '\t', 'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', '\n',
    0, 'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`',
    0, '\\', 'z', 'x', 'c', 'v', 'b', 'n', 'm', ',', '.', '/', 0,
    '*', 0, ' ', 0,
};

static const char map_hi[128] = {
    0, 27, '!', '@', '#', '$', '%', '^', '&', '*', '(', ')', '_', '+', '\b',
    '\t', 'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', '{', '}', '\n',
    0, 'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', ':', '"', '~',
    0, '|', 'Z', 'X', 'C', 'V', 'B', 'N', 'M', '<', '>', '?', 0,
    '*', 0, ' ', 0,
};

static void push(int key)
{
    int next = (rhead + 1) % KBD_RING;
    if (next == rtail)
        return;    /* full - drop */
    ring[rhead] = key;
    rhead = next;
}

void kbd_irq(void)
{
    uint8_t status;
    while ((status = inb(PS2_STAT)) & 1) {
        uint8_t sc = inb(PS2_DATA);
        int release = sc & 0x80;
        uint8_t code = sc & 0x7F;
        int ext = ext_e0;
        ext_e0 = 0;

        if (sc == 0xE0) {
            ext_e0 = 1;
            continue;
        }

        /* modifier tracking */
        if (code == 0x2A && !ext) { shift_l = !release; continue; }
        if (code == 0x36 && !ext) { shift_r = !release; continue; }
        if (code == 0x1D && !ext) { ctrl = !release; continue; }
        if (code == 0x3A && !ext && !release) { capslock = !capslock; continue; }

        if (release) {
            /* ignore key releases except E0 state handled above */
            continue;
        }

        if (ext) {
            switch (code) {
            case 0x48: push(KKEY_UP); return;
            case 0x50: push(KKEY_DOWN); return;
            case 0x4B: push(KKEY_LEFT); return;
            case 0x4D: push(KKEY_RIGHT); return;
            case 0x47: push(KKEY_HOME); return;
            case 0x4F: push(KKEY_END); return;
            case 0x53: push(KKEY_DELETE); return;
            case 0x1C: push('\n'); return;   /* keypad enter */
            case 0x35: push('/'); return;   /* keypad slash  */
            default: return;
            }
        }

        if (code >= 128)
            return;

        char c = (shift_l || shift_r) ? map_hi[code] : map_lo[code];
        if (c == 0)
            return;

        if (capslock && c >= 'a' && c <= 'z')
            c = (char)(c - 'a' + 'A');
        else if (capslock && c >= 'A' && c <= 'Z')
            c = (char)(c - 'A' + 'a');
        else if (capslock && (shift_l || shift_r)) {
            /* shifted+capslock: shifted already applied above */
        }

        /* Ctrl+key -> control codes (Ctrl+C = ETX etc.) */
        if (ctrl && c >= 'a' && c <= 'z')
            c = (char)(c - 'a' + 1);
        else if (ctrl && c >= 'A' && c <= 'Z')
            c = (char)(c - 'A' + 1);

        push(c);
    }
}

int kbd_available(void)
{
    return rhead != rtail;
}

int kbd_getkey(void)
{
    if (rtail == rhead) {
        __asm__ volatile("hlt");   /* an interrupt will wake us */
        return -127;               /* spurious wake - poll again */
    }
    int k = ring[rtail];
    rtail = (rtail + 1) % KBD_RING;
    return k;
}

/* wait for the input buffer to clear (with bounded timeout) */
static int wait_in(void)
{
    for (int i = 0; i < 100000; i++)
        if (!(inb(PS2_STAT) & 2))
            return 1;
    return 0;
}

/* wait for the output buffer to fill (with bounded timeout) */
static int wait_out(void)
{
    for (int i = 0; i < 1000000; i++)
        if (inb(PS2_STAT) & 1)
            return 1;
    return 0;
}

void kbd_init(void)
{
    /* flush pending bytes from the output buffer */
    while (inb(PS2_STAT) & 1)
        (void)inb(PS2_DATA);

    /* controller self test */
    int ok = 1;
    if (wait_in()) {
        outb(PS2_CMD, 0xAA);
        if (wait_out() && inb(PS2_DATA) != 0x55) {
            klog("[kern] ps2: controller self-test FAILED (continuing)\n");
            ok = 0;
        }
    }

    /* first port test */
    if (ok && wait_in()) {
        outb(PS2_CMD, 0xAB);
        if (wait_out() && inb(PS2_DATA) != 0x00)
            klog("[kern] ps2: first port test failed (continuing)\n");
    }

    /* enable first port */
    if (wait_in())
        outb(PS2_CMD, 0xAE);

    /* config: enable port-1 interrupts, keep translation (set-1 codes) */
    if (wait_in()) {
        outb(PS2_CMD, 0x20);
        uint8_t cfg = 0;
        if (wait_out())
            cfg = inb(PS2_DATA);
        cfg |= 0x01;   /* port 1 interrupt */
        cfg |= 0x40;   /* translation */
        cfg &= (uint8_t)~0x10;  /* enable clock */
        if (wait_in()) {
            outb(PS2_CMD, 0x60);
            wait_in();
            outb(PS2_DATA, cfg);
        }
    }

    /* drain anything the reconfiguration produced */
    while (inb(PS2_STAT) & 1)
        (void)inb(PS2_DATA);

    klog("[kern] ps2: keyboard initialised (irq1)\n");
}
