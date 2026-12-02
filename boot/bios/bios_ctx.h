/*
 * JarOS 0.4.2 - BIOS stage 2 context (shared asm <-> C contract).
 *
 * stage2.asm (16-bit real mode) collects everything the BIOS world can
 * give it into a fixed 256-byte block at BIOS_CTX_ADDR and enters long
 * mode; stage2_main.c then finishes: ELF loading, boot info assembly
 * and the jump into the kernel.
 */
#ifndef JAROS_BIOS_CTX_H
#define JAROS_BIOS_CTX_H

#include <stdint.h>

/* fixed low-memory layout used while stage 2 runs (all below 640 KiB) */
#define BIOS_CTX_ADDR     0x7A00
#define BIOS_E820_ADDR    0x4E200
#define BIOS_E820_MAX     128
#define BIOS_BOOTX64_ADDR 0x20000
#define BIOS_KERNEL_ADDR  0x30000
#define BIOS_STAGE2_ADDR  0x60000
#define BIOS_MBRCODE_ADDR 0x64000
#define BIOS_KERNEL_MAX   (96u * 1024)
#define BIOS_BOOTX64_MAX  (64u * 1024)
#define BIOS_STAGE2_MAX   (16u * 1024)

/* where stage 1 loaded stage 2 and the kernel stack the C code hands
 * to the kernel */
#define BIOS_STACK_TOP    0x3FF000u
#define BIOS_STACK_SIZE   0x10000u

struct bios_ctx {
    uint32_t part_start;       /* LBA of the FAT16 volume (0 on floppy) */
    uint32_t drive;            /* BIOS drive number used                */
    uint32_t mode_floppy;      /* 1 = El Torito emulated floppy (CHS)   */
    uint32_t e820_count;
    uint64_t e820_addr;
    uint64_t rsdp_addr;
    /* RTC (raw BCD from int 1Ah; C converts) */
    uint8_t  rtc_century, rtc_year, rtc_month, rtc_day;
    uint8_t  rtc_hour, rtc_minute, rtc_second, rtc_dst;
    /* VBE linear framebuffer */
    uint32_t vbe_ok;
    uint32_t fb_addr;
    uint32_t fb_pitch;
    uint32_t fb_w;
    uint32_t fb_h;
    /* CPUID snapshot */
    uint32_t feat_edx1, feat_ecx1, feat_edx81, logical;
    uint8_t  vendor[16];
    uint8_t  brand[49];
    /* pad to 144, then the raw CPUID(1).EAX (family/model/stepping) */
    uint32_t cpuid1_eax;
    /* the four install-payload files read from the volume */
    uint32_t bootx64_addr, bootx64_size;
    uint32_t kernel_addr, kernel_size;
    uint32_t stage2_addr, stage2_size;
    uint32_t mbrcode_addr, mbrcode_size;
    uint32_t files_present;    /* bit0..bit3 = the four files above     */
};

#endif /* JAROS_BIOS_CTX_H */
