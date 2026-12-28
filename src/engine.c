/* Engine note on the PSG: channel 3 and the noise only, songs may use the other two. */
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
    tone(2, (wob & 1) ? n : n - (n >> 2) - 1);
    PSG = 0xD0 | (throttle ? 7 : 10);
    PSG = 0xE4 | (offroad ? 1 : 2);
    PSG = 0xF0 | (offroad ? 5 : rpm > 6000 ? 12 : 15);
}
void engine_off(void) { PSG = 0xDF; PSG = 0xFF; }
