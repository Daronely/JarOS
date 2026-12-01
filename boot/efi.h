/*
 * JarOS 0.4.0 - Minimal, self-contained UEFI interface definitions.
 *
 * Everything the JarOS bootloader needs from the UEFI Specification
 * (2.x), written from scratch. No EDK2, no gnu-efi, no external
 * headers. The bootloader is a native PE32+ EFI application.
 */
#ifndef JAROS_EFI_H
#define JAROS_EFI_H

#include <stdint.h>

/* ------------------------------------------------------------------ */
/* Base types                                                          */
/* ------------------------------------------------------------------ */

typedef uint8_t  BOOLEAN;
typedef uint8_t  UINT8;
typedef uint16_t UINT16;
typedef uint32_t UINT32;
typedef uint64_t UINT64;
typedef int8_t   INT8;
typedef int16_t  INT16;
typedef int32_t  INT32;
typedef int64_t  INT64;
typedef uint64_t UINTN;
typedef int64_t  INTN;
typedef uint16_t CHAR16;
typedef char     CHAR8;

typedef uint64_t EFI_STATUS;
typedef void    *EFI_HANDLE;
typedef uint64_t EFI_PHYSICAL_ADDRESS;
typedef uint64_t EFI_VIRTUAL_ADDRESS;
typedef void    *EFI_EVENT;
typedef uint64_t EFI_TPL;
typedef void    *EFI_LBA;
typedef void    *EFI_TASK_PRIORITY;   /* unused, documentation only */

#ifndef NULL
#define NULL ((void *)0)
#endif

#ifndef TRUE
#define TRUE  ((BOOLEAN)1)
#endif
#ifndef FALSE
#define FALSE ((BOOLEAN)0)
#endif

/*
 * The x86-64 UEFI ABI is the Microsoft x64 calling convention.
 * When we compile for a Windows target (clang --target=x86_64-windows)
 * it is the default; otherwise request it explicitly.
 */
#if defined(_WIN32) || defined(__MINGW64__)
#define EFIAPI
#else
#define EFIAPI __attribute__((ms_abi))
#endif

#define EFI_ERROR(Status) ((int64_t)(Status) < 0)

#define EFI_SUCCESS               0x0000000000000000ULL
#define EFI_LOAD_ERROR            0x8000000000000001ULL
#define EFI_INVALID_PARAMETER     0x8000000000000002ULL
#define EFI_UNSUPPORTED           0x8000000000000003ULL
#define EFI_BAD_BUFFER_SIZE       0x8000000000000004ULL
#define EFI_BUFFER_TOO_SMALL      0x8000000000000005ULL
#define EFI_NOT_READY             0x8000000000000006ULL
#define EFI_DEVICE_ERROR          0x8000000000000007ULL
#define EFI_WRITE_PROTECTED       0x8000000000000008ULL
#define EFI_OUT_OF_RESOURCES      0x8000000000000009ULL
#define EFI_VOLUME_CORRUPTED      0x800000000000000AULL
#define EFI_VOLUME_FULL           0x800000000000000BULL
#define EFI_NO_MEDIA              0x800000000000000CULL
#define EFI_MEDIA_CHANGED         0x800000000000000DULL
#define EFI_NOT_FOUND             0x800000000000000EULL
#define EFI_ACCESS_DENIED         0x800000000000000FULL
#define EFI_NO_RESPONSE           0x8000000000000010ULL
#define EFI_NO_MAPPING            0x8000000000000011ULL
#define EFI_TIMEOUT               0x8000000000000012ULL
#define EFI_NOT_STARTED           0x8000000000000013ULL
#define EFI_ALREADY_STARTED       0x8000000000000014ULL
#define EFI_ABORTED               0x8000000000000015ULL
#define EFI_INCOMPATIBLE_VERSION  0x8000000000000019ULL
#define EFI_SECURITY_VIOLATION    0x800000000000001AULL
#define EFI_CRC_ERROR             0x800000000000001BULL
#define EFI_END_OF_MEDIA          0x800000000000001CULL
#define EFI_END_OF_FILE           0x800000000000001EULL
#define EFI_INVALID_LANGUAGE      0x800000000000001FULL

/* ------------------------------------------------------------------ */
/* GUIDs                                                               */
/* ------------------------------------------------------------------ */

typedef struct {
    uint32_t Data1;
    uint16_t Data2;
    uint16_t Data3;
    uint8_t  Data4[8];
} EFI_GUID;

