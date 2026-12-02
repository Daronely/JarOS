; ---------------------------------------------------------------------------
; JarOS 0.4.1 - BIOS boot stage 2 (real mode + unreal mode + PM entry)
;
; Loaded by stage 1 at 0x9000 (DS = 0) from the reserved sectors of the
; JarOS FAT16 boot volume - either the El Torito emulated 2.88 MB floppy
; or an installed hard disk.
;
; Addressing model:
;   - unreal mode: DS/ES/FS/GS/SS carry a 4 GiB limit while CR0.PE stays
;     0, so all memory below 4 GiB is touched with plain 32-bit
;     addressing (NASM emits the 67/66 prefixes automatically in bits 16)
;   - every BIOS service call gets a real seg:off pair in ES:DI / ES:BX
;     (ES is reloaded per call and restored afterwards)
;
; Collected facts go into `ctx` (mirrored by boot/bios/bios_ctx.h);
; after entering long mode the 64-bit C finisher stage2_main.c loads
; the kernel ELF, assembles struct jaros_boot_info and jumps to the
; kernel with the documented protocol (RDI = boot info, IF = 0).
; ---------------------------------------------------------------------------
ORGVAL equ 0x9000

; ---- fixed layout constants (keep in sync with bios_ctx.h) -------------
CTX_LIN        equ 0x7A00           ; struct bios_ctx (below 0x10000)
BOOTX64_LIN    equ 0x20000          ; BOOTX64.EFI image buffer
KERNEL_LIN     equ 0x30000          ; KERNEL.ELF image buffer
STAGE2_LIN     equ 0x60000          ; STAGE2.BIN copy
MBRCODE_LIN    equ 0x64000          ; MBRCODE.BIN copy
ROOTDIR_LIN    equ 0x48000          ; FAT16 root directory
EFIDIR_LIN     equ 0x4C000          ; EFI directory
BOOTDIR_LIN    equ 0x4D000          ; EFI/BOOT directory
VBS_LIN        equ 0x4E000          ; volume boot sector temp
E820_LIN       equ 0x4E200          ; E820 entries (24 B each)
FATTMP_LIN     equ 0x4EE00          ; one FAT sector temp
VBEINFO_LIN    equ 0x4F000          ; VBE info block
VBEMODE_LIN    equ 0x4F300          ; VBE mode info block
UGDT_LIN       equ 0x7B00           ; unreal-mode GDT (DS < 0x10000!)
PML4_LIN       equ 0x50000
PDP_LIN        equ 0x51000
PD_LIN         equ 0x52000          ; 2 MB fallback: four PD tables
GDT_LIN        equ 0x58000
PM_STACK       equ 0x78000          ; long-mode stack (used in pm32/pm64)
RM_STACK       equ 0xF000           ; real-mode stack (16-bit SP!)

; ---- ctx field offsets (mirror struct bios_ctx in bios_ctx.h) ----------
CTX_part_start    equ 0
CTX_drive         equ 4
CTX_mode_floppy   equ 8
CTX_e820_count    equ 12
CTX_e820_addr     equ 16
CTX_rsdp_addr     equ 24
CTX_rtc_century   equ 32
CTX_rtc_year      equ 33
CTX_rtc_month     equ 34
CTX_rtc_day       equ 35
CTX_rtc_hour      equ 36
CTX_rtc_minute    equ 37
CTX_rtc_second    equ 38
CTX_rtc_dst       equ 39
CTX_vbe_ok        equ 40
CTX_fb_addr       equ 44
CTX_fb_pitch      equ 48
CTX_fb_w          equ 52
CTX_fb_h          equ 56
CTX_feat_edx1     equ 60
CTX_feat_ecx1     equ 64
CTX_feat_edx81    equ 68
CTX_logical       equ 72
CTX_vendor        equ 76            ; 16 bytes
CTX_brand         equ 92            ; 49 bytes
CTX_cpuid1_eax    equ 144
CTX_bootx64_addr  equ 148
CTX_bootx64_size  equ 152
CTX_kernel_addr   equ 156
CTX_kernel_size   equ 160
CTX_stage2_addr   equ 164
CTX_stage2_size   equ 168
CTX_mbrcode_addr  equ 172
CTX_mbrcode_size  equ 176
CTX_files_present equ 180

%define FLG_BOOTX64  1
%define FLG_KERNEL   2
%define FLG_STAGE2   4
%define FLG_MBRCODE  8

; 2.88 MB floppy geometry
FLP_SPT   equ 36
FLP_HEADS equ 2

BITS 16
; placement (org 0x9000) is set by stage2.ld

; the 64-bit C finisher (stage2_main.c, linked after this file)
extern stage2_main_c
extern __bss_start
extern __bss_end
global start

; everything in this object lands in .text.start so the linker keeps the
; 16-bit entry (and the signature word) at 0x9000, ahead of the C finisher
section .text.start

; stage1d performs a soft signature check on this word
    dw 0x4A4F

; ===========================================================================
; entry
; ===========================================================================
start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov fs, ax
    mov sp, RM_STACK                ; 16-bit SP: 0x78000 would truncate!
    sti
    cld

    mov si, banner
    call puts

    call unreal_mode               ; DS/ES/FS/GS/SS span 4 GiB now

    ; ---- handoff from stage 1 -------------------------------------------
    a32 mov eax, [fs:0x500]
    a32 mov [fs:CTX_LIN + CTX_part_start], eax
    a32 movzx eax, byte [fs:0x504]
    a32 mov [fs:CTX_LIN + CTX_drive], eax
    test eax, eax
    jz .floppy
    a32 mov dword [fs:CTX_LIN + CTX_mode_floppy], 0
    jmp .modedone
