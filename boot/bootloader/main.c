/*
 * JarOS 0.4.1 - Custom UEFI bootloader entry point.
 *
 * Boot flow (every line on screen reflects a real, completed operation):
 *
 *   screen 1  JAROS boot steps (UEFI env, self-test, memory map, CPU,
 *             graphics, kernel image, kernel validation)
 *   screen 2  SYSTEM REQUIREMENTS validation table
 *   screen 3  JAROS SYSTEM REPORT + hand-off to the kernel
 *
 * The kernel is then loaded from the same filesystem the bootloader
 * was launched from, and started with RDI = struct jaros_boot_info.
 */
#include "efi.h"
#include "context.h"
#include "console.h"
#include "serial.h"
#include "util.h"
#include "cpuid.h"
#include "memmap.h"
#include "hwinfo.h"
#include "requirements.h"
#include "elfload.h"
#include "selfread.h"
#include "boot.h"
#include "jaros/boot_protocol.h"

EFI_HANDLE            gImageHandle;
EFI_SYSTEM_TABLE     *gST;
EFI_BOOT_SERVICES    *gBS;
EFI_RUNTIME_SERVICES *gRT;

static const char *const LOGO[] = {
    "     _             ___  ____  ",
    "    | | __ _ _ __ / _ \\/ ___| ",
    " _  | |/ _` | '__| | | \\___ \\ ",
    "| |_| | (_| | |  | |_| |___) |",
    " \\___/ \\__,_|_|   \\___/|____/ ",
};

#define STEP_UEFI_ENV     0
#define STEP_BOOTLOADER   1
#define STEP_MEMORY_MAP   2
#define STEP_CPU_INFO     3
#define STEP_GRAPHICS     4
#define STEP_KERNEL_IMAGE 5
#define STEP_KERNEL_VALID 6
#define STEP_INSTALL_PAYLOAD 7
#define STEP_COUNT        8

static const char *const STEP_NAMES[STEP_COUNT] = {
    "UEFI Environment Detected",
    "Bootloader Initialized",
    "Memory Map Retrieved",
    "CPU Information Retrieved",
    "Graphics Output Initialized",
    "Kernel Image Located",
    "Kernel Validation Passed",
    "Install Payload Ready",
};

#define ST_OK    0
#define ST_RUN   1
#define ST_FAIL  2
#define ST_WARN  3

static int step_status[STEP_COUNT];

/* ------------------------------------------------------------------ */
/* UI drawing                                                          */
/* ------------------------------------------------------------------ */

/*
 * Progress bar. `done` counts real, completed steps - the bar and the
 * percentage only move when an operation actually finished.
 */
static void draw_progress(int done, int total)
{
    int cols, rows;
    con_get_size(&cols, &rows);

    int bar_w = 30;
    if (bar_w > cols - 24)
        bar_w = cols - 24;
    if (bar_w < 10)
        bar_w = 10;

    int fill = total ? (done * bar_w) / total : 0;

    char bar[64];
    int o = 0;
    for (int i = 0; i < bar_w; i++)
        bar[o++] = (i < fill) ? '#' : '.';
    bar[o] = 0;

    int pct = total ? (done * 100) / total : 0;

    con_goto(cols > 60 ? 10 : 1, 13 + STEP_COUNT + 1);
    con_attr(COL_DIM, COL_BG);
    con_print("[");
    con_attr(COL_AMBER, COL_BG);
    con_print(bar);
    con_attr(COL_DIM, COL_BG);
    con_print("]");
    con_attr(COL_AMBER, COL_BG);
    con_printf(" %3d%%", pct);
    con_attr(COL_TEXT, COL_BG);
}

static void draw_header(int subtitle_row)
{
    int cols, rows;
    con_get_size(&cols, &rows);
    con_clear();

    int y = 1;
    for (unsigned i = 0; i < sizeof(LOGO) / sizeof(LOGO[0]); i++)
        con_center_attr(y++, LOGO[i], COL_AMBER);

    con_attr(COL_AMBER, COL_BG);
    con_center(y++, "JarOS " JAROS_VERSION_STRING "  -  " JAROS_TAGLINE);
    con_attr(COL_DIM, COL_BG);
    con_center(y++, JAROS_PROJECT_URL);
    y++;

    con_attr(COL_DIM, COL_BG);
    char sep[160];
    int w = 0;
    while (w < cols - 8 && w < 158) sep[w++] = '=';
    sep[w] = 0;
    con_center(y++, sep);
    con_attr(COL_TEXT, COL_BG);
    y++;

    if (subtitle_row >= 0) {
        con_center(y++, "Hello, welcome to JarOS.");
        con_center(y++, "Initializing your environment...");
        y++;
    }
}

