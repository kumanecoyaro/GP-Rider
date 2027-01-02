#ifndef GAME_H
#define GAME_H
#include <genesis.h>
#include "gfx_data.h"
#include "track.h"

/* ---- VRAM ------------------------------------------------------------- */
#define VR_WINDOW   0xB000              /* rows 0-6 used, the rest is recycled */
#define VR_SAT      0xB800
#define VR_PLANE_A  0xC000              /* 128x32 : road wedge, rows 30-31 = status bar */
#define VR_PLANE_B  0xE000              /* 128x32 : sky | ground, rows 28-31 recycled   */
#define VR_HSCROLL  0xFC00

#define T_PLANE     0
#define T_FONT      (T_PLANE + N_PLANE_TILES)
#define T_SHEET     (T_FONT + N_FONT_TILES)
#define T_PLAYER    (T_SHEET + N_SHEET_TILES)
#define T_NEEDLE    (T_PLAYER + PLAYER_TILES)
#define RIVAL_SLOTS 11                  /* rivals drawn at once: all of them */
#define T_POOL      (T_NEEDLE + NEEDLE_TILES)       /* rivals and roadside objects: all that is left */
_Static_assert(T_POOL + 336 <= (VR_WINDOW / 32), "VRAM overflow");

/* ---- screen layout / camera (keep in step with tools/gen_gfx.py) ------- */
#define TOP_LINE    56                  /* first road scanline  */
#define BAR_LINE    208                 /* status bar           */
#define HORIZON     92
#define GROUND_DY   112                 /* player's tyre is this far below the horizon */
#define CAM_H       589                 /* 2.3 m in 1/256 m */
#define HALF_W      2176                /* 8.5 m in 1/256 m */
#define KERB_X      1856                /* 7.25 m: the kerbs stand on the asphalt, from here to its edge */
#define TRACK_LEN   ((s32) N_SEG * 2048)        /* 1/256 m */
#define ROLL_MAX    64
#define ROLL_TAN    112                 /* camera roll per step of lean, tan 2.14: 64 steps = 23.6 degrees */

/* 16x16 multiplies / 32:16 shifts the compiler does not find by itself */
static inline s32 mul16(s16 a, s16 b) { s32 r = a; asm ("muls.w %1,%0" : "+d" (r) : "dmi" (b) : "cc"); return r; }
static inline u32 mulu16(u16 a, u16 b) { u32 r = a; asm ("mulu.w %1,%0" : "+d" (r) : "dmi" (b) : "cc"); return r; }
static inline s16 div16(s32 a, s16 b) { asm ("divs.w %1,%0" : "+d" (a) : "d" (b) : "cc"); return (s16) a; }
static inline u16 divu16(u32 a, u16 b) { asm ("divu.w %1,%0" : "+d" (a) : "d" (b) : "cc"); return (u16) a; }
static inline s16 sh16(s32 v) { asm ("swap %0" : "+d" (v) : : "cc"); return (s16) v; }
static inline s16 sh14(s32 v) { asm ("add.l %0,%0\n add.l %0,%0\n swap %0" : "+d" (v) : : "cc"); return (s16) v; }
static inline s16 sh13(s32 v) { asm ("add.l %0,%0\n add.l %0,%0\n add.l %0,%0\n swap %0" : "+d" (v) : : "cc"); return (s16) v; }

/* ---- raster.c ---------------------------------------------------------- */
void raster_init(void);
void raster_start(void);                /* enable H-ints  */
void raster_stop(void);
void raster_queue(void);                /* what has been written is to be shown next; go on with other tables */
void raster_flip(void);                 /* in vblank: show the tables built last */
extern s16 *hsa_tab, *hsb_tab;          /* 224 lines each, being built */
extern s16 *vs_tab;                     /* one word per line from TOP_LINE */
extern u16 sky_rows;                    /* 8-line rows above the road (>= 7), covered by the window */

/* ---- road.c ------------------------------------------------------------ */
extern s16 r_sin;                       /* 2.14 */
extern const u16 recip[7681];           /* 2^24 / z, index z >> 3 */
extern s16 horizon_y, world_hy;
void road_reset(void);                  /* new race: camera level with the road at once */
extern s16 road_crest[], at_up; extern const u8 road_near[32];
extern u16 cam_seg;
void road_setup(s32 pos, s16 camx, s16 roll, s16 bump);
void road_raster(void);
/* z: 1/256 m ahead of the camera, lat: 1/256 m from the centre line */
extern s16 at_x, at_y, at_sc;           /* 1/8 px */
static inline void road_at(u16 z_)      /* src/roadat.s: once per distance, */
{
    register u16 z asm ("d0") = z_;
    asm volatile ("jsr road_at_asm" : "+d" (z) : : "d1", "d2", "d3", "d4", "a0", "cc", "memory");
}
/* after road_at(): is that piece of road behind a crest? */
static inline u16 road_hidden(u16 z) { return at_up > road_crest[road_near[z >> 11]] + 12; }
static inline void road_lat(s16 lat, s16 *sx, s16 *sy)          /* then cheap lateral offsets */
{
    s16 L = sh13(mul16(lat, at_sc));
    *sx = (at_x + L) >> 3; *sy = (at_y - sh14(mul16(L, r_sin))) >> 3;
}
static inline void road_kerbs(s16 *l, s16 *ly, s16 *r, s16 *ry)
{
    s16 L = sh13(mul16(KERB_X, at_sc)), d = sh14(mul16(L, r_sin));
    *l = (at_x - L) >> 3; *ly = (at_y + d) >> 3; *r = (at_x + L) >> 3; *ry = (at_y - d) >> 3;
}
s16  road_far_x(void);

/* ---- spr.c ------------------------------------------------------------- */
#define A_PAL(p)  ((p) << 13)
#define A_FLIP    0x0800
#define A_PRI     0x8000
#define A_BEHIND  0x8000                /* for spr_add(): behind road and ground, only seen against the sky (over a crest) */
extern u16 spr_count, *spr_ptr;
void spr_begin(void);
void spr_back(u16 end);                 /* 0, 1: what is added in between is behind all other sprites */
/* culls, then appends the pieces of a frame to the sprite table (src/sprput.s) */
static inline void spr_add(u16 frame, u16 tile, s16 x_, s16 y_, u16 attr)
{
    register const Frame *f asm ("a0") = &frames[frame];
    register s16 x asm ("d0") = x_;
    register s16 y asm ("d1") = y_;
    register u16 a asm ("d2") = (attr ^ A_PRI) + tile;     /* road and ground have priority, too */
    if (tile == T_SHEET) a += frames[frame].first;  /* resident sheet: base + offset; bikes are streamed */
    asm volatile ("jsr spr_put" : "+a" (f), "+d" (x), "+d" (y), "+d" (a) : : "d3", "d4", "d5", "a1", "cc", "memory");
}
void spr_raw(s16 x, s16 y, u16 size, u16 attr);
void spr_end(void);                     /* closes the list and queues its DMA */

/* ---- game.c ------------------------------------------------------------ */
u16  title_run(void);                   /* -> 1 when MANUAL was picked */
void race_run(u16 manual);
void video_common(void);
void z80_int_passed(void);              /* wait until the Z80 has taken its interrupt */
u16 flip_vint(void);
void sound_vint(void);                  /* from the V-int */

/* ---- engine sound (PSG, driven by the 68000 next to XGM2) --------------- */
void engine_update(u16 rpm, u16 throttle, u16 offroad);
void engine_off(void);
#endif
