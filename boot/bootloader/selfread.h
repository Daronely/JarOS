/*
 * JarOS 0.4.2 - Bootloader self-image reading (install payload).
 *
 * The `install` command in the live shell must be able to write a
 * bootable hard disk with no UEFI services at all (they are gone after
 * ExitBootServices). So before hand-off the bootloader reads its own
 * image file (BOOTX64.EFI) back from the boot filesystem and keeps it
 * in memory; the kernel then has both images and can stamp a complete
 * JarOS boot volume on a blank disk.
 */
#ifndef JAROS_BL_SELFREAD_H
#define JAROS_BL_SELFREAD_H

#include "efi.h"

/*
 * Reads \EFI\BOOT\BOOTX64.EFI (the bootloader itself) from the boot
 * filesystem into a loader-data pool buffer.
 * Returns the buffer and size through the out parameters; the buffer is
 * owned by the caller and must survive until hand-off (never freed).
 */
EFI_STATUS self_read(uint8_t **data, uint64_t *size);
EFI_STATUS boot_file_read(const CHAR16 *path, uint8_t **data, uint64_t *size);

#endif /* JAROS_BL_SELFREAD_H */
