/*
 * JarOS 0.4.1 - Kernel CPU identification.
 */
#ifndef JAROS_ARCH_CPUID_H
#define JAROS_ARCH_CPUID_H

#include <stdint.h>

struct kcpu_info {
    char     vendor[16];
    char     brand[49];
    uint32_t family, model, stepping;
    uint32_t logical_processors;
    uint32_t feat_edx1, feat_ecx1, feat_edx81;
    int      has_long_mode;
    int      has_nx;
};

void kcpu_query(struct kcpu_info *ci);

#endif /* JAROS_ARCH_CPUID_H */