.floppy:
    a32 mov dword [fs:CTX_LIN + CTX_mode_floppy], 1
.modedone:

    ; ---- RTC wall clock --------------------------------------------------
    mov si, msg_rtc
    call puts
    mov ah, 0x02                    ; time: CH CL DH DL = h m s dst
    call prepare_bios_ds
    int 0x1A
    call restore_flat_ds
    jc .rtc_done                    ; carry first - xor clears CF
    call restore_flat_ds
    a32 mov [fs:CTX_LIN + CTX_rtc_hour], ch
    a32 mov [fs:CTX_LIN + CTX_rtc_minute], cl
    a32 mov [fs:CTX_LIN + CTX_rtc_second], dh
    a32 mov [fs:CTX_LIN + CTX_rtc_dst], dl
    mov ah, 0x04                    ; date: CH CL DH DL = c y m d
    call prepare_bios_ds
    int 0x1A
    call restore_flat_ds
    jc .rtc_done
    call restore_flat_ds
    a32 mov [fs:CTX_LIN + CTX_rtc_century], ch
    a32 mov [fs:CTX_LIN + CTX_rtc_year], cl
    a32 mov [fs:CTX_LIN + CTX_rtc_month], dh
    a32 mov [fs:CTX_LIN + CTX_rtc_day], dl
.rtc_done:

    ; ---- E820 memory map -------------------------------------------------
    mov si, msg_e820
    call puts
    call collect_e820

    ; ---- ACPI RSDP scan ----------------------------------------------------
    mov si, msg_rsdp
    call puts
    call find_rsdp                  ; -> EAX = physical address or 0
    a32 mov [fs:CTX_LIN + CTX_rsdp_addr], eax

    ; ---- VBE linear framebuffer --------------------------------------------
    mov si, msg_vbe
    call puts
    call vbe_setup                  ; CY on total failure

    ; ---- CPUID snapshot ------------------------------------------------------
    call cpuid_fill

    ; ---- read the boot volume (FAT16) ------------------------------------------
    mov si, msg_volume
    call puts
    call volume_read

    ; ---- enter protected mode ---------------------------------------------------
    mov si, msg_pm
    call puts
    cli
    call build_gdt_pages
    a32 lgdt [fs:gdtr]
    mov eax, cr0
    or eax, 1                       ; CR0.PE
    mov cr0, eax
    jmp 0x08:pm32

; ---------------------------------------------------------------------------
; 32-bit protected mode (selectors: 0x08 code32, 0x10 data, 0x18 code64)
; ---------------------------------------------------------------------------
BITS 32
pm32:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov fs, ax
    mov gs, ax
    mov esp, PM_STACK
    ; zero the C finisher's .bss (nobody else does it on this path)
    mov edi, __bss_start
    mov ecx, __bss_end
    sub ecx, edi
    add ecx, 3
    shr ecx, 2
    xor eax, eax
    cld
    rep stosd
    mov eax, cr4
    or eax, 0x20                    ; CR4.PAE
    mov cr4, eax
    mov eax, PML4_LIN
    mov cr3, eax
    mov ecx, 0xC0000080             ; IA32_EFER
    rdmsr
    or ah, 1                        ; LME (bit 8)
    wrmsr
    mov eax, cr0
    or eax, 0x80000000              ; CR0.PG
    mov cr0, eax
    jmp 0x18:pm64

; ---------------------------------------------------------------------------
; 64-bit long mode -> C finisher
; ---------------------------------------------------------------------------
BITS 64
pm64:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov fs, ax
    mov gs, ax
    mov rsp, PM_STACK
    mov rdi, CTX_LIN                ; struct bios_ctx *
    mov rax, stage2_main_c
    call rax
.halt:
    cli
    hlt
    jmp .halt

; ===========================================================================
; unreal mode: 4 GiB segment limits while CR0.PE stays 0
; ===========================================================================
BITS 16
unreal_mode:
    cli
    ; tiny GDT at UGDT_LIN: null (0x00), flat code32 (0x08), flat data (0x10),
    ; 16-bit code (0x18). The 0x18 descriptor has D=0: it is the ONLY safe
    ; way back to real mode - a far jump to CS=0 while the cached CS still
    ; carries B=1 leaves QEMU decoding the 16-bit code as 32-bit
    ; instructions (observed live: `66 a1 0005` consumed 6 bytes).
    a32 mov dword [fs:UGDT_LIN], 0
    a32 mov dword [fs:UGDT_LIN + 4], 0
    a32 mov dword [fs:UGDT_LIN + 8], 0xFFFF
    a32 mov dword [fs:UGDT_LIN + 12], 0x00CF9A00       ; flat code32
    a32 mov dword [fs:UGDT_LIN + 16], 0xFFFF
    a32 mov dword [fs:UGDT_LIN + 20], 0x00CF9300       ; flat data
    a32 mov dword [fs:UGDT_LIN + 24], 0xFFFF
    a32 mov dword [fs:UGDT_LIN + 28], 0x00009A00       ; 16-bit code, D=0, base 0
    a32 mov word [fs:ugdtr], 31
    a32 mov dword [fs:ugdtr + 2], UGDT_LIN
    a32 lgdt [fs:ugdtr]
    mov eax, cr0
    or eax, 1                       ; PE on, briefly
    mov cr0, eax
    jmp 0x08:uflush                 ; far jump forces the descriptor load
