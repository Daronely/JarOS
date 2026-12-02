#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "jaros/elf_validate.h"
#include "jaros/boot_protocol.h"
#include "shell/parser.h"
#include "shell/history.h"
#include "kernel/mm/pmm.h"
#include "kernel/drivers/mkboot.h"
#include "kernel/drivers/ata.h"

char __kernel_end[1];
static _Alignas(4096) uint8_t arena[4 * 1024 * 1024];
static unsigned checks;
#define CHECK(x) do { assert(x); checks++; } while (0)

void klog(const char *format, ...) { (void)format; }
void serial_write(const char *s) { (void)s; }

int main(void)
{
    char line[] = " \techo  hello\tworld ";
    char *argv[JAROS_MAX_ARGS + 1];
    CHECK(parse_line(line, argv, JAROS_MAX_ARGS) == 3);
    CHECK(!strcmp(argv[2], "world") && !argv[3]);
    char joined[6];
    parse_join(argv, 3, joined, sizeof(joined));
    CHECK(!strcmp(joined, "hello"));
    char sentinel = 'X';
    parse_join(argv, 3, &sentinel, 0);
    CHECK(sentinel == 'X');
    parse_join(argv, 3, NULL, 0);
    parse_join(argv, 3, &sentinel, 1);
    CHECK(sentinel == 0);
    struct command_history h;
    history_init(&h);
    CHECK(history_get(&h, 0) == NULL);
    CHECK(history_push(&h, "echo one") == 0);
    CHECK(history_push(&h, "echo one") == -1);
    for (int i = 0; i < 40; i++) {
        char entry[32];
        snprintf(entry, sizeof(entry), "echo %d", i);
        history_push(&h, entry);
    }
    CHECK(!strcmp(history_get(&h, 0), "echo 39"));
    CHECK(!strcmp(history_get(&h, 31), "echo 8"));
    CHECK(history_get(&h, 32) == NULL);

    struct jaros_memory_descriptor d = {
        .type = JAROS_MEM_USABLE,
        .physical_start = (uintptr_t)arena,
        .page_count = sizeof(arena) / 4096,
    };
    struct jaros_boot_info bi = {
        .mmap_addr = (uintptr_t)&d,
        .mmap_size = sizeof(d),
        .mmap_desc_size = sizeof(d),
    };
    CHECK(pmm_init(&bi) == 0);
    CHECK(pmm_alloc(UINT64_MAX) == NULL);
    CHECK(pmm_alloc(UINT64_MAX - 16) == NULL);
    CHECK(pmm_heap_used() == 0);
    memset(arena, 0xA5, 32);
    uint8_t *allocation = pmm_alloc(17);
    CHECK(allocation == arena && pmm_heap_used() == 32);
    CHECK(allocation[0] == 0 && allocation[31] == 0);
    CHECK(pmm_alloc(sizeof(arena)) == NULL);
    bi.mmap_desc_size = 0;
    CHECK(pmm_init(&bi) == -1);
    CHECK(pmm_alloc(1) == NULL);
    bi.mmap_desc_size = sizeof(d);
    d.page_count = UINT64_MAX;
    CHECK(pmm_init(&bi) == -1);
    d.page_count = 1;
    d.physical_start = UINT64_MAX - 1024;
    CHECK(pmm_init(&bi) == -1);

    uint32_t res, fc, fat, root, spc, clusters, data;
    uint64_t start;
    const uint64_t sizes[] = {8192, 65535, 65536, 262143, 1048576};
    for (unsigned i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
        CHECK(mkboot_fat16_layout(sizes[i], &res, &fc, &fat, &root,
              &spc, &clusters, &start, &data) == 0);
        CHECK(clusters >= 4085 && clusters <= 65524);
        CHECK((uint64_t)fat * 256 >= clusters + 2);
        CHECK(start == res + fc * fat + root / 16);
        CHECK(start + data == sizes[i]);
    }
    CHECK(mkboot_fat16_layout(1, &res, &fc, &fat, &root,
          &spc, &clusters, &start, &data) == -1);
    CHECK(mkboot_fat16_layout(UINT64_MAX, &res, &fc, &fat, &root,
          &spc, &clusters, &start, &data) == -1);
    uint8_t bs[512];
    mkboot_fat16_bootsec(bs, 262143, 21, 2, 256, 512, 4, 0);
    CHECK(bs[19] == 0 && bs[20] == 0);
    CHECK(bs[32] == 0xFF && bs[33] == 0xFF && bs[34] == 3);
    CHECK(bs[510] == 0x55 && bs[511] == 0xAA);

    struct ata_disk disk = {.present = 1, .sector_size = 512, .sectors = 1000};
    CHECK(ata_read(NULL, 0, bs, 1) == -1);
    CHECK(ata_write(&disk, UINT64_MAX, bs, 2) == -1);
    CHECK(ata_read(&disk, 999, bs, 2) == -1);
    CHECK(ata_write(&disk, 0, bs, 256) == -1);
    disk.sector_size = 4096;
    CHECK(ata_write(&disk, 0, bs, 1) == -1);

    disk.sector_size = 512;
    disk.sectors = 262144;
    struct boot_file file = {.name = "KERNEL.ELF", .data = bs, .size = 3 << 20};
    CHECK(mkboot_write_volume(&disk, 2048, 131072, &file, 1, NULL) == -1);
    file.size = UINT64_MAX;
    CHECK(mkboot_write_volume(&disk, 2048, 131072, &file, 1, NULL) == -1);
    file.size = 1;
    CHECK(mkboot_write_volume(&disk, 0, 131072, &file, 1, NULL) == -1);
    CHECK(mkboot_write_volume(&disk, 2048, 131072, &file, 5, NULL) == -1);
    CHECK(mkboot_write_volume(&disk, 2048, 262144, &file, 1, NULL) == -1);

    struct {
        struct jaros_elf_header h;
        struct jaros_elf_segment p[2];
        uint8_t payload[16];
    } image = {
        .h = {.ident = {0x7F, 'E', 'L', 'F', 2, 1, 1}, .type = 2,
              .machine = 62, .version = 1, .entry = 0x200000,
              .phoff = sizeof(struct jaros_elf_header),
              .ehsize = sizeof(struct jaros_elf_header),
              .phentsize = sizeof(struct jaros_elf_segment), .phnum = 1},
        .p = {{.type = 1, .flags = 5, .offset = 176, .vaddr = 0x200000,
               .paddr = 0x200000, .filesz = 16, .memsz = 4096}},
    };
    CHECK(jaros_elf_valid(&image, sizeof(image)));
    CHECK(!jaros_elf_valid(&image, 32));
    image.h.phoff = UINT64_MAX - 7;
    CHECK(!jaros_elf_valid(&image, sizeof(image)));
    image.h.phoff = 64;
    image.p[0].offset = UINT64_MAX - 7;
    CHECK(!jaros_elf_valid(&image, sizeof(image)));
    image.p[0].offset = 176;
    image.p[0].memsz = UINT64_MAX;
    CHECK(!jaros_elf_valid(&image, sizeof(image)));
    image.p[0].memsz = 4096;
    image.h.entry = 0x201000;
    CHECK(!jaros_elf_valid(&image, sizeof(image)));
    image.h.entry = 0x200000;
    image.p[0].flags = 4;
    CHECK(!jaros_elf_valid(&image, sizeof(image)));
    image.p[0].flags = 5;
    image.h.phnum = 2;
    image.p[1] = image.p[0];
    CHECK(!jaros_elf_valid(&image, sizeof(image)));
    image.p[1].paddr = image.p[1].vaddr = 0x202000;
    CHECK(jaros_elf_valid(&image, sizeof(image)));
    printf("PASS: %u regression checks\n", checks);
    return 0;
}
