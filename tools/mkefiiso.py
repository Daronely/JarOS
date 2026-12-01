#!/usr/bin/env python3
"""
JarOS 0.3.0 - tools/mkefiiso.py

Builds the bootable UEFI ISO. This is the part most home-rolled OS
projects get wrong (symptom: VMware prints
"EFI VMware Virtual IDE CDROM Drive - No compatible bootloader found").

What UEFI CD boot actually requires (and what this tool produces):

  1. A FAT12/16/32 filesystem image containing EFI/BOOT/BOOTX64.EFI
     (the bootloader) and EFI/BOOT/KERNEL.ELF (the JarOS kernel).
  2. An El Torito Boot Catalog entry with Platform ID 0xEF (EFI) that
     points at that FAT image, marked "no emulation".
  3. The same EFI/BOOT/BOOTX64.EFI also exposed as a regular file inside
     the ISO9660 volume, for firmware that enumerates the ISO filesystem
     directly.

The FAT image is referenced twice (El Torito boot image + plain file);
that is exactly how Debian/Fedora UEFI ISOs are laid out.

Usage:
  python3 tools/mkefiiso.py --output JarOS-0.3.0-x86_64.iso \\
      --bootloader build/boot/BOOTX64.EFI --kernel build/kernel/kernel.elf

Requires: mkfs.vfat (dosfstools), mtools (mcopy), xorriso.
"""
import argparse
import os
import shutil
import struct
import subprocess
import sys
import tempfile

FAT_SIZE_MB = 4
VOLID = "JAROS_LIVE_030"


def need_tool(name, hint):
    if shutil.which(name) is None:
        raise SystemExit(f"error: '{name}' not found in PATH ({hint})")


def check_pe(path):
    """The bootloader must be a PE32+ x86-64 EFI application."""
    data = open(path, "rb").read(4096)
    if len(data) < 0x100 or data[:2] != b"MZ":
        raise SystemExit(f"error: {path} is not a PE image (missing MZ)")
    pe_off = struct.unpack_from("<I", data, 0x3C)[0]
    if data[pe_off:pe_off + 4] != b"PE\x00\x00":
        raise SystemExit(f"error: {path}: bad PE signature")
    machine = struct.unpack_from("<H", data, pe_off + 4)[0]
    opt_off = pe_off + 24
    magic = struct.unpack_from("<H", data, opt_off)[0]
    subsystem = struct.unpack_from("<H", data, opt_off + 68)[0]
    if machine != 0x8664:
        raise SystemExit(f"error: {path}: PE machine 0x{machine:x} is not x86-64")
    if magic != 0x20B:
        raise SystemExit(f"error: {path}: not a PE32+ optional header")
    if subsystem != 10:
        raise SystemExit(f"error: {path}: subsystem {subsystem} is not "
                         "10 (EFI application)")


def check_elf(path):
    data = open(path, "rb").read(64)
    if data[:4] != b"\x7fELF":
        raise SystemExit(f"error: {path}: missing ELF magic")
    if data[4] != 2:
        raise SystemExit(f"error: {path}: not ELF64 (class={data[4]})")
    if data[5] != 1:
        raise SystemExit(f"error: {path}: not little-endian")
    etype = struct.unpack_from("<H", data, 16)[0]
    machine = struct.unpack_from("<H", data, 18)[0]
    if etype != 2:
        raise SystemExit(f"error: {path}: e_type {etype} is not ET_EXEC")
    if machine != 62:
        raise SystemExit(f"error: {path}: e_machine {machine} is not EM_X86_64")


def run(cmd, **kw):
    r = subprocess.run(cmd, capture_output=True, text=True, **kw)
    if r.returncode != 0:
        sys.stderr.write(r.stdout)
        sys.stderr.write(r.stderr)
        raise SystemExit(f"error: command failed: {' '.join(cmd)}")
    return r.stdout


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--output", required=True)
    ap.add_argument("--bootloader", required=True)
    ap.add_argument("--kernel", required=True)
    ap.add_argument("--fat-size-mb", type=int, default=FAT_SIZE_MB)
    args = ap.parse_args()

    need_tool("mkfs.vfat", "apt install dosfstools")
    need_tool("mcopy", "apt install mtools")
    need_tool("md5sum", "coreutils")
    need_tool("xorriso", "apt install xorriso")

    check_pe(args.bootloader)
    check_elf(args.kernel)
    print(f"[iso] bootloader: {args.bootloader} "
          f"({os.path.getsize(args.bootloader)} bytes, PE32+ EFI app)")
    print(f"[iso] kernel:     {args.kernel} "
          f"({os.path.getsize(args.kernel)} bytes, ELF64 ET_EXEC)")

    tmp = tempfile.mkdtemp(prefix="jaros-iso-")
    fat = os.path.join(tmp, "efi.img")
    tree = os.path.join(tmp, "tree")

    # 1 - FAT filesystem image (the El Torito UEFI boot image)
    # note: mkfs.vfat -C sizes the file in 1024-byte blocks
    run(["mkfs.vfat", "-C", "-F", "16", "-s", "1", "-n", "JAROSBOOT", fat,
         str(args.fat_size_mb * 1024)])
    run(["mmd", "-i", fat, "::/EFI", "::/EFI/BOOT"])
    run(["mcopy", "-i", fat, args.bootloader, "::/EFI/BOOT/BOOTX64.EFI"])
    run(["mcopy", "-i", fat, args.kernel, "::/EFI/BOOT/KERNEL.ELF"])
    print(f"[iso] FAT image:  {args.fat_size_mb} MiB with EFI/BOOT/BOOTX64.EFI "
          "and EFI/BOOT/KERNEL.ELF")

    # 2 - ISO9660 tree: same files visible for firmware that scans the ISO
    os.makedirs(os.path.join(tree, "EFI", "BOOT"), exist_ok=True)
    os.makedirs(os.path.join(tree, "jaros"), exist_ok=True)
    shutil.copy2(args.bootloader, os.path.join(tree, "EFI", "BOOT",
                                               "BOOTX64.EFI"))
    shutil.copy2(args.kernel, os.path.join(tree, "EFI", "BOOT", "KERNEL.ELF"))
    shutil.copy2(fat, os.path.join(tree, "jaros", "efi.img"))
    with open(os.path.join(tree, "jaros", "VERSION.txt"), "w") as f:
        f.write("JarOS 0.3.0 'Live Ember' - live x86_64 UEFI environment + installer\n")

    # 3 - El Torito: UEFI platform id 0xEF entry, no emulation, plus the
    #     plain files on the ISO9660 volume
    iso = os.path.abspath(args.output)
    run(["xorriso", "-as", "mkisofs",
         "-quiet",
         "-volid", VOLID,
         "-iso-level", "3",
         "-R", "-J", "-joliet-long",
         "-e", "jaros/efi.img",
         "-no-emul-boot",
         "-o", iso,
         tree])
    size = os.path.getsize(iso)
    print(f"[iso] wrote {iso} ({size} bytes)")
    print("[iso] layout: El Torito UEFI (0xEF) -> jaros/efi.img (FAT16), "
          "EFI/BOOT/BOOTX64.EFI on ISO9660")


if __name__ == "__main__":
    main()