static void draw_step(int idx)
{
    int cols, rows;
    con_get_size(&cols, &rows);
    int row = 13 + idx;

    con_goto(cols > 24 ? 10 : 1, row);
    if (step_status[idx] == ST_OK) {
        con_attr(COL_OK, COL_BG);
        con_print("[ OK ]");
        con_attr(COL_TEXT, COL_BG);
        con_printf(" %s", STEP_NAMES[idx]);
    } else if (step_status[idx] == ST_RUN) {
        con_attr(COL_AMBER, COL_BG);
        con_print("[ .. ]");
        con_attr(COL_TEXT, COL_BG);
        con_printf(" %s", STEP_NAMES[idx]);
    } else if (step_status[idx] == ST_WARN) {
        con_attr(COL_WARN, COL_BG);
        con_print("[SKIP]");
        con_attr(COL_DIM, COL_BG);
        con_printf(" %s", STEP_NAMES[idx]);
    } else {
        con_attr(COL_FAIL, COL_BG);
        con_print("[FAIL]");
        con_attr(COL_TEXT, COL_BG);
        con_printf(" %s", STEP_NAMES[idx]);
    }

    /* progress bar + percentage (only real completions count) */
    int done = 0;
    for (int i = 0; i < STEP_COUNT; i++)
        if (step_status[i] == ST_OK) done++;
    draw_progress(done, STEP_COUNT);

    con_goto(2, rows - 2);
    con_attr(COL_DIM, COL_BG);
    con_printf("JarOS Bootloader " JAROS_VERSION_STRING "  |  UEFI x86-64  |  "
               "live environment");
    con_attr(COL_TEXT, COL_BG);
}

static void boot_screen_redraw(void)
{
    draw_header(1);
    int done = 0;
    for (int i = 0; i < STEP_COUNT; i++) {
        if (step_status[i] == ST_OK) {
            draw_step(i);
            done++;
        }
    }
    /* draw remaining pending lines dim so the list is visible */
    for (int i = 0; i < STEP_COUNT; i++) {
        int cols, rows;
        con_get_size(&cols, &rows);
        con_goto(cols > 24 ? 10 : 1, 13 + i);
        if (step_status[i] == ST_RUN) {
            con_attr(COL_AMBER, COL_BG);
            con_print("[ .. ]");
            con_attr(COL_TEXT, COL_BG);
            con_printf(" %s", STEP_NAMES[i]);
        }
    }
    draw_progress(done, STEP_COUNT);
}

static void step_begin(int idx)
{
    step_status[idx] = ST_RUN;
    draw_step(idx);
}

static void step_done(int idx)
{
    step_status[idx] = ST_OK;
    draw_step(idx);
    gBS->Stall(220000);   /* let the step be seen; state already real */
}

static void step_warn(int idx)
{
    step_status[idx] = ST_WARN;
    draw_step(idx);
}

static void step_fail(int idx)
{
    step_status[idx] = ST_FAIL;
    draw_step(idx);
}

/* error screen: shown for any fatal condition ------------------------ */

static const char *status_name(EFI_STATUS s)
{
    switch ((uint64_t)s) {
    case 0x8000000000000001ULL: return "EFI_LOAD_ERROR";
    case 0x8000000000000002ULL: return "EFI_INVALID_PARAMETER";
    case 0x8000000000000003ULL: return "EFI_UNSUPPORTED";
    case 0x8000000000000004ULL: return "EFI_BAD_BUFFER_SIZE";
    case 0x8000000000000005ULL: return "EFI_BUFFER_TOO_SMALL";
    case 0x8000000000000006ULL: return "EFI_NOT_READY";
    case 0x8000000000000007ULL: return "EFI_DEVICE_ERROR";
    case 0x8000000000000009ULL: return "EFI_OUT_OF_RESOURCES";
    case 0x800000000000000EULL: return "EFI_NOT_FOUND";
    case 0x800000000000000FULL: return "EFI_ACCESS_DENIED";
    default: return "EFI_ERROR";
    }
}

