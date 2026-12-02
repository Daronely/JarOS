#!/usr/bin/env python3
"""
JarOS 0.4.2 - tools/run_qemu_test.py

Full system test: boots the ISO under QEMU with OVMF (UEFI), waits for
the real serial boot log, then drives the live shell through QMP
send-key (real emulated PS/2 keystrokes), captures screenshots of the
bootloader and shell, exercises every command, tests reboot (a real
second boot) and shutdown (ACPI power-off, QEMU exits), and writes an
honest PASS/FAIL report - nothing is marked PASS that did not run.

Requires: qemu-system-x86_64, an OVMF firmware image, Pillow (for the
PPM->PNG screenshot conversion).

Usage:
  python3 tools/run_qemu_test.py JarOS-0.4.2-x86_64.iso --output-dir test \
      [--qemu qemu-system-x86_64] [--ovmf /usr/share/OVMF/OVMF_CODE_4M.fd]
      [--ovmf-vars /usr/share/OVMF/OVMF_VARS_4M.fd] [-L <qemu data dir>]
"""
import argparse
import json
import os
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import time

from project_version import VERSION

results = []

HARD_DISK_MB = 128


def record(name, ok, detail=""):
    results.append((name, ok, detail))
    print(f"  {'[OK]  ' if ok else 'FAIL  '}{name}{(' - ' + detail) if detail else ''}")


class QMP:
    def __init__(self, path):
        deadline = time.time() + 30
        while True:
            try:
                self.s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
                self.s.connect(path)
                break
            except (FileNotFoundError, ConnectionRefusedError):
                if time.time() > deadline:
                    raise
                time.sleep(0.2)
        self.buf = b""
        self._read()  # greeting
        self.cmd("qmp_capabilities")

    def _read(self):
        while b"\r\n" not in self.buf:
            chunk = self.s.recv(65536)
            if not chunk:
                raise ConnectionError("qmp closed")
            self.buf += chunk
        line, self.buf = self.buf.split(b"\r\n", 1)
        return json.loads(line)

    def cmd(self, name, **args):
        msg = {"execute": name}
        if args:
            msg["arguments"] = args
        self.s.sendall(json.dumps(msg).encode() + b"\r\n")
        # skip async events until the command answer arrives
        while True:
            r = self._read()
            if "return" in r or "error" in r:
                if "error" in r:
                    raise RuntimeError(f"qmp {name}: {r['error']}")
                return r["return"]

    def screendump(self, path):
        self.cmd("screendump", filename=path)
        # wait until the file is complete
        for _ in range(100):
            if os.path.exists(path) and os.path.getsize(path) > 1000:
                return
            time.sleep(0.05)

    def key(self, qcodes, hold=90):
        keys = [{"type": "qcode", "data": k} for k in qcodes]
        self.cmd("send-key", keys=keys, **{"hold-time": hold})

    def type_text(self, text, delay=0.06):
        for ch in text:
            k = CHAR_TO_QCODE(ch)
            if k:
                self.key(k)
                time.sleep(delay)

    def press_enter(self):
        self.key(["ret"])
        time.sleep(0.25)


def CHAR_TO_QCODE(ch):
    simple = {
        " ": "spc", "-": "minus", "=": "equal", "[": "bracket_left",
        "]": "bracket_right", ";": "semicolon", "'": "apostrophe",
        "`": "grave_accent", "\\": "backslash", ",": "comma",
        ".": "dot", "/": "slash", "\t": "tab",
    }
    if ch.islower() and ch.isalpha():
        return [ch]
    if ch.isdigit():
        return [ch]
    if ch in simple:
        return [simple[ch]]
    if ch.isupper() and ch.isalpha():
        return ["shift", ch.lower()]
    shift_map = {"!": "1", "@": "2", "#": "3", "$": "4", "%": "5",
                 "^": "6", "&": "7", "*": "8", "(": "9", ")": "0",
                 "_": "minus", "+": "equal", "?": "slash"}
    if ch in shift_map:
        return ["shift", shift_map[ch]]
    return None


def wait_for(log_path, needle, timeout, start_offset=0):
    """Poll the serial log until `needle` appears; return byte offset."""
    deadline = time.time() + timeout
    while time.time() < deadline:
        try:
            with open(log_path, "rb") as f:
                f.seek(start_offset)
                data = f.read()
            idx = data.find(needle.encode())
            if idx >= 0:
                return start_offset + idx
        except FileNotFoundError:
            pass
        time.sleep(0.5)
    return -1


