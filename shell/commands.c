/*
 * JarOS 0.4.1 - JarOS live shell commands.
 *
 * Every command is real: hardware facts come from the boot protocol /
 * CPUID / UEFI memory map / RTC / ATA, the uptime comes from the PIT
 * tick counter, reboot and shutdown go through EFI runtime services
 * with legacy fallbacks, and `install` stamps a real MBR + FAT16
 * bootable volume on the selected hard disk. Commands that need
 * something the machine cannot provide say so instead of printing
 * fake output.
 */
#include "commands.h"
#include "parser.h"
#include "history.h"
#include "../kernel/console/console.h"
#include "../kernel/console/font.h"
#include "../kernel/drivers/serial.h"
#include "../kernel/drivers/ata.h"
#include "../kernel/drivers/mkboot.h"
#include "../kernel/drivers/keyboard.h"
#include "../kernel/arch/x86_64/pit.h"
#include "../kernel/arch/x86_64/rtc.h"
#include "../kernel/arch/x86_64/cpuid.h"
#include "../kernel/arch/x86_64/power.h"
#include "../kernel/mm/pmm.h"
#include "../kernel/core/kernel.h"
#include "jaros/version.h"
#include <stddef.h>
#include <stdarg.h>

/* the shell's history ring (set by the shell at startup) */
extern struct command_history *shell_hist_ptr;
struct command_history *shell_hist_ptr;

/* line confirmation helper used by `install` (exposed to shell.c) */
int shell_confirm(const char *question);

#define ECHO_MAX 512

/* ---- tiny output helpers -------------------------------------------- */

static void out_amber(const char *s) { console_set_color(JCOL_AMBER, JCOL_BG); console_write(s); console_set_color(JCOL_WHITE, JCOL_BG); }
static void out_gray(const char *s)  { console_set_color(JCOL_GRAY, JCOL_BG); console_write(s); console_set_color(JCOL_WHITE, JCOL_BG); }
static void out_green(const char *s) { console_set_color(JCOL_GREEN, JCOL_BG); console_write(s); console_set_color(JCOL_WHITE, JCOL_BG); }
static void out_red(const char *s)   { console_set_color(JCOL_RED, JCOL_BG); console_write(s); console_set_color(JCOL_WHITE, JCOL_BG); }
static void nl(void)                 { console_write("\n"); }

/* "key   : value" line, printf-style value */
static void kv(const char *key, const char *fmt, ...)
{
    console_set_color(JCOL_GRAY, JCOL_BG);
    kprintf("%-20s ", key);
    console_set_color(JCOL_WHITE, JCOL_BG);
    va_list ap;
    va_start(ap, fmt);
    kvprintf(fmt, ap);
    va_end(ap);
    console_write("\n");
}

/* rule line like "--- section ---" */
static void section(const char *title)
{
    nl();
    out_green(title);
    nl();
}

/* ---- commands -------------------------------------------------------- */

