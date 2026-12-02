<div align="center">

<img src="docs/assets/logo.png" alt="JarOS — a tiny operating system in an open jar" width="720">

**JarOS** — a tiny operating system, in an open jar.

Custom UEFI + BIOS bootloader · bare-metal x86-64 kernel · live interactive shell —
**no third-party bootloader, kernel or libc anywhere in the boot path.**

[![Build JarOS ISO](https://github.com/Daronely/JarOS/actions/workflows/build.yml/badge.svg)](https://github.com/Daronely/JarOS/actions/workflows/build.yml)
[![Version](https://img.shields.io/badge/version-0.4.0%20%22Live%20Ember%22-FFB000)](https://github.com/Daronely/JarOS/releases)
[![Arch](https://img.shields.io/badge/arch-x86--64-4E9EC5)](https://en.wikipedia.org/wiki/X86-64)
[![License: MIT](https://img.shields.io/badge/license-MIT-green.svg)](LICENSE)
[![DOI](https://zenodo.org/badge/DOI/10.5281/zenodo.24743692.svg)](https://doi.org/10.5281/zenodo.24743692)
[![ORCID](https://img.shields.io/badge/ORCID-0009--0009--0533--6666-A6CE39)](https://orcid.org/0009-0009-0533-6666)

[فارسی](README.fa.md) | English

</div>

---

## What is JarOS?

JarOS is an **independent x86-64 operating system, written from scratch** in
C + NASM. It boots on UEFI *and* legacy BIOS firmware, detects the real
hardware it is running on, validates itself against its own requirements, and
drops you into a live interactive shell. No GRUB, no Limine, no systemd-boot,
no Linux — everything from the El Torito boot image to the last shell command
lives in this repository. Read it, change it, own it — every line.

```
UEFI / BIOS firmware
    |
    v
JarOS Bootloader  (PE32+ EFI app + 16-bit BIOS stages, this repo)
    |  hardware detection - memory map - CPUID - graphics - validation
    v
JarOS Kernel      (bare-metal ELF64 at 2 MiB, this repo)
    |  GDT/IDT - exceptions - PIT - PS/2 - framebuffer console
    v
JarOS Live Shell  (interactive, this repo)
```

> **Why JarOS exists** — Linux and Windows give you decades of accumulated
> weight: millions of lines you can never fully read, layers you can never
> fully control. JarOS is the opposite bet: a small, simple, professional OS
> small enough to understand end-to-end, where *you* control every line.

## Screenshots

| Boot — real hardware detection | Live shell — `jaros@live:~$` |
|:---:|:---:|
| <img src="docs/assets/boot.png" width="420" alt="JarOS boot: amber progress UI with real [ OK ] hardware checks"> | <img src="docs/assets/shell.png" width="420" alt="JarOS live shell with the open-jar logo banner"> |

| `install` — a real installer | |
|:---:|:---:|
| <img src="docs/assets/install.png" width="420" alt="The install command writing MBR + FAT16 to the hard disk"> | |

## Try it in 3 steps

1. **Get the ISO** — grab `JarOS-0.4.0-x86_64.iso` from the
   [latest release](https://github.com/Daronely/JarOS/releases) — a fresh ISO
   is attached to **every** push to `main`, so it is always up to date.
   (Or the `JarOS-0.4.0-x86_64-ISO` artifact of any
   [Actions run](https://github.com/Daronely/JarOS/actions).)
2. **Create a VM** — VMware Workstation Pro: guest type
   *Linux / Other Linux 5.x kernel 64-bit*, firmware **UEFI** (no Secure
   Boot), attach the ISO to the CD drive, and **add a hard disk on an IDE
   controller** — VM Settings → Add → Hard Disk → Bus: **IDE**
   (1–2 GB is plenty). This is the disk `install` writes to.
3. **Power on** → amber boot UI with real `[ OK ]` steps → `jaros@live:~$`.
   Type `help`. Type `install`, confirm with `yes` — JarOS writes its
   bootloader and kernel onto the hard disk. Disconnect the CD drive and
   power on again: the machine boots JarOS by itself.

No VMware? Run it in QEMU — the same setup the automated test uses:

```bash
sudo apt install qemu-system-x86 ovmf            # Debian / Ubuntu
truncate -s 128M jaros.img                       # blank target disk
cp /usr/share/OVMF/OVMF_VARS_4M.fd VARS.fd       # OVMF writes to VARS
qemu-system-x86_64 -machine pc -m 512 -vga std \
    -drive if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd \
    -drive if=pflash,format=raw,file=VARS.fd \
    -drive file=jaros.img,format=raw,if=ide,index=0,media=disk \
    -cdrom JarOS-0.4.0-x86_64.iso
```

> **`install` says "no ATA hard disks detected on this machine"?**
> The installer's ATA driver only sees disks on the legacy IDE bus.
> In VMware set the hard disk bus to **IDE** (not NVMe/SATA/SCSI); in QEMU
> attach the disk with `if=ide` (as above). Then run `install` again.

Full VMware guide with troubleshooting: [docs/VMWARE.md](docs/VMWARE.md).

## Build from source

```bash
sudo apt install clang lld gcc nasm mtools dosfstools xorriso \
                 python3-pil qemu-system-x86 ovmf
git clone https://github.com/Daronely/JarOS && cd JarOS
make iso     # -> JarOS-0.4.0-x86_64.iso (UEFI + BIOS bootable)
```

`make check` validates the ISO structure; `make test` boots it under
QEMU + OVMF and drives the whole shell — 44 checks including a full
install and a cold boot from the installed disk, capturing screenshots
and a serial log into `test/`. Toolchain variants and design notes:
[docs/BUILD.md](docs/BUILD.md).

## What's inside the jar

| Layer | What is real about it |
|---|---|
| **Bootloader** (`boot/`) | hand-written UEFI PE32+ application (no EDK2, no gnu-efi), amber three-stage boot UI with a real progress bar, full ELF64 validation — plus a from-scratch BIOS boot path (0.4.0) |
| **Kernel** (`kernel/`) | freestanding ELF64 at 2 MiB: own GDT/IDT, exception register dumps, PIC/PIT/RTC, interrupt-driven PS/2 keyboard, framebuffer console with 5 font sizes, ATA/ATAPI driver, EFI-runtime + ACPI power |
| **Live shell** (`shell/`) | `jaros@live:~$` with line editing and history; 19 real commands incl. `install`, which writes a genuine MBR + FAT16 boot volume that real firmware boots by itself |

## Paper

JarOS is accompanied by a published paper —
*"The Jar Hypothesis: An Exploration of Reality, Existence, and the
Universe Within a Jar"* by Amirali Ghoddousi, 2026:

- On Zenodo: [10.5281/zenodo.24743692](https://zenodo.org/records/24743692) (CC BY 4.0)
- Author: [ORCID 0009-0009-0533-6666](https://orcid.org/0009-0009-0533-6666)
- PDFs in this repo: [English](docs/papers/JarOS_Paper_EN.pdf) · [فارسی](docs/papers/JarOS_Paper_FA.pdf)

## Documentation

| Document | Contents |
|---|---|
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | module map, boot flow, design decisions |
| [docs/BOOT_PROTOCOL.md](docs/BOOT_PROTOCOL.md) | the bootloader ↔ kernel contract |
| [docs/BUILD.md](docs/BUILD.md) | build system, ISO layout, toolchain variants |
| [docs/SHELL.md](docs/SHELL.md) | command reference |
| [docs/VMWARE.md](docs/VMWARE.md) | VMware Workstation Pro guide |
| [docs/TESTING.md](docs/TESTING.md) | what the automated test verifies |

## Scope of 0.4.0 (by design)

Deliberately minimal but real: no desktop, no networking, no graphical
environment — the architecture leaves clean seams for all of them (see the
roadmap in [ARCHITECTURE.md](docs/ARCHITECTURE.md)). Everything that *is*
implemented is real: hardware values are read from the hardware, `uptime`
counts real timer interrupts, `reboot` restarts the machine, and `install`
writes a genuine MBR + FAT16 volume.

## License

MIT — see [LICENSE](LICENSE). The embedded font is rendered from DejaVu
Sans Mono (free redistribution, see [tools/mkfont.py](tools/mkfont.py)).