#define EFI_GRAPHICS_OUTPUT_PROTOCOL_GUID \
    { 0x9042a9de, 0x23dc, 0x4a38, \
      { 0x96, 0xfb, 0x7a, 0xde, 0xd0, 0x80, 0x51, 0x6a } }

#define EFI_SIMPLE_FILE_SYSTEM_PROTOCOL_GUID \
    { 0x964e5b22, 0x6459, 0x11d2, \
      { 0x8e, 0x39, 0x00, 0xa0, 0xc9, 0x69, 0x72, 0x3b } }

#define EFI_BLOCK_IO_PROTOCOL_GUID \
    { 0x964e5b21, 0x6459, 0x11d2, \
      { 0x8e, 0x39, 0x00, 0xa0, 0xc9, 0x69, 0x72, 0x3b } }

#define EFI_LOADED_IMAGE_PROTOCOL_GUID \
    { 0x5b1b31a1, 0x9562, 0x11d2, \
      { 0x8e, 0x3f, 0x00, 0xa0, 0xc9, 0x69, 0x72, 0x3b } }

#define EFI_DEVICE_PATH_PROTOCOL_GUID \
    { 0x09576e91, 0x6d3f, 0x11d2, \
      { 0x8e, 0x39, 0x00, 0xa0, 0xc9, 0x69, 0x72, 0x3b } }

#define EFI_ACPI_20_TABLE_GUID \
    { 0x8868e871, 0xe4f1, 0x11d3, \
      { 0xbc, 0x22, 0x00, 0x80, 0xc7, 0x3c, 0x88, 0x81 } }

#define EFI_ACPI_10_TABLE_GUID \
    { 0xeb9d2d30, 0x2f88, 0x11d3, \
      { 0x9a, 0x16, 0x00, 0x90, 0x27, 0x3f, 0xc1, 0x4d } }

#define EFI_GLOBAL_VARIABLE_GUID \
    { 0x8be4df61, 0x93ca, 0x11d2, \
      { 0xaa, 0x0d, 0x00, 0xe0, 0x98, 0x03, 0x2b, 0x8c } }

/* ------------------------------------------------------------------ */
/* Tables                                                              */
/* ------------------------------------------------------------------ */

typedef struct {
    uint64_t Signature;
    uint32_t Revision;
    uint32_t HeaderSize;
    uint32_t CRC32;
    uint32_t Reserved;
} EFI_TABLE_HEADER;

/* ------------------------------------------------------------------ */
/* Memory                                                              */
/* ------------------------------------------------------------------ */

/* EFI memory types (subset we actually inspect) */
#define EFI_RESERVED_MEMORY_TYPE      0
#define EFI_LOADER_CODE               1
#define EFI_LOADER_DATA               2
#define EFI_BOOT_SERVICES_CODE        3
#define EFI_BOOT_SERVICES_DATA        4
#define EFI_RUNTIME_SERVICES_CODE     5
#define EFI_RUNTIME_SERVICES_DATA     6
#define EFI_CONVENTIONAL_MEMORY       7
#define EFI_UNUSABLE_MEMORY           8
#define EFI_ACPI_RECLAIM_MEMORY       9
#define EFI_ACPI_MEMORY_NVS           10
#define EFI_MEMORY_MAPPED_IO          11
#define EFI_MEMORY_MAPPED_IO_PORT_SPACE 12
#define EFI_PAL_CODE                  13
#define EFI_PERSISTENT_MEMORY         14

#define EFI_ALLOCATE_ANY_PAGES  0
#define EFI_ALLOCATE_MAX_PAGES 1
#define EFI_ALLOCATE_ADDRESS   2

/* runtime memory type used for the page pool of loaded images */
#define EFI_MEMORY_OS  0x80000000

typedef struct {
    uint32_t Type;
    uint32_t Pad;
    EFI_PHYSICAL_ADDRESS PhysicalStart;
    EFI_VIRTUAL_ADDRESS  VirtualStart;
    uint64_t             NumberOfPages;
    uint64_t             Attribute;
} EFI_MEMORY_DESCRIPTOR;

#define EFI_MEMORY_UC   0x0000000000000001ULL
#define EFI_MEMORY_WC   0x0000000000000002ULL
#define EFI_MEMORY_WT   0x0000000000000004ULL
#define EFI_MEMORY_WB   0x0000000000000008ULL
#define EFI_MEMORY_UCE  0x0000000000000010ULL
#define EFI_MEMORY_WP   0x0000000000001000ULL
#define EFI_MEMORY_RP   0x0000000000002000ULL
#define EFI_MEMORY_XP   0x0000000000004000ULL
#define EFI_MEMORY_NV   0x0000000000008000ULL
#define EFI_MEMORY_MORE_RELIABLE 0x0000000000010000ULL
#define EFI_MEMORY_RO   0x0000000000020000ULL

