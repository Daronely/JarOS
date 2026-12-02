/*
 * JarOS 0.4.2 - ATA/ATAPI disk driver (PIO mode).
 */
#include "ata.h"
#include "serial.h"
#include <stddef.h>

/* ------------------------------------------------------------------ */
/* legacy ATA register blocks                                          */
/* ------------------------------------------------------------------ */

#define REG_DATA        0   /* +io_base                                */
#define REG_ERROR       1
#define REG_FEATURES    1
#define REG_SECCOUNT    2
#define REG_LBA_LO      3
#define REG_LBA_MID     4
#define REG_LBA_HI      5
#define REG_DRIVE       6
#define REG_STATUS      7
#define REG_COMMAND     7

#define CTRL_ALTSTATUS  0   /* +ctrl_base                              */
#define CTRL_DEVCTL     0
#define CTRL_ADDRESS    1

#define CMD_IDENTIFY      0xEC
#define CMD_IDENTIFY_PKT  0xA1
#define CMD_READ_PIO28    0x20
#define CMD_READ_PIO48    0x24
#define CMD_WRITE_PIO28   0x30
#define CMD_WRITE_PIO48   0x34
#define CMD_FLUSH_CACHE   0xE7

#define ST_BSY  0x80
#define ST_DRQ  0x08
#define ST_ERR  0x01
#define ST_DF   0x20    /* drive fault */

/* LBA bits in the drive/head register (LBA28) */
#define DRV_LBA  0x40
#define DRV_DRV1 0x10    /* select slave */

static struct ata_disk disks[ATA_MAX_DISKS];
static int disk_count = -1;    /* -1 = not probed yet */

static inline void outb(uint16_t port, uint8_t v)
{
    __asm__ volatile("outb %0, %1" : : "a"(v), "Nd"(port));
}

static inline void outw(uint16_t port, uint16_t v)
{
    __asm__ volatile("outw %0, %1" : : "a"(v), "Nd"(port));
}

static inline uint8_t inb(uint16_t port)
{
    uint8_t v;
    __asm__ volatile("inb %1, %0" : "=a"(v) : "Nd"(port));
    return v;
}

static inline uint16_t inw(uint16_t port)
{
    uint16_t v;
    __asm__ volatile("inw %1, %0" : "=a"(v) : "Nd"(port));
    return v;
}

static void io_wait(struct ata_disk *d)
{
    /* 400 ns delay per spec: 4 reads of the alternate status */
    for (int i = 0; i < 4; i++)
        (void)inb(d->ctrl_base + CTRL_ALTSTATUS);
}

/* wait for BSY to clear; returns 0 on success, -1 on timeout */
static int wait_not_busy(struct ata_disk *d, int ms)
{
    /* each io_wait is roughly ~1.2 us; scale generously */
    for (long i = 0; i < ms * 700; i++) {
        uint8_t st = inb(d->io_base + REG_STATUS);
        if (!(st & ST_BSY))
            return 0;
    }
    return -1;
}

/* wait for BSY clear AND DRQ set (data ready) */
static int wait_drq(struct ata_disk *d, int ms)
{
    for (long i = 0; i < ms * 700; i++) {
        uint8_t st = inb(d->io_base + REG_STATUS);
        if (st & ST_ERR)
            return -1;
        if (!(st & ST_BSY) && (st & ST_DRQ))
            return 0;
    }
    return -1;
}

/* ------------------------------------------------------------------ */
/* detection                                                           */
/* ------------------------------------------------------------------ */

