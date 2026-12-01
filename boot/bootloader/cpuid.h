/*
 * JarOS 0.2.0 - Bootloader CPU detection via CPUID.
 */
#ifndef JAROS_BL_CPUID_H
#define JAROS_BL_CPUID_H

#include "efi.h"

struct cpu_info {
    char     vendor[16];   /* "GenuineIntel", "AuthenticAMD", ... */
    char     brand[49];    /* processor brand string              */
    uint32_t family;       /* display family                       */
    uint32_t model;        /* display model                        */
    uint32_t stepping;
    uint32_t logical_processors;
    uint32_t feat_edx1;   /* CPUID(1).EDX                          */
    uint32_t feat_ecx1;   /* CPUID(1).ECX                          */
    uint32_t feat_edx81;  /* CPUID(0x80000001).EDX  (LM, NX, ...)  */
    BOOLEAN  has_long_mode;
    BOOLEAN  has_nx;
};

void cpuid_query(struct cpu_info *ci);

#endif /* JAROS_BL_CPUID_H */