static void cmd_help(int argc, char *argv[])
{
    (void)argc; (void)argv;
    out_green("JarOS live shell - command reference\n");
    out_gray("Version ");
    console_write(JAROS_VERSION_STRING);
    out_gray(" - every command is real, no demo output.\n\n");

    section("SYSTEM");
    static const struct { const char *cmd; const char *desc; } t1[] = {
        { "sysinfo",  "system summary (CPU, memory, firmware, boot)" },
        { "cpuinfo",  "processor details + CPUID feature flags" },
        { "meminfo",  "UEFI memory map + kernel heap usage" },
        { "bootinfo", "boot protocol internals (addresses, flags)" },
        { "uptime",   "time elapsed since boot" },
        { "date",     "RTC date/time (only if the clock is sane)" },
        { "version",  "JarOS version + build stamp" },
    };
    for (unsigned i = 0; i < sizeof(t1) / sizeof(t1[0]); i++) {
        out_amber("  ");
        kprintf("%-10s", t1[i].cmd);
        out_gray(" ");
        console_write(t1[i].desc);
        nl();
    }

    section("SHELL");
    static const struct { const char *cmd; const char *desc; } t2[] = {
        { "echo",     "print the given text" },
        { "history",  "list previously entered commands" },
        { "clear",    "clear the terminal" },
        { "help",     "this command reference" },
    };
    for (unsigned i = 0; i < sizeof(t2) / sizeof(t2[0]); i++) {
        out_amber("  ");
        kprintf("%-10s", t2[i].cmd);
        out_gray(" ");
        console_write(t2[i].desc);
        nl();
    }

    section("TERMINAL");
    static const struct { const char *cmd; const char *desc; } t3[] = {
        { "br",       "bigger terminal font (zoom in)" },
        { "sr",       "smaller terminal font (zoom out)" },
    };
    for (unsigned i = 0; i < sizeof(t3) / sizeof(t3[0]); i++) {
        out_amber("  ");
        kprintf("%-10s", t3[i].cmd);
        out_gray(" ");
        console_write(t3[i].desc);
        nl();
    }

    section("DISK & INSTALL");
    static const struct { const char *cmd; const char *desc; } t4[] = {
        { "install",  "install JarOS to a hard disk (with confirmation)" },
        { "diskinfo", "list detected ATA disks" },
    };
    for (unsigned i = 0; i < sizeof(t4) / sizeof(t4[0]); i++) {
        out_amber("  ");
        kprintf("%-10s", t4[i].cmd);
        out_gray(" ");
        console_write(t4[i].desc);
        nl();
    }

    section("POWER");
    static const struct { const char *cmd; const char *desc; } t5[] = {
        { "reboot",   "restart the machine" },
        { "hiss",     "power off (quiet shutdown)" },
        { "shutdown", "power off with a goodbye message" },
    };
    for (unsigned i = 0; i < sizeof(t5) / sizeof(t5[0]); i++) {
        out_amber("  ");
        kprintf("%-10s", t5[i].cmd);
        out_gray(" ");
        console_write(t5[i].desc);
        nl();
    }

    nl();
    out_gray("Type a command and press Enter. Arrow keys browse the history.\n");
    nl();
}

static void cmd_clear(int argc, char *argv[])
{
    (void)argc; (void)argv;
    console_clear();
}

static void cmd_version(int argc, char *argv[])
{
    (void)argc; (void)argv;
    out_green("JarOS ");
    kprintf("%s", JAROS_VERSION_STRING);
    out_green(" \"");
    console_write(JAROS_CODENAME);
    out_green("\"\n");
    out_gray("custom UEFI bootloader + independent x86-64 kernel + live shell\n");
    kprintf("kernel build: %s\n", JAROS_BUILD_DATE);
}

static void cmd_about(int argc, char *argv[])
{
    (void)argc; (void)argv;
    out_green("About JarOS\n\n");
    console_write(
        "JarOS is a lightweight, independent operating system - built to\n"
        "be small and simple, yet professional. Where Linux and Windows\n"
        "ship decades of accumulated weight, JarOS takes you closer to\n"
        "the machine: a custom UEFI bootloader, a from-scratch x86-64\n"
        "kernel and a live shell, all written by hand, with no third\n"
        "party bootloader, kernel or libc involved.\n\n");
    out_gray("The goal: an OS you fully control and fully understand.\n\n");
    kv("version", "%s (\"%s\")", JAROS_VERSION_STRING, JAROS_CODENAME);
    kv("project", "%s", JAROS_PROJECT_URL);
    kv("licence", "MIT");
    nl();
}

