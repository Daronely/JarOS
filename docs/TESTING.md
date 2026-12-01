# JarOS 0.4.0 — Testing

Two layers, both automated, both honest: nothing is reported as passed
that did not actually run.

## Layer 1 — structural validation (`make check`)

`tools/check_iso.py` inspects the built ISO byte by byte:

- ISO9660 Primary Volume Descriptor (`CD001` at sector 16)
- El Torito Boot Record Volume Descriptor (sector 17)
- boot catalog: validation-entry checksum, key `0x55AA`,
  **Platform ID 0xEF (EFI)** present, boot entry in **no-emulation** mode
- the boot image is a FAT filesystem containing `EFI/BOOT/BOOTX64.EFI`
  and `EFI/BOOT/KERNEL.ELF`
- `BOOTX64.EFI` is PE32+ x86-64 with subsystem 10 (EFI application)
- `KERNEL.ELF` is ELF64 `ET_EXEC` `EM_X86_64`
- the ISO9660 volume also exposes `EFI/BOOT/BOOTX64.EFI`

This is the layer that catches the classic
*"EFI VMware Virtual IDE CDROM Drive — No compatible bootloader found"*.

## Layer 2 — full system test (`make test`)

`tools/run_qemu_test.py` boots the ISO under **QEMU with OVMF** (UEFI
firmware), tail of the serial port as its ground truth, and drives the
machine through QMP:

1. waits for the real bootloader banner and step log on COM1
2. screenshots the three bootloader screens as they happen
3. asserts `ExitBootServices: OK`
4. waits for the kernel's `[shell] ready` marker
5. types every command with **emulated PS/2 keystrokes** (`send-key`),
   asserting each `[shell] exec: <cmd>` echo on the serial log
6. exercises the unknown-command path
7. runs `diskinfo` and verifies the ATA disk is listed
8. runs `install`, types `yes`, and verifies the MBR + FAT16 volume is
   written to the attached hard disk (checked through the serial log
   and byte-inspected afterwards)
9. runs `reboot` and **verifies a full second boot**
10. runs `shutdown` and verifies the ACPI power-off exits QEMU cleanly
11. **phase 2 — cold boot from the installed disk alone**: starts a
    brand new QEMU with *no ISO attached*, only the hard disk JarOS was
    installed on; verifies the firmware boots the installed bootloader,
    the shell becomes interactive, commands run, and `hiss` powers off
9. converts every screendump to PNG and checks it is not blank
10. writes `test/TEST_REPORT.md`, `test/boot.log` and `test/screenshots/`

Every assertion maps to a real observable, either on the serial port
(what the firmware/kernel actually did) or on the framebuffer
(what the user actually sees).

## Running

```bash
make check   # no VM needed
make test    # needs qemu-system-x86_64 + ovmf
```

Sample output:

```
== JarOS 0.4.0 system test ==
  [OK]  UEFI boot: OVMF loaded JarOS bootloader from El Torito FAT
  [OK]  ExitBootServices succeeded
  [OK]  kernel reached the interactive live shell
  [OK]  shell: help lists commands
  ...
  [OK]  reboot command restarts the machine (second boot observed)
  [OK]  second boot reaches the shell again
  [OK]  shutdown command powers the machine off (qemu exited)
RESULT: PASS - 38/38 checks passed
```

CI (GitHub Actions) runs layer 1 on every push; layer 2 needs a KVM-less
runner budget, so the released artifacts additionally carry the report
from a maintained environment — regenerate anytime with `make test`.

## What is intentionally NOT tested

- No multitasking/scheduling claims (0.3.0 is single-threaded)
- No network, filesystem or userspace (not implemented yet — see the
  roadmap; the test suite grows with each of them)