/* detect a single drive slot; fills the given disk slot in `disks[]` */
static int detect_slot(int idx, int primary, int master,
                       uint16_t io_base, uint16_t ctrl_base)
{
    struct ata_disk *d = &disks[idx];

    for (unsigned i = 0; i < sizeof(*d) / 2; i++)
        ((uint16_t *)d)[i] = 0;
    d->primary = primary;
    d->master = master;
    d->io_base = io_base;
    d->ctrl_base = ctrl_base;
    d->sector_size = 512;

    /* select the drive */
    outb(io_base + REG_DRIVE,
         (uint8_t)(DRV_LBA | (master ? 0 : DRV_DRV1)));
    io_wait(d);

    /* write a magic to the sector-count register, then read it back -
     * a floating bus (nothing connected) will not echo it */
    uint8_t magic = 0xA5;
    outb(io_base + REG_SECCOUNT, magic);
    io_wait(d);
    if (inb(io_base + REG_SECCOUNT) != magic)
        return 0;    /* no device on this select */

    /* issue IDENTIFY (packet devices answer with the ATAPI signature) */
    outb(io_base + REG_SECCOUNT, 0);
    outb(io_base + REG_LBA_LO, 0);
    outb(io_base + REG_LBA_MID, 0);
    outb(io_base + REG_LBA_HI, 0);
    outb(io_base + REG_COMMAND, CMD_IDENTIFY);
    io_wait(d);

    uint8_t st = inb(io_base + REG_STATUS);
    if (st == 0)
        return 0;    /* nothing there */

    if (wait_not_busy(d, 1500)) {
        /* some drives need a second look after a soft reset */
        return 0;
    }

    uint8_t cl = inb(io_base + REG_LBA_MID);
    uint8_t ch = inb(io_base + REG_LBA_HI);

    if (cl == 0x14 && ch == 0xEB) {
        /* ATAPI: run PACKET IDENTIFY for the model string, but the disk
         * is never an install target */
        d->atapi = 1;
        outb(io_base + REG_COMMAND, CMD_IDENTIFY_PKT);
        if (!wait_drq(d, 1500)) {
            for (int i = 0; i < 256; i++)
                d->identify[i] = inw(io_base + REG_DATA);
            return 1;   /* present, optical */
        }
        return 1;
    }
    if (cl != 0 || ch != 0)
        return 0;    /* unknown signature - ignore */

    if (wait_drq(d, 1500)) {
        return 0;     /* never became ready */
    }

    /* read the 256 IDENTIFY words */
    for (int i = 0; i < 256; i++)
        d->identify[i] = inw(io_base + REG_DATA);

    if (inb(io_base + REG_STATUS) & ST_ERR)
        return 0;

    d->present = 1;

    /* model/serial: byte pairs swapped inside each word */
    for (int i = 0; i < 40; i += 2) {
        d->model[i]     = (char)(d->identify[27 + i / 2] >> 8);
        d->model[i + 1] = (char)(d->identify[27 + i / 2] & 0xFF);
    }
    d->model[40] = 0;
    for (int i = 0; i < 20; i += 2) {
        d->serial[i]     = (char)(d->identify[10 + i / 2] >> 8);
        d->serial[i + 1] = (char)(d->identify[10 + i / 2] & 0xFF);
    }
    d->serial[20] = 0;

    /* capacity: LBA48 (word 100-103) if flagged, else LBA28 (60/61) */
    if (d->identify[83] & (1 << 10)) {
        d->sectors = ((uint64_t)d->identify[100] |
                      ((uint64_t)d->identify[101] << 16) |
                      ((uint64_t)d->identify[102] << 32) |
                      ((uint64_t)d->identify[103] << 48));
    } else {
        d->sectors = ((uint64_t)d->identify[60] |
                      ((uint64_t)d->identify[61] << 16));
    }
    if (d->sectors == 0)
        d->sectors = 1;    /* degenerate but present */

    /* sector size: word 106 bit 12 = has multiple sizes; word 117/118 */
    if ((d->identify[106] & 0xC000) == 0x4000 &&
        (d->identify[106] & 0x1000)) {
        uint32_t logical = ((uint32_t)d->identify[117] |
                            ((uint32_t)d->identify[118] << 16)) * 2;
        if (logical >= 512 && logical <= 4096)
            d->sector_size = logical;
    }
    d->bytes = d->sectors * d->sector_size;

    return 1;
}

int ata_probe(void)
{
    if (disk_count >= 0)
        return disk_count;

    disk_count = 0;
    for (unsigned i = 0; i < sizeof(disks); i++)
        ((uint8_t *)disks)[i] = 0;

    /* primary master, primary slave, secondary master, secondary slave */
    if (detect_slot(disk_count, 1, 1, 0x1F0, 0x3F6) && disks[disk_count].present)
        disk_count++;
    if (detect_slot(disk_count, 1, 0, 0x1F0, 0x3F6) && disks[disk_count].present)
        disk_count++;
    if (detect_slot(disk_count, 0, 1, 0x170, 0x376) && disks[disk_count].present)
        disk_count++;
    if (detect_slot(disk_count, 0, 0, 0x170, 0x376) && disks[disk_count].present)
        disk_count++;

    serial_write("[ata] probed legacy channels: ");
    for (int i = 0; i < disk_count; i++) {
        klog("%s%s%.20s %llu MiB",
             i ? "; " : "", disks[i].atapi ? "(atapi) " : "",
             disks[i].model, disks[i].bytes >> 20);
    }
    serial_write("\n");
    return disk_count;
}

