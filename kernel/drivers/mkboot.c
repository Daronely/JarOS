/*
 * JarOS 0.4.0 - MBR + FAT16 volume builder (the disk side of `install`).
 */
#include "mkboot.h"
#include "ata.h"
#include "serial.h"
#include "../mm/pmm.h"
#include <stddef.h>

/* ------------------------------------------------------------------ */
/* little-endian byte helpers                                          */
/* ------------------------------------------------------------------ */

static void put16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}



/* ------------------------------------------------------------------ */
/* MBR                                                                 */
/* ------------------------------------------------------------------ */

/* fake-but-consistent CHS geometry (1023/256/63 cap, standard for LBA
 * disks that exceed the CHS address range; firmware uses LBA anyway) */
static void lba_to_chs(uint32_t lba, uint8_t *chs)
{
    uint32_t cyl = lba / (16 * 63);
    uint32_t head = (lba / 63) % 16;
    uint32_t sect = (lba % 63) + 1;
    if (cyl > 1021)
        cyl = 1021;
    chs[0] = (uint8_t)head;
    chs[1] = (uint8_t)(((cyl >> 2) & 0xC0) | (sect & 0x3F));
    chs[2] = (uint8_t)(cyl & 0xFF);
}

void mkboot_mbr(uint8_t *mbr, uint64_t part_start_lba,
                uint64_t part_sectors, uint32_t disk_sectors,
                const uint8_t *boot_code)
{
    for (int i = 0; i < 512; i++)
        mbr[i] = 0;

    /* the BIOS boot code (MBRCODE.BIN payload) - stage1d reads stage 2
     * from the reserved sectors of this partition */
    if (boot_code) {
        for (int i = 0; i < 446; i++)
            mbr[i] = boot_code[i];
    }

    /* partition entry 0: active, FAT16 (B) with LBA extents */
    uint8_t *e = mbr + 446;
    e[0] = 0x80;                     /* active (bootable) */
    lba_to_chs((uint32_t)part_start_lba, e + 1);
    e[4] = 0x06;                      /* FAT16 (>=32MB, CHS/LBA) */
    lba_to_chs((uint32_t)(part_start_lba + part_sectors - 1), e + 5);
    put32(e + 8, (uint32_t)part_start_lba);
    put32(e + 12, (uint32_t)part_sectors);

    put16(mbr + 510, 0xAA55);         /* MBR signature */

    (void)disk_sectors;
}

/* ------------------------------------------------------------------ */
/* FAT16 layout                                                        */
/* ------------------------------------------------------------------ */

int mkboot_fat16_layout(uint64_t part_sectors,
                         uint32_t *reserved, uint32_t *fat_count,
                         uint32_t *fat_sectors, uint32_t *root_entries,
                         uint32_t *cluster_sect, uint32_t *total_clusters,
                         uint64_t *data_start, uint32_t *data_sectors)
{
    /* sector-per-cluster choices for FAT16, small to large */
    static const uint32_t sect_per_cl[] = { 1, 2, 4, 8, 16, 32, 64 };
    uint32_t root_dir_sectors = 32;   /* 512 entries * 32 bytes = 16 KiB */
    uint32_t fc = 2;                  /* two FATs, the classic layout */

    uint32_t best = 0;

    /* the boot sector says reserved = MKBOOT_RESERVED_SECTORS (BIOS stage 2
     * lives there) - the arithmetic below MUST use the same value or every
     * file lands (reserved-1) sectors below where the FAT/directories put
     * it (observed: cold boot from disk failed, EFI dir read as garbage) */
    const uint32_t res = MKBOOT_RESERVED_SECTORS;

    for (unsigned i = 0; i < sizeof(sect_per_cl) / sizeof(sect_per_cl[0]); i++) {
        uint32_t spc = sect_per_cl[i];
        /* FAT size itself depends on cluster count - iterate */
        uint32_t fat_sz = 0;
        for (int iter = 0; iter < 8; iter++) {
            uint64_t data_sec = part_sectors - res /*boot+reserved*/ -
                                fc * fat_sz - root_dir_sectors;
            uint32_t clusters = (uint32_t)(data_sec / spc);
            uint32_t need_bytes = (clusters + 2) * 2;
            uint32_t new_fat_sz = (need_bytes + 511) / 512;
            if (new_fat_sz == fat_sz)
                break;
            fat_sz = new_fat_sz;
        }
        uint64_t data_sec = part_sectors - res - fc * fat_sz - root_dir_sectors;
        if (data_sec < 8)
            continue;
        uint32_t clusters = (uint32_t)(data_sec / sect_per_cl[i]);
        /* FAT16 range: 4085 .. 65524 clusters */
        if (clusters >= 4085 && clusters <= 65524) {
            best = sect_per_cl[i];
            break;
        }
        /* remember a fallback for very small disks (FAT12 range is fine
         * for EFI: the 0.3.0 loader reads it as generic FAT) */
        if (clusters >= 200 && !best)
            best = sect_per_cl[i];
    }
    if (!best) {
        /* tiny partitions: 1 sector/cluster FAT12-ish layout still
         * mounts everywhere; UEFI reads both FAT12 and FAT16 */
        best = 1;
    }

    uint32_t spc = best;
    uint32_t fat_sz = 0;
    for (int iter = 0; iter < 8; iter++) {
        uint64_t data_sec = part_sectors - res - fc * fat_sz - root_dir_sectors;
        uint32_t clusters = (uint32_t)(data_sec / spc);
        uint32_t need_bytes = (clusters + 2) * 2;
        uint32_t new_fat_sz = (need_bytes + 511) / 512;
        if (new_fat_sz == fat_sz)
            break;
        fat_sz = new_fat_sz;
    }

    *reserved = MKBOOT_RESERVED_SECTORS;
    *fat_count = fc;
    *fat_sectors = fat_sz;
    *root_entries = root_dir_sectors * 16;   /* 512 entries */
    *cluster_sect = spc;
    *total_clusters = (uint32_t)((part_sectors - res - fc * fat_sz -
                                  root_dir_sectors) / spc);
    *data_start = res + fc * fat_sz + root_dir_sectors;
    *data_sectors = (uint32_t)(part_sectors - res - fc * fat_sz -
                               root_dir_sectors);
    return 0;
}