BITS 32
uflush:
    mov ax, 0x10                    ; flat 4 GiB data descriptor
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    ; SS stays a REAL-mode segment (base 0, 64 KiB limit): BIOS interrupt
    ; handlers assume a classic 16-bit stack environment; a flat 4 GiB SS
    ; derails their push/pop bookkeeping (observed live on SeaBIOS).
    ; switch to the D=0 16-bit code segment FIRST - the decode becomes
    ; 16-bit while PE is still on - and only then leave protected mode.
    jmp 0x0018:stub16
BITS 16
stub16:
    mov eax, cr0
    and eax, 0xFFFFFFFE             ; back to real mode
    mov cr0, eax
    ; CS value is now 0x18 (base 0x180 as a real-mode segment!) - the far
    ; jump is the very next instruction and re-arms CS=0 immediately.
    jmp 0x0000:ureal
ureal:
    xor ax, ax
    mov ds, ax
    mov es, ax
    sti
    ret
; the segment registers keep their cached 4 GiB limits afterwards; every
; BIOS call reloads ES with a real segment and restores it afterwards.

; ===========================================================================
; BIOS helpers
; ===========================================================================
; boot progress output: BIOS teletype only in real mode (the kernel's
; own serial driver handles COM1 after hand-off)
puts:                               ; SI = ASCIIZ (linear, < 0x10000)
.l:
    fs lodsb
    test al, al
    jz .done
    call putc
    jmp .l
.done:
    ret

putc:
    push bx
    push ax
    push ds
    mov bx, 0x0007
    mov ah, 0x0E
    call prepare_bios_ds
    int 0x10
    call restore_flat_ds
    pop ds
    pop ax
    pop bx
    call restore_flat_ds
    ret

; ---- collect_e820 ------------------------------------------------------------
; the BIOS may clobber every register around int 15h: the buffer pointer
; and the continuation value live in memory and are rebuilt before every
; call, and DS is re-armed after each call (carry is consumed first).
prepare_bios_ds:
    push ax
    mov ax, 0
    mov ds, ax
    mov fs, ax
    mov gs, ax
    pop ax
    ret

restore_flat_ds:
    pushf
    push eax
    xor ax, ax
    mov ds, ax
    mov fs, ax
    call unreal_mode
    pop eax
    popf
    ret

collect_e820:
    push es
    push di
    push ebx
    a32 mov word [fs:e820_count], 0
    a32 mov dword [fs:e820_ebx], 0         ; continuation value
    a32 mov word [fs:e820_di], 0
.loop:
    mov ax, E820_LIN >> 4           ; real segment for the BIOS call
    mov es, ax
    a32 mov di, [fs:e820_di]
    a32 mov ebx, [fs:e820_ebx]
    mov edx, 0x534D4150             ; 'SMAP'
    mov eax, 0xE820
    mov ecx, 24
    call prepare_bios_ds
    int 0x15
    call restore_flat_ds
    jc .done
    cmp eax, 0x534D4150
    jne .done
    call restore_flat_ds
    a32 mov [fs:e820_ebx], ebx             ; save the continuation FIRST
    a32 inc word [fs:e820_count]
    a32 cmp word [fs:e820_count], 128
    jae .done
    a32 add word [fs:e820_di], 24
    a32 cmp dword [fs:e820_ebx], 0
    jne .loop
.done:
    call restore_flat_ds
    a32 movzx eax, word [fs:e820_count]
    a32 mov [fs:CTX_LIN + CTX_e820_count], eax
    a32 mov dword [fs:CTX_LIN + CTX_e820_addr], E820_LIN
    pop ebx
    pop di
    pop es
    ret

; ---- find_rsdp ---------------------------------------------------------------
; scans the EBDA and 0xE0000..0xFFFFF for "RSD PTR " (20-byte checksum OK).
; returns EAX = physical address or 0.
find_rsdp:
    push ebx
    push ecx
    push edx
    push esi

    a32 movzx eax, word [fs:0x40E]         ; EBDA segment (may be 0)
    test eax, eax
    jz .noebda
    shl eax, 4                      ; physical base
    mov esi, eax
    mov ecx, 0x8000
    call rsdp_scan
    test eax, eax
    jnz .out
.noebda:
    mov esi, 0xE0000
    mov ecx, 0x20000
    call rsdp_scan
.out:
    pop esi
    pop edx
    pop ecx
    pop ebx
    ret

; ESI = start (16-aligned), EBP = remaining bytes -> EAX = address or 0
rsdp_scan:
    push ebx
    push ecx
    push edx
    push ebp
    mov ebp, ecx
    and esi, ~0xF
.scan:
    test ebp, ebp
    jz .nf
    cmp esi, 0x100000
    jae .nf
    a32 cmp dword [fs:esi], 0x20445352
    jne .next
    a32 cmp dword [fs:esi+4], 0x20525450
    jne .next
    ; checksum: bytes 0..19 must sum to 0
    xor ebx, ebx
    xor edx, edx
    mov ecx, 20
.chk:
    a32 movzx eax, byte [fs:esi+ebx]
    add edx, eax
    inc ebx
    dec ecx
    jnz .chk
    test dl, dl
    jnz .next
    mov eax, esi
    jmp .out
.next:
    add esi, 16
    sub ebp, 16
    jmp .scan
.nf:
    xor eax, eax
.out:
    pop ebp
    pop edx
    pop ecx
    pop ebx
    ret

