# JarOS 0.2.0 - QEMU/OVMF test report

* date: 2026-12-01T13:52:40
* environment: QEMU (pc machine) + OVMF UEFI firmware, x86-64, 512 MiB
* serial log: `boot.log`

**Result: PASS (31/31 checks passed)**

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
| 28 | reboot command restarts the machine (second boot observed) | PASS |  |
| 29 | second boot reaches the shell again | PASS |  |
| 30 | screenshot 08-second-boot-shell.png (has screen content) | PASS |  |
| 31 | shutdown command powers the machine off (qemu exited) | PASS | exit code 0 |

Screenshots are in `test/screenshots/`. The serial log in `test/boot.log` contains the full bootloader and kernel trace (every line prefixed `[boot]`/`[kern]`/`[shell]`).
