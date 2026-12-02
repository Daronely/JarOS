/*
 * JarOS 0.4.2 - BIOS boot stage 2, 64-bit C finisher.
 *
 * Called by stage2.asm in long mode with RDI = struct bios_ctx *
 * (physical address, identity mapped). This file:
 *   1. parses and loads the kernel ELF64 from the buffer stage 2 read
 *      off the FAT16 boot volume,
 *   2. converts the E820 map into the boot-protocol memory descriptors,
 *   3. assembles struct jaros_boot_info (identical contract to the UEFI
 *      bootloader - see docs/BOOT_PROTOCOL.md),
 *   4. jumps to the kernel entry with RDI = boot info, IF = 0.
 *
 * No UEFI services exist on this path; everything comes from BIOS
 * interrupts collected by stage2.asm plus CPUID done here.
 */
#include <stdint.h>
#include <stddef.h>
#include "bios_ctx.h"
#include "../../include/jaros/boot_protocol.h"
#include "../../include/jaros/version.h"
#include "jaros/elf_validate.h"

void stage2_main_c(struct bios_ctx *ctx) __attribute__((noreturn));

/* ------------------------------------------------------------------ */
/* tiny helpers (freestanding)                                         */
/* ------------------------------------------------------------------ */

static void *memcpy8(void *dst, const void *src, uint64_t n)
{
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    while (n--)
        *d++ = *s++;
    return dst;
}

static void memset8(void *dst, uint8_t v, uint64_t n)
{
    uint8_t *d = (uint8_t *)dst;
    while (n--)
        *d++ = v;
}

static uint8_t bcd(uint8_t v)
{
    return (uint8_t)((v >> 4) * 10 + (v & 0x0F));
}

static void puts8(const char *s)
{
    /* COM1 is already initialised by stage2.asm */
    while (*s) {
        uint8_t status;
        do {
            __asm__ volatile("inb %1, %0" : "=a"(status) : "Nd"((uint16_t)0x3FD));
        } while (!(status & 0x20));
        __asm__ volatile("outb %0, %1" : : "a"((uint8_t)*s++),
                         "Nd"((uint16_t)0x3F8));
    }
}

static void puts8_hex(uint64_t v)
{
    static const char hx[] = "0123456789abcdef";
    char buf[19];
    buf[0] = '0';
    buf[1] = 'x';
    for (int i = 0; i < 16; i++)
        buf[2 + i] = hx[(v >> ((15 - i) * 4)) & 0xF];
    buf[18] = 0;
    puts8(buf);
}

static void halt_forever(void)
{
    for (;;)
        __asm__ volatile("cli; hlt");
}

/* ------------------------------------------------------------------ */
/* ELF64 loader                                                        */
/* ------------------------------------------------------------------ */

#define EI_NIDENT   16
#define PT_LOAD     1

typedef struct {
    uint8_t  e_ident[EI_NIDENT];
    uint16_t e_type;
    uint16_t e_machine;
    uint32_t e_version;
    uint64_t e_entry;
    uint64_t e_phoff;
    uint64_t e_shoff;
    uint32_t e_flags;
    uint16_t e_ehsize;
    uint16_t e_phentsize;
    uint16_t e_phnum;
    uint16_t e_shentsize;
    uint16_t e_shnum;
    uint16_t e_shstrndx;
} Elf64_Ehdr;

typedef struct {
    uint32_t p_type;
    uint32_t p_flags;
    uint64_t p_offset;
    uint64_t p_vaddr;
    uint64_t p_paddr;
    uint64_t p_filesz;
    uint64_t p_memsz;
    uint64_t p_align;
} Elf64_Phdr;

/* ------------------------------------------------------------------ */
/* boot info assembly                                                  */
/* ------------------------------------------------------------------ */

static struct jaros_boot_info bi;                    /* .bss, zeroed   */
static struct jaros_memory_descriptor mmap_buf[160]; /* E820 -> proto  */

