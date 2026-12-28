#include "game.h"
#include "resources.h"
#include "songs.h"

/* ---------------------------------------------------------------- state */
#define N_RIVAL 11
#define N_LAPS  4
#define KERB_STEP   1408                        /* 5.5 m : 1056 blocks per lap */

enum { ST_GRID, ST_RACE, ST_CRASH, ST_GOAL, ST_OVER };

typedef struct { s32 pos, tot; s16  x, tx, v, skill, lean; u16 rank_seen; } Rider;

static Rider rv[N_RIVAL];

static s32 ppos, ptot; static s16 plap, px;           /* player: distance, lap, lateral */
static s16 lean, roll, shake;
static u16 speed;                               /* km/h * 16 */
static u16 gear, rpm, state, st_timer, manual_box, tick, pos_rank, timer, timer_sub, points;
static u16 lap_t[N_LAPS], lap_cur, lap_shown, offroad, skid_t, best_new;
static u16 pframe, pflip, pframe_vram, needle_vram;
static u16 pad, pad_old;
static u16 win[7][40]; static u16 win_dirty, bar[2][40], bar_dirty;

#define PUSHED(b) ((pad & (b)) && !(pad_old & (b)))

/* XGM2 calls hold the Z80 bus with interrupts masked, which would lose H-ints during the
 * visible part of the frame: remember the request, sound_vint() issues it in vblank. */
static const u8 *req_smp[4], *req_song; static u16 req_len[4];
static void sfx(const u8 *smp, u16 len, u16 ch) { req_smp[ch] = smp; req_len[ch] = len; }

/* ------------------------------------------------------------- text */
static u16 find(const char *set, char c) { u16 i = 0; while (set[i]) { if (set[i] == c) return i; i++; } return 0; }
static void put8(u16 x, u16 y, const char *s, u16 yellow)
{
    while (*s)
    {
        u16 t = 0;
        if (*s != ' ') t = (yellow ? T_FONT + TI_FONT8Y + find(CH8Y, *s) : T_FONT + TI_FONT8 + find(CH8, *s)) | A_PRI;
        if (win[y][x] != t) { win[y][x] = t; win_dirty |= 1 << y; }
        x++; s++;
    }
}
static void put16(u16 x, u16 y, const char *s, const char *set, u16 base)
{
    while (*s)
    {
        u16 t = 0;
        if (*s != ' ' || base == TI_FONT16K) t = (T_FONT + base + find(set, *s) * 2) | A_PRI;
        if (win[y][x] != t)
        {
            win[y][x] = t; win[y + 1][x] = t ? t + 1 : 0; win_dirty |= 3 << y;
        }
        x++; s++;
    }
}
static void num(char *d, u16 v, u16 w, char fill)
{
    d[w] = 0;
    while (w--) { d[w] = (v || fill == '0') ? '0' + v % 10 : fill; v /= 10; }
}
static void unum(char *d, u16 v, u16 w) { num(d, v, w, ' '); if (!v) d[w - 1] = '0'; }
static void lap_str(char *d, u16 t30)
{   /* 1/30 s -> m'ss"cc */
    u16 s = t30 / 30, c = (t30 % 30) * 10 / 3;
    d[0] = '0' + s / 60; d[1] = '\''; num(d + 2, s % 60, 2, '0'); d[4] = '"'; num(d + 5, c, 2, '0');
}

static void hud_init(void)
{
    u16 x, y;
    for (y = 0; y < 7; y++) for (x = 0; x < 40; x++) win[y][x] = y < 2 ? (T_FONT + TI_BLACK) | A_PRI : 0;
    put16(2, 0, "TIME", CH16L, TI_FONT16L); put16(13, 0, "POINTS", CH16L, TI_FONT16L);
    put16(31, 0, "LAP", CH16L, TI_FONT16L);
    put16(1, 3, "POSITION", CH16W, TI_FONT16W);
    put8(31, 2, "LAP TIME", 0);
    win_dirty = 0x7F;
    for (y = 0; y < 2; y++) for (x = 0; x < 40; x++) bar[y][x] = (T_FONT + TI_BLACK) | A_PRI;
    const char *g = "GEAR"; for (x = 0; x < 4; x++) { u16 t = (T_FONT + TI_FONT16L + find(CH16L, g[x]) * 2) | A_PRI; bar[0][3 + x] = t; bar[1][3 + x] = t + 1; }
    const char *a = manual_box ? "MANUAL   " : "AUTOMATIC"; for (x = 0; x < 9; x++) bar[1][19 + x] = (T_FONT + TI_FONT8K + find(CH8K, a[x])) | A_PRI;
    bar_dirty = 1;
}

static __attribute__((noinline)) void hud_update(void)
{
    static u16 o_t, o_p, o_l, o_r; char s[12]; u16 i;        /* only what changed gets formatted */
    if (bar_dirty) o_t = o_p = o_l = o_r = 0xFFFF;
    if (o_t != timer) { o_t = timer; unum(s, timer, 2); put16(7, 0, s, CH16K, TI_FONT16K); }
    if (o_p != points) { o_p = points; unum(s, points, 5); s[5] = '0'; s[6] = 0; put16(20, 0, s, CH16K, TI_FONT16K); }
    if (o_l != lap_shown)
    {
        o_l = lap_shown; s[0] = '1' + lap_shown; s[1] = '/'; s[2] = '0' + N_LAPS; s[3] = 0; put16(35, 0, s, CH16K, TI_FONT16K);
        for (i = 0; i < N_LAPS; i++) { lap_str(s, lap_t[i]); put8(32, 3 + i, s, i == lap_shown); }
    }
    if (o_r != pos_rank)
    {
        o_r = pos_rank; unum(s, pos_rank, 2); put16(10, 3, s, CH16, TI_FONT16);
        put16(12, 3, pos_rank == 1 ? "ST" : pos_rank == 2 ? "ND" : pos_rank == 3 ? "RD" : "TH", CH16W, TI_FONT16W);
    }
    if (tick & 1) { lap_str(s, lap_t[lap_shown]); put8(32, 3 + lap_shown, s, 1); }
    static u16 g_old = 99;
    if (g_old != gear || bar_dirty)
    {
        g_old = gear; bar_dirty = 1;
        for (i = 1; i <= 6; i++) bar[1][9 + i] = (i == gear ? T_FONT + TI_FONT8H + i - 1 : T_FONT + TI_FONT8K + i) | A_PRI;
    }
}

