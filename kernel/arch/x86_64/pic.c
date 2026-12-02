/*
 * JarOS 0.4.2 - Legacy 8259 PIC driver.
 *
 * Remapped to vectors 32..47 so IRQs do not collide with CPU exceptions.
 * Everything except the timer (IRQ0) and the keyboard (IRQ1) is masked.
 */
#include "pic.h"

#define PIC1_CMD 0x20
#define PIC1_DATA 0x21
#define PIC2_CMD 0xA0
#define PIC2_DATA 0xA1

#define IRQ_OFFSET 32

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

void pic_init(void)
{
    /* ICW1: init, cascade, ICW4 needed */
    outb(PIC1_CMD, 0x11);
    outb(PIC2_CMD, 0x11);
    /* ICW2: vector offsets */
    outb(PIC1_DATA, IRQ_OFFSET);
    outb(PIC2_DATA, IRQ_OFFSET + 8);
    /* ICW3: slave on IRQ2 */
    outb(PIC1_DATA, 0x04);
    outb(PIC2_DATA, 0x02);
    /* ICW4: 8086 mode */
    outb(PIC1_DATA, 0x01);
    outb(PIC2_DATA, 0x01);

    /* mask everything except timer + keyboard */
    outb(PIC1_DATA, (uint8_t)~0x03);
    outb(PIC2_DATA, (uint8_t)~0x00);
}

void pic_set_mask(uint8_t line, int masked)
{
    uint16_t port = line < 8 ? PIC1_DATA : PIC2_DATA;
    uint8_t bit = (uint8_t)(1u << (line & 7));
    uint8_t m = inb(port);
    if (masked)
        m |= bit;
    else
        m &= (uint8_t)~bit;
    outb(port, m);
}

void pic_eoi(int irq)
{
    if (irq >= 8)
        outb(PIC2_CMD, 0x20);
    outb(PIC1_CMD, 0x20);
}

int pic_isr_is_set(int irq)
{
    outb(irq >= 8 ? PIC2_CMD : PIC1_CMD, 0x0B);  /* read ISR */
    uint8_t v = inb(irq >= 8 ? PIC2_CMD : PIC1_CMD);
    return (v >> (irq & 7)) & 1;
}
