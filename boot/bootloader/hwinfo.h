/*
 * JarOS 0.4.2 - Bootloader hardware detection.
 */
#ifndef JAROS_BL_HWINFO_H
#define JAROS_BL_HWINFO_H

#include "efi.h"

struct graphics_info {
    BOOLEAN  available;
    uint32_t mode;          /* selected GOP mode number         */
    uint32_t width;
    uint32_t height;
    uint32_t pitch;         /* bytes per scan line               */
    uint32_t bpp;           /* 32                                */
    uint32_t format;        /* JAROS_FB_* normalised             */
    uint32_t rmask, gmask, bmask;
    EFI_PHYSICAL_ADDRESS fb_addr;
    uint64_t fb_size;
};

struct hw_info {
    /* firmware */
    uint32_t efi_revision;
    char     fw_vendor[64];
    uint8_t  secure_boot;    /* 0 = off, 1 = on, 2 = unknown */
    EFI_TIME boot_time;
    BOOLEAN  time_valid;

    /* graphics */
    struct graphics_info gfx;

    /* storage */
    uint32_t block_io_devices;
    char     boot_dev_desc[96];
    uint32_t boot_block_size;
    uint64_t boot_last_lba;

    /* ACPI */
    EFI_PHYSICAL_ADDRESS rsdp_addr;
    BOOLEAN rsdp_v2;
};

/* Detect everything. Must be called after context is initialised. */
void hwinfo_detect(struct hw_info *hw, EFI_LOADED_IMAGE_PROTOCOL *li);

/* Select and switch to the best GOP mode. Returns success/failure. */
EFI_STATUS hwinfo_init_graphics(struct hw_info *hw);

const char *hwinfo_gfx_format_name(uint32_t fmt);

#endif /* JAROS_BL_HWINFO_H */
