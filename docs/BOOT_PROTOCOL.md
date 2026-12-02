# JarOS 0.4.1 — Boot protocol

The contract between the JarOS bootloader (`boot/`) and the JarOS kernel
(`kernel/`), defined once in [`include/jaros/boot_protocol.h`](../include/jaros/boot_protocol.h)
and shared by both images.

## Hand-off state

The bootloader jumps to the ELF `e_entry` of the kernel with:

| Item | Value |
|---|---|
| `RDI` | physical address of `struct jaros_boot_info` |
| `RSI`, `RDX`, `RCX`, `R8`, `R9` | `0` |
| `RBP` | `0` |
| `RSP` | top of a private, 16-byte aligned kernel stack (64 KiB) |
| `IF` | `0` (interrupts disabled) |
| `CS/DS/ES/SS` | a valid flat 64-bit GDT (the firmware's — the kernel installs its own immediately) |
| paging | the firmware's identity mapping still active (virtual == physical) |

The kernel never returns to the bootloader and must not use any UEFI Boot
Services (they are gone). EFI Runtime Services remain callable through the
pointer in the boot info — the kernel only uses them for `ResetSystem`.

## `struct jaros_boot_info` (v1, 686 bytes)

| Field group | Contents |
|---|---|
| identity | `magic` (`JAROSB01`), `protocol_version`, `flags` |
| firmware | EFI revision, vendor string, boot mode, Secure Boot state |
| CPU | vendor, brand string, family/model/stepping, logical processors, CPUID feature words (leaf 1 EDX/ECX, leaf 0x80000001 EDX) |
| memory | UEFI memory map (address/size/descriptor size/version, entry count), total RAM and usable RAM (MMIO excluded) |
| graphics | framebuffer address, width, height, pitch, bpp, channel masks, format code |
| kernel | physical base, image size, entry point, stack top, stack size |
| platform | ACPI RSDP address + version flag, EFI Runtime Services pointer |
| boot device | description, logical block size, last LBA, Block I/O device count |
| wall clock | year/month/day/hour/minute/second at hand-off (if the RTC read was sane) |
| loader identity | bootloader version string |

`flags` bits: `SECURE_BOOT`, `SECURE_BOOT_UNK`, `RSDP_V2`, `TIME_VALID`,
`EXITED_BS`.

### Memory map layout

The map is the exact buffer produced by the last successful `GetMemoryMap`
call before `ExitBootServices`. Descriptors have the UEFI layout
(`type`, `pad`, `physical_start`, `virtual_start`, `page_count`,
`attribute` — 40 bytes in UEFI 2.x) but the kernel must advance by
`mmap_desc_size`, not `sizeof(descriptor)`. The buffer itself lives in
bootloader-owned memory (`EfiLoaderData`) and remains valid for the whole
kernel run.

### Framebuffer

The bootloader guarantees a *direct-access* 32-bpp linear framebuffer: the
mode is `PixelRedGreenBlueReserved8BitPerColor`,
`PixelBlueGreenRedReserved8BitPerColor`, or a masked mode whose per-channel
masks are given. The kernel composes pixels from the masks, so panel channel
order does not leak into kernel code. Colours are specified everywhere as
`0x00RRGGBB`.

## Versioning

- `magic` must equal `JAROS_BOOT_MAGIC` (`0x3142534F5352414A`, ASCII
  `JAROSB01`). A mismatch aborts the kernel with a serial diagnostic before
  anything else happens.
- `protocol_version` is bumped on any incompatible change of the structure;
  the kernel refuses to boot on a mismatch.

## Validation performed by the bootloader before hand-off

1. ELF: magic, ELFCLASS64, little-endian, `ET_EXEC`, `EM_X86_64`, valid
   `e_phentsize`, `1..64` program headers, entry inside the load image
2. every `PT_LOAD`: `filesz <= memsz`, data within the file, physical range
   inside the low 4 GiB and above 1 MiB, total image below 32 MiB
3. system requirements table passes with no CRITICAL failure (long mode,
   memory, GOP, kernel image)
4. `ExitBootServices` returns `EFI_SUCCESS` (up to 3 attempts with fresh map
   keys)


## v1.1 (0.3.0) — install payload

The structure gained `install_count` + `install_files[4]` at the end:

| Field | Meaning |
|---|---|
| `install_count` | number of valid slots (4 on the official ISO; 2 on UEFI-only volumes without BIOS payloads) |
| `install_files[i].addr` | physical address of a retained file image |
| `install_files[i].size` | size in bytes |
| `install_files[i].kind` | `JAROS_FILE_BOOTLOADER` / `JAROS_FILE_KERNEL` |
| `install_files[i].name` | on-disk name, e.g. `"BOOTX64.EFI"` |

The bootloader reads its own image (`EFI/BOOT/BOOTX64.EFI`) back from the
boot filesystem and keeps both images alive in `EfiLoaderData` memory. The
kernel's `install` command uses them to write a complete boot volume onto a
bare hard disk — with no UEFI service calls at all. `JAROS_BOOT_F_BOOT_FILES`
in `flags` says the payload is present; without it, `install` reports that
the payload is unavailable instead of failing silently.
