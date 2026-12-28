/* Engine note on the PSG.  The XGM2 songs only use FM + PCM, so the PSG is ours. */
#include "game.h"
#define PSG (*(vu8*) 0xC00011)
static u16 wob;
static void tone(u16 ch, u16 n) { PSG = 0x80 | ch << 5 | (n & 15); PSG = (n >> 4) & 63; }
void engine_update(u16 rpm, u16 throttle, u16 offroad)
{   /* rpm 0..14000 */
    u16 hz = 40 + (rpm >> 5), n;
    wob++;
    hz += (wob & 1) ? 0 : 5 + (rpm >> 11);
    n = 111861 / hz;
    if (n > 1023) n = 1023;
    /* never mask interrupts here: a lost H-int would shift the whole road by a line */
    tone(0, n); tone(1, n - (n >> 2) + (wob & 3)); tone(2, n - (n >> 5) - 1);
    PSG = 0x90 | (throttle ? 7 : 10); PSG = 0xB0 | (throttle ? 10 : 13); PSG = 0xD0 | (throttle ? 9 : 12);
    PSG = 0xE4 | (offroad ? 1 : 2);
    PSG = 0xF0 | (offroad ? 5 : rpm > 6000 ? 12 : 15);
}
void engine_off(void) { PSG = 0x9F; PSG = 0xBF; PSG = 0xDF; PSG = 0xFF; }