/* ------------------------------------------------------------------ */
/* Text output / input                                                 */
/* ------------------------------------------------------------------ */

/* foreground colors */
#define EFI_FG_BLACK      0x00
#define EFI_FG_BLUE       0x01
#define EFI_FG_GREEN      0x02
#define EFI_FG_CYAN       0x03
#define EFI_FG_RED        0x04
#define EFI_FG_MAGENTA    0x05
#define EFI_FG_BROWN      0x06
#define EFI_FG_LIGHTGRAY  0x07
#define EFI_FG_DARKGRAY   0x08
#define EFI_FG_LIGHTBLUE   0x09
#define EFI_FG_LIGHTGREEN  0x0A
#define EFI_FG_LIGHTCYAN  0x0B
#define EFI_FG_LIGHTRED   0x0C
#define EFI_FG_LIGHTMAGENTA 0x0D
#define EFI_FG_YELLOW     0x0E
#define EFI_FG_WHITE      0x0F

/* background colors */
#define EFI_BG_BLACK      0x00
#define EFI_BG_BLUE       0x10
#define EFI_BG_GREEN      0x20
#define EFI_BG_CYAN       0x30
#define EFI_BG_RED        0x40
#define EFI_BG_MAGENTA    0x50
#define EFI_BG_BROWN      0x60
#define EFI_BG_LIGHTGRAY  0x70

#define EFI_TEXT_ATTR(Fg, Bg) ((Fg) | ((Bg) << 4))

typedef struct {
    UINT16 ScanCode;
    CHAR16 UnicodeChar;
} EFI_INPUT_KEY;

typedef struct EFI_SIMPLE_TEXT_INPUT_PROTOCOL EFI_SIMPLE_TEXT_INPUT_PROTOCOL;

typedef EFI_STATUS (EFIAPI *EFI_INPUT_RESET)(
    EFI_SIMPLE_TEXT_INPUT_PROTOCOL *This, BOOLEAN ExtendedVerification);
typedef EFI_STATUS (EFIAPI *EFI_INPUT_READ_KEYSTROKE)(
    EFI_SIMPLE_TEXT_INPUT_PROTOCOL *This, EFI_INPUT_KEY *Key);

struct EFI_SIMPLE_TEXT_INPUT_PROTOCOL {
    EFI_INPUT_RESET           Reset;
    EFI_INPUT_READ_KEYSTROKE  ReadKeyStroke;
    EFI_EVENT                 WaitForKey;
};

typedef struct EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL;

typedef struct {
    INT32 MaxMode;        /* number of modes supported */
    INT32 Mode;           /* current mode */
    INT32 Attribute;      /* current attribute */
    INT32 CursorColumn;
    INT32 CursorRow;
    BOOLEAN CursorVisible;
} EFI_SIMPLE_TEXT_OUTPUT_MODE;

typedef EFI_STATUS (EFIAPI *EFI_TEXT_RESET)(
    EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *This, BOOLEAN ExtendedVerification);
typedef EFI_STATUS (EFIAPI *EFI_TEXT_STRING)(
    EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *This, const CHAR16 *String);
typedef EFI_STATUS (EFIAPI *EFI_TEXT_TEST_STRING)(
    EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *This, const CHAR16 *String);
typedef EFI_STATUS (EFIAPI *EFI_TEXT_QUERY_MODE)(
    EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *This, UINTN ModeNumber,
    UINTN *Columns, UINTN *Rows);
typedef EFI_STATUS (EFIAPI *EFI_TEXT_SET_MODE)(
    EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *This, UINTN ModeNumber);
typedef EFI_STATUS (EFIAPI *EFI_TEXT_SET_ATTRIBUTE)(
    EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *This, UINTN Attribute);
typedef EFI_STATUS (EFIAPI *EFI_TEXT_CLEAR_SCREEN)(
    EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *This);
typedef EFI_STATUS (EFIAPI *EFI_TEXT_SET_CURSOR_POSITION)(
    EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *This, UINTN Column, UINTN Row);
typedef EFI_STATUS (EFIAPI *EFI_TEXT_ENABLE_CURSOR)(
    EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *This, BOOLEAN Enable);