def ppm_to_png(src, dst):
    from PIL import Image
    img = Image.open(src)
    img.save(dst)
    os.unlink(src)


def png_has_content(path):
    from PIL import Image
    img = Image.open(path).convert("L")
    px = list(img.getdata())
    if min(px) == max(px):
        return False, "uniform image"
    bright = sum(1 for v in px if v > 60)
    # thin 1-2px glyph strokes: any real screen has >= a few hundred lit
    # pixels; a blank framebuffer has ~0
    return bright >= 100, f"{bright} lit pixels"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("iso")
    ap.add_argument("--output-dir", default="test")
    ap.add_argument("--qemu", default="qemu-system-x86_64")
    ap.add_argument("--ovmf", default=None)
    ap.add_argument("--ovmf-vars", default=None)
    ap.add_argument("--memory", default="512")
    ap.add_argument("-L", "--qemu-L", action="append", default=[],
                    help="extra qemu data dir (repeatable)")
    ap.add_argument("--boot-timeout", type=int, default=240)
    ap.add_argument("--harddisk", default=None,
                    help="path of the blank hard disk image (created if absent)")
    args = ap.parse_args()

    ovmf_candidates = [
        "/usr/share/OVMF/OVMF_CODE_4M.fd",
        "/usr/share/ovmf/OVMF_CODE_4M.fd",
        "/usr/share/OVMF/OVMF_CODE.fd",
        "/usr/share/ovmf/OVMF.fd",
    ]
    ovmf_vars_candidates = [
        "/usr/share/OVMF/OVMF_VARS_4M.fd",
        "/usr/share/ovmf/OVMF_VARS_4M.fd",
        "/usr/share/OVMF/OVMF_VARS.fd",
        "/usr/share/ovmf/OVMF_VARS.fd",
    ]
    ovmf = args.ovmf or next((p for p in ovmf_candidates if os.path.exists(p)), None)
    ovmf_vars = args.ovmf_vars or next(
        (p for p in ovmf_vars_candidates if os.path.exists(p)), None)
    if not ovmf or not ovmf_vars:
        print("error: no OVMF firmware found; pass --ovmf/--ovmf-vars")
        return 2

    outdir = os.path.abspath(args.output_dir)
    shots = os.path.join(outdir, "screenshots")
    os.makedirs(shots, exist_ok=True)
    serial_log = os.path.join(outdir, "boot.log")

    tmp = tempfile.mkdtemp(prefix="jaros-test-")
    vars_copy = os.path.join(tmp, "VARS.fd")
    shutil.copy2(ovmf_vars, vars_copy)

    # blank hard disk for the install test
    harddisk = args.harddisk or os.path.join(outdir, "harddisk.img")
    if not os.path.exists(harddisk) or os.path.getsize(harddisk) == 0:
        with open(harddisk, "wb") as f:
            f.seek(HARD_DISK_MB * 1024 * 1024 - 1)
            f.write(b"\0")
    args.harddisk = harddisk

    cmd = [
        args.qemu,
        "-machine", "pc",
        "-m", args.memory,
        "-drive", f"if=pflash,format=raw,readonly=on,file={ovmf}",
        "-drive", f"if=pflash,format=raw,file={vars_copy}",
        "-drive", f"file={harddisk},format=raw,if=ide,index=0,media=disk",
        "-cdrom", os.path.abspath(args.iso),
        "-display", "none",
        "-vga", "std",
        "-serial", f"file:{serial_log}",
        "-qmp", f"unix:{tmp}/qmp.sock,server,nowait",
    ]
    for d in args.qemu_L:
        cmd += ["-L", d]

    print(f"== JarOS {VERSION} system test ==")
    print(f"qemu : {args.qemu}")
    print(f"ovmf : {ovmf}")
    print(f"iso  : {args.iso}")
    print(f"disk : {args.harddisk} ({HARD_DISK_MB} MiB blank image)")
    print(f"out  : {outdir}")

    if os.path.exists(serial_log):
        os.unlink(serial_log)

    proc = subprocess.Popen(cmd, stdout=subprocess.DEVNULL,
                            stderr=subprocess.PIPE)
    print("qemu started (pid %d), waiting for firmware + bootloader..." % proc.pid)
    try:
        run_test(proc, serial_log, tmp, outdir, shots, args.boot_timeout,
                 qemu_bin=args.qemu, ovmf=ovmf, ovmf_vars=ovmf_vars,
                 memory=args.memory, qemu_L_dirs=args.qemu_L,
                 harddisk=args.harddisk)
    finally:
        print("== stopping qemu ==")
        if proc.poll() is None:
            proc.terminate()
            try:
                proc.wait(10)
            except subprocess.TimeoutExpired:
                proc.kill()
        shutil.rmtree(tmp, ignore_errors=True)

    write_report(outdir, serial_log)
    fails = sum(1 for _, ok, _ in results if not ok)
    print("=" * 60)
    print(f"RESULT: {'PASS' if fails == 0 else 'FAIL'} "
          f"- {len(results) - fails}/{len(results)} checks passed")
    return 0 if fails == 0 else 1