; ---- vbe_setup ----------------------------------------------------------------
; picks 1024x768x32 -> 800x600x32 -> 640x480x32 (LFB required); CY on failure.
vbe_setup:
    push es
    push esi
    push edi

    ; get VBE info block (BIOS needs a real seg:off pair)
    mov ax, VBEINFO_LIN >> 4
    mov es, ax
    xor di, di
    mov ax, 0x4F00
    call prepare_bios_ds
    int 0x10
    call restore_flat_ds
    cmp al, 0x4F
    jne .fail
    call restore_flat_ds
    a32 cmp dword [fs:VBEINFO_LIN], 0x41534556   ; 'VESA'
    jne .fail

    a32 mov word [fs:best_rank], 0
    a32 mov word [fs:best_mode], 0
    a32 movzx esi, word [fs:VBEINFO_LIN + 14]    ; mode list offset
    a32 movzx eax, word [fs:VBEINFO_LIN + 16]    ; mode list segment
    shl eax, 4
    add esi, eax                          ; linear list pointer

.scanmodes:
    a32 movzx ecx, word [fs:esi]
    cmp ecx, 0xFFFF
    je .scanend
    add esi, 2
    push esi
    ; fetch mode info (ES:DI real pair)
    mov ax, VBEMODE_LIN >> 4
    mov es, ax
    xor di, di
    mov ax, 0x4F01
    call prepare_bios_ds
    int 0x10
    call restore_flat_ds
    cmp al, 0x4F
    jne .restore
    call restore_flat_ds
    a32 test byte [fs:VBEMODE_LIN], 1           ; mode supported
    jz .restore
    a32 test byte [fs:VBEMODE_LIN], 0x10        ; graphics mode
    jz .restore
    a32 test byte [fs:VBEMODE_LIN], 0x80        ; linear framebuffer available
    jz .restore
    a32 cmp byte [fs:VBEMODE_LIN + 25], 32      ; 32 bpp
    jne .restore
    a32 movzx eax, word [fs:VBEMODE_LIN + 18]   ; XRes
    a32 movzx ebx, word [fs:VBEMODE_LIN + 20]   ; YRes
    xor ebp, ebp
    cmp eax, 1024
    jne .try800
    cmp ebx, 768
    jne .try800
    mov ebp, 3
    jmp .rank
.try800:
    cmp eax, 800
    jne .try640
    cmp ebx, 600
    jne .try640
    mov ebp, 2
    jmp .rank
.try640:
    cmp eax, 640
    jne .restore
    cmp ebx, 480
    jne .restore
    mov ebp, 1
.rank:
    a32 movzx eax, word [fs:best_rank]
    cmp ebp, eax
    jbe .restore
    a32 mov [fs:best_rank], bp
    a32 mov [fs:best_mode], cx
    a32 mov ax, [fs:VBEMODE_LIN + 16]           ; BytesPerScanLine
    a32 mov [fs:best_pitch], ax
    a32 mov eax, [fs:VBEMODE_LIN + 40]          ; PhysBasePtr
    a32 mov [fs:best_fb], eax
.restore:
    pop esi
    jmp .scanmodes
.scanend:
    a32 cmp word [fs:best_mode], 0
    je .fail

    ; set the mode with the LFB flag (bit 14)
    a32 mov bx, [fs:best_mode]
    or bx, 0x4000
    mov ax, 0x4F02
    call prepare_bios_ds
    int 0x10
    call restore_flat_ds
    cmp al, 0x4F
    jne .fail
    call restore_flat_ds

    ; re-fetch the mode info for the chosen mode
    mov ax, VBEMODE_LIN >> 4
    mov es, ax
    xor di, di
    a32 mov cx, [fs:best_mode]
    and cx, 0x3FFF
    mov ax, 0x4F01
    call prepare_bios_ds
    int 0x10
    call restore_flat_ds
    cmp al, 0x4F
    jne .fail
    call restore_flat_ds

    a32 mov dword [fs:CTX_LIN + CTX_vbe_ok], 1
    a32 mov eax, [fs:VBEMODE_LIN + 40]
    a32 mov [fs:CTX_LIN + CTX_fb_addr], eax
    a32 movzx eax, word [fs:VBEMODE_LIN + 16]
    a32 mov [fs:CTX_LIN + CTX_fb_pitch], eax
    a32 movzx eax, word [fs:VBEMODE_LIN + 18]
    a32 mov [fs:CTX_LIN + CTX_fb_w], eax
    a32 movzx eax, word [fs:VBEMODE_LIN + 20]
    a32 mov [fs:CTX_LIN + CTX_fb_h], eax

    mov si, msg_vbe_ok
    call puts
    clc
    jmp .out
.fail:
    a32 mov dword [fs:CTX_LIN + CTX_vbe_ok], 0
    mov si, msg_vbe_fail
    call puts
    stc
.out:
    pop edi
    pop esi
    pop es
    ret

; ---- cpuid_fill -----------------------------------------------------------------
cpuid_fill:
    pusha
    mov eax, 0
    cpuid
    a32 mov [fs:CTX_LIN + CTX_vendor], ebx
    a32 mov [fs:CTX_LIN + CTX_vendor + 4], edx
    a32 mov [fs:CTX_LIN + CTX_vendor + 8], ecx
    a32 mov dword [fs:CTX_LIN + CTX_vendor + 12], 0

    mov eax, 1
    cpuid
    a32 mov [fs:CTX_LIN + CTX_feat_edx1], edx
    a32 mov [fs:CTX_LIN + CTX_feat_ecx1], ecx
    a32 mov [fs:CTX_LIN + CTX_cpuid1_eax], eax

    xor ecx, ecx
    mov eax, 0xB                    ; x2APIC/HT topology leaf
    cpuid
    test ebx, ebx
    jnz .haveB
    mov eax, 1
    cpuid
    mov ebx, eax
    shr ebx, 16
    and ebx, 0xFF                   ; pre-topology logical count
    test ebx, ebx
    jnz .haveB
    mov ebx, 1
