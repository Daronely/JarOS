/*
 * JarOS 0.4.2 - Bootloader system requirements validation.
 */
#ifndef JAROS_BL_REQUIREMENTS_H
#define JAROS_BL_REQUIREMENTS_H

#include "efi.h"
#include "cpuid.h"
#include "hwinfo.h"
#include "memmap.h"

/*
 * Each requirement maps to a real need of the 0.3.0 kernel:
 *   - CPU architecture + long mode: the kernel is 64-bit code
 *   - NX / XD: exploitation hardening; not strictly required
 *   - memory: kernel image + stack + heap + framebuffer bookkeeping
 *   - UEFI boot: the kernel expects a UEFI boot info block
 *   - graphics: the console renders directly into the framebuffer
 *   - kernel image: the ELF must parse and validate
 *
 * CRITICAL failures stop the boot with a diagnostic screen.
 * OPTIONAL failures print [WARN] and boot with reduced capability.
 */
#define REQ_OK    0
#define REQ_WARN  1
#define REQ_FAIL  2

#define REQ_COUNT 7

struct requirement {
    const char *name;
    const char *detail;      /* filled at check time            */
    int status;
    BOOLEAN critical;
};

struct requirements_result {
    struct requirement items[REQ_COUNT];
    int ok_count, warn_count, fail_count;
    BOOLEAN passed;          /* no critical failure             */
};

struct kernel_facts {
    BOOLEAN valid;           /* ELF header set validated          */
    uint64_t memsz;          /* total PT_LOAD memsz               */
    uint64_t min_paddr, max_paddr;
    uint64_t entry;

    /* install payload (0.3.0): the raw file images kept in memory so the
     * kernel's `install` command can write a bootable hard disk */
    uint8_t  *kernel_file;      /* KERNEL.ELF file image (pool)   */
    uint64_t kernel_file_size;
    uint8_t  *self_file;        /* BOOTX64.EFI file image (pool)  */
    uint64_t self_file_size;
};

void requirements_check(struct requirements_result *rr,
                        const struct cpu_info *cpu,
                        const struct hw_info *hw,
                        const struct boot_memory_map *mm,
                        const struct kernel_facts *kf);

#endif /* JAROS_BL_REQUIREMENTS_H */
