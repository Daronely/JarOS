/*
 * JarOS 0.4.2 - Interrupt infrastructure.
 */
#ifndef JAROS_ARCH_IDT_H
#define JAROS_ARCH_IDT_H

#include <stdint.h>

/* register frame pushed by kernel/arch/x86_64/isr.asm */
struct pt_regs {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t rbp, rdi, rsi, rdx, rcx, rbx, rax;
    uint64_t int_no, err_code;
    uint64_t rip, cs, rflags, rsp, ss;
};

void idt_init(void);
void isr_dispatch(struct pt_regs *r);

/* remap + program the legacy 8259 PIC */
void pic_init(void);
void pic_eoi(int irq);
void pic_set_mask(uint8_t line, int masked);

/* programmable interval timer (100 Hz) */
void pit_init(void);
uint64_t pit_ticks(void);

#endif /* JAROS_ARCH_IDT_H */
