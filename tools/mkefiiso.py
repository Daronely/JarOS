#!/usr/bin/env python3
"""
JarOS 0.4.1 - tools/mkefiiso.py

Builds the dual-mode bootable ISO: **UEFI first, BIOS (CSM) second**.
This is the part most home-rolled OS projects get wrong (symptom:
VMware prints "EFI VMware Virtual IDE CDROM Drive - No compatible
bootloader found" or the BIOS path drops to "no bootable device").

What the tool produces:

  1. jaros/efi.img - a 4 MiB FAT16 image with reserved sectors 1..20
     holding BIOS stage 2, containing:
       EFI/BOOT/BOOTX64.EFI  (UEFI bootloader)
       EFI/BOOT/KERNEL.ELF   (kernel)
       EFI/BOOT/STAGE2.BIN   (BIOS loader stage 2)
       EFI/BOOT/MBRCODE.BIN  (BIOS MBR boot code, 446 bytes)
  2. jaros/bios.img - a 2.88 MB FAT16 floppy image with the same layout
     whose boot sector runs BIOS stage 1 (the El Torito floppy
     emulation entry - the most compatible BIOS boot method)
  3. El Torito catalog with TWO entries:
       - Platform ID 0x00 (BIOS): floppy-emulated boot of jaros/bios.img
       - Platform ID 0xEF (UEFI): no-emulation boot of jaros/efi.img
     plus the plain files on the ISO9660 volume for firmware that
     enumerates the ISO filesystem directly
  4. A post-build MBR (stage 1d code + one active FAT16 partition
     pointing at jaros/efi.img) so a dd-ed USB stick boots on BIOS and
     UEFI alike (the isohybrid pattern, done by hand)

Volume layouts used everywhere (kernel mkboot.c, bootloader installer,
this script): reserved sectors = 21 (boot sector + 20 sectors of
STAGE2.BIN), FAT16, files in /EFI/BOOT.

Usage:
  python3 tools/mkefiiso.py --output JarOS-0.4.1-x86_64.iso \
      --bootloader build/boot/BOOTX64.EFI --kernel build/kernel/kernel.elf \
      --stage2 build/bios/stage2.bin --mbr build/bios/stage1d.bin

Requires: mkfs.vfat (dosfstools), mtools (mcopy), xorriso.
"""
import argparse
import os
import shutil
import struct
import subprocess
import sys
import tempfile

FAT_SIZE_MB = 4          # efi.img
BIOS_IMG_KB = 2880       # 2.88 MB floppy geometry for El Torito emulation
RESERVED_SECTORS = 21    # boot sector + 20 sectors of STAGE2.BIN
from project_version import VERSION

VOLID = "JAROS_LIVE_" + VERSION.replace(".", "")
OEM_EFI = b"JarOSBIV"    # scan marker for the efi.img placement in the ISO
OEM_BIOS = b"JarOSBFL"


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


def make_fat_image(path, size_kb, label):
    """FAT16 image with 21 reserved sectors; the reserved area (sectors
    1..20) later holds STAGE2.BIN so the BIOS loader can find it."""
    run(["mkfs.vfat", "-C", "-F", "16", "-s", "1", "-R",
         str(RESERVED_SECTORS), "-n", label, path, str(size_kb)])


def fill_fat_image(path, files):
    """mcopy the payload files into /EFI/BOOT and write STAGE2.BIN into
    the reserved sectors (LBA 1..)."""
    run(["mmd", "-i", path, "::/EFI", "::/EFI/BOOT"])
    for src, dst in files:
        run(["mcopy", "-i", path, src, "::/EFI/BOOT/" + dst])

    data = bytearray(open(path, "rb").read())
    stage2 = open(files[2][0], "rb").read()
    sectors = (len(stage2) + 511) // 512
    if sectors > RESERVED_SECTORS - 1:
        raise SystemExit(f"error: stage2 ({sectors} sectors) does not fit "
                         f"in the {RESERVED_SECTORS - 1} reserved sectors")
    off = 512
    data[off:off + len(stage2)] = stage2
    open(path, "wb").write(bytes(data))


