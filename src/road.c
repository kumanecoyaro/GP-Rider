/* Road geometry: curvature is integrated into a grid of centre-line points, both road edges
 * are projected, rolled with the camera and then scan-converted into the per-line tables. */
#include "game.h"

#define GRID 31                                         /* 8 m steps -> 248 m */
#define NS   13
static s16 samp_y[NS]; s16 road_crest[NS + 1];     /* height of the road on the screen; the highest point so far, 1/8 px */
__attribute__((externally_visible, used)) s16 at_up;     /* road_at(): the same for that distance */
const u8 road_near[32] = { 0, 3, 5, 6, 7, 8, 8, 9, 9, 9, 10, 10, 10, 10, 10, 11, 11, 11, 11, 11, 11, 12, 12, 12, 12, 12, 12, 12, 12, 12, 13, 13 };        /* samples up to z >> 11 */

__attribute__((externally_visible, used)) s16 r_sin; s16 horizon_y; s16 world_hy; static s16 road_hy;      /* top of the ground as drawn, the true horizon, and eye level along the road */
static s16 pitch; static u16 pitch_ok;           /* camera pitch, slope * 8 */
#define PITCH_DOWN 540                          /* the horizon must not go up behind the score */
u16 cam_seg;
__attribute__((externally_visible, used)) s16 gx[GRID + 1], gy[GRID + 1];       /* 1/32 m */
static s16 cam_x; __attribute__((externally_visible, used)) s16 pivot_x;
static s16 lx[224], rx[224];
__attribute__((externally_visible, used)) s16 at_x, at_y, at_sc, at_hy, at_camx;   /* road_at() state, 1/8 px */


/* sample distances for the edges, with scale = 256 / z as 8.8 */
#define SM(z) { (u16) ((z) / 8), (u16) (((z) / 8 - (int) ((z) / 8)) * 256), (s16) (65536.0 / (z)) }
static const struct { u16 k, f; s16 sc; } samp[NS] = {
SM(4.6), SM(6.0), SM(8.0), SM(11.0), SM(15.0), SM(20.0), SM(28.0),
    SM(40.0), SM(56.0), SM(80.0), SM(115.0), SM(165.0), SM(235.0) };

