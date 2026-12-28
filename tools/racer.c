/* Racing motorcycle and rider as signed distance functions, proportions taken from a race photograph (see README).
 * Called by bike3d.py:  racer W H scale cx foot lean yaw hang  -> W*H records of { u8 material, u8 light, u16 depth in mm }
 * x right, y up, z forward, metres; rear axle at z = 0.  lean > 0 falls to -x, yaw > 0 points the nose to -x.           */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
typedef struct { float x, y, z; } V;
#define F static inline
F V v(float x, float y, float z) { V r = { x, y, z }; return r; }
F V add(V a, V b) { return v(a.x + b.x, a.y + b.y, a.z + b.z); }
F V sub(V a, V b) { return v(a.x - b.x, a.y - b.y, a.z - b.z); }
F V mul(V a, float k) { return v(a.x * k, a.y * k, a.z * k); }
F float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
F float len(V a) { return sqrtf(dot(a, a)); }
F V nor(V a) { return mul(a, 1 / (len(a) + 1e-9f)); }
F V crs(V a, V b) { return v(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
F V mix(V a, V b, float t) { return add(mul(a, 1 - t), mul(b, t)); }
F float cl(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
F float smin(float a, float b, float k) { float h = cl(.5f + .5f * (b - a) / k, 0, 1); return b + (a - b) * h - k * h * (1 - h); }
F float cap(V p, V a, V b, float ra, float rb, float *t)
{
    V pa = sub(p, a), ba = sub(b, a); float h = cl(dot(pa, ba) / dot(ba, ba), 0, 1); *t = h;
    return len(sub(pa, mul(ba, h))) - ra - (rb - ra) * h;
}
F float ell(V p, V c, V s) { V q = sub(p, c); float a = len(v(q.x / s.x, q.y / s.y, q.z / s.z)), b = len(v(q.x / s.x / s.x, q.y / s.y / s.y, q.z / s.z / s.z)); return a * (a - 1) / (b + 1e-6f); }
F float box(V p, V c, V s, float r)
{
    V q = sub(p, c); q = v(fabsf(q.x) - s.x + r, fabsf(q.y) - s.y + r, fabsf(q.z) - s.z + r);
    return len(v(fmaxf(q.x, 0), fmaxf(q.y, 0), fmaxf(q.z, 0))) + fminf(fmaxf(q.x, fmaxf(q.y, q.z)), 0) - r;
}
/* must match MATS in bike3d.py */
enum { NONE, TYRE, RIM, ALU, DARK, PIPE, FAIR, PANEL, STRIPE, STRIPE2, SCREEN, LAMP, WHITE, BAND1, BAND2, NAVY, KNEE, BOOT, GLOVE, HELMET, HELMET2, VISOR };
typedef struct { float d; int m; } H;
#define PUT(d_, m_) do { float q_ = d_; if (q_ < h.d) { h.d = q_; h.m = m_; } } while (0)
static float YC, YS, LC, LS, LIFT, hang, lean;
static const float WIDE = 1.0f, RT = .115f;                 /* tyre section: radius up and down */

static void wheel(H *o, V p, float R, float r, float w, float rim)
{   /* p relative to the axle */
    H h = *o; float q = hypotf(p.y, p.z), a = fabsf(p.x);
    PUT(hypotf(q - (R - r), p.x * r / w) - r, TYRE);
    PUT(fmaxf(a - w * .62f, fabsf(q - rim) - .016f), RIM);
    PUT(fmaxf(a - w * .80f, q - .040f), ALU);
    {   /* five twin spokes, daylight between them */
        float g = atan2f(p.z, p.y) * 5 / 6.2831853f; g = fabsf(g - floorf(g) - .5f) * 6.2831853f / 5 * q;
        PUT(fmaxf(fmaxf(a - w * .35f, q - rim), fabsf(g - .024f) - .013f) * .8f, RIM);
    }
    *o = h;
}

static H machine(V p)
{
    H h = { 9, 0 }; float t, ax = fabsf(p.x), d, e; V m = v(ax, p.y, p.z);
    wheel(&h, v(p.x, p.y - .335f, p.z), .335f, RT, .175f, .200f);
    PUT(fmaxf(fabsf(ax - .185f) - .006f, hypotf(p.y - .335f, p.z) - .085f), RIM);
    {   /* front wheel and forks, hardly ever in sight */
        V q = v(p.x, p.y - .300f, p.z - 1.36f); wheel(&h, q, .300f, .070f, .080f, .200f);
        PUT(cap(m, v(.115f, .30f, 1.36f), v(.115f, .84f, 1.12f), .032f, .036f, &t), ALU);
    }
    /* swinging arm and foot rests */
    d = cap(m, v(.150f, .46f, .52f), v(.205f, .47f, .26f), .050f, .044f, &t); e = cap(m, v(.205f, .47f, .26f), v(.215f, .335f, .0f), .044f, .032f, &t);
    PUT(smin(d, e, .03f), ALU);
    PUT(cap(m, v(.12f, .47f, .34f), v(.300f, .50f, .20f), .018f, .018f, &t), ALU);
    PUT(box(p, v(0, .62f, .56f), v(.17f, .26f, .16f), .05f), DARK);
    PUT(box(p, v(0, .74f, .22f), v(.13f, .05f, .30f), .03f), DARK);
    /* tail: a wide cowl arched over the tyre, open below, its back plate carries two round exhausts */
    {
        float k = cl((p.z + .30f) / .80f, 0, 1), W = .195f + .035f * k, top = .985f - .05f * k; V q; float in, y = top - p.y, out;
        /* section: arch, legs reaching down at the sides, longest at the back */
        out = hypotf(fmaxf(ax - W + .10f, 0) , fmaxf(p.y - top + .10f, 0)) - .10f; out = fmaxf(out, fmaxf(ax - W, p.y - top));
        in = hypotf(fmaxf(ax - W + .125f, 0), fmaxf(p.y - top + .195f, 0)) - .085f;
        q.z = fabsf(p.z - .12f) - .40f; d = fmaxf(fmaxf(fmaxf(out, -in), q.z), .665f + .10f * k - p.y) * .85f;
        PUT(d, p.z < -.262f ? (y > .115f || ax > W - .035f ? STRIPE2 : PANEL) : y < .030f + .020f * k || ax < W - .055f ? FAIR : y < .085f ? STRIPE : y < .125f ? STRIPE2 : FAIR);
        for (int i = -1; i <= 1; i += 2)
        {
            float r = hypotf(p.x - i * .078f, p.y - .915f); d = fmaxf(r - .050f, fabsf(p.z + .18f) - .145f);
            PUT(d, r > .038f ? ALU : DARK);
        }
        PUT(box(p, v(0, .962f, -.284f), v(.030f, .010f, .012f), .006f), LAMP);
        PUT(ell(p, v(0, .985f, .12f), v(.135f, .055f, .26f)), FAIR);
    }
    /* tank and the big fairing further on */
    PUT(ell(p, v(0, .96f, .76f), v(.180f, .13f, .24f)), FAIR);
    d = ell(p, v(0, .66f, 1.00f), v(.285f, .34f, .40f)) * .85f; e = ell(p, v(0, .93f, 1.24f), v(.235f, .17f, .28f)); d = smin(d, e, .09f);
    PUT(d, p.y < .46f ? PANEL : p.y < .50f ? STRIPE2 : p.y < .56f ? STRIPE : FAIR);
    PUT(ell(p, v(0, 1.05f, 1.15f), v(.17f, .14f, .22f)), SCREEN);
    PUT(cap(m, v(.10f, .95f, 1.02f), v(.32f, .95f, .94f), .017f, .017f, &t), DARK);
    return h;
}

enum { PEL, BAC, CHE, NEC, HEA, LSH, RSH, LEL, REL, LHA, RHA, LHI, RHI, LKN, RKN, LFO, RFO, LTO, RTO, NJ };
static const V J0[NJ] = {   /* straight on, tucked in */
    { 0, 1.045f, .30f }, { 0, 1.200f, .46f }, { 0, 1.320f, .64f }, { 0, 1.415f, .76f }, { 0, 1.530f, .84f },
    { -.225f, 1.335f, .64f }, { .225f, 1.335f, .64f }, { -.400f, 1.090f, .74f }, { .400f, 1.090f, .74f }, { -.300f, .965f, .95f }, { .300f, .965f, .95f },
    { -.120f, 1.010f, .32f }, { .120f, 1.010f, .32f }, { -.330f, .860f, .64f }, { .330f, .860f, .64f }, { -.285f, .565f, .20f }, { .285f, .565f, .20f }, { -.295f, .500f, .34f }, { .295f, .500f, .34f } };
static const V J1[NJ] = {   /* hanging off to the left, inside knee and elbow out */
    { -.215f, 1.000f, .26f }, { -.270f, 1.150f, .42f }, { -.330f, 1.275f, .60f }, { -.385f, 1.365f, .72f }, { -.450f, 1.470f, .80f },
    { -.540f, 1.170f, .60f }, { -.130f, 1.390f, .60f }, { -.590f, .960f, .76f }, { .190f, 1.190f, .74f }, { -.310f, .960f, .95f }, { .300f, .965f, .95f },
    { -.300f, .950f, .27f }, { -.095f, 1.035f, .28f }, { -.590f, .760f, .46f }, { .235f, .985f, .58f }, { -.300f, .540f, .18f }, { .285f, .580f, .18f }, { -.350f, .505f, .32f }, { .290f, .520f, .33f } };
static V J[NJ], HU, HR, HF;

static H rider(V p)
{
    H h = { 9, 0 }; float t, t2, d, e, al, side; V ax = nor(sub(J[CHE], J[PEL])), sh = nor(sub(J[RSH], J[LSH])), bk = nor(crs(sh, ax)); int s;
    if (bk.z > 0) bk = mul(bk, -1);
    {
        V q = add(p, mul(bk, dot(sub(p, J[BAC]), bk) * .15f));
        d = smin(cap(q, J[PEL], J[BAC], .160f, .160f, &t), cap(q, J[BAC], J[CHE], .160f, .175f, &t2), .07f);
        d = smin(d, cap(q, J[LSH], J[RSH], .108f, .108f, &t2), .10f);
        d = smin(d, cap(p, J[LHI], J[RHI], .155f, .155f, &t2), .07f);
        d = smin(d, cap(p, J[CHE], J[NEC], .095f, .070f, &t2), .06f);
    }
    al = dot(sub(p, J[PEL]), ax) / len(sub(J[CHE], J[PEL])); side = fabsf(dot(sub(p, J[BAC]), sh));
    PUT(d, al < .02f ? NAVY : al < .46f ? (side > .150f ? NAVY : WHITE) : al < .62f ? BAND1 : al < .82f ? BAND2 : NAVY);
    { V c = add(J[CHE], mul(bk, .105f)); PUT(cap(p, add(c, mul(ax, -.04f)), add(c, mul(ax, .13f)), .050f, .062f, &t), t > .5f ? WHITE : NAVY); }
    for (s = 0; s < 2; s++)
    {
        #define LIMB(A, B, ra, rb, M_) d = cap(p, J[A + s], J[B + s], ra, rb, &t); PUT(d, M_);
        LIMB(LSH, LEL, .105f, .080f, t < .42f ? NAVY : t < .58f ? BAND1 : t < .76f ? BAND2 : WHITE)
        LIMB(LEL, LHA, .078f, .056f, t < .72f ? NAVY : WHITE)
        PUT(ell(p, J[LHA + s], v(.054f, .050f, .060f)), GLOVE);
        LIMB(LHI, LKN, .145f, .100f, t < .62f ? NAVY : t < .74f ? BAND1 : t < .88f ? BAND2 : NAVY)
        PUT(ell(p, add(J[LKN + s], v(s ? .030f : -.030f, -.012f, .0f)), v(.080f, .092f, .096f)), KNEE);
        LIMB(LKN, LFO, .096f, .070f, t < .50f ? NAVY : BOOT)
        d = cap(p, J[LFO + s], J[LTO + s], .050f, .040f, &t); PUT(d, t < .6f ? BOOT : DARK);
    }
    {   /* helmet */
        V q = sub(p, J[HEA]), l = v(dot(q, HR), dot(q, HU), dot(q, HF)); int m = HELMET;
        d = ell(l, v(0, 0, 0), v(.128f, .148f, .165f)); e = box(l, v(0, -.080f, .06f), v(.092f, .055f, .11f), .045f); d = smin(d, e, .05f);
        d = smin(d, ell(l, v(0, .050f, -.140f), v(.060f, .035f, .055f)), .05f);
        if (l.z > .02f && l.y > -.050f && l.y < .055f) m = VISOR;
        else if (fabsf(l.x) < .034f) m = HELMET2; else if (l.y < -.075f) m = NAVY;
        PUT(d, m); PUT(cap(p, J[NEC], J[HEA], .066f, .075f, &t), DARK);
    }
    return h;
}

static H map(V w)
{   /* world -> machine: yaw, then roll on the lowest part of the round tyre */
    V p = v(w.x * YC + w.z * YS, w.y, -w.x * YS + w.z * YC); H a, b; float y;
    y = p.y - RT - .0f; p = v((p.x * LC + y * LS) / WIDE, -p.x * LS + y * LC + RT, p.z);
    a = machine(p); a.d *= .97f; b.d = ell(p, v(-.12f * hang, .96f, .50f), v(.80f, .85f, .85f)); if (b.d > .15f) { b.m = 0; } else b = rider(p);
    return b.d < a.d ? b : a;
}

int main(int argc, char **argv)
{
    if (argc < 9) return 1;
    int W = atoi(argv[1]), Hh = atoi(argv[2]), i, y; float sc = atof(argv[3]), cx = atof(argv[4]), foot = atof(argv[5]); lean = atof(argv[6]); float yaw = atof(argv[7]); hang = atof(argv[8]);
    const float CZ = 2.45f, CY = 1.02f; unsigned char *o = calloc(W * Hh, 4); V SUN = nor(v(-.40f, .78f, -.55f)), cam = v(0, CY, -CZ);
    YC = cosf(yaw); YS = sinf(yaw); LC = cosf(lean); LS = sinf(lean); LIFT = lean * .45f;
    for (i = 0; i < NJ; i++) J[i] = mix(J0[i], J1[i], hang);
    {   /* the rider keeps the head more upright than the machine and looks into the corner */
        float c = cosf(LIFT), s = sinf(LIFT), g = .12f + yaw * .20f + hang * .25f; HU = nor(v(s, c, -.20f)); HF = nor(v(-sinf(g), -.10f, cosf(g))); HR = nor(crs(HU, HF)); HF = crs(HR, HU);
    }
    #pragma omp parallel for schedule(dynamic, 4)
    for (y = 0; y < Hh; y++) for (int x = 0; x < W; x++)
    {
        V d = nor(v((x + .5f - cx) / (sc * CZ), -(y + .5f - (Hh - foot)) / (sc * CZ) - CY / CZ, 1)), p, n, hv; float t = CZ - 1.2f, df, ao, sh, l; H h = { 9, 0 }; int k; const float e = .002f;
        for (k = 0; k < 130; k++) { h = map(add(cam, mul(d, t))); if (h.d < .0008f) break; t += h.d * .75f; if (t > CZ + 3) break; }
        if (h.d >= .003f) continue;
        p = add(cam, mul(d, t));
        n = nor(v(map(add(p, v(e, 0, 0))).d - map(sub(p, v(e, 0, 0))).d, map(add(p, v(0, e, 0))).d - map(sub(p, v(0, e, 0))).d, map(add(p, v(0, 0, e))).d - map(sub(p, v(0, 0, e))).d));
        df = cl(dot(n, SUN), 0, 1); sh = 1; { V q = add(p, mul(n, .012f)); float u = .02f; for (k = 0; k < 40 && u < 1.6f && df > 0; k++) { float g = map(add(q, mul(SUN, u))).d; sh = fminf(sh, 10 * g / u); if (g < .001f) { sh = 0; break; } u += cl(g, .012f, .15f); } sh = cl(sh, 0, 1); }
        ao = cl(.40f + map(add(p, mul(n, .06f))).d / .06f * .60f, .25f, 1); hv = nor(sub(SUN, d));
        l = ao * (.20f + .14f * n.y + .66f * df * (.25f + .75f * sh)) + .40f * powf(cl(dot(n, hv), 0, 1), 24) * sh;
        k = (int) ((t - CZ + 4) * 1000); unsigned char *q = o + (y * W + x) * 4; q[0] = h.m; q[1] = (int) (cl(l, 0, .999f) * 256); q[2] = k & 255; q[3] = k >> 8;
    }
    fwrite(o, 4, W * Hh, stdout); return 0;
}
