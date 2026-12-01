# JarOS 0.2.0 — Shell reference

Live shell prompt: `jaros@live:~$`

Line editing: printable characters, backspace, `Ctrl+C` (as ETX control
code), arrow up/down for history navigation. The cursor blinks while the
shell waits for input. Everything below is a real implementation against
real hardware state; a command that needs something the machine cannot
provide says so instead of printing fake output.

| Command | Behaviour |
|---|---|
| `help` | list every available command |
| `clear` | clear the terminal |
| `version` | JarOS version, codename and build stamp |
| `about` | project description, website, licence |
| `sysinfo` | system summary: version, processor, memory, firmware, Secure Boot, graphics, boot device, date (RTC), uptime |
| `cpuinfo` | vendor, brand string, family/model/stepping, architecture (long mode), logical processors, NX, CPUID feature flags (green = present, gray = absent) |
| `meminfo` | the UEFI memory map snapshot (per-region type/address/size), totals, kernel image/stack/heap usage |
| `uptime` | seconds since kernel start, measured from real PIT ticks @ 100 Hz |
| `bootinfo` | boot protocol details: magic, protocol version, bootloader version, EFI revision, memory map location, kernel base/entry/stack, framebuffer, RSDP, runtime services, boot wall clock, ExitBootServices status |
| `echo <text>` | print `<text>` |
| `date` | RTC date/time — *only* if the RTC reads back sane values |
| `history` | the executed commands, newest last |
| `reboot` | restart the machine (EFI runtime cold reset, keyboard-controller fallback) |
| `shutdown` | power off (EFI runtime shutdown, ACPI S5 via the FADT PM1a control register, QEMU debug-port fallback) |

Unknown commands print `jaros: command not found: <cmd> (type 'help')`.

Examples:

```
jaros@live:~$ sysinfo
JAROS SYSTEM INFORMATION

system               JarOS 0.2.0 (live)
architecture         x86-64
processor            QEMU Virtual CPU version 2.5+
cpus                 1 logical
memory               464 MiB usable / 475 MiB total
firmware             UEFI 2.70 (Debian distribution of EDK II)
secure boot          disabled
graphics             1024x768, 32 bpp
boot device          PNP/CD-ROM (El Torito)
date                 2026-12-01 13:34:25 (RTC)
uptime               6 seconds

jaros@live:~$ uptime
up 12.35 seconds  (PIT @ 100 Hz, 1235 timer interrupts)
```

Design notes:

- history lives in RAM on the kernel heap — powered off means gone, which
  is the correct behaviour for a live environment
- `date` validates the RTC read (update-in-progress window, BCD/binary
  mode, sane ranges) before trusting it; a dead CMOS battery prints
  `date: no valid time source` rather than a fabricated timestamp
- `reboot`/`shutdown` log the request to the serial log, then actually
  reset/power-off the machine
