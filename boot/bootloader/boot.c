/*
 * JarOS 0.4.2 - Bootloader to kernel hand-off.
 *
 * This is the moment the firmware stops existing as a service provider:
 *   1. a private kernel stack is allocated (EFI_LOADER_DATA, stays mapped)
 *   2. the boot info block is built (memory map, framebuffer, RSDP, ...)
 *   3. a final memory map is taken (after every allocation is done)
 *   4. ExitBootServices is called with the matching map key (with retry)
 *   5. control is transferred to the kernel entry with RDI = boot info
 */
#include "boot.h"
#include "context.h"
#include "serial.h"
#include "util.h"
#include "console.h"
#include "selfread.h"
#include "jaros/boot_protocol.h"

#define KERNEL_STACK_PAGES 16    /* 64 KiB */
#define EBS_ATTEMPTS 3

EFI_STATUS boot_handoff(const struct cpu_info *cpu,
                        const struct hw_info *hw,
                        const struct kernel_facts *kf)
{
    EFI_STATUS status;

    /* 1 - kernel stack ------------------------------------------------ */
    EFI_PHYSICAL_ADDRESS stack_pages = 0;
    status = gBS->AllocatePages(EFI_ALLOCATE_ANY_PAGES, EFI_LOADER_DATA,
                                 KERNEL_STACK_PAGES, &stack_pages);
    if (EFI_ERROR(status)) {
        serial_printf("[boot] handoff: stack allocation failed: 0x%lx\n",
                      (uint64_t)status);
        return status;
    }
    uint64_t stack_size = (uint64_t)KERNEL_STACK_PAGES * 4096;
    uint64_t stack_top = stack_pages + stack_size;   /* grows down */
    serial_printf("[boot] kernel stack: %llu KiB at 0x%lx-0x%lx\n",
                  stack_size >> 10, stack_pages, stack_top);

    /* 2 - boot info ---------------------------------------------------- */
    EFI_PHYSICAL_ADDRESS info_pages = 0;
    UINTN info_page_count = (sizeof(struct jaros_boot_info) + 4095) / 4096;
    status = gBS->AllocatePages(EFI_ALLOCATE_ANY_PAGES, EFI_LOADER_DATA,
                                 info_page_count, &info_pages);
    if (EFI_ERROR(status))
        return status;

    struct jaros_boot_info *bi = (struct jaros_boot_info *)(uintptr_t)info_pages;

    for (UINTN i = 0; i < sizeof(*bi); i++)
        ((uint8_t *)bi)[i] = 0;

    bi->magic = JAROS_BOOT_MAGIC;
    bi->protocol_version = JAROS_BOOT_PROTOCOL_VERSION;
    bi->flags = 0;

    /* firmware */
    bi->efi_revision = hw->efi_revision;
    bl_copy_utf16_ascii(gST->FirmwareVendor, bi->fw_vendor,
                        sizeof(bi->fw_vendor));
    bi->boot_mode_uefi = 1;
    bi->secure_boot = hw->secure_boot;
    if (hw->secure_boot == 1) bi->flags |= JAROS_BOOT_F_SECURE_BOOT;
    if (hw->secure_boot == 2) bi->flags |= JAROS_BOOT_F_SECURE_BOOT_UNK;

    /* cpu */
    for (int i = 0; i < 16; i++) bi->cpu_vendor[i] = cpu->vendor[i];
    for (int i = 0; i < 49; i++) bi->cpu_brand[i] = cpu->brand[i];
    bi->cpu_family = cpu->family;
    bi->cpu_model = cpu->model;
    bi->cpu_stepping = cpu->stepping;
    bi->cpu_logical_processors = cpu->logical_processors;
    bi->cpu_feat_edx1 = cpu->feat_edx1;
    bi->cpu_feat_ecx1 = cpu->feat_ecx1;
    bi->cpu_feat_edx81 = cpu->feat_edx81;

    /* graphics */
    bi->fb_addr = hw->gfx.fb_addr;
    bi->fb_width = hw->gfx.width;
    bi->fb_height = hw->gfx.height;
    bi->fb_pitch = hw->gfx.pitch;
    bi->fb_bpp = hw->gfx.bpp;
    bi->fb_format = hw->gfx.format;
    bi->fb_rmask = hw->gfx.rmask;
    bi->fb_gmask = hw->gfx.gmask;
    bi->fb_bmask = hw->gfx.bmask;

    /* kernel */
    bi->kernel_phys_base = kf->min_paddr;
    bi->kernel_image_size = kf->max_paddr - kf->min_paddr;
    bi->kernel_entry = kf->entry;
    bi->kernel_stack_top = stack_top;
    bi->kernel_stack_size = stack_size;

    /* platform */
    bi->rsdp_addr = hw->rsdp_addr;
    if (hw->rsdp_addr && hw->rsdp_v2)
        bi->flags |= JAROS_BOOT_F_RSDP_V2;
    bi->runtime_services = (uint64_t)(uintptr_t)gRT;

    /* boot device */
    for (int i = 0; i < 96; i++) bi->boot_dev_desc[i] = hw->boot_dev_desc[i];
    bi->boot_block_size = hw->boot_block_size;
    bi->boot_last_lba = hw->boot_last_lba;
    bi->block_io_devices = hw->block_io_devices;

    /* wall clock at boot */
    if (hw->time_valid) {
        bi->boot_year = hw->boot_time.Year;
        bi->boot_month = hw->boot_time.Month;
        bi->boot_day = hw->boot_time.Day;
        bi->boot_hour = hw->boot_time.Hour;
        bi->boot_minute = hw->boot_time.Minute;
        bi->boot_second = hw->boot_time.Second;
        bi->flags |= JAROS_BOOT_F_TIME_VALID;
    }

    bl_snprintf(bi->bootloader_version, sizeof(bi->bootloader_version),
                "JarOS Bootloader %s", JAROS_VERSION_STRING);

    /* install payload (v1.1): kernel + bootloader images in memory ------ */
    if (kf->kernel_file && kf->kernel_file_size &&
        kf->self_file && kf->self_file_size) {
        bi->install_count = 2;
        bi->install_files[0].addr = (uint64_t)(uintptr_t)kf->self_file;
        bi->install_files[0].size = kf->self_file_size;
        bi->install_files[0].kind = JAROS_FILE_BOOTLOADER;
        for (int i = 0; i < 11; i++)    /* "BOOTX64.EFI" + NUL */
            bi->install_files[0].name[i] = "BOOTX64.EFI"[i];
        bi->install_files[0].name[11] = 0;
        bi->install_files[1].addr = (uint64_t)(uintptr_t)kf->kernel_file;
        bi->install_files[1].size = kf->kernel_file_size;
        bi->install_files[1].kind = JAROS_FILE_KERNEL;
        for (unsigned i = 0; i < sizeof("KERNEL.ELF"); i++)
            bi->install_files[1].name[i] = "KERNEL.ELF"[i];
        bi->install_files[1].name[11] = 0;
        bi->flags |= JAROS_BOOT_F_BOOT_FILES;
        serial_printf("[boot] install payload: bootloader %lu B + kernel "
                      "%lu B held in memory\n",
                      kf->self_file_size, kf->kernel_file_size);
    } else {
        bi->install_count = 0;
        serial_printf("[boot] install payload: not available (files not "
                      "held)\n");
    }

    if (bi->install_count == 2) {
        const CHAR16 *paths[] = {
            (const CHAR16 *)L"EFI\\BOOT\\STAGE2.BIN",
            (const CHAR16 *)L"EFI\\BOOT\\MBRCODE.BIN",
        };
        const char *names[] = {"STAGE2.BIN", "MBRCODE.BIN"};
        const uint32_t kinds[] = {JAROS_FILE_BIOS_STAGE2, JAROS_FILE_BIOS_MBR};
        for (unsigned i = 0; i < 2; i++) {
            uint8_t *data = NULL;
            uint64_t size = 0;
            if (EFI_ERROR(boot_file_read(paths[i], &data, &size)))
                continue;
            struct jaros_install_file *f = &bi->install_files[bi->install_count++];
            f->addr = (uint64_t)(uintptr_t)data;
            f->size = size;
            f->kind = kinds[i];
            for (unsigned j = 0; names[i][j]; j++)
                f->name[j] = names[i][j];
        }
        serial_printf("[boot] install payload: %u files available\n", bi->install_count);
    }

    serial_printf("[boot] boot info: %u bytes at 0x%lx\n",
                  (unsigned)sizeof(*bi), (uint64_t)(uintptr_t)bi);

    /* 3+4 - final memory map + ExitBootServices ----------------------- */
    struct boot_memory_map mm;
    status = memmap_acquire(&mm);
    if (EFI_ERROR(status))
        return status;

    bi->mmap_addr = (uint64_t)(uintptr_t)mm.buf;
    bi->mmap_size = mm.size;
    bi->mmap_desc_size = mm.desc_size;
    bi->mmap_version = mm.version;
    bi->mmap_entries = mm.entries;
    bi->mem_total_bytes = mm.total_bytes;
    bi->mem_usable_bytes = mm.usable_bytes;

    for (int attempt = 1; attempt <= EBS_ATTEMPTS; attempt++) {
        status = gBS->ExitBootServices(gImageHandle, mm.map_key);
        if (!EFI_ERROR(status))
            break;
        serial_printf("[boot] ExitBootServices attempt %d failed: 0x%lx\n",
                      attempt, (uint64_t)status);
        if (attempt == EBS_ATTEMPTS)
            break;
        /* map key changed - take a fresh map and retry */
        status = memmap_acquire(&mm);
        if (EFI_ERROR(status))
            return status;
        bi->mmap_addr = (uint64_t)(uintptr_t)mm.buf;
        bi->mmap_size = mm.size;
        bi->mmap_desc_size = mm.desc_size;
        bi->mmap_version = mm.version;
        bi->mmap_entries = mm.entries;
        bi->mem_total_bytes = mm.total_bytes;
        bi->mem_usable_bytes = mm.usable_bytes;
    }
    if (EFI_ERROR(status)) {
        serial_printf("[boot] ExitBootServices FAILED: 0x%lx\n",
                      (uint64_t)status);
        return status;
    }
    bi->flags |= JAROS_BOOT_F_EXITED_BS;
    serial_printf("[boot] ExitBootServices: OK (map key 0x%lx, %lu entries)\n",
                  (uint64_t)mm.map_key, mm.entries);

    /* 5 - jump ---------------------------------------------------------- */
    serial_printf("[boot] handoff: jumping to kernel entry 0x%lx with "
                  "boot info 0x%lx\n",
                  bi->kernel_entry, (uint64_t)(uintptr_t)bi);

    __asm__ volatile(
        "cli\n\t"
        "mov %[stack], %%rsp\n\t"
        "xor %%ebp, %%ebp\n\t"
        "mov %[info], %%rdi\n\t"
        "xor %%esi, %%esi\n\t"
        "xor %%edx, %%edx\n\t"
        "xor %%ecx, %%ecx\n\t"
        "xor %%r8d, %%r8d\n\t"
        "xor %%r9d, %%r9d\n\t"
        "xor %%r10d, %%r10d\n\t"
        "xor %%r11d, %%r11d\n\t"
        "jmp *%[target]\n\t"
        :
        : [target] "a"(bi->kernel_entry),
          [info] "b"(bi),
          [stack] "d"(bi->kernel_stack_top)
        : "memory");

    __builtin_unreachable();
}
