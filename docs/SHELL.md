# JarOS 0.4.1 — Shell reference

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
| `diskinfo` | list detected ATA/ATAPI disks: position (primary/secondary, master/slave), model, capacity, sector size |
| `install` | **install JarOS to the hard disk**: shows the target disk, warns that it will be erased, waits for a typed `yes`, then writes a real MBR + FAT16 boot volume containing the bootloader and kernel, and reports the result |
| `br` | bigger terminal font (8x16 -> 16x32 -> 24x48 cells) |
| `sr` | smaller terminal font (step back down the scale) |
| `reboot` | restart the machine (EFI runtime cold reset, keyboard-controller fallback) |
| `hiss` | quiet power-off: no message, just ACPI/EFI shutdown |
| `shutdown` | power off with a goodbye message (EFI runtime shutdown, ACPI S5 via the FADT PM1a control register, QEMU debug-port fallback) |

Unknown commands print `jaros: command not found: <cmd> (type 'help')`.

Examples:

```
jaros@live:~$ sysinfo
JAROS SYSTEM INFORMATION

system               JarOS 0.4.1 (live)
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
- `reboot`/`shutdown`/`hiss` log the request to the serial log, then
  actually reset/power-off the machine
- `install` only writes when the bootloader was able to hold its own image
  in memory (the payload is reported on the `bootinfo` screen); booting the
  official ISO always provides it
- `install` is deliberately explicit: it prints exactly what will happen,
  requires typing `yes`, and only then touches the disk — the write itself
  is a bootable MBR + FAT16 volume any UEFI firmware can boot on its own
- `br`/`sr` re-render every cell at the new scale; the console grid
  (columns x rows) is recomputed from the framebuffer size immediately
