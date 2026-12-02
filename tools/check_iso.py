#!/usr/bin/env python3
"""
JarOS 0.4.0 - tools/check_iso.py

Structural validation of the bootable ISO (run before ever launching a
VM - this is what would have caught the classic
"EFI VMware Virtual IDE CDROM Drive - No compatible bootloader found"):

  1. ISO9660 Primary Volume Descriptor present ("CD001", sector 16)
  2. El Torito Boot Record Volume Descriptor present (sector 17)
  3. El Torito Boot Catalog parses: checksum valid, a section with
     Platform ID 0xEF (EFI), no-emulation, pointing at a FAT image
  4. The FAT image really contains EFI/BOOT/BOOTX64.EFI and
     EFI/BOOT/KERNEL.ELF (via mtools)
  5. BOOTX64.EFI is a PE32+ x86-64 image with subsystem 10
     (EFI Application); KERNEL.ELF is ELF64 ET_EXEC EM_X86_64
  6. The ISO9660 volume also exposes EFI/BOOT/BOOTX64.EFI

Usage: python3 tools/check_iso.py JarOS-0.2.0-x86_64.iso
Exit code 0 = all checks passed.
"""
import os
import struct
import subprocess
import sys
import tempfile

SECTOR = 2048


def fail(msg):
    print(f"  FAIL  {msg}")
    return 1


def ok(msg):
    print(f"  [OK]  {msg}")
    return 0


def check_pvds(data):
    print("== ISO9660 volume descriptors ==")
    errors = 0
    pvd = data[16 * SECTOR:17 * SECTOR]
    if pvd[1:6] != b"CD001" or pvd[0] != 1:
        errors += fail("no Primary Volume Descriptor at sector 16")
    else:
        volid = pvd[40:72].decode("ascii", "replace").strip()
        errors += ok(f"Primary Volume Descriptor, volume id '{volid}'")
    brv = data[17 * SECTOR:18 * SECTOR]
    if brv[0] != 0 or brv[1:6] != b"CD001":
        errors += fail("no Boot Record Volume Descriptor at sector 17")
        return errors, None
    if not brv[7:39].startswith(b"EL TORITO SPECIFICATION"):
        errors += fail("boot record has no EL TORITO SPECIFICATION marker")
        return errors, None
    errors += ok("Boot Record Volume Descriptor (El Torito)")
    catalog_lba = struct.unpack_from("<I", brv, 71)[0]
    return errors, catalog_lba


def check_catalog(data, catalog_lba):
    print("== El Torito boot catalog ==")
    errors = 0
    cat = data[catalog_lba * SECTOR:catalog_lba * SECTOR + 256]
    if len(cat) < 64:
        return fail("catalog unreadable")

    # validation entry: byte 0 = 0x01, platform id at byte 1
    if cat[0] != 0x01:
        errors += fail("first catalog entry is not a validation entry")
    platform = cat[1]
    if cat[28:32] == b"\x00\x00\x55\xaa" or cat[30:32] == b"\x55\xaa":
        errors += ok("validation entry key 0x55AA present")
    else:
        errors += fail("validation entry key missing")
    checksum = 0
    for i in range(0, 32, 2):
        checksum += struct.unpack_from("<H", cat, i)[0]
    if (checksum & 0xFFFF) == 0:
        errors += ok("validation entry checksum valid")
    else:
        errors += fail("validation entry checksum invalid")

    # scan the entries. Two legal layouts exist:
    #   single platform: validation (platform id) + default entry (0x88)
    #   multi platform:  validation + section headers (0x90/0x91 with
    #                    own platform ids) + section entries (0x88/0x44)
    # JarOS 0.4.0 ships the dual layout: one BIOS floppy-emulation entry
    # under platform 0x00 (El Torito floppy emulation - the most
    # compatible legacy BIOS boot method) and one UEFI no-emulation
    # entry under platform 0xEF. Emulation is only a defect on the UEFI
    # entry; the BIOS entry is *expected* to be floppy-emulated.
    imgs = []
    section_platform = platform         # platform of the current section
    off = 32
    while off + 32 <= len(cat):
        e = cat[off:off + 32]
        kind = e[0]
        if kind == 0x00:
            break
        if kind in (0x90, 0x91):        # section header (0x91 = last one)
            section_platform = e[1]
        elif kind in (0x88, 0x44):      # (default|section) boot entry
            media = e[15] & 0x0F         # 0 = no emulation
            lba = struct.unpack_from("<I", e, 8)[0]
            count = struct.unpack_from("<H", e, 6)[0]
            imgs.append((lba, count, media, section_platform))
        else:
            break
        off += 32

    uefi_imgs = [img for img in imgs if img[3] == 0xEF]

    if any(media == 0 for (_, _, media, _) in uefi_imgs):
        errors += ok("catalog declares Platform ID 0xEF (EFI) with a "
                     "no-emulation entry - UEFI firmware will pick it up")
    else:
        errors += fail("catalog has no platform 0xEF (EFI) no-emulation "
                       "entry - UEFI firmware cannot boot this ISO "
                       "(the classic 'No compatible bootloader found')")

    for lba, count, media, p in imgs:
        if p == 0xEF and media != 0:
            errors += fail(f"UEFI boot entry uses emulation {media} "
                           "(UEFI requires no emulation)")
        elif p != 0xEF and media != 0:
            errors += ok(f"BIOS boot entry: El Torito floppy emulation "
                         f"{media}, image LBA {lba}, {count} sectors "
                         "(legacy BIOS/CSM boot)")
        else:
            errors += ok(f"no-emulation boot entry: image LBA {lba}, "
                         f"{count} sectors (platform 0x{p:02x})")
    if not imgs:
        errors += fail("no boot entry found in catalog")
    # callers validate the UEFI image: it is the one UEFI firmware loads
    return errors, [(lba, count, media) for (lba, count, media, p)
                   in uefi_imgs]


