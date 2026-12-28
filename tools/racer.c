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
F float ss(float a, float b, float x) { x = cl((x - a) / (b - a), 0, 1); return x * x * (3 - 2 * x); }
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
static float BEND, RC, RS, YC, YS, LC, LS, LIFT, hang, lean;
static const float WIDE = 1.0f, RT = .110f;                 /* tyre section: radius up and down */
#define RR .400f                                            /* arcade sized rear wheel */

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
    wheel(&h, v(p.x, p.y - RR, p.z), RR, RT, .128f, .245f);
    PUT(fmaxf(fabsf(ax - .135f) - .006f, hypotf(p.y - RR, p.z) - .110f), RIM);
    /* swinging arm, foot rests, a pipe on the right */
    d = cap(m, v(.140f, .62f, .52f), v(.165f, .58f, .26f), .045f, .040f, &t); e = cap(m, v(.165f, .58f, .26f), v(.165f, .400f, .0f), .040f, .030f, &t);
    PUT(smin(d, e, .03f), ALU);
    PUT(cap(m, v(.12f, .60f, .34f), v(.260f, .62f, .20f), .018f, .018f, &t), ALU);
    PUT(cap(p, v(.205f, .60f, .05f), v(.190f, 1.02f, .20f), .036f, .040f, &t), PIPE);
    PUT(box(p, v(0, .86f, .60f), v(.20f, .32f, .14f), .05f), DARK);
    PUT(box(p, v(0, .99f, .24f), v(.17f, .06f, .30f), .03f), DARK);
    PUT(cap(m, v(.06f, .93f, -.05f), v(.10f, .99f, .20f), .012f, .012f, &t), ALU);
    /* tail: a wide cowl arched over the tyre, open below; its back plate carries two round exhausts */
    {
        float k = cl((p.z + .30f) / .85f, 0, 1), W = .225f + .030f * k, top = 1.240f - .07f * k, y = top - p.y, slope = ax - W + .70f * fmaxf(0, .125f - y), out, in, edge;
        /* section: a trapezoid with a rounded top; the hollow under it is open to the back */
        edge = .155f + .24f * ss(.10f, .75f, k); out = fmaxf(fmaxf(slope * .86f, -y), y - edge);
        in = fmaxf(fmaxf(ax - W + .030f, .130f - y), -.255f - p.z);
        d = smin(-fmaxf(-out, -9), 9, .001f); d = fmaxf(fmaxf(d, -in), fabsf(p.z - .10f) - .40f) * .80f;
        PUT(d, in < .004f && p.z > -.29f ? DARK : y > edge - .028f ? STRIPE2 : p.z < -.280f ? PANEL : y > edge - .050f ? STRIPE : FAIR);
        for (int i = -1; i <= 1; i += 2)
        {
            float r = hypotf(p.x - i * .070f, p.y - 1.165f); d = fmaxf(r - .041f, fabsf(p.z + .20f) - .125f);
            PUT(d, r > .031f ? ALU : DARK);
        }
        PUT(box(p, v(0, 1.212f, -.300f), v(.026f, .010f, .012f), .006f), LAMP);
        PUT(ell(p, v(0, 1.225f, .16f), v(.140f, .060f, .30f)), FAIR);
    }
    /* tank and the big fairing further on; its lower edge shows as a coloured line beside the legs */
    PUT(ell(p, v(0, 1.08f, .74f), v(.180f, .13f, .24f)), FAIR);
    d = ell(p, v(0, .74f, .98f), v(.300f, .42f, .44f)) * .85f; e = ell(p, v(0, 1.05f, 1.22f), v(.250f, .17f, .28f)); d = smin(d, e, .09f);
    PUT(d, p.y < .50f ? PANEL : p.y < .56f ? STRIPE2 : p.y < .62f ? STRIPE : FAIR);
    PUT(ell(p, v(0, 1.17f, 1.13f), v(.17f, .13f, .22f)), SCREEN);
    PUT(cap(m, v(.10f, 1.06f, 1.02f), v(.34f, 1.05f, .92f), .017f, .017f, &t), DARK);
    return h;
}

