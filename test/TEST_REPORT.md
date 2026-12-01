# JarOS 0.3.0 - QEMU/OVMF test report

* date: 2026-12-01T15:36:17
* environment: QEMU (pc machine) + OVMF UEFI firmware, x86-64, 512 MiB
* serial log: `boot.log`

**Result: PASS (44/44 checks passed)**

| # | check | result | detail |
|---|-------|--------|--------|
| 1 | UEFI boot: OVMF loaded JarOS bootloader from El Torito FAT | PASS |  |
| 2 | screenshot 01-boot-steps.png (has screen content) | PASS |  |
| 3 | bootloader: hardware detection + requirements table reached | PASS |  |
| 4 | screenshot 02-system-requirements.png (has screen content) | PASS |  |
| 5 | screenshot 03-system-report.png (has screen content) | PASS |  |
| 6 | ExitBootServices succeeded | PASS |  |
| 7 | kernel reached the interactive live shell | PASS |  |
| 8 | screenshot 04-live-cli-banner.png (has screen content) | PASS |  |
| 9 | shell: help lists commands | PASS |  |
| 10 | screenshot 05-cli-help.png (has screen content) | PASS |  |
| 11 | shell: version prints JarOS version | PASS |  |
| 12 | shell: about prints project info | PASS |  |
| 13 | shell: sysinfo prints system summary | PASS |  |
| 14 | screenshot 05-cli-sysinfo.png (has screen content) | PASS |  |
| 15 | shell: cpuinfo prints processor details | PASS |  |
| 16 | screenshot 05-cli-cpuinfo.png (has screen content) | PASS |  |
| 17 | shell: meminfo prints UEFI memory map | PASS |  |
| 18 | screenshot 05-cli-meminfo.png (has screen content) | PASS |  |
| 19 | shell: uptime counts real PIT ticks | PASS |  |
| 20 | shell: date prints RTC time | PASS |  |
| 21 | shell: bootinfo prints boot protocol details | PASS |  |
| 22 | screenshot 05-cli-bootinfo.png (has screen content) | PASS |  |
| 23 | shell: history lists executed commands | PASS |  |
| 24 | shell: unknown command prints an error | PASS |  |
| 25 | screenshot 06-cli-unknown-command.png (has screen content) | PASS |  |
| 26 | shell: echo prints user text | PASS |  |
| 27 | screenshot 07-cli-echo.png (has screen content) | PASS |  |
| 28 | shell: diskinfo lists the ATA hard disk | PASS |  |
| 29 | screenshot 07-cli-diskinfo.png (has screen content) | PASS |  |
| 30 | installer: shows disk + asks for confirmation | PASS |  |
| 31 | screenshot 08-install-confirm.png (has screen content) | PASS |  |
| 32 | installer: MBR + FAT16 volume written to the hard disk | PASS |  |
| 33 | installer: reports completion with file sizes | PASS |  |
| 34 | screenshot 09-install-done.png (has screen content) | PASS |  |
| 35 | reboot command restarts the machine (second boot observed) | PASS |  |
| 36 | second boot reaches the shell again | PASS |  |
| 37 | screenshot 10-second-boot-shell.png (has screen content) | PASS |  |
| 38 | shutdown command powers the machine off (qemu exited) | PASS | exit code 0 |
| 39 | cold boot from hard disk: firmware runs the installed bootloader (no ISO present) | PASS |  |
| 40 | cold boot from hard disk: reaches the live shell | PASS |  |
| 41 | screenshot 11-cold-boot-from-disk.png (has screen content) | PASS |  |
| 42 | cold boot from hard disk: shell executes commands | PASS |  |
| 43 | screenshot 12-disk-boot-sysinfo.png (has screen content) | PASS |  |
| 44 | hiss command powers off from disk boot (qemu exited) | PASS | exit code 0 |

Screenshots are in `test/screenshots/`. The serial log in `test/boot.log` contains the full bootloader and kernel trace (every line prefixed `[boot]`/`[kern]`/`[shell]`).
