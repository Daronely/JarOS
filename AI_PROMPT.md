# JarOS 0.4.0 — AI context file

Read this before changing anything. It captures the architecture, the build
system, the non-obvious design decisions and the traps that already cost us
debugging time. Keep it up to date with every change.

## What JarOS is

An independent x86-64 operating system, written from scratch, in C + NASM:

- **Bootloader** (`boot/bootloader/`): hand-written UEFI PE32+ application
  (no EDK2/gnu-efi). Boots from CD/USB/disk on UEFI firmware. Amber-on-black
  boot UI, hardware detection, ELF64 kernel loader, boot-protocol hand-off.
- **BIOS boot path** (`boot/bios/`, 0.4.0): bootable on legacy BIOS (CSM) too:
  - `stage1f.asm` — boot sector for the El Torito **2.88 MB floppy-emulated**
    image; CHS-reads stage 2 from the volume's reserved sectors, jumps 0x9000.
  - `stage1d.asm` — MBR boot code (446 bytes) used on installed disks and
    dd-ed USB sticks; reads stage 2 via INT 13h AH=42h (LBA) at part_start+1.
  - `stage2.asm` — real-mode collector: RTC, E820, RSDP scan, VBE LFB setup,
    CPUID snapshot, FAT16 volume reader (reads the 4 payload files), then
    unreal mode -> PM -> long mode -> `stage2_main.c`.
  - `stage2_main.c` — 64-bit C finisher: loads the kernel ELF, converts E820
    to boot-protocol descriptors, assembles `struct jaros_boot_info`, jumps
    to the kernel with the same contract the UEFI loader uses.
- **Kernel** (`kernel/`): freestanding ELF64 at 2 MiB. GDT/IDT/PIC/PIT/RTC,
  PS/2 keyboard, framebuffer console (5 font sizes + box glyphs), ATA PIO +
  AHCI drivers, bump allocator, power management (EFI runtime + ACPI S5).
- **Shell** (`shell/`): live interactive shell, 19+ commands incl. `install`.

## The boot volume layout (single source of truth)

Every JarOS boot volume (ISO's `jaros/efi.img`, the El Torito floppy image,
every disk `install` writes) has THE SAME layout:

- sector 0: FAT16 boot sector (BPB; reserved sectors = 21)
- sectors 1..20: **STAGE2.BIN** (the BIOS loader) — the BIOS path reads it
  from here, so this is part of the contract, not padding
- FATs, root dir, data: `/EFI/BOOT/BOOTX64.EFI`, `/EFI/BOOT/KERNEL.ELF`,
  `/EFI/BOOT/STAGE2.BIN`, `/EFI/BOOT/MBRCODE.BIN` (8.3 names, uppercase)

`RESERVED_SECTORS = 21` appears in `tools/mkefiiso.py` and
`kernel/drivers/mkboot.h` (MKBOOT_RESERVED_SECTORS) — keep them in sync.
STAGE2_SECT = 20 lives in `boot/bios/stage1f.asm` and `stage1d.asm`.

The ISO (`tools/mkefiiso.py`) is a dual El Torito image:
`-b jaros/bios.img -c jaros/boot.catalog -eltorito-alt-boot -e jaros/efi.img
-no-emul-boot`. **Do not drop `-eltorito-alt-boot`** — xorriso then keeps only
the last boot entry. After the build the script writes a real MBR (stage1d +
partition entry pointing at the efi.img LBA found by scanning for the OEM
marker `JarOSBIV`) so dd-ed USB sticks boot on BIOS too.

## Install paths

- `install` in the shell writes MBR + FAT16 volume (files from the boot-info
  install payload) using the kernel's ATA/AHCI drivers.
- UEFI firmware-path install (SetVariable `JarOSInstallPending` + reboot into
  the bootloader installer, Block I/O — covers NVMe/SCSI/USB) — see
  boot/bootloader/install.c and shell/commands.c.

## Hard-won debugging facts (do not re-learn these)

1. **Real-mode segment limits**: until unreal mode completes, DS spans only
   0xFFFF. Any memory write above 0xFFFF (e.g. building the unreal GDT at
   0x4F800) is a silent GP fault -> BIOS int handler irets -> infinite loop.
   The unreal GDT lives at 0x7B00 (DS-reachable) for this reason.
2. **16-bit SP truncation**: `mov sp, 0x78000` silently truncates to
   0x8000 and the stack lands on the ctx. The real-mode stack is RM_STACK =
   0xF000 (grows down, does not collide with stage 2 at 0x9000-0xA800).
3. **BIOS int handlers clobber DS** (observed with SeaBIOS int 10h/13h).
   Every int call in the 16-bit stages is wrapped: push ds ... pop ds, or an
   explicit `xor ax,ax / mov ds,ax` after the int.
4. **Never poll the UART LSR in the 16-bit stages** — keep them teletype-only
   (int 10h). COM1 logging starts with the kernel's own serial driver.
5. **C vs Rust**: documented in docs/ARCHITECTURE.md — freestanding C is the
   deliberate choice; do not introduce Rust without updating that section.
6. **xorriso dual boot catalogs** need `-eltorito-alt-boot` between entries.
7. **mkfs.vfat OEM field** (offset 3..10) is used as the scan marker
   (`JarOSBIV`) to locate efi.img inside the built ISO — do not "clean it up".
8. The bootloader reads its own image back (`selfread.c`) and keeps it in
   memory as the install payload; kernel file buffers are intentionally NOT
   freed (see elfload.c note).

## Build

```bash
sudo apt install clang lld gcc nasm mtools dosfstools xorriso \
                 python3-pil qemu-system-x86 ovmf objcopy
make iso      # -> JarOS-0.4.0-x86_64.iso (UEFI + BIOS bootable)
make check    # structural ISO validation
make test     # full QEMU test: UEFI install + BIOS boot + cold disk boot
make bios     # just the BIOS stages
make font     # regenerate kernel/console/font.c (5 sizes, box glyphs)
```

Toolchain notes: the bootloader is clang+lld-link with GNU headers via
`-isystem /usr/lib/gcc/x86_64-linux-gnu/14/include
-isystem /usr/include/x86_64-linux-gnu -isystem /usr/include` (see Makefile).

## Version bump checklist

include/jaros/version.h, Makefile VERSION, tools/mkefiiso.py (VOLID, doc
strings), tools/run_qemu_test.py (banner markers), .github/workflows/build.yml
artifact names, README.md/README.fa.md badges, docs/*.md headers, and this
file's title.

## Current status (0.4.0, in progress when this file was written)

- UEFI path: fully working (0.3.0 tested 44/44).
- BIOS path: stage1 verified live (VGA log visible, stage2 loaded+jumped).
  KNOWN ISSUE at the time of writing: stage 2's first banner does not render
  and the ctx stays zero — the machine reboots (SeaBIOS loop) after
  "jumping to stage2". Debug with QEMU + pmemsave 0xB8000 (VGA text) and
  0x7A00 (ctx). Suspicion: check the first bytes executed at 0x9000
  (signature word dec di/dec dx is harmless) and verify DS writes to
  0x7A00..0x7AFF and the RM_STACK change actually landed in the ISO
  (rebuild + compare build/bios/stage2.bin bytes at file offset 0xCB).
