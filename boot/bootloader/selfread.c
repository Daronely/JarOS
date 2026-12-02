/*
 * JarOS 0.4.2 - Bootloader self-image reading (install payload).
 */
#include "selfread.h"
#include "context.h"
#include "serial.h"


/* read a whole file into a fresh pool buffer (EFI_LOADER_DATA so it
 * survives ExitBootServices and is visible in the memory map) */
static EFI_STATUS read_file(EFI_FILE_PROTOCOL *root, const CHAR16 *path,
                            uint8_t **out, uint64_t *out_size)
{
    static EFI_GUID fileInfoGuid = EFI_FILE_INFO_GUID;

    EFI_FILE_PROTOCOL *file = NULL;
    EFI_STATUS status = root->Open(root, &file, (CHAR16 *)path,
                                   EFI_FILE_MODE_READ, 0);
    if (EFI_ERROR(status) || !file)
        return status ? status : EFI_NOT_FOUND;

    uint8_t infobuf[1024];
    UINTN isize = sizeof(infobuf);
    for (UINTN i = 0; i < sizeof(infobuf); i++)
        infobuf[i] = 0;
    status = file->GetInfo(file, (EFI_GUID *)&fileInfoGuid, &isize, infobuf);
    if (EFI_ERROR(status)) {
        file->Close(file);
        return status;
    }
    EFI_FILE_INFO *info = (EFI_FILE_INFO *)infobuf;
    if (info->FileSize == 0 || info->FileSize > (64u << 20)) {
        file->Close(file);
        return EFI_BAD_BUFFER_SIZE;
    }

    uint8_t *buf = NULL;
    status = gBS->AllocatePool(EFI_LOADER_DATA, (UINTN)info->FileSize,
                               (void **)&buf);
    if (EFI_ERROR(status) || !buf) {
        file->Close(file);
        return status;
    }

    UINTN rd = (UINTN)info->FileSize;
    status = file->Read(file, &rd, buf);
    file->Close(file);
    if (EFI_ERROR(status) || rd != (UINTN)info->FileSize) {
        gBS->FreePool(buf);
        return EFI_LOAD_ERROR;
    }

    *out = buf;
    *out_size = info->FileSize;
    return EFI_SUCCESS;
}

EFI_STATUS boot_file_read(const CHAR16 *path, uint8_t **data, uint64_t *size)
{
    static EFI_GUID sfsGuid = EFI_SIMPLE_FILE_SYSTEM_PROTOCOL_GUID;
    static EFI_GUID liGuid = EFI_LOADED_IMAGE_PROTOCOL_GUID;

    EFI_LOADED_IMAGE_PROTOCOL *li = NULL;
    EFI_STATUS status = gBS->HandleProtocol(gImageHandle, &liGuid, (void **)&li);
    if (EFI_ERROR(status) || !li)
        return EFI_UNSUPPORTED;

    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *sfs = NULL;
    status = gBS->HandleProtocol(li->DeviceHandle, &sfsGuid, (void **)&sfs);
    if (EFI_ERROR(status) || !sfs)
        return EFI_UNSUPPORTED;

    EFI_FILE_PROTOCOL *root = NULL;
    status = sfs->OpenVolume(sfs, &root);
    if (EFI_ERROR(status) || !root)
        return status;

    uint8_t *buf = NULL;
    uint64_t sz = 0;
    status = read_file(root, path,
                       &buf, &sz);
    root->Close(root);
    if (EFI_ERROR(status))
        return status;

    *data = buf;
    *size = sz;
    return EFI_SUCCESS;
}

EFI_STATUS self_read(uint8_t **data, uint64_t *size)
{
    EFI_STATUS status = boot_file_read((const CHAR16 *)L"EFI\\BOOT\\BOOTX64.EFI",
                                       data, size);
    if (EFI_ERROR(status))
        status = boot_file_read((const CHAR16 *)L"BOOTX64.EFI", data, size);
    return status;
}
