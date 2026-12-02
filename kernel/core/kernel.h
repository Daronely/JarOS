/*
 * JarOS 0.4.1 - Kernel C entry.
 */
#ifndef JAROS_KERNEL_H
#define JAROS_KERNEL_H

#include "jaros/boot_protocol.h"
#include "jaros/version.h"

/* set once kmain has validated the boot info */
extern struct jaros_boot_info *g_boot_info;

#endif /* JAROS_KERNEL_H */
