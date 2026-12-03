# =====================================================================
#  Paul OS - Makefile (Week 4)
#  Run `make help` to list the targets.
#
#  REMEMBER: every recipe line (the indented commands) starts with a real
#  TAB character, not spaces. Get this file from the code bundle, not by
#  copying it out of the PDF.
# =====================================================================

# ---- tools ----------------------------------------------------------
CROSS     ?= i686-elf-
CC        := $(CROSS)gcc
OBJDUMP   := $(CROSS)objdump
NM        := $(CROSS)nm
ADDR2LINE := $(CROSS)addr2line
SIZE      := $(CROSS)size
AS        := nasm
QEMU      := qemu-system-i386
HOSTCC    := gcc
GDB       := gdb

# ---- paths ----------------------------------------------------------
SRC      := src
BUILD    := build
KERNEL   := $(BUILD)/paulos.bin
ISO      := $(BUILD)/paulos.iso
ISODIR   := $(BUILD)/isodir
LDSCRIPT := $(SRC)/boot/linker.ld

# ---- flags ----------------------------------------------------------
#  -ffreestanding          no hosted C library; only GCC's own headers
#  -fno-omit-frame-pointer keep EBP chains so panic() can print a stack trace
#  -fno-optimize-sibling-calls  no tail-call jumps: every call keeps its frame
#  -I$(SRC)/include        where our headers live
#  -MMD -MP                write build/x.d files listing each .c's headers
CFLAGS  := -std=gnu99 -ffreestanding -O2 -g -Wall -Wextra \
           -fno-omit-frame-pointer -fno-optimize-sibling-calls \
           -I$(SRC)/include -MMD -MP
ASFLAGS := -felf32 -g -F dwarf
LDFLAGS := -T $(LDSCRIPT) -ffreestanding -O2 -nostdlib
LDLIBS  := -lgcc

QEMU_FLAGS := -m 128M -no-reboot

# Words for the kernel command line, e.g.  make run-kernel ARGS="gdt panic"
ARGS ?=

# ---- sources -> objects ---------------------------------------------
#  src/kernel/kernel.c      -> build/kernel/kernel.o
#  src/boot/boot.asm        -> build/boot/boot.asm.o
C_SRCS   := $(sort $(shell find $(SRC) -name '*.c'))
ASM_SRCS := $(sort $(shell find $(SRC) -name '*.asm'))
OBJS     := $(C_SRCS:$(SRC)/%.c=$(BUILD)/%.o) \
            $(ASM_SRCS:$(SRC)/%.asm=$(BUILD)/%.asm.o)
DEPS     := $(C_SRCS:$(SRC)/%.c=$(BUILD)/%.d)

.PHONY: all iso run run-kernel run-sound run-gui run-nox gdt idt paging panic demo showkeys test host-test check \
        debug monitor disasm symbols size addr clean help

all: $(KERNEL)

# ---- link -----------------------------------------------------------
$(KERNEL): $(OBJS) $(LDSCRIPT)
	$(CC) $(LDFLAGS) -o $@ $(OBJS) $(LDLIBS)
	@grub-file --is-x86-multiboot $@ && echo "  [ok] $@ has a valid Multiboot header"

# ---- compile / assemble (pattern rules) -----------------------------
#  $<  = the first prerequisite (the source file)
#  $@  = the target (the object file)
#  $(@D) = the directory part of the target
$(BUILD)/%.o: $(SRC)/%.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/%.asm.o: $(SRC)/%.asm
	@mkdir -p $(@D)
	$(AS) $(ASFLAGS) $< -o $@

# ---- bootable ISO ---------------------------------------------------
iso: $(ISO)

$(ISO): $(KERNEL) $(SRC)/boot/grub.cfg
	@mkdir -p $(ISODIR)/boot/grub
	cp $(KERNEL) $(ISODIR)/boot/paulos.bin
	cp $(SRC)/boot/grub.cfg $(ISODIR)/boot/grub/grub.cfg
	grub-mkrescue -o $@ $(ISODIR) 2>/dev/null

# ---- run ------------------------------------------------------------
#  Serial output (COM1) appears in this terminal; VGA in the QEMU window.
run: $(ISO)
	$(QEMU) $(QEMU_FLAGS) -cdrom $(ISO) -serial stdio

run-kernel: $(KERNEL)
	$(QEMU) $(QEMU_FLAGS) -kernel $(KERNEL) -append "$(ARGS)" -serial stdio

# Week 6: boot straight into the graphical desktop.
run-gui: $(KERNEL)
	$(QEMU) $(QEMU_FLAGS) -kernel $(KERNEL) -append "gui $(ARGS)" -serial stdio

# With sound: the PC speaker (beep, play) through PulseAudio (WSLg has it).
run-sound: $(KERNEL)
	$(QEMU) $(QEMU_FLAGS) -kernel $(KERNEL) -append "$(ARGS)" -serial stdio \
		-audiodev pa,id=snd0 -machine pcspk-audiodev=snd0

