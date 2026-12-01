/*
 * JarOS 0.4.0 - BIOS stage 2 link script.
 *
 * The 16-bit/32-bit/64-bit assembly runs first (org 0x9000, section
 * .text.start), the C finisher follows. Linked into a flat binary and
 * written into the reserved sectors of the boot volume.
 */
OUTPUT_FORMAT(elf64-x86-64)
OUTPUT_ARCH(i386:x86-64)
ENTRY(start)

SECTIONS
{
    . = 0x9000;

    .text.start : { *(.text.start) }
    .text       : { *(.text*) }
    .rodata     : { *(.rodata*) }
    .data       : { *(.data*) }
    .bss        : {
        __bss_start = .;
        *(.bss*) *(COMMON)
        __bss_end = .;
    }

    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
