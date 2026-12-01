/*
 * JarOS 0.4.0 - Bootloader hardware detection.
 *
 * Every value below is read from the actual firmware/hardware:
 *   - EFI revision and vendor from the EFI System Table
 *   - Secure Boot state from the SecureBoot EFI global variable
 *   - framebuffer geometry from the Graphics Output Protocol
 *   - block devices via the Block I/O protocol
 *   - ACPI RSDP pointer from the EFI configuration table
 */
#include "hwinfo.h"
#include "context.h"
#include "serial.h"
#include "util.h"
#include "jaros/boot_protocol.h"

/* ---- helpers ------------------------------------------------------ */

static EFI_GUID gEfiGraphicsOutputProtocolGuid = EFI_GRAPHICS_OUTPUT_PROTOCOL_GUID;
static EFI_GUID gEfiBlockIoProtocolGuid = EFI_BLOCK_IO_PROTOCOL_GUID;
static EFI_GUID gEfiDevicePathProtocolGuid = EFI_DEVICE_PATH_PROTOCOL_GUID;
static EFI_GUID gEfiAcpi20TableGuid = EFI_ACPI_20_TABLE_GUID;
static EFI_GUID gEfiAcpi10TableGuid = EFI_ACPI_10_TABLE_GUID;
static EFI_GUID gEfiGlobalVariableGuid = EFI_GLOBAL_VARIABLE_GUID;

/* ---- firmware ------------------------------------------------------ */

static void detect_firmware(struct hw_info *hw)
{
    hw->efi_revision = gST->Hdr.Revision;
    bl_copy_utf16_ascii(gST->FirmwareVendor, hw->fw_vendor, sizeof(hw->fw_vendor));
}

static void detect_secure_boot(struct hw_info *hw)
{
    uint8_t value = 0;
    UINTN size = sizeof(value);
    uint32_t attrs = 0;

    hw->secure_boot = 2;  /* unknown */
    EFI_STATUS s = gRT->GetVariable(L"SecureBoot", &gEfiGlobalVariableGuid,
                                    &attrs, &size, &value);
    if (!EFI_ERROR(s) && size == sizeof(value))
        hw->secure_boot = value ? 1 : 0;
}

static void detect_time(struct hw_info *hw)
{
    EFI_TIME t;
    for (int i = 0; i < (int)sizeof(t); i++)
        ((uint8_t *)&t)[i] = 0;
    EFI_STATUS s = gRT->GetTime(&t, (EFI_TIME_CAPABILITIES *)0);
    hw->time_valid = FALSE;
    if (!EFI_ERROR(s) && t.Year >= 2000 && t.Year <= 2099 &&
        t.Month >= 1 && t.Month <= 12 && t.Day >= 1 && t.Day <= 31) {
        hw->boot_time = t;
        hw->time_valid = TRUE;
    }
}

/* ---- graphics ------------------------------------------------------- */

const char *hwinfo_gfx_format_name(uint32_t fmt)
{
    switch (fmt) {
    case JAROS_FB_RGBX: return "RGBx32";
    case JAROS_FB_BGRX: return "BGRx32";
    case JAROS_FB_MASK: return "Masked32";
    default: return "Invalid";
    }
}

static BOOLEAN mode_ok(const EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *info)
{
    return info->PixelFormat == PixelRedGreenBlueReserved8BitPerColor ||
           info->PixelFormat == PixelBlueGreenRedReserved8BitPerColor;
}

static void gfx_read_mode(EFI_GRAPHICS_OUTPUT_PROTOCOL *gop, uint32_t mode,
                          struct graphics_info *g)
{
    uint64_t info_size = 0;
    EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *info = NULL;
    EFI_STATUS s = gop->QueryMode(gop, mode, &info_size, &info);
    if (EFI_ERROR(s) || !info)
        return;

    g->mode = mode;
    g->width = info->HorizontalResolution;
    g->height = info->VerticalResolution;
    g->pitch = info->PixelsPerScanLine * 4;
    g->bpp = 32;

    switch (info->PixelFormat) {
    case PixelRedGreenBlueReserved8BitPerColor:
        g->format = JAROS_FB_RGBX;
        g->rmask = 0x000000FF;
        g->gmask = 0x0000FF00;
        g->bmask = 0x00FF0000;
        break;
    case PixelBlueGreenRedReserved8BitPerColor:
        g->format = JAROS_FB_BGRX;
        g->rmask = 0x00FF0000;
        g->gmask = 0x0000FF00;
        g->bmask = 0x000000FF;
        break;
    case PixelBitMask:
        g->format = JAROS_FB_MASK;
        g->rmask = info->PixelInformation.RedMask;
        g->gmask = info->PixelInformation.GreenMask;
        g->bmask = info->PixelInformation.BlueMask;
        break;
    default:
        g->format = 0xFFFFFFFF;  /* mark unsupported (BltOnly) */
        break;
    }
    g->fb_addr = gop->Mode->FrameBufferBase;
    g->fb_size = gop->Mode->FrameBufferSize;
}