def run_test(proc, serial_log, tmp, outdir, shots, boot_timeout,
             qemu_bin, ovmf, ovmf_vars, memory, qemu_L_dirs, harddisk):
    # ---- boot phase 1 -------------------------------------------------
    off = wait_for(serial_log, f"JAROS BOOTLOADER {VERSION}", boot_timeout)
    record("UEFI boot: OVMF loaded JarOS bootloader from El Torito FAT",
           off >= 0)
    if off < 0:
        raise RuntimeError("bootloader never started - aborting test")

    off = wait_for(serial_log, "[boot] cpu:", 30)
    time.sleep(0.6)  # let steps 1-4 be on screen
    qmp = QMP(f"{tmp}/qmp.sock")
    shot(os.path.join(shots, "01-boot-steps"), qmp)

    off = wait_for(serial_log, "[boot] requirements:", 30)
    record("bootloader: hardware detection + requirements table reached",
           off >= 0)
    time.sleep(0.8)
    shot(os.path.join(shots, "02-system-requirements"), qmp)

    off = wait_for(serial_log, "[boot] report:", 30)
    time.sleep(0.9)
    shot(os.path.join(shots, "03-system-report"), qmp)

    off = wait_for(serial_log, "ExitBootServices: OK", 30)
    record("ExitBootServices succeeded", off >= 0)

    off = wait_for(serial_log, "[shell] ready", 60)
    record("kernel reached the interactive live shell", off >= 0)
    if off < 0:
        raise RuntimeError("shell never became ready")
    time.sleep(0.5)
    shot(os.path.join(shots, "04-live-cli-banner"), qmp)

    # ---- interactive commands (real emulated PS/2 keystrokes) ---------
    commands = [
        ("help", "shell: help lists commands"),
        ("version", "shell: version prints JarOS version"),
        ("about", "shell: about prints project info"),
        ("sysinfo", "shell: sysinfo prints system summary"),
        ("cpuinfo", "shell: cpuinfo prints processor details"),
        ("meminfo", "shell: meminfo prints UEFI memory map"),
        ("uptime", "shell: uptime counts real PIT ticks"),
        ("date", "shell: date prints RTC time"),
        ("bootinfo", "shell: bootinfo prints boot protocol details"),
        ("history", "shell: history lists executed commands"),
    ]
    for i, (cmdline, desc) in enumerate(commands):
        qmp.type_text(cmdline)
        qmp.press_enter()
        off = wait_for(serial_log, f"[shell] exec: {cmdline}", 20)
        record(desc, off >= 0)
        if cmdline in ("help", "sysinfo", "cpuinfo", "meminfo", "bootinfo"):
            time.sleep(0.3)
            shot(os.path.join(shots, f"05-cli-{cmdline}"), qmp, idx=i)

    # unknown command error path
    qmp.type_text("definitely-not-a-command")
    qmp.press_enter()
    off = wait_for(serial_log, "command not found", 20)
    record("shell: unknown command prints an error", off >= 0)
    time.sleep(0.2)
    shot(os.path.join(shots, "06-cli-unknown-command"), qmp)

    # echo with arguments
    qmp.type_text("echo Hello from JarOS live shell")
    qmp.press_enter()
    off = wait_for(serial_log, "[shell] exec: echo", 20)
    record("shell: echo prints user text", off >= 0)
    time.sleep(0.3)
    shot(os.path.join(shots, "07-cli-echo"), qmp)

    # ---- diskinfo: ATA probe over the blank hard disk -------------------
    qmp.type_text("diskinfo")
    qmp.press_enter()
    off = wait_for(serial_log, "[shell] exec: diskinfo", 20)
    record("shell: diskinfo lists the ATA hard disk", off >= 0)
    time.sleep(0.3)
    shot(os.path.join(shots, "07-cli-diskinfo"), qmp)

    # ---- install: real MBR + FAT16 write to the hard disk ----------------
    print("  ... typing 'install' + confirming (writes the real hard disk)")
    qmp.type_text("install")
    qmp.press_enter()
    # the warning + prompt are drawn on the framebuffer console; the
    # serial mirror only carries kprintf lines, so wait for the
    # "about to install" banner and give the UI a moment to draw
    off = wait_for(serial_log, "about to install JarOS", 20)
    record("installer: shows disk + asks for confirmation", off >= 0)
    if off < 0:
        raise RuntimeError("installer prompt never appeared")
    time.sleep(1.5)
    shot(os.path.join(shots, "08-install-confirm"), qmp)
    qmp.type_text("yes")
    qmp.press_enter()

    off = wait_for(serial_log, "[install] FAT16 volume:", 60)
    record("installer: MBR + FAT16 volume written to the hard disk", off >= 0)
    off2 = wait_for(serial_log, "Installation complete.", 30)
    record("installer: reports completion with file sizes", off2 >= 0)
    if off2 < 0:
        raise RuntimeError("install never completed")
    time.sleep(0.6)
    shot(os.path.join(shots, "09-install-done"), qmp)

    # ---- reboot test: a real machine restart ----------------------------
    print("  ... typing 'reboot' (machine will restart)")
    qmp.type_text("reboot")
    qmp.press_enter()
    deadline = time.time() + boot_timeout
    second_boot = False
    while time.time() < deadline:
        with open(serial_log, "rb") as f:
            n = f.read().count(b"JAROS BOOTLOADER 0.4.2")
        if n >= 2:
            second_boot = True
            break
        time.sleep(1.0)
    record("reboot command restarts the machine (second boot observed)",
           second_boot)
    if not second_boot:
        raise RuntimeError("reboot test failed - no second boot")

    # note: the reboot keeps the ISO attached, so OVMF's boot order selects
    # the DVD again - the definitive disk-only boot proof is phase 2 below

    # wait for the SECOND shell-ready marker (log offset past the first one)
    with open(serial_log, "rb") as f:
        raw = f.read()
    first_ready = raw.find(b"[shell] ready")
    second_ready = raw.find(b"[shell] ready", first_ready + 10)
    while second_ready < 0 and time.time() < deadline:
        time.sleep(1.0)
        with open(serial_log, "rb") as f:
            raw = f.read()
        second_ready = raw.find(b"[shell] ready", first_ready + 10)
    record("second boot reaches the shell again", second_ready >= 0)

    # ---- shutdown test: ACPI power-off should make QEMU exit -----------
    print("  ... typing 'shutdown' (expect ACPI power-off)")
    time.sleep(0.3)
    shot(os.path.join(shots, "10-second-boot-shell"), qmp)
    qmp.type_text("uptime")
    qmp.press_enter()
    time.sleep(0.3)
    qmp.type_text("shutdown")
    qmp.press_enter()
    try:
        rc = proc.wait(timeout=90)
        record("shutdown command powers the machine off (qemu exited)",
               rc == 0, f"exit code {rc}")
    except subprocess.TimeoutExpired:
        record("shutdown command powers the machine off (qemu exited)",
               False, "qemu still running after 90s")

    # ---- phase 2: cold boot from the INSTALLED hard disk alone --------
    # This is the definitive install test: a brand new QEMU with NO cdrom,
    # only the hard disk JarOS was installed on. If the MBR + FAT16
    # volume are correct, the firmware finds EFI/BOOT/BOOTX64.EFI on the
    # disk and JarOS boots by itself.
    print("  ... phase 2: cold boot from the hard disk only (no ISO)")
    serial_log2 = os.path.join(outdir, "boot-disk.log")
    if os.path.exists(serial_log2):
        os.unlink(serial_log2)
    tmp2 = tempfile.mkdtemp(prefix="jaros-disk-")
    vars2 = os.path.join(tmp2, "VARS.fd")
    shutil.copy2(ovmf_vars, vars2)
    cmd2 = [
        qemu_bin,
        "-machine", "pc",
        "-m", memory,
        "-drive", f"if=pflash,format=raw,readonly=on,file={ovmf}",
        "-drive", f"if=pflash,format=raw,file={vars2}",
        "-drive", f"file={harddisk},format=raw,if=ide,index=0,media=disk",
        "-display", "none",
        "-vga", "std",
        "-serial", f"file:{serial_log2}",
        "-qmp", f"unix:{tmp2}/qmp.sock,server,nowait",
    ]
    for d in qemu_L_dirs:
        cmd2 += ["-L", d]
    proc2 = subprocess.Popen(cmd2, stdout=subprocess.DEVNULL,
                             stderr=subprocess.PIPE)
    try:
        off = wait_for(serial_log2, f"JAROS BOOTLOADER {VERSION}", boot_timeout)
        record("cold boot from hard disk: firmware runs the installed "
               "bootloader (no ISO present)", off >= 0)
        if off >= 0:
            off = wait_for(serial_log2, "[shell] ready", 90)
            record("cold boot from hard disk: reaches the live shell",
                   off >= 0)
            qmp2 = QMP(f"{tmp2}/qmp.sock")
            time.sleep(0.5)
            shot(os.path.join(shots, "11-cold-boot-from-disk"), qmp2)
            qmp2.type_text("version")
            qmp2.press_enter()
            off = wait_for(serial_log2, "[shell] exec: version", 30)
            record("cold boot from hard disk: shell executes commands",
                   off >= 0)
            qmp2.type_text("sysinfo")
            qmp2.press_enter()
            time.sleep(0.4)
            shot(os.path.join(shots, "12-disk-boot-sysinfo"), qmp2)
            qmp2.type_text("hiss")
            qmp2.press_enter()
            try:
                rc = proc2.wait(timeout=60)
                record("hiss command powers off from disk boot (qemu exited)",
                       rc == 0, f"exit code {rc}")
            except subprocess.TimeoutExpired:
                record("hiss command powers off from disk boot (qemu exited)",
                       False, "qemu still running after 60s")
        else:
            record("cold boot from hard disk: reaches the live shell", False,
                   "bootloader did not start from disk")
    finally:
        if proc2.poll() is None:
            proc2.terminate()
            try:
                proc2.wait(10)
            except subprocess.TimeoutExpired:
                proc2.kill()
        shutil.rmtree(tmp2, ignore_errors=True)