struct EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL {
    EFI_TEXT_RESET               Reset;
    EFI_TEXT_STRING              OutputString;
    EFI_TEXT_TEST_STRING         TestString;
    EFI_TEXT_QUERY_MODE          QueryMode;
    EFI_TEXT_SET_MODE            SetMode;
    EFI_TEXT_SET_ATTRIBUTE       SetAttribute;
    EFI_TEXT_CLEAR_SCREEN        ClearScreen;
    EFI_TEXT_SET_CURSOR_POSITION SetCursorPosition;
    EFI_TEXT_ENABLE_CURSOR       EnableCursor;
    EFI_SIMPLE_TEXT_OUTPUT_MODE *Mode;
};

#define SIMPLE_TEXT_OUTPUT_PROTOCOL_SIGNATURE 0x20545249 /* not part of spec */

/* ------------------------------------------------------------------ */
/* Time (runtime service used before ExitBootServices)                 */
/* ------------------------------------------------------------------ */

typedef struct {
    UINT16 Year;
    UINT8  Month;
    UINT8  Day;
    UINT8  Hour;
    UINT8  Minute;
    UINT8  Second;
    UINT8  Pad1;
    UINT32 Nanosecond;
    INT16  TimeZone;
    UINT8  Daylight;
    UINT8  Pad2;
} EFI_TIME;

typedef struct {
    UINT32 Resolution;
    UINT32 Accuracy;
    BOOLEAN SetsToZero;
} EFI_TIME_CAPABILITIES;

/* ------------------------------------------------------------------ */
/* Boot Services                                                       */
/* ------------------------------------------------------------------ */

typedef EFI_STATUS (EFIAPI *EFI_RAISE_TPL)(EFI_TPL NewTpl);
typedef EFI_TPL    (EFIAPI *EFI_RESTORE_TPL)(EFI_TPL OldTpl);

typedef EFI_STATUS (EFIAPI *EFI_ALLOCATE_PAGES)(
    int AllocType, int MemoryType, UINTN Pages, EFI_PHYSICAL_ADDRESS *Memory);
typedef EFI_STATUS (EFIAPI *EFI_FREE_PAGES)(
    EFI_PHYSICAL_ADDRESS Memory, UINTN Pages);
typedef EFI_STATUS (EFIAPI *EFI_GET_MEMORY_MAP)(
    UINTN *MemoryMapSize, EFI_MEMORY_DESCRIPTOR *MemoryMap,
    UINTN *MapKey, UINTN *DescriptorSize, uint32_t *DescriptorVersion);
typedef EFI_STATUS (EFIAPI *EFI_ALLOCATE_POOL)(
    int PoolType, UINTN Size, void **Buffer);
typedef EFI_STATUS (EFIAPI *EFI_FREE_POOL)(void *Buffer);

typedef EFI_STATUS (EFIAPI *EFI_CREATE_EVENT)(
    uint32_t Type, EFI_TPL NotifyTpl,
    void (EFIAPI *NotifyFunction)(void *), void *NotifyContext, EFI_EVENT *Event);
typedef EFI_STATUS (EFIAPI *EFI_SET_TIMER)(
    EFI_EVENT Event, int Type, uint64_t TriggerTime);
typedef EFI_STATUS (EFIAPI *EFI_WAIT_FOR_EVENT)(
    UINTN NumberOfEvents, EFI_EVENT *Event, UINTN *Index);
typedef EFI_STATUS (EFIAPI *EFI_SIGNAL_EVENT)(EFI_EVENT Event);
typedef EFI_STATUS (EFIAPI *EFI_CLOSE_EVENT)(EFI_EVENT Event);
typedef BOOLEAN    (EFIAPI *EFI_CHECK_EVENT)(EFI_EVENT Event);

typedef EFI_STATUS (EFIAPI *EFI_INSTALL_PROTOCOL_INTERFACE)(
    EFI_HANDLE *Handle, EFI_GUID *Protocol, int InterfaceType, void *Interface);
typedef EFI_STATUS (EFIAPI *EFI_REINSTALL_PROTOCOL_INTERFACE)(
    EFI_HANDLE Handle, EFI_GUID *Protocol, void *OldInterface, void *NewInterface);
typedef EFI_STATUS (EFIAPI *EFI_UNINSTALL_PROTOCOL_INTERFACE)(
    EFI_HANDLE Handle, EFI_GUID *Protocol, void *Interface);
typedef EFI_STATUS (EFIAPI *EFI_HANDLE_PROTOCOL)(
    EFI_HANDLE Handle, EFI_GUID *Protocol, void **Interface);

typedef EFI_STATUS (EFIAPI *EFI_REGISTER_PROTOCOL_NOTIFY)(
    EFI_GUID *Protocol, EFI_EVENT Event, void **Registration);