__attribute__((noinline)) void road_setup(s32 pos, s16 camx, s16 roll, s16 bump)
{
    u16 seg = (u16) (pos >> 11), f = ((u16) pos >> 3) & 255, k;

    cam_seg = seg; cam_x = camx;
    r_sin = roll * ROLL_TAN;                            /* tan, 2.14: 64 -> 23.6 deg */
    pivot_x = 160 * 8 - sh14(mul16(GROUND_DY * 8, r_sin));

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
            "4: add.w %[s],%[t]\n ext.l %[t]\n add.l %[t],%[y]\n move.w (%[ps])+,%[s]\n"
            "   dbra %[n],1b"
            : [x] "+d" (x), [y] "+a" (y), [dx] "+d" (dx), [c] "+d" (c), [s] "+a" (sl), [n] "+d" (n), [t] "=&d" (t), [u] "=&d" (u),
              [ox] "+a" (ox), [oy] "+a" (oy), [pc] "+a" (pc), [ps] "+a" (ps)
            : [f] "d" (f) : "cc", "memory");
    }
    /* The camera pitches with the machine: it looks along the road it is standing on, a moment late.  So a climb ends in
     * a crest with nothing but sky behind it, from the top of a hill the road drops out of sight, and going down
     * it lies open far ahead.  The horizon is where it is in the world: low while climbing, high going down. */
    {
        const s16 *ps = trk_slope + seg; s16 want = ps[0] + (s16) (mul16(ps[1] - ps[0], f) >> 8), g = 0, *oy = gy + 1, top, i;
        if (!pitch_ok) { pitch = want << 3; pitch_ok = 1; }
        pitch += ((want << 3) - pitch) >> 3;
        s16 p = pitch >> 3; if (p < -PITCH_DOWN) p = -PITCH_DOWN;
        for (k = GRID; k; k--) { g += p; *oy++ -= g >> 4; }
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

/* polyline (near -> far) to x-per-line; returns the topmost line written */
static __attribute__((noinline)) s16 scan_edge(const s16 *px, const s16 *py, s16 *out, s16 y, s16 i)
{   /* i + 2 points, from line y upwards */
    do
    {
        s16 x0 = *px++, y0 = *py++, y1 = *py, dy = y0 - y1;
        if (dy <= 0) continue;
        s16 yl = y << 3;
        if (y1 >= yl) continue;                         /* completely below the current line */
        s16 dxs = *px - x0, q;
        s16 lim = dy << 6;
        if (dxs > lim) q = 16384; else if (dxs < -lim) q = -16384;
        else q = div16((s32) dxs << 8, dy);
        s16 e = (y1 >> 3) + 1; if (e < TOP_LINE) e = TOP_LINE;
        s16 n = y - e; if (n < 0) continue;
        s32 st = (s32) q << 8, acc = ((s32) x0 << 13) + (mul16(y0 - yl, q) << 5), t;
        s16 *o = out + y + 1; y = e - 1;
#define LN "move.l %0,%3\n swap %3\n move.w %3,-(%1)\n add.l %4,%0\n"
        if (!(n & 1)) asm volatile (LN : "+d" (acc), "+a" (o), "+d" (n), "=&d" (t) : "d" (st) : "cc", "memory");
        if ((n = ((n + 1) >> 1) - 1) >= 0)
        asm volatile ("1: " LN LN " dbra %2,1b"
                      : "+d" (acc), "+a" (o), "+d" (n), "=&d" (t) : "d" (st) : "cc", "memory");
        if (y < TOP_LINE) break;
    } while (--i >= 0);
    return y + 1;
}

static inline s16 *fill_b(s16 *hs, s16 n, s16 v)        /* n lines of plane B */
{
    if (n <= 0) return hs;
    if (n & 1) *hs++ = v;
    if ((n >>= 1)) { u32 w = (u16) v; w |= w << 16; n--; asm volatile ("1: move.l %2,(%0)+\n dbra %1,1b" : "+a" (hs), "+d" (n) : "d" (w) : "cc", "memory"); }
    return hs;
}

/* The edge on the inside of the corner.  At big angles it does not come down the screen: near the camera it
 * rises again, out of the side of the picture, and everything below it is road.  far = value beyond that side. */
static s16 inner_edge(s16 *ix, s16 *iy, s16 *in, s16 *ox, s16 *oy, s16 *out, s16 *ptop, s16 far)
{
    s16 m = 0, k, y = BAR_LINE - 1, e;
    for (k = 1; k < NS; k++) if (iy[k] > iy[m]) m = k;
    if (m == 0) return scan_edge(ix, iy, in, y, NS - 2);
    if (iy[m] - iy[NS - 1] > 48)
    {   /* it still comes down for a while */
        e = iy[m] >> 3; if (e < TOP_LINE) e = TOP_LINE;
        for (; y > e; y--) in[y] = far;
        return scan_edge(ix + m, iy + m, in, y, NS - 2 - m);
    }
    /* it only rises: the other edge goes on round the far end and back along this one */
    s16 cx[NS + 1], cy[NS + 1], *a = cx, *b = cy;
    *a++ = ox[NS - 1]; *b++ = oy[NS - 1];
    for (k = NS - 1; k >= 0; k--) { *a++ = ix[k]; *b++ = iy[k]; }
    *ptop = e = scan_edge(cx, cy, out, *ptop - 1, NS - 1);
    for (; y >= e; y--) in[y] = far;
    return e;
}

__attribute__((noinline)) void road_raster(void)
{
    s16 ax[NS], ay[NS], bx[NS], by[NS]; u16 i; s16 y;
    s16 hy = road_hy << 3;

    for (i = 0; i < NS; i++)
    {
        u16 k = samp[i].k, f = samp[i].f; s16 sc = samp[i].sc;
        s16 cx = gx[k] + (s16) (mul16(gx[k + 1] - gx[k], f) >> 8);
        s32 X = mul16(cx, sc) >> 10;
        s16 Y = samp_y[i];
        if (X > 8000) X = 8000; else if (X < -8000) X = -8000;
        s16 cxp, cyp, L, d;
        X -= sh13(mul16(cam_x, sc));
        rotate((s16) X, Y, &cxp, &cyp);
        cyp += hy;
        L = sh13(mul16(HALF_W, sc)); d = sh14(mul16(L, r_sin));
        ax[i] = cxp - L; ay[i] = cyp + d; bx[i] = cxp + L; by[i] = cyp - d;
    }
    s16 ta, tb;
    if (r_sin >= 0) { ta = scan_edge(ax, ay, lx, BAR_LINE - 1, NS - 2); tb = inner_edge(bx, by, rx, ax, ay, lx, &ta, 640); }
    else            { tb = scan_edge(bx, by, rx, BAR_LINE - 1, NS - 2); ta = inner_edge(ax, ay, lx, bx, by, rx, &tb, -320); }
    s16 top = ta;
    if (ta != tb)
    {   /* one edge goes over the crest before the other: close the road along the crest, which leans with the camera */
        s16 *o = lx, lo = ta, v = lx[ta], d = rx[tb], st, acc; top = tb;
        if (ta < tb) { o = rx; lo = tb; v = rx[tb]; d = lx[ta]; top = ta; }
        d -= v; if (d > 1000) d = 1000; else if (d < -1000) d = -1000;
        st = div16((s32) d << 5, lo - top); acc = 0;
        for (y = lo - 1; y >= top; y--) { acc += st; o[y] = v + (acc >> 5); }
    }

    /* --- plane A --- */
    sky_rows = top >> 3; if (sky_rows > 11) sky_rows = 11; else if (sky_rows < 7) sky_rows = 7;
    y = sky_rows << 3;
    s16 *hs = hsa_tab + y, *vs = vs_tab + (y - TOP_LINE);
    for (; y < top; y++) { *vs++ = -y; *hs++ = 0; }
    const s16 *l = lx + y, *r = rx + y;
    s16 n = BAR_LINE - 1 - y;
    if (r_sin > 1000 || r_sin < -1000)
    {   /* Leaning: the width changes by more than 4 px a line, but the row can only be chosen on even lines (odd ones get
         * the next row).  So hang the picture on the outer edge, which is the long one, with the row really shown.
         * Where the inner edge is out of sight the width is free: take the row whose shade suits the distance. */
        s16 nat = (y - road_hy) * 5, w, q, t, k = r_sin > 0 ? 336 : 16;
        if (y & 1) { s16 c = r_sin > 0 ? *l : *r; l++; r++; *hs++ = c - 512; *vs++ = -y; y++; n--; nat += 5; }
        n = (n + 1) >> 1;                                       /* pairs of lines; the last is an even one */
        /* first line: row = min(w, max(needed, nat)) / 4; q = width needed to reach the side of the screen */
#define ROW  "   cmp.w %[q],%[w]\n ble.s 3f\n cmp.w %[nat],%[q]\n bge.s 2f\n move.w %[nat],%[q]\n" \
             "2: cmp.w %[q],%[w]\n ble.s 3f\n move.w %[q],%[w]\n" \
             "3: asr.w #2,%[w]\n bpl.s 4f\n moveq #0,%[w]\n" \
             "4: cmp.w #238,%[w]\n ble.s 5f\n move.w #238,%[w]\n5:\n"
#define TAIL "   sub.w %[y],%[w]\n move.w %[w],(%[vs])+\n addq.l #2,%[vs]\n addq.w #2,%[y]\n add.w #10,%[nat]\n dbra %[n],1b"
#define REGS : [l] "+a" (l), [r] "+a" (r), [hs] "+a" (hs), [vs] "+a" (vs), [y] "+d" (y), [n] "+d" (n), [nat] "+d" (nat), \
               [w] "=&d" (w), [q] "=&d" (q), [t] "=&d" (t) : [k] "r" (k) : "cc", "memory"
        if (--n >= 0)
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
        else { w = 238; if (a > -40) c = a + 476; else if (b < 360) c = b - 476; else c = 160; }
        *hs++ = c - 512; *vs++ = w - y; y++; n--;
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
