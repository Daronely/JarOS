/*
 * JarOS 0.2.0 - Legacy 8259 PIC driver.
 */
#ifndef JAROS_ARCH_PIC_H
#define JAROS_ARCH_PIC_H

#include <stdint.h>

void pic_init(void);
void pic_eoi(int irq);
void pic_set_mask(uint8_t line, int masked);
int pic_isr_is_set(int irq);

#endif /* JAROS_ARCH_PIC_H */