#define EFI_BY_PROTOCOL 2 /* LocateHandleBuffer search type */

typedef EFI_STATUS (EFIAPI *EFI_LOCATE_HANDLE)(
    int SearchType, EFI_GUID *Protocol, void *SearchKey,
    UINTN BufferSize, EFI_HANDLE *Buffer);
typedef EFI_STATUS (EFIAPI *EFI_LOCATE_DEVICE_PATH)(
    EFI_GUID *Protocol, void **DevicePath, EFI_HANDLE *Device);

typedef EFI_STATUS (EFIAPI *EFI_INSTALL_CONFIGURATION_TABLE)(
    EFI_GUID *Guid, void *Table);

typedef EFI_STATUS (EFIAPI *EFI_EXIT_BOOT_SERVICES)(
    EFI_HANDLE ImageHandle, UINTN MapKey);

typedef EFI_STATUS (EFIAPI *EFI_STALL)(UINTN Microseconds);
typedef EFI_STATUS (EFIAPI *EFI_SET_WATCHDOG_TIMER)(
    UINTN Timeout, uint64_t WatchdogCode, UINTN DataSize, CHAR16 *WatchdogData);

typedef EFI_STATUS (EFIAPI *EFI_CONNECT_CONTROLLER)(
    EFI_HANDLE ControllerHandle, EFI_HANDLE *DriverImageHandle,
    void *RemainingDevicePath, BOOLEAN Recursive);
typedef EFI_STATUS (EFIAPI *EFI_DISCONNECT_CONTROLLER)(
    EFI_HANDLE ControllerHandle, EFI_HANDLE DriverImageHandle, void *RemainingDevicePath);

#define EFI_OPEN_PROTOCOL_BY_HANDLE_PROTOCOL  0x00000001
#define EFI_OPEN_PROTOCOL_GET_PROTOCOL        0x00000002

typedef EFI_STATUS (EFIAPI *EFI_OPEN_PROTOCOL)(
    EFI_HANDLE Handle, EFI_GUID *Protocol, void **Interface,
    EFI_HANDLE AgentHandle, EFI_HANDLE ControllerHandle, uint32_t Attributes);
typedef EFI_STATUS (EFIAPI *EFI_CLOSE_PROTOCOL)(
    EFI_HANDLE Handle, EFI_GUID *Protocol, EFI_HANDLE AgentHandle,
    EFI_HANDLE ControllerHandle);

typedef EFI_STATUS (EFIAPI *EFI_PROTOCOLS_PER_HANDLE)(
    EFI_HANDLE Handle, EFI_GUID ***ProtocolBuffer, UINTN *ProtocolBufferCount);
typedef EFI_STATUS (EFIAPI *EFI_LOCATE_HANDLE_BUFFER)(
    int SearchType, EFI_GUID *Protocol, void *SearchKey,
    UINTN *NoHandles, EFI_HANDLE **Buffer);
typedef EFI_STATUS (EFIAPI *EFI_LOCATE_PROTOCOL)(
    EFI_GUID *Protocol, void *Registration, void **Interface);

typedef EFI_STATUS (EFIAPI *EFI_CALCULATE_CRC32)(
    void *Data, UINTN DataSize, uint32_t *Crc32);

typedef void (EFIAPI *EFI_COPY_MEM)(void *Destination, void *Source, UINTN Length);
typedef void (EFIAPI *EFI_SET_MEM)(void *Buffer, UINT8 Value, UINTN Size);

typedef EFI_STATUS (EFIAPI *EFI_CREATE_EVENT_EX)(
    uint32_t Type, EFI_TPL NotifyTpl,
    void (EFIAPI *NotifyFunction)(void *), void *NotifyContext,
    EFI_GUID *EventGroup, EFI_EVENT *Event);

