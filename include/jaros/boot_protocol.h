/*
 * JarOS 0.4.2 - Boot protocol shared between the custom UEFI bootloader
 * and the JarOS kernel.
 *
 * Hand-off contract (documented in docs/BOOT_PROTOCOL.md):
 *
 *   The bootloader calls the kernel entry point with:
 *
 *     RDI = physical address of `struct jaros_boot_info`
 *     RSI = 0
 *     RDX = 0
 *     RCX = 0
 *     R8  = 0
 *     R9  = 0
 *     RBP = 0
 *     RSP = top of a private, 16-byte aligned kernel stack
 *     IF  = 0 (interrupts disabled)
 *
 *   CS/DS/ES/SS refer to a flat, 64-bit GDT (the firmware GDT is still
 *   installed; the kernel immediately installs its own).
 *
 *   Only one thread of execution exists. UEFI Boot Services have been
 *   exited; the kernel owns the machine.
 */
#ifndef JAROS_BOOT_PROTOCOL_H
#define JAROS_BOOT_PROTOCOL_H

#include <stdint.h>
#include "jaros/version.h"

/*
 * Magic: ASCII "JAROSB01" little-endian (0x3142534F5352414A).
 * The kernel verifies this field first and refuses to boot on mismatch.
 */
#define JAROS_BOOT_MAGIC 0x3142534F5352414AULL

#define JAROS_BOOT_PROTOCOL_VERSION 1   /* + BIOS boot + 4-file payload   */

/* install file kinds */
#define JAROS_FILE_BOOTLOADER 1   /* BOOTX64.EFI - the UEFI loader      */
#define JAROS_FILE_KERNEL     2   /* KERNEL.ELF - the JarOS kernel      */
#define JAROS_FILE_BIOS_STAGE2 3  /* STAGE2.BIN - BIOS loader stage 2   */
#define JAROS_FILE_BIOS_MBR   4   /* MBRCODE.BIN - BIOS MBR boot code   */

/* flags */
#define JAROS_BOOT_F_SECURE_BOOT      (1u << 0) /* secure boot reported ON   */
#define JAROS_BOOT_F_SECURE_BOOT_UNK  (1u << 1) /* secure boot unknown       */
#define JAROS_BOOT_F_RSDP_V2          (1u << 2) /* ACPI 2.0+ (XSDT)          */
#define JAROS_BOOT_F_TIME_VALID       (1u << 3) /* EFI GetTime succeeded     */
#define JAROS_BOOT_F_EXITED_BS        (1u << 4) /* ExitBootServices called   */
#define JAROS_BOOT_F_BOOT_FILES       (1u << 5) /* loader/kernel files mapped */
#define JAROS_BOOT_F_BIOS_BOOT        (1u << 6) /* 16-bit BIOS (CSM) boot    */

/* the files the `install` command writes to the hard disk (they are held
 * in memory by the bootloader and handed to the kernel through these
 * pointers) */
#define JAROS_INSTALL_MAX 4

/* install payload slot: one loadable file image */
struct jaros_install_file {
    uint64_t addr;          /* physical memory of the file image   */
    uint64_t size;          /* size in bytes                       */
    uint8_t  kind;          /* JAROS_FILE_*                       */
    uint8_t  _pad[7];
    char     name[24];      /* on-disk name, e.g. "BOOTX64.EFI"   */
} __attribute__((packed));

/* framebuffer format codes (normalised by the bootloader) */
#define JAROS_FB_RGBX 0  /* [31:24]R [23:16]G [15:8]B [7:0]X */
#define JAROS_FB_BGRX 1  /* [31:24]B [23:16]G [15:8]R [7:0]X */
#define JAROS_FB_MASK 2  /* per-channel masks given below    */

/* UEFI memory descriptor (identical layout to EFI_MEMORY_DESCRIPTOR) */
struct jaros_memory_descriptor {
    uint32_t type;
    uint32_t pad;
    uint64_t physical_start;
    uint64_t virtual_start;
    uint64_t page_count;
    uint64_t attribute;
};

/* the memory types the kernel cares about (subset of EFI_MEMORY_TYPE) */
#define JAROS_MEM_USABLE    7   /* EfiConventionalMemory */
#define JAROS_MEM_RESERVED 10   /* EfiACPIMemoryNVS     */
#define JAROS_MEM_ACPI      9   /* EfiACPIReclaimMemory */