enum { PEL, BAC, CHE, NEC, HEA, LSH, RSH, LEL, REL, LHA, RHA, LHI, RHI, LKN, RKN, LFO, RFO, LTO, RTO, NJ };
static const V J0[NJ] = {   /* straight on, the back rises behind the tail */
    { 0, 1.100f, .32f }, { 0, 1.210f, .44f }, { 0, 1.300f, .58f }, { 0, 1.370f, .68f }, { 0, 1.475f, .76f },
    { -.215f, 1.290f, .54f }, { .215f, 1.290f, .54f }, { -.360f, 1.080f, .62f }, { .360f, 1.080f, .62f }, { -.320f, 1.030f, .90f }, { .320f, 1.030f, .90f },
    { -.130f, 1.080f, .34f }, { .130f, 1.080f, .34f }, { -.290f, .930f, .58f }, { .290f, .930f, .58f }, { -.215f, .600f, .22f }, { .215f, .600f, .22f }, { -.225f, .540f, .34f }, { .225f, .540f, .34f } };
static const V J1[NJ] = {   /* hanging off to the left; the inside leg stands out like a pillar */
    { -.250f, 1.110f, .26f }, { -.300f, 1.230f, .42f }, { -.330f, 1.310f, .58f }, { -.350f, 1.390f, .70f }, { -.360f, 1.500f, .80f },
    { -.500f, 1.200f, .56f }, { -.090f, 1.350f, .56f }, { -.540f, 1.000f, .74f }, { .230f, 1.250f, .52f }, { -.330f, 1.030f, .92f }, { .300f, 1.040f, .80f },
    { -.360f, 1.030f, .22f }, { -.080f, 1.130f, .30f }, { -.600f, .700f, .34f }, { .270f, 1.040f, .46f }, { -.350f, .470f, .12f }, { .240f, .640f, .20f }, { -.400f, .440f, .26f }, { .245f, .600f, .32f } };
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
        LIMB(LHI, LKN, .160f, .125f, NAVY)
        PUT(ell(p, add(J[LKN + s], v(s ? .030f : -.030f, -.012f, .0f)), v(.080f, .092f, .096f)), KNEE);
        LIMB(LKN, LFO, .118f, .085f, t < .80f ? NAVY : BOOT)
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
    V p = v(w.x * YC + w.z * YS, w.y, -w.x * YS + w.z * YC), q; H a, b; float y;
    y = p.y - RT - .0f; p = v((p.x * LC + y * LS) / WIDE, -p.x * LS + y * LC + RT, p.z);
    a = machine(v(p.x - cl(p.z, -.5f, .5f) * BEND * ss(.78f, 1.0f, p.y), p.y, p.z)); a.d *= .93f; q = v(p.x * RC + (p.z - .15f) * RS, p.y, -p.x * RS + (p.z - .15f) * RC + .15f);       /* the rider faces the corner whatever the machine does */
    b.d = ell(q, v(-.20f * hang, 1.0f, .50f), v(1.0f, 1.05f, .95f)); if (b.d > .15f) { b.m = 0; } else b = rider(q);
    return b.d < a.d ? b : a;
}

