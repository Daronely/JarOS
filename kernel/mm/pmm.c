/*
 * JarOS 0.4.2 - Kernel physical memory manager.
 *
 * The UEFI memory map (snapshot taken right before ExitBootServices) is
 * parsed to find usable RAM. The largest free region above the kernel
 * image becomes the kernel heap - a 16-byte aligned bump allocator,
 * exactly enough for 0.3.0 (history, future buffers), and deliberately
 * structured so a full frame allocator/page tables can replace it
 * later without touching callers.
 */
#include "pmm.h"
#include "../drivers/serial.h"
#include "jaros/boot_protocol.h"

extern char __kernel_end[];   /* from kernel.ld */

static uint64_t heap_start, heap_end, heap_ptr;

int pmm_init(struct jaros_boot_info *bi)
{
    heap_start = heap_end = heap_ptr = 0;

    if (!bi || !bi->mmap_addr ||
        bi->mmap_desc_size < sizeof(struct jaros_memory_descriptor) ||
        bi->mmap_size % bi->mmap_desc_size != 0 ||
        bi->mmap_addr > UINT64_MAX - bi->mmap_size)
        return -1;

    uint64_t k_end = ((uint64_t)(uintptr_t)__kernel_end + 0xFFF) & ~0xFFFULL;
    if ((bi->flags & JAROS_BOOT_F_BIOS_BOOT) && bi->kernel_stack_top > k_end)
        k_end = (bi->kernel_stack_top + 0xFFF) & ~0xFFFULL;

    uint64_t best_start = 0, best_size = 0;

    for (uint64_t off = 0; off < bi->mmap_size; off += bi->mmap_desc_size) {
        struct jaros_memory_descriptor *d =
            (struct jaros_memory_descriptor *)(uintptr_t)(bi->mmap_addr + off);
        if (d->type != JAROS_MEM_USABLE)
            continue;
        uint64_t start = d->physical_start;
        if (d->page_count > UINT64_MAX / 4096ULL)
            continue;
        uint64_t size = d->page_count * 4096ULL;
        if (start > UINT64_MAX - size)
            continue;
        if (bi->flags & JAROS_BOOT_F_BIOS_BOOT) {
            if (start >= (1ULL << 32))
                continue;
            if (size > (1ULL << 32) - start)
                size = (1ULL << 32) - start;
        }

        if (start < k_end) {
            if (start + size <= k_end)
                continue;
            size -= k_end - start;
            start = k_end;
        }
        if (size > best_size) {
            best_size = size;
            best_start = start;
        }
    }

    if (best_size == 0)
        return -1;

    /* keep the heap modest: leave the rest of the region free for the
     * future page-frame allocator */
    uint64_t cap = 1ULL << 30;   /* 1 GiB max heap */
    if (best_size > cap)
        best_size = cap;

    heap_start = heap_ptr = best_start;
    heap_end = best_start + best_size;

    klog("[kern] pmm: heap %llu MiB at 0x%llx-0x%llx\n",
         best_size >> 20, best_start, heap_end);
    return 0;
}

void *pmm_alloc(uint64_t size)
{
    if (size == 0)
        size = 1;
    if (!heap_start || size > UINT64_MAX - 15)
        return (void *)0;
    size = (size + 15) & ~15ULL;

    if (size > heap_end - heap_ptr)
        return (void *)0;

    void *p = (void *)(uintptr_t)heap_ptr;
    heap_ptr += size;
    /* zero the allocation so callers never inherit stale data */
    for (uint64_t i = 0; i < size; i += 8) {
        uint64_t *q = (uint64_t *)(uintptr_t)((uint64_t)(uintptr_t)p + i);
        *q = 0;
    }
    return p;
}

uint64_t pmm_heap_used(void)
{
    return heap_ptr - heap_start;
}

uint64_t pmm_heap_total(void)
{
    return heap_end - heap_start;
}
