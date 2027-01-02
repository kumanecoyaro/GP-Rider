/* Per-line tables and the H-int chain.
 *
 *  plane B : hscroll only  -> sky/ground border at any angle  (After Burner II's trick)
 *  plane A : hscroll + a vscroll write on every 2nd line -> road wedge of any width
 *            (with the same vscroll the next line shows the next row of the wedge, which is right to a pixel)
 */
#include "game.h"

extern void hint_stage0(void);

static s16 hsa_buf[2][224], hsb_buf[2][224];
static s16 vs_buf[3][224 - TOP_LINE + 2];         /* shown, waiting, being written.  The others are copied in vblank: two will do */
typedef volatile u32 __attribute__((may_alias)) u32a;
static u16 cur, cur_vs;
static u32 vs_next; static u16 hint_next, win_next;
s16 *hsa_tab, *hsb_tab, *vs_tab;
u16 sky_rows = 7;
static u16 hint_first = 0x8A1B;
__attribute__((externally_visible, used)) volatile u32 vs_shown;
static volatile u16 running;

/* move.w (tab).l,0xC00000 / addq.w #4,tab.low / rte   (self modifying: 10 words) */
__attribute__((externally_visible, used)) u16 hint_ram[10];

static void on_vint(void)
{
    if (!running) return;
    SYS_setHIntCallback(hint_stage0);
    if (!flip_vint()) { z80_int_passed(); JOY_update(); sound_vint(); }
    *((vu16*) VDP_CTRL_PORT) = hint_first;              /* two of these periods end on the last sky line */
}

void raster_init(void)
{
    running = 0;
    hint_ram[0] = 0x33F9;
    hint_ram[3] = 0x00C0; hint_ram[4] = 0x0000;
    hint_ram[5] = 0x5879; *(u32a*) &hint_ram[6] = ((u32) &hint_ram[2]) | 0xFF0000;
    hint_ram[8] = 0x4E73;
    cur = cur_vs = 0; hsa_tab = hsa_buf[0]; hsb_tab = hsb_buf[0]; vs_tab = vs_buf[0];
    vs_shown = (u32) vs_buf[1] | 0xFF0000;
    SYS_setVIntCallback(on_vint);
}

void raster_start(void) { running = 1; on_vint(); VDP_setHInterrupt(TRUE); }
void raster_stop(void)  { running = 0; VDP_setHInterrupt(FALSE); }

void raster_queue(void)                         /* any time before raster_flip() */
{
    DMA_queueDmaFast(DMA_VRAM, hsa_tab, VR_HSCROLL, 224, 4);
    DMA_queueDmaFast(DMA_VRAM, hsb_tab, VR_HSCROLL + 2, 224, 4);
    vs_next = (u32) (vs_tab + (sky_rows - 7) * 8) | 0xFF0000; hint_next = 0x8A00 + sky_rows * 4 - 1; win_next = 0x9200 + sky_rows;
    cur ^= 1; if (++cur_vs == 3) cur_vs = 0;
    hsa_tab = hsa_buf[cur]; hsb_tab = hsb_buf[cur]; vs_tab = vs_buf[cur_vs];
}

__attribute__((noinline)) void raster_flip(void)
{
    vs_shown = vs_next; hint_first = hint_next;
    *((vu16*) VDP_CTRL_PORT) = hint_first;
    *((vu16*) VDP_CTRL_PORT) = win_next;
}