int main(int argc, char **argv)
{
    if (argc < 9) return 1;
    int W = atoi(argv[1]), Hh = atoi(argv[2]), i, y; float sc = atof(argv[3]), cx = atof(argv[4]), foot = atof(argv[5]); lean = atof(argv[6]); float yaw = atof(argv[7]); hang = atof(argv[8]);
    const float CZ = 2.00f, CY = 1.00f; unsigned char *o = calloc(W * Hh, 4); V SUN = nor(v(-.40f, .78f, -.55f)), cam = v(0, CY, -CZ);
    BEND = .42f * sinf(lean); { float g = -yaw * 1.15f; RC = cosf(g); RS = sinf(g); } YC = cosf(yaw); YS = sinf(yaw); LC = cosf(lean); LS = sinf(lean); LIFT = lean * .45f;
    for (i = 0; i < NJ; i++) J[i] = mix(J0[i], J1[i], hang);
    {   /* the rider keeps the head more upright than the machine and looks into the corner */
        float c = cosf(LIFT), s = sinf(LIFT), g = hang * .40f; HU = nor(v(s, c, -.20f)); HF = nor(v(-sinf(g), -.10f, cosf(g))); HR = nor(crs(HU, HF)); HF = crs(HR, HU);
    }
    {   /* leaning, he sits up against the bank and drops his weight to the inside: offsets in the world's directions */
        static const float up[NJ] = { .12f, .17f, .21f, .22f, .22f, .15f, .20f, .08f, .15f, .04f, .06f, .08f, .10f, .0f, .08f, .0f, .0f, .0f, .0f }, in[NJ] = { .26f, .34f, .42f, .46f, .50f, .40f, .34f, .28f, .10f, .0f, .0f, .30f, .12f, .20f, .02f, .12f, .0f, .12f, .0f };
        for (i = 0; i < NJ; i++) { float u = hang * up[i], n = hang * in[i]; J[i].x += u * LS - n * LC; J[i].y += u * LC + n * LS; }
    }
    #pragma omp parallel for schedule(dynamic, 4)
    for (y = 0; y < Hh; y++) for (int x = 0; x < W; x++)
    {
        V d = nor(v((x + .5f - cx) / (sc * CZ), -(y + .5f - (Hh - foot)) / (sc * CZ) - CY / CZ, 1)), p, n, hv; float t = CZ - 1.0f, df, ao, sh, l; H h = { 9, 0 }; int k; const float e = .002f;
        for (k = 0; k < 130; k++) { h = map(add(cam, mul(d, t))); if (h.d < .0008f) break; t += h.d * .75f; if (t > CZ + 3) break; }
        if (h.d >= .003f) continue;
        p = add(cam, mul(d, t));
        n = nor(v(map(add(p, v(e, 0, 0))).d - map(sub(p, v(e, 0, 0))).d, map(add(p, v(0, e, 0))).d - map(sub(p, v(0, e, 0))).d, map(add(p, v(0, 0, e))).d - map(sub(p, v(0, 0, e))).d));
        df = cl(dot(n, SUN), 0, 1); sh = 1; { V q = add(p, mul(n, .012f)); float u = .02f; for (k = 0; k < 40 && u < 1.6f && df > 0; k++) { float g = map(add(q, mul(SUN, u))).d; sh = fminf(sh, 10 * g / u); if (g < .001f) { sh = 0; break; } u += cl(g, .012f, .15f); } sh = cl(sh, 0, 1); }
        ao = cl(.40f + map(add(p, mul(n, .06f))).d / .06f * .60f, .25f, 1); hv = nor(sub(SUN, d));
        l = h.m == TYRE ? 0 : ao * (.20f + .14f * n.y + .66f * df * (.25f + .75f * sh)) + .40f * powf(cl(dot(n, hv), 0, 1), 24) * sh;
        if (h.m == TYRE)
        {   /* nearly black, in broad bands across the tread with a glint here and there */
            V b = v(p.x * YC + p.z * YS, p.y - RT, -p.x * YS + p.z * YC); float by = -b.x * LS + b.y * LC + RT - RR, a = atan2f(by, b.z) * 3.6f; int q = (int) floorf(a);
            l = .20f + (q & 1 ? .20f : 0) + .10f * (q % 3 == 0) + .42f * powf(cl(dot(n, hv), 0, 1), 30) * sh + .12f * df * sh - .1f * (1 - ao);
        }
        k = (int) ((t - CZ + 4) * 1000); unsigned char *q = o + (y * W + x) * 4; q[0] = h.m; q[1] = (int) (cl(l, 0, .999f) * 256); q[2] = k & 255; q[3] = k >> 8;
    }
    fwrite(o, 4, W * Hh, stdout); return 0;
}
