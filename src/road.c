/* Road geometry: curvature is integrated into a grid of centre-line points, both road edges
 * are projected, rolled with the camera and then scan-converted into the per-line tables. */
#include "game.h"

#define GRID 31                                         /* 8 m steps -> 248 m */
#define NS   11
#define HP(z) (s16) (HALF_W * 65536.0 / (z) / 8192)
static s16 samp_y[NS]; s16 road_crest[NS + 1];     /* height of the road on the screen; the highest point so far, 1/8 px */
__attribute__((externally_visible, used)) s16 at_up;     /* road_at(): the same for that distance */
const u8 road_near[32] = { 0, 2, 3, 4, 5, 6, 6, 7, 7, 7, 8, 8, 8, 8, 9, 9, 9, 9, 9, 9, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 11, 11 };        /* samples up to z >> 11 */

__attribute__((externally_visible, used)) s16 r_sin; s16 horizon_y; s16 world_hy; static s16 road_hy;      /* top of the ground as drawn, the true horizon, and eye level along the road */
static s16 pitch; static u16 pitch_ok;           /* camera pitch, slope * 8 */
#define PITCH_DOWN 540                          /* the horizon must not go up behind the score */
u16 cam_seg;
__attribute__((externally_visible, used)) s16 gx[GRID + 1], gy[GRID + 1];       /* 1/32 m */
__attribute__((externally_visible, used)) s16 cam_x; __attribute__((externally_visible, used)) s16 pivot_x;
static s16 lx[224], rx[224];
__attribute__((externally_visible, used)) s16 at_x, at_y, at_sc, at_hy, at_camx;   /* road_at() state, 1/8 px */


/* sample distances for the edges, with scale = 256 / z as 8.8 */
#define SM(z) { (u16) ((z) / 8), (u16) (((z) / 8 - (int) ((z) / 8)) * 256), (s16) (65536.0 / (z)) }
static const struct { u16 k, f; s16 sc; } samp[NS] = {
    SM(4.6), SM(7.0), SM(11.0), SM(17.0), SM(25.0), SM(36.0), SM(52.0), SM(75.0), SM(110.0), SM(160.0), SM(235.0) };
#define PJ(z) { (s16) ((z) / 8) * 2, (s16) (((z) / 8 - (int) ((z) / 8)) * 256), (s16) (65536.0 / (z)), HP(z) }
static const struct { s16 k, f, sc, half; } proj[NS] = {        /* the same with half the road, 1/8 px */
    PJ(4.6), PJ(7.0), PJ(11.0), PJ(17.0), PJ(25.0), PJ(36.0), PJ(52.0), PJ(75.0), PJ(110.0), PJ(160.0), PJ(235.0) };