.haveB:
    a32 mov [fs:CTX_LIN + CTX_logical], ebx

    mov eax, 0x80000001
    cpuid
    a32 mov [fs:CTX_LIN + CTX_feat_edx81], edx

    mov edi, CTX_LIN + CTX_brand
    mov esi, 0x80000002
.brand:
    mov eax, esi
    cpuid
    a32 mov [fs:edi], eax
    a32 mov [fs:edi+4], ebx
    a32 mov [fs:edi+8], ecx
    a32 mov [fs:edi+12], edx
    add edi, 16
    inc esi
    cmp esi, 0x80000005
    jb .brand
    a32 mov byte [fs:edi], 0
    popa
    ret

; ===========================================================================
; disk reading engine
; ===========================================================================
; read_lba: [rsp_lba] = LBA, ECX = sector count, data lands at the
; buffer described by [dst_seg] (real segment) + [dst_delta] (byte delta,
; always a multiple of 512). On return [dst_delta] has advanced.
; Floppy mode: CHS AH=02h, one sector per iteration. Disk mode: AH=42h
; DAP, chunks of up to 32 sectors.
rsp_lba     dd 0
dst_seg     dw 0
dst_delta   dd 0
rlba_count  dd 0                    ; remaining sectors (memory state:
rlba_tmp    dd 0                    ; int 13h clobbers CX and friends)
dap:        db 0x10, 0
            dw 0, 0, 0              ; count / offset / segment (patched)
            dq 0                    ; LBA (patched)

read_lba:
    push eax
    push ecx
    push ebx
    push edx
    push es
    a32 mov [fs:rlba_count], ecx
    a32 cmp dword [fs:CTX_LIN + CTX_mode_floppy], 0
    jne .floppy

    ; ---------------- disk mode (extended reads) ------------------------
.disk:
    a32 mov eax, [fs:rlba_count]
    cmp eax, 32
    jbe .dcount
    mov eax, 32
.dcount:
    a32 mov [fs:rlba_tmp], eax
    a32 mov [fs:dap+2], ax                 ; sector count
    ; destination seg:off = dst_seg + dst_delta/16 (delta is 512-aligned)
    a32 mov eax, [fs:dst_delta]
    shr eax, 4
    a32 add ax, [fs:dst_seg]
    a32 mov [fs:dap+6], ax
    a32 mov word [fs:dap+4], 0             ; offset (dests are 4 KiB aligned)
    a32 mov eax, [fs:rsp_lba]
    a32 mov [fs:dap+8], eax
    a32 mov dword [fs:dap+12], 0
    mov ah, 0x42
    a32 mov dl, [fs:CTX_LIN + CTX_drive]
    mov si, dap
    push ds
    push ax
    xor ax, ax
    mov ds, ax
    pop ax
    call prepare_bios_ds
    int 0x13
    pop ds
    jnc .dadv
    call restore_flat_ds
    mov si, msg_readfail
    call puts
    jmp .ok
.dadv:
    call restore_flat_ds
    a32 movzx eax, word [fs:dap+2]
    a32 add [fs:rsp_lba], eax              ; advance by what really transferred
    shl eax, 9                      ; bytes = sectors * 512
    a32 add [fs:dst_delta], eax
    a32 mov eax, [fs:rlba_count]
    a32 sub eax, [fs:rlba_tmp]
    a32 mov [fs:rlba_count], eax
    test eax, eax
    jg .disk
    jmp .ok

    ; ---------------- floppy mode (CHS reads) ----------------------------
.floppy:
.floop:
    a32 cmp dword [fs:rlba_count], 0
    je .ok
    ; current destination segment = dst_seg + dst_delta / 16
    a32 mov ebx, [fs:dst_delta]
    shr ebx, 4
    a32 mov ax, [fs:dst_seg]
    add ax, bx                      ; ax = base_seg + delta/16
    mov es, ax
    ; CHS translate: C = LBA/72, H = (LBA/36)%2, S = LBA%36 + 1
    a32 mov eax, [fs:rsp_lba]
    xor edx, edx
    mov ebx, FLP_SPT * FLP_HEADS
    div ebx                         ; EAX = cylinder, EDX = remainder
    push eax                        ; cylinder
    mov eax, edx
    xor edx, edx
    mov ebx, FLP_SPT
    div ebx                         ; EAX = head, EDX = sector - 1
    mov dh, al
    inc dl
    mov cl, dl                      ; sector (1-based)
    pop eax
    mov ch, al                      ; cylinder (< 80 fits in 8 bits)
    a32 mov dl, [fs:CTX_LIN + CTX_drive]
    xor bx, bx
    mov al, 1
    mov ah, 0x02
    call prepare_bios_ds
    int 0x13
    jnc .fadv
    xor ah, ah                      ; reset + one retry
    call prepare_bios_ds
    int 0x13
    call restore_flat_ds
    a32 mov dl, [fs:CTX_LIN + CTX_drive]
    a32 mov ebx, [fs:dst_delta]
    shr ebx, 4
    a32 mov ax, [fs:dst_seg]
    add ax, bx
    mov es, ax
    xor bx, bx
    mov al, 1
    mov ah, 0x02
    call prepare_bios_ds
    int 0x13
    jnc .fadv
    call restore_flat_ds
    mov si, msg_readfail
    call puts
    jmp .ok