void stage2_main_c(struct bios_ctx *ctx)
{
    puts8("[bios] stage2 C finisher: loading kernel ELF\n");

    /* ---- 1. validate + load the kernel ELF ------------------------- */
    const Elf64_Ehdr *eh = (const Elf64_Ehdr *)(uintptr_t)ctx->kernel_addr;
    if (!jaros_elf_valid(eh, ctx->kernel_size) ||
        ctx->kernel_size < sizeof(Elf64_Ehdr) ||
        eh->e_ident[0] != 0x7F || eh->e_ident[1] != 'E' ||
        eh->e_ident[2] != 'L' || eh->e_ident[3] != 'F' ||
        eh->e_ident[4] != 2 || eh->e_machine != 62 || eh->e_type != 2 ||
        eh->e_phnum == 0 || eh->e_phnum > 64) {
        puts8("[bios] FATAL: KERNEL.ELF is not a valid ELF64 x86-64 image\n");
        halt_forever();
    }

    const Elf64_Phdr *ph = (const Elf64_Phdr *)(uintptr_t)
        (ctx->kernel_addr + eh->e_phoff);
    uint64_t minp = ~0ULL, maxp = 0, entry = eh->e_entry;

    for (int i = 0; i < eh->e_phnum; i++) {
        if (ph[i].p_type != PT_LOAD)
            continue;
        if (ph[i].p_offset + ph[i].p_filesz > ctx->kernel_size) {
            puts8("[bios] FATAL: PT_LOAD outside of the file buffer\n");
            halt_forever();
        }
        memcpy8((void *)(uintptr_t)ph[i].p_paddr,
                (const void *)(uintptr_t)(ctx->kernel_addr + ph[i].p_offset),
                ph[i].p_filesz);
        if (ph[i].p_memsz > ph[i].p_filesz)
            memset8((void *)(uintptr_t)(ph[i].p_paddr + ph[i].p_filesz),
                    0, ph[i].p_memsz - ph[i].p_filesz);
        if (ph[i].p_paddr < minp)
            minp = ph[i].p_paddr;
        if (ph[i].p_paddr + ph[i].p_memsz > maxp)
            maxp = ph[i].p_paddr + ph[i].p_memsz;
    }
    if (minp == ~0ULL || entry < minp || entry >= maxp) {
        puts8("[bios] FATAL: kernel entry point outside of its image\n");
        halt_forever();
    }
    puts8("[bios] kernel loaded, entry ");
    puts8_hex(entry);
    puts8("\n");

    /* ---- 2. E820 -> boot protocol memory descriptors ---------------- */
    struct e820_entry {
        uint64_t base;
        uint64_t len;
        uint32_t type;
        uint32_t acpi;
    } __attribute__((packed));

    uint32_t entries = 0;
    uint64_t total = 0, usable = 0;
    const struct e820_entry *e = (const struct e820_entry *)(uintptr_t)
        ctx->e820_addr;

    for (uint32_t i = 0; i < ctx->e820_count && entries < 160; i++) {
        struct jaros_memory_descriptor *d = &mmap_buf[entries];
        d->type = 0;
        if (e[i].type == 1) {
            d->type = JAROS_MEM_USABLE;
            usable += e[i].len;
        } else if (e[i].type == 3) {
            d->type = JAROS_MEM_ACPI;
        } else if (e[i].type == 4) {
            d->type = JAROS_MEM_RESERVED;
        }
        d->physical_start = e[i].base;
        d->virtual_start = 0;
        d->page_count = e[i].len >> 12;
        d->attribute = 0;
        total += e[i].len;
        entries++;
    }

    /* ---- 3. the boot info block ------------------------------------- */
    memset8(&bi, 0, sizeof(bi));
    bi.magic = JAROS_BOOT_MAGIC;
    bi.protocol_version = JAROS_BOOT_PROTOCOL_VERSION;
    bi.flags = JAROS_BOOT_F_BIOS_BOOT;
    if (ctx->files_present & 0xF)
        bi.flags |= JAROS_BOOT_F_BOOT_FILES;

    {
        const char *fw = "BIOS (CSM 16-bit boot)";
        for (int i = 0; fw[i] && i < 63; i++)
            bi.fw_vendor[i] = fw[i];
    }

    bi.boot_mode_uefi = 0;
    bi.secure_boot = 2;                      /* unknown on BIOS */

    memcpy8(bi.cpu_vendor, ctx->vendor, 16);
    memcpy8(bi.cpu_brand, ctx->brand, 49);
    {
        uint32_t eax = ctx->cpuid1_eax;
        bi.cpu_family = ((eax >> 8) & 0xF) + ((eax >> 20) & 0xFF);
        bi.cpu_model = ((eax >> 4) & 0xF) | ((eax >> 12) & 0xF0);
        bi.cpu_stepping = eax & 0xF;
    }
    bi.cpu_logical_processors = ctx->logical;
    bi.cpu_feat_edx1 = ctx->feat_edx1;
    bi.cpu_feat_ecx1 = ctx->feat_ecx1;
    bi.cpu_feat_edx81 = ctx->feat_edx81;

    bi.mmap_addr = (uint64_t)(uintptr_t)mmap_buf;
    bi.mmap_size = (uint64_t)entries * sizeof(struct jaros_memory_descriptor);
    bi.mmap_desc_size = sizeof(struct jaros_memory_descriptor);
    bi.mmap_version = 0;
    bi.mmap_entries = entries;
    bi.mem_total_bytes = total;
    bi.mem_usable_bytes = usable;

    if (ctx->vbe_ok) {
        bi.fb_addr = ctx->fb_addr;
        bi.fb_width = ctx->fb_w;
        bi.fb_height = ctx->fb_h;
        bi.fb_pitch = ctx->fb_pitch;
        bi.fb_bpp = 32;
        bi.fb_format = JAROS_FB_BGRX;        /* VBE 32bpp is BGRx */
        bi.fb_rmask = 0x00FF0000;
        bi.fb_gmask = 0x0000FF00;
        bi.fb_bmask = 0x000000FF;
    }

    bi.kernel_phys_base = minp;
    bi.kernel_image_size = maxp - minp;
    bi.kernel_entry = entry;
    bi.kernel_stack_top = BIOS_STACK_TOP;
    bi.kernel_stack_size = BIOS_STACK_SIZE;

    bi.rsdp_addr = ctx->rsdp_addr;
    bi.runtime_services = 0;                 /* none on BIOS */

    {
        const char *dev = ctx->mode_floppy
            ? "BIOS emulated 2.88M floppy (El Torito CSM)"
            : "BIOS hard disk (INT 13h)";
        for (int i = 0; dev[i] && i < 95; i++)
            bi.boot_dev_desc[i] = dev[i];
    }
    bi.boot_block_size = 512;

    bi.boot_year = (uint16_t)(bcd(ctx->rtc_century) * 100 +
                              bcd(ctx->rtc_year));
    bi.boot_month = bcd(ctx->rtc_month);
    bi.boot_day = bcd(ctx->rtc_day);
    bi.boot_hour = bcd(ctx->rtc_hour);
    bi.boot_minute = bcd(ctx->rtc_minute);
    bi.boot_second = bcd(ctx->rtc_second);
    if (bi.boot_year >= 2000 && bi.boot_year < 2100 &&
        bi.boot_month >= 1 && bi.boot_month <= 12 &&
        bi.boot_day >= 1 && bi.boot_day <= 31)
        bi.flags |= JAROS_BOOT_F_TIME_VALID;

    {
        const char *bv = "JarOS BIOS Boot " JAROS_VERSION_STRING;
        for (int i = 0; bv[i] && i < 31; i++)
            bi.bootloader_version[i] = bv[i];
    }

    /* install payload: the same four files the UEFI loader hands over */
    bi.install_count = 0;
    if (ctx->files_present & 1) {
        bi.install_files[0].addr = ctx->bootx64_addr;
        bi.install_files[0].size = ctx->bootx64_size;
        bi.install_files[0].kind = JAROS_FILE_BOOTLOADER;
        const char *n = "BOOTX64.EFI";
        for (int i = 0; n[i]; i++)
            bi.install_files[0].name[i] = n[i];
        bi.install_count++;
    }
    if (ctx->files_present & 2) {
        bi.install_files[1].addr = ctx->kernel_addr;
        bi.install_files[1].size = ctx->kernel_size;
        bi.install_files[1].kind = JAROS_FILE_KERNEL;
        const char *n = "KERNEL.ELF";
        for (int i = 0; n[i]; i++)
            bi.install_files[1].name[i] = n[i];
        bi.install_count++;
    }
    if (ctx->files_present & 4) {
        bi.install_files[2].addr = ctx->stage2_addr;
        bi.install_files[2].size = ctx->stage2_size;
        bi.install_files[2].kind = JAROS_FILE_BIOS_STAGE2;
        const char *n = "STAGE2.BIN";
        for (int i = 0; n[i]; i++)
            bi.install_files[2].name[i] = n[i];
        bi.install_count++;
    }
    if (ctx->files_present & 8) {
        bi.install_files[3].addr = ctx->mbrcode_addr;
        bi.install_files[3].size = ctx->mbrcode_size;
        bi.install_files[3].kind = JAROS_FILE_BIOS_MBR;
        const char *n = "MBRCODE.BIN";
        for (int i = 0; n[i]; i++)
            bi.install_files[3].name[i] = n[i];
        bi.install_count++;
    }

    puts8("[bios] boot info assembled (");
    puts8_hex(sizeof(bi));
    puts8(" bytes), jumping to the kernel\n");

    /* ---- 4. jump to the kernel (same protocol as the UEFI loader) --- */
    uint64_t target = entry;
    uint64_t info = (uint64_t)(uintptr_t)&bi;
    uint64_t stack = BIOS_STACK_TOP;

    __asm__ volatile(
        "cli\n\t"
        "mov %0, %%rsp\n\t"
        "xor %%ebp, %%ebp\n\t"
        "mov %1, %%rdi\n\t"
        "xor %%esi, %%esi\n\t"
        "xor %%edx, %%edx\n\t"
        "xor %%ecx, %%ecx\n\t"
        "xor %%r8d, %%r8d\n\t"
        "xor %%r9d, %%r9d\n\t"
        "jmp *%2\n\t"
        :
        : "d"(stack), "b"(info), "a"(target)
        : "memory");
    __builtin_unreachable();
}