__attribute__((noinline)) void road_setup(s32 pos, s16 camx, s16 roll, s16 bump)
{
    u16 seg = (u16) (pos >> 11), f = ((u16) pos >> 3) & 255;

    cam_seg = seg; cam_x = camx;
    r_sin = roll * ROLL_TAN;                            /* tan, 2.14: 64 -> 23.6 deg */
    pivot_x = 160 * 8 - sh14(mul16(GROUND_DY * 8, r_sin));

    s16 p;
    {   /* camera pitch, see below */
        const s16 *ps = trk_slope + seg; s16 want = ps[0] + (s16) (mul16(ps[1] - ps[0], f) >> 8);
        if (!pitch_ok) { pitch = want << 3; pitch_ok = 1; }
        pitch += ((want << 3) - pitch) >> 3;
        p = pitch >> 3; if (p < -PITCH_DOWN) p = -PITCH_DOWN;
    }
    /* x'' = curvature, y' = slope, both interpolated between segments */
    {
        const s16 *pc = trk_curve + seg, *ps = trk_slope + seg; s16 *ox = gx, *oy = gy;
        s32 dx = -(s32) (*pc >> 1), x = 0, y = 0, c = *pc++, sl = *ps++, t, u; s16 n = GRID;
        asm volatile (
            "1: move.l %[x],%[t]\n asr.l #4,%[t]\n"
            "   move.w %[t],%[u]\n ext.l %[u]\n cmp.l %[t],%[u]\n beq.s 2f\n"           /* saturate */
            "   move.w #32000,%[u]\n tst.l %[t]\n bpl.s 2f\n neg.w %[u]\n"
            "2: move.w %[u],(%[ox])+\n"
            "   move.l %[y],%[t]\n asr.l #4,%[t]\n move.w %[t],(%[oy])+\n"
            "   move.w (%[pc]),%[t]\n sub.w %[c],%[t]\n beq.s 3f\n"
            "   muls.w %[f],%[t]\n asr.l #8,%[t]\n"
            "3: add.w %[c],%[t]\n ext.l %[t]\n add.l %[t],%[dx]\n add.l %[dx],%[x]\n move.w (%[pc])+,%[c]\n"
            "   move.w (%[ps]),%[t]\n sub.w %[s],%[t]\n beq.s 4f\n"
            "   muls.w %[f],%[t]\n asr.l #8,%[t]\n"
            "4: add.w %[s],%[t]\n sub.w %[p],%[t]\n ext.l %[t]\n add.l %[t],%[y]\n move.w (%[ps])+,%[s]\n"
            "   dbra %[n],1b"
            : [x] "+d" (x), [y] "+a" (y), [dx] "+d" (dx), [c] "+d" (c), [s] "+a" (sl), [n] "+d" (n), [t] "=&d" (t), [u] "=&d" (u),
              [ox] "+a" (ox), [oy] "+a" (oy), [pc] "+a" (pc), [ps] "+a" (ps)
            : [f] "d" (f), [p] "r" (p) : "cc", "memory");
    }
    /* The camera pitches with the machine: it looks along the road it is standing on, a moment late.  So a climb ends in
     * a crest with nothing but sky behind it, from the top of a hill the road drops out of sight, and going down
     * it lies open far ahead.  The horizon is where it is in the world: low while climbing, high going down. */
    {
        s16 top, i;
        road_hy = HORIZON + bump; world_hy = road_hy + (p >> 4);
        top = 32000; road_crest[0] = top;
        for (i = 0; i < NS; i++)
        {
            u16 k = samp[i].k; s16 cy = gy[k] + (s16) (mul16(gy[k + 1] - gy[k], samp[i].f) >> 8);
            s16 Y = sh13(mul16(CAM_H - (cy << 3), samp[i].sc));
            samp_y[i] = Y; if (Y < top) top = Y;
            road_crest[i + 1] = top;
        }
        i = (TOP_LINE + 3) * 8 - (road_hy * 8 + top);                   /* steep wall ahead: keep its top in the picture */
        if (i > 0) { i = (i >> 3) + 1; road_hy += i; world_hy += i; }
        horizon_y = road_hy + (top >> 3);                               /* the ground reaches up to the highest thing in view */
        if (world_hy < horizon_y) horizon_y = world_hy;
        at_hy = road_hy << 3; at_camx = camx;
    }
}

/* Camera roll: x += y tan, y -= x tan.  That is a true rotation enlarged by 1 / cos, so it holds at any
 * angle, and it is exactly what plane B does. */
static inline void rotate(s16 X, s16 Y, s16 *ox, s16 *oy)
{
    *ox = X + sh14(mul16(Y, r_sin)) + pivot_x;
    *oy = Y - sh14(mul16(X, r_sin));
}

void road_reset(void) { pitch_ok = 0; }

s16 road_far_x(void) { s16 x, y; road_at(230 * 256); road_lat(0, &x, &y); return x; }

/* The outline of the visible road, piece by piece and in any order: every line of the screen keeps the leftmost and the
 * rightmost x that it meets.  So it does not matter which edge goes over a crest first, or whether one comes down again. */