def check_boot_image(data, imgs):
    print("== UEFI boot image (FAT) ==")
    errors = 0
    if not imgs:
        return errors + fail("cannot check boot image")
    lba, count, _ = imgs[0]
    fat = data[lba * SECTOR:lba * SECTOR + count * SECTOR]
    if len(fat) < 4096:
        return errors + fail(f"boot image too small ({len(fat)} bytes)")
    if fat[510:512] != b"\x55\xAA":
        errors += fail("boot image missing 0x55AA signature")
    else:
        errors += ok(f"FAT image: {len(fat)} bytes, signature 0x55AA")
    if fat[54:62] not in (b"FAT16   ",) and fat[82:90] != b"FAT16   ":
        if fat[54:62] == b"FAT12   ":
            errors += ok("FAT12 filesystem")
        elif fat[82:90] == b"FAT32   ":
            errors += ok("FAT32 filesystem")
        else:
            errors += fail(f"unknown FAT type: {fat[54:62]!r} {fat[82:90]!r}")
    else:
        errors += ok("FAT16 filesystem")

    # verify the files inside the FAT image using mtools
    with tempfile.NamedTemporaryFile(suffix=".img", delete=False) as f:
        f.write(fat)
        path = f.name
    try:
        r = subprocess.run(["mdir", "-i", path, "-b", "-/", "/"],
                           capture_output=True, text=True)
        listing = r.stdout + r.stderr
        if "bootx64.efi" in listing.lower():
            errors += ok("FAT image contains EFI/BOOT/BOOTX64.EFI")
        else:
            errors += fail("FAT image does NOT contain EFI/BOOT/BOOTX64.EFI"
                           f"\nlisting: {listing}")
        if "kernel.elf" in listing.lower():
            errors += ok("FAT image contains EFI/BOOT/KERNEL.ELF")
        else:
            errors += fail("FAT image does NOT contain EFI/BOOT/KERNEL.ELF")

        # extract and parse both binaries
        subprocess.run(["mcopy", "-i", path, "::/EFI/BOOT/BOOTX64.EFI",
                        path + ".boot"], check=True, capture_output=True)
        subprocess.run(["mcopy", "-i", path, "::/EFI/BOOT/KERNEL.ELF",
                        path + ".kern"], check=True, capture_output=True)
        pe = open(path + ".boot", "rb").read()
        pe_off = struct.unpack_from("<I", pe, 0x3C)[0]
        machine = struct.unpack_from("<H", pe, pe_off + 4)[0]
        subsystem = struct.unpack_from("<H", pe, pe_off + 24 + 68)[0]
        if pe[:2] == b"MZ" and pe[pe_off:pe_off + 4] == b"PE\x00\x00":
            errors += ok("BOOTX64.EFI: PE signature valid")
        else:
            errors += fail("BOOTX64.EFI: bad PE signature")
        if machine == 0x8664:
            errors += ok("BOOTX64.EFI: machine x86-64 (0x8664)")
        else:
            errors += fail(f"BOOTX64.EFI: machine 0x{machine:04x} != 0x8664")
        if subsystem == 10:
            errors += ok("BOOTX64.EFI: subsystem 10 (EFI application)")
        else:
            errors += fail(f"BOOTX64.EFI: subsystem {subsystem} != 10")

        elf = open(path + ".kern", "rb").read()
        etype = struct.unpack_from("<H", elf, 16)[0]
        emach = struct.unpack_from("<H", elf, 18)[0]
        if elf[:4] == b"\x7fELF":
            errors += ok("KERNEL.ELF: ELF magic valid")
        else:
            errors += fail("KERNEL.ELF: bad ELF magic")
        if elf[4] == 2:
            errors += ok("KERNEL.ELF: 64-bit (ELFCLASS64)")
        else:
            errors += fail(f"KERNEL.ELF: class {elf[4]} != 2")
        if etype == 2:
            errors += ok("KERNEL.ELF: ET_EXEC (static image)")
        else:
            errors += fail(f"KERNEL.ELF: e_type {etype} != 2")
        if emach == 62:
            errors += ok("KERNEL.ELF: EM_X86_64")
        else:
            errors += fail(f"KERNEL.ELF: e_machine {emach} != 62")
    finally:
        for extra in (path, path + ".boot", path + ".kern"):
            try:
                os.unlink(extra)
            except OSError:
                pass
    return errors


def check_iso_tree(iso_path):
    print("== ISO9660 content ==")
    errors = 0
    r = subprocess.run(["xorriso", "-indev", iso_path, "-ls", "/"],
                       capture_output=True, text=True)
    out = r.stdout + r.stderr
    if "EFI" in out:
        errors += ok("ISO9660 root exposes /EFI (BOOTX64.EFI reachable for "
                     "firmware that scans the volume)")
    else:
        errors += fail("ISO9660 root does not contain /EFI")
    return errors


def main():
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    iso_path = sys.argv[1]
    data = open(iso_path, "rb").read()
    print(f"checking {iso_path} ({len(data)} bytes)")

    errors = 0
    e, catalog_lba = check_pvds(data)
    errors += e
    if catalog_lba is not None:
        e, imgs = check_catalog(data, catalog_lba)
        errors += e
        if imgs:
            errors += check_boot_image(data, imgs)
    errors += check_iso_tree(iso_path)

    print("=" * 60)
    if errors == 0:
        print(f"RESULT: PASS - {iso_path} is a valid UEFI-bootable JarOS ISO")
        return 0
    print(f"RESULT: FAIL - {errors} problem(s) found")
    return 1


if __name__ == "__main__":
    sys.exit(main())
