/*
 * JarOS 0.4.0 - MBR + FAT16 volume builder (the disk side of `install`).
 *
 * `install` asks this module to turn a raw hard disk into a JarOS boot
 * volume:
 *
 *   sector 0        MBR: partition table with one active FAT16 entry
 *   sector 1..      partition (FAT16, LBA CHS-free geometry)
 *                   + reserved area with boot sector
 *                   + FATs + root directory + data clusters containing
 *                     EFI/BOOT/BOOTX64.EFI and EFI/BOOT/KERNEL.ELF
 *
 * The FAT writer is minimal but standard: a real FAT16 volume that
 * Windows/Linux/mtools can also mount, with 8.3 uppercase names.
 */
#ifndef JAROS_MKBOOT_H
#define JAROS_MKBOOT_H

#include <stdint.h>

struct ata_disk;

/* files to place in the FAT volume (all 8.3 uppercase names) */
struct boot_file {
    const char *fat_path[3];   /* directory chain, e.g. "EFI","BOOT",...*/
    int         depth;        /* number of path components (0..3)     */
    const char *name;         /* 8.3 file name                        */
    const uint8_t *data;
    uint64_t   size;
};

/* The reserved-area layout every JarOS boot volume shares (the ISO's
 * efi.img, the El Torito floppy image and every installed disk):
 * sector 0 = boot sector, sectors 1..20 = STAGE2.BIN (the BIOS loader).
 * The BIOS MBR code and stage 2 both rely on this exact layout. */
#define MKBOOT_RESERVED_SECTORS 21

/* Fill an MBR at mbr (512 bytes) with one active FAT16 partition.
 * boot_code = 446 bytes of BIOS boot code (MBRCODE.BIN payload) or NULL
 * for a data-only MBR (UEFI-only install). */
void mkboot_mbr(uint8_t *mbr, uint64_t part_start_lba,
                uint64_t part_sectors, uint32_t disk_sectors,
                const uint8_t *boot_code);

/* Compute FAT16 layout parameters for a partition of part_sectors
 * (512-byte) sectors. Returns 0 on success. */
int mkboot_fat16_layout(uint64_t part_sectors,
                        uint32_t *reserved, uint32_t *fat_count,
                        uint32_t *fat_sectors, uint32_t *root_entries,
                        uint32_t *cluster_sect, uint32_t *total_clusters,
                        uint64_t *data_start, uint32_t *data_sectors);

/* Build the FAT16 boot sector at the start of the partition. */
void mkboot_fat16_bootsec(uint8_t *bs, uint32_t part_sectors,
                          uint32_t reserved, uint32_t fat_count,
                          uint32_t fat_sectors, uint32_t root_entries,
                          uint32_t cluster_sect, uint32_t disk_sectors);

/* Write the whole FAT16 volume (boot sector, STAGE2.BIN into the
 * reserved sectors, FATs, root dir, files) to the disk starting at
 * part_start_lba. mbr_code = MBRCODE.BIN payload (446 bytes) or NULL.
 * Returns the number of files written, or a negative error. */
int mkboot_write_volume(struct ata_disk *d, uint64_t part_start_lba,
                        uint32_t part_sectors,
                        const struct boot_file *files, int file_count,
                        const uint8_t *mbr_code);

#endif /* JAROS_MKBOOT_H */
