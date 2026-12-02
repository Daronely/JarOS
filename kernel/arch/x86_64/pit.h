/*
 * JarOS 0.4.2 - Programmable Interval Timer (100 Hz).
 */
#ifndef JAROS_ARCH_PIT_H
#define JAROS_ARCH_PIT_H

#include <stdint.h>

void pit_init(void);
void pit_irq(void);
uint64_t pit_ticks(void);

#endif /* JAROS_ARCH_PIT_H */
