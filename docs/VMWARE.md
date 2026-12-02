# JarOS 0.4.0 — Running in VMware Workstation Pro

## Create the VM

1. **File → New Virtual Machine → Custom (advanced)**
2. **Guest Operating System**: *Installer disc image file* → select the
   JarOS ISO (any choice works; pick *I will install the operating system
   later* if you do not want the wizard to complain about an unknown OS)
   - Guest OS: **Linux**, Version: **Other Linux 5.x kernel 64-bit**
3. **Firmware** — this is the critical step:
   - after creating the VM: **VM Settings → Options tab → Advanced →
     Firmware type: UEFI** (do **not** enable Secure Boot — JarOS does not
     sign its binaries, and UEFI would refuse to launch them)
4. Keep or add a hard disk — this is the target of the `install` command:
   **VM Settings → Add → Hard Disk → Virtual Disk → Bus: IDE**
   The disk **must be on an IDE controller**: the installer's ATA driver
   probes the legacy IDE bus, so NVMe, SCSI and SATA disks are *not* visible
   to it (VMware's default for new UEFI VMs is NVMe — change it). A 1–2 GB
   disk is plenty.
5. **CD/DVD**: *Use ISO image file* → JarOS-0.4.0-x86_64.iso, and enable
   *Connect at power on*.
6. Power on.

## What you should see

1. The OVMF/VMware logo may flash briefly.
2. The **JarOS bootloader**: ASCII logo, `Hello, welcome to JarOS.`,
   seven boot steps each marked `[ OK ]` after the real operation
   succeeds, and a progress bar.
3. The **SYSTEM REQUIREMENTS** table — all rows `[ OK ]` on typical hosts
   (NX, and 64–512 MiB memory, are `[WARN]`-able but not fatal).
4. The **JAROS SYSTEM REPORT** with your real CPU, memory, firmware and
   resolution.
5. `Starting JarOS...` → the **live shell banner** → `jaros@live:~$`.
6. Type `help`, `sysinfo`, `cpuinfo`, `meminfo`, `uptime`, `date`,
   `bootinfo`, `echo Hello JarOS`, `history`.
7. `reboot` restarts the VM into JarOS again; `shutdown` powers it off
   (VMware may still show "the guest has done a clean shutdown" or keep
   the window — the machine itself is off; ACPI power-off via the FADT).

## Capturing a boot log (optional, recommended)

**VM Settings → Add → Serial Port → Use output file** → `jaros-boot.log`.
JarOS writes a machine-readable log to COM1 (115200 8N1) — the same log
the automated QEMU test asserts against:

```
JAROS BOOTLOADER 0.4.0 (UEFI x86-64)
[boot] memory map: 108 entries, 475 MiB total, 464 MiB usable
[boot] graphics: 1024x768 32 bpp, fb=0x80000000, pitch=4096, BGRx32
[boot] kernel ELF: ET_EXEC x86_64, 3 PT_LOAD, entry 0x200000
[boot] ExitBootServices: OK
JAROS KERNEL 0.4.0 (x86-64, bare metal)
[kern] console: 1024x768 linear framebuffer, 128 cols x 48 rows
[shell] ready - interactive prompt is up
```

## Troubleshooting

| Symptom | Cause / fix |
|---|---|
| `Cannot connect the virtual device sata0:1. No corresponding device is available on the host` | The VM has a **CD/DVD drive on a SATA controller** and VMware cannot attach it at power-on (the host device is gone or busy — this happens with physical-drive mappings and after the controller was removed). Click **No** (do *not* retry every power-on), then: **VM Settings → CD/DVD** — either set it to *Use ISO image file* → `JarOS-0.4.0-x86_64.iso`, or **Remove** the stale drive and **Add → CD/DVD Drive** fresh. If the SATA controller itself is empty afterwards, remove it too (**VM Settings → Hard Disk bus is IDE for JarOS anyway**). |
| `install: no ATA hard disks detected on this machine` | The VM's hard disk is on NVMe/SATA/SCSI. The installer's ATA driver only sees the legacy IDE bus — add the disk with **Bus: IDE** (VM Settings → Add → Hard Disk → Bus: IDE), or move it, then run `install` again. |
| `EFI VMware Virtual IDE CDROM Drive - No compatible bootloader found` | The ISO is missing the UEFI El Torito entry, `EFI/BOOT/BOOTX64.EFI` inside a FAT image, or the firmware is set to BIOS. JarOS ISOs ship the correct structure (verify with `python3 tools/check_iso.py <iso>`); on the VM side make sure **Firmware type: UEFI**. |
| Black screen after the VMware logo | Give the VM ≥ 512 MiB memory (the bootloader needs a direct-access 1024x768x32 GOP mode). |
| "Secure Boot violation" / refused launch | Disable Secure Boot on the VM (see step 3). |
| Bootloops into firmware setup | Press ESC during boot, make sure the CD is the first boot entry; with UEFI firmware the CD appears as `EFI VMware Virtual IDE CDROM Drive`. |
| Garbled screen | The framebuffer mode is set but the console looks wrong → file an issue with the serial log; the serial log never depends on the display. |

## USB sticks

The ISO carries the El Torito UEFI entry required for CD/DVD boot. For
USB sticks, copy the *contents* of the ISO (especially `EFI/BOOT/...`)
onto a FAT32-formatted stick — the same `BOOTX64.EFI` runs from any
removable media path.
