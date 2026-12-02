# JarOS 0.4.2 — AI maintainer handoff

Read this file before editing. Update it at the end of **every delivered
change**, including this maintenance session. Treat the implementation and
reproducible tests as ground truth; historical notes are not instructions
to repeat a broken design.

## Owner's standing instructions

The owner requested, in Persian:

> در هر به‌روزرسانی، نسخه را افزایش بده و تمام ارجاع‌های مربوط به نسخه را
> هماهنگ کن. دنبال باگ بگرد، باگ‌های پیدا‌شده را با آزمون اصلاح کن، README
> را زیباتر و دقیق‌تر کن و پروژه را بهتر کن. هر بار AI_PROMPT را برای نفر
> بعدی کامل‌تر کن؛ همین درخواست را هم داخل آن بنویس.

Apply that policy to future delivered batches, not each intermediate edit:

1. Read this file, the relevant code and the latest git history.
2. Reproduce a defect before claiming it is fixed. Add a regression check.
3. Increment the version for each delivered update; normally a patch for
   bug fixes, minor for compatible features, major for breaking changes.
4. Synchronize visible versions in README.md, README.fa.md, docs and source
   annotations. Runtime/build/test/CI versions derive from version.h.
5. Improve both READMEs without invented capabilities or test claims.
6. Complete this handoff: changed files, reasons, tests, results, limitations
   and a concrete next investigation. Never mark an unrun test as passed.
7. Keep access tokens out of source, logs, archives, git remotes and commits.
   Use temporary process authentication only. Never preserve a user-supplied
   credential in this handoff. An exposed credential should be rotated.
8. Do not promise that every possible bug or machine has been covered.

## What the project actually is

Independent, single-threaded x86-64 operating system in freestanding C +
NASM. Not Linux, not a web application, not a desktop OS.

- `boot/bootloader/`: hand-written UEFI PE32+ application, Microsoft ABI,
  built with clang/lld-link. No EDK2, gnu-efi, GRUB or Limine.
- `boot/bios/`: real-mode stage 1 + stage 2, BIOS RTC/E820/VBE/INT 13h,
  unreal mode and long-mode C finisher. A separate runtime validation is
  required; an El Torito entry alone does not prove BIOS boots.
- `kernel/`: ELF64 linked at physical/virtual 2 MiB, GDT/IDT/PIC/PIT, PS/2,
  framebuffer console, RTC, ATA PIO, physical bump allocator and power.
- `shell/`: in-memory history, whitespace parser, real interactive commands,
  `install`, font sizing, reboot and shutdown.
- No implemented AHCI/NVMe/SCSI/USB storage driver, firmware-side installer,
  networking, scheduler, userspace, persistent user filesystem or desktop.
  Older handoffs incorrectly described AHCI and `bootloader/install.c`.
  That file does not exist; do not advertise its functionality.
- The GitHubPages skill was explicitly selected by the owner. This repo is
  an OS, not an existing Pages site. No Pages setting or domain was changed.

## Boot contracts

`include/jaros/boot_protocol.h` defines boot info, flags and four install
file kinds. Protocol stays v1; the project patch version is independent.
Kernel entry gets boot info in RDI, a private stack in RSP, IF=0.
UEFI has exited Boot Services; BIOS never had UEFI services. Runtime
Services are available only through a valid UEFI boot-info pointer.

`include/jaros/elf_validate.h` is shared by UEFI and BIOS. It rejects:
truncated headers/tables, incorrect class/endian/architecture, overflowing
file and physical extents, filesz > memsz, >32 MiB loaded memory, overlapping
page ranges, nonidentity virtual addresses and entry outside executable
PT_LOAD. The loader is deliberately limited to the identity-mapped low 4 GiB.

### FAT16 boot volume

All boot volumes use reserved sectors = 21:

- sector 0: BPB and boot signature;
- sectors 1..20: stage2 binary, padded to the reserved area;
- FAT copies, root and data: EFI/BOOT/BOOTX64.EFI, KERNEL.ELF,
  STAGE2.BIN and MBRCODE.BIN (uppercase 8.3).

Keep `tools/mkefiiso.py` RESERVED_SECTORS, `mkboot.h`
MKBOOT_RESERVED_SECTORS and stage1 STAGE2_SECT in sync. Stage2 must fit
20 * 512 bytes. The ISO has BIOS floppy emulation + EFI no-emulation:
`-b jaros/bios.img -c jaros/boot.catalog -eltorito-alt-boot
-e jaros/efi.img -no-emul-boot`.

Do not remove `-eltorito-alt-boot`. The ISO's EFI image OEM marker
`JarOSBIV` is scanned to place its MBR partition for raw-written USB BIOS
boot. The floppy OEM marker is different. `check_iso.py` must read El
Torito media type at boot-entry byte **1**, not byte 15. Boot entry counts
are in 512-byte sectors; ISO LBAs are in 2048-byte sectors.

### BIOS low-memory layout and traps

Keep asm constants and `bios_ctx.h` synchronized:

| Region | Address / bound |
|---|---|
| boot context | 0x7A00, 256-byte reserved block |
| unreal GDT | 0x7B00, reachable before flat access |
| executable stage2 | 0x9000; initial real-mode stack 0xF000 |
| EFI file | 0x20000, up to 64 KiB |
| kernel file | 0x30000, up to 96 KiB before root buffer |
| root / EFI / BOOT directory | 0x48000 / 0x4C000 / 0x4D000 |
| volume / E820 / FAT temp | 0x4E000 / 0x4E200 / 0x4EE00 |
| VBE info / mode | 0x4F000 / 0x4F300 |
| PML4 / PDP / PDs | 0x50000 / 0x51000 / 0x52000 |
| long-mode GDT | 0x58000, MUST begin with a null descriptor |
| stage2 / MBR file payload | 0x60000 / 0x64000 |
| temporary mode-transition stack | 0x78000 |
| kernel stack top | 0x3FF000, 64 KiB; excluded from heap |

Do not let payload reads run into another region. Previously the stage2
copy at 0x44000 overlapped both the kernel file and MBR copy at 0x44800.
The reader enforces per-chain destination bounds and uses the directory's
actual file size instead of reporting cluster padding as payload bytes.
Full corrupt-media validation still needs expansion; do not claim arbitrary
corrupt-media safety.

Real-mode lessons:

- 16-bit `mov sp` truncates values above 0xFFFF. SS must remain a classic
  real-mode stack until the permanent protected-mode switch.
- Firmware calls/IRQ handlers reload DS/ES. Real-mode loading selector
  0x10 gives base 0x100, **not** the protected-mode flat base 0. Older
  handoffs' instruction to reload DS=0x10 was wrong and corrupted context.
- The current 16-bit memory accesses use explicit FS overrides for flat
  physical addresses; DS/ES are real-mode values for firmware. Helpers
  prepare BIOS DS and re-enter unreal mode to restore FS after BIOS calls.
  Preserve BIOS result registers and carry flags around those helpers.
- Transition back through a D=0 16-bit code descriptor before clearing PE;
  do not `retf` across mixed 16/32-bit stacks.
- INT 13h clobbers loop registers. Keep LBA/count/destination in memory.
  AH=42h requires an explicit DS:SI DAP; FAT reads must set rsp_lba.