.fadv:
    call restore_flat_ds
    a32 add dword [fs:dst_delta], 512
    a32 inc dword [fs:rsp_lba]
    a32 dec dword [fs:rlba_count]
    jmp .floop
.ok:
    pop es
    pop edx
    pop ebx
    pop ecx
    pop eax
    ret


; ---- fat_entry: CX = cluster -> AX = next cluster --------------------------
fat_entry:
    push ebx
    push ecx
    push edx
    push es
    movzx eax, cx
    shl eax, 1                      ; FAT byte offset = cluster * 2
    xor edx, edx
    mov ebx, 512
    div ebx                         ; EAX = sector delta, EDX = byte offset
    mov ecx, eax                    ; sector delta within the FAT
    a32 mov eax, [fs:fat_lba]
    add eax, ecx                    ; sector LBA
    a32 mov [fs:fat_want], eax
    a32 cmp eax, [fs:fat_cached]
    je .cached
    mov ecx, 1
    a32 mov word [fs:dst_seg], FATTMP_LIN >> 4
    a32 mov dword [fs:dst_delta], 0
    a32 mov [fs:rsp_lba], eax
    call read_lba
    a32 mov eax, [fs:fat_want]
    a32 mov [fs:fat_cached], eax
.cached:
    a32 mov eax, [fs:FATTMP_LIN + edx]     ; next cluster word
    pop es
    pop edx
    pop ecx
    pop ebx
    ret

fat_want    dd 0

; ---- read_chain: EBX = destination linear, CX = first cluster --------------
; result: [chain_size] = bytes read
chain_size   dd 0
chain_base   dd 0
chain_limit  dd 0
cur_cluster  dw 0
chain_guard  dw 0

read_chain:
    push ecx
    push ebx
    a32 mov dword [fs:chain_size], 0
    a32 mov [fs:chain_base], ebx
    mov eax, 0x1000
    cmp ebx, BOOTX64_LIN
    jne .not_efi
    mov eax, 0x10000
.not_efi:
    cmp ebx, KERNEL_LIN
    jne .not_kernel
    mov eax, 0x18000
.not_kernel:
    cmp ebx, STAGE2_LIN
    jb .limit_ready
    mov eax, 0x4000
.limit_ready:
    a32 mov [fs:chain_limit], eax
    a32 mov [fs:cur_cluster], cx
    a32 mov word [fs:chain_guard], 0
.loop:
    ; destination segment for this cluster
    a32 mov eax, [fs:vbs_spc]
    shl eax, 9
    a32 add eax, [fs:chain_size]
    jc .invalid
    a32 cmp eax, [fs:chain_limit]
    ja .invalid
    a32 mov eax, [fs:chain_base]
    a32 add eax, [fs:chain_size]
    shr eax, 4
    a32 mov [fs:dst_seg], ax
    a32 mov dword [fs:dst_delta], 0
    ; LBA = data_start + (cluster - 2) * spc
    a32 movzx eax, word [fs:cur_cluster]
    dec eax
    dec eax
    a32 mul dword [fs:vbs_spc]
    a32 add eax, [fs:data_start]
    a32 mov [fs:rsp_lba], eax
    a32 mov ecx, [fs:vbs_spc]
    call read_lba
    a32 mov eax, [fs:vbs_spc]
    shl eax, 9                      ; bytes read
    a32 add [fs:chain_size], eax
    ; follow the FAT chain
    a32 mov cx, [fs:cur_cluster]
    call fat_entry
    cmp ax, 0xFFF8
    jae .end
    cmp ax, 2
    jb .end
    a32 mov [fs:cur_cluster], ax
    a32 inc word [fs:chain_guard]
    a32 cmp word [fs:chain_guard], 16384   ; 8 MB safety cap
    jb .loop
.end:
    a32 cmp dword [fs:chain_base], ROOTDIR_LIN
    jb .file_size
    a32 cmp dword [fs:chain_base], STAGE2_LIN
    jb .return
.file_size:
    a32 mov eax, [fs:found_size]
    a32 cmp eax, [fs:chain_size]
    ja .invalid
    a32 mov [fs:chain_size], eax
.return:
    pop ebx
    pop ecx
    ret
.invalid:
    mov si, msg_readfail
    call puts
    cli
.halt:
    hlt
    jmp .halt

; ---- find_entry: scan a directory buffer for an 11-byte name ----------------
; ESI = dir buffer (linear), ECX = entries to scan, EDI = name (linear).
; Result: EAX = first cluster (0 = not found), [found_size] = file size.
found_size  dd 0

find_entry:
    push ebx
    push ecx
    push edx
    push esi
    push edi
    xor eax, eax
.loop:
    test ecx, ecx
    jz .nf
    a32 cmp byte [fs:esi], 0               ; end-of-directory marker
    je .nf
    mov ebx, esi
    mov edx, 11
.cmp:
    a32 mov al, [fs:ebx]
    a32 cmp al, [fs:edi]
    jne .next
    inc ebx
    inc edi
    dec edx
    jnz .cmp
    a32 mov eax, [fs:esi+26]               ; first cluster (low word)
    and eax, 0xFFFF
    a32 mov edx, [fs:esi+28]               ; file size
    a32 mov [fs:found_size], edx
    jmp .out
.next:
    a32 mov edi, [fs:scan_name_ptr]        ; rewind the name pointer
    add esi, 32
    dec ecx
    jmp .loop