EFI_STATUS hwinfo_init_graphics(struct hw_info *hw)
{
    EFI_GRAPHICS_OUTPUT_PROTOCOL *gop = NULL;
    EFI_STATUS s = gBS->LocateProtocol(&gEfiGraphicsOutputProtocolGuid,
                                       NULL, (void **)&gop);
    if (EFI_ERROR(s) || !gop)
        return s ? s : EFI_NOT_FOUND;

    struct graphics_info *g = &hw->gfx;
    g->available = TRUE;

    /* Preferred target: 1024x768x32. Fall back to the current mode if it
     * is already a sane direct-access mode, else scan for anything
     * >= 640x480. */
    EFI_STATUS best_status = EFI_NOT_FOUND;
    int chosen = -1;

    for (uint32_t m = 0; m < gop->Mode->MaxMode && chosen < 0; m++) {
        uint64_t isz = 0;
        EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *info = NULL;
        if (!EFI_ERROR(gop->QueryMode(gop, m, &isz, &info)) && info &&
            mode_ok(info) && info->HorizontalResolution == 1024 &&
            info->VerticalResolution == 768)
            chosen = (int)m;
    }
    if (chosen < 0) {
        /* keep current mode if it is direct access */
        uint64_t isz = 0;
        EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *info = NULL;
        if (!EFI_ERROR(gop->QueryMode(gop, (uint32_t)gop->Mode->Mode,
                                      &isz, &info)) &&
            info && mode_ok(info) &&
            info->HorizontalResolution >= 640 &&
            info->HorizontalResolution <= 1920 &&
            info->VerticalResolution >= 400) {
            chosen = (int)gop->Mode->Mode;
        }
    }
    if (chosen < 0) {
        /* any direct-access mode >= 640x480 */
        for (uint32_t m = 0; m < gop->Mode->MaxMode && chosen < 0; m++) {
            uint64_t isz = 0;
            EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *info = NULL;
            if (!EFI_ERROR(gop->QueryMode(gop, m, &isz, &info)) && info &&
                mode_ok(info) && info->HorizontalResolution >= 640 &&
                info->VerticalResolution >= 400)
                chosen = (int)m;
        }
    }
    if (chosen < 0)
        return EFI_UNSUPPORTED;

    if (chosen != (int)gop->Mode->Mode)
        best_status = gop->SetMode(gop, (uint32_t)chosen);
    else
        best_status = EFI_SUCCESS;

    gfx_read_mode(gop, (uint32_t)chosen, g);

    /* sanity: masked formats must be 8-8-8 within 32bpp */
    if (g->format == 0xFFFFFFFF)
        return EFI_UNSUPPORTED;

    return best_status;
}

/* ---- storage / boot device ------------------------------------------- */

static void describe_device_path(void *dp, char *out, int outsz)
{
    /* Walk the EFI device path of the boot device and build a short,
     * honest description of what it is attached through. */
    uint8_t *p = (uint8_t *)dp;
    int o = 0;
    if (outsz > 0) out[0] = 0;
    if (!p) return;

    for (int iter = 0; iter < 16; iter++) {
        EFI_DEVICE_PATH_PROTOCOL_HEADER *h =
            (EFI_DEVICE_PATH_PROTOCOL_HEADER *)p;
        if (h->Type == EFI_DEV_END || h->Length < 4)
            break;

        const char *add = NULL;
        if (h->Type == EFI_DEV_MEDIA && h->SubType == MEDIA_CDROM)
            add = "CD-ROM (El Torito)";
        else if (h->Type == EFI_DEV_MEDIA && h->SubType == MEDIA_HD)
            add = "Hard Disk Partition";
        else if (h->Type == EFI_DEV_MSG && h->SubType == MSG_USB)
            add = "USB";
        else if (h->Type == EFI_DEV_MSG && h->SubType == MSG_SATA)
            add = "SATA";
        else if (h->Type == EFI_DEV_MSG && h->SubType == MSG_NVME)
            add = "NVMe";
        else if (h->Type == EFI_DEV_ACPI)
            add = "PNP";

        if (add && o < outsz - 1) {
            if (o > 0 && o < outsz - 1)
                out[o++] = '/';
            while (*add && o < outsz - 1)
                out[o++] = *add++;
            out[o] = 0;
        }
        p += h->Length;
    }
}

static void copy_str(char *dst, const char *src, int max)
{
    int i;
    for (i = 0; i < max - 1 && src[i]; i++)
        dst[i] = src[i];
    dst[i] = 0;
}

