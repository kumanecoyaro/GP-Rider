#include "game.h"

/* XGM2 skips a step of the song whenever fewer than 150 of its 256 buffered PCM samples are left at the interrupt, and never
 * makes up for it.  With three voices to mix that happens every few seconds, although there is time enough: the buffer
 * runs no lower for going on.  So all but remove both limits: "CP 150 / JP NC" and "CP 140 / JR C" in the driver just loaded. */
static void music_never_waits(void)
{
    vu8 *z = (vu8*) 0xA00000; u16 i;
    XGM2_loadDriver(TRUE);
    SYS_disableInts();
    Z80_requestBus(TRUE);
    for (i = 0; i < 0x4F0; i++) if (z[i] == 0xFE)
    {
        if (z[i + 1] == 150 && z[i + 2] == 0xD2) z[i + 1] = 1;
        else if (z[i + 1] == 140 && z[i + 2] == 0x38) z[i + 1] = 32;
    }
    Z80_releaseBus();
    SYS_enableInts();
}

int main(bool hard)
{
    SYS_disableInts();
    VDP_setAutoInc(2);
    SYS_enableInts();
    JOY_init();
    music_never_waits();
    while (TRUE) race_run(title_run());
    return 0;
}
