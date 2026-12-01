/*
 * JarOS 0.2.0 - JarOS live shell commands.
 *
 * Every command is real: hardware facts come from the boot protocol /
 * CPUID / UEFI memory map / RTC, the uptime comes from the PIT tick
 * counter, reboot and shutdown go through EFI runtime services with
 * legacy fallbacks. Commands that need something the machine cannot
 * provide say so instead of printing fake output.
 */
#include "commands.h"
#include "parser.h"
#include "history.h"
#include "../kernel/console/console.h"
#include "../kernel/drivers/serial.h"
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

/* ---- commands -------------------------------------------------------- */

static void cmd_help(int argc, char *argv[])
{
    (void)argc; (void)argv;
    out_green("JarOS live shell - available commands\n\n");
    static const struct { const char *cmd; const char *desc; } t[] = {
        { "help",     "show this command list" },
        { "clear",    "clear the terminal" },
        { "version",  "show the JarOS version" },
        { "about",    "about the JarOS project" },
        { "sysinfo",  "show detected system summary" },
        { "cpuinfo",  "show processor information" },
        { "meminfo",  "show memory map and usage" },
        { "uptime",   "time elapsed since boot" },
        { "bootinfo", "show boot protocol details" },
        { "echo",     "print the given text" },
        { "date",     "show RTC date/time" },
        { "history",  "show the command history" },
        { "reboot",   "restart the machine" },
        { "shutdown", "power off the machine" },
    };
    for (unsigned i = 0; i < sizeof(t) / sizeof(t[0]); i++) {
        out_amber("  ");
        kprintf("%-10s", t[i].cmd);
        out_gray(" ");
        console_write(t[i].desc);
        nl();
    }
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
        "JarOS is an independent computing environment: a custom UEFI\n"
        "bootloader, a from-scratch x86-64 kernel and a live interactive\n"
        "shell - no third party bootloader, kernel or libc involved.\n\n");
    out_gray("version : "); console_write(JAROS_VERSION_STRING " (" JAROS_CODENAME ")\n");
    out_gray("project : "); console_write(JAROS_PROJECT_URL "\n");
    out_gray("licence : MIT\n\n");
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
    kv("boot mode", "UEFI");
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

static void cmd_reboot(int argc, char *argv[])
{
    (void)argc; (void)argv;
    out_green("Rebooting JarOS...\n");
    for (volatile int i = 0; i < 4000000; i++)
        ;   /* drain the console + serial */
    power_reboot();
    out_red("reboot failed - power the machine off manually\n");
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
    { "help",     cmd_help,     "show this command list" },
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
    { "reboot",   cmd_reboot,   "restart the machine" },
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