struct jaros_boot_info {
    /* identity ------------------------------------------------------ */
    uint64_t magic;
    uint32_t protocol_version;
    uint32_t flags;

    /* firmware ------------------------------------------------------- */
    uint32_t efi_revision;          /* EFI_SYSTEM_TABLE.Hdr.Revision   */
    char     fw_vendor[64];          /* ASCII copy of FirmwareVendor    */
    uint8_t  boot_mode_uefi;         /* 1 = UEFI (this loader is UEFI)  */
    uint8_t  secure_boot;            /* 0 = off, 1 = on, 2 = unknown    */
    uint8_t  _pad0[6];

    /* CPU ------------------------------------------------------------ */
    char     cpu_vendor[16];         /* CPUID leaf 0                    */
    char     cpu_brand[49];          /* CPUID leaves 0x80000002..04     */
    uint32_t cpu_family;
    uint32_t cpu_model;
    uint32_t cpu_stepping;
    uint32_t cpu_logical_processors; /* CPUID leaf 0xB (x2APIC/HT)      */
    uint32_t cpu_feat_edx1;          /* CPUID(1).EDX                    */
    uint32_t cpu_feat_ecx1;          /* CPUID(1).ECX                    */
    uint32_t cpu_feat_edx81;         /* CPUID(0x80000001).EDX (LM, NX)  */

    /* UEFI memory map (snapshot taken right before ExitBootServices) - */
    uint64_t mmap_addr;              /* EFI_MEMORY_DESCRIPTOR[]         */
    uint64_t mmap_size;              /* total bytes                     */
    uint64_t mmap_desc_size;         /* bytes per descriptor            */
    uint32_t mmap_version;
    uint32_t mmap_entries;
    uint64_t mem_total_bytes;        /* all RAM covered by the map      */
    uint64_t mem_usable_bytes;       /* EfiConventionalMemory total     */

    /* graphics -------------------------------------------------------- */
    uint64_t fb_addr;                /* physical framebuffer            */
    uint32_t fb_width;
    uint32_t fb_height;
    uint32_t fb_pitch;               /* bytes per scan line             */
    uint32_t fb_bpp;                 /* bits per pixel (32 supported)   */
    uint32_t fb_format;              /* JAROS_FB_*                      */
    uint32_t fb_rmask;               /* for JAROS_FB_MASK               */
    uint32_t fb_gmask;
    uint32_t fb_bmask;

    /* kernel image ---------------------------------------------------- */
    uint64_t kernel_phys_base;       /* lowest PT_LOAD physical address  */
    uint64_t kernel_image_size;      /* total memsz of all PT_LOADs      */
    uint64_t kernel_entry;           /* physical entry point             */
    uint64_t kernel_stack_top;       /* top of the private kernel stack  */
    uint64_t kernel_stack_size;

    /* platform -------------------------------------------------------- */
    uint64_t rsdp_addr;              /* ACPI RSDP physical, 0 if none    */
    uint64_t runtime_services;        /* EFI_RUNTIME_SERVICES*, 0 if none */

    /* boot device ------------------------------------------------------ */
    char     boot_dev_desc[96];      /* human readable, ASCII            */
    uint32_t boot_block_size;        /* logical sector size              */
    uint64_t boot_last_lba;
    uint32_t block_io_devices;       /* Block I/O handles seen by UEFI   */
    uint8_t  _pad1[4];

    /* wall clock at hand-off -------------------------------------------- */
    uint16_t boot_year;
    uint8_t  boot_month;
    uint8_t  boot_day;
    uint8_t  boot_hour;
    uint8_t  boot_minute;
    uint8_t  boot_second;
    uint8_t  _pad2[2];

    /* identity of the loader --------------------------------------------- */
    char bootloader_version[32];

    /* install payload (v1.1) -------------------------------------------- */
    /* bootloader image + kernel image + boot configuration, kept in
     * memory by the bootloader so the live shell's `install` command can
     * write a bootable hard disk without any UEFI service. */
    uint32_t install_count;             /* number of valid slots (0..4)  */
    uint32_t install_flags;              /* reserved, 0                  */
    struct jaros_install_file install_files[JAROS_INSTALL_MAX];

} __attribute__((packed));

/* Compile-time sanity: the kernel and the bootloader must agree on the
 * layout of this structure. */
_Static_assert(sizeof(struct jaros_boot_info) == 686,
               "jaros_boot_info layout changed - update both sides");

#endif /* JAROS_BOOT_PROTOCOL_H */