def build_mbr(mbrcode_path, part_start, part_sectors):
    """446 bytes of stage1d boot code + one active FAT16 entry + sig."""
    mbr = bytearray(512)
    code = open(mbrcode_path, "rb").read()
    if len(code) > 446:
        raise SystemExit("error: MBR boot code exceeds 446 bytes")
    mbr[0:446] = code

    e = bytearray(mbr[446:462])
    e[0] = 0x80                       # active
    e[1] = 0xFE; e[2] = 0xFF; e[3] = 0xFF   # end CHS (LBA-only consumers)
    e[4] = 0x06                       # FAT16
    e[5] = 0xFE; e[6] = 0xFF; e[7] = 0xFF
    struct.pack_into("<I", e, 8, part_start)
    struct.pack_into("<I", e, 12, part_sectors)
    mbr[446:462] = bytes(e)
    mbr[510:512] = b"\x55\xAA"
    return bytes(mbr)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--output", required=True)
    ap.add_argument("--bootloader", required=True)
    ap.add_argument("--kernel", required=True)
    ap.add_argument("--stage2", required=True)
    ap.add_argument("--mbr", required=True)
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
    print(f"[iso] bios stage2:{args.stage2} "
          f"({os.path.getsize(args.stage2)} bytes)")
    print(f"[iso] bios mbr:   {args.mbr} "
          f"({os.path.getsize(args.mbr)} bytes)")

    tmp = tempfile.mkdtemp(prefix="jaros-iso-")
    efi_img = os.path.join(tmp, "efi.img")
    bios_img = os.path.join(tmp, "bios.img")
    tree = os.path.join(tmp, "tree")

    files = [
        (args.bootloader, "BOOTX64.EFI"),
        (args.kernel, "KERNEL.ELF"),
        (args.stage2, "STAGE2.BIN"),
        (args.mbr, "MBRCODE.BIN"),
    ]

    # 1 - efi.img: UEFI boot image (and the USB/installed-disk layout)
    make_fat_image(efi_img, FAT_SIZE_MB * 1024, "JAROSBOOT")
    fill_fat_image(efi_img, files)
    data = bytearray(open(efi_img, "rb").read())
    data[3:11] = OEM_EFI              # unique scan marker (keeps BPB valid)
    open(efi_img, "wb").write(bytes(data))
    print(f"[iso] efi.img:    {FAT_SIZE_MB} MiB FAT16, reserved="
          f"{RESERVED_SECTORS}, 4 payload files (UEFI + USB/BIOS layout)")

    # 2 - bios.img: 2.88 MB floppy image, El Torito floppy emulation
    make_fat_image(bios_img, BIOS_IMG_KB, "JAROSBFL")
    fill_fat_image(bios_img, files)
    data = bytearray(open(bios_img, "rb").read())
    s1f_path = os.path.join(os.path.dirname(args.stage2), "stage1f.bin")
    s1f = open(s1f_path, "rb").read()
    if len(s1f) > 448:
        raise SystemExit("error: stage1f boot code does not fit at offset 62")
    # keep the mkfs BPB (bytes 0..61, the BIOS jumps to 0x3E), patch the
    # OEM marker, and splice stage1f into the boot code area
    data[3:11] = OEM_BIOS
    data[62:62 + len(s1f)] = s1f
    data[510:512] = b"\x55\xAA"
    open(bios_img, "wb").write(bytes(data))
    print(f"[iso] bios.img:   {BIOS_IMG_KB} KiB FAT16 floppy, stage1 in the "
          "BPB boot area, stage2 in the reserved sectors")

    # 3 - ISO9660 tree: files visible for firmware that scans the volume
    os.makedirs(os.path.join(tree, "EFI", "BOOT"), exist_ok=True)
    os.makedirs(os.path.join(tree, "jaros"), exist_ok=True)
    shutil.copy2(args.bootloader,
                 os.path.join(tree, "EFI", "BOOT", "BOOTX64.EFI"))
    shutil.copy2(args.kernel,
                 os.path.join(tree, "EFI", "BOOT", "KERNEL.ELF"))
    shutil.copy2(efi_img, os.path.join(tree, "jaros", "efi.img"))
    shutil.copy2(bios_img, os.path.join(tree, "jaros", "bios.img"))
    with open(os.path.join(tree, "jaros", "VERSION.txt"), "w") as f:
        f.write(f"JarOS {VERSION} 'Live Ember' - live x86_64 environment, "
                "UEFI + BIOS boot, hard disk installer\n")

    # 4 - dual El Torito catalog: BIOS floppy emulation + UEFI no-emulation
    iso = os.path.abspath(args.output)
    run(["xorriso", "-as", "mkisofs",
         "-quiet",
         "-volid", VOLID,
         "-iso-level", "3",
         "-R", "-J", "-joliet-long",
         "-b", "jaros/bios.img",
         "-c", "jaros/boot.catalog",
         "-eltorito-alt-boot",
         "-e", "jaros/efi.img",
         "-no-emul-boot",
         "-o", iso,
         tree])

    # 5 - hand-written MBR so dd-ed USB sticks boot on BIOS too
    iso_data = bytearray(open(iso, "rb").read())
    marker = iso_data.find(OEM_EFI)
    if marker < 0:
        raise SystemExit("error: efi.img marker not found in the built ISO")
    efi_lba = marker // 512
    efi_sectors = os.path.getsize(efi_img) // 512
    mbr = build_mbr(args.mbr, efi_lba, efi_sectors)
    iso_data[0:512] = mbr
    open(iso, "wb").write(bytes(iso_data))
    print(f"[iso] MBR:        stage1d + active FAT16 partition at LBA "
          f"{efi_lba} (BIOS boot from dd-ed USB sticks)")

    size = os.path.getsize(iso)
    print(f"[iso] wrote {iso} ({size} bytes)")
    print("[iso] layout: El Torito BIOS (floppy emu) -> jaros/bios.img, "
          "El Torito UEFI (0xEF) -> jaros/efi.img, MBR -> jaros/efi.img")


if __name__ == "__main__":
    main()
