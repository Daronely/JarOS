/*
 * JarOS 0.2.0 - Power control (reboot / shutdown).
 *
 * reboot:   EFI runtime ResetSystem(EfiResetCold) with the keyboard
 *           controller pulse as fallback (works everywhere)
 * shutdown: EFI runtime ResetSystem(EfiResetShutdown) with an ACPI
 *           S5 sleep request via the FADT PM1a control register as
 *           fallback (works on QEMU/OVMF, VMware and real machines)
 */
#include "power.h"
#include "rtc.h"
#include "../../drivers/serial.h"
#include <stddef.h>
#include "jaros/boot_protocol.h"

static inline void outb(uint16_t port, uint8_t v)
{
    __asm__ volatile("outb %0, %1" : : "a"(v), "Nd"(port));
}

static inline void outw(uint16_t port, uint16_t v)
{
    __asm__ volatile("outw %0, %1" : : "a"(v), "Nd"(port));
}

static inline void io_wait(void)
{
    outb(0x80, 0);
}

/* ------------------------------------------------------------------ */
/* EFI runtime services (valid after ExitBootServices as long as we    */
/* keep the firmware's identity page tables - which we do)            */
/* ------------------------------------------------------------------ */

typedef void (__attribute__((ms_abi)) *efi_reset_system_t)(
    uint32_t reset_type, uint64_t status, uint64_t data_size, void *data);

/* layout mirror of EFI_RUNTIME_SERVICES.ResetSystem (field 11) */
struct rt_table {
    uint64_t hdr[3];
    void *get_time;
    void *set_time;
    void *get_wakeup_time;
    void *set_wakeup_time;
    void *set_virtual_address_map;
    void *convert_pointer;
    void *get_variable;
    void *get_next_variable_name;
    void *set_variable;
    void *get_next_high_monotonic_count;
    efi_reset_system_t reset_system;
};

static struct rt_table *rt;
static uint64_t rsdp_addr;

/* ------------------------------------------------------------------ */
/* ACPI: find the FADT PM1a control block for the S5 fallback          */
/* ------------------------------------------------------------------ */

struct acpi_rsdp {
    char signature[8];
    uint8_t checksum;
    char oem_id[6];
    uint8_t revision;
    uint32_t rsdt_addr;
    uint32_t length;
    uint64_t xsdt_addr;
    uint8_t ext_checksum;
    uint8_t reserved[3];
} __attribute__((packed));

struct acpi_hdr {
    char signature[4];
    uint32_t length;
    uint8_t revision;
    uint8_t checksum;
    char oem_id[6];
    char oem_table_id[8];
    uint32_t oem_rev;
    char creator[4];
    uint32_t creator_rev;
} __attribute__((packed));

static uint16_t acpi_pm1a_cnt;

static void acpi_find_pm1a(void)
{
    acpi_pm1a_cnt = 0;
    if (!rsdp_addr)
        return;

    struct acpi_rsdp *rsdp = (struct acpi_rsdp *)(uintptr_t)rsdp_addr;

    uint64_t table = 0;
    uint32_t entry_size = 4;
    if (rsdp->revision >= 2 && rsdp->xsdt_addr) {
        table = rsdp->xsdt_addr;
        entry_size = 8;
    } else if (rsdp->rsdt_addr) {
        table = rsdp->rsdt_addr;
    }
    if (!table)
        return;

    struct acpi_hdr *th = (struct acpi_hdr *)(uintptr_t)table;
    if (th->length < sizeof(struct acpi_hdr) || th->length > 0x100000)
        return;
    uint32_t entries = (th->length - sizeof(struct acpi_hdr)) / entry_size;

    for (uint32_t i = 0; i < entries && i < 64; i++) {
        uint64_t addr;
        if (entry_size == 8)
            addr = *(uint64_t *)(uintptr_t)(table + sizeof(struct acpi_hdr) + i * 8);
        else
            addr = *(uint32_t *)(uintptr_t)(table + sizeof(struct acpi_hdr) + i * 4);
        if (!addr) continue;
        struct acpi_hdr *h = (struct acpi_hdr *)(uintptr_t)addr;
        if (h->signature[0] == 'F' && h->signature[1] == 'A' &&
            h->signature[2] == 'C' && h->signature[3] == 'P' &&
            h->length >= 0x48) {
            /* FADT: PM1a_CNT_BLK at byte offset 64 */
            uint32_t pm1a = *(uint32_t *)(uintptr_t)(addr + 64);
            if (pm1a) {
                acpi_pm1a_cnt = (uint16_t)pm1a;
                return;
            }
        }
    }
}

/* ------------------------------------------------------------------ */

void power_init(struct jaros_boot_info *bi)
{
    rt = bi->runtime_services ? (struct rt_table *)(uintptr_t)bi->runtime_services
                              : NULL;
    rsdp_addr = bi->rsdp_addr;
    acpi_find_pm1a();
    klog("[kern] power: runtime services %s, ACPI PM1a_CNT 0x%x\n",
         rt ? "available" : "unavailable", acpi_pm1a_cnt);
}

static void kbc_pulse_reset(void)
{
    /* pulse the CPU reset line through the keyboard controller */
    for (int i = 0; i < 100; i++)
        io_wait();
    outb(0x64, 0xFE);
    for (;;) {
        io_wait();
    }
}

void power_reboot(void)
{
    klog("[kern] power: reboot requested\n");
    if (rt && rt->reset_system)
        rt->reset_system(0 /* EfiResetCold */, 0, 0, NULL);
    kbc_pulse_reset();           /* fallback */
}

static void acpi_sleep_off(void)
{
    /* SLP_TYP=0, SLP_EN=1 (works on OVMF, VMware and most hardware) */
    if (acpi_pm1a_cnt) {
        for (int i = 0; i < 16; i++) {
            outw(acpi_pm1a_cnt, 0x2000);
            for (volatile int d = 0; d < 1000000; d++)
                ;
        }
    }
    /* QEMU (piix4) debug port fallback */
    outw(0x604, 0x2000);
    for (volatile int d = 0; d < 10000000; d++)
        ;
}

void power_shutdown(void)
{
    klog("[kern] power: shutdown requested\n");
    if (rt && rt->reset_system)
        rt->reset_system(2 /* EfiResetShutdown */, 0, 0, NULL);
    acpi_sleep_off();            /* fallback */
    /* last resort - wait for the user */
    for (;;)
        __asm__ volatile("hlt");
}