/* ------------------------------------------------------------- track helpers */
static u32 seed = 0x1990;
static u16 rnd(void) { seed = seed * 1103515245UL + 12345; return (u16) (seed >> 16); }
static inline s32 wrap(s32 p) { if (p >= TRACK_LEN) p -= TRACK_LEN; else if (p < 0) p += TRACK_LEN; return p; }
static inline u16 hash(u16 i) { i = (u16) mulu16(i, 40503u); return i ^ (i >> 7); }

static void reset_race(void)
{
    u16 i;
    ppos = 0; plap = 0; px = 700; lean = roll = shake = 0; speed = 0; gear = 1; rpm = 1200;
    ppos = TRACK_LEN - 90L * 256; plap = -1; ptot = ppos;      /* grid is before the line */
    for (i = 0; i < N_RIVAL; i++)
    {
        Rider *r = &rv[i];
        r->tot = ppos + (i + 1) * 7L * 256; r->pos = wrap(r->tot);
        r->x = r->tx = (i & 1) ? 700 : -700; r->v = 0; r->lean = 0; r->rank_seen = 0;
        r->skill = 208 + i * 4;                                 /* of 256, front runners are faster */
    }
    for (i = 0; i < N_LAPS; i++) lap_t[i] = 0;
    lap_cur = 0; lap_shown = 0; timer = 99; timer_sub = 0; points = 0; state = ST_GRID; st_timer = 0; tick = 0; pos_rank = 12;
    pframe_vram = needle_vram = 0xFFFF; pframe = 0; pflip = 0; offroad = 0; skid_t = 0; best_new = 0;
}

/* ------------------------------------------------------------- physics */
static const u16 gear_top[7] = { 0, 82, 128, 172, 214, 254, 296 };

static void start_crash(void)
{
    if (state != ST_RACE) return;
    state = ST_CRASH; st_timer = 0; sfx(sfx_crash, sizeof(sfx_crash), 2);
}

static __attribute__((noinline)) void move_player(void)
{
    u16 k = speed >> 4; u16 throttle = 0; s16 steer = 0;
    u16 seg = (u16) (ppos >> 11);

    if (state == ST_RACE)
    {
        if (pad & BUTTON_LEFT) steer = -1; else if (pad & BUTTON_RIGHT) steer = 1;
        throttle = (pad & (BUTTON_B | BUTTON_C)) != 0;
    }
    else if (state == ST_GOAL) { throttle = k < 120; steer = px > 200 ? -1 : px < -200 ? 1 : 0; s16 c = trk_curve[seg]; if (c > 120) steer = 1; else if (c < -120) steer = -1; }

    /* gears */
    if (manual_box && state == ST_RACE) { if (PUSHED(BUTTON_UP) && gear < 6) gear++; if (PUSHED(BUTTON_DOWN) && gear > 1) gear--; }
    else { if (k > gear_top[gear] - 6 && gear < 6) gear++; else if (gear > 1 && k < gear_top[gear - 1] - 26) gear--; }
    u16 want = 1200 + divu16(mulu16(k, 11800), gear_top[gear]);
    if (state == ST_GRID) want = (pad & (BUTTON_B | BUTTON_C)) ? 9000 + (rnd() & 1023) : 1500;
    if (want > 13400) want = 13400;
    rpm = (rpm * 3 + want) >> 2;

    if (state == ST_RACE || state == ST_GOAL)
    {
        s16 acc = 0;
        if (throttle && k < gear_top[gear])
        {   /* strong in the matching rev range, weak when the gear is too tall */
            acc = 6 + ((300 - k) >> 3);
            if (rpm < 6000) acc = acc * (rpm >> 8) / 26;
        }
        else acc = -14;
        if (throttle && k > gear_top[gear]) acc = -30;
        if ((pad & BUTTON_A) && state == ST_RACE) acc = -78;
        if (offroad && k > 85) acc = -90;
        if (lean > 40 || lean < -40) acc -= 6;                  /* scrubbing speed in the corner */
        acc -= (s16) (mul16(trk_slope[(u16) (ppos >> 11)], 116) >> 15);              /* uphill drags, downhill pulls */
        s16 v = speed + acc; if (v < 0) v = 0; if (v > 292 * 16) v = 292 * 16; speed = v;
    }
    else if (state == ST_CRASH || state == ST_OVER) speed = speed > 60 ? speed - 60 : 0;

    /* lean */
    s16 tgt = steer * 64; if (state == ST_GRID || k < 12) tgt = 0;
    if (lean < tgt) { lean += lean < 0 ? 9 : 6; if (lean > tgt) lean = tgt; }
    else if (lean > tgt) { lean -= lean > 0 ? 9 : 6; if (lean < tgt) lean = tgt; }
    s16 rt = lean; if (state == ST_CRASH) rt = 0;
    roll += (rt - roll) >> 2; if (rt > roll) roll++; else if (rt < roll) roll--;

    /* lateral motion: steering against centrifugal force */
    if (state != ST_CRASH)
    {
        s16 grip = k > 110 ? 88 : (k * 13) >> 4;
        px += (lean * grip) >> 6;
        s32 c = mul16((s16) (mulu16(k, k) >> 6), trk_curve[seg]);
        px -= (s16) (c >> 11);
        if ((c > 150000 || c < -150000) && k > 90)
        {   /* beyond the limit: tyres let go */
            speed -= 10; if (skid_t == 0) { sfx(sfx_skid, sizeof(sfx_skid), 3); skid_t = 9; }
        }
    }
    if (skid_t) skid_t--;
    if (px > 3700) px = 3700; else if (px < -3700) px = -3700;
    s16 a = px < 0 ? -px : px;
    offroad = a > HALF_W + 330;
    shake = 0;
    if (a > HALF_W - 40 && k > 30) shake = (tick & 1) ? (offroad ? 2 : 1) : 0;

    /* forward: 1/256 m per 1/30 s, world runs 1.34 x the speedo for arcade pace */
    s32 old = ppos; { u16 st = mulu16(speed, 13) >> 6; ppos += st; ptot += st; }
    if (ppos >= TRACK_LEN)
    {
        ppos -= TRACK_LEN; plap++;
        if (plap > 0 && (state == ST_RACE || state == ST_CRASH))
        {
            lap_t[plap - 1] = lap_cur; lap_cur = 0; points += (13 - pos_rank) * 100;
            if (plap >= N_LAPS) { state = ST_GOAL; st_timer = 0; engine_off(); req_song = bgm_goal; }
            else { timer += 90; if (timer > 99) timer = 99; lap_shown = plap; sfx(sfx_check, sizeof(sfx_check), 2); }
        }
    }
    /* trackside hits */
    if (state == ST_RACE && offroad && k > 60)
    {
        u16 s0 = (u16) (old >> 11), s1 = (u16) (ppos >> 11);
        if (s0 != s1)
        {
            u8 o = px < 0 ? trk_left[s1] : trk_right[s1];
            s16 at = o == 1 ? 3300 + (hash(s1) & 511) : o == 0 ? 0 : o == 6 ? 2450 : 2750;
            if (o && a > at - 420 && a < at + 420) start_crash();
        }
    }
    if ((tick & 1) == 0) { if (state == ST_GOAL || state == ST_OVER) engine_off(); else engine_update(rpm, throttle || state == ST_GRID, offroad && k > 20); }
}

