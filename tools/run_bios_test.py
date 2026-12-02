#!/usr/bin/env python3
"""Exercise the real BIOS boot path, shell and ACPI shutdown with QEMU."""
import argparse
from pathlib import Path
import subprocess
import tempfile
import struct

from project_version import VERSION
from run_qemu_test import QMP, wait_for, ppm_to_png


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("image")
    parser.add_argument("--disk", action="store_true")
    parser.add_argument("--cpu", choices=["qemu64", "max"], default="qemu64")
    parser.add_argument("--output-dir", default="test/bios")
    parser.add_argument("--timeout", type=int, default=60)
    args = parser.parse_args()
    output = Path(args.output_dir).resolve()
    output.mkdir(parents=True, exist_ok=True)
    log = output / "boot.log"
    log.unlink(missing_ok=True)
    results = []

    def check(name, passed):
        results.append((name, passed))
        print(f"{'PASS' if passed else 'FAIL'}: {name}", flush=True)
        if not passed:
            raise RuntimeError(name)

    with tempfile.TemporaryDirectory(prefix="jaros-bios-") as tmp:
        command = ["qemu-system-x86_64", "-m", "512", "-cpu", args.cpu,
                   "-display", "none", "-vga", "std", "-serial", f"file:{log}",
                   "-qmp", f"unix:{tmp}/qmp.sock,server,nowait"]
        image = str(Path(args.image).resolve())
        if args.disk:
            command += ["-drive", f"file={image},format=raw,if=ide"]
        else:
            command += ["-cdrom", image]
        process = subprocess.Popen(command, stdout=subprocess.DEVNULL,
                                   stderr=subprocess.PIPE)
        try:
            check("BIOS reaches the C finisher",
                  wait_for(str(log), "[bios] stage2 C finisher", args.timeout) >= 0)
            check("BIOS loads the kernel ELF",
                  wait_for(str(log), "[bios] kernel loaded", 10) >= 0)
            check("BIOS kernel reaches the live shell",
                  wait_for(str(log), "[shell] ready", 15) >= 0)
            qmp = QMP(f"{tmp}/qmp.sock")
            context_file = Path(tmp) / "context.bin"
            qmp.cmd("human-monitor-command", **{"command-line":
                    f'pmemsave 0x7a00 184 "{context_file}"'})
            context = context_file.read_bytes()
            check("BIOS reads four complete install payloads",
                  struct.unpack_from("<I", context, 180)[0] == 15 and
                  all(struct.unpack_from("<I", context, offset)[0] > 0
                      for offset in (152, 160, 168, 176)))
            pages_file = Path(tmp) / "pages.bin"
            qmp.cmd("human-monitor-command", **{"command-line":
                    f'pmemsave 0x51000 8 "{pages_file}"'})
            uses_gigabyte = bool(struct.unpack("<Q", pages_file.read_bytes())[0] & 0x80)
            check("BIOS page-size branch matches the selected CPU",
                  uses_gigabyte == (args.cpu == "max"))
            qmp.screendump(str(output / "shell.ppm"))
            ppm_to_png(str(output / "shell.ppm"), str(output / "shell.png"))
            offset = log.stat().st_size
            qmp.type_text("version")
            qmp.press_enter()
            check("BIOS shell executes version",
                  wait_for(str(log), "[shell] exec: version", 10, offset) >= 0)
            check("BIOS shell reports current version",
                  wait_for(str(log), VERSION, 10, offset) >= 0)
            qmp.type_text("shutdown")
            qmp.press_enter()
            check("BIOS ACPI shutdown exits QEMU", process.wait(timeout=15) == 0)
        except (RuntimeError, subprocess.TimeoutExpired) as error:
            if not results or results[-1][1]:
                results.append((str(error), False))
            print(f"BIOS test stopped: {error}", flush=True)
        finally:
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait()

    report = [f"# JarOS {VERSION} BIOS test", "",
              f"CPU: {args.cpu}; media: {'disk' if args.disk else 'CD'}", "",
              "| Check | Result |", "|---|---|"]
    report += [f"| {name} | {'PASS' if passed else 'FAIL'} |"
               for name, passed in results]
    (output / "TEST_REPORT.md").write_text("\n".join(report) + "\n")
    return 0 if results and all(passed for _, passed in results) else 1


if __name__ == "__main__":
    raise SystemExit(main())
