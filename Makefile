# Linux / macOS build.  On Windows run:  %GDK%\bin\make -f %GDK%\makefile.gen
GDK    ?= $(HOME)/sgdk
PREFIX ?= m68k-elf-
OPTS   := GDK=$(GDK) PREFIX=$(PREFIX)
# Debian/Ubuntu "gcc-m68k-linux-gnu" needs a few hosted defaults switched off
ifeq ($(findstring linux,$(PREFIX)),linux)
OPTS   += EXTRA_FLAGS="-fno-store-merging -fno-pic -fno-stack-protector -U_FORTIFY_SOURCE" LIBGCC="$(GDK)/lib/libgcc.a -fno-store-merging -fno-pic -Wl,--build-id=none"
endif
# music: our own, or the tunes that tools/import_xgm.py put into local_music/ (kept out of git, and so is that ROM)
ifneq ($(wildcard local_music/songs.res),)
SONGS := local_music
ROM   := super_hang_off_local.bin
else
SONGS := music
ROM   := super_hang_off.bin
endif
all:
	@cmp -s $(SONGS)/songs.res res/songs.res || { cp $(SONGS)/songs.res res/songs.res; rm -rf out; }
	$(MAKE) -f $(GDK)/makefile.gen $(OPTS) release
	cp out/rom.bin $(ROM)
assets:
	cd tools && python3 gen_track.py && python3 gen_gfx.py && python3 gen_music.py
clean:
	rm -rf out
.PHONY: all assets clean
