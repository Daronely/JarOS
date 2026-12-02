/*
 * JarOS 0.4.2 - Bootloader UEFI memory map acquisition.
 *
 * The map is fetched into a static buffer so the query itself never
 * allocates memory (which would invalidate the map key).
 */
#include "memmap.h"
#include "context.h"

#define MEMMAP_MAX_BYTES (256 * 1024)

static EFI_MEMORY_DESCRIPTOR mm_buf[MEMMAP_MAX_BYTES / 40];

EFI_STATUS memmap_acquire(struct boot_memory_map *mm)
{
    EFI_STATUS status;
    UINTN size = sizeof(mm_buf);

    mm->buf = mm_buf;
    mm->size = 0;
    mm->entries = 0;
    mm->total_bytes = 0;
    mm->usable_bytes = 0;

    status = gBS->GetMemoryMap(&size, mm_buf, &mm->map_key,
                               &mm->desc_size, &mm->version);
    if (EFI_ERROR(status))
        return status;

    if (mm->desc_size == 0)
        return EFI_DEVICE_ERROR;

    mm->size = size - (size % mm->desc_size);
    mm->entries = mm->size / mm->desc_size;

    for (UINTN i = 0; i < mm->entries; i++) {
        EFI_MEMORY_DESCRIPTOR *d = (EFI_MEMORY_DESCRIPTOR *)
            ((uint8_t *)mm->buf + i * mm->desc_size);
        uint64_t bytes = d->NumberOfPages * 4096ULL;
        /* "total memory" means RAM; the firmware's MMIO holes cover many
         * GiB of PCI address space and are not memory */
        if (d->Type != EFI_MEMORY_MAPPED_IO &&
            d->Type != EFI_MEMORY_MAPPED_IO_PORT_SPACE)
            mm->total_bytes += bytes;
        if (d->Type == EFI_CONVENTIONAL_MEMORY)
            mm->usable_bytes += bytes;
    }
    return EFI_SUCCESS;
}

const char *memmap_type_name(uint32_t type)
{
    switch (type) {
    case EFI_RESERVED_MEMORY_TYPE:      return "Reserved";
    case EFI_LOADER_CODE:               return "LoaderCode";
    case EFI_LOADER_DATA:               return "LoaderData";
    case EFI_BOOT_SERVICES_CODE:        return "BootServicesCode";
    case EFI_BOOT_SERVICES_DATA:        return "BootServicesData";
    case EFI_RUNTIME_SERVICES_CODE:     return "RuntimeServicesCode";
    case EFI_RUNTIME_SERVICES_DATA:     return "RuntimeServicesData";
    case EFI_CONVENTIONAL_MEMORY:       return "Usable";
    case EFI_UNUSABLE_MEMORY:           return "Unusable";
    case EFI_ACPI_RECLAIM_MEMORY:       return "ACPIReclaim";
    case EFI_ACPI_MEMORY_NVS:           return "ACPINVS";
    case EFI_MEMORY_MAPPED_IO:          return "MMIO";
    case EFI_MEMORY_MAPPED_IO_PORT_SPACE: return "MMIOPort";
    case EFI_PAL_CODE:                  return "PALCode";
    case EFI_PERSISTENT_MEMORY:         return "Persistent";
    default:                            return "Unknown";
    }
}
