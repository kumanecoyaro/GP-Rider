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
static const float WIDE = 1.10f, RT = .095f;                 /* tyre section */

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
    wheel(&h, v(p.x, p.y - .325f, p.z), .325f, RT, .100f, .215f);
    PUT(fmaxf(fabsf(ax - .112f) - .005f, hypotf(p.y - .325f, p.z) - .092f), STRIPE);         /* sprocket, disc */
    {   /* front wheel, forks, discs, mudguard */
        V q = v(p.x, p.y - .300f, p.z - 1.41f); float R = hypotf(q.y, q.z);
        wheel(&h, q, .300f, .064f, .064f, .215f);
        PUT(fmaxf(fabsf(fabsf(q.x) - .072f) - .006f, fabsf(R - .125f) - .030f), STRIPE);
        PUT(cap(m, v(.105f, .30f, 1.41f), v(.105f, .84f, 1.17f), .030f, .036f, &t), ALU);
        PUT(fmaxf(fmaxf(fabsf(R - .318f) - .010f, fabsf(q.x) - .072f), -(q.y + .1f - q.z * .7f)), FAIR);
    }
    /* swinging arm: an arched beam on each side */
    d = cap(m, v(.105f, .43f, .52f), v(.130f, .475f, .30f), .046f, .040f, &t); e = cap(m, v(.130f, .475f, .30f), v(.138f, .325f, .0f), .040f, .026f, &t);
    PUT(smin(d, e, .03f), ALU);
    PUT(cap(p, v(0, .48f, .26f), v(0, .74f, .36f), .042f, .042f, &t), DARK);
    PUT(box(p, v(0, .60f, .62f), v(.135f, .24f, .22f), .06f), DARK);
    PUT(cap(m, v(.10f, .40f, .30f), v(.235f, .47f, .17f), .013f, .013f, &t), ALU);             /* foot rests */
    /* tail: a slim wedge that kicks up, open underneath; the exhaust comes out of its end */
    {
        float k = cl((p.z + .34f) / .78f, 0, 1), top = 1.055f - .20f * k + .02f * k * k, th = .038f + .055f * k, w = .060f + .085f * k * (2 - k) ;
        float y = (p.y - (top - th)) / th; V q = v(ax - w * (1 - .35f * cl(y, 0, 1)) + .022f, fabsf(p.y - (top - th)) - th + .022f, fabsf(p.z - .05f) - .39f + .022f);
        d = (len(v(fmaxf(q.x, 0), fmaxf(q.y, 0), fmaxf(q.z, 0))) + fminf(fmaxf(q.x, fmaxf(q.y, q.z)), 0) - .022f) * .80f;
        PUT(d, y > .02f ? FAIR : y > -.30f ? STRIPE : y > -.52f ? STRIPE2 : PANEL);
        PUT(box(p, v(0, 1.018f, -.342f), v(.036f, .012f, .010f), .005f), LAMP);
        PUT(box(p, v(0, .865f, .44f), v(.110f, .035f, .16f), .03f), DARK);                    /* seat */
        d = cap(p, v(0, .915f, -.33f), v(0, .80f, .20f), .052f, .050f, &t);
        PUT(d, t < .13f ? (hypotf(p.x, p.y - .915f) < .036f && p.z < -.30f ? DARK : ALU) : PIPE);
    }
    /* tank, fairing with a rounded nose, bubble screen, belly pan */
    d = ell(p, v(0, .93f, .74f), v(.150f, .125f, .24f)); PUT(d, FAIR);
    {
        float w = 1 - .25f * cl((p.z - 1.0f) / .5f, 0, 1);
        d = ell(v(p.x / w, p.y, p.z), v(0, .64f, .98f), v(.225f, .33f, .40f)) * .85f;
        e = ell(p, v(0, .92f, 1.26f), v(.190f, .165f, .30f)); d = smin(d, e, .09f);
        d = fmaxf(d, .285f - hypotf(p.y - .30f, p.z - 1.41f) * 1.0f - .0f);                     /* wheel arch open to the front */
        e = p.y - .10f * (p.z - 1.0f);
        PUT(d, e < .44f ? PANEL : e < .475f ? STRIPE2 : e < .52f ? STRIPE : FAIR);
        PUT(ell(p, v(0, 1.03f, 1.16f), v(.140f, .135f, .24f)), SCREEN);
    }
    d = smin(box(p, v(0, .30f, .72f), v(.115f, .085f, .30f), .05f), 9, .01f); PUT(d, PANEL);
    PUT(cap(m, v(.08f, .93f, 1.06f), v(.275f, .925f, .96f), .015f, .015f, &t), DARK);
    return h;
}

enum { PEL, BAC, CHE, NEC, HEA, LSH, RSH, LEL, REL, LHA, RHA, LHI, RHI, LKN, RKN, LFO, RFO, LTO, RTO, NJ };
static const V J0[NJ] = {   /* straight on, tucked in */
    { 0, .985f, .27f }, { 0, 1.115f, .43f }, { 0, 1.225f, .62f }, { 0, 1.320f, .74f }, { 0, 1.425f, .83f },
    { -.185f, 1.245f, .62f }, { .185f, 1.245f, .62f }, { -.330f, 1.035f, .74f }, { .330f, 1.035f, .74f }, { -.255f, .935f, .97f }, { .255f, .935f, .97f },
    { -.095f, .960f, .29f }, { .095f, .960f, .29f }, { -.245f, .830f, .66f }, { .245f, .830f, .66f }, { -.195f, .535f, .13f }, { .195f, .535f, .13f }, { -.205f, .480f, .28f }, { .205f, .480f, .28f } };
