#include "game.h"

typedef struct { u16 y, sl, attr, x; } Sat;
static Sat sat[2][80 + 10];                         /* + slack: the limit is only tested per frame */
__attribute__((externally_visible, used)) u16 *spr_ptr; static u16 bufn;
__attribute__((externally_visible, used)) u16 spr_count;

void spr_begin(void) { bufn ^= 1; spr_ptr = (u16*) sat[bufn]; spr_count = 0; }

__attribute__((noinline)) void spr_raw(s16 x, s16 y, u16 size, u16 attr)
{
    if (spr_count >= 80) return;
    spr_count++;
    *spr_ptr++ = y + 128; *spr_ptr++ = size << 8 | spr_count; *spr_ptr++ = attr; *spr_ptr++ = x + 128;
}

void spr_end(void)
{
    if (!spr_count) spr_raw(-128, -128, 0, 0);
    if (spr_count > 80) { spr_ptr -= (spr_count - 80) * 4; spr_count = 80; }
    spr_ptr[-3] &= 0xFF00;
    DMA_queueDmaFast(DMA_VRAM, sat[bufn], VR_SAT, spr_count * 4, 2);
}
