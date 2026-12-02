# JarOS 0.4.2 — Testing

Tests are separated by what they actually prove. Nothing is reported as
passed unless it ran; a valid ISO is not evidence that either firmware
path reaches the shell.

## Validation layers

| Command | Scope |
|---|---|
| `make test-unit` | 71 hosted C sanitizer assertions, 3 Python ISO-catalog tests and 1 compiler target-ISA regression |
| `make check` | ISO9660, dual El Torito catalog, FAT image, PE32+ EFI application and ELF64 kernel structure |
| `make test` | QEMU + OVMF UEFI: 44 checks covering boot, shell dispatch, screenshots, installation, reboot, shutdown and cold boot from the installed disk without CD |
| `make test-bios` | QEMU + SeaBIOS CD boot: 8 checks covering the C finisher, ELF load, shell, four payloads, 2-MiB page branch, version execution/output and ACPI shutdown |

C assertions cover parser boundaries, history wraparound, malformed memory
maps, overflowing allocator requests, FAT16 cluster/FAT capacity, BPB total
sector fields, installer-cache rejection before I/O, invalid ATA transfers,
and malformed/overlapping ELF segments. Python tests cover BIOS floppy
media detection, forbidden UEFI emulation and a truncated catalog.
The ISA regression injects an x86-64-v3 default, then applies the actual
Makefile flags and rejects BMI/BMI2 instructions in the BIOS object. This
catches distribution compiler defaults that would crash on the minimum CPU.

## Full local run

Requires the packages in [BUILD.md](BUILD.md). Use disposable virtual disk
images only; these tests never need a physical disk.

```sh
make test-unit
make iso
make check
make test-bios
python3 tools/run_bios_test.py JarOS-0.4.2-x86_64.iso \
    --cpu max --output-dir test/bios-1gb
make test
python3 tools/run_bios_test.py test/harddisk.img --disk \
    --output-dir test/bios-installed
python3 tools/run_bios_test.py JarOS-0.4.2-x86_64.iso --disk \
    --output-dir test/bios-usb
```

`qemu64` exercises the 2-MiB PD path; `max` exercises 1-GiB PDP large
pages. The BIOS runner inspects both the page table and the 184-byte BIOS
context through QMP, rather than guessing the branch or payload count from
an execution banner. Its shell/version and shutdown checks are real PS/2
keystrokes and a real QEMU process exit.

`--disk` on the ISO exercises the raw-written USB/hybrid MBR layout without
requiring a USB device. `--disk` on `test/harddisk.img` exercises the disk
actually written by the kernel installer.

## Reports and CI

UEFI writes `test/TEST_REPORT.md`, `boot.log`, `boot-disk.log` and PNG
screenshots. BIOS runs write their own `TEST_REPORT.md`, `boot.log` and
`shell.png`. Generated logs/disks/screenshots are ignored by git. A failed
run retains the observations it actually reached and exits nonzero.

GitHub Actions runs host/structural checks, BIOS CD boot for both page
sizes, UEFI install/cold boot, installed-disk BIOS and raw-image BIOS.
Reports and screenshots are uploaded even when a runtime step fails.
Publication runs only after all required checks pass.

## 2026-12-03 maintenance results

The final 0.4.2 validation results are summarized in [CHANGELOG.md](../CHANGELOG.md).
Baseline 0.4.0 passed 44 UEFI checks but failed to reach the BIOS live shell;
this session found the missing 32-bit address overrides, broken 64-bit page
entries, invalid GDT selector and unmatched 8.3 payload names behind that
failure. Both BIOS page-size branches now reach the real live shell and
power off through ACPI.

## Limits

- UEFI command execution logs prove dispatch, not complete semantic output
  correctness for every command. Screenshot content checks are not pixel
  baselines.
- QEMU/OVMF/SeaBIOS success does not certify VMware or physical hardware.
- Corrupt-media, BIOS firmware register preservation and unusual VBE pixel
  formats need more negative and hardware tests.
- No scheduling, networking, userspace or persistent user filesystem tests
  are claimed: those features are not implemented.
