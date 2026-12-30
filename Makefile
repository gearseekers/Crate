# Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE.
# Crate: builds with gcc for m68k-elf and the binutils of m68k-linux-gnu - no Amiga SDK needed. tools/toolchain.sh makes the compiler.
# Not with m68k-linux-gnu-gcc: that one takes it, whatever its options, that words may lie at odd addresses, and what it
# makes crashes on a plain 68000.
# FD = drawer with the Amiga .fd files (the amitools Python package has them)
CC  = $(or $(wildcard /opt/m68k-elf/bin/m68k-elf-gcc),m68k-elf-gcc)
FD  = $(shell python3 -c "import amitools,os;print(os.path.dirname(amitools.__file__)+'/data/fd')")
CPU = 68000
CF  = -m$(CPU) -mstrict-align -Os -fomit-frame-pointer -ffreestanding -fno-builtin -fno-pic -fno-pie -fno-asynchronous-unwind-tables -fno-stack-protector -fno-tree-loop-distribute-patterns -fno-strict-aliasing -Wall -Wextra -Wno-int-conversion -Wno-pointer-to-int-cast -Wno-int-to-pointer-cast $(DEFS)
SRC = rt_amiga rt_common hash ed25519 text lha disk inflate cat tls net plan aminet receipt install inst past found pic github extra report lang needs setup gui main
OUT = crate
B   = build/$(OUT)
all: build/$(OUT).bin build/Crate.languages
build/Crate.languages: $(wildcard lang/*.txt) tools/lang.py
	@mkdir -p build
	python3 tools/lang.py $@
src/stubs.h: tools/genstubs.py
	python3 tools/genstubs.py $(FD) $@
$(B)/%.o: src/%.c Makefile src/rt.h src/core.h src/app.h src/stubs.h src/tlstab.h src/demo.h src/crateimg.h
	@mkdir -p $(B)
	$(CC) $(CF) -c $< -o $@
# the number-crunching parts are worth a few more KB
$(B)/hash.o $(B)/ed25519.o $(B)/text.o $(B)/lha.o $(B)/inflate.o $(B)/aminet.o $(B)/disk.o: CF += -O2
$(B)/sha256.o $(B)/sha512.o $(B)/field.o: $(B)/%.o: src/%.S
	@mkdir -p $(B)
	$(CC) -m$(CPU) -c $< -o $@
$(B)/watch.o: src/watch.S
	@mkdir -p $(B)
	$(CC) -m$(CPU) -c $< -o $@
$(B)/start.o: src/start.S
	@mkdir -p $(B)
	$(CC) -m$(CPU) -c $< -o $@
build/$(OUT).bin: $(B)/start.o $(B)/watch.o $(B)/sha256.o $(B)/sha512.o $(B)/field.o $(SRC:%=$(B)/%.o) src/amiga.ld tools/elf2hunk.py
	m68k-linux-gnu-ld -q -T src/amiga.ld -o $(B)/out.elf $(B)/start.o $(B)/watch.o $(B)/sha256.o $(B)/sha512.o $(B)/field.o $(SRC:%=$(B)/%.o)
	python3 tools/elf2hunk.py $(B)/out.elf $@
clean:
	rm -rf build src/stubs.h
