#include "game.h"
#include "resources.h"
#include "songs.h"

static void text(u16 x, u16 y, const char *s, u16 on)
{
    u16 buf[40], n = 0;
    while (s[n]) { u16 i = 0; while (CH8[i] != s[n]) i++; buf[n++] = on && i ? (N_TITLE_TILES + i) | A_PRI : 0; }
    DMA_doDma(DMA_VRAM, buf, VR_PLANE_A + y * 256 + x * 2, n, 2);
}

/* like SYS_doVBlankProcess(), but that takes the Z80 bus on the very line of its interrupt, and the music loses a step */
static void next_frame(void) { VDP_waitVSync(); z80_int_passed(); JOY_update(); }

u16 title_run(void)
{
    static u16 manual; u16 old = 0xFFFF, y, t = 0, col[64];
    raster_init();
    PAL_setColors(0, palette_black, 64, CPU);
    video_common();
    VDP_setScrollingMode(HSCROLL_PLANE, VSCROLL_PLANE);
    VDP_setHorizontalScroll(BG_A, 0); VDP_setHorizontalScroll(BG_B, 0); VDP_setVerticalScroll(BG_A, 0); VDP_setVerticalScroll(BG_B, 0);
    VDP_setWindowVPos(FALSE, 0);
    VDP_loadTileData((u32*) title_tiles, 0, N_TITLE_TILES, DMA);
    VDP_loadTileData((u32*) font_tiles, N_TITLE_TILES, 64, DMA);
    for (y = 0; y < 28; y++)
    {
        DMA_doDma(DMA_VRAM, (void*) (title_a + y * 80), VR_PLANE_A + y * 256, 40, 2);
        DMA_doDma(DMA_VRAM, (void*) (title_b + y * 80), VR_PLANE_B + y * 256, 40, 2);
    }
    memcpy(col, title_pal, 128); col[0] = 0; col[1] = 0;
    PAL_setColors(0, col, 64, CPU);
    VDP_setBackgroundColor(1);
    VDP_setEnable(TRUE);
    XGM2_play(bgm_title);
    text(2, 24, "SUZUKA 4 LAPS", 1);
    while (TRUE)
    {
        u16 p = JOY_readJoypad(JOY_1);
        next_frame();
        t++;
        text(2, 26, "PUSH START BUTTON", !(t & 32));
        text(27, 25, manual ? " AUTOMATIC" : ">AUTOMATIC", 1);
        text(27, 26, manual ? ">MANUAL   " : " MANUAL   ", 1);
        if ((p & (BUTTON_UP | BUTTON_DOWN)) && !(old & (BUTTON_UP | BUTTON_DOWN))) { manual ^= 1; XGM2_playPCM(sfx_bump, sizeof(sfx_bump), SOUND_PCM_CH2); }
        if ((p & BUTTON_START) && !(old & BUTTON_START)) break;
        if (p) t = 0;
        old = p;
        if (t > 60 * 24) { XGM2_stop(); return 2; }                    /* attract mode */
    }
    XGM2_playPCM(sfx_beep_hi, sizeof(sfx_beep_hi), SOUND_PCM_CH2);
    XGM2_fadeOutAndStop(30);
    for (t = 0; t < 36; t++) { text(2, 26, "PUSH START BUTTON", !(t & 4)); next_frame(); }
    return manual;
}