static s16 road_top, road_low;                  /* topmost line so far; lowest one still open */
static __attribute__((noinline)) void outline(s16 x0, s16 y0, s16 x1, s16 y1)
{
    s16 dy = y0 - y1, dx, q, y, n, lim;
    if (dy < 0) { q = x0; x0 = x1; x1 = q; q = y0; y0 = y1; y1 = q; dy = -dy; }
    y = y0 >> 3; if (y > road_low) y = road_low;
    n = (y1 >> 3) + 1; if (n < TOP_LINE) n = TOP_LINE;
    if (y < n) return;
    if (n < road_top) road_top = n;
    n = y - n;
    dx = x1 - x0; lim = dy << 6; if (dy > 500) lim = 32000;
    if (dx > lim) q = 16384; else if (dx < -lim) q = -16384;
    else q = div16((s32) dx << 8, dy);
    s32 st = (s32) q << 8, acc = ((s32) x0 << 13) + (mul16(y0 - (y << 3), q) << 5), t;
    s16 *l = lx + y + 1, *r = rx + y + 1;
    asm volatile (
        "1: move.l %[acc],%[t]\n swap %[t]\n"
        "   cmp.w -(%[l]),%[t]\n bge.s 2f\n move.w %[t],(%[l])\n"
        "2: cmp.w -(%[r]),%[t]\n ble.s 3f\n move.w %[t],(%[r])\n"
        "3: add.l %[st],%[acc]\n dbra %[n],1b"
        : [acc] "+d" (acc), [l] "+a" (l), [r] "+a" (r), [n] "+d" (n), [t] "=&d" (t) : [st] "d" (st) : "cc", "memory");
}

/* The same for the plain near part, where each edge simply goes on upwards: no comparing, half the time */
static inline __attribute__((always_inline)) void edge(s16 x0, s16 y0, s16 x1, s16 y1, s16 *out)
{
    s16 dy = y0 - y1, dx, q, y = y0 >> 3, n = (y1 >> 3) + 1, lim;
    if (y > BAR_LINE - 1) y = BAR_LINE - 1;
    if (n < TOP_LINE) n = TOP_LINE;
    if (y < n) return;
    if (n < road_top) road_top = n;
    n = y - n;
    dx = x1 - x0; lim = dy << 6; if (dy > 500) lim = 32000;
    if (dx > lim) q = 16384; else if (dx < -lim) q = -16384;
    else q = div16((s32) dx << 8, dy);
    s32 st = (s32) q << 8, acc = ((s32) x0 << 13) + (mul16(y0 - (y << 3), q) << 5), t;
    s16 *o = out + y + 1;
    /* whole pixels in the low word, the fraction above it and one step ahead: its carry is the X bit of the next line */
    asm volatile ("swap %0" : "+d" (acc)); asm volatile ("swap %0" : "+d" (st)); t = st & 0xFFFF0000;
    asm volatile (
        "   move.w %[n],%%d0\n not.w %%d0\n and.w #7,%%d0\n add.w %%d0,%%d0\n add.w %%d0,%%d0\n lsr.w #3,%[n]\n add.l %[t],%[acc]\n jmp 1f(%%pc,%%d0.w)\n"
        "1: .rept 8\n move.w %[acc],-(%[o])\n addx.l %[st],%[acc]\n .endr\n dbra %[n],1b"
        : [acc] "+d" (acc), [o] "+a" (o), [n] "+d" (n) : [st] "d" (st), [t] "d" (t) : "d0", "cc", "memory");
}

static inline s16 *fill_b(s16 *hs, s16 n, s16 v)        /* n lines of plane B */
{
    if (n <= 0) return hs;
    if (n & 1) *hs++ = v;
    if ((n >>= 1)) { u32 w = (u16) v; w |= w << 16; n--; asm volatile ("   move.w %1,%%d0\n not.w %%d0\n and.w #7,%%d0\n add.w %%d0,%%d0\n lsr.w #3,%1\n jmp 1f(%%pc,%%d0.w)\n1: .rept 8\n move.l %2,(%0)+\n .endr\n dbra %1,1b" : "+a" (hs), "+d" (n) : "d" (w) : "d0", "cc", "memory"); }
    return hs;
}

/* from the first point straight down to the bottom */
static inline void down(s16 *o, s16 x, s16 y)
{
    s16 e = (y >> 3) + 1; if (e < TOP_LINE) e = TOP_LINE;
    if (e < road_top) road_top = e;
    fill_b(o + e, BAR_LINE - e, x);
}

/* The edge that the far end swung away from, where it climbs out of the picture at the side: below it there is road as well, from the side
 * of the screen (x = side) up to the edge.  Only the lines above all the rest are still to be had (t), a line can only show one stretch. */
static __attribute__((noinline)) void beside(const s16 *px, const s16 *py, s16 k, s16 t, s16 side, s16 *at_side, s16 *at_edge)
{
    for (; k > 0; k--)
    {
        s16 x0 = px[k], y0 = py[k], y = y0 >> 3, n = (py[k - 1] >> 3) + 1, dy = y0 - py[k - 1], q;
        if (y >= t) y = t - 1;
        if (n < TOP_LINE) n = TOP_LINE;
        if (y < n) continue;
        s16 dx = px[k - 1] - x0, lim = dy > 500 ? 32000 : dy << 6;
        q = dx > lim ? 16384 : dx < -lim ? -16384 : div16((s32) dx << 8, dy);
        s32 acc = ((s32) x0 << 13) + ((s32) mul16(y0 - (y << 3), q) << 5), st = (s32) q << 8;
        for (; y >= n; y--) { at_side[y] = side; at_edge[y] = acc >> 16; acc += st; }
        t = n; if (t < road_top) road_top = t;
    }
}

#define FOLD(t_) { s16 l_ = (t_) >> 3; plain = 0; if (l_ < road_low) road_low = l_; }
__attribute__((noinline)) void road_raster(void)
{
    s16 P[4][NS], *const ax = P[0], *const ay = P[1], *const bx = P[2], *const by = P[3]; u16 i; s16 y;      /* the offsets are known below */
    s16 hy = road_hy << 3, far;

    {   /* both edges at each distance: as road_at(), all in registers */
        const s16 *q = &proj[0].k, *py = samp_y, *g = gx; s16 *o = P[0]; i = NS - 1;
        asm volatile (
            "1: move.w (%[q])+,%%d0\n move.w 0(%[g],%%d0.w),%%d1\n move.w 2(%[g],%%d0.w),%%d2\n sub.w %%d1,%%d2\n"
            "   muls.w (%[q])+,%%d2\n asr.l #8,%%d2\n add.w %%d2,%%d1\n"                         /* centre of the road there */
            "   move.w (%[q])+,%%d3\n muls.w %%d3,%%d1\n"
            "   cmp.l #8192000,%%d1\n ble.s 2f\n move.l #8192000,%%d1\n"
            "2: cmp.l #-8192000,%%d1\n bge.s 3f\n move.l #-8192000,%%d1\n"
            "3: lsl.l #6,%%d1\n swap %%d1\n"
            "   muls.w cam_x,%%d3\n lsl.l #3,%%d3\n swap %%d3\n sub.w %%d3,%%d1\n"               /* X */
            "   move.w (%[py])+,%%d2\n move.w %%d2,%%d0\n muls.w %[r],%%d0\n lsl.l #2,%%d0\n swap %%d0\n add.w %%d1,%%d0\n add.w %[pv],%%d0\n"
            "   muls.w %[r],%%d1\n lsl.l #2,%%d1\n swap %%d1\n sub.w %%d1,%%d2\n add.w %[hy],%%d2\n"
            "   move.w (%[q])+,%%d3\n move.w %%d0,%%d1\n sub.w %%d3,%%d0\n add.w %%d3,%%d1\n move.w %%d1,44(%[o])\n"
            "   muls.w %[r],%%d3\n lsl.l #2,%%d3\n swap %%d3\n move.w %%d2,%%d1\n add.w %%d3,%%d2\n sub.w %%d3,%%d1\n"
            "   move.w %%d2,22(%[o])\n move.w %%d1,66(%[o])\n move.w %%d0,(%[o])+\n dbra %[n],1b"
            : [q] "+a" (q), [py] "+a" (py), [o] "+a" (o), [n] "+d" (i)
            : [g] "a" (g), [r] "d" (r_sin), [pv] "r" (pivot_x), [hy] "r" (hy) : "d0", "d1", "d2", "d3", "cc", "memory");
    }
    {
        u32 *p = (u32*) (lx + TOP_LINE), *q = (u32*) (rx + TOP_LINE); s16 m = samp_y[0], run = 0, q0, plain = 1;
        u32 none_l = 0x02800280, none_r = 0xFD80FD80;        /* 640: not 1024, there the plane starts again and the middle of the road peeps in at the side */
        i = (BAR_LINE - TOP_LINE) / 8 - 1;
        asm volatile ("1: move.l %[a],(%[p])+\n move.l %[a],(%[p])+\n move.l %[a],(%[p])+\n move.l %[a],(%[p])+\n"
                      "   move.l %[b],(%[q])+\n move.l %[b],(%[q])+\n move.l %[b],(%[q])+\n move.l %[b],(%[q])+\n dbra %[n],1b"
                      : [p] "+a" (p), [q] "+a" (q), [n] "+d" (i) : [a] "d" (none_l), [b] "d" (none_r) : "cc", "memory");
        road_top = BAR_LINE; road_low = BAR_LINE - 1;
        /* Leaning a lot, the inner edge comes into the picture from the side: below its lowest point all is road */
        s16 ka = 0, kb = 0, ta, tb, xc = 0, xd = 0;                      /* first point used of each edge, its highest line */
        while (ka < 6 && ay[ka + 1] > ay[ka]) ka++;
        while (kb < 6 && by[kb + 1] > by[kb]) kb++;
        ta = ay[ka]; tb = by[kb];
        q0 = ka ? -320 * 8 : ax[0]; if (ta < BAR_LINE * 8) down(lx, q0 >> 3, ta);
        q0 = kb ? 640 * 8 : bx[0]; if (tb < BAR_LINE * 8) down(rx, q0 >> 3, tb);
        for (i = 0; i < NS - 1; i++)
        {
            s16 Y0 = samp_y[i], Y1 = samp_y[i + 1];
            if (Y1 >= m)
            {   /* behind the crest: the road ends in a line that leans with the camera */
                if (run) { outline(ax[i], ay[i], bx[i], by[i]); xc = ax[i]; xd = bx[i]; }
                run = plain = 0; continue;
            }
            s16 x0 = ax[i], y0 = ay[i], x1 = bx[i], y1 = by[i], x2 = ax[i + 1], y2 = ay[i + 1], x3 = bx[i + 1], y3 = by[i + 1];
            if (Y0 > m)
            {   /* it comes into view again on the way */
                s16 f = div16((s32) (Y0 - m) << 8, Y0 - Y1);
                x0 += (s16) (mul16(x2 - x0, f) >> 8); y0 += (s16) (mul16(y2 - y0, f) >> 8);
                x1 += (s16) (mul16(x3 - x1, f) >> 8); y1 += (s16) (mul16(y3 - y1, f) >> 8);
                if (x1 < xc) FOLD(ta) else if (x0 > xd) FOLD(tb)
            }
            /* A line can only show one stretch of road.  Where the far end swings back down beside the near part, the near
             * one has the line and the far one is seen above it. */
            if (i >= ka)
            {
                if (y2 > y0) { if (x2 < x0) FOLD(ta) else FOLD(tb) }
                if (plain) { edge(x0, y0, x2, y2, lx); ta = y2; } else { outline(x0, y0, x2, y2); if (road_low == BAR_LINE - 1 && y2 < ta) ta = y2; }
            }
            if (i >= kb)
            {
                if (y3 > y1) { if (x3 < x1) FOLD(ta) else FOLD(tb) }
                if (plain) { edge(x1, y1, x3, y3, rx); tb = y3; } else { outline(x1, y1, x3, y3); if (road_low == BAR_LINE - 1 && y3 < tb) tb = y3; }
            }
            m = Y1; run = 1;
        }
        if (run) outline(ax[i], ay[i], bx[i], by[i]);
        /* only if the far end does not climb a lot itself: between the two it would all be road */
        far = road_top;
        if (ka && (ay[ka] >> 3) - far < 30) beside(ax, ay, ka, far, -320, lx, rx);
        else if (kb && (by[kb] >> 3) - far < 30) beside(bx, by, kb, far, 640, rx, lx);
    }
    s16 top = road_top;

    /* --- plane A --- */
    sky_rows = top >> 3; if (sky_rows > 11) sky_rows = 11; else if (sky_rows < 7) sky_rows = 7;
    y = sky_rows << 3;
    s16 *hs = hsa_tab + y, *vs = vs_tab + (y - TOP_LINE);
    for (; y < top; y++) { *vs++ = -y; *hs++ = 0; }
    const s16 *l = lx + y, *r = rx + y;
    s16 full = BAR_LINE, n;                      /* from here down there is nothing but road */
    while (full - 8 > y + 1 && lx[full - 8] <= -40 && rx[full - 8] >= 360) full -= 8;
    n = full - 1 - y;
    if (r_sin > 1000 || r_sin < -1000)
    {   /* Leaning: the width changes by more than 4 px a line, but the row can only be chosen on even lines (odd ones get
         * the next row).  So hang the picture on the outer edge, which is the long one, with the row really shown.
         * Where the inner edge is out of sight the width is free: take the row whose shade suits the distance. */
        s16 nat = (y - road_hy) * 7, w, q, t, k = r_sin > 0 ? 336 : 16;
        if (y & 1) { s16 c = r_sin > 0 ? *l : *r; l++; r++; *hs++ = c - 512; *vs++ = -y; y++; n--; nat += 7; }
        s16 rest = 0;
        if (far > y + 2 && road_top < far) { s16 a = (far - y) >> 1; rest = ((n + 1) >> 1) - a; n = a * 2 - 1; nat = 300 - 14 * a; }       /* the part above the far end */
        n = (n + 1) >> 1;                                       /* pairs of lines; the last is an even one */
        /* first line: row = min(w, max(needed, nat)) / 4; q = width needed to reach the side of the screen */
#define ROW  "   cmp.w %[q],%[w]\n ble.s 3f\n cmp.w %[nat],%[q]\n bge.s 2f\n move.w %[nat],%[q]\n" \
             "2: cmp.w %[q],%[w]\n ble.s 3f\n move.w %[q],%[w]\n" \
             "3: asr.w #2,%[w]\n bpl.s 4f\n moveq #0,%[w]\n" \
             "4: cmp.w #238,%[w]\n ble.s 5f\n move.w #238,%[w]\n5:\n"
#define TAIL "   sub.w %[y],%[w]\n move.w %[w],(%[vs])+\n addq.l #2,%[vs]\n addq.w #2,%[y]\n add.w #14,%[nat]\n dbra %[n],1b"
#define REGS : [l] "+a" (l), [r] "+a" (r), [hs] "+a" (hs), [vs] "+a" (vs), [y] "+d" (y), [n] "+d" (n), [nat] "+d" (nat), \
               [w] "=&d" (w), [q] "=&d" (q), [t] "=&d" (t) : [k] "r" (k) : "cc", "memory"
        while (--n >= 0)
        {
            if (r_sin > 0) asm volatile (
                "1: move.w (%[l])+,%[t]\n move.w (%[r])+,%[w]\n addq.l #2,%[r]\n"
                "   cmp.w #-630,%[t]\n bge.s 6f\n move.w #-630,%[t]\n"
                "6: sub.w %[t],%[w]\n move.w %[k],%[q]\n sub.w %[t],%[q]\n" ROW
                "   add.w %[w],%[t]\n add.w %[w],%[t]\n sub.w #512,%[t]\n move.w %[t],(%[hs])+\n"
                "   move.w (%[l])+,%[t]\n cmp.w #-630,%[t]\n bge.s 7f\n move.w #-630,%[t]\n"
                "7: add.w %[w],%[t]\n add.w %[w],%[t]\n sub.w #510,%[t]\n move.w %[t],(%[hs])+\n" TAIL REGS);
            else asm volatile (
                "1: move.w (%[r])+,%[t]\n move.w (%[l])+,%[q]\n addq.l #2,%[l]\n"
                "   cmp.w #950,%[t]\n ble.s 6f\n move.w #950,%[t]\n"
                "6: move.w %[t],%[w]\n sub.w %[q],%[w]\n move.w %[k],%[q]\n add.w %[t],%[q]\n" ROW
                "   sub.w %[w],%[t]\n sub.w %[w],%[t]\n sub.w #512,%[t]\n move.w %[t],(%[hs])+\n"
                "   move.w (%[r])+,%[t]\n cmp.w #950,%[t]\n ble.s 7f\n move.w #950,%[t]\n"
                "7: sub.w %[w],%[t]\n sub.w %[w],%[t]\n sub.w #514,%[t]\n move.w %[t],(%[hs])+\n" TAIL REGS);
            n = rest; rest = 0; nat = (y - road_hy) * 7;
        }
#undef ROW
#undef TAIL
#undef REGS
        n = -1;
    }
    while (n >= 0)
    {   /* normal lines: scroll = middle - 512, row = width / 4 */
        s16 w, c;
        asm volatile (
            "1: move.w (%[l])+,%[c]\n move.w (%[r])+,%[w]\n sub.w %[c],%[w]\n"
            "   cmp.w %[lim],%[w]\n bcc.s 2f\n"
            "   add.w %[c],%[c]\n add.w %[w],%[c]\n asr.w #1,%[c]\n add.w %[m],%[c]\n move.w %[c],(%[hs])+\n"
            "   lsr.w #2,%[w]\n sub.w %[y],%[w]\n move.w %[w],(%[vs])+\n addq.w #1,%[y]\n"
            "   dbra %[n],1b\n2:"
            : [l] "+a" (l), [r] "+a" (r), [hs] "+a" (hs), [vs] "+a" (vs), [y] "+d" (y), [n] "+d" (n), [w] "=&d" (w), [c] "=&d" (c)
            : [lim] "r" ((s16) 952), [m] "r" ((s16) -512) : "cc", "memory");
        if (n < 0) break;
        /* wider than the art (or folded over): keep the visible edge */
        s16 a = l[-1], b = r[-1];
        if (b < a) { w = 1; c = a; }
        else { w = 238; if (a > -40) c = a + 476; else c = b - 476; }
        *hs++ = c - 512; *vs++ = w - y; y++; n--;
    }
    {
        s16 w = (full - road_hy) * 7, k = (BAR_LINE - full) >> 1; y = full;
        for (; k; k--)
        {
            s16 q = w >> 2; if (q < 88) q = 88; else if (q > 238) q = 238;
            q -= y; hs[0] = hs[1] = 160 - 512; hs += 2; vs[0] = vs[1] = q; vs += 2; w += 14; y += 2;
        }
    }
    for (y = BAR_LINE; y < 224; y++) { *hs++ = 0; *vs++ = 240 - BAR_LINE; }

    /* --- plane B : sky | ground border.  Only the lines it crosses need computing --- */
    hs = hsb_tab;
    if (r_sin > -40 && r_sin < 40)
    {
        hs = fill_b(hs, horizon_y, -128); fill_b(hs, 224 - horizon_y, -640);
    }
    else
    {
        s16 sn = r_sin < 0 ? -r_sin : r_sin, x0 = pivot_x >> 3;
        s16 q = div16(16384L << 5, sn), t = sn >> 6;           /* 1/tan 11.5, tan 8.8 */
        s16 sf = 11; if (sn > 1100) { q = div16(16384L << 9, sn); sf = 7; }     /* steep: more digits */
        /* lines where the border enters / leaves the 320 pixels */
        s16 u0 = (s16) (mul16(r_sin > 0 ? 324 - x0 : x0 + 4, t) >> 8), u1 = (s16) (mul16(r_sin > 0 ? x0 + 4 : 324 - x0, t) >> 8);
        s16 a = horizon_y - u0, b = horizon_y + u1, sky, gnd, bias;
        if (a < 0) a = 0;
        if (b > 224) b = 224;
        s32 st = (s32) q << sf, acc = ((s32) x0 << 16);
        if (r_sin > 0) { acc += mul16(horizon_y - a, q) << sf; st = -st; bias = -512; sky = 330 - 512; gnd = -10 - 512; }
        else           { acc -= mul16(horizon_y - a, q) << sf; bias = 0; sky = -10; gnd = 330; }
        hs = fill_b(hs, a, sky);
        acc += (s32) bias << 16;
        if ((n = b - a - 1) >= 0)
        {
            s32 v;
            asm volatile ("1: move.l %0,%3\n swap %3\n move.w %3,(%1)+\n add.l %4,%0\n dbra %2,1b"
                          : "+d" (acc), "+a" (hs), "+d" (n), "=&d" (v) : "d" (st) : "cc", "memory");
        }
        fill_b(hs, 224 - b, gnd);
    }
}
