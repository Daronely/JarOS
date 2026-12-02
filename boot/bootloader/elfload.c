/*
 * JarOS 0.4.2 - Bootloader ELF64 kernel loading.
 *
 * The kernel is a static ELF64 executable (ET_EXEC, EM_X86_64) linked
 * at 2 MiB physical by kernel/kernel.ld. Segments are copied to their
 * p_paddr through page allocations of type EFI_LOADER_CODE so the UEFI
 * memory map records exactly what we occupy.
 */
#include "elfload.h"
#include "context.h"
#include "serial.h"
#include "jaros/elf_validate.h"

/* ---------------------------------------------------------------- */
/* ELF64 definitions (from the System V ABI, written from scratch)  */
/* ---------------------------------------------------------------- */

#define EI_NIDENT   16
#define ELFMAG0     0x7F
#define ELFMAG1     'E'
#define ELFMAG2     'L'
#define ELFMAG3     'F'
#define ELFCLASS64  2
#define ELFDATA2LSB 1
#define EV_CURRENT  1

#define ET_EXEC  2
#define EM_X86_64 62

#define PT_LOAD 1

typedef struct {
    uint8_t  e_ident[EI_NIDENT];
    uint16_t e_type;
    uint16_t e_machine;
    uint32_t e_version;
    uint64_t e_entry;
    uint64_t e_phoff;
    uint64_t e_shoff;
    uint32_t e_flags;
    uint16_t e_ehsize;
    uint16_t e_phentsize;
    uint16_t e_phnum;
    uint16_t e_shentsize;
    uint16_t e_shnum;
    uint16_t e_shstrndx;
} Elf64_Ehdr;

typedef struct {
    uint32_t p_type;
    uint32_t p_flags;
    uint64_t p_offset;
    uint64_t p_vaddr;
    uint64_t p_paddr;
    uint64_t p_filesz;
    uint64_t p_memsz;
    uint64_t p_align;
} Elf64_Phdr;

/* ---------------------------------------------------------------- */

static void *memset8(void *dst, uint8_t v, uint64_t n)
{
    uint8_t *d = (uint8_t *)dst;
    while (n--) *d++ = v;
    return dst;
}

static void *memcpy8(void *dst, const void *src, uint64_t n)
{
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    while (n--) *d++ = *s++;
    return dst;
}

EFI_STATUS elf_read(struct kernel_image *k, EFI_HANDLE device)
{
    static EFI_GUID sfsGuid = EFI_SIMPLE_FILE_SYSTEM_PROTOCOL_GUID;
    static EFI_GUID fileInfoGuid = EFI_FILE_INFO_GUID;

    EFI_STATUS status;
    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *sfs = NULL;
    EFI_FILE_PROTOCOL *root = NULL, *file = NULL;

    for (int i = 0; i < (int)sizeof(*k); i++)
        ((uint8_t *)k)[i] = 0;

    status = gBS->HandleProtocol(device, &sfsGuid, (void **)&sfs);
    if (EFI_ERROR(status) || !sfs)
        return EFI_UNSUPPORTED;

    status = sfs->OpenVolume(sfs, &root);
    if (EFI_ERROR(status) || !root)
        return status;

    /* the kernel lives next to the bootloader in the boot filesystem */
    status = root->Open(root, &file, (CHAR16 *)L"EFI\\BOOT\\KERNEL.ELF",
                        EFI_FILE_MODE_READ, 0);
    if (EFI_ERROR(status) || !file) {
        status = root->Open(root, &file, (CHAR16 *)L"KERNEL.ELF",
                            EFI_FILE_MODE_READ, 0);
        if (EFI_ERROR(status) || !file) {
            root->Close(root);
            return status ? status : EFI_NOT_FOUND;
        }
    }

    /* size via GetInfo (buffer large enough for the filename too) */
    uint8_t infobuf[1024];
    UINTN isize = sizeof(infobuf);
    for (UINTN i = 0; i < sizeof(infobuf); i++)
        infobuf[i] = 0;
    status = file->GetInfo(file, (EFI_GUID *)&fileInfoGuid, &isize, infobuf);
    if (EFI_ERROR(status)) {
        file->Close(file);
        root->Close(root);
        return status;
    }
    EFI_FILE_INFO *info = (EFI_FILE_INFO *)infobuf;
    if (info->FileSize == 0 || info->FileSize > (64u << 20)) {
        file->Close(file);
        root->Close(root);
        return EFI_BAD_BUFFER_SIZE;
    }
    k->file_size = info->FileSize;

    status = gBS->AllocatePool(EFI_LOADER_DATA, (UINTN)k->file_size,
                               (void **)&k->file);
    if (EFI_ERROR(status) || !k->file) {
        file->Close(file);
        root->Close(root);
        return status;
    }

    UINTN rd = (UINTN)k->file_size;
    status = file->Read(file, &rd, k->file);
    file->Close(file);
    root->Close(root);
    if (EFI_ERROR(status) || rd != (UINTN)k->file_size)
        return EFI_LOAD_ERROR;

    return EFI_SUCCESS;
}