/* ------------------------------------------------------------------ */
/* FAT16 boot sector                                                   */
/* ------------------------------------------------------------------ */

void mkboot_fat16_bootsec(uint8_t *bs, uint32_t part_sectors,
                          uint32_t reserved, uint32_t fat_count,
                          uint32_t fat_sectors, uint32_t root_entries,
                          uint32_t cluster_sect, uint32_t disk_sectors)
{
    for (int i = 0; i < 512; i++)
        bs[i] = 0;

    bs[0] = 0xEB;
    bs[1] = 0x3C;
    bs[2] = 0x90;                     /* JMP short + NOP (x86) */

    bs[3] = 'J';
    bs[4] = 'a';
    bs[5] = 'r';
    bs[6] = 'O';
    bs[7] = 'S';
    bs[8] = '0';
    bs[9] = '3';                       /* OEM name "JarOS03" */

    put16(bs + 11, 512);               /* bytes per sector */
    bs[13] = (uint8_t)cluster_sect;    /* sectors per cluster */
    put16(bs + 14, (uint16_t)reserved);
    bs[16] = (uint8_t)fat_count;
    put16(bs + 17, (uint16_t)root_entries);
    put16(bs + 19, (uint16_t)part_sectors);      /* total sectors 16 */
    bs[21] = 0xF8;                     /* media: hard disk */
    put16(bs + 22, (uint16_t)fat_sectors);
    put16(bs + 24, 63);                /* sectors per track */
    put16(bs + 26, 255);               /* heads */
    put32(bs + 28, 1);                 /* hidden sectors (before part) */
    put32(bs + 32, part_sectors > 0xFFFF ? part_sectors : 0);
    bs[36] = 0x80;                     /* drive number (hard disk) */
    bs[38] = 0x29;                     /* extended boot signature */
    put32(bs + 39, 0x4A41524FUL);      /* volume id "JAROS" */
    for (int i = 0; i < 11; i++)
        bs[43 + i] = ' ';
    for (int i = 0; i < 8 && i < 11; i++)        /* "JAROS    " */
        bs[43 + i] = "JAROS0377"[i];
    for (int i = 0; i < 8 && (43 + 11 + i) < 62; i++)
        bs[43 + 11 + i] = "FAT16   "[i];          /* "FAT16   " */

    put16(bs + 510, 0xAA55);

    (void)disk_sectors;
}

/* ------------------------------------------------------------------ */
/* directory entry helpers                                            */
/* ------------------------------------------------------------------ */