.nf:
    xor eax, eax
.out:
    pop edi
    pop esi
    pop edx
    pop ecx
    pop ebx
    ret

scan_name_ptr dd 0

; ===========================================================================
; FAT16 volume reader
; ===========================================================================
e820_count   dw 0
e820_di      dw 0
e820_ebx     dd 0
vbs_spc      dd 0
vbs_reserved dd 0
vbs_fats     dd 0
vbs_rootent  dd 0
vbs_fatsz    dd 0
fat_lba      dd 0
fat_cached   dd 0xFFFFFFFF
root_lba     dd 0
root_sec     dd 0
data_start   dd 0
best_rank    dw 0
best_mode    dw 0
best_pitch   dw 0
best_fb      dd 0

volume_read:
    push es
    push ecx

    ; read the volume boot sector
    a32 mov eax, [fs:CTX_LIN + CTX_part_start]
    mov ecx, 1
    a32 mov word [fs:dst_seg], VBS_LIN >> 4
    a32 mov dword [fs:dst_delta], 0
    a32 mov [fs:rsp_lba], eax
    call read_lba

    ; parse the BPB
    a32 movzx eax, byte [fs:VBS_LIN + 13]
    a32 mov [fs:vbs_spc], eax
    a32 movzx eax, word [fs:VBS_LIN + 14]
    a32 mov [fs:vbs_reserved], eax
    a32 movzx eax, byte [fs:VBS_LIN + 16]
    a32 mov [fs:vbs_fats], eax
    a32 movzx eax, word [fs:VBS_LIN + 17]
    a32 mov [fs:vbs_rootent], eax
    a32 movzx eax, word [fs:VBS_LIN + 22]
    a32 mov [fs:vbs_fatsz], eax

    ; layout:
    ;   fat_lba    = part_start + reserved
    ;   root_lba   = fat_lba + fats * fatsz
    ;   data_start = root_lba + root sectors
    a32 mov eax, [fs:CTX_LIN + CTX_part_start]
    a32 add eax, [fs:vbs_reserved]
    a32 mov [fs:fat_lba], eax
    a32 mov dword [fs:fat_cached], 0xFFFFFFFF
    a32 mov eax, [fs:vbs_fats]
    a32 mul dword [fs:vbs_fatsz]
    a32 add eax, [fs:fat_lba]
    a32 mov [fs:root_lba], eax
    a32 mov eax, [fs:vbs_rootent]
    shl eax, 5
    add eax, 511
    shr eax, 9
    a32 mov [fs:root_sec], eax
    a32 add eax, [fs:root_lba]
    a32 mov [fs:data_start], eax

    ; read the root directory
    a32 mov eax, [fs:root_lba]
    a32 mov ecx, [fs:root_sec]
    a32 mov word [fs:dst_seg], ROOTDIR_LIN >> 4
    a32 mov dword [fs:dst_delta], 0
    a32 mov [fs:rsp_lba], eax
    call read_lba

    ; EFI directory: root -> "EFI        "
    mov esi, ROOTDIR_LIN
    mov ecx, 512
    mov edi, name_efi
    a32 mov [fs:scan_name_ptr], edi
    call find_entry
    test eax, eax
    jz .done
    mov cx, ax
    mov ebx, EFIDIR_LIN
    call read_chain

    ; EFI/BOOT directory: EFI -> "BOOT       "
    mov esi, EFIDIR_LIN
    mov ecx, 128
    mov edi, name_boot
    a32 mov [fs:scan_name_ptr], edi
    call find_entry
    test eax, eax
    jz .done
    mov cx, ax
    mov ebx, BOOTDIR_LIN
    call read_chain

    ; ---- the four payload files ----------------------------------------
    mov esi, BOOTDIR_LIN
    mov ecx, 128
    mov edi, name_bootx64
    a32 mov [fs:scan_name_ptr], edi
    call find_entry
    test eax, eax
    jz .no_bootx64
    mov cx, ax
    mov ebx, BOOTX64_LIN
    call read_chain
    a32 mov dword [fs:CTX_LIN + CTX_bootx64_addr], BOOTX64_LIN
    a32 mov eax, [fs:chain_size]
    a32 mov [fs:CTX_LIN + CTX_bootx64_size], eax
    a32 or dword [fs:CTX_LIN + CTX_files_present], FLG_BOOTX64
.no_bootx64:

    mov esi, BOOTDIR_LIN
    mov ecx, 128
    mov edi, name_kernel
    a32 mov [fs:scan_name_ptr], edi
    call find_entry
    test eax, eax
    jz .no_kernel
    mov cx, ax
    mov ebx, KERNEL_LIN
    call read_chain
    a32 mov dword [fs:CTX_LIN + CTX_kernel_addr], KERNEL_LIN
    a32 mov eax, [fs:chain_size]
    a32 mov [fs:CTX_LIN + CTX_kernel_size], eax
    a32 or dword [fs:CTX_LIN + CTX_files_present], FLG_KERNEL
.no_kernel:

    mov esi, BOOTDIR_LIN
    mov ecx, 128
    mov edi, name_stage2
    a32 mov [fs:scan_name_ptr], edi
    call find_entry
    test eax, eax
    jz .no_stage2
    mov cx, ax
    mov ebx, STAGE2_LIN
    call read_chain
    a32 mov dword [fs:CTX_LIN + CTX_stage2_addr], STAGE2_LIN
    a32 mov eax, [fs:chain_size]
    a32 mov [fs:CTX_LIN + CTX_stage2_size], eax
    a32 or dword [fs:CTX_LIN + CTX_files_present], FLG_STAGE2