# No window at all: serial only. Quit with Ctrl-A then X.
run-nox: $(KERNEL)
	$(QEMU) $(QEMU_FLAGS) -kernel $(KERNEL) -append "$(ARGS)" -nographic

# Boot with a word on the kernel command line.
gdt: $(KERNEL)
	$(QEMU) $(QEMU_FLAGS) -kernel $(KERNEL) -append "gdt" -serial stdio

panic: $(KERNEL)
	$(QEMU) $(QEMU_FLAGS) -kernel $(KERNEL) -append "panic" -serial stdio

paging: $(KERNEL)
	$(QEMU) $(QEMU_FLAGS) -kernel $(KERNEL) -append "paging" -serial stdio

showkeys: $(KERNEL)
	$(QEMU) $(QEMU_FLAGS) -kernel $(KERNEL) -append "showkeys" -serial stdio

idt: $(KERNEL)
	$(QEMU) $(QEMU_FLAGS) -kernel $(KERNEL) -append "idt" -serial stdio

# Crash on purpose:  make demo D=div0   (see src/kernel/demos.c)
D ?= div0
demo: $(KERNEL)
	$(QEMU) $(QEMU_FLAGS) -kernel $(KERNEL) -append "$(D)" -serial stdio

# ---- tests ----------------------------------------------------------
#  QEMU exit status = (value written to port 0xF4 << 1) | 1
#  kernel writes 0x10 on success -> 33, 0x11 on failure -> 35
test: $(KERNEL)
	@echo "Booting Paul OS in self-test mode (no window)..."
	@timeout --foreground 30 $(QEMU) $(QEMU_FLAGS) -kernel $(KERNEL) -append "test" \
		-display none -serial stdio \
		-device isa-debug-exit,iobase=0xf4,iosize=0x04; \
	status=$$?; \
	if [ $$status -eq 33 ]; then echo "==> SELF-TEST PASSED"; \
	elif [ $$status -eq 124 ]; then echo "==> TIMEOUT: kernel hung"; exit 1; \
	else echo "==> SELF-TEST FAILED (QEMU exit status $$status)"; exit 1; fi

#  Kernel code that touches no hardware can be tested as a normal Linux
#  program, with gcc and glibc to compare against.
HOST_CFLAGS := -std=gnu99 -O2 -g -Wall -Wextra -U_FORTIFY_SOURCE -iquote $(SRC)/include
STR_FUNCS   := memset memcpy memmove memcmp strlen strcmp strncmp strncpy strchr
STR_RENAME  := $(foreach f,$(STR_FUNCS),-D$(f)=k_$(f))

HOST_TESTS  := $(patsubst tests/host/%.c,$(BUILD)/host/%,$(wildcard tests/host/test_*.c))

host-test: $(HOST_TESTS)
	@for t in $(HOST_TESTS); do $$t || exit 1; done
	@echo "==> HOST TESTS PASSED"

$(BUILD)/host/test_string: tests/host/test_string.c $(SRC)/lib/string.c $(SRC)/include/string.h
	@mkdir -p $(@D)
	$(HOSTCC) $(HOST_CFLAGS) -fno-builtin $(STR_RENAME) -o $@ $(filter %.c,$^)

$(BUILD)/host/test_vga: tests/host/test_vga.c $(SRC)/drivers/vga.c $(SRC)/include/vga.h
	@mkdir -p $(@D)
	$(HOSTCC) $(HOST_CFLAGS) -DPAULOS_HOST_TEST -o $@ $(filter %.c,$^)

$(BUILD)/host/test_format: tests/host/test_format.c $(SRC)/lib/format.c $(SRC)/include/format.h
	@mkdir -p $(@D)
	$(HOSTCC) $(HOST_CFLAGS) -Wno-format -o $@ $(filter %.c,$^)

$(BUILD)/host/test_timer: tests/host/test_timer.c $(SRC)/include/timer.h
	@mkdir -p $(@D)
	$(HOSTCC) $(HOST_CFLAGS) -o $@ $(filter %.c,$^)

$(BUILD)/host/test_keymap: tests/host/test_keymap.c $(SRC)/drivers/keymap.c $(SRC)/include/keymap.h
	@mkdir -p $(@D)
	$(HOSTCC) $(HOST_CFLAGS) -o $@ $(filter %.c,$^)

$(BUILD)/host/test_ringbuf: tests/host/test_ringbuf.c $(SRC)/include/ringbuf.h
	@mkdir -p $(@D)
	$(HOSTCC) $(HOST_CFLAGS) -o $@ $(filter %.c,$^)