static const V J1[NJ] = {   /* hanging off to the left, inside knee and elbow out */
    { -.170f, .960f, .24f }, { -.215f, 1.090f, .42f }, { -.275f, 1.205f, .62f }, { -.330f, 1.290f, .74f }, { -.385f, 1.385f, .84f },
    { -.445f, 1.110f, .64f }, { -.110f, 1.300f, .62f }, { -.480f, .905f, .80f }, { .150f, 1.115f, .76f }, { -.260f, .930f, .98f }, { .250f, .940f, .97f },
    { -.245f, .915f, .27f }, { -.065f, .985f, .27f }, { -.500f, .740f, .56f }, { .185f, .930f, .60f }, { -.205f, .515f, .12f }, { .195f, .550f, .12f }, { -.250f, .480f, .27f }, { .200f, .500f, .27f } };
static V J[NJ], HU, HR, HF;

static H rider(V p)
{
    H h = { 9, 0 }; float t, t2, d, e, al, side; V ax = nor(sub(J[CHE], J[PEL])), sh = nor(sub(J[RSH], J[LSH])), bk = nor(crs(sh, ax)); int s;
    if (bk.z > 0) bk = mul(bk, -1);
    {
        V q = add(p, mul(bk, dot(sub(p, J[BAC]), bk) * .15f));
        d = smin(cap(q, J[PEL], J[BAC], .132f, .126f, &t), cap(q, J[BAC], J[CHE], .126f, .145f, &t2), .07f);
        d = smin(d, cap(q, J[LSH], J[RSH], .092f, .092f, &t2), .10f);
        d = smin(d, cap(p, J[LHI], J[RHI], .128f, .128f, &t2), .07f);
        d = smin(d, cap(p, J[CHE], J[NEC], .095f, .070f, &t2), .06f);
    }
    al = dot(sub(p, J[PEL]), ax) / len(sub(J[CHE], J[PEL])); side = fabsf(dot(sub(p, J[BAC]), sh));
    PUT(d, al < .02f ? NAVY : al < .46f ? (side > .115f ? NAVY : WHITE) : al < .62f ? BAND1 : al < .82f ? BAND2 : NAVY);
    { V c = add(J[CHE], mul(bk, .105f)); PUT(cap(p, add(c, mul(ax, -.04f)), add(c, mul(ax, .13f)), .050f, .062f, &t), t > .5f ? WHITE : NAVY); }
    for (s = 0; s < 2; s++)
    {
        #define LIMB(A, B, ra, rb, M_) d = cap(p, J[A + s], J[B + s], ra, rb, &t); PUT(d, M_);
        LIMB(LSH, LEL, .088f, .066f, t < .42f ? NAVY : t < .58f ? BAND1 : t < .76f ? BAND2 : WHITE)
        LIMB(LEL, LHA, .064f, .046f, t < .72f ? NAVY : WHITE)
        PUT(ell(p, J[LHA + s], v(.054f, .050f, .060f)), GLOVE);
        LIMB(LHI, LKN, .120f, .080f, t < .62f ? NAVY : t < .74f ? BAND1 : t < .88f ? BAND2 : NAVY)
        PUT(ell(p, add(J[LKN + s], v(s ? .030f : -.030f, -.012f, .0f)), v(.068f, .078f, .082f)), KNEE);
        LIMB(LKN, LFO, .076f, .056f, t < .42f ? NAVY : BOOT)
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
    a = machine(p); a.d *= .97f; b.d = ell(p, v(-.12f * hang, .96f, .50f), v(.62f, .68f, .75f)); if (b.d > .15f) { b.m = 0; } else b = rider(p);
    return b.d < a.d ? b : a;
}

int main(int argc, char **argv)
{
    if (argc < 9) return 1;
    int W = atoi(argv[1]), Hh = atoi(argv[2]), i, y; float sc = atof(argv[3]), cx = atof(argv[4]), foot = atof(argv[5]); lean = atof(argv[6]); float yaw = atof(argv[7]); hang = atof(argv[8]);
    const float CZ = 5.2f, CY = 1.55f; unsigned char *o = calloc(W * Hh, 4); V SUN = nor(v(-.40f, .78f, -.55f)), cam = v(0, CY, -CZ);
    YC = cosf(yaw); YS = sinf(yaw); LC = cosf(lean); LS = sinf(lean); LIFT = lean * .45f;
    for (i = 0; i < NJ; i++) J[i] = mix(J0[i], J1[i], hang);
    {   /* the rider keeps the head more upright than the machine and looks into the corner */
        float c = cosf(LIFT), s = sinf(LIFT), g = .12f + yaw * .20f + hang * .25f; HU = nor(v(s, c, -.20f)); HF = nor(v(-sinf(g), -.10f, cosf(g))); HR = nor(crs(HU, HF)); HF = crs(HR, HU);
    }
    #pragma omp parallel for schedule(dynamic, 4)
    for (y = 0; y < Hh; y++) for (int x = 0; x < W; x++)
    {
        V d = nor(v((x + .5f - cx) / (sc * CZ), -(y + .5f - (Hh - foot)) / (sc * CZ) - CY / CZ, 1)), p, n, hv; float t = CZ - 1.6f, df, ao, sh, l; H h = { 9, 0 }; int k; const float e = .002f;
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