static void cmd_sysinfo(int argc, char *argv[])
{
    (void)argc; (void)argv;
    struct jaros_boot_info *bi = g_boot_info;
    struct kcpu_info cpu;
    kcpu_query(&cpu);

    out_green("JAROS SYSTEM INFORMATION\n\n");
    kv("system", "JarOS %s (live)", JAROS_VERSION_STRING);
    kv("architecture", "x86-64");
    kv("processor", "%s", cpu.brand[0] ? cpu.brand : cpu.vendor);
    kv("cpus", "%u logical", bi->cpu_logical_processors);
    kv("memory", "%llu MiB usable / %llu MiB total",
       bi->mem_usable_bytes >> 20, bi->mem_total_bytes >> 20);
    if (bi->flags & JAROS_BOOT_F_BIOS_BOOT)
        kv("firmware", "BIOS (%.24s)", bi->fw_vendor);
    else
        kv("firmware", "UEFI %u.%u (%.24s)", bi->efi_revision >> 16,
           bi->efi_revision & 0xFFFF, bi->fw_vendor);
    kv("secure boot", "%s", bi->secure_boot == 1 ? "enabled"
       : bi->secure_boot == 0 ? "disabled" : "unknown");
    kv("graphics", "%ux%u, %u bpp", bi->fb_width, bi->fb_height, bi->fb_bpp);
    kv("boot device", "%s", bi->boot_dev_desc);
    {
        struct rtc_time t;
        if (rtc_read(&t))
            kv("date", "%u-%02u-%02u %02u:%02u:%02u (RTC)", t.year, t.month,
               t.day, t.hour, t.minute, t.second);
        else
            kv("date", "no valid time source (RTC invalid)");
    }
    kv("uptime", "%llu seconds", pit_ticks() / 100);
    nl();
}

static void cmd_cpuinfo(int argc, char *argv[])
{
    (void)argc; (void)argv;
    struct kcpu_info cpu;
    kcpu_query(&cpu);

    out_green("PROCESSOR INFORMATION\n\n");
    kv("vendor", "%s", cpu.vendor);
    kv("brand", "%s", cpu.brand[0] ? cpu.brand : "(not available)");
    kv("signature", "family 0x%x, model 0x%x, stepping 0x%x",
       cpu.family, cpu.model, cpu.stepping);
    kv("architecture", "%s", cpu.has_long_mode ? "x86-64 (long mode)"
                                                : "32-bit only");
    kv("logical processors", "%u", cpu.logical_processors);
    kv("execute disable (NX)", "%s", cpu.has_nx ? "present" : "absent");
    nl();

    out_gray("cpuid feature flags:\n  ");
    static const struct { uint32_t reg, bit; const char *name; } feats[] = {
        { 0, 0, "fpu" }, { 0, 4, "tsc" }, { 0, 5, "msr" },
        { 0, 9, "apic" }, { 0, 23, "mmx" }, { 0, 25, "sse" },
        { 0, 26, "sse2" },
        { 1, 0, "sse3" }, { 1, 9, "ssse3" }, { 1, 19, "sse4.1" },
        { 1, 20, "sse4.2" }, { 1, 25, "aes" }, { 1, 28, "avx" },
        { 1, 27, "osxsave" },
        { 2, 29, "lm" }, { 2, 20, "nx" }, { 2, 11, "syscall" },
        { 2, 26, "pdpe1gb" },
    };
    for (unsigned i = 0; i < sizeof(feats) / sizeof(feats[0]); i++) {
        uint32_t reg = feats[i].reg == 0 ? cpu.feat_edx1
                     : feats[i].reg == 1 ? cpu.feat_ecx1
                     : cpu.feat_edx81;
        console_set_color((reg >> feats[i].bit) & 1 ? JCOL_GREEN : JCOL_GRAY,
                          JCOL_BG);
        console_write(feats[i].name);
        console_write("  ");
    }
    console_set_color(JCOL_WHITE, JCOL_BG);
    nl();
    nl();
}

static const char *memtype_name(uint32_t t)
{
    switch (t) {
    case 0:  return "Reserved";
    case 1:  return "LoaderCode";
    case 2:  return "LoaderData";
    case 3:  return "BootServicesCode";
    case 4:  return "BootServicesData";
    case 5:  return "RuntimeServicesCode";
    case 6:  return "RuntimeServicesData";
    case 7:  return "Usable";
    case 8:  return "Unusable";
    case 9:  return "ACPIReclaim";
    case 10: return "ACPINVS";
    case 11: return "MMIO";
    case 12: return "MMIOPort";
    case 13: return "PalCode";
    case 14: return "Persistent";
    default: return "Unknown";
    }
}