static __attribute__((noinline)) void move_rivals(void)
{
    u16 i, ahead = 0; s32 mine = ptot;
    for (i = 0; i < N_RIVAL; i++)
    {
        Rider *r = &rv[i]; u16 seg = (u16) (r->pos >> 11);
        s32 d = r->tot - mine;
        u16 far = d > 45000 || d < -8000;                       /* out of sight: every other tick, double step */
        if (state != ST_GRID && (!far || ((tick + i) & 1)))
        {
            s16 vt = (s16) (mulu16(trk_vmax[seg], r->skill) >> 4), cv = trk_curve[seg];
            if (d > 90000) vt -= vt >> 3; else if (d < -60000) vt += vt >> 4;       /* keeps the pack together */
            if (r->v < vt) r->v += far ? 34 : 17; else if (r->v > vt + 30) r->v -= far ? 140 : 70;
            u16 st = mulu16(r->v, 13) >> (far ? 5 : 6); r->pos += st; r->tot += st;
            if (r->pos >= TRACK_LEN) r->pos -= TRACK_LEN;
            /* racing line: inside of the corner, own lane elsewhere */
            if (((tick + i * 5) & 63) == 0) r->tx = ((s16) (rnd() % 1900)) - 950;
            s16 line = r->tx + (cv > 100 ? 350 : cv < -100 ? -350 : 0);
            if (r->x < line - 12) r->x += 12; else if (r->x > line + 12) r->x -= 12;
            s16 l = cv >> 2; if (l > 64) l = 64; else if (l < -64) l = -64;
            r->lean += (l - r->lean) >> 2;
        }
        if (d > 0) ahead++;
        /* contact: the player sits 5.3 m in front of the camera */
        d -= 0;
        if (state == ST_RACE && d > -450 && d < 450)
        {
            s16 dx = r->x - px;
            if (dx > -230 && dx < 230)
            {
                if (skid_t == 0) { sfx(sfx_bump, sizeof(sfx_bump), 3); skid_t = 6; }
                if (dx < 0) { px += 70; r->x -= 60; } else { px -= 70; r->x += 60; }
                if (d > 0) { if (speed > (u16) r->v + 1500) { start_crash(); } else if (speed > (u16) r->v) speed = r->v - (r->v >> 4); }
                else r->v -= r->v >> 3;
            }
        }
    }
    if (state == ST_RACE || state == ST_CRASH || state == ST_GRID)
    {
        if (ahead + 1 < pos_rank) points += 50 * (pos_rank - ahead - 1);
        pos_rank = ahead + 1;
    }
}

/* ------------------------------------------------------------- drawing */
/* upright machines are one half and its mirror image already, marked in the first piece: they are never flipped */
static inline u16 flip_of(u16 frame) { return ~frames[frame].p->tile & A_FLIP; }

#define CAM_BACK 1346                           /* camera is 5.26 m behind the player */

static u32 last_flip;                           /* vtimer then */
#define VLINE (*(vu8*) 0xC00008)
/* 30 fps have priority: is there just enough time left to finish this frame? */
static inline u16 out_of_time(u8 line) { u8 v; return vtimer != last_flip && (v = VLINE) >= line && v < 224; }

static u16 tile_budget;                         /* bytes of streaming allowed this frame */
static void stream(u16 frame, u16 tile)
{
    const Frame *f = &frames[frame];
    DMA_queueDma(DMA_VRAM, (void*) (bike_tiles + f->first * 32), tile * 32, f->count * 16, 2);
    u16 n = f->count * 32; tile_budget = n < tile_budget ? tile_budget - n : 0;
}

/* Rivals (3 teams) and the roadside objects (some 30 sizes each, scen_frame[]) are streamed from ROM into a pool of
 * 8-tile pages; whatever is not drawn in the current frame may be overwritten. */
#define POOL_PAGES  ((VR_WINDOW / 32 - T_POOL) / 8)
#define N_ENT       16
typedef struct { s16 frame; u16 page, n, stamp; } Ent;
static Ent ent[N_ENT];
static u16 page_stamp[POOL_PAGES];

static void pool_init(void)
{
    u16 i; for (i = 0; i < N_ENT; i++) { ent[i].frame = -1; ent[i].stamp = 0xFFF0; }
    for (i = 0; i < POOL_PAGES; i++) page_stamp[i] = 0xFFF0;
}

