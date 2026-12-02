; ---------------------------------------------------------------------------
; JarOS 0.4.1 - Kernel entry point.
;
; Entered from the UEFI bootloader with (see docs/BOOT_PROTOCOL.md):
;   RDI = physical address of struct jaros_boot_info
;   IF  = 0 (interrupts disabled)
;   a private 64 KiB stack is provided by the bootloader
;
; This stub:
;   1. preserves the boot info pointer
;   2. switches to its own .bss stack
;   3. zeroes .bss (the bootloader already did - belt and braces)
;   4. installs the kernel's flat 64-bit GDT and reloads all segments
;   5. calls kmain(boot_info)  [System V AMD64 calling convention]
; ---------------------------------------------------------------------------
bits 64

section .text.boot
global _start
extern kmain
extern __bss_start
extern __bss_end

_start:
    cli
    mov r15, rdi                ; preserve boot info pointer

    mov rsp, kernel_stack_top    ; private kernel stack (.bss)
    xor ebp, ebp

    ; ---- zero .bss ------------------------------------------------------
    mov rdi, __bss_start
    mov rcx, __bss_end
    sub rcx, rdi
    add rcx, 7
    shr rcx, 3                   ; qword count (both symbols 16-aligned)
    xor rax, rax
    cld
    rep stosq

    ; ---- our own flat GDT -----------------------------------------------
    lgdt [rel gdt_desc]
    push qword 0x08              ; kernel code selector
    lea rax, [rel .reload_cs]
    push rax
    retfq                        ; far return reloads CS
.reload_cs:
    mov ax, 0x10                 ; kernel data selector
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov fs, ax
    mov gs, ax

    ; ---- into C ----------------------------------------------------------
    mov rdi, r15                 ; boot info pointer -> first argument
    call kmain

.halt:
    cli
    hlt
    jmp .halt

section .rodata
align 16
gdt:
    dq 0x0000000000000000        ; 0x00: null
    dq 0x00AF9A000000FFFF        ; 0x08: 64-bit code (L=1, D=0, P=1)
    dq 0x00CF92000000FFFF        ; 0x10: data
gdt_end:
gdt_desc:
    dw gdt_end - gdt - 1
    dq gdt

section .bss
align 16
kernel_stack_bottom:
    resb 65536                   ; 64 KiB kernel stack
kernel_stack_top:
