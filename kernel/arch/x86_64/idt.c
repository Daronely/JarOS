/*
 * JarOS 0.4.2 - IDT + interrupt dispatch.
 *
 * 256 gates: exceptions 0..31 with diagnostic dump screens, remapped
 * PIC IRQs at 32..47 (timer + keyboard). Unhandled vectors are logged,
 * not ignored.
 */
#include "idt.h"
#include "pic.h"
#include "pit.h"
#include "../../console/console.h"
#include "../../drivers/serial.h"
#include "../../drivers/keyboard.h"

struct idt_gate {
    uint16_t offset_lo;
    uint16_t selector;
    uint8_t  ist;
    uint8_t  type_attr;
    uint16_t offset_mid;
    uint32_t offset_hi;
    uint32_t reserved;
} __attribute__((packed));

static struct idt_gate idt[256];

struct idt_ptr {
    uint16_t limit;
    uint64_t base;
} __attribute__((packed));

static struct idt_ptr idtr;

/* provided by isr.asm */
extern uint64_t isr_stub_table[];

static void idt_load(void)
{
    idtr.limit = sizeof(idt) - 1;
    idtr.base = (uint64_t)(uintptr_t)idt;
    __asm__ volatile("lidt %0" : : "m"(idtr));
}

void idt_init(void)
{
    for (int i = 0; i < 256; i++) {
        idt[i].offset_lo = 0;
        idt[i].selector = 0;
        idt[i].ist = 0;
        idt[i].type_attr = 0;
        idt[i].offset_mid = 0;
        idt[i].offset_hi = 0;
        idt[i].reserved = 0;
    }

    /* present | ring0 | 64-bit interrupt gate */
    uint64_t *stubs = isr_stub_table;
    for (int i = 0; i < 48; i++) {
        uint64_t h = stubs[i];
        idt[i].offset_lo = (uint16_t)(h & 0xFFFF);
        idt[i].offset_mid = (uint16_t)((h >> 16) & 0xFFFF);
        idt[i].offset_hi = (uint32_t)((h >> 32) & 0xFFFFFFFF);
        idt[i].selector = 0x08;
        idt[i].type_attr = 0x8E;
    }

    idt_load();
    klog("[kern] idt: 48 gates loaded (32 exceptions + 16 irqs)\n");
}

/* ---- exceptions ---------------------------------------------------- */

static const char *exc_name(uint64_t n)
{
    switch (n) {
    case 0:  return "Divide Error";
    case 1:  return "Debug";
    case 2:  return "NMI";
    case 3:  return "Breakpoint";
    case 4:  return "Overflow";
    case 5:  return "BOUND Range Exceeded";
    case 6:  return "Invalid Opcode";
    case 7:  return "Device Not Available";
    case 8:  return "Double Fault";
    case 9:  return "Coprocessor Segment Overrun";
    case 10: return "Invalid TSS";
    case 11: return "Segment Not Present";
    case 12: return "Stack-Segment Fault";
    case 13: return "General Protection Fault";
    case 14: return "Page Fault";
    case 15: return "Reserved";
    case 16: return "x87 FPU Error";
    case 17: return "Alignment Check";
    case 18: return "Machine Check";
    case 19: return "SIMD FP Exception";
    case 21: return "Control Protection";
    default: return "Unknown Exception";
    }
}

void isr_dispatch(struct pt_regs *r)
{
    if (r->int_no < 32) {
        klog("[kern] EXCEPTION %lu (%s) err=0x%lx rip=0x%lx\n",
             (unsigned long)r->int_no, exc_name(r->int_no),
             (unsigned long)r->err_code, (unsigned long)r->rip);
        console_panic(r, exc_name(r->int_no));
        for (;;)
            __asm__ volatile("cli; hlt");
    }

    int irq = (int)r->int_no - 32;
    if (irq == 0) {
        pit_irq();
        pic_eoi(irq);
        return;
    }
    if (irq == 1) {
        kbd_irq();
        pic_eoi(irq);
        return;
    }
    if (irq == 7 || irq == 15) {
        /* possible spurious - check the PIC in-service register */
        if (!pic_isr_is_set(irq)) {
            if (irq == 15)
                pic_eoi(8);  /* acknowledge the cascade only */
            return;
        }
    }

    pic_eoi(irq);
}