typedef struct {
    EFI_TABLE_HEADER Hdr;

    EFI_RAISE_TPL  RaiseTPL;
    EFI_RESTORE_TPL RestoreTPL;

    EFI_ALLOCATE_PAGES    AllocatePages;
    EFI_FREE_PAGES        FreePages;
    EFI_GET_MEMORY_MAP    GetMemoryMap;
    EFI_ALLOCATE_POOL     AllocatePool;
    EFI_FREE_POOL         FreePool;

    EFI_CREATE_EVENT   CreateEvent;
    EFI_SET_TIMER      SetTimer;
    EFI_WAIT_FOR_EVENT WaitForEvent;
    EFI_SIGNAL_EVENT   SignalEvent;
    EFI_CLOSE_EVENT    CloseEvent;
    EFI_CHECK_EVENT    CheckEvent;

    EFI_INSTALL_PROTOCOL_INTERFACE    InstallProtocolInterface;
    EFI_REINSTALL_PROTOCOL_INTERFACE  ReinstallProtocolInterface;
    EFI_UNINSTALL_PROTOCOL_INTERFACE UninstallProtocolInterface;
    EFI_HANDLE_PROTOCOL               HandleProtocol;
    void                             *Reserved;
    EFI_REGISTER_PROTOCOL_NOTIFY     RegisterProtocolNotify;
    EFI_LOCATE_HANDLE                LocateHandle;
    EFI_LOCATE_DEVICE_PATH            LocateDevicePath;
    EFI_INSTALL_CONFIGURATION_TABLE   InstallConfigurationTable;

    /* image services (LoadImage/StartImage/Exit/UnloadImage unused) */
    void *LoadImage;
    void *StartImage;
    void *Exit;
    void *UnloadImage;

    EFI_EXIT_BOOT_SERVICES ExitBootServices;

    void *GetNextMonotonicCount;

    EFI_STALL             Stall;
    EFI_SET_WATCHDOG_TIMER SetWatchdogTimer;

    EFI_CONNECT_CONTROLLER    ConnectController;
    EFI_DISCONNECT_CONTROLLER DisconnectController;

    EFI_OPEN_PROTOCOL  OpenProtocol;
    EFI_CLOSE_PROTOCOL CloseProtocol;
    void              *OpenProtocolInformation;

    EFI_PROTOCOLS_PER_HANDLE ProtocolsPerHandle;
    EFI_LOCATE_HANDLE_BUFFER LocateHandleBuffer;
    EFI_LOCATE_PROTOCOL      LocateProtocol;
    void                    *InstallMultipleProtocolInterfaces;
    void                    *UninstallMultipleProtocolInterfaces;

    EFI_CALCULATE_CRC32 CalculateCrc32;

    EFI_COPY_MEM CopyMem;
    EFI_SET_MEM  SetMem;

    EFI_CREATE_EVENT_EX CreateEventEx;
} EFI_BOOT_SERVICES;

/* ------------------------------------------------------------------ */
/* Runtime Services (only what we use)                                 */
/* ------------------------------------------------------------------ */

typedef EFI_STATUS (EFIAPI *EFI_GET_TIME)(
    EFI_TIME *Time, EFI_TIME_CAPABILITIES *Capabilities);

typedef enum {
    EfiResetCold,
    EfiResetWarm,
    EfiResetShutdown,
    EfiResetPlatformSpecific
} EFI_RESET_TYPE;

typedef void (EFIAPI *EFI_RESET_SYSTEM)(
    EFI_RESET_TYPE ResetType, EFI_STATUS ResetStatus,
    UINTN DataSize, void *ResetData);

typedef EFI_STATUS (EFIAPI *EFI_GET_VARIABLE)(
    CHAR16 *VariableName, EFI_GUID *VendorGuid, uint32_t *Attributes,
    UINTN *DataSize, void *Data);

typedef struct {
    EFI_TABLE_HEADER Hdr;

    EFI_GET_TIME GetTime;
    void        *SetTime;
    void        *GetWakeupTime;
    void        *SetWakeupTime;
    void        *SetVirtualAddressMap;
    void        *ConvertPointer;
    EFI_GET_VARIABLE GetVariable;
    void        *GetNextVariableName;
    void        *SetVariable;
    void        *GetNextHighMonotonicCount;
    EFI_RESET_SYSTEM ResetSystem;
    void        *UpdateCapsule;
    void        *QueryCapsuleCapabilities;
    void        *QueryVariableInfo;
} EFI_RUNTIME_SERVICES;

/* ------------------------------------------------------------------ */
/* System Table                                                        */
/* ------------------------------------------------------------------ */

typedef struct {
    EFI_GUID VendorGuid;
    void    *VendorTable;
} EFI_CONFIGURATION_TABLE;

typedef struct {
    EFI_TABLE_HEADER Hdr;

    CHAR16 *FirmwareVendor;
    uint32_t FirmwareRevision;

    EFI_HANDLE ConsoleInHandle;
    EFI_SIMPLE_TEXT_INPUT_PROTOCOL *ConIn;

    EFI_HANDLE ConsoleOutHandle;
    EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *ConOut;

    EFI_HANDLE StandardErrorHandle;
    EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *StdErr;

    EFI_RUNTIME_SERVICES *RuntimeServices;
    EFI_BOOT_SERVICES    *BootServices;

    UINTN NumberOfTableEntries;
    EFI_CONFIGURATION_TABLE *ConfigurationTable;
} EFI_SYSTEM_TABLE;

