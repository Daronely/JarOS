; ---------------------------------------------------------------------------
; JarOS 0.4.0 - BIOS boot stage 1 (floppy-emulation variant)
;
; Loaded by the BIOS at 0x7C3E (spliced after the FAT BPB by
; mkefiiso.py) from the emulated 2.88 MB floppy drive
; (El Torito floppy emulation, DL = 0x00). The boot image is a FAT16
; volume whose reserved sectors (LBA 1..) hold stage 2; this code
; simply CHS-reads them into 0x9000 and jumps.
;
; Layout constants are patched at build time by tools/mkefiiso.py:
;   STAGE2_SECT   - number of 512-byte sectors stage 2 occupies
;   LBA_TO_CHS    - fixed SPT/heads of the 2.88M geometry (36/2)
; ---------------------------------------------------------------------------
ORGVAL equ 0x7C00

STAGE2_SECT equ 20              ; patched by mkefiiso.py (marker: JBIOSF1)
SPT         equ 36              ; 2.88M floppy geometry
HEADS       equ 2

BITS 16
ORG 0x7C3E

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

    ; ---- read stage 2: LBA 1..STAGE2_SECT -> 0x9000 --------------------
    mov si, msg_loading
    call puts

    mov word [dst], 0x9000      ; destination byte pointer (memory, not a
    mov word [lba_cur], 1       ; register: int 13h clobbers BX/ES/CX!)
.read_loop:
    mov ax, [lba_cur]           ; LBA -> CHS: C=LBA/(SPT*H), H=(LBA/SPT)%H, S=LBA%SPT+1
    xor dx, dx
    mov di, SPT*HEADS
    div di                      ; AX=C, DX=rem
    push ax                     ; cylinder
    mov ax, dx
    xor dx, dx
    mov di, SPT
    div di                      ; AX=head, DX=sector-1
    mov ch, al                  ; cylinder low 8 bits
    mov al, ah
    test al, 2                  ; cylinder bit 8
    jz .cyl_hi0
    or ch, 0x40
.cyl_hi0:
    test al, 1                  ; cylinder bit 9
    jz .cyl_hi1
    or ch, 0x80
.cyl_hi1:
    mov dh, al                  ; head
    inc dl
    mov cl, dl                  ; sector (1-based, bits 0-5)
    pop ax
    cmp ax, 0x40                ; >63 cylinders never happen (80 max)
    jb .cyl_ok
    mov ch, 0xFF
.cyl_ok:
    xor ax, ax                  ; int 13h may clobber ES as well - the
    mov es, ax                  ; destination always lives below 64 KiB
    mov bx, [dst]
    mov dl, [boot_drive]
    mov al, 1                   ; read 1 sector per iteration
    mov ah, 0x02
    int 0x13
    xor ax, ax                  ; ... and DS and CX - restore everything
    mov ds, ax                  ; from memory, never from registers
    jc .read_fail
    add word [dst], 512         ; next destination byte (20 sectors fit
                                ; in one 64 KiB segment - no wrap case)
    inc word [lba_cur]
    cmp word [lba_cur], STAGE2_SECT+1
    jb .read_loop

    ; ---- jump to stage 2 ------------------------------------------------
    mov si, msg_go
    call puts
    mov dl, [boot_drive]
    mov dword [0x500], 0        ; volume part_start = 0 (image IS the volume)
    mov byte [0x504], dl
    jmp 0x0000:0x9000

.read_fail:
    xor ah, ah                  ; reset, retry once
    mov dl, [boot_drive]
    int 0x13
    xor ax, ax                  ; int 13h may clobber DS - restore
    mov ds, ax
    dec byte [retries]
    jnz start                   ; restart the whole load (rare path)
.fail:
    mov si, msg_fail
    call puts
.halt:
    hlt
    jmp .halt

; ---- boot progress output ----------------------------------------------
; BIOS teletype (int 10h) only: the 16-bit stages never touch the UART
; directly. Every BIOS interrupt handler may clobber segment registers,
; so DS is restored around every call, and COM1 logging starts later
; with the kernel's own serial driver.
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
    mov bx, 0x0007              ; page 0, light gray
    mov ah, 0x0E                ; BIOS teletype
    int 0x10
    pop ds
    pop ax
    pop bx
    ret

msg_loading db "[bios] stage1: loading stage2 ...", 13, 10, 0
msg_go      db "[bios] stage1: jumping to stage2", 13, 10, 0
msg_fail    db "[bios] stage1: FATAL - cannot read stage2", 13, 10, 0

retries    db 3
boot_drive db 0
dst        dw 0
lba_cur    dw 0

; build-time patched constants (mkefiiso.py looks for these markers)
align 2
marker_stage2_sect dw STAGE2_SECT   ; marker "JBIOSF1"

