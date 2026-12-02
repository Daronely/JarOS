# ---------------------------------------------------------------------------
# JarOS 0.4.2 - build system
#
# The UEFI bootloader is a native PE32+ EFI application (built with a
# Microsoft-ABI toolchain - clang/lld-link by default, mingw-w64 works too)
# and the kernel is a freestanding ELF64 executable.
#
# Targets:
#   make iso      - build everything and produce JarOS-<ver>-x86_64.iso
#   make check    - validate the ISO structure (El Torito / FAT / PE / ELF)
#   make test     - boot the ISO under QEMU + OVMF, drive the shell,
#                   capture screenshots + serial log into test/
#   make font     - regenerate the embedded kernel font
#   make clean
# ---------------------------------------------------------------------------

VERSION := $(shell sed -n 's/^\#define JAROS_VERSION_STRING "\(.*\)"/\1/p' include/jaros/version.h)
ISO     := JarOS-$(VERSION)-x86_64.iso
BUILD   := build
TEST    := test

# ---- toolchain selection ------------------------------------------------
# Bootloader: clang with lld-link (PE32+). Override on the command line if
# your clang/lld live elsewhere, e.g.
#   make iso CC_BOOT=clang-19 LD_BOOT=lld-link-19
CC_BOOT ?= clang
LD_BOOT ?= lld-link

# GNU header chain for the windows-target freestanding build (stdint.h /
# stddef.h & friends live in the GCC + glibc include trees). GNU_INC1 is
# auto-detected from the local gcc so the build does not depend on one
# specific GCC minor version (CI runners move: ubuntu-latest now ships
# GCC 15; the old hard-coded ".../14/include" only matched gcc-14).
# Override on the command line if a non-gcc toolchain is used.
GNU_INC1 ?= $(shell gcc -print-file-name=include)
GNU_INC2 ?= /usr/include/x86_64-linux-gnu
GNU_INC3 ?= /usr/include

# Kernel: any x86-64 ELF compiler + GNU ld
CC_KERN ?= gcc
# note: AS is a make builtin - plain assignment wins
AS      := nasm
LD_KERN ?= ld

BOOT_CFLAGS := --target=x86_64-pc-windows-gnu -std=gnu17 -O2 -march=x86-64 -mtune=generic -Wall -Wextra -MMD -MP \
	       -Wno-unused-parameter -ffreestanding -fno-stack-protector \
	       -fno-builtin -fshort-wchar -fno-pie \
	       -isystem $(GNU_INC1) -isystem $(GNU_INC2) -isystem $(GNU_INC3)
BOOT_LDFLAGS := /entry:efi_main /subsystem:efi_application /nodefaultlib

KERN_CFLAGS := -std=gnu17 -O2 -march=x86-64 -mtune=generic -Wall -Wextra -MMD -MP -ffreestanding -fno-stack-protector \
	      -fno-pic -fno-pie -fno-builtin -mno-red-zone -mno-mmx \
	      -mno-sse -mno-sse2 -nostdlib -fno-omit-frame-pointer \
	      -mcmodel=kernel

