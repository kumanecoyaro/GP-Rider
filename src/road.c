/* Road geometry: curvature is integrated into a grid of centre-line points, both road edges
 * are projected, rolled with the camera and then scan-converted into the per-line tables. */
#include "game.h"

#define GRID 31                                         /* 8 m steps -> 248 m */
#define NS   13

__attribute__((externally_visible, used)) s16 r_sin; s16 horizon_y;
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
    s32 avg;

    cam_seg = seg; cam_x = camx;
    r_sin = roll * 55;                                  /* 64 -> sin 12.4 deg */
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
    /* keep the far end of the road on the horizon, remember the overall pitch */
    avg = div16(gy[GRID] * 128L, GRID);
    s16 g = 0, *oy = gy + 1;
    for (k = GRID; k; k--) { g += (s16) avg; *oy++ -= g >> 7; }
    horizon_y = HORIZON + bump - (s16) (avg >> 8);
    at_hy = horizon_y << 3; at_camx = camx;
}

/* Camera roll.  cos is taken as 1 (2 % off at the 12 degree limit): the picture is sheared both
 * ways, which is also exactly what plane B does. */
static inline void rotate(s16 X, s16 Y, s16 *ox, s16 *oy)
{
    *ox = X + sh14(mul16(Y, r_sin)) + pivot_x;
    *oy = Y - sh14(mul16(X, r_sin));
}

s16 road_far_x(void) { s16 x, y; road_at(230 * 256); road_lat(0, &x, &y); return x; }

/* polyline (near -> far) to x-per-line; returns the topmost line written */
static __attribute__((noinline)) s16 scan_edge(const s16 *px, const s16 *py, s16 *out)
{
    s16 y = BAR_LINE - 1, i = NS - 2;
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

__attribute__((noinline)) void road_raster(void)
{
    s16 ax[NS], ay[NS], bx[NS], by[NS]; u16 i; s16 y;
    s16 hy = horizon_y << 3;

    for (i = 0; i < NS; i++)
    {
        u16 k = samp[i].k, f = samp[i].f; s16 sc = samp[i].sc;
        s16 cx = gx[k] + (s16) (mul16(gx[k + 1] - gx[k], f) >> 8);
        s16 cy = gy[k] + (s16) (mul16(gy[k + 1] - gy[k], f) >> 8);
        s32 X = mul16(cx, sc) >> 10;
        s16 Y = sh13(mul16(CAM_H - (cy << 3), sc));
        if (X > 8000) X = 8000; else if (X < -8000) X = -8000;
        s16 cxp, cyp, L, d;
        X -= sh13(mul16(cam_x, sc));
        rotate((s16) X, Y, &cxp, &cyp);
        cyp += hy;
        L = sh13(mul16(HALF_W, sc)); d = sh14(mul16(L, r_sin));
        ax[i] = cxp - L; ay[i] = cyp + d; bx[i] = cxp + L; by[i] = cyp - d;
    }
    s16 ta = scan_edge(ax, ay, lx), tb = scan_edge(bx, by, rx);
    s16 top = ta;
    if (tb < ta) { s16 v = lx[ta]; for (y = ta - 1; y >= tb; y--) lx[y] = v; top = tb; }
    else         { s16 v = rx[tb]; for (y = tb - 1; y >= ta; y--) rx[y] = v; }

    /* --- plane A --- */
    sky_rows = top >> 3; if (sky_rows > 11) sky_rows = 11; else if (sky_rows < 7) sky_rows = 7;
    y = sky_rows << 3;
    s16 *hs = hsa_tab + y, *vs = vs_tab + (y - TOP_LINE);
    for (; y < top; y++) { *vs++ = -y; *hs++ = 0; }
    const s16 *l = lx + y, *r = rx + y;
    s16 n = BAR_LINE - 1 - y;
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
            : [lim] "r" ((s16) 956), [m] "r" ((s16) -512) : "cc", "memory");
        if (n < 0) break;
        /* wider than the art (or folded over): keep the visible edge */
        s16 a = l[-1], b = r[-1];
        if (b < a) { w = 1; c = a; }
        else { w = 239; if (a > -40) c = a + 478; else if (b < 360) c = b - 478; else c = 160; }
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
        /* lines where the border enters / leaves the 320 pixels */
        s16 u0 = (s16) (mul16(r_sin > 0 ? 324 - x0 : x0 + 4, t) >> 8), u1 = (s16) (mul16(r_sin > 0 ? x0 + 4 : 324 - x0, t) >> 8);
        s16 a = horizon_y - u0, b = horizon_y + u1, sky, gnd, bias;
        if (a < 0) a = 0;
        if (b > 224) b = 224;
        s32 st = (s32) q << 11, acc = ((s32) x0 << 16);
        if (r_sin > 0) { acc += mul16(horizon_y - a, q) << 11; st = -st; bias = -512; sky = 330 - 512; gnd = -10 - 512; }
        else           { acc -= mul16(horizon_y - a, q) << 11; bias = 0; sky = -10; gnd = 330; }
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
