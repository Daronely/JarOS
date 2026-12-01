/*
 * JarOS 0.4.0 - Bootloader CPU detection via CPUID.
 * All values come straight from the processor - nothing is hardcoded.
 */
#include "cpuid.h"

static void cpuid_raw(uint32_t leaf, uint32_t subleaf,
                      uint32_t *a, uint32_t *b, uint32_t *c, uint32_t *d)
{
    __asm__ volatile("cpuid"
                     : "=a"(*a), "=b"(*b), "=c"(*c), "=d"(*d)
                     : "a"(leaf), "c"(subleaf));
}

void cpuid_query(struct cpu_info *ci)
{
    uint32_t a, b, c, d;
    int i;

    for (i = 0; i < (int)sizeof(*ci); i++)
        ((uint8_t *)ci)[i] = 0;

    /* leaf 0: max leaf + vendor */
    cpuid_raw(0, 0, &a, &b, &c, &d);
    uint32_t max_leaf = a;

    uint32_t *vendor = (uint32_t *)ci->vendor;
    vendor[0] = b;
    vendor[1] = d;
    vendor[2] = c;
    ci->vendor[12] = 0;

    uint32_t max_ext = 0;
    cpuid_raw(0x80000000, 0, &max_ext, &b, &c, &d);

    /* brand string (extended leaves 0x80000002..04) */
    if (max_ext >= 0x80000004) {
        uint32_t *brand = (uint32_t *)ci->brand;
        for (i = 0; i < 3; i++)
            cpuid_raw((uint32_t)(0x80000002 + i), 0,
                      &brand[i * 4 + 0], &brand[i * 4 + 1],
                      &brand[i * 4 + 2], &brand[i * 4 + 3]);
        ci->brand[48] = 0;
    }

    /* signature / features */
    if (max_leaf >= 1) {
        cpuid_raw(1, 0, &a, &b, &c, &d);
        uint32_t stepping = a & 0xF;
        uint32_t base_model = (a >> 4) & 0xF;
        uint32_t base_family = (a >> 8) & 0xF;
        uint32_t ext_model = (a >> 16) & 0xF;
        uint32_t ext_family = (a >> 20) & 0xFF;

        ci->stepping = stepping;
        ci->family = base_family;
        ci->model = base_model;
        if (base_family == 0x0F)
            ci->family += ext_family;
        if (base_family == 0x0F || base_family == 0x06)
            ci->model += (ext_model << 4);

        ci->feat_edx1 = d;
        ci->feat_ecx1 = c;

        /* logical processors: prefer CPUID leaf 0xB (x2APIC/HT) */
        if (max_leaf >= 0xB) {
            uint32_t level_type = 0, logical = 0;
            cpuid_raw(0xB, 0, &a, &b, &c, &d);
            level_type = (c >> 8) & 0xFF;
            logical = b & 0xFFFF;
            if (level_type >= 1 && logical > 0)
                ci->logical_processors = logical;
        }
        if (ci->logical_processors == 0 && (d & (1u << 28)))
            ci->logical_processors = (b >> 16) & 0xFF;  /* legacy HTT field */
        if (ci->logical_processors == 0)
            ci->logical_processors = 1;
    }

    /* long mode + NX (exec-disable) */
    if (max_ext >= 0x80000001) {
        cpuid_raw(0x80000001, 0, &a, &b, &c, &d);
        ci->feat_edx81 = d;
        ci->has_long_mode = (d & (1u << 29)) != 0;
        ci->has_nx = (d & (1u << 20)) != 0;
    }
}
