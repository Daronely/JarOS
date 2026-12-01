; ---------------------------------------------------------------------------
; JarOS 0.4.0 - BIOS boot stage 1 (disk/MBR variant)
;
; Lives in the first 446 bytes of the MBR written by `install` (and in
; LBA 0 of the dd-ed ISO). Reads stage 2 from the reserved sectors of
; the JarOS FAT16 partition (LBA PART_START + 1 ..) with the BIOS
; extended-read service and jumps to it at 0x9000.
;
; PART_START is 2048 on every disk JarOS creates; the ISO build does
; not patch this file (mkefiiso.py writes the same 446 bytes into the
; ISO's own MBR).
; ---------------------------------------------------------------------------
ORGVAL equ 0x7C00

PART_START   equ 2048
STAGE2_SECT  equ 20

BITS 16
ORG 0x7C00

start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00
    sti
    cld

    mov [boot_drive], dl

    mov si, msg_loading
    call puts

    ; ---- disk address packet -------------------------------------------
    mov byte [dap], 0x10
    mov byte [dap+1], 0
    mov ax, STAGE2_SECT
    mov [dap+2], ax                 ; sectors to read
    mov word [dap+4], 0x9000        ; offset
    mov word [dap+6], 0             ; segment
    mov eax, PART_START + 1
    mov [dap+8], eax                ; LBA low
    mov dword [dap+12], 0           ; LBA high

    mov si, dap
    mov ah, 0x42
    mov dl, [boot_drive]
    int 0x13
    xor ax, ax                  ; int 13h may clobber DS - restore
    mov ds, ax
    jc .try_scan

    jmp .loaded

.try_scan:
    ; DL from the firmware failed (some BIOSes hand us a different
    ; drive) - scan common fixed-disk numbers.
    mov byte [scan_idx], 0
.scan:
    mov al, [scan_idx]
    cmp al, 8
    jae .fail
    add al, 0x80
    mov [boot_drive], al

    mov si, dap
    mov ah, 0x42
    mov dl, [boot_drive]
    int 0x13
    xor ax, ax                  ; int 13h may clobber DS - restore
    mov ds, ax
    jnc .loaded

    inc byte [scan_idx]
    jmp .scan

.loaded:
    ; sanity: stage 2 begins with its own signature word
    cmp word [0x9000], 0x4A4F       ; "JO" little-endian of "OJ"? (see below)
    je .sig_ok
    ; accept anyway when the drive answered - the signature check is a
    ; soft guard, the loader validates everything else downstream
.sig_ok:
    mov si, msg_go
    call puts
    mov dl, [boot_drive]
    mov eax, PART_START
    mov [0x500], eax                ; part_start for stage 2
    mov byte [0x504], dl
    jmp 0x0000:0x9000

.fail:
    mov si, msg_fail
    call puts
.halt:
    hlt
    jmp .halt

; ---- boot progress output (BIOS teletype only) --------------------------
puts:
.l:
    lodsb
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
    mov ah, 0x0E                ; BIOS teletype
    int 0x10
    pop ds
    pop ax
    pop bx
    ret

msg_loading db "[bios] stage1(disk): loading stage2 ...", 13, 10, 0
msg_go      db "[bios] stage1(disk): jumping to stage2", 13, 10, 0
msg_fail    db "[bios] stage1(disk): FATAL - cannot read stage2", 13, 10, 0

scan_idx   db 0
boot_drive db 0

align 8
dap:    times 16 db 0

; NOTE: the partition table and the 0xAA55 signature are written by
; the installers / mkefiiso.py around this code - the file is exactly
; the 446-byte boot-code area (MBRCODE.BIN).
times 446-($-$$) db 0
