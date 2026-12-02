/*
 * JarOS 0.4.1 - Kernel C entry.
 *
 * Boot order (documented in docs/ARCHITECTURE.md):
 *   1. validate the boot protocol (magic + version)
 *   2. console over the framebuffer (so every later failure is visible)
 *   3. IDT + PIC remap + PIT (100 Hz) + PS/2 keyboard
 *   4. physical memory manager from the UEFI memory map
 *   5. power management (EFI runtime reset + ACPI fallback)
 *   6. enable interrupts and start the interactive live shell
 */
#include "kernel.h"
#include <stdint.h>
#include "../arch/x86_64/idt.h"
#include "../arch/x86_64/pic.h"
#include "../arch/x86_64/pit.h"
#include "../arch/x86_64/rtc.h"
#include "../arch/x86_64/power.h"
#include "../console/console.h"
#include "../drivers/serial.h"
#include "../drivers/keyboard.h"
#include "../mm/pmm.h"
#include "../../shell/shell.h"

struct jaros_boot_info *g_boot_info;

void kmain(struct jaros_boot_info *bi)
{
    /* the framebuffer console is not up yet - serial only */
    serial_write("\nJAROS KERNEL " JAROS_VERSION_STRING " (x86-64, bare metal)\n");

    /* 1 - protocol validation */
    if (bi->magic != JAROS_BOOT_MAGIC ||
        bi->protocol_version != JAROS_BOOT_PROTOCOL_VERSION) {
        klog("[kern] FATAL: invalid boot info magic/version (0x%llx v%u)\n",
             bi->magic, bi->protocol_version);
        for (;;)
            __asm__ volatile("cli; hlt");
    }
    g_boot_info = bi;
    klog("[kern] boot protocol OK (magic + version %u)\n",
         bi->protocol_version);

    /* 2 - console */
    if (console_init(bi) != 0) {
        klog("[kern] FATAL: unusable framebuffer configuration\n");
        for (;;)
            __asm__ volatile("cli; hlt");
    }
    klog("[kern] console: %ux%u linear framebuffer, %d cols x %d rows\n",
         bi->fb_width, bi->fb_height, console_cols(), console_rows());

    /* 3 - interrupt infrastructure */
    pic_init();
    idt_init();
    pit_init();
    kbd_init();

    /* 4 - memory */
    if (pmm_init(bi) != 0) {
        kprintf("JAROS FATAL: no usable memory region found - halted.\n");
        klog("[kern] FATAL: pmm_init failed\n");
        for (;;)
            __asm__ volatile("cli; hlt");
    }

    /* 5 - power + time */
    power_init(bi);
    {
        struct rtc_time t;
        if (rtc_read(&t))
            klog("[kern] rtc: %u-%02u-%02u %02u:%02u:%02u\n",
                 t.year, t.month, t.day, t.hour, t.minute, t.second);
        else
            klog("[kern] rtc: no valid time source\n");
    }

    /* 6 - go live */
    __asm__ volatile("sti");
    klog("[kern] interrupts enabled - entering live shell\n");

    shell_run();

    /* the shell never returns; trap defensively */
    kprintf("\nJAROS KERNEL: shell exited - halting.\n");
    klog("[kern] FATAL: shell_run returned\n");
    for (;;)
        __asm__ volatile("cli; hlt");
}
