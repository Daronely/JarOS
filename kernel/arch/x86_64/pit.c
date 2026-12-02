/*
 * JarOS 0.4.1 - Programmable Interval Timer (100 Hz).
 *
 * The kernel uptime, the blinking cursor and all future time based
 * scheduling derive from this tick counter.
 */
#include "pit.h"

static inline void outb(uint16_t port, uint8_t v)
{
    __asm__ volatile("outb %0, %1" : : "a"(v), "Nd"(port));
}

static volatile uint64_t ticks;

/* 1193182 Hz / 11932 = 100.0015 Hz */
#define PIT_DIVISOR 11932

void pit_init(void)
{
    outb(0x43, 0x36);                    /* ch0, lobyte/hibyte, mode 3 */
    outb(0x40, (uint8_t)(PIT_DIVISOR & 0xFF));
    outb(0x40, (uint8_t)(PIT_DIVISOR >> 8));
    ticks = 0;
}

void pit_irq(void)
{
    ticks++;
}

uint64_t pit_ticks(void)
{
    return ticks;
}