/* build an 8.3 directory entry name from an ASCII name */
static void fat_name83(const char *name, uint8_t *out)
{
    /* start from all spaces (the caller zeroes the entry, but the name
     * field itself must be space-padded, not NUL-padded) */
    for (int i = 0; i < 11; i++)
        out[i] = ' ';

    /* find the last dot (extension separator) first */
    const char *last_dot = NULL;
    for (const char *p = name; *p; p++)
        if (*p == '.')
            last_dot = p;

    /* base name: up to 8 chars, uppercase, stopping at the last dot */
    int ni = 0;
    for (const char *p = name; *p && ni < 8; p++) {
        if (last_dot && p == last_dot)
            break;
        out[ni++] = (uint8_t)((*p >= 'a' && *p <= 'z') ? *p - 32 : *p);
    }

    /* extension: up to 3 chars after the last dot, uppercase */
    if (last_dot) {
        int oi = 8;
        for (const char *p = last_dot + 1; *p && oi < 11; p++)
            out[oi++] = (uint8_t)((*p >= 'a' && *p <= 'z') ? *p - 32 : *p);
    }
}

static void fat_dir_entry(uint8_t *ent, const char *name,
                          uint8_t attr, uint32_t first_cluster,
                          uint32_t size, uint16_t date, uint16_t time)
{
    for (int i = 0; i < 32; i++)
        ent[i] = 0;
    fat_name83(name, ent);
    ent[11] = attr;
    put16(ent + 14, time);
    put16(ent + 16, date);
    put16(ent + 20, (uint16_t)(first_cluster >> 16));
    put16(ent + 26, (uint16_t)(first_cluster & 0xFFFF));
    put32(ent + 28, size);
}

/* ------------------------------------------------------------------ */
/* volume writer                                                       */
/* ------------------------------------------------------------------ */

/* a directory cluster allocation map as we build the tree */
struct dir_alloc {
    uint32_t cluster;
    uint32_t count;   /* entries used */
    uint8_t  dirty[64 * 512 / 32];
    uint8_t  data[64 * 512];   /* one cluster worth of dir entries */
    uint32_t cluster_sect;
};

static int write_sectors_wait(struct ata_disk *d, uint64_t lba,
                              const uint8_t *buf, int count)
{
    int done = ata_write(d, lba, buf, count);
    return done == count ? 0 : -1;
}