static void cmd_meminfo(int argc, char *argv[])
{
    (void)argc; (void)argv;
    struct jaros_boot_info *bi = g_boot_info;

    out_green("MEMORY MAP (UEFI snapshot at ExitBootServices)\n\n");
    out_gray("  type                start          pages        size\n");

    uint64_t total = 0, usable = 0;
    for (uint64_t off = 0; off < bi->mmap_size; off += bi->mmap_desc_size) {
        struct jaros_memory_descriptor *d =
            (struct jaros_memory_descriptor *)(uintptr_t)(bi->mmap_addr + off);
        uint64_t bytes = d->page_count * 4096ULL;
        if (d->type != 11 && d->type != 12)   /* skip EfiMemoryMappedIO */
            total += bytes;
        if (d->type == 7)
            usable += bytes;
        console_set_color(d->type == 7 ? JCOL_WHITE : JCOL_GRAY, JCOL_BG);
        kprintf("  %-18s 0x%010llx %8llu %8llu KiB\n", memtype_name(d->type),
                d->physical_start, d->page_count, bytes >> 10);
    }
    console_set_color(JCOL_WHITE, JCOL_BG);
    console_write("\n");
    kv("total detected", "%llu MiB", total >> 20);
    kv("usable memory", "%llu MiB", usable >> 20);
    kv("kernel image", "%llu KiB", bi->kernel_image_size >> 10);
    kv("kernel stack", "%llu KiB", bi->kernel_stack_size >> 10);
    kv("kernel heap used", "%llu KiB", pmm_heap_used() >> 10);
    kv("kernel heap free", "%llu MiB",
       (pmm_heap_total() - pmm_heap_used()) >> 20);
    kv("map entries", "%llu", bi->mmap_entries);
    nl();
}

static void cmd_uptime(int argc, char *argv[])
{
    (void)argc; (void)argv;
    uint64_t ticks = pit_ticks();
    out_green("up ");
    kprintf("%llu.%02llu seconds", ticks / 100, ticks % 100);
    console_set_color(JCOL_GRAY, JCOL_BG);
    kprintf("  (PIT @ 100 Hz, %llu timer interrupts)", ticks);
    console_set_color(JCOL_WHITE, JCOL_BG);
    nl();
}

static void cmd_bootinfo(int argc, char *argv[])
{
    (void)argc; (void)argv;
    struct jaros_boot_info *bi = g_boot_info;

    out_green("BOOT PROTOCOL DETAILS\n\n");
    kv("magic", "JAROSB01 (verified)");
    kv("protocol version", "%u", bi->protocol_version);
    kv("bootloader", "%s", bi->bootloader_version);
    kv("boot mode", "%s", bi->flags & JAROS_BOOT_F_BIOS_BOOT ? "BIOS" : "UEFI");
    if (!(bi->flags & JAROS_BOOT_F_BIOS_BOOT))
        kv("EFI revision", "%u.%u", bi->efi_revision >> 16,
           bi->efi_revision & 0xFFFF);
    kv("memory map @", "0x%llx", bi->mmap_addr);
    kv("kernel base", "0x%llx", bi->kernel_phys_base);
    kv("kernel entry", "0x%llx", bi->kernel_entry);
    kv("kernel stack top", "0x%llx", bi->kernel_stack_top);
    kv("framebuffer", "0x%llx", bi->fb_addr);
    kv("RSDP", "0x%llx", bi->rsdp_addr);
    kv("runtime services", "0x%llx", bi->runtime_services);
    if (bi->flags & JAROS_BOOT_F_TIME_VALID)
        kv("boot wall clock", "%u-%02u-%02u %02u:%02u:%02u",
           bi->boot_year, bi->boot_month, bi->boot_day,
           bi->boot_hour, bi->boot_minute, bi->boot_second);
    else
        kv("boot wall clock", "not available");
    kv("exit boot services", "%s",
       (bi->flags & JAROS_BOOT_F_EXITED_BS) ? "called" : "no");
    if (bi->flags & JAROS_BOOT_F_BOOT_FILES) {
        kv("install payload", "%u file%s in memory",
           bi->install_count, bi->install_count == 1 ? "" : "s");
        for (uint32_t i = 0; i < bi->install_count && i < 4; i++)
            kv("  slot", "%s (%llu B at 0x%llx)",
               bi->install_files[i].name,
               bi->install_files[i].size, bi->install_files[i].addr);
    } else {
        kv("install payload", "not retained (live-only boot)");
    }
    nl();
}