.no_stage2:

    mov esi, BOOTDIR_LIN
    mov ecx, 128
    mov edi, name_mbrcode
    a32 mov [fs:scan_name_ptr], edi
    call find_entry
    test eax, eax
    jz .no_mbrcode
    mov cx, ax
    mov ebx, MBRCODE_LIN
    call read_chain
    a32 mov dword [fs:CTX_LIN + CTX_mbrcode_addr], MBRCODE_LIN
    a32 mov eax, [fs:chain_size]
    a32 mov [fs:CTX_LIN + CTX_mbrcode_size], eax
    a32 or dword [fs:CTX_LIN + CTX_files_present], FLG_MBRCODE
.no_mbrcode:

    mov si, msg_volume_ok
    call puts
.done:
    pop ecx
    pop es
    ret

; ===========================================================================
; GDT + identity page tables
; ===========================================================================
build_gdt_pages:
    push es
    push edi
    ; main GDT at GDT_LIN: null, code32 (0x08), data (0x10), code64 (0x18)
    mov ax, GDT_LIN >> 4
    mov es, ax
    xor di, di
    xor eax, eax
    stosd
    stosd
    mov eax, 0x0000FFFF
    stosd                           ; entry 1 low: limit low, base low = 0
    mov eax, 0x00CF9A00
    stosd                           ; entry 1 high: code32, G, 32-bit
    mov eax, 0x0000FFFF
    stosd                           ; entry 2 low: data
    mov eax, 0x00CF9300
    stosd                           ; entry 2 high: data, G, 32-bit
    mov eax, 0x0000FFFF
    stosd                           ; entry 3 low: code64
    mov eax, 0x00A09B00
    stosd                           ; entry 3 high: code64, L-bit
    a32 mov word [fs:gdtr], 31
    a32 mov dword [fs:gdtr + 2], GDT_LIN

    ; zero PML4 + PDP (8 KiB)
    mov ax, PML4_LIN >> 4
    mov es, ax
    xor di, di
    xor eax, eax
    mov cx, 2048
    rep stosd

    ; 1 GB pages when the CPU supports them, else 2 MB pages
    mov eax, 0x80000000
    cpuid
    cmp eax, 0x80000001
    jb .two_mb
    mov eax, 0x80000001
    cpuid
    test edx, 1 << 26
    jz .two_mb
    ; ---- 1 GB pages ------------------------------------------------------
    a32 mov dword [fs:PML4_LIN], PDP_LIN | 0x03      ; PML4[0] -> PDP
    mov ax, PDP_LIN >> 4
    mov es, ax
    xor di, di
    mov eax, 0x83                             ; P | RW | PS (1 GB)
    mov ecx, 4
.gb:
    stosd
    push eax
    xor eax, eax
    stosd
    pop eax
    add eax, 0x40000000
    dec ecx
    jnz .gb
    jmp .pdone
.two_mb:
    ; ---- 2 MB pages ------------------------------------------------------
    a32 mov dword [fs:PML4_LIN], PDP_LIN | 0x03
    mov ax, PDP_LIN >> 4
    mov es, ax
    xor di, di
    mov eax, PD_LIN | 0x03
    mov ecx, 4
.pdp:
    stosd
    push eax
    xor eax, eax
    stosd
    pop eax
    add eax, 0x1000
    dec ecx
    jnz .pdp
    mov ebx, PD_LIN >> 4                ; current PD table segment
    mov esi, 0                          ; base physical of the current GB
    mov ecx, 4
.pd_gb:
    mov ax, bx
    mov es, ax
    xor di, di
    mov eax, esi
    or eax, 0x83
    mov dx, 512
.pd_ent:
    stosd
    push eax
    xor eax, eax
    stosd
    pop eax
    add eax, 0x200000
    dec dx
    jnz .pd_ent
    add esi, 0x40000000
    add bx, 0x100
    dec ecx
    jnz .pd_gb
.pdone:
    pop edi
    pop es
    ret

; ===========================================================================
; data
; ===========================================================================
banner       db "[bios] JarOS stage 2: collecting machine facts", 13, 10, 0
msg_rtc      db "[bios] rtc read", 13, 10, 0
msg_e820     db "[bios] e820 memory map collected", 13, 10, 0
msg_rsdp     db "[bios] rsdp scan done", 13, 10, 0
msg_vbe      db "[bios] vbe: probing modes", 13, 10, 0
msg_vbe_ok   db "[bios] vbe: linear framebuffer set", 13, 10, 0
msg_vbe_fail db "[bios] vbe: no usable mode found", 13, 10, 0
msg_volume   db "[bios] reading boot volume (FAT16)", 13, 10, 0
msg_volume_ok db "[bios] boot volume files read", 13, 10, 0
msg_pm       db "[bios] entering long mode", 13, 10, 0
msg_readfail db "[bios] read error on boot volume", 13, 10, 0

name_efi     db "EFI        ", 0
name_boot    db "BOOT       ", 0
name_bootx64 db "BOOTX64 EFI", 0
name_kernel  db "KERNEL  ELF", 0
name_stage2  db "STAGE2  BIN", 0
name_mbrcode db "MBRCODE BIN", 0

; unreal-mode GDT (built at UGDT_LIN by unreal_mode before use)
ugdtr:  dw 15
        dd UGDT_LIN

; main GDT (built at GDT_LIN by build_gdt_pages)
gdtr:   dw 31
        dd GDT_LIN


align 512
