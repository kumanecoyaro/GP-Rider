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
# drawings from tools/import_bike.py: built in a copy of the tree, so that what git holds stays ours
ifneq ($(wildcard local_art/gen/inc/gfx_data.h),)
all:
	mkdir -p local_build && cp -a Makefile src inc res music sfx $(wildcard local_music) local_build/ 2>/dev/null; cp -a local_art/gen/. local_build/
	$(MAKE) -C local_build all && cp local_build/$(ROM) super_hang_off_local.bin
else
all:
	@cmp -s $(SONGS)/songs.res res/songs.res || { cp $(SONGS)/songs.res res/songs.res; rm -rf out; }
	$(MAKE) -f $(GDK)/makefile.gen $(OPTS) release
	cp out/rom.bin $(ROM)
endif
assets:
	cd tools && python3 gen_track.py && python3 gen_gfx.py && python3 gen_music.py
clean:
	rm -rf out
.PHONY: all assets clean