static void fatal(const char *what, const char *detail, EFI_STATUS status)
{
    serial_printf("[boot] FATAL: %s (%s, status=0x%lx)\n", what, detail,
                  (uint64_t)status);

    int cols, rows;
    con_get_size(&cols, &rows);
    con_clear();

    con_attr(COL_FAIL, COL_BG);
    con_center(3, "  J A R O S   B O O T   F A I L U R E  ");
    con_attr(COL_DIM, COL_BG);
    con_center(5, "----------------------------------------");

    con_attr(COL_TEXT, COL_BG);
    con_center(7, what);
    con_attr(COL_AMBER, COL_BG);
    char line[200];
    bl_snprintf(line, sizeof(line), "%s  [status: %s (0x%lx)]", detail,
                status_name(status), (uint64_t)status);
    con_center(8, line);

    con_attr(COL_TEXT, COL_BG);
    con_center(11, "This problem is critical - JarOS cannot continue.");
    con_attr(COL_DIM, COL_BG);
    con_center(13, "Check the boot media (UEFI El Torito / FAT image), the");
    con_center(14, "kernel image (EFI/BOOT/KERNEL.ELF) and VM firmware settings.");
    con_attr(COL_DIM, COL_BG);
    con_center(16, JAROS_PROJECT_URL);

    con_attr(COL_TEXT, COL_BG);
    con_center(rows - 3, "System halted. The boot log was written to COM1.");

    for (;;)
        gBS->Stall(1000000);
}

/* ------------------------------------------------------------------ */
/* Screens 2 + 3                                                       */
/* ------------------------------------------------------------------ */

static void requirements_screen(const struct requirements_result *rr)
{
    draw_header(-1);

    int cols, rows;
    con_get_size(&cols, &rows);
    con_center(9, "S Y S T E M   R E Q U I R E M E N T S");
    con_attr(COL_DIM, COL_BG);
    con_center(10, "-------------------------------------");
    con_attr(COL_TEXT, COL_BG);

    int label_col = 8;
    int status_col = cols - 26;

    /* boxed table: top rule */
    con_goto(label_col - 2, 11);
    con_attr(COL_DIM, COL_BG);
    {
        char top[96];
        int w = 0;
        int width = status_col - label_col + 9;
        while (w < width && w < 94) top[w++] = '-';
        top[w] = 0;
        con_print(top);
    }

    for (int i = 0; i < REQ_COUNT; i++) {
        const struct requirement *r = &rr->items[i];
        con_goto(label_col, 12 + i);
        con_attr(COL_TEXT, COL_BG);
        con_printf("%s", r->name);

        con_goto(status_col, 12 + i);
        if (r->status == REQ_OK) {
            con_attr(COL_OK, COL_BG);
            con_print("[ OK ]");
        } else if (r->status == REQ_WARN) {
            con_attr(COL_WARN, COL_BG);
            con_print("[WARN]");
        } else {
            con_attr(COL_FAIL, COL_BG);
            con_print("[FAIL]");
        }
        /* detail on the right side of the status */
        con_attr(COL_DIM, COL_BG);
        char det[44];
        /* clip detail to 40 chars starting at ' ' */
        bl_snprintf(det, sizeof(det), " %.36s", r->detail ? r->detail : "");
        con_print(det);
        con_attr(COL_TEXT, COL_BG);
    }

    /* boxed table: bottom rule */
    con_goto(label_col - 2, 12 + REQ_COUNT);
    con_attr(COL_DIM, COL_BG);
    {
        char bot[96];
        int w = 0;
        int width = status_col - label_col + 9;
        while (w < width && w < 94) bot[w++] = '-';
        bot[w] = 0;
        con_print(bot);
    }

    con_goto(8, 14 + REQ_COUNT);
    con_attr(rr->passed ? COL_OK : COL_FAIL, COL_BG);
    con_print(rr->passed ? "VALIDATION PASSED" : "VALIDATION FAILED");
    con_attr(COL_TEXT, COL_BG);
    if (rr->warn_count > 0) {
        con_printf("  (%d warning%s - booting with limited capability)",
                   rr->warn_count, rr->warn_count == 1 ? "" : "s");
    }

    gBS->Stall(1500000);
}