static void cmd_echo(int argc, char *argv[])
{
    char out[ECHO_MAX];
    parse_join(argv, argc, out, sizeof(out));
    console_write(out);
    nl();
}

static void cmd_date(int argc, char *argv[])
{
    (void)argc; (void)argv;
    struct rtc_time t;
    if (!rtc_read(&t)) {
        out_red("date: no valid time source - RTC is not sane\n");
        return;
    }
    kprintf("%u-%02u-%02u %02u:%02u:%02u (RTC)\n",
            t.year, t.month, t.day, t.hour, t.minute, t.second);
}

static void cmd_history(int argc, char *argv[])
{
    (void)argc; (void)argv;
    if (!shell_hist_ptr || history_count(shell_hist_ptr) == 0) {
        out_gray("history is empty\n");
        return;
    }
    int n = history_count(shell_hist_ptr);
    int avail = n < JAROS_HISTORY_MAX ? n : JAROS_HISTORY_MAX;
    for (int pos = avail - 1; pos >= 0; pos--) {
        const char *l = history_get(shell_hist_ptr, pos);
        if (!l)
            continue;
        out_gray("  ");
        kprintf("%4d  ", n - pos);
        console_write(l);
        nl();
    }
}

/* ---- terminal zoom (br / sr) ---------------------------------------- */

/* five font sizes, ~25% apart: 8x16, 10x20, 12x24, 14x28, 16x32 */

static void zoom_report(int prev_size)
{
    int size = console_get_scale();
    console_clear();
    out_green("terminal font: ");
    kprintf("%dx%d", console_cell_w(), console_cell_h());
    console_set_color(JCOL_GRAY, JCOL_BG);
    kprintf("  (size %d of 5, was %dx%d)", size + 1,
            jaros_font_specs[prev_size].w, jaros_font_specs[prev_size].h);
    console_set_color(JCOL_WHITE, JCOL_BG);
    nl();
    out_gray("br = bigger, sr = smaller\n");
    nl();
}

static void cmd_br(int argc, char *argv[])
{
    (void)argc; (void)argv;
    int s = console_get_scale();
    if (console_set_scale(s + 1) == 0)
        zoom_report(s);
    else
        out_red("br: already at maximum size\n");
}

static void cmd_sr(int argc, char *argv[])
{
    (void)argc; (void)argv;
    int s = console_get_scale();
    if (console_set_scale(s - 1) == 0)
        zoom_report(s);
    else
        out_red("sr: already at minimum size\n");
}

/* ---- disk + install -------------------------------------------------- */

static void cmd_diskinfo(int argc, char *argv[])
{
    (void)argc; (void)argv;
    int n = ata_probe();
    if (n == 0) {
        out_red("diskinfo: no ATA disks detected\n");
        out_gray("(the ATA driver probes the legacy IDE bus only - NVMe,\n"
                 "SATA/AHCI, SCSI and USB disks are not listed yet)\n");
        return;
    }
    out_green("DETECTED DISKS\n\n");
    out_gray("  #  device            model                     size\n");
    for (int i = 0; i < n; i++) {
        struct ata_disk *d = ata_get(i);
        if (!d)
            continue;
        const char *pos = d->primary ? (d->master ? "primary master"
                                      : "primary slave")
                    : (d->master ? "secondary master" : "secondary slave");
        console_set_color(JCOL_WHITE, JCOL_BG);
        kprintf("  %d  %-17s %-24s ", i, pos, d->model);
        console_set_color(JCOL_AMBER, JCOL_BG);
        kprintf("%llu MiB", d->bytes >> 20);
        console_set_color(JCOL_WHITE, JCOL_BG);
        kprintf(" (%u B/sector)\n", d->sector_size);
    }
    nl();
}

