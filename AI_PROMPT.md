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
`-isystem $(GNU_INC1) -isystem $(GNU_INC2) -isystem $(GNU_INC3)`
(GNU_INC1 auto-detected from the local gcc — see Makefile).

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

## BIOS boot-path debugging log (sessions 1-3, all verified live with the QEMU gdbstub + pmemsave)

Six real bugs were found and fixed on the SeaBIOS/QEMU path; each one was
proved with live memory/register evidence, not guessed:

1. **UGDT placement** - the unreal-mode GDT was written at 0x4F800 while DS
   still had a 64 KiB limit: the stores silently faulted. Moved to 0x7B00.
2. **RM_STACK truncation** - `mov sp, 0x78000` in 16-bit code truncates to
   0x8000 and the stack lands on the ctx. Use 0xF000 (linear, < 64 KiB).
3. **Flat SS breaks BIOS handlers** - SS must stay a real-mode segment
   (base 0, 64 KiB limit) through unreal mode; a flat 4 GiB SS derails
   SeaBIOS int handlers (observed: CS=0x0807 derailment dumps).
4. **`retf` in a BITS 32 section** pops a 32-bit EIP and a 32-bit CS (8
   stack bytes never pushed) -> CS=0x0807. Far jumps must be encoded
   deliberately; `retf` is not operand-safe across mode sections.
5. **`int 13h` clobbers CX/BX/ES** - it returns CX as the CHS encoding of
   the access. Every read loop must keep its state in MEMORY: stage1f uses
   [dst]/[lba_cur]; stage2 read_lba uses [rlba_count]/[rlba_tmp].
6. **`int 0x1A` clobbers DS** (SeaBIOS returns DS=0x210) - the DS-relative
   ctx writes then land at 0x210*16 + 0x7A24 = 0x9B24 (inside the stage2
   code; this was the mysterious "2-byte corruption": the bytes were RTC
   values written into code). A hardware watchpoint (`watch *(unsigned
   short *)0x9B24` in gdb) caught the writer at the moment of the store.
   FIX: re-arm DS after EVERY BIOS int - and the re-arm MUST be the FLAT
   selector (`mov ax,0x10; mov ds,ax`), NOT real-mode 0, because every
   stage2 buffer (E820 0x4E200, VBEINFO 0x4F000, FAT buffers 0x44xxx,
   kernel 0x30000) lives above 64 KiB and a 64 KiB-limit DS faults there.

**unreal-mode return path (rebuilt)**: far-jumping back to CS=0 while the
cached CS still carries B=1 leaves the CPU decoding the 16-bit code as
32-bit instructions (live proof: `66 a1 0005` consumed 6 bytes and the RTC
block desynced into a self-reboot loop). The UGDT now has a 4th entry:
selector 0x18 = 16-bit code (D=0, base 0, attr 0x00009A00, GDT limit 31).
Sequence: uflush (BITS 32, CS=0x08) sets DS/ES/FS/GS=0x10, far-jumps to
`0x0018:stub16` (PE still on, the D=0 descriptor makes the decode 16-bit),
stub16 clears PE and far-jumps to CS=0 immediately.