BOOT_SRC := $(wildcard boot/bootloader/*.c)
BOOT_OBJ := $(patsubst boot/bootloader/%.c,$(BUILD)/boot/%.obj,$(BOOT_SRC))

KERN_C_SRC := $(wildcard kernel/arch/x86_64/*.c kernel/console/*.c \
	      kernel/drivers/*.c kernel/mm/*.c kernel/core/*.c shell/*.c)
KERN_OBJ   := $(patsubst %.c,$(BUILD)/kernel/%.o,$(KERN_C_SRC))
KERN_ASM   := kernel/arch/x86_64/entry.asm kernel/arch/x86_64/isr.asm
KERN_AOBJ  := $(patsubst %.asm,$(BUILD)/kernel/%.o,$(KERN_ASM))

.PHONY: all iso bios check test test-unit test-bios font clean dirs

dirs:
	@mkdir -p $(BUILD)/bios $(BUILD)/boot $(BUILD)/kernel

all: iso

$(BUILD)/kernel/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC_KERN) $(KERN_CFLAGS) -I include -c $< -o $@

$(BUILD)/kernel/%.o: %.asm
	@mkdir -p $(dir $@)
	$(AS) -f elf64 -g -F dwarf -o $@ $<

$(BUILD)/kernel/kernel.elf: $(KERN_OBJ) $(KERN_AOBJ) kernel/kernel.ld
	$(LD_KERN) -T kernel/kernel.ld -o $@ $(KERN_AOBJ) $(KERN_OBJ) \
	    -nostdlib -z noexecstack --build-id=none

$(BUILD)/boot/%.obj: boot/bootloader/%.c boot/efi.h include/jaros/*.h
	@mkdir -p $(dir $@)
	$(CC_BOOT) $(BOOT_CFLAGS) -I boot -I include -c $< -o $@

$(BUILD)/boot/BOOTX64.EFI: $(BOOT_OBJ)
	$(LD_BOOT) $(BOOT_LDFLAGS) /out:$@ $^

# ---- BIOS boot path (16-bit real mode + long mode) ----------------------
# stage2: hand-written asm (entry, BIOS collectors) + C finisher, linked
# flat at 0x9000 and written into the reserved sectors of the boot volume.
BIOS2_OBJ := $(BUILD)/bios/stage2.o $(BUILD)/bios/stage2_main.o

$(BUILD)/bios/stage2.o: boot/bios/stage2.asm | dirs
	@mkdir -p $(dir $@)
	$(AS) -Werror=number-overflow -f elf64 -o $@ $<

$(BUILD)/bios/stage2_main.o: boot/bios/stage2_main.c boot/bios/bios_ctx.h \
                             include/jaros/*.h | dirs
	@mkdir -p $(dir $@)
	$(CC_KERN) $(KERN_CFLAGS) -I boot/bios -I include -c $< -o $@

$(BUILD)/bios/stage2.bin: $(BIOS2_OBJ) boot/bios/stage2.ld | dirs
	@mkdir -p $(dir $@)
	$(LD_KERN) -T boot/bios/stage2.ld -o $(BUILD)/bios/stage2.elf \
	    $(BIOS2_OBJ) -nostdlib -z noexecstack --build-id=none
	objcopy -O binary $(BUILD)/bios/stage2.elf $@

$(BUILD)/bios/stage1f.bin: boot/bios/stage1f.asm | dirs
	@mkdir -p $(dir $@)
	$(AS) -f bin -o $@ $<

$(BUILD)/bios/stage1d.bin: boot/bios/stage1d.asm | dirs
	@mkdir -p $(dir $@)
	$(AS) -f bin -o $@ $<

bios: $(BUILD)/bios/stage2.bin $(BUILD)/bios/stage1f.bin \
      $(BUILD)/bios/stage1d.bin
	@echo "== built BIOS boot stages =="

# the font is committed, but can be regenerated (requires Pillow)
font:
	python3 tools/mkfont.py

$(ISO): $(BUILD)/boot/BOOTX64.EFI $(BUILD)/kernel/kernel.elf \
        $(BUILD)/bios/stage2.bin $(BUILD)/bios/stage1f.bin \
        $(BUILD)/bios/stage1d.bin tools/mkefiiso.py tools/project_version.py
	python3 tools/mkefiiso.py --output $@ \
	    --bootloader $(BUILD)/boot/BOOTX64.EFI \
	    --kernel $(BUILD)/kernel/kernel.elf \
	    --stage2 $(BUILD)/bios/stage2.bin \
	    --mbr $(BUILD)/bios/stage1d.bin

iso: $(ISO)
	@echo "== built $(ISO) =="

check: $(ISO)
	python3 tools/check_iso.py $(ISO)

test: $(ISO)
	python3 tools/run_qemu_test.py $(ISO) --output-dir $(TEST)

test-unit:
	python3 tools/run_unit_tests.py

test-bios: $(ISO)
	python3 tools/run_bios_test.py $(ISO) --output-dir $(TEST)/bios

-include $(KERN_OBJ:.o=.d) $(BOOT_OBJ:.obj=.d) $(BUILD)/bios/stage2_main.d

clean:
	rm -rf $(BUILD) $(TEST) $(ISO) isoroot
