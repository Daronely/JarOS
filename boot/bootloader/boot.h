/*
 * JarOS 0.3.0 - Bootloader to kernel hand-off.
 */
#ifndef JAROS_BL_BOOT_H
#define JAROS_BL_BOOT_H

#include "efi.h"
#include "cpuid.h"
#include "hwinfo.h"
#include "memmap.h"
#include "elfload.h"
#include "requirements.h"

/* Fill the boot info block, allocate the kernel stack, take a fresh
 * memory map, exit boot services and jump into the kernel. */
EFI_STATUS boot_handoff(const struct cpu_info *cpu,
                        const struct hw_info *hw,
                        const struct kernel_facts *kf);

#endif /* JAROS_BL_BOOT_H */
