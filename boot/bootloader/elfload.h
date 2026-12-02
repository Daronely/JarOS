/*
 * JarOS 0.4.1 - Bootloader ELF64 kernel loading.
 */
#ifndef JAROS_BL_ELFLOAD_H
#define JAROS_BL_ELFLOAD_H

#include "efi.h"

/*
 * Reads and validates the JarOS kernel (a static ELF64 ET_EXEC image
 * linked at a fixed physical address) from the boot filesystem.
 * Nothing is loaded into its final place until elf_load().
 */
struct kernel_image {
    uint8_t  *file;         /* whole file, pool buffer        */
    uint64_t file_size;
    uint64_t entry;         /* physical entry point            */
    uint64_t min_paddr;     /* lowest PT_LOAD p_paddr           */
    uint64_t max_paddr;     /* highest p_paddr + memsz          */
    uint64_t total_memsz;
    int      load_count;    /* number of PT_LOAD segments       */
};

/* Locate + read \EFI\BOOT\KERNEL.ELF from the boot device. */
EFI_STATUS elf_read(struct kernel_image *k, EFI_HANDLE device);

/* Validate the ELF64 header set (magic, class, machine, type, phdrs). */
EFI_STATUS elf_validate(const struct kernel_image *k);

/* Fill entry/min/max/memsz facts from the (already validated) file. */
void elf_fill_facts(struct kernel_image *k);

/* Load all PT_LOAD segments at their physical addresses. */
EFI_STATUS elf_load(const struct kernel_image *k);

void elf_free(struct kernel_image *k);

#endif /* JAROS_BL_ELFLOAD_H */