/* ------------------------------------------------------------------ */
/* Loaded Image Protocol                                               */
/* ------------------------------------------------------------------ */

typedef EFI_STATUS (EFIAPI *EFI_IMAGE_UNLOAD)(EFI_HANDLE ImageHandle);

typedef struct {
    uint32_t Revision;
    EFI_HANDLE ParentHandle;
    EFI_SYSTEM_TABLE *SystemTable;
    EFI_HANDLE DeviceHandle;
    void *FilePath;              /* EFI_DEVICE_PATH_PROTOCOL* */
    void *Reserved;
    uint32_t LoadOptionsSize;
    void *LoadOptions;
    void *ImageBase;              /* PE base of this image */
    uint64_t ImageSize;
    int ImageCodeType;            /* EFI_MEMORY_TYPE */
    int ImageDataType;
    EFI_IMAGE_UNLOAD Unload;
} EFI_LOADED_IMAGE_PROTOCOL;

/* ------------------------------------------------------------------ */
/* Device Path (minimal, for boot-device reporting)                     */
/* ------------------------------------------------------------------ */

typedef struct {
    uint8_t  Type;
    uint8_t  SubType;
    uint16_t Length;              /* total length of this node, bytes */
} EFI_DEVICE_PATH_PROTOCOL_HEADER;

#define EFI_DEV_HW     0x01
#define EFI_DEV_ACPI   0x02
#define EFI_DEV_MSG    0x03
#define EFI_DEV_MEDIA  0x04
#define EFI_DEV_BIOS   0x05
#define EFI_DEV_END    0x7F

#define MEDIA_HD        0x01
#define MEDIA_CDROM      0x02
#define MSG_USB         0x05
#define MSG_SATA        0x12
#define MSG_NVME        0x17

/* ------------------------------------------------------------------ */
/* Graphics Output Protocol                                            */
/* ------------------------------------------------------------------ */

#define PixelRedGreenBlueReserved8BitPerColor     0
#define PixelBlueGreenRedReserved8BitPerColor      1
#define PixelBitMask                              2
#define PixelBltOnly                              3

typedef struct {
    uint32_t RedMask;
    uint32_t GreenMask;
    uint32_t BlueMask;
    uint32_t ReservedMask;
} EFI_PIXEL_BITMASK;

typedef struct {
    uint32_t Version;
    uint32_t HorizontalResolution;
    uint32_t VerticalResolution;
    int32_t  PixelFormat;          /* enum above */
    EFI_PIXEL_BITMASK PixelInformation;
    uint32_t PixelsPerScanLine;
} EFI_GRAPHICS_OUTPUT_MODE_INFORMATION;

typedef struct {
    uint32_t MaxMode;
    uint32_t Mode;
    EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *Info;
    uint64_t SizeOfInfo;
    EFI_PHYSICAL_ADDRESS FrameBufferBase;
    uint64_t FrameBufferSize;
} EFI_GRAPHICS_OUTPUT_PROTOCOL_MODE;

typedef EFI_STATUS (EFIAPI *EFI_GRAPHICS_OUTPUT_PROTOCOL_QUERY_MODE)(
    void *This, uint32_t ModeNumber, uint64_t *SizeOfInfo,
    EFI_GRAPHICS_OUTPUT_MODE_INFORMATION **Info);
typedef EFI_STATUS (EFIAPI *EFI_GRAPHICS_OUTPUT_PROTOCOL_SET_MODE)(
    void *This, uint32_t ModeNumber);

typedef struct {
    EFI_GRAPHICS_OUTPUT_PROTOCOL_QUERY_MODE QueryMode;
    EFI_GRAPHICS_OUTPUT_PROTOCOL_SET_MODE   SetMode;
    void *Blt;                     /* unused */
    EFI_GRAPHICS_OUTPUT_PROTOCOL_MODE *Mode;
} EFI_GRAPHICS_OUTPUT_PROTOCOL;

/* ------------------------------------------------------------------ */
/* Block I/O Protocol (read-only reporting)                             */
/* ------------------------------------------------------------------ */

typedef struct {
    uint32_t MediaId;
    BOOLEAN RemovableMedia;
    BOOLEAN MediaPresent;
    BOOLEAN LogicalPartition;
    BOOLEAN ReadOnly;
    BOOLEAN WriteCaching;
    uint32_t BlockSize;
    uint32_t IoAlign;
    uint64_t LastBlock;            /* last LBA */
} EFI_BLOCK_IO_MEDIA;

