/*
 * JarOS 0.3.0 - Bootloader global UEFI context.
 */
#ifndef JAROS_BL_CONTEXT_H
#define JAROS_BL_CONTEXT_H

#include "efi.h"

extern EFI_HANDLE           gImageHandle;
extern EFI_SYSTEM_TABLE    *gST;
extern EFI_BOOT_SERVICES   *gBS;
extern EFI_RUNTIME_SERVICES *gRT;

#endif /* JAROS_BL_CONTEXT_H */