int mkboot_write_volume(struct ata_disk *d, uint64_t part_start_lba,
                        uint32_t part_sectors,
                        const struct boot_file *files, int file_count,
                        const uint8_t *mbr_code)
{
    uint32_t reserved, fc, fat_sz, root_entries, spc, clusters, data_sect;
    uint64_t data_start;

    mkboot_fat16_layout(part_sectors, &reserved, &fc, &fat_sz,
                        &root_entries, &spc, &clusters, &data_start,
                        &data_sect);

    /* -------- build the volume in a RAM cache, then write it out --- */
    /* For small volumes (a few MiB) a full RAM cache is simpler and
     * safer than incremental writes; the kernel heap has tens of MiB. */
    uint64_t vol_sectors = part_sectors;
    if (vol_sectors > 4096)
        vol_sectors = 4096;    /* 2 MiB cache cap: volume body fits */

    uint8_t *vol = (uint8_t *)pmm_alloc(vol_sectors * 512);
    if (!vol) {
        klog("[install] FATAL: no heap for volume image (%llu KiB)\n",
             vol_sectors / 2);
        return -1;
    }
    for (uint64_t i = 0; i < vol_sectors * 512; i++)
        vol[i] = 0;

    mkboot_fat16_bootsec(vol, part_sectors, reserved, fc, fat_sz,
                         root_entries, spc, 0);

    /* -------- BIOS stage 2 into the reserved sectors (1..) ----------- */
    for (int f = 0; f < file_count; f++) {
        if (files[f].size > (MKBOOT_RESERVED_SECTORS - 1) * 512ULL)
            continue;
        int is_stage2 = 0;
        const char *nm = files[f].name;
        if (nm[0] == 'S' && nm[1] == 'T' && nm[2] == 'A' && nm[3] == 'G' &&
            nm[4] == 'E' && nm[5] == '2')
            is_stage2 = 1;
        if (!is_stage2)
            continue;
        const uint8_t *src = files[f].data;
        uint64_t n = files[f].size;
        for (uint64_t i = 0; i < n; i++)
            vol[512 + i] = src[i];
        klog("[install] stage2 written into the reserved sectors "
             "(%llu B, %llu sectors)\n", n,
             (n + 511) / 512);
        break;
    }

    /* -------- FAT chains -------------------------------------------- */
    /* cluster allocation cursor: next free cluster (2 = first data) */
    uint32_t next_cl = 2;

    /* create the directory tree: EFI, EFI/BOOT, then files */
    /* root entries: EFI (dir) */
    /* cluster for EFI dir */
    uint32_t efi_cl = next_cl++;
    /* cluster for EFI/BOOT dir */
    uint32_t boot_cl = next_cl++;

    uint16_t *fat = (uint16_t *)(vol + reserved * 512);
    /* two FATs - build once, copy to the second */
    for (uint32_t i = 0; i < (uint32_t)(vol_sectors * 512 / 2); i++)
        fat[i] = 0;
    fat[0] = 0xFFF8;
    fat[1] = 0xFFFF;
    /* the directory clusters terminate immediately (single cluster each) */
    fat[efi_cl] = 0xFFFF;
    fat[boot_cl] = 0xFFFF;

    /* -------- directory sectors ------------------------------------- */
    /* root directory sector(s) */
    uint8_t *root = vol + (reserved + fc * fat_sz) * 512;
    fat_dir_entry(root + 0, "EFI", 0x10, efi_cl, 0, 0x6A50, 0x1200);

    /* EFI directory (cluster efi_cl) */
    uint64_t cl2off = (uint64_t)(data_start + (uint64_t)(efi_cl - 2) * spc) * 512;
    uint8_t *efidir = vol + cl2off;
    fat_dir_entry(efidir + 0, "BOOT", 0x10, boot_cl, 0, 0x6A50, 0x1200);

    /* EFI/BOOT directory (cluster boot_cl) */
    cl2off = (uint64_t)(data_start + (uint64_t)(boot_cl - 2) * spc) * 512;
    uint8_t *bootdir = vol + cl2off;
    int ent = 0;

    /* -------- write each file ---------------------------------------- */
    int written = 0;
    for (int f = 0; f < file_count; f++) {
        const struct boot_file *bf = &files[f];
        uint32_t size = (uint32_t)bf->size;
        uint32_t need_cl = (size + spc * 512 - 1) / (spc * 512);
        if (need_cl == 0)
            need_cl = 1;
        uint32_t first = next_cl;
        uint32_t cl = first;

        for (uint32_t c = 0; c < need_cl; c++) {
            uint32_t nxt = (c + 1 == need_cl) ? 0xFFFFU : (first + c + 1);
            fat[cl] = (uint16_t)nxt;
            cl++;
        }
        next_cl += need_cl;

        /* copy data into the cluster area */
        uint64_t copied = 0;
        for (uint32_t c = 0; c < need_cl; c++) {
            uint64_t off = (uint64_t)(data_start +
                        (uint64_t)(first - 2 + c) * spc) * 512;
            for (uint32_t b = 0; b < spc * 512 && copied < bf->size; b++)
                vol[off + b] = bf->data[copied++];
        }

        /* directory entry in EFI/BOOT */
        fat_dir_entry(bootdir + ent * 32, bf->name, 0x20, first, size,
                      0x6A50, 0x1200);
        ent++;

        written++;
    }

    /* copy FAT to the second copy */
    for (uint32_t s = 0; s < fat_sz; s++) {
        uint8_t *src = vol + (reserved + s) * 512;
        uint8_t *dst = vol + (reserved + fat_sz + s) * 512;
        for (int b = 0; b < 512; b++)
            dst[b] = src[b];
    }

    /* -------- write the volume to disk ------------------------------- */
    /* volume body limited to the cache; write it sector by sector in
     * 64-sector batches */
    int OK = 0;
    for (uint64_t s = 0; s < vol_sectors; s += 64) {
        int n = (int)((vol_sectors - s) > 64 ? 64 : (vol_sectors - s));
        if (write_sectors_wait(d, part_start_lba + s, vol + s * 512, n)) {
            OK = -1;
            break;
        }
    }

    /* -------- write the MBR ------------------------------------------- */
    uint8_t mbr[512];
    mkboot_mbr(mbr, part_start_lba, part_sectors,
               (uint32_t)(d->sectors & 0xFFFFFFFF), mbr_code);
    if (write_sectors_wait(d, 0, mbr, 1))
        OK = -2;

    ata_flush(d);

    klog("[install] FAT16 volume: %u sectors, %u clusters (%u sect/cl), "
         "%d files, root@%u, data@%u\n",
         part_sectors, clusters, spc, written, reserved + fc * fat_sz,
         (uint32_t)data_start);

    return OK == 0 ? written : OK;
}