static void cmd_install(int argc, char *argv[])
{
    (void)argc; (void)argv;
    struct jaros_boot_info *bi = g_boot_info;

    out_green("JAROS INSTALLER\n\n");

    /* 1 - payload ---------------------------------------------------- */
    if (!(bi->flags & JAROS_BOOT_F_BOOT_FILES) || bi->install_count < 2) {
        out_red("install: boot images not held in memory by this boot\n");
        out_gray("(the bootloader could not retain its own image - install\n"
                 "is only available when booting the official ISO)\n");
        return;
    }

    /* 2 - target disk ------------------------------------------------- */
    int n = ata_probe();
    if (n == 0) {
        out_red("install: no ATA hard disks detected on this machine\n\n");
        out_gray("The installer writes to disks on the legacy ATA/IDE bus.\n"
                 "NVMe, SATA/AHCI, SCSI and USB disks are not visible\n"
                 "to it yet.\n\n");
        out_amber("How to give the installer a target disk:\n");
        out_gray("  VMware : VM Settings -> Add -> Hard Disk -> Bus: IDE\n"
                 "  QEMU   : -hda jaros.img  or\n"
                 "           -drive file=jaros.img,format=raw,if=ide\n\n"
                 "Then reboot this live ISO and run 'install' again.\n");
        klog("[install] no ATA disk found (IDE bus empty)\n");
        return;
    }

    out_gray("target disks:\n");
    for (int i = 0; i < n; i++) {
        struct ata_disk *d = ata_get(i);
        if (!d)
            continue;
        kprintf("  [%d] %-24s %llu MiB\n", i, d->model, d->bytes >> 20);
    }
    nl();

    /* choose disk 0 (the first hard disk) - interactive selection is
     * planned; the installer currently writes the first ATA disk */
    struct ata_disk *target = ata_get(0);
    if (!target) {
        out_red("install: first ATA disk not usable\n");
        return;
    }

    kprintf("about to install JarOS %s on:\n\n", JAROS_VERSION_STRING);
    out_amber("  ");
    kprintf("%.24s (%llu MiB)\n\n", target->model, target->bytes >> 20);
    out_red("WARNING: everything on this disk will be destroyed.\n");
    console_write("A new MBR and a FAT16 boot volume will be written.\n\n");
    out_gray("Continue? Type 'yes' to proceed: ");

    /* confirmation read (blocking, same line editor rules) */
    char answer[16];
    int ai = 0;
    for (;;) {
        if (!kbd_available()) {
            __asm__ volatile("hlt");
            continue;
        }
        int k = kbd_getkey();
        if (k == -127)
            continue;
        if (k == '\n')
            break;
        if (k == '\b') {
            if (ai > 0) { ai--; console_putc('\b'); }
            continue;
        }
        if (k >= ' ' && k < 127 && ai < (int)sizeof(answer) - 1) {
            answer[ai++] = (char)k;
            console_putc((char)k);
        }
    }
    answer[ai] = 0;
    console_write("\n\n");
    if (ai != 3 || (answer[0] != 'y' && answer[0] != 'Y') ||
        (answer[1] != 'e' && answer[1] != 'E') ||
        (answer[2] != 's' && answer[2] != 'S')) {
        out_gray("install cancelled - nothing was written.\n");
        return;
    }

    /* 3 - layout ------------------------------------------------------ */
    /* use a fixed comfortable boot partition: 64 MiB at sector 2048.
     * The rest of the disk stays untouched. */
    uint64_t part_start = 2048;
    uint32_t part_sectors = (64u << 20) / 512;   /* 64 MiB */

    if ((uint64_t)part_start + part_sectors > target->sectors) {
        part_sectors = (uint32_t)(target->sectors - part_start);
        if (part_sectors < 4096) {
            out_red("install: target disk too small\n");
            return;
        }
    }

    out_green("Writing boot volume...\n");

    /* 4 - the install payload ----------------------------------------- */
    struct boot_file files[4];
    int fc = 0;
    const uint8_t *mbrcode = NULL;
    for (uint32_t i = 0; i < bi->install_count && fc < 4; i++) {
        struct jaros_install_file *f = &bi->install_files[i];
        files[fc].depth = 0;
        files[fc].name = f->name;
        files[fc].data = (const uint8_t *)(uintptr_t)f->addr;
        files[fc].size = f->size;
        if (f->kind == JAROS_FILE_BIOS_MBR)
            mbrcode = (const uint8_t *)(uintptr_t)f->addr;
        fc++;
    }

    int written = mkboot_write_volume(target, part_start, part_sectors,
                                      files, fc, mbrcode);
    if (written < 0) {
        out_red("install: disk write failed - the volume may be partial.\n");
        klog("[install] FATAL: mkboot_write_volume returned %d\n", written);
        return;
    }

    /* 5 - done -------------------------------------------------------- */
    out_green("Installation complete.\n\n");
    klog("[install] Installation complete.\n");
    kprintf("  bootloader : %.16s (%llu B)\n", "BOOTX64.EFI",
            bi->install_files[0].size);
    kprintf("  kernel     : %.16s (%llu B)\n", "KERNEL.ELF",
            bi->install_files[1].size);
    kprintf("  volume     : FAT16, %u MiB at LBA %llu\n",
            part_sectors / 2048, part_start);
    nl();
    out_amber("JarOS now boots from this disk. Remove the ISO (or set the\n"
               "hard disk first in the boot order) and power on.\n");
    out_gray("Use 'reboot' to restart now.\n");
    nl();
}