static void detect_storage(struct hw_info *hw, EFI_LOADED_IMAGE_PROTOCOL *li)
{
    EFI_HANDLE *handles = NULL;
    UINTN count = 0;

    EFI_STATUS s = gBS->LocateHandleBuffer(EFI_BY_PROTOCOL,
                                            &gEfiBlockIoProtocolGuid, NULL,
                                            &count, &handles);
    hw->block_io_devices = EFI_ERROR(s) ? 0 : (uint32_t)count;

    EFI_BLOCK_IO_PROTOCOL *bio = NULL;
    if (!EFI_ERROR(gBS->HandleProtocol(li->DeviceHandle,
                                       &gEfiBlockIoProtocolGuid,
                                       (void **)&bio)) && bio && bio->Media) {
        hw->boot_block_size = bio->Media->BlockSize;
        hw->boot_last_lba = bio->Media->LastBlock;

        void *dp = NULL;
        if (!EFI_ERROR(gBS->HandleProtocol(li->DeviceHandle,
                                           &gEfiDevicePathProtocolGuid,
                                           &dp)) && dp) {
            char desc[96];
            describe_device_path(dp, desc, sizeof(desc));
            if (!desc[0])
                copy_str(desc, bio->Media->RemovableMedia
                           ? "Removable media" : "Fixed media", sizeof(desc));
            copy_str(hw->boot_dev_desc, desc, sizeof(hw->boot_dev_desc));
        } else {
            copy_str(hw->boot_dev_desc, "UEFI Block Device",
                     sizeof(hw->boot_dev_desc));
        }
    } else {
        copy_str(hw->boot_dev_desc, "Not a Block I/O device",
                 sizeof(hw->boot_dev_desc));
    }

    if (handles)
        gBS->FreePool(handles);
}

/* ---- ACPI ------------------------------------------------------------ */

static void detect_acpi(struct hw_info *hw)
{
    hw->rsdp_addr = 0;
    hw->rsdp_v2 = FALSE;
    for (UINTN i = 0; i < gST->NumberOfTableEntries; i++) {
        EFI_CONFIGURATION_TABLE *ct = &gST->ConfigurationTable[i];
        int is_v2 = ct->VendorGuid.Data1 == gEfiAcpi20TableGuid.Data1 &&
                    ct->VendorGuid.Data2 == gEfiAcpi20TableGuid.Data2 &&
                    ct->VendorGuid.Data3 == gEfiAcpi20TableGuid.Data3;
        int is_v1 = ct->VendorGuid.Data1 == gEfiAcpi10TableGuid.Data1 &&
                    ct->VendorGuid.Data2 == gEfiAcpi10TableGuid.Data2 &&
                    ct->VendorGuid.Data3 == gEfiAcpi10TableGuid.Data3;
        if ((is_v2 || is_v1) && ct->VendorTable) {
            hw->rsdp_addr = (EFI_PHYSICAL_ADDRESS)(uintptr_t)ct->VendorTable;
            hw->rsdp_v2 = is_v2 ? TRUE : FALSE;
            if (is_v2)
                break;
        }
    }
    /* validate signature "RSD PTR " */
    if (hw->rsdp_addr) {
        const char *sig = (const char *)(uintptr_t)hw->rsdp_addr;
        if (sig[0] != 'R' || sig[1] != 'S' || sig[2] != 'D' ||
            sig[3] != ' ' || sig[4] != 'P' || sig[5] != 'T' ||
            sig[6] != 'R' || sig[7] != ' ') {
            hw->rsdp_addr = 0;
            hw->rsdp_v2 = FALSE;
        }
    }
}

/* ---- top level -------------------------------------------------------- */

void hwinfo_detect(struct hw_info *hw, EFI_LOADED_IMAGE_PROTOCOL *li)
{
    for (int i = 0; i < (int)sizeof(*hw); i++)
        ((uint8_t *)hw)[i] = 0;

    detect_firmware(hw);
    detect_secure_boot(hw);
    detect_time(hw);
    detect_acpi(hw);

    /* graphics availability probe (mode selection happens later, as a
     * visible boot step) */
    EFI_GRAPHICS_OUTPUT_PROTOCOL *gop = NULL;
    if (!EFI_ERROR(gBS->LocateProtocol(&gEfiGraphicsOutputProtocolGuid,
                                       NULL, (void **)&gop)) && gop) {
        hw->gfx.available = TRUE;
        gfx_read_mode(gop, (uint32_t)gop->Mode->Mode, &hw->gfx);
        if (hw->gfx.format == 0xFFFFFFFF)
            hw->gfx.available = FALSE;
    }

    detect_storage(hw, li);
}
