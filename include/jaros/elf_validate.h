#ifndef JAROS_ELF_VALIDATE_H
#define JAROS_ELF_VALIDATE_H

#include <stdint.h>
#include <stddef.h>

struct jaros_elf_header {
    uint8_t ident[16];
    uint16_t type, machine;
    uint32_t version;
    uint64_t entry, phoff, shoff;
    uint32_t flags;
    uint16_t ehsize, phentsize, phnum, shentsize, shnum, shstrndx;
};

struct jaros_elf_segment {
    uint32_t type, flags;
    uint64_t offset, vaddr, paddr, filesz, memsz, align;
};

static inline int jaros_elf_valid(const void *file, uint64_t size)
{
    if (!file || size < sizeof(struct jaros_elf_header))
        return 0;
    const struct jaros_elf_header *h = file;
    if (h->ident[0] != 0x7F || h->ident[1] != 'E' ||
        h->ident[2] != 'L' || h->ident[3] != 'F' ||
        h->ident[4] != 2 || h->ident[5] != 1 || h->ident[6] != 1 ||
        h->type != 2 || h->machine != 62 || h->version != 1 ||
        h->ehsize != sizeof(*h) || !h->phnum || h->phnum > 64 ||
        h->phentsize != sizeof(struct jaros_elf_segment) ||
        h->phoff > size ||
        (uint64_t)h->phnum * h->phentsize > size - h->phoff ||
        h->phoff % _Alignof(struct jaros_elf_segment))
        return 0;
    const struct jaros_elf_segment *p =
        (const void *)((const uint8_t *)file + h->phoff);
    uint64_t total = 0;
    int executable_entry = 0;
    for (uint16_t i = 0; i < h->phnum; i++) {
        if (p[i].type != 1)
            continue;
        if (!p[i].memsz || p[i].filesz > p[i].memsz ||
            p[i].offset > size || p[i].filesz > size - p[i].offset ||
            p[i].paddr < 0x100000 || p[i].paddr >= (1ULL << 32) ||
            p[i].memsz > (1ULL << 32) - p[i].paddr ||
            p[i].memsz > (32ULL << 20) - total ||
            p[i].vaddr != p[i].paddr)
            return 0;
        uint64_t end = p[i].paddr + p[i].memsz;
        for (uint16_t j = 0; j < i; j++) {
            if (p[j].type != 1)
                continue;
            uint64_t a = p[i].paddr & ~0xFFFULL;
            uint64_t b = (end + 0xFFFULL) & ~0xFFFULL;
            uint64_t c = p[j].paddr & ~0xFFFULL;
            uint64_t d = (p[j].paddr + p[j].memsz + 0xFFFULL) & ~0xFFFULL;
            if (a < d && c < b)
                return 0;
        }
        total += p[i].memsz;
        if ((p[i].flags & 1) && h->entry >= p[i].paddr && h->entry < end)
            executable_entry = 1;
    }
    return executable_entry;
}

#endif
