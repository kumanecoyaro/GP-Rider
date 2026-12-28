# Linux / macOS build.  On Windows run:  %GDK%\bin\make -f %GDK%\makefile.gen
GDK    ?= $(HOME)/sgdk
PREFIX ?= m68k-elf-
OPTS   := GDK=$(GDK) PREFIX=$(PREFIX)
# Debian/Ubuntu "gcc-m68k-linux-gnu" needs a few hosted defaults switched off
ifeq ($(findstring linux,$(PREFIX)),linux)
OPTS   += EXTRA_FLAGS="-fno-store-merging -fno-pic -fno-stack-protector -U_FORTIFY_SOURCE" LIBGCC="$(GDK)/lib/libgcc.a -fno-store-merging -fno-pic -Wl,--build-id=none"
endif
all:
	$(MAKE) -f $(GDK)/makefile.gen $(OPTS) release
	cp out/rom.bin gp_rider.bin
assets:
	cd tools && python3 gen_track.py && python3 gen_gfx.py && python3 gen_music.py
clean:
	rm -rf out
.PHONY: all assets clean
