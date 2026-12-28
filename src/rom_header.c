#include <genesis.h>
#include "build_no.h"

__attribute__((externally_visible))
const ROMHeader rom_header = {
    "SEGA MEGA DRIVE ",
    "(C)HOMEBREW 2026",
    "SUPER HANG-OFF                                  ",
    "SUPER HANG-OFF                                  ",
    "GM 00000" BUILD_NO "-00",
    0x000,
    "J               ",
    0x00000000,
    0x003FFFFF,
    0xE0FF0000,
    0xE0FFFFFF,
    "  ",
    0x2020,
    0x20202020,
    0x20202020,
    "            ",
    "FAN MADE HOMEBREW - NOT A SEGA PRODUCT  ",
    "JUE             "
};
