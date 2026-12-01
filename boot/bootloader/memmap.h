/*
 * JarOS 0.3.0 - Bootloader UEFI memory map acquisition.
 */
#ifndef JAROS_BL_MEMMAP_H
#define JAROS_BL_MEMMAP_H

#include "efi.h"

struct boot_memory_map {
    EFI_MEMORY_DESCRIPTOR *buf;
    UINTN   size;          /* bytes of map data                      */
    UINTN   desc_size;     /* bytes per descriptor                    */
    UINTN   map_key;       /* key for ExitBootServices                */
    uint32_t version;
    UINTN   entries;
    uint64_t total_bytes;   /* all RAM covered by the map              */
    uint64_t usable_bytes; /* EfiConventionalMemory, total            */
};

EFI_STATUS memmap_acquire(struct boot_memory_map *mm);

const char *memmap_type_name(uint32_t type);

#endif /* JAROS_BL_MEMMAP_H */