static void report_screen(const struct hw_info *hw, const struct cpu_info *cpu,
                          const struct boot_memory_map *mm,
                          const struct kernel_facts *kf)
{
    draw_header(-1);

    con_center(9, "J A R O S   S Y S T E M   R E P O R T");
    con_attr(COL_DIM, COL_BG);
    con_center(10, "--------------------------------------");
    con_attr(COL_TEXT, COL_BG);

    int c = 10;
    char line[120];

    /* CPU line: brand string, or vendor if no brand */
    const char *cpu_name = cpu->brand[0] ? cpu->brand : cpu->vendor;
    bl_snprintf(line, sizeof(line), "CPU:          %.44s", cpu_name);
    con_goto(c, 12); con_print(line);

    bl_snprintf(line, sizeof(line), "Architecture: x86_64  (family 0x%x, model 0x%x, "
                 "stepping 0x%x)", cpu->family, cpu->model, cpu->stepping);
    con_goto(c, 13); con_print(line);

    bl_snprintf(line, sizeof(line), "Memory:       %llu MiB usable / %llu MiB total",
                 mm->usable_bytes >> 20, mm->total_bytes >> 20);
    con_goto(c, 14); con_print(line);

    bl_snprintf(line, sizeof(line), "Firmware:     UEFI %u.%u (%.24s)%s",
                 hw->efi_revision >> 16, hw->efi_revision & 0xFFFF,
                 hw->fw_vendor,
                 hw->secure_boot == 1 ? "  [Secure Boot ON]"
                 : hw->secure_boot == 0 ? "  [Secure Boot OFF]" : "");
    con_goto(c, 15); con_print(line);

    bl_snprintf(line, sizeof(line), "Graphics:     %ux%u, %u bpp, fb 0x%lx",
                 hw->gfx.width, hw->gfx.height, hw->gfx.bpp,
                 (uint64_t)hw->gfx.fb_addr);
    con_goto(c, 16); con_print(line);

    bl_snprintf(line, sizeof(line), "Boot Device:  %.40s (%u Block I/O device%s)",
                 hw->boot_dev_desc, hw->block_io_devices,
                 hw->block_io_devices == 1 ? "" : "s");
    con_goto(c, 17); con_print(line);

    bl_snprintf(line, sizeof(line), "Kernel:       %llu KiB, entry 0x%lx",
                 (kf->memsz + 1023) / 1024, kf->entry);
    con_goto(c, 18); con_print(line);

    if (kf->kernel_file && kf->self_file) {
        bl_snprintf(line, sizeof(line),
                    "Install:      available (%.16s + %.16s held in memory)",
                    "BOOTX64.EFI", "KERNEL.ELF");
        con_goto(c, 19); con_print(line);
    } else {
        bl_snprintf(line, sizeof(line), "Install:      live-only (payload not retained)");
        con_goto(c, 19); con_print(line);
    }

    con_goto(c, 21);
    con_attr(COL_OK, COL_BG);
    con_print("System Validation: PASSED");
    con_attr(COL_TEXT, COL_BG);

    con_goto(c, 23);
    con_attr(COL_AMBER, COL_BG);
    con_print("Starting JarOS...");
    con_attr(COL_TEXT, COL_BG);

    serial_printf("[boot] report: validation PASSED, starting kernel\n");
    gBS->Stall(1800000);
}

/* ------------------------------------------------------------------ */
/* main                                                                */
/* ------------------------------------------------------------------ */

