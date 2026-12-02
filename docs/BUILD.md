# JarOS 0.4.2 — Build

## Toolchain

| Piece | Tool | Notes |
|---|---|---|
| Bootloader | `clang` (x86-64 windows target) + `lld-link` | produces the native PE32+ EFI application; mingw-w64 gcc works too |
| Kernel | `gcc` (or clang), `nasm`, GNU `ld` | freestanding ELF64 |
| ISO | `mkfs.vfat` (dosfstools), `mtools`, `xorriso` | FAT image + El Torito |
| Font | `python3` + `Pillow` | only needed to regenerate `kernel/console/font.c` |
| Tests | `gcc`, QEMU, OVMF, Python/Pillow | sanitizers, SeaBIOS and UEFI runtime checks |

Debian/Ubuntu:

```bash
sudo apt install clang lld gcc nasm mtools dosfstools xorriso \
                 python3-pil qemu-system-x86 ovmf
```

## Targets

```bash
make iso     # -> JarOS-0.4.2-x86_64.iso
make check   # structural validation of the ISO
make test-unit # sanitized hosted regression tests + ISO-catalog tests
make test-bios # SeaBIOS boot, payload/page checks, shell and ACPI shutdown
make test    # full QEMU/OVMF boot test (boots, drives the shell, reboots, shuts down)
make font    # regenerate the embedded font
make clean
```

Toolchain overrides (e.g. versioned binaries):

```bash
make iso CC_BOOT=clang-19 LD_BOOT=lld-link-19
```

## What makes the ISO bootable (the important part)

Most hobby OSes fail in VMware with
`EFI VMware Virtual IDE CDROM Drive — No compatible bootloader found`.
That message means UEFI firmware never found a bootable image. A UEFI
CD/DVD needs **all** of:

1. a FAT12/16/32 filesystem image containing `EFI/BOOT/BOOTX64.EFI`
2. an **El Torito Boot Catalog entry with Platform ID 0xEF** pointing at
   that image, marked **no emulation**
3. `BOOTX64.EFI` must be a PE32+ x86-64 image with **subsystem 10**
   (EFI application)

`tools/mkefiiso.py` builds exactly that:

```
JarOS-0.4.2-x86_64.iso
  ├─ El Torito catalog: BIOS floppy-emulation entry -> jaros/bios.img
  │                      + platform 0xEF no-emulation entry -> jaros/efi.img
  ├─ hybrid MBR -> active partition at the embedded EFI image's sector LBA
  ├─ /EFI/BOOT/BOOTX64.EFI     (visible on ISO9660, for firmware that scans)
  ├─ /EFI/BOOT/KERNEL.ELF
  ├─ /jaros/bios.img           (2.88-MiB floppy, BIOS boot sector + stage2)
  └─ /jaros/efi.img            (four payload files under EFI/BOOT)
```

`tools/check_iso.py` verifies every layer (PVD, boot record, catalog
checksum + platform id, no-emulation flag, FAT contents, PE/COFF machine +
subsystem, ELF type + machine) and is what CI runs after every build.

## Bootloader: how the PE32+ image is produced

The bootloader compiles with the Microsoft x64 ABI (UEFI calling
convention) using clang's windows target, and links with LLD in
link.exe mode:

```bash
clang --target=x86_64-pc-windows-gnu -O2 -ffreestanding -fno-stack-protector \
      -fno-builtin -fshort-wchar -c main.c -o main.obj
lld-link /entry:efi_main /subsystem:efi_application /nodefaultlib \
         /out:BOOTX64.EFI main.obj ...
```

`-fshort-wchar` makes `L"..."` literals UTF-16 (`CHAR16`), matching UEFI.
No external UEFI headers are used — `boot/efi.h` is hand-written from the
UEFI Specification and contains only what the bootloader uses.

## Kernel: freestanding ELF64

The Makefile pins `-march=x86-64 -mtune=generic` for the kernel, BIOS C and
UEFI loader. Do not inherit a distribution's x86-64-v3 compiler default:
unconditionally emitted BMI2 instructions cannot run on the baseline CPU.

```bash
gcc -O2 -ffreestanding -fno-stack-protector -fno-pic -fno-builtin \
    -mno-red-zone -mno-mmx -mno-sse -mno-sse2 -mcmodel=kernel -c ...
nasm -f elf64 entry.asm isr.asm
ld -T kernel/kernel.ld -nostdlib -o kernel.elf ...
```

`-mno-red-zone` and `-mno-sse` keep the kernel safe under interrupts
(handlers run on the interrupted stack), `mcmodel=kernel` matches the 2 MiB
link base, and the linker script produces three page-aligned `PT_LOAD`
segments for text, read-only data and data/BSS that the bootloader places
at their physical addresses.

## Why a 2 MiB static kernel

A static `ET_EXEC` image at a fixed physical address needs no relocation
processing in the bootloader and makes panic RIPs directly resolvable with
`nm`/`objdump`. The bootloader still validates the whole header set before
touching memory — see `elfload.c`.
