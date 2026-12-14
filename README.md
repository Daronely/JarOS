<h1 align="center">JarOS</h1>

<p align="center">An experimental x86-64 operating system written in C and NASM.<br />Two boot paths, one kernel and an interactive shell with 19 commands.</p>

<p align="center"><a href="https://github.com/Daronely/JarOS/releases/tag/v0.4.2">Download 0.4.2</a> &nbsp; · &nbsp; <a href="docs/BOOT_PROTOCOL.md">Boot protocol</a> &nbsp; · &nbsp; <a href="docs/BUILD.md">Build</a> &nbsp; · &nbsp; <a href="docs/papers/JarOS_Paper_EN.pdf">Read the paper</a> &nbsp; · &nbsp; <a href="README.fa.md">فارسی</a></p>

<p align="center"><a href="docs/assets/logo.png"><img src="docs/assets/logo.png" width="420" alt="JarOS wordmark and open jar" /></a></p>

| Firmware and hardware checks | The live shell |
| :---: | :---: |
| ![Firmware and hardware checks](docs/assets/boot.png) | ![The live shell](docs/assets/shell.png) |

## Boot straight into the shell

Download `JarOS-0.4.2-x86_64.iso` from the [versioned release](https://github.com/Daronely/JarOS/releases/tag/v0.4.2).
From the directory containing the ISO, start QEMU with a virtual CD drive.

```sh
qemu-system-x86_64 -machine pc -m 512 -vga std -boot d -cdrom JarOS-0.4.2-x86_64.iso
```

At the prompt, run `sysinfo` for a hardware summary, `bootinfo` to see the bootloader handoff, then `help` to explore the [shell commands](docs/SHELL.md). This live session needs no writable disk.

> [!WARNING]
> Run JarOS in a disposable virtual machine first. The installer overwrites the target disk. It requires legacy IDE/ATA with 512-byte sectors. Writing an ISO to a USB drive also erases its contents.

## How the boot paths meet

UEFI enters through a PE32+ application. A BIOS machine begins in 16-bit assembly. Both loaders collect hardware information, validate the kernel and pass the [boot data](docs/BOOT_PROTOCOL.md) to the same ELF64 entry point. The kernel sets up interrupts, a timer and the framebuffer console before it starts the shell.

[Architecture](docs/ARCHITECTURE.md) · [Tests](docs/TESTING.md) · [Changelog](CHANGELOG.md) · [Build workflow](.github/workflows/build.yml)

<details>
<summary><b>Changes in 0.4.2</b></summary>

- Explicit baseline x86-64 compiler target: the BIOS/kernel also work when
  the build distribution defaults to x86-64-v3; a regression checks the ISA.
- Shared, overflow-safe ELF validation for both boot paths.
- FAT16 layout and installer cache bounds checked before writing to disk.
- Physical allocator rejects overflowing allocations and invalid memory maps.
- BIOS fixes for segment restoration, CPUID, FAT reads and payload overlap.
- BIOS now reaches the live shell: correct address widths, 64-bit page
  entries, GDT selectors, VBE mode selection and padded 8.3 filenames.
- Sanitized host regression tests and automatic header dependency tracking.
- Build, ISO volume ID, test banners and CI artifact names read one version header.

</details>

<details>
<summary><b>Optional installation on a disposable VM disk</b></summary>

[View the installer screen](docs/assets/install.png). Only proceed with a blank virtual disk you intend to overwrite.

1. **Create a VM** — VMware Workstation Pro: guest type
   *Linux / Other Linux 5.x kernel 64-bit*, firmware **UEFI** (no Secure
   Boot), attach the ISO to the CD drive, and **add a hard disk on an IDE
   controller** — VM Settings → Add → Hard Disk → Bus: **IDE**
   (1–2 GB is plenty). This is the disk `install` writes to.
2. **Power on** → amber boot UI with real `[ OK ]` steps → `jaros@live:~$`.
   Type `help`. Type `install`, confirm with `yes` — JarOS writes its
   bootloader and kernel onto the hard disk. Disconnect the CD drive and
   power on again: the machine boots JarOS **by itself, from its own disk**.

<details>
<summary><b>No VMware? Run it in QEMU</b> — the same setup the automated test uses</summary>

```bash
sudo apt install qemu-system-x86 ovmf            # Debian / Ubuntu
truncate -s 128M jaros.img                       # blank target disk
cp /usr/share/OVMF/OVMF_VARS_4M.fd VARS.fd       # OVMF writes to VARS
qemu-system-x86_64 -machine pc -m 512 -vga std \
    -drive if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd \
    -drive if=pflash,format=raw,file=VARS.fd \
    -drive file=jaros.img,format=raw,if=ide,index=0,media=disk \
    -cdrom JarOS-0.4.2-x86_64.iso
```
</details>

<details>
<summary><b>Writing the ISO to a USB stick</b> — boots on UEFI and BIOS alike</summary>

The ISO carries a hand-built **isohybrid MBR**: `dd` it to a stick and it
boots on both firmware generations.

```bash
sudo dd if=JarOS-0.4.2-x86_64.iso of=/dev/sdX bs=4M status=progress && sync
```
</details>

> **`install` says "no ATA hard disks detected on this machine"?**
> The installer's ATA driver only sees disks on the legacy IDE bus.
> In VMware set the hard disk bus to **IDE** (not NVMe/SATA/SCSI); in QEMU
> attach the disk with `if=ide` (as above). Then run `install` again.

> **VMware shows "Cannot connect the virtual device sata0:1"?**
> Answer **No**, then fix the stale CD/DVD device: VM Settings → CD/DVD →
> *Use ISO image file* (or remove and re-add the drive). Full solution in
> the [troubleshooting table](docs/VMWARE.md#troubleshooting).

Full VMware guide: [docs/VMWARE.md](docs/VMWARE.md).

</details>

## Build from source

```bash
sudo apt install clang lld gcc nasm mtools dosfstools xorriso \
                 python3-pil qemu-system-x86 ovmf
git clone https://github.com/Daronely/JarOS && cd JarOS
make iso     # -> JarOS-0.4.2-x86_64.iso (UEFI + BIOS bootable)
```

| Target | What it does |
|---|---|
| `make iso` | builds bootloader + kernel + BIOS stages, packs the dual-boot ISO |
| `make check` | validates the ISO structure (El Torito ×2, FAT16, PE32+, ELF64) |
| `make test-unit` | runs hardware-independent checks with AddressSanitizer and UndefinedBehaviorSanitizer |
| `make test-bios` | boots under SeaBIOS, checks the actual page table and four payloads, runs the shell and verifies ACPI shutdown |
| `make test` | boots it under QEMU + OVMF, drives the whole shell — **44 checks**, install + cold boot from disk included, screenshots + serial log into `test/` |
| `make font` | regenerates the embedded 5-size bitmap font from a system TTF |

Toolchain variants and design notes: [docs/BUILD.md](docs/BUILD.md).

## What's inside the jar

| Layer | What is real about it |
|---|---|
| **Bootloader** (`boot/`) | hand-written UEFI PE32+ application (no EDK2, no gnu-efi), amber three-stage boot UI with a real progress bar, full ELF64 validation — plus a from-scratch BIOS boot path (0.4.2): 16-bit real-mode stage 1, CHS + LBA readers, unreal mode → long mode, 64-bit C finisher |
| **Kernel** (`kernel/`) | freestanding ELF64 at 2 MiB: own GDT/IDT, exception register dumps, PIC/PIT/RTC, interrupt-driven PS/2 keyboard, framebuffer console with 5 font sizes and box glyphs, ATA/ATAPI driver + FAT16 writer, EFI-runtime + ACPI power |
| **Live shell** (`shell/`) | `jaros@live:~$` with line editing and history; 19 real commands incl. `install`, which writes a genuine MBR + FAT16 boot volume that real firmware boots by itself |

### The 19 shell commands

`help` · `about` · `version` · `sysinfo` · `cpuinfo` · `meminfo` · `bootinfo`
· `diskinfo` · `uptime` · `date` · `echo` · `history` · `clear` · `reboot`
· `shutdown` · `hiss` (power-off) · `br` / `sr` (font bigger/smaller) ·
`install`

Every value they print is read from the hardware at run time — no canned
strings.

## Tested for real

The automated harness (`tools/run_qemu_test.py`) boots the ISO with OVMF,
types real PS/2 keystrokes through QMP and asserts on the serial log:

- ✅ 44/44 checks passing (structure, boot, shell, installer, cold boot)
- ✅ `install` writes MBR + FAT16 → machine **cold boots from disk with no ISO attached**
- ✅ `reboot` really restarts, `shutdown`/`hiss` really power off (ACPI S5)
- ✅ screenshots + serial log captured for every step (`test/` after `make test`)

## The paper — *The Universe in a Jar*

JarOS is accompanied by a published paper —
*"The Jar Hypothesis: An Exploration of Reality, Existence, and the
Universe Within a Jar"* by Amirali Ghoddousi, 2026. It takes a deliberately
naïve question seriously: *if you drop a marble into a glass jar and close
the lid, have you not made a universe?* — and derives four falsifiable
principles (the Glass = isolation, the Lid = the narrow syscall interface,
the Marble = the unit of execution, the Shelf = the scheduler), each mapped
one-to-one onto kernel mechanisms. The philosophy becomes acceptance tests:
isolation, interface completeness, enumerability, finitude.

- On Zenodo: [10.5281/zenodo.24743692](https://zenodo.org/records/24743692) (CC BY 4.0)
- Author: [ORCID 0009-0009-0533-6666](https://orcid.org/0009-0009-0533-6666)
- PDFs in this repo: [English](docs/papers/JarOS_Paper_EN.pdf) · [فارسی](docs/papers/JarOS_Paper_FA.pdf)

## Documentation

| Document | Contents |
|---|---|
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | module map, boot flow, design decisions, roadmap |
| [docs/BOOT_PROTOCOL.md](docs/BOOT_PROTOCOL.md) | the bootloader ↔ kernel contract |
| [docs/BUILD.md](docs/BUILD.md) | build system, ISO layout, toolchain variants |
| [docs/SHELL.md](docs/SHELL.md) | command reference |
| [docs/VMWARE.md](docs/VMWARE.md) | VMware Workstation Pro guide + troubleshooting |
| [docs/TESTING.md](docs/TESTING.md) | what the automated test verifies |

## FAQ

**Is this a Linux distro?** No. There is no Linux anywhere in it — not in the
boot path, not in userland, not even a libc. The kernel is a freestanding
ELF64 built with `-nostdlib -fno-builtin`.

**Can I daily-drive it?** Not yet — 0.4.2 is deliberately a live system:
boot, explore, install to disk. Networking, SMP and persistent userland are
on the roadmap (the paper's §7 maps each milestone to the principle it
serves).

**Why is the hard disk IDE-only?** The 0.4.2 installer writes through the
legacy ATA PIO driver. NVMe/AHCI install paths are milestone M2 on the
roadmap; no alternative firmware-based installer is implemented yet.

**Does it boot on real hardware?** It is tested on OVMF (the reference UEFI
implementation) and SeaBIOS. Real-machine quirks are exactly the kind of
issue reports that help — attach a serial log and it can be diagnosed
precisely. The UEFI loader and kernel log to COM1; the BIOS real-mode
stages use VGA teletype before the 64-bit finisher starts serial output.

## Scope of 0.4.2 (by design)

Deliberately minimal but real: no desktop, no networking, no graphical
environment — the architecture leaves clean seams for all of them. Everything
that *is* implemented is real: hardware values are read from the hardware,
`uptime` counts real timer interrupts, `reboot` restarts the machine, and
`install` writes a genuine MBR + FAT16 volume.

## Contributing and AI-assisted maintenance

Start with [AI_PROMPT.md](AI_PROMPT.md), reproduce the problem, add a
regression check, then run `make test-unit`, `make check` and the relevant
QEMU path. Each delivered update must increment the version, synchronize
the documentation and complete the AI handoff for the next maintainer.
Never commit access tokens, credentials, generated disks or local logs.
Passing tests do not mean every possible bug or hardware configuration
has been covered.

## License

MIT — see [LICENSE](LICENSE). The embedded font is rendered from DejaVu
Sans Mono (free redistribution, see [tools/mkfont.py](tools/mkfont.py)).

---

<div align="center">

**JarOS** · an open jar, an operating system, a small universe.

[⬇ Download the ISO](https://github.com/Daronely/JarOS/releases/download/v0.4.2/JarOS-0.4.2-x86_64.iso) ·
[📄 Read the paper](https://zenodo.org/records/24743692) ·
[🌐 Website](https://jx3.ir/)

</div>