**State reached**: banner -> RTC -> E820 (7 entries) -> RSDP scan -> VBE
probe (fails gracefully on QEMU std VGA) -> cpuid -> FAT16 volume read
(boot directory entries "EFI"/"BOOTX64 EFI" found and read). Remaining
before first light on BIOS: (1) a later chain read fails ("read error on
boot volume") - check the CHS translate for cluster chains crossing
head/cylinder boundaries and the FAT16 cluster->LBA math on the 2.88M
geometry (80 cyl x 2 heads x 36 sectors); (2) the VBE 4F01 probe rejects
every mode on QEMU std VGA - verify the mode-attribute checks (LFB bit
0x80) and the mode-list walk; (3) a stray puts dumps the raw directory
buffer to the screen after the read failure.

## 2026-12-02 session: README revamp, paper links, jar logo, install hints

- README.md / README.fa.md redesigned around the open-jam-jar ASCII logo
  (the JarOS logo, 18 cols wide, hand-drawn). Quick start is now "Try it
  in 3 steps" and explicitly calls out the IDE-disk requirement.
- Paper links added (README.md, README.fa.md, docs/papers/README.md +
  header badges): Zenodo DOI 10.5281/zenodo.24743692 (record 24743692,
  "The Jar Hypothesis: An Exploration of Reality, Existence, and the
  Universe Within a Jar", v1 2026-12-02, CC BY 4.0) and the author ORCID
  0009-0009-0533-6666 (Amirali Ghoddousi).
- README.fa.md: EVERY code fence / ASCII block must stay wrapped in
  <div dir="ltr"> - GitHub otherwise lays LTR code out right-to-left
  inside the RTL container (the "bash text looks reversed" bug; fixed
  this session). The same applies to any future Persian doc with code.
- Shell banner (shell/shell.c, banner_jar()): the jar logo is drawn in
  the live shell - amber glass, white label, red jam using the shade
  glyph byte 0x97 (151 = medium shade). Keep banner art <= 44 columns
  wide: the largest font leaves only 64 columns.
- install/diskinfo "no ATA disk" messages (shell/commands.c) now explain
  that only the legacy IDE bus is probed and how to attach an IDE disk
  in VMware (Bus: IDE) / QEMU (if=ide). Keep shell message lines <= 60
  columns for the same 64-col reason.
- The README screenshot table was dropped: test/screenshots/*.png are
  not tracked in git (make test generates them locally only).
- CI fixed (first green build since the dual-boot commits): (1) Makefile
  GNU_INC1 is now auto-detected via `gcc -print-file-name=include` -
  ubuntu-latest moved to Ubuntu 26.04 (GCC 15) in Oct-Nov 2026 and the
  hard-coded ".../14/include" path broke the clang bootloader compile;
  both CFLAGS also pin -std=gnu17 (gcc 15 / clang 21 default to gnu23).
  (2) tools/check_iso.py now understands the DUAL El Torito catalog: a
  BIOS floppy-emulation entry under platform 0x00 is expected, only a
  platform-0xEF entry must be no-emulation - the old single-layout
  checker rejected the BIOS entry and failed `make check`.

## 2026-12-02 session 2: logo image, ISO-in-release, three real OS bugs fixed

- **New logo** (`docs/assets/logo.png`, built by the sandbox scripts
  `scripts/logo.svg` + `render_logo2.py` from the JarOS repo owner's
  machine - not committed as tools): ONE open jam jar (tilted lid off,
  amber glass, cream "JAM" label, red jam) with the "JarOS" wordmark
  right next to it, as requested. Both READMEs now show it at the top.
- **Screenshots in the READMEs**: `docs/assets/boot.png`,
  `shell.png`, `install.png` are REAL screenshots from the QEMU test
  run (copied out of `test/screenshots/`), not mockups.
- **Shell banner redesigned** (`shell/shell.c` banner_jar): the jar
  keeps its place but the wordmark "J a r O S" + a gray tagline now
  sit right under it; the redundant card row was dropped. The card is
  46 cols wide max - keep everything <= 46 for the 64-col largest font.
- **BUG FIX 1 - console box glyphs never drew** (kernel/console/
  console.c): `console_putc` rejected `c < 32` but char is SIGNED on
  x86-64, so the box/progress bytes 0x80..0x99 arrived as negative
  chars and were silently dropped. The live shell NEVER drew a single
  box glyph (card borders, jam shade blocks) in 0.4.0. Fixed with an
  unsigned comparison. Verified live in QEMU.
- **BUG FIX 2 - mkfont.py off-by-one** (tools/mkfont.py): the ASCII
  loop wrote 95 glyphs (32..126) while console.c's glyph_index() maps
  box bytes to indices 96..121 - every box glyph drew its NEIGHBOUR.
  mkfont now writes 96 glyphs (32..127, DEL blank) so the box block
  starts exactly at index 96. `make font` output grew 27104 -> 27328
  bytes; the committed font.c is regenerated.
- **BUG FIX 3 - installer FAT16 layout ignored the reserved sectors**
  (kernel/drivers/mkboot.c): mkboot_fat16_layout computed data_start /
  FAT size with reserved=1 but the boot sector (and the BIOS stage-2
  contract) uses reserved=21 - every file was written 20 sectors below
  where the directories pointed, so the EFI dir read as garbage and
  cold boot from an installed disk failed ("failed to load Boot0001").
  All arithmetic now uses MKBOOT_RESERVED_SECTORS. `make test` went
  38/40 -> 44/44 (cold boot from disk now works).
- **run_qemu_test.py still waited for "JAROS BOOTLOADER 0.3.0"** in
  three places - the 0.4.0 bootloader never matched, so the automated
  test aborted at boot. All three markers updated to 0.4.0 (this was
  on the version-bump checklist; do it for every future bump).
- **ISO published on every push** (.github/workflows/build.yml): after
  a green build on main, CI attaches the fresh `JarOS-0.4.0-x86_64.iso`
  to a rolling pre-release tagged `latest` (creates it if missing,
  replaces the old asset). READMEs point users at Releases first - no
  more "download from Actions artifacts" detour. Tagged version
  releases are untouched.
- Local sandbox build recipe (no root): `apt-get download` the closure
  of clang-19 lld-19 nasm mtools dosfstools xorriso (+ qemu-system-x86
  ovmf for tests), `dpkg-deb -x` them into one prefix, PATH +
  LD_LIBRARY_PATH into it, and `qemu-system-x86_64 -L <merged bios
  dir>` (seabios + qemu rom dirs must be MERGED - QEMU wants
  bios-256k.bin and the efi-*.rom files in ONE -L directory).