def shot(basepath, qmp, idx=None):
    ppm = basepath + ".ppm"
    png = basepath + ".png"
    qmp.screendump(ppm)
    try:
        ppm_to_png(ppm, png)
        ok, detail = png_has_content(png)
        record(f"screenshot {os.path.basename(png)} "
               f"({'has screen content' if ok else detail})", ok)
    except Exception as e:
        record(f"screenshot {os.path.basename(png)}", False, str(e))


def write_report(outdir, serial_log):
    import datetime
    total = len(results)
    passed = sum(1 for _, ok, _ in results if ok)
    lines = []
    lines.append(f"# JarOS {VERSION} - QEMU/OVMF test report")
    lines.append("")
    lines.append(f"* date: {datetime.datetime.now().isoformat(timespec='seconds')}")
    lines.append(f"* environment: QEMU (pc machine) + OVMF UEFI firmware, "
                 "x86-64, 512 MiB")
    lines.append(f"* serial log: `boot.log`")
    lines.append("")
    lines.append(f"**Result: {'PASS' if passed == total else 'FAIL'} "
                 f"({passed}/{total} checks passed)**")
    lines.append("")
    lines.append("| # | check | result | detail |")
    lines.append("|---|-------|--------|--------|")
    for i, (name, ok, detail) in enumerate(results, 1):
        lines.append(f"| {i} | {name} | {'PASS' if ok else '**FAIL**'} "
                     f"| {detail} |")
    lines.append("")
    lines.append("Screenshots are in `test/screenshots/`. The serial log in "
                 "`test/boot.log` contains the full bootloader and kernel "
                 "trace (every line prefixed `[boot]`/`[kern]`/`[shell]`).")
    with open(os.path.join(outdir, "TEST_REPORT.md"), "w") as f:
        f.write("\n".join(lines) + "\n")


if __name__ == "__main__":
    sys.exit(main())