typedef EFI_STATUS (EFIAPI *EFI_BLOCK_RESET)(
    void *This, BOOLEAN ExtendedVerification);
typedef EFI_STATUS (EFIAPI *EFI_BLOCK_READ)(
    void *This, uint32_t MediaId, uint64_t LBA, UINTN BufferSize, void *Buffer);

typedef struct {
    uint64_t Revision;
    EFI_BLOCK_IO_MEDIA *Media;
    EFI_BLOCK_RESET Reset;
    EFI_BLOCK_READ ReadBlocks;
    void *WriteBlocks;
    void *FlushBlocks;
} EFI_BLOCK_IO_PROTOCOL;

/* ------------------------------------------------------------------ */
/* Simple File System Protocol                                         */
/* ------------------------------------------------------------------ */

#define EFI_FILE_MODE_READ 0x0000000000000001ULL

typedef struct _EFI_FILE_PROTOCOL EFI_FILE_PROTOCOL;

typedef EFI_STATUS (EFIAPI *EFI_FILE_OPEN)(
    EFI_FILE_PROTOCOL *This, EFI_FILE_PROTOCOL **NewHandle,
    CHAR16 *FileName, uint64_t OpenMode, uint64_t Attributes);
typedef EFI_STATUS (EFIAPI *EFI_FILE_CLOSE)(EFI_FILE_PROTOCOL *This);
typedef EFI_STATUS (EFIAPI *EFI_FILE_DELETE)(EFI_FILE_PROTOCOL *This);
typedef EFI_STATUS (EFIAPI *EFI_FILE_READ)(
    EFI_FILE_PROTOCOL *This, UINTN *BufferSize, void *Buffer);
typedef EFI_STATUS (EFIAPI *EFI_FILE_WRITE)(
    EFI_FILE_PROTOCOL *This, UINTN *BufferSize, void *Buffer);
typedef EFI_STATUS (EFIAPI *EFI_FILE_GET_POSITION)(
    EFI_FILE_PROTOCOL *This, uint64_t *Position);
typedef EFI_STATUS (EFIAPI *EFI_FILE_SET_POSITION)(
    EFI_FILE_PROTOCOL *This, uint64_t Position);
typedef EFI_STATUS (EFIAPI *EFI_FILE_GET_INFO)(
    EFI_FILE_PROTOCOL *This, EFI_GUID *InformationType, UINTN *BufferSize,
    void *Buffer);
typedef EFI_STATUS (EFIAPI *EFI_FILE_SET_INFO)(
    EFI_FILE_PROTOCOL *This, EFI_GUID *InformationType, UINTN BufferSize,
    void *Buffer);
typedef EFI_STATUS (EFIAPI *EFI_FILE_FLUSH)(EFI_FILE_PROTOCOL *This);

struct _EFI_FILE_PROTOCOL {
    uint64_t Revision;
    EFI_FILE_OPEN    Open;
    EFI_FILE_CLOSE   Close;
    EFI_FILE_DELETE  Delete;
    EFI_FILE_READ    Read;
    EFI_FILE_WRITE   Write;
    EFI_FILE_GET_POSITION GetPosition;
    EFI_FILE_SET_POSITION SetPosition;
    EFI_FILE_GET_INFO GetInfo;
    EFI_FILE_SET_INFO SetInfo;
    EFI_FILE_FLUSH    Flush;
};

typedef EFI_STATUS (EFIAPI *EFI_SIMPLE_FILE_SYSTEM_OPEN_VOLUME)(
    void *This, EFI_FILE_PROTOCOL **Root);

typedef struct {
    uint64_t Revision;
    EFI_SIMPLE_FILE_SYSTEM_OPEN_VOLUME OpenVolume;
} EFI_SIMPLE_FILE_SYSTEM_PROTOCOL;

/* EFI_FILE_INFO GUID, for GetInfo(FileSize) */
#define EFI_FILE_INFO_GUID \
    { 0x09576e92, 0x6d3f, 0x11d2, \
      { 0x8e, 0x39, 0x00, 0xa0, 0xc9, 0x69, 0x72, 0x3b } }

typedef struct {
    uint64_t Size;
    uint64_t FileSize;
    uint64_t PhysicalSize;
    EFI_TIME CreateTime;
    EFI_TIME LastAccessTime;
    EFI_TIME ModificationTime;
    uint64_t Attribute;
    CHAR16 FileName[1];
} EFI_FILE_INFO;

#endif /* JAROS_EFI_H */
