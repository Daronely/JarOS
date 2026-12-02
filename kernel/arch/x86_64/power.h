/*
 * JarOS 0.4.2 - Power control (reboot / shutdown).
 */
#ifndef JAROS_ARCH_POWER_H
#define JAROS_ARCH_POWER_H

#include <stdint.h>

struct jaros_boot_info;

void power_init(struct jaros_boot_info *bi);
void power_reboot(void);
void power_shutdown(void);

#endif /* JAROS_ARCH_POWER_H */
