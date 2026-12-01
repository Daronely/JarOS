/*
 * JarOS 0.4.0 - Kernel physical memory manager (bump allocator).
 */
#ifndef JAROS_PMM_H
#define JAROS_PMM_H

#include <stdint.h>

struct jaros_boot_info;

/* Build the kernel heap from the largest UEFI EfiConventionalMemory region
 * above the kernel image. 0 = ok. */
int pmm_init(struct jaros_boot_info *bi);

/* 16-byte aligned allocation from the kernel heap; NULL when full. */
void *pmm_alloc(uint64_t size);

uint64_t pmm_heap_used(void);
uint64_t pmm_heap_total(void);

#endif /* JAROS_PMM_H */
