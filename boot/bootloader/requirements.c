/*
 * JarOS 0.4.0 - Bootloader system requirements validation.
 * Every check is performed against real detected state.
 */
#include "requirements.h"
#include "util.h"

/* minimum memory for a usable live environment (kernel + heap + FB) */
#define MEM_MIN_WARN  (64ull << 20)   /* below: WARN  */
#define MEM_MIN_FAIL  (16ull << 20)   /* below: FAIL  */

void requirements_check(struct requirements_result *rr,
                         const struct cpu_info *cpu,
                         const struct hw_info *hw,
                         const struct boot_memory_map *mm,
                         const struct kernel_facts *kf)
{
    struct requirement *r = rr->items;
    int i;

    for (i = 0; i < REQ_COUNT; i++) {
        r[i].name = "?";
        r[i].detail = "";
        r[i].status = REQ_FAIL;
        r[i].critical = TRUE;
    }
    rr->ok_count = rr->warn_count = rr->fail_count = 0;
    rr->passed = FALSE;

    /* 0 - CPU architecture ------------------------------------------ */
    r[0].name = "CPU Architecture";
    if (cpu->vendor[0]) {
        r[0].status = REQ_OK;
        r[0].detail = cpu->brand[0] ? cpu->brand : cpu->vendor;
    } else {
        r[0].detail = "no CPUID vendor - CPU not identifiable";
    }

    /* 1 - long mode (64-bit) ---------------------------------------- */
    r[1].name = "Long Mode (64-bit)";
    if (cpu->has_long_mode) {
        r[1].status = REQ_OK;
        r[1].detail = "CPUID.80000001H:EDX[29] present";
    } else {
        r[1].detail = "CPUID.80000001H:EDX[29] not set";
    }

    /* 2 - NX / execute disable (optional) ---------------------------- */
    r[2].name = "NX / XD Support";
    r[2].critical = FALSE;
    if (cpu->has_nx) {
        r[2].status = REQ_OK;
        r[2].detail = "CPUID.80000001H:EDX[20] present";
    } else {
        r[2].status = REQ_WARN;
        r[2].detail = "no execute-disable - limited protection";
    }

    /* 3 - memory ---------------------------------------------------- */
    static char mem_detail[80];
    r[3].name = "Memory Availability";
    if (mm->usable_bytes >= MEM_MIN_WARN) {
        r[3].status = REQ_OK;
    } else if (mm->usable_bytes >= MEM_MIN_FAIL) {
        r[3].status = REQ_WARN;
        r[3].critical = FALSE;
    } else {
        r[3].status = REQ_FAIL;
    }
    bl_snprintf(mem_detail, sizeof(mem_detail), "%llu MiB usable / %llu MiB total",
                mm->usable_bytes >> 20, mm->total_bytes >> 20);
    r[3].detail = mem_detail;

    /* 4 - UEFI boot -------------------------------------------------- */
    static char uefi_detail[64];
    r[4].name = "UEFI Boot";
    if (hw->efi_revision >= 0x20000) {
        r[4].status = REQ_OK;
    } else {
        r[4].status = REQ_WARN;
        r[4].critical = FALSE;
    }
    bl_snprintf(uefi_detail, sizeof(uefi_detail), "UEFI %u.%u (%s)",
                hw->efi_revision >> 16, hw->efi_revision & 0xFFFF,
                hw->fw_vendor[0] ? hw->fw_vendor : "unknown vendor");
    r[4].detail = uefi_detail;

    /* 5 - graphics output -------------------------------------------- */
    static char gfx_detail[80];
    r[5].name = "Graphics Output";
    if (hw->gfx.available && hw->gfx.width >= 640 && hw->gfx.height >= 400 &&
        hw->gfx.bpp == 32 && hw->gfx.fb_addr != 0) {
        r[5].status = REQ_OK;
        bl_snprintf(gfx_detail, sizeof(gfx_detail), "%ux%ux%u linear framebuffer",
                    hw->gfx.width, hw->gfx.height, hw->gfx.bpp);
    } else if (hw->gfx.available && hw->gfx.fb_addr != 0) {
        r[5].status = REQ_WARN;
        r[5].critical = FALSE;
        bl_snprintf(gfx_detail, sizeof(gfx_detail), "%ux%ux%u - reduced mode",
                    hw->gfx.width, hw->gfx.height, hw->gfx.bpp);
    } else {
        r[5].status = REQ_FAIL;
        bl_snprintf(gfx_detail, sizeof(gfx_detail), "no usable GOP framebuffer");
    }
    r[5].detail = gfx_detail;

    /* 6 - kernel image ------------------------------------------------ */
    static char kern_detail[80];
    r[6].name = "Kernel Image";
    if (kf->valid && kf->memsz > 0 && kf->memsz < (32ull << 20)) {
        r[6].status = REQ_OK;
        bl_snprintf(kern_detail, sizeof(kern_detail),
                    "%llu KiB ELF64 ET_EXEC @ 0x%llx",
                    (kf->memsz + 1023) / 1024, kf->min_paddr);
    } else {
        r[6].status = REQ_FAIL;
        bl_snprintf(kern_detail, sizeof(kern_detail),
                    "ELF64 validation failed");
    }
    r[6].detail = kern_detail;

    /* verdict ---------------------------------------------------------- */
    for (i = 0; i < REQ_COUNT; i++) {
        if (r[i].status == REQ_OK) rr->ok_count++;
        else if (r[i].status == REQ_WARN) rr->warn_count++;
        else rr->fail_count++;
    }
    rr->passed = TRUE;
    for (i = 0; i < REQ_COUNT; i++)
        if (r[i].status == REQ_FAIL && r[i].critical)
            rr->passed = FALSE;
}