/* -> where the frame is, NULL = not possible this time */
static Ent *pool_get(u16 f, u16 lo)
{
    Ent *e = ent, *fr = NULL; u16 i, now = tick, pass;
    for (; e < ent + N_ENT; e++) if (e->frame == (s16) f) goto found;
    if (frames[f].count <= 16)                                  /* small ones: one size off is good enough */
        for (e = ent; e < ent + N_ENT; e++) if ((e->frame == (s16) f - 1 && f > lo) || e->frame == (s16) f + 1) goto found;
    for (i = N_ENT, e = ent; i; i--, e++) if (e->frame < 0 || (u16) (now - e->stamp) > 1) { fr = e; break; }
    u16 n = (frames[f].count + 7) >> 3;
    if (frames[f].count * 32 > tile_budget) return NULL;
    if (!fr) for (i = 0, e = ent; i < N_ENT; i++, e++) if (e->stamp != now) { fr = e; break; }
    if (!fr) return NULL;
    for (pass = 2; pass; pass--)                                /* pages unused for a while first, then last frame's */
    {
        u16 run = 0;
        for (i = 0; i < POOL_PAGES; i++)
        {
            if ((u16) (now - page_stamp[i]) < pass) { run = 0; continue; }
            if (++run < n) continue;
            u16 p = i + 1 - n; Ent *q = ent;
            for (i = 0; i < N_ENT; i++, q++) if (q->frame >= 0 && q->page < p + n && p < q->page + q->n) q->frame = -1;
            e = fr; e->frame = f; e->page = p; e->n = n;
            stream(f, T_POOL + p * 8);
            goto found;
        }
    }
    return NULL;
found:
    e->stamp = now;
    for (i = 0; i < e->n; i++) page_stamp[e->page + i] = now;
    return e;
}

/* out of transfer time: the closest drawing of lo..hi that is still in the pool */
static Ent *pool_near(u16 f, u16 lo, u16 hi)
{
    u16 i, best = 0xFFFF; Ent *e = ent, *b = NULL;
    for (i = 0; i < N_ENT; i++, e++)
    {
        if (e->frame < (s16) lo || e->frame > (s16) hi) continue;
        u16 d = e->frame > (s16) f ? e->frame - f : f - e->frame; if (d < best) { best = d; b = e; }
    }
    if (b) { b->stamp = tick; for (i = 0; i < b->n; i++) page_stamp[b->page + i] = tick; }
    return b;
}

/* things behind a crest wait here until the others are placed: see spr_back() */
static struct { u16 f, t, at; s16 x, y; } later[12]; static u16 n_later;
static void add_or_wait(u16 f, u16 t, s16 x, s16 y, u16 at)
{
    if (!(at & A_BEHIND)) { spr_add(f, t, x, y, at); return; }
    if (n_later == 12) return;
    later[n_later].f = f; later[n_later].t = t; later[n_later].x = x; later[n_later].y = y; later[n_later++].at = at;
}

static s16 traffic;                             /* machines on screen: the far road pieces give way to them */
static __attribute__((noinline)) void draw_rivals(s32 cam, u16 front)
{   /* front = 1: machines nearer than the player */
    static u16 zz[RIVAL_SLOTS], n; static Rider *who[RIVAL_SLOTS]; u16 i;
    if (front)
    {   /* collect the nearest ones, sorted */
        n = 0; Rider *r = rv;
        for (i = 0; i < N_RIVAL; i++, r++)
        {
            s32 d = r->pos - cam;
            if (d < -TRACK_LEN / 2) d += TRACK_LEN; else if (d > TRACK_LEN / 2) d -= TRACK_LEN;
            if (d < 780 || d > 38000) continue;
            u16 z = (u16) d; s16 j = n < RIVAL_SLOTS ? n++ : RIVAL_SLOTS;
            while (j > 0 && zz[j - 1] > z) { if (j < RIVAL_SLOTS) { zz[j] = zz[j - 1]; who[j] = who[j - 1]; } j--; }
            if (j < RIVAL_SLOTS) { zz[j] = z; who[j] = r; }
        }
    }
    traffic = n;
    for (i = 0; i < n; i++)
    {
        if (front ? zz[i] >= CAM_BACK : zz[i] < CAM_BACK) continue;
        Rider *r = who[i]; u16 z = zz[i], sz = 0, id = r - rv; s16 x, y;
        while (z > rival_z[sz]) sz++;
        s16 l = r->lean, al = l < 0 ? -l : l;
        u16 team = FR_RIVAL + (id % 3) * (N_RIVAL_SIZE * 3), f = team + sz * 3 + (al < 12 ? 0 : al < 38 ? 1 : 2);     /* red, yellow, green */
        Ent *e = pool_get(f, 0x7FFF);
        if (!e) e = pool_near(f, team, team + N_RIVAL_SIZE * 3 - 1);
        if (!e) continue;
        road_at(z); road_lat(r->x, &x, &y);
        add_or_wait(e->frame, T_POOL + e->page * 8, x, y, A_PAL(3) | (road_hidden(z) ? A_BEHIND : 0) | (l > 0 ? flip_of(e->frame) : 0));
    }
}

static u16 pick(u16 z, const u16 *lim, u16 n) { u16 i = 0; while (i < n - 1 && z > lim[i]) i++; return i; }
static const u16 kerb_z[7] = { 1980, 2720, 3800, 5400, 7700, 11400, 0 };
static const u16 patch_z[6] = { 1850, 2620, 3700, 5400, 8000, 0 };

static __attribute__((noinline)) void draw_kerbs(s32 cam)
{
    u16 b = (u16) divu16(cam, KERB_STEP), z = (u16) (KERB_STEP - (u16) (cam - mulu16(b, KERB_STEP))), n;
    s16 x, y;
    s16 vr = roll > 24 ? 2 : roll < -24 ? 0 : 1;
    b++;
    for (n = 0; n < 8; n++, b++, z += KERB_STEP)
    {
        if (z < 1000) continue;
        u16 s = pick(z, kerb_z, 7), pal = (b & 1) ? A_PAL(2) : A_PAL(3);
        s16 l, ly;
        road_at(z); if (road_hidden(z)) continue;
        road_edges(&l, &ly, &x, &y);
        if (x < 320) spr_add(FR_KERB + vr * 7 + s, T_SHEET, x, y, pal);
        if (l > 0) spr_add(FR_KERB + (2 - vr) * 7 + s, T_SHEET, l, ly, pal | A_FLIP);
    }
}