EFI_STATUS elf_validate(const struct kernel_image *k)
{
    if (!k || !jaros_elf_valid(k->file, k->file_size))
        return EFI_UNSUPPORTED;
    if (k->file_size < sizeof(Elf64_Ehdr))
        return EFI_UNSUPPORTED;
    const Elf64_Ehdr *eh = (const Elf64_Ehdr *)k->file;

    if (eh->e_ident[0] != ELFMAG0 || eh->e_ident[1] != ELFMAG1 ||
        eh->e_ident[2] != ELFMAG2 || eh->e_ident[3] != ELFMAG3)
        return EFI_UNSUPPORTED;                       /* not an ELF file  */
    if (eh->e_ident[4] != ELFCLASS64 || eh->e_ident[5] != ELFDATA2LSB)
        return EFI_UNSUPPORTED;                       /* not 64-bit LSB   */
    if (eh->e_ident[6] != EV_CURRENT)
        return EFI_UNSUPPORTED;
    if (eh->e_type != ET_EXEC)
        return EFI_UNSUPPORTED;                       /* must be static   */
    if (eh->e_machine != EM_X86_64)
        return EFI_UNSUPPORTED;                       /* wrong arch        */
    if (eh->e_version != EV_CURRENT || eh->e_entry == 0)
        return EFI_UNSUPPORTED;
    if (eh->e_phentsize != sizeof(Elf64_Phdr))
        return EFI_UNSUPPORTED;
    if (eh->e_phnum == 0 || eh->e_phnum > 64)
        return EFI_UNSUPPORTED;
    if (eh->e_phoff + (uint64_t)eh->e_phnum * sizeof(Elf64_Phdr) > k->file_size)
        return EFI_UNSUPPORTED;                       /* phdrs out of file */

    const Elf64_Phdr *ph = (const Elf64_Phdr *)(k->file + eh->e_phoff);
    uint64_t minp = ~0ULL, maxp = 0, total = 0;
    int loads = 0;

    for (int i = 0; i < eh->e_phnum; i++) {
        if (ph[i].p_type != PT_LOAD)
            continue;
        if (ph[i].p_memsz == 0 || ph[i].p_filesz > ph[i].p_memsz)
            return EFI_LOAD_ERROR;
        if (ph[i].p_paddr < 0x100000 || ph[i].p_paddr >= (1ULL << 32))
            return EFI_LOAD_ERROR;                    /* outside low 4G   */
        if (ph[i].p_offset + ph[i].p_filesz > k->file_size)
            return EFI_LOAD_ERROR;                    /* data out of file  */
        if (ph[i].p_paddr < minp) minp = ph[i].p_paddr;
        if (ph[i].p_paddr + ph[i].p_memsz > maxp) maxp = ph[i].p_paddr + ph[i].p_memsz;
        total += ph[i].p_memsz;
        loads++;
    }
    if (loads == 0 || total > (32u << 20))
        return EFI_LOAD_ERROR;
    if (eh->e_entry < minp || eh->e_entry >= maxp)
        return EFI_LOAD_ERROR;                        /* entry outside image */

    return EFI_SUCCESS;
}

/* internal: fill physical address facts (used for the report screen) */
void elf_fill_facts(struct kernel_image *k)
{
    const Elf64_Ehdr *eh = (const Elf64_Ehdr *)k->file;
    const Elf64_Phdr *ph = (const Elf64_Phdr *)(k->file + eh->e_phoff);
    uint64_t minp = ~0ULL, maxp = 0, total = 0;
    int loads = 0;

    for (int i = 0; i < eh->e_phnum; i++) {
        if (ph[i].p_type != PT_LOAD)
            continue;
        if (ph[i].p_paddr < minp) minp = ph[i].p_paddr;
        if (ph[i].p_paddr + ph[i].p_memsz > maxp) maxp = ph[i].p_paddr + ph[i].p_memsz;
        total += ph[i].p_memsz;
        loads++;
    }
    k->entry = eh->e_entry;
    k->min_paddr = minp;
    k->max_paddr = maxp;
    k->total_memsz = total;
    k->load_count = loads;
}

EFI_STATUS elf_load(const struct kernel_image *k)
{
    /* NOTE: the file image buffer (k->file) is intentionally kept alive
     * after loading - it is the install payload handed to the kernel
     * (see boot.c: the kernel's `install` command writes it to disk). */
    const Elf64_Ehdr *eh = (const Elf64_Ehdr *)k->file;
    const Elf64_Phdr *ph = (const Elf64_Phdr *)(k->file + eh->e_phoff);

    for (int i = 0; i < eh->e_phnum; i++) {
        if (ph[i].p_type != PT_LOAD)
            continue;

        uint64_t start = ph[i].p_paddr;
        uint64_t end = start + ph[i].p_memsz;
        uint64_t page = start & ~0xFFFULL;
        uint64_t pages = ((end - page) + 0xFFF) / 0x1000;
        EFI_PHYSICAL_ADDRESS at = page;

        EFI_STATUS s = gBS->AllocatePages(EFI_ALLOCATE_ADDRESS, EFI_LOADER_CODE,
                                          (UINTN)pages, &at);
        if (EFI_ERROR(s)) {
            serial_printf("[boot] kernel: AllocatePages failed for 0x%lx "
                          "(%lu pages): 0x%lx\n", start, pages, (uint64_t)s);
            return s;
        }

        uint8_t *dst = (uint8_t *)(uintptr_t)start;
        memcpy8(dst, k->file + ph[i].p_offset, ph[i].p_filesz);
        memset8(dst + ph[i].p_filesz, 0, ph[i].p_memsz - ph[i].p_filesz);

        serial_printf("[boot] kernel: PT_LOAD %d at 0x%lx-0x%lx "
                      "(filesz %lu, memsz %lu)\n",
                      i, start, end, ph[i].p_filesz, ph[i].p_memsz);
    }
    return EFI_SUCCESS;
}

void elf_free(struct kernel_image *k)
{
    /* In 0.3.0 the file image is NOT freed: it doubles as the install
     * payload (JAROS_FILE_KERNEL). Call this only if the boot aborts
     * before hand-off. */
    if (k->file)
        gBS->FreePool(k->file);
    k->file = NULL;
    k->file_size = 0;
}