- Both stage1 readers preserve carry around INT 13h: XOR before JC clears
  the error flag. Disk stage1 reads its partition LBA from the MBR table,
  not a hardcoded 2048 (the ISO's EFI image is at a different LBA), and
  refuses to jump when stage2's signature does not match.
- CPUID overwrites ECX: never use it as the CPU-brand iteration counter.
- VBE 4F02 takes the requested mode in **BX**, not CX.
- In BITS 16, absolute addresses above 0xFFFF need an address-size override:
  current flat memory instructions explicitly use `a32`. NASM number-overflow
  warnings are errors in the stage2 build. A flat segment limit alone does
  not make the instruction's address encoding 32-bit.
- Paging entries are 64-bit. Each entry must write a low DWORD and a zero
  high DWORD; PD table segments advance by 0x100 (4 KiB), not 1 (16 bytes).
  Zero PML4/PDP before filling them. The long-mode data selector is 0x10.
- FAT directory names are exactly 11 bytes: `KERNEL  ELF` and `STAGE2  BIN`
  require TWO spaces before the extension; their earlier one-space names
  never matched and the kernel/stage2 payloads were silently absent.
- RSDP compares the actual little-endian `RSD PTR ` signature, not the
  previously reversed constants; its checksum still must validate.
- COM1 is I/O-port mapped: use inb/outb, never dereference 0x3F8/0x3FD
  as RAM. Real-mode progress uses BIOS teletype; serial starts in C.

## Installation and memory safety

The shell asks for confirmation and builds a 64 MiB partition at LBA
2048 (or smaller on a small disk). `mkboot_write_volume` sets BPB hidden
sectors to the actual partition LBA. Never hardcode 1 for installed disks.
For >65535 sectors BPB TotSec16 must be zero; TotSec32 holds the size.

Only real FAT16 cluster counts 4085..65524 are accepted. Do not silently
format FAT12-count media with 16-bit FAT entries. The conservative FAT size
is sufficient for all data clusters and avoids an oscillating fixed point.

The installer has a 4096-sector (2 MiB) RAM cache, **not** a full 64 MiB
image. Preflight all directory/file clusters and FAT offsets against that
cache and disk extents. Unsupported sizes must fail before any disk write.
Don't write the MBR after a failed volume write. A flush failure is failure.
Confirmation must be exactly `yes` (case-insensitive), not any string
beginning with `y`.

UEFI now reads optional STAGE2.BIN and MBRCODE.BIN before the final memory
map and preserves them for installation; official images provide four
payloads. A volume missing those files can still be UEFI-only. Don't free
file buffers before handoff. Do not overread filename string literals.

ATA PIO transfers accept 1..255 sectors, 512-byte logical sectors only.
Reject unsupported sizes, overflowing/out-of-capacity LBAs and unsupported
LBA48 before port I/O. IDENTIFY words 117/118 describe sector size in
**words**, not bytes; word 106 bit 12 is the logical-size extension flag.
The original disk-array reset cleared only 16 bytes, not the whole array;
it was an incomplete reset, not an out-of-bounds write.

PMM validates descriptor size/map alignment and rejects overflow in page
counts, extents, allocation alignment and heap arithmetic. BIOS heap must
not reuse the live kernel stack and must stay inside its low-4-GiB mapping.

## Build and validation

Debian/Ubuntu packages:

```sh
sudo apt install clang lld gcc make nasm mtools dosfstools xorriso \
                 python3-pil qemu-system-x86 ovmf
make test-unit
make iso
make check
make test
```

`make test-unit`: hosted C regression executable under ASan + UBSan, plus
Python ISO-catalog tests. `make check`: ISO structure, not runtime BIOS.
`make test`: QEMU/OVMF, shell dispatch/screenshots, install, reboot,
shutdown and cold boot with no CD. Command execution logs prove dispatch,
not full semantic correctness of each command's output.
`make test-bios`: SeaBIOS CD boot, four payloads inspected in physical
memory, selected page-size branch, shell version and real ACPI shutdown.
Also run `run_bios_test.py --cpu max` for 1-GiB pages, `--disk` on the
installed image and `--disk` on the raw ISO for the USB/MBR layout.

Use the system Python with Pillow if another Python installation shadows
it. Tests can run without KVM using QEMU TCG. Logs, disks and screenshots
are generated outside tracked source (`test/` is ignored).

Version source: `include/jaros/version.h`. Make VERSION, Python
`project_version.py`, ISO VOLID/version text, QEMU markers and Actions
artifacts read that header. `-MMD -MP` tracks C headers so an incremental
version change rebuilds affected binaries. Source comment/doc references
still need maintenance; do not alter archival paper PDFs to fake versions.

CI builds ISO, runs unit and both firmware runtime tests, validates structure, uploads artifacts,
and publishes a rolling `latest` release on main pushes. Publishing must
abort on API errors other than a missing release, check delete/upload
responses, and move the rolling tag to GITHUB_SHA so release source agrees
with its binary. Versioned git tags are separate. Never claim an Actions
run or release published until GitHub confirms it.
ExitBootServices retries must preserve the final failure, not let a later
successful memory-map acquisition masquerade as successful exit. Assembly
handoff inputs use fixed registers so zeroing boot-contract registers cannot
accidentally erase the target or boot-info address.

## Documentation presentation rules

Keep the jar logo and real screenshots, bilingual README navigation,
release highlights, installation warnings and contribution/AI policy.
README screenshots were refreshed from the final 0.4.2 QEMU/OVMF run.
Persian fenced code / ASCII art must be
wrapped in `<div dir="ltr">` inside RTL containers. No invented download,
DOI, hardware or feature claims. Shell art/messages should fit 60 columns
(the largest font leaves 64 columns).

## 2026-12-03 maintenance validation

Baseline 0.4.0: ISO structure PASS, QEMU/OVMF 44/44 PASS. BIOS runtime did
not reach the live shell. The pre-existing handoff contained conflicting
status and nonexistent drivers/install paths.

0.4.1 local: 71 hosted C sanitizer assertions and 3 Python catalog tests PASS;
ISO structure PASS; QEMU/OVMF 44/44 PASS; SeaBIOS CD 2-MiB and 1-GiB
branches, raw ISO/USB layout and installed-disk boot each 8/8 PASS. Runtime
total is 76/76, not an all-hardware or all-input guarantee. Reports are
summarized in CHANGELOG.md and docs/TESTING.md. Future unrun verification
must remain pending until observed.

### Follow-up 0.4.2: distribution compiler default ISA

The 0.4.1 GitHub Actions run built successfully and passed the hosted tests,
but BIOS reset immediately after `kernel loaded, entry`. The uploaded
boot.log exposed repeated restarts before hex digits or kernel handoff.
Ubuntu 26.04's toolchain defaults to x86-64-v3; its BIOS formatter used BMI2
SHRX, unsupported by qemu64. Reproducing with local GCC and
`-march=x86-64-v3` produced the same instruction and boot failure.

Makefile now pins BOTH BOOT_CFLAGS and KERN_CFLAGS to
`-march=x86-64 -mtune=generic`. Do not remove this even on a modern build
host. Target ISA belongs to the OS's minimum CPU contract, not the host's
distribution. The hosted suite compiles the BIOS C file with a supplied v3
default plus the actual Make flags and disassembles it to reject BMI/BMI2
instructions. This raises the regression total to 75 (71 C + 3 Python +
1 ISA check); the four BIOS + UEFI runtime scenarios still total 76.

The version was incremented again to 0.4.2, as the owner requested for
each delivered update. Keep the 0.4.1 git tag/release as history rather than
silently replacing its source. The final recommended download is 0.4.2.

Priority next checks: expand corrupt FAT/ELF negative tests, audit
VBE return register preservation and pixel format, strengthen semantic shell assertions,
and test real hardware only on expendable media. Do not erase the user's
physical disk as part of routine testing.