/* After Burner II's ground, with the sea exchanged for asphalt: dozens of pieces of road surface (bare grain, same
   colours as the picture below, so they melt into it) rushing at the camera over the still road picture.  Each is one hardware sprite; nearest first, so the far ones give way. */
typedef struct { u16 size, attr; s16 dx, dy; } Patch1;
static Patch1 pat[2][24];                       /* [flipped][kind*12 + tilt*6 + size], SAT-ready */

static void patches_init(void)
{
    u16 i;
    for (i = 0; i < 24; i++)
    {
        const Frame *f = &frames[FR_PATCH + i]; const Piece *p = f->p; u16 t = (T_SHEET + f->first + p->tile) | A_PRI;
        pat[0][i].size = pat[1][i].size = p->size; pat[0][i].dy = pat[1][i].dy = p->dy + 128;
        pat[0][i].attr = t; pat[0][i].dx = p->dx + 128; pat[1][i].attr = t | A_FLIP; pat[1][i].dx = p->dxf + 128;
    }
}

static __attribute__((noinline)) void draw_patches(s32 cam)
{
    u16 n, rows = traffic > 2 ? 6 : 11, cnt = spr_count, *sp = spr_ptr;
    const Patch1 *set = pat[roll > 26];
    if (roll < -26 || roll > 26) set += 6;
    u16 b = (u16) (cam >> 10), z = 1024 - ((u16) cam & 1023); b++;               /* a row every 4 m, more than a frame's travel */

#define ROT 0x1800                               /* upside down: a second drawing for free, same slope */
#define PUT(q_, x_, y_, attr_) \
        if ((u16) ((x_) + 14 * 8) < 348 * 8 && (y_) < 214 * 8 && cnt < 80) { \
            *sp++ = ((y_) >> 3) + (q_)->dy; *sp++ = (q_)->size | ++cnt; *sp++ = (q_)->attr ^ (attr_); *sp++ = ((x_) >> 3) + (q_)->dx; }
#define OFFS(lat_, dx_, dy_) dx_ = sh13(mul16(lat_, at_sc)); dy_ = -sh14(mul16(dx_, r_sin))

    for (n = 0; n < rows; n++, b++, z += 1024)
    {
        if (cnt >= 80 || out_of_time(168)) break;                          /* only the farthest, least visible ones are missing then */
        if (z < 1200) continue;
        u16 h = hash(b >= N_SEG * 2 ? b - N_SEG * 2 : b); s16 x, y, dx, dy, ex, ey;
        const Patch1 *q = set + pick(z, patch_z, 6);
        road_at(z); if (road_hidden(z)) continue;
        OFFS((s16) (h & 511) - 1330, x, y); x += at_x; y += at_y;       /* one random start, ... */
        OFFS(640, dx, dy);                                              /* ... then a random walk across by additions */
        ex = dx >> 2; ey = dy >> 2;
        PUT(q, x, y, (h & 0x200) ? ROT : 0);
        x += dx; y += dy; if (h & 0x1000) { x += ex; y += ey; }
        PUT(q, x, y, (h & 0x400) ? ROT : 0);
        x += dx; y += dy; if (h & 0x2000) { x += ex; y += ey; }
        PUT(q, x, y, (h & 0x800) ? ROT : 0);
        x += dx; y += dy; if (h & 0x4000) { x -= ex; y -= ey; }
        PUT(q, x, y, (h & 0x100) ? ROT : 0);
        if (n < 8)                                                      /* the grass too */
        {
            s16 lat = 2200 + ((h >> 5) & 1023); if (h & 1) lat = -lat;
            OFFS(lat, dx, dy); dx += at_x; dy += at_y; q += 12; PUT(q, dx, dy, A_PAL(1));
        }
    }
#undef OFFS
#undef PUT
#undef ROT
    spr_ptr = sp; spr_count = cnt;
}

static const u16 scen_w[5] = { 1280, 1024, 1024, 590, 565 };    /* real size, 1/256 m */
static const u8 scen_max[5] = { 73, 80, 80, 55, 55 };

static __attribute__((noinline)) void put_scenery(u16 kind, s16 x, s16 y, u16 at)
{
    u16 px = (u16) (mulu16(at_sc, scen_w[kind]) >> 16); if (px > scen_max[kind]) px = scen_max[kind];
    const u16 *tab = scen_frame[kind]; u16 f = tab[px], t;
    if (f >= FR_STREAM)
    {
        const Frame *q = &frames[f];
        if (x + q->r <= 0 || x - q->r >= 320 || y + q->up >= BAR_LINE || y + q->dn <= 16) return;
        Ent *b = pool_get(f, tab[16]);
        if (!b) b = pool_near(f, tab[16], tab[80]);                             /* else the largest resident one */
        if (b) { f = b->frame; t = T_POOL + b->page * 8; } else { f = tab[14]; t = T_SHEET; }
    }
    else t = T_SHEET;
    add_or_wait(f, t, x, y, at);
}

