# Changelog

## 0.4.2 — 2026-12-03 · Live Ember

Follow-up portability fix discovered by the new GitHub Actions BIOS test.
Ubuntu 26.04's x86-64-v3 compiler default emitted BMI2 `SHRX` inside the
BIOS hex formatter. `qemu64` does not support BMI2, so the CPU reset after
printing `kernel loaded, entry`. The same failure was reproduced locally
by compiling the BIOS C finisher with an x86-64-v3 target.

- Pin bootloader/kernel/BIOS C code to `-march=x86-64 -mtune=generic`,
  independently of the distribution's compiler defaults.
- Add a disassembly regression check that supplies an x86-64-v3 default
  and verifies the real kernel flags still emit only baseline integer ISA.
- Synchronize the patch version, bilingual README, testing documentation
  and AI handoff. All 0.4.1 safety and BIOS fixes remain included.
- Local validation: 71 C sanitizer assertions, 3 Python catalog tests,
  1 compiler-ISA check, ISO structure, 44 UEFI runtime checks and four
  8-check BIOS scenarios (CD 2-MiB, CD 1-GiB, raw USB, installed disk).

Totals: **75 regression checks + 76 runtime checks**. GitHub Actions
rebuilds and tests these paths on its own compiler; do not confuse the
previous 0.4.1 CI failure with the local test results recorded below.

## 0.4.1 — 2026-12-03 · Live Ember

Maintenance release: the legacy BIOS path now reaches the same real live
shell as UEFI. No desktop, networking or new storage-controller support
is claimed.

### Boot fixes

- Force 32-bit address encoding for flat memory accesses in 16-bit stage2;
  address-overflow warnings now fail the NASM build.
- Separate real-mode firmware segments from flat FS data access, restore
  segment state after BIOS calls and preserve result flags/registers.
- Write proper 64-bit paging entries, use 4-KiB PD strides, add the null
  GDT descriptor and use the valid long-mode data selector.
- Pass VBE SetMode in BX, use the correct RSDP signature and avoid using
  CPUID's ECX output as a brand-string loop counter.
- Read the right FAT sector, zero-extend the cluster index and use exact
  eleven-byte 8.3 names for KERNEL.ELF and STAGE2.BIN.
- Move BIOS stage2/MBR payload buffers out of the kernel-file region,
  enforce per-chain buffer limits and preserve actual file sizes.
- Use I/O-port instructions for COM1 instead of treating UART ports as RAM.
- Read the disk partition LBA from its MBR instead of assuming 2048, check
  the stage2 signature and preserve INT 13h carry in both stage1 readers.
- Share overflow-safe ELF validation across BIOS and UEFI, including
  segment extents, page overlap, total memory and executable entry checks.
- Retain all four installation payloads on the UEFI path, avoid a filename
  literal overread, preserve final ExitBootServices retry failures and use
  fixed registers for the assembly kernel handoff.

### Kernel, disk and shell fixes

- Validate physical memory-map descriptors and reject overflowing region
  sizes, aligned allocation requests and heap extents. Exclude the BIOS
  kernel stack and memory beyond its identity map from the heap.
- Clear the complete ATA disk table, decode IDENTIFY logical-sector sizes
  in words, enforce supported transfer counts/sector sizes/LBAs and check
  both flush timeout and device error flags.
- Calculate a sufficient FAT16 table without unsigned-underflow fallbacks
  or FAT12-count volumes masquerading as FAT16.
- Set BPB TotSec16 to zero for large partitions, write the actual hidden
  sector count, preflight files/directories against the 2-MiB installer
  cache, and do not commit an MBR after a volume-write failure.
- Require an exact case-insensitive `yes` before installation, handle
  zero-capacity parser output buffers and report BIOS firmware correctly.

### Build and documentation

- One version header supplies Make, Python tools, ISO metadata, runtime
  test markers and CI artifact names. C header dependencies rebuild
  affected binaries automatically.
- Add hosted ASan/UBSan regression checks, ISO catalog negative tests and
  BIOS runtime tests for both page sizes, installed disks and raw USB images.
- CI runs both firmware paths and uploads test evidence on failure before
  allowing publication. Rolling releases fail closed on API errors and
  point their tag at the commit that actually produced the ISO.
- Refresh English/Persian READMEs, real screenshots, build/testing/protocol
  documentation and the full AI maintainer handoff. The owner's policy to
  increment versions and complete AI_PROMPT.md on every update is recorded.

### Validation

| Suite | Result |
|---|---|
| Hosted C assertions, AddressSanitizer + UndefinedBehaviorSanitizer | 71/71 PASS |
| Python ISO-catalog regression tests | 3/3 PASS |
| ISO structural validation | PASS |
| QEMU/OVMF UEFI, install, reboot, shutdown, no-CD cold boot | 44/44 PASS |
| SeaBIOS CD, 2-MiB page tables | 8/8 PASS |
| SeaBIOS CD, 1-GiB page tables | 8/8 PASS |
| SeaBIOS raw ISO/USB MBR layout | 8/8 PASS |
| SeaBIOS disk actually written by the kernel installer | 8/8 PASS |

Runtime total: **76/76 checks**. Results describe the tested QEMU machines,
not a guarantee that every physical machine or corrupt input is supported.
See [TESTING.md](docs/TESTING.md) for exact commands and test limitations.

## 0.4.0 — previous baseline

Dual BIOS/UEFI image construction, jar logo/screenshots, shell box-font
fixes and a QEMU/OVMF installer/cold-boot test. The maintained baseline
passed 44 UEFI checks, but its legacy BIOS path did not reach the shell.
Git history retains the earlier changes; this release does not rewrite
the project's papers or license.
