/*
 * JarOS 0.4.1 - ATA/ATAPI disk driver (PIO mode, primary + secondary
 * channels, up to 4 disks).
 *
 * Used by the `install` command to stamp a bootable hard disk. PIO is
 * chosen deliberately: it works on every emulator and physical board
 * (QEMU IDE, VMware SATA in IDE-compat mode, real PATA/SATA controllers
 * with legacy IO ports) with no DMA setup, no PRDT tables and no IRQ
 * choreography - the simplicity is worth the speed for an installer.
 *
 * Detection enumerates the two legacy channels and identifies ATA (hard
 * disk) vs ATAPI (optical) devices by signature; only ATA disks are
 * exposed as write targets.
 */
#ifndef JAROS_ATA_H
#define JAROS_ATA_H

#include <stdint.h>

#define ATA_MAX_DISKS 4

struct ata_disk {
    int      present;      /* 0 = slot unused                       */
    int      atapi;        /* 1 = optical device (never a target)    */
    int      primary;      /* 1 = primary channel                   */
    int      master;       /* 1 = master, 0 = slave                 */
    uint16_t io_base;      /* command block base (0x1F0 / 0x170)    */
    uint16_t ctrl_base;    /* control base (0x3F6 / 0x376)          */
    uint16_t identify[256];  /* raw IDENTIFY words                  */
    uint64_t sectors;      /* total user-addressable sectors        */
    uint32_t sector_size;  /* 512 (or 2048 for weird cases)         */
    char     model[41];    /* ATA model string (swapped pairs)      */
    char     serial[21];
    uint64_t bytes;        /* sectors * sector_size                 */
};

/* Probe both channels; returns the number of ATA disks found. */
int ata_probe(void);

/* Disk lookup by index (0..ATA_MAX_DISKS-1); NULL when absent. */
struct ata_disk *ata_get(int idx);

/* Synchronous CHS-free LBA28/48 read/write, 1..255 512-byte sectors.
 * Returns number of sectors transferred, or a negative error. */
int ata_read(struct ata_disk *d, uint64_t lba, void *buf, int count);
int ata_write(struct ata_disk *d, uint64_t lba, const void *buf, int count);

/* low-level flush (FLUSH CACHE) so install data really hits the disk */
int ata_flush(struct ata_disk *d);

#endif /* JAROS_ATA_H */