static __attribute__((noinline)) void draw_scenery(s32 cam)
{
    u16 seg = (u16) (cam >> 11), z = 2048 - ((u16) cam & 2047), n; s16 x, y, side;
    for (n = 0; n < 13; n++, z += 2048)
    {
        if (++seg >= N_SEG) seg = 0;
        if (z < 1300) continue;
        if (n > 8 && out_of_time(146)) break;
        u8 ol = trk_left[seg], or = trk_right[seg];
        if (!(ol | or) && seg) continue;
        road_at(z); u16 hid = road_hidden(z) ? A_BEHIND : 0;
        if (seg == 0 && !hid)
        {   /* start / finish line */
            u16 s = z < 4200 ? 0 : z < 7000 ? 1 : z < 12000 ? 2 : 3; s16 k, st = s ? 512 : 420;
            for (k = -HALF_W + 256; k < HALF_W; k += st) { road_lat(k, &x, &y); spr_add(FR_CHECK + s, T_SHEET, x, y, A_PAL(1)); }
        }
        for (side = 0; side < 2; side++)
        {
            u8 o = side ? or : ol; if (!o) continue;
            s16 lat; u16 at = A_PAL(1) | hid, kind;
            switch (o)
            {
                case 1:  lat = 3300 + (hash(seg) & 511); kind = 0; break;
                case 2:  lat = 2750; kind = 1; break;
                case 3:  lat = 2750; kind = 2; break;
                case 5:  at |= A_FLIP;
                /* fall through */
                case 4:  lat = 2750; kind = 3; break;
                default: lat = 2450; kind = 4; break;
            }
            road_lat(side ? lat : -lat, &x, &y);
            put_scenery(kind, x, y, at);
        }
    }
}

static s16 yaw;                                  /* background pan */
static __attribute__((noinline)) void draw_far(void)
{   /* bushes on the true horizon, clouds behind: all of it behind the ground */
    s16 i;
    spr_back(0);
    for (i = 0; i < n_later; i++) spr_add(later[i].f, later[i].t, later[i].x, later[i].y, later[i].at);
    n_later = 0;
    s16 y0 = world_hy, x0 = 160 - (s16) (((s32) GROUND_DY * r_sin) >> 14);
    s16 t = (s16) (((s32) r_sin * 2) >> 7);      /* tan, 8 bits */
    s16 dip = ((t < 0 ? -t : t) >> 5) - 5;       /* no gap below them on the slope */
    for (i = 0; i < 8; i++)
    {
        s16 x = ((i * 64 + yaw + ((i & 3) * 9)) & 511) - 80;
        if (x > 340) continue;
        spr_add(FR_HILL + (i & 1), T_SHEET, x, y0 - (s16) (mul16(x - x0, t) >> 8) + dip, A_PAL(1) | A_BEHIND);
    }
    {   /* banks of cumulus put together from one drawing and its mirror image, streaks higher up */
        static const struct { s16 x, y, f; } sky[] = { { 0, 6, 0 }, { 30, 2, 2 }, { 62, 8, 0 }, { 250, 26, 1 }, { 300, 5, 2 }, { 334, 9, 0 }, { 410, 32, 1 }, { 455, 24, 3 } };
        for (i = 0; i < 8; i++)
        {
            s16 x = ((sky[i].x + (yaw >> 1)) & 511) - 80;
            if (x > 350) continue;
            spr_add(FR_CLOUD + (sky[i].f & 1), T_SHEET, x, y0 - sky[i].y - (s16) (mul16(x - 160, t) >> 8), A_PAL(1) | A_BEHIND | (sky[i].f & 2 ? A_FLIP : 0));
        }
    }
    spr_back(1);
}

static __attribute__((noinline)) void draw_hud_sprites(void)
{
    /* nothing may cover the black bars at the top and the bottom: a sprite at x = 0 masks all others on its lines */
    for (u16 q = 0; q < 2; q++) { s16 y = q ? BAR_LINE : 0; spr_raw(-127, y, SPRITE_SIZE(1, 2), T_PLANE); spr_raw(-128, y, SPRITE_SIZE(1, 2), T_PLANE); }
    char s[4]; u16 i, k = speed >> 4, seg = (u16) (ppos >> 11);
    u16 nf = FR_NEEDLE + divu16(mulu16(rpm, 31), 14000);
    if (state == ST_GRID)
    {   /* starting lights */
        for (i = 0; i < 4; i++)
        {
            u16 lit = st_timer / 30; u16 f = lit > i && lit < 5 ? (i == 3 ? 2 : 1) : 0;
            if (lit >= 4) f = 2;
            spr_add(FR_LAMP + f, T_SHEET, 112 + i * 24, 62, A_PAL(0));
        }
    }
    if (nf != needle_vram && frames[nf].count * 32 <= tile_budget) { stream(nf, T_NEEDLE); needle_vram = nf; }
    if (needle_vram != 0xFFFF) spr_add(needle_vram, T_NEEDLE, 36, 182, 0);
    spr_add(FR_TACH, T_SHEET, 4, 150, 0);
    unum(s, k, 3);
    for (i = 0; i < 3; i++) if (s[i] != ' ') spr_raw(70 + i * 9, 188, SPRITE_SIZE(1, 2), (T_FONT + TI_FONT16 + (s[i] - '0') * 2) | A_PRI);
    spr_raw(99, 194, SPRITE_SIZE(3, 1), (T_FONT + TI_KMH) | A_PRI);
    /* course map */
    if ((tick & 7) < 6) spr_add(FR_DOT, T_SHEET, 250 + trk_mapx[seg], 60 + trk_mapy[seg], 0);
    {   Rider *r = &rv[N_RIVAL - 1]; seg = (u16) (r->pos >> 11); spr_add(FR_DOT + 1, T_SHEET, 250 + trk_mapx[seg], 60 + trk_mapy[seg], 0); }
    spr_add(FR_MAP, T_SHEET, 250, 60, 0);
}

#define POSE_STEP (63 / (N_POSE - 1))
static u16 pose;
static void pick_pose(void)                      /* before anything else is streamed: this one cannot wait */
{   /* with some play, so that it does not flicker between two drawings */
    s16 al = lean < 0 ? -lean : lean;
    if (al > pose * POSE_STEP + POSE_STEP / 2 + 2 || al + POSE_STEP / 2 + 2 < pose * POSE_STEP) pose = (al + POSE_STEP / 2) / POSE_STEP;
    if (al >= 62 || pose > N_POSE - 1) pose = N_POSE - 1; else if (al < 4) pose = 0;
    if (state == ST_CRASH) pose = st_timer < 44 ? N_POSE - 1 - ((st_timer >> 2) & 1) : 0;
    if (pose + FR_PLAYER != pframe_vram) { stream(FR_PLAYER + pose, T_PLAYER); pframe_vram = pose + FR_PLAYER; }
}