$(BUILD)/host/test_pmm: tests/host/test_pmm.c $(SRC)/mm/pmm.c $(SRC)/include/pmm.h
	@mkdir -p $(@D)
	$(HOSTCC) $(HOST_CFLAGS) -DPAULOS_HOST_TEST -o $@ $(filter %.c,$^)

$(BUILD)/host/test_paging: tests/host/test_paging.c $(SRC)/include/paging.h
	@mkdir -p $(@D)
	$(HOSTCC) $(HOST_CFLAGS) -DPAULOS_HOST_TEST -o $@ $(filter %.c,$^)

$(BUILD)/host/test_heap: tests/host/test_heap.c $(SRC)/mm/heap.c $(SRC)/include/heap.h
	@mkdir -p $(@D)
	$(HOSTCC) $(HOST_CFLAGS) -DPAULOS_HOST_TEST -o $@ $(filter %.c,$^)

$(BUILD)/host/test_lineedit: tests/host/test_lineedit.c $(SRC)/lib/lineedit.c $(SRC)/include/lineedit.h
	@mkdir -p $(@D)
	$(HOSTCC) $(HOST_CFLAGS) -o $@ $(filter %.c,$^)

$(BUILD)/host/test_ramfs: tests/host/test_ramfs.c $(SRC)/fs/ramfs.c $(SRC)/include/ramfs.h
	@mkdir -p $(@D)
	$(HOSTCC) $(HOST_CFLAGS) -o $@ $(filter %.c,$^)

$(BUILD)/host/test_calc: tests/host/test_calc.c $(SRC)/lib/calc.c $(SRC)/lib/datetime.c $(SRC)/include/calc.h $(SRC)/include/datetime.h
	@mkdir -p $(@D)
	$(HOSTCC) $(HOST_CFLAGS) -o $@ $(filter %.c,$^)

$(BUILD)/host/test_gfx: tests/host/test_gfx.c $(SRC)/gui/gfx.c $(SRC)/include/gfx.h
	@mkdir -p $(@D)
	$(HOSTCC) $(HOST_CFLAGS) -DPAULOS_HOST_TEST -o $@ $(filter %.c,$^)

$(BUILD)/host/test_mouse: tests/host/test_mouse.c $(SRC)/lib/mousepkt.c $(SRC)/include/mouse.h
	@mkdir -p $(@D)
	$(HOSTCC) $(HOST_CFLAGS) -DPAULOS_HOST_TEST -o $@ $(filter %.c,$^)

check: host-test test

# ---- debugging ------------------------------------------------------
#  QEMU starts paused (-S) with a GDB server on port 1234 (-s).
#  In GDB: `kill` stops QEMU, `quit` leaves GDB.
debug: $(KERNEL)
	$(QEMU) $(QEMU_FLAGS) -kernel $(KERNEL) -append "$(ARGS)" \
		-serial file:$(BUILD)/serial.log -s -S &
	$(GDB) -q -x tools/paulos.gdb

# QEMU monitor on this terminal; serial goes to build/serial.log
monitor: $(KERNEL)
	$(QEMU) $(QEMU_FLAGS) -kernel $(KERNEL) -append "$(ARGS)" \
		-monitor stdio -serial file:$(BUILD)/serial.log

disasm: $(KERNEL)
	$(OBJDUMP) -d -M intel -S $(KERNEL) | less

symbols: $(KERNEL)
	$(NM) -n $(KERNEL)

size: $(KERNEL)
	$(SIZE) -A $(KERNEL)

# make addr A=0x00100abc   ->  function name and file:line
addr: $(KERNEL)
	$(ADDR2LINE) -f -i -p -e $(KERNEL) $(A)

clean:
	rm -rf $(BUILD)

help:
	@echo "make            build $(KERNEL)"
	@echo "make run        boot the ISO (BIOS -> GRUB -> Paul OS), serial in terminal"
	@echo "make run-kernel boot the kernel directly (fastest)"
	@echo "                (add ARGS=\"word ...\" to any run/debug target)"
	@echo "make run-sound  like run-kernel, with PC-speaker sound (beep, play)"
	@echo "make run-nox    serial only, no window (quit: Ctrl-A X)"
	@echo "make gdt        boot and dump the GDT"
	@echo "make panic      boot and trigger the panic demo"
	@echo "make idt        boot and dump the IDT"
	@echo "make demo D=x   boot a crash-on-purpose demo (div0, ...)"
	@echo "make showkeys   boot and print every keyboard scancode"
	@echo "make paging     boot and dump the page directory"
	@echo "make test       in-kernel self-tests, exit status checked"
	@echo "make host-test  unit tests of kernel C code on Linux"
	@echo "make check      host-test + test"
	@echo "make debug      QEMU paused + GDB attached"
	@echo "make monitor    QEMU monitor in the terminal"
	@echo "make disasm | symbols | size | addr A=0x..."
	@echo "make clean"

# Pull in the header dependencies written by -MMD (silently skip if absent).
-include $(DEPS)