EFI_STATUS efi_main(EFI_HANDLE ImageHandle, EFI_SYSTEM_TABLE *SystemTable)
{
    EFI_STATUS status;
    gImageHandle = ImageHandle;
    gST = SystemTable;
    gBS = SystemTable->BootServices;
    gRT = SystemTable->RuntimeServices;

    serial_init();
    serial_printf("\nJAROS BOOTLOADER " JAROS_VERSION_STRING " (UEFI x86-64)\n");
    serial_printf("[boot] firmware: %s\n", SystemTable->Hdr.Signature == 0x5453595320494249ULL
                  ? "EFI System Table signature valid" : "UNEXPECTED ST signature");

    gBS->SetWatchdogTimer(0, 0, 0, NULL);
    console_init(SystemTable);
    serial_printf("[boot] console: %s\n", "ready");

    struct cpu_info cpu;
    struct hw_info hw;
    struct boot_memory_map mm;
    struct kernel_image kern;
    struct kernel_facts kf;
    struct requirements_result rr;

    for (int i = 0; i < (int)sizeof(kf); i++)
        ((uint8_t *)&kf)[i] = 0;

    /* ---- screen 1: boot steps -------------------------------------- */
    boot_screen_redraw();

    /* step 0: UEFI environment */
    step_begin(STEP_UEFI_ENV);
    if (SystemTable->Hdr.Signature != 0x5453595320494249ULL) {
        step_fail(STEP_UEFI_ENV);
        fatal("UEFI environment check failed",
              "EFI System Table signature mismatch", EFI_LOAD_ERROR);
    }
    step_done(STEP_UEFI_ENV);
    serial_printf("[boot] UEFI environment: UEFI %u.%u, vendor %s\n",
                  (uint32_t)(SystemTable->Hdr.Revision >> 16),
                  (uint32_t)(SystemTable->Hdr.Revision & 0xFFFF), "UEFI");

    /* step 1: bootloader self test */
    step_begin(STEP_BOOTLOADER);
    {
        void *probe = NULL;
        status = gBS->AllocatePool(EFI_LOADER_DATA, 64, &probe);
        if (EFI_ERROR(status) || !probe) {
            step_fail(STEP_BOOTLOADER);
            fatal("Bootloader self-test failed",
                  "UEFI pool allocation unavailable", status);
        }
        status = gBS->FreePool(probe);
        if (EFI_ERROR(status)) {
            step_fail(STEP_BOOTLOADER);
            fatal("Bootloader self-test failed",
                  "UEFI pool free failed", status);
        }
    }
    step_done(STEP_BOOTLOADER);
    serial_printf("[boot] bootloader: self-test OK (pool alloc/free, serial)\n");

    /* step 2: memory map */
    step_begin(STEP_MEMORY_MAP);
    status = memmap_acquire(&mm);
    if (EFI_ERROR(status)) {
        step_fail(STEP_MEMORY_MAP);
        fatal("Memory map retrieval failed", status_name(status), status);
    }
    step_done(STEP_MEMORY_MAP);
    serial_printf("[boot] memory map: %lu entries, %llu MiB total, "
                  "%llu MiB usable\n", mm.entries, mm.total_bytes >> 20,
                  mm.usable_bytes >> 20);

    /* step 3: CPU info */
    step_begin(STEP_CPU_INFO);
    cpuid_query(&cpu);
    serial_printf("[boot] cpu: %s | %s\n", cpu.vendor, cpu.brand);
    serial_printf("[boot] cpu: family 0x%x model 0x%x stepping 0x%x, %u logical\n",
                  cpu.family, cpu.model, cpu.stepping, cpu.logical_processors);
    serial_printf("[boot] cpu: long-mode %s, nx %s\n",
                  cpu.has_long_mode ? "yes" : "no", cpu.has_nx ? "yes" : "no");
    step_done(STEP_CPU_INFO);

    /* step 4: graphics output */
    step_begin(STEP_GRAPHICS);
    {
        EFI_LOADED_IMAGE_PROTOCOL *li = NULL;
        static EFI_GUID liGuid = EFI_LOADED_IMAGE_PROTOCOL_GUID;
        status = gBS->HandleProtocol(ImageHandle, &liGuid, (void **)&li);
        if (EFI_ERROR(status) || !li) {
            step_fail(STEP_GRAPHICS);
            fatal("Hardware detection failed",
                  "LoadedImage protocol unavailable", status);
        }

        hwinfo_detect(&hw, li);
        status = hwinfo_init_graphics(&hw);
        if (EFI_ERROR(status)) {
            step_fail(STEP_GRAPHICS);
            fatal("Graphics initialization failed",
                  "no usable GOP mode found", status);
        }
        boot_screen_redraw();  /* SetMode may have cleared the screen */
    }
    step_done(STEP_GRAPHICS);
    serial_printf("[boot] graphics: %ux%u %u bpp, fb=0x%lx, pitch=%u, %s\n",
                  hw.gfx.width, hw.gfx.height, hw.gfx.bpp,
                  (uint64_t)hw.gfx.fb_addr, hw.gfx.pitch,
                  hwinfo_gfx_format_name(hw.gfx.format));
    serial_printf("[boot] boot device: %s (block %u B, %lu Block I/O device%s)\n",
                  hw.boot_dev_desc, hw.boot_block_size, hw.block_io_devices,
                  hw.block_io_devices == 1 ? "" : "s");

    /* step 5: kernel image */
    step_begin(STEP_KERNEL_IMAGE);
    {
        EFI_LOADED_IMAGE_PROTOCOL *li = NULL;
        static EFI_GUID liGuid = EFI_LOADED_IMAGE_PROTOCOL_GUID;
        status = gBS->HandleProtocol(ImageHandle, &liGuid, (void **)&li);
        if (EFI_ERROR(status) || !li) {
            step_fail(STEP_KERNEL_IMAGE);
            fatal("Kernel location failed",
                  "LoadedImage protocol unavailable", status);
        }
        status = elf_read(&kern, li->DeviceHandle);
        if (EFI_ERROR(status)) {
            step_fail(STEP_KERNEL_IMAGE);
            fatal("Kernel image not found",
                  "EFI/BOOT/KERNEL.ELF missing on the boot filesystem", status);
        }
    }
    step_done(STEP_KERNEL_IMAGE);
    serial_printf("[boot] kernel image: %llu bytes\n", kern.file_size);

    /* step 6: kernel validation */
    step_begin(STEP_KERNEL_VALID);
    status = elf_validate(&kern);
    if (EFI_ERROR(status)) {
        step_fail(STEP_KERNEL_VALID);
        fatal("Kernel validation failed",
              "ELF64 header/program header check", status);
    }
    elf_fill_facts(&kern);
    kf.valid = TRUE;
    kf.memsz = kern.total_memsz;
    kf.min_paddr = kern.min_paddr;
    kf.max_paddr = kern.max_paddr;
    kf.entry = kern.entry;

    /* step 7 (0.3.0): install payload - keep our own image in memory so
     * the kernel's `install` command can build a bootable hard disk */
    step_begin(STEP_INSTALL_PAYLOAD);
    {
        uint8_t *self = NULL;
        uint64_t self_size = 0;
        status = self_read(&self, &self_size);
        if (!EFI_ERROR(status) && self && self_size) {
            kf.self_file = self;
            kf.self_file_size = self_size;
            kf.kernel_file = kern.file;        /* kept alive on purpose */
            kf.kernel_file_size = kern.file_size;
            step_done(STEP_INSTALL_PAYLOAD);
            serial_printf("[boot] install payload: BOOTX64.EFI %lu B + "
                          "KERNEL.ELF %lu B retained for the installer\n",
                          self_size, kern.file_size);
        } else {
            /* optional capability: boot continues, `install` will report
             * that the payload is unavailable */
            step_warn(STEP_INSTALL_PAYLOAD);
            serial_printf("[boot] install payload: unavailable "
                          "(status 0x%lx) - live-only boot\n",
                          (uint64_t)status);
        }
    }
    step_done(STEP_KERNEL_VALID);
    serial_printf("[boot] kernel ELF: ET_EXEC x86_64, %d PT_LOAD, "
                  "entry 0x%lx, image 0x%lx-0x%lx\n",
                  kern.load_count, kern.entry, kern.min_paddr, kern.max_paddr);

    /* ---- screen 2: requirements ------------------------------------ */
    requirements_check(&rr, &cpu, &hw, &mm, &kf);
    serial_printf("[boot] requirements: %d OK, %d WARN, %d FAIL\n",
                  rr.ok_count, rr.warn_count, rr.fail_count);
    for (int i = 0; i < REQ_COUNT; i++)
        serial_printf("[boot]   %-24s %s %s\n", rr.items[i].name,
                      rr.items[i].status == REQ_OK ? "[ OK ]"
                      : rr.items[i].status == REQ_WARN ? "[WARN]" : "[FAIL]",
                      rr.items[i].detail);
    requirements_screen(&rr);

    if (!rr.passed) {
        con_clear();
        con_attr(COL_FAIL, COL_BG);
        con_center(4, "  S Y S T E M   V A L I D A T I O N   F A I L E D  ");
        con_attr(COL_TEXT, COL_BG);
        for (int i = 0; i < REQ_COUNT; i++) {
            if (rr.items[i].status != REQ_FAIL) continue;
            char line[120];
            bl_snprintf(line, sizeof(line), "%s - %s", rr.items[i].name,
                        rr.items[i].detail);
            con_center(6 + i, line);
        }
        con_attr(COL_DIM, COL_BG);
        con_center(16, "A required feature is missing. JarOS cannot continue.");
        con_center(18, JAROS_PROJECT_URL);
        con_attr(COL_TEXT, COL_BG);
        serial_printf("[boot] FATAL: critical requirement failed - halted\n");
        for (;;)
            gBS->Stall(1000000);
    }

    /* ---- screen 3: report + load + hand-off ------------------------- */
    report_screen(&hw, &cpu, &mm, &kf);

    status = elf_load(&kern);
    if (EFI_ERROR(status)) {
        fatal("Kernel load failed", "copying PT_LOAD segments", status);
    }

    status = boot_handoff(&cpu, &hw, &kf);
    /* hand-off never returns on success */
    fatal("Kernel hand-off failed", "boot_handoff returned", status);

    return EFI_LOAD_ERROR;  /* unreachable */
}