static __attribute__((noinline)) void draw_player(void)
{
    s16 y = HORIZON + GROUND_DY - (shake ? 1 : 0); u16 f = pose;
    u16 fl = lean > 0 ? A_FLIP : 0;
    if (state == ST_CRASH)
    {   /* tumbling */
        u16 t = st_timer >> 2;
        if (st_timer < 44) { fl = (t & 2) ? A_FLIP : 0; y -= (t & 1) * 5; spr_add(FR_SMOKE + ((t + 1) % 3), T_SHEET, 134 + (hash(t) & 50), y - 10, A_PAL(1)); }
        if (st_timer >= 44 && (tick & 2)) return;               /* blinking back to life */
    }
    else if ((skid_t > 2 || offroad) && speed > 700) spr_add(FR_SMOKE + (tick & 1), T_SHEET, 160 - (lean >> 1) + ((tick & 3) << 2) - 6, y - 5, A_PAL(1));
    else if (f == N_POSE - 1 && speed > 1500 && (tick & 2)) spr_add(FR_SMOKE + (tick & 1), T_SHEET, 160 - (lean >> 1) + ((tick & 1) << 2), y - 4, A_PAL(1));     /* sliding */
    if (fl) fl = flip_of(FR_PLAYER + f);
    spr_add(FR_PLAYER + f, T_PLAYER, 160, y, A_PAL(2) | fl);
}

static __attribute__((noinline)) void draw_scene(void)
{
    s32 cam = wrap(ppos - CAM_BACK);
    tile_budget = 4300;
    pick_pose();
    road_setup(cam, px, roll, shake);
    road_raster();
    spr_begin();
    draw_hud_sprites();
    draw_rivals(cam, 1);
    draw_player();
    draw_rivals(cam, 0);
    draw_kerbs(cam);
    draw_scenery(cam);
    draw_far();
    draw_patches(cam);
    spr_end();
    yaw -= (s16) (mul16(trk_curve[cam_seg], speed >> 4) >> 13);
    hud_update();
}

/* The music runs on the Z80 alone, one step per vertical interrupt, and that request only lasts for the first line of
 * vblank.  Whoever holds the Z80 bus on that line costs the song a frame.  So nothing here touches the Z80 on that line,
 * and it is not stopped for DMA either (as DMA_flushQueue() would do, for the whole of vblank): it is told in
 * advance to keep off the cartridge and goes on playing out of its own RAM. */
#define Z80_BUSREQ (*(vu16*) 0xA11100)
extern u16 busProtectSignalAddress;                             /* SGDK: the flag of the driver loaded now */
void z80_int_passed(void) { u8 v; do v = VLINE; while (v >= 222 && v < 227); }
static void z80_keep_off(u16 on)
{
    if (!busProtectSignalAddress) return;
    Z80_BUSREQ = 0x100; while (Z80_BUSREQ & 0x100);
    *(vu8*) (0xA00000 + busProtectSignalAddress) = on;
    Z80_BUSREQ = 0;
}
static void dma_flush(void)
{
    u16 n = DMA_getQueueSize(); const u32 *q = (const u32*) dmaQueues; vu32 *p = (vu32*) VDP_CTRL_PORT;
    while (n--) { *p = *q++; *p = *q++; *p = *q++; *p = *q++; }
    DMA_clearQueue();
}

/* Sound driver calls wait for the Z80 with interrupts masked, for up to a dozen lines or more: fatal for the raster code.
 * So they are made from the V-int of the vblank in the middle of a game frame, the one without any transfers. */
static volatile u16 snd_ok;
void sound_vint(void)
{
    if (!snd_ok || !(req_song || req_smp[2] || req_smp[3])) return;
    z80_int_passed();
    if (req_song) { XGM2_play(req_song); req_song = NULL; }
    if (req_smp[2]) { XGM2_playPCM(req_smp[2], req_len[2], SOUND_PCM_CH2); req_smp[2] = NULL; }
    if (req_smp[3]) { XGM2_playPCM(req_smp[3], req_len[3], SOUND_PCM_CH3); req_smp[3] = NULL; }
}

/* Everything is queued while the picture is still being displayed: vblank is just long enough for the transfers. */
static u16 queued;
static __attribute__((noinline)) void prepare(void)
{
    u16 i;
    static u16 line0[16];                                       /* whole line every time: also repairs stray writes */
    for (i = 0; i < 16; i++) line0[i] = game_pal[i];
    DMA_queueDmaFast(DMA_CRAM, line0, 0, 16, 2);
    raster_queue();
    for (i = 0; win_dirty >> i; i++) if (win_dirty & (1 << i)) DMA_queueDmaFast(DMA_VRAM, win[i], VR_WINDOW + i * 128, 40, 2);
    win_dirty = 0;
    if (bar_dirty) { DMA_queueDmaFast(DMA_VRAM, bar[0], VR_PLANE_A + 30 * 256, 40, 2); DMA_queueDmaFast(DMA_VRAM, bar[1], VR_PLANE_A + 31 * 256, 40, 2); bar_dirty = 0; }
    queued = 1;
}

/* called at the very start of vblank */
static __attribute__((noinline)) void commit(void)
{
    if (!queued) prepare();
    queued = 0;
    raster_flip();
    dma_flush();
    z80_int_passed(); z80_keep_off(0);
    *((vu16*) VDP_CTRL_PORT) = 0x8F00; *((vu32*) VDP_CTRL_PORT) = 0x40000010;      /* park the port on VSRAM */
    JOY_update();                                               /* SGDK only polls from SYS_doVBlankProcess() */
}