struct ata_disk *ata_get(int idx)
{
    if (idx < 0 || idx >= disk_count)
        return NULL;
    return &disks[idx];
}

/* ------------------------------------------------------------------ */
/* sector transfer                                                     */
/* ------------------------------------------------------------------ */

/* transfer `count` 512-byte sectors to/from the data port */
static int pio_data_io(struct ata_disk *d, void *buf, int count, int write)
{
    uint16_t *w = (uint16_t *)buf;
    for (int s = 0; s < count; s++) {
        if (wait_drq(d, 3000))
            return s;
        if (write) {
            for (int i = 0; i < 256; i++)
                outw(d->io_base + REG_DATA, w[s * 256 + i]);
        } else {
            for (int i = 0; i < 256; i++)
                w[s * 256 + i] = inw(d->io_base + REG_DATA);
        }
    }
    return count;
}

/* program registers + fire command for LBA28 or LBA48 */
static int issue_lba(struct ata_disk *d, uint64_t lba, int count,
                     uint8_t cmd28, uint8_t cmd48)
{
    uint64_t end = lba + (uint64_t)count;
    int lba48 = end > (1ULL << 28);
    if (lba48 && (!(d->identify[83] & (1 << 10)) || end > (1ULL << 48)))
        return -1;

    /* wait for the controller to accept a new command */
    if (wait_not_busy(d, 100))
        return -1;

    outb(d->io_base + REG_DRIVE,
         (uint8_t)(DRV_LBA | (d->master ? 0 : DRV_DRV1) |
                   (lba48 ? 0 : (uint8_t)((lba >> 24) & 0x0F))));
    io_wait(d);

    if (lba48) {
        outb(d->io_base + REG_SECCOUNT, 0);              /* high count */
        outb(d->io_base + REG_LBA_LO, (uint8_t)(lba >> 24));
        outb(d->io_base + REG_LBA_MID, (uint8_t)(lba >> 32));
        outb(d->io_base + REG_LBA_HI,  (uint8_t)(lba >> 40));
        outb(d->io_base + REG_SECCOUNT, (uint8_t)count); /* low count */
        outb(d->io_base + REG_LBA_LO,  (uint8_t)lba);
        outb(d->io_base + REG_LBA_MID, (uint8_t)(lba >> 8));
        outb(d->io_base + REG_LBA_HI,  (uint8_t)(lba >> 16));
        outb(d->io_base + REG_COMMAND, cmd48);
    } else {
        outb(d->io_base + REG_SECCOUNT, (uint8_t)count);
        outb(d->io_base + REG_LBA_LO,  (uint8_t)lba);
        outb(d->io_base + REG_LBA_MID, (uint8_t)(lba >> 8));
        outb(d->io_base + REG_LBA_HI,  (uint8_t)(lba >> 16));
        outb(d->io_base + REG_COMMAND, cmd28);
    }
    return lba48;
}

int ata_read(struct ata_disk *d, uint64_t lba, void *buf, int count)
{
    if (!d || !buf || !d->present || d->atapi || d->sector_size != 512 ||
        count < 1 || count > 255 || lba >= d->sectors ||
        (uint64_t)count > d->sectors - lba)
        return -1;
    if (issue_lba(d, lba, count, CMD_READ_PIO28, CMD_READ_PIO48) < 0)
        return -1;
    return pio_data_io(d, buf, count, 0);
}

int ata_write(struct ata_disk *d, uint64_t lba, const void *buf, int count)
{
    if (!d || !buf || !d->present || d->atapi || d->sector_size != 512 ||
        count < 1 || count > 255 || lba >= d->sectors ||
        (uint64_t)count > d->sectors - lba)
        return -1;
    if (issue_lba(d, lba, count, CMD_WRITE_PIO28, CMD_WRITE_PIO48) < 0)
        return -1;
    return pio_data_io(d, (void *)buf, count, 1);
}

int ata_flush(struct ata_disk *d)
{
    if (!d || !d->present || d->atapi)
        return -1;
    outb(d->io_base + REG_COMMAND, CMD_FLUSH_CACHE);
    io_wait(d);
    if (wait_not_busy(d, 3000))
        return -1;
    return (inb(d->io_base + REG_STATUS) & (ST_ERR | ST_DF)) ? -1 : 0;
}