/* ---- power ------------------------------------------------------------ */

static void cmd_reboot(int argc, char *argv[])
{
    (void)argc; (void)argv;
    out_green("Rebooting JarOS...\n");
    for (volatile int i = 0; i < 4000000; i++)
        ;   /* drain the console + serial */
    power_reboot();
    out_red("reboot failed - power the machine off manually\n");
}

static void cmd_hiss(int argc, char *argv[])
{
    (void)argc; (void)argv;
    /* quiet power-off: no message, just silence */
    console_cursor_show(0);
    power_shutdown();
    for (;;)
        __asm__ volatile("hlt");
}

static void cmd_shutdown(int argc, char *argv[])
{
    (void)argc; (void)argv;
    out_green("Shutting down JarOS...\n");
    console_write("It is safe to close the virtual machine.\n");
    for (volatile int i = 0; i < 4000000; i++)
        ;
    power_shutdown();
    out_red("shutdown failed - power the machine off manually\n");
    for (;;)
        __asm__ volatile("hlt");
}

/* ---- dispatch --------------------------------------------------------- */

typedef void (*cmd_fn)(int argc, char *argv[]);

static const struct cmd_entry {
    const char *name;
    cmd_fn fn;
    const char *help;
} COMMAND_TABLE[] = {
    { "help",     cmd_help,     "command reference" },
    { "clear",    cmd_clear,    "clear the terminal" },
    { "version",  cmd_version,  "show the JarOS version" },
    { "about",    cmd_about,    "about the JarOS project" },
    { "sysinfo",  cmd_sysinfo,  "show detected system summary" },
    { "cpuinfo",  cmd_cpuinfo,  "show processor information" },
    { "meminfo",  cmd_meminfo,  "show memory map and usage" },
    { "uptime",   cmd_uptime,   "time elapsed since boot" },
    { "bootinfo", cmd_bootinfo, "show boot protocol details" },
    { "echo",     cmd_echo,     "print the given text" },
    { "date",     cmd_date,     "show RTC date/time" },
    { "history",  cmd_history,  "show the command history" },
    { "diskinfo", cmd_diskinfo, "list detected ATA disks" },
    { "install",  cmd_install,  "install JarOS to the hard disk" },
    { "br",       cmd_br,       "bigger terminal font" },
    { "sr",       cmd_sr,       "smaller terminal font" },
    { "reboot",   cmd_reboot,   "restart the machine" },
    { "hiss",     cmd_hiss,     "power off (quiet)" },
    { "shutdown", cmd_shutdown, "power off the machine" },
};

void commands_dispatch(int argc, char *argv[], const char *raw)
{
    (void)raw;

    for (unsigned i = 0; i < sizeof(COMMAND_TABLE) / sizeof(COMMAND_TABLE[0]); i++) {
        const char *a = argv[0], *b = COMMAND_TABLE[i].name;
        while (*a && *b && *a == *b) { a++; b++; }
        if (*a == 0 && *b == 0) {
            COMMAND_TABLE[i].fn(argc, argv);
            return;
        }
    }

    console_set_color(JCOL_RED, JCOL_BG);
    kprintf("jaros: command not found: %s", argv[0]);
    console_set_color(JCOL_GRAY, JCOL_BG);
    console_write(" (type 'help')");
    console_set_color(JCOL_WHITE, JCOL_BG);
    nl();
}