/* ------------------------------------------------------------- set up */
void video_common(void)
{
    VDP_setEnable(FALSE);
    VDP_setScreenWidth320();
    VDP_setPlaneSize(128, 32, FALSE);
    VDP_setBGAAddress(VR_PLANE_A); VDP_setBGBAddress(VR_PLANE_B); VDP_setWindowAddress(VR_WINDOW);
    VDP_setSpriteListAddress(VR_SAT); VDP_setHScrollTableAddress(VR_HSCROLL);
    DMA_doVRamFill(0, 0, 0, 1); VDP_waitDMACompletion();
    VDP_setBackgroundColor(1);
}

u16 dbg_frames, dbg_late;                       /* frame counters for debugging */
__attribute__((externally_visible)) volatile u16 dbg_auto;      /* poked by the test script */
static u16 demo;

void race_run(u16 manual)
{
    demo = manual == 2; manual_box = manual == 1;
    raster_init(); patches_init(); pool_init(); road_reset(); reset_race(); hud_init(); hud_update();
    PAL_setColors(0, palette_black, 64, CPU);
    video_common();
    VDP_loadTileData((u32*) plane_tiles, T_PLANE, N_PLANE_TILES, DMA);
    VDP_loadTileData((u32*) font_tiles, T_FONT, N_FONT_TILES, DMA);
    VDP_loadTileData((u32*) sheet_tiles, T_SHEET, N_SHEET_TILES, DMA);
    DMA_doDma(DMA_VRAM, (void*) road_map, VR_PLANE_A, 128 * 30, 2);
    DMA_doDma(DMA_VRAM, (void*) back_map, VR_PLANE_B, 128 * 28, 2);
    VDP_setScrollingMode(HSCROLL_LINE, VSCROLL_PLANE);
    VDP_setVerticalScroll(BG_B, 0); VDP_setVerticalScroll(BG_A, 0);
    VDP_setWindowVPos(FALSE, TOP_LINE / 8);
    draw_scene();
    SYS_doVBlankProcess();
    commit();
    PAL_setColors(0, game_pal, 64, CPU);
    raster_start();
    VDP_setEnable(TRUE);
    last_flip = vtimer; dbg_frames = dbg_late = 0;

    while (TRUE)
    {
        pad_old = pad; pad = JOY_readJoypad(JOY_1);
        if (demo && (st_timer > 1350 || (pad & BUTTON_START))) break;
        if (dbg_auto || demo)
        {   /* self driving: attract mode and automated tests */
            u16 s = (u16) (ppos >> 11); s16 c = trk_curve[(s + 1) % N_SEG]; s16 aim = px + lean * 7;
            pad = 0; if ((speed >> 4) < trk_vmax[(s + 3) % N_SEG] - 4) pad |= BUTTON_B; else if ((speed >> 4) > trk_vmax[(s + 3) % N_SEG] + 6) pad |= BUTTON_A;
            s32 f = (s32) (u16) (((u32) (speed >> 4) * (speed >> 4)) >> 6) * c >> 11;
            aim -= (s16) f * 6;
            if (aim > 160) pad |= BUTTON_LEFT; else if (aim < -160) pad |= BUTTON_RIGHT;
        }
        tick++;
        st_timer++;
        if (state == ST_GRID)
        {
            if (st_timer == 30 || st_timer == 60 || st_timer == 90) sfx(sfx_beep_lo, sizeof(sfx_beep_lo), 2);
            if (st_timer == 120) { sfx(sfx_beep_hi, sizeof(sfx_beep_hi), 2); state = ST_RACE; req_song = bgm_race; }
        }
        else if (state == ST_CRASH && st_timer > 75) { state = ST_RACE; lean = 0; if (offroad) px = px < 0 ? -900 : 900; }
        if (state == ST_CRASH && st_timer == 44) { px = px < 0 ? -900 : 900; speed = 0; gear = 1; }
        if (state == ST_RACE || state == ST_CRASH)
        {
            if (plap >= 0) { lap_cur++; lap_t[plap] = lap_cur; lap_shown = plap; }
            if (++timer_sub == 30) { timer_sub = 0; if (timer) timer--; if (timer && timer < 10) sfx(sfx_beep_lo, sizeof(sfx_beep_lo), 3); }
            if (!timer) { state = ST_OVER; st_timer = 0; XGM2_fadeOutAndStop(60); }
        }
        if (state == ST_RACE && PUSHED(BUTTON_START))
        {   /* pause */
            engine_off(); XGM2_pause(); put16(16, 5, "PAUSE", CH16W, TI_FONT16W);
            do { VDP_waitVSync(); commit(); pad_old = pad; pad = JOY_readJoypad(JOY_1); } while (!PUSHED(BUTTON_START));
            put16(16, 5, "     ", CH16W, TI_FONT16W); XGM2_resume(); last_flip = vtimer;
        }
        move_player();
        move_rivals();
        if (demo && (tick & 31) == 1) put16(18, 5, (tick & 32) ? "DEMO" : "    ", CH16W, TI_FONT16W);
        if (state == ST_GOAL && st_timer == 20) put16(18, 5, "GOAL", CH16W, TI_FONT16W);
        if (state == ST_OVER && st_timer == 2) put16(16, 5, "TIME UP", CH16W, TI_FONT16W);
        draw_scene();

        /* 30 fps lock: flip on the 2nd vblank after the previous flip */
        dbg_frames++;
        if (vtimer - last_flip >= 2) dbg_late++;
        prepare();
        while (vtimer - last_flip < 1);
        snd_ok = 0;                                     /* the next vblank is for the transfers */
        u16 off = 0;
        do
        {
            u32 t = vtimer;
            while (vtimer == t) if (!off && VLINE >= 212 && VLINE < 222 && t + 1 - last_flip >= 2) { z80_keep_off(1); off = 1; }
        } while (vtimer - last_flip < 2);
        last_flip = vtimer;
        commit();
        snd_ok = 1;
        if ((state == ST_GOAL && (st_timer > 300 || (st_timer > 90 && PUSHED(BUTTON_START)))) || (state == ST_OVER && st_timer > 150)) break;
    }
    raster_stop(); snd_ok = 0; engine_off(); XGM2_stop();
    VDP_setVerticalScroll(BG_A, 0); VDP_setWindowVPos(FALSE, 0);
}
