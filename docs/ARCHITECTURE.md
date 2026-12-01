# JarOS 0.2.0 — Architecture

## Boot flow (the whole system)

```
UEFI firmware
   |
   |  El Torito Boot Catalog (Platform ID 0xEF) -> jaros/efi.img (FAT16)
   |  firmware mounts the FAT image, launches EFI/BOOT/BOOTX64.EFI
   v
JarOS bootloader                      boot/bootloader/
   |
   |  1. UEFI environment check      system table signature + revision
   |  2. bootloader self-test         pool alloc/free, serial, watchdog off
   |  3. memory map                   GetMemoryMap into a static buffer
   |  4. CPU identification          CPUID (vendor/brand/family/model/
   |                                   features/logical CPUs, long mode, NX)
   |  5. graphics output              GOP query/select 1024x768x32
   |  6. kernel image located         SimpleFileSystem -> EFI/BOOT/KERNEL.ELF
   |  7. kernel validation            full ELF64 header set check
   |  8. requirements validation      7 checks, CRITICAL vs OPTIONAL
   |  9. system report                detected values only
   | 10. segment loading              PT_LOAD -> p_paddr, .bss zeroed
   | 11. boot info block              struct jaros_boot_info
   | 12. ExitBootServices             fresh map key, 3 retries
   | 13. hand-off                     RDI = boot info, private stack, IF=0
   v
JarOS kernel                          kernel/
   |
   |  entry.asm   own stack, zero .bss, own GDT, reload segments
   |  kmain()     validate protocol -> framebuffer console -> IDT/PIC/PIT/
   |              PS/2 -> pmm -> power -> sti -> shell
   v
JarOS live shell                      shell/
   |
   |  prompt, line editing, history, 14 commands
   v
reboot / shutdown (EFI runtime ResetSystem, ACPI S5 fallback)
```

## Module map

```
boot/
  efi.h                  hand-written minimal UEFI interface definitions
  bootloader/
    main.c               boot flow orchestration + UI screens
    console.c/h          UEFI text console UI (colors, screens, progress bar)
    serial.c/h           COM1 logging (the machine-readable boot log)
    cpuid.c/h            processor identification
    memmap.c/h           UEFI memory map acquisition + totals
    hwinfo.c/h           firmware / Secure Boot / GOP / Block I/O / ACPI
    requirements.c/h     system requirement checks (OK / WARN / FAIL)
    elfload.c/h          ELF64 validation + physical segment loading
    boot.c/h             boot info block + ExitBootServices + jump
    util.c/h             snprintf, UTF-16 -> ASCII helpers
include/jaros/
  boot_protocol.h        the shared bootloader <-> kernel contract
  version.h              version constants
kernel/
  kernel.ld              ELF64 link script (base 2 MiB physical)
  arch/x86_64/
    entry.asm            kernel entry point (stack, bss, GDT, segment reload)
    isr.asm              48 interrupt stubs + CPU frame saving
    idt.c/h              IDT + exception dispatch + panic screens
    pic.c/h              8259 remap/mask/EOI
    pit.c/h              100 Hz timer tick (uptime source)
    rtc.c/h              CMOS real-time clock (BCD/binary, validation)
    cpuid.c/h            kernel-side CPUID (cpuinfo/sysinfo commands)
    power.c/h            reboot/shutdown (EFI runtime + ACPI S5 fallback)
  console/
    console.c/h          framebuffer text console, kprintf, colors, cursor
    fb.c/h               pixel-level framebuffer driver (mask-based)
    font.c/h             embedded 8x16 bitmap font (generated)
  drivers/
    keyboard.c/h         interrupt-driven PS/2 keyboard, ring buffer
    serial.c/h           COM1 klog
  mm/
    pmm.c/h              bump allocator over the largest usable region
  core/
    main.c               kmain: init sequence -> shell
    kernel.h             global boot info handle
shell/
  shell.c/h              prompt, line editor, blinking cursor, history nav
  parser.c/h             whitespace tokenizer
  history.c/h            in-memory command history (heap allocated)
  commands.c/h           command table + 14 implementations
tools/
  mkfont.py              bitmap font generator (Pillow)
  mkefiiso.py            FAT image + El Torito ISO builder
  check_iso.py           ISO structural validation
  run_qemu_test.py       full QEMU/OVMF system test
```

## Key design decisions

**Two binaries, one contract.** The bootloader is a PE32+ EFI application
(Microsoft x64 ABI); the kernel is a freestanding ELF64 (System V ABI). The only
thing they share is `include/jaros/boot_protocol.h`. The bootloader never
calls into the kernel and the kernel never calls into the bootloader; after
`ExitBootServices` the kernel owns the machine.

**No UEFI services in the kernel.** The kernel uses the framebuffer directly
(address/pitch/masks handed over by the bootloader), polls/programs legacy
hardware (PIC, PIT, PS/2, RTC) and only touches EFI *runtime* services for
`ResetSystem` (reboot/shutdown), with ACPI + keyboard-controller fallbacks.

**Identity mapping kept.** The kernel does not install its own page tables;
the firmware's identity mapping is still valid, so physical == virtual and
runtime service pointers stay callable. Installing higher-half paging is
listed in the roadmap and will require a runtime `SetVirtualAddressMap`
strategy first.

**Honest UI.** A step is shown as `[ OK ]` only after the corresponding
firmware operation returned `EFI_SUCCESS`; `[WARN]` items boot with reduced
capability; critical failures stop the boot with a diagnostic screen. No
value on any screen is hardcoded.

**Static kernel at 2 MiB.** `ET_EXEC` at a fixed physical base keeps the
bootloader loader simple (no relocations) and keeps debugging trivial
(panic RIPs map 1:1 to `nm` output). A PIE kernel is possible later via
`R_X86_64_RELATIVE` processing in the bootloader.

**Bump allocator now, page allocator later.** 0.2.0 needs small allocations
(history buffer); the PMM hands out aligned chunks from the largest
`EfiConventionalMemory` region and exposes free-space accounting to
`meminfo`. The structure isolates callers for a future frame allocator +
virtual memory manager.

## Roadmap

- page-frame allocator + own page tables + higher-half kernel
- SMP (APIC, per-CPU data), preemptive scheduler
- timers on the local APIC, HPET
- FAT12/16/32 read-only file system over the same boot protocol
- storage drivers (AHCI/ATAPI), USB keyboard
- userspace (TSS, `syscall`, ELF loader, first user process)
- network stack, more shell tools

Nothing in the current design blocks any of these.
