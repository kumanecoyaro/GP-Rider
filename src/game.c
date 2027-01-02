#include "game.h"
#include "resources.h"
#include "songs.h"

/* ---------------------------------------------------------------- state */
#define N_RIVAL 11
#define N_LAPS  4

enum { ST_GRID, ST_RACE, ST_CRASH, ST_GOAL, ST_OVER };

typedef struct { s32 pos, tot; s16  x, tx, v, skill, lean, line; u16 team, step; } Rider;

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
        r->x = r->tx = r->line = (i & 1) ? 700 : -700; r->v = 0; r->step = 0; r->lean = 0; r->team = FR_RIVAL + (i % 3) * (N_RIVAL_SIZE * N_LEAN);            /* red, yellow, green */
        r->skill = 208 + i * 4;                                 /* of 256, front runners are faster */
    }
    for (i = 0; i < N_LAPS; i++) lap_t[i] = 0;
    lap_cur = 0; lap_shown = 0; timer = 99; timer_sub = 0; points = 0; state = ST_GRID; st_timer = 0; tick = 0; pos_rank = 12;
    pframe_vram = needle_vram = 0xFFFF; pframe = 0; pflip = 0; offroad = 0; skid_t = 0; best_new = 0;
}

#define OBJ_LAT 3200                            /* single things stand here, behind the wall if there is one */
#define OBJ_BACK 700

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
    {   /* the wall */
        u16 w = px < 0 ? trk_left[seg] : trk_right[seg]; s16 lim = w ? wall_lat[w - 1] - 200 : 3700;
        if (lim > 3700) lim = 3700;
        if (px > lim || px < -lim)
        {
            px = px < 0 ? -lim : lim;
            if (w && state == ST_RACE) { if (k > 130) start_crash(); else if (k > 40) { speed -= speed >> 5; if (skid_t == 0) { sfx(sfx_bump, sizeof(sfx_bump), 3); skid_t = 6; } } }
        }
    }
    s16 a = px < 0 ? -px : px;
    offroad = a > HALF_W + 100;
    shake = 0;
    if (a > KERB_X - 60 && k > 30) shake = (tick & 1) ? (offroad ? 2 : 1) : 0;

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
            u8 o = trk_obj[s1]; o = px < 0 ? o & 7 : o >> 3;
            if (o && !(px < 0 ? trk_left[s1] : trk_right[s1]) && a > OBJ_LAT - 420 && a < OBJ_LAT + 420) start_crash();
        }
    }
    if ((tick & 1) == 0) { if (state == ST_GOAL || state == ST_OVER) engine_off(); else engine_update(rpm, throttle || state == ST_GRID, offroad && k > 20); }
}

static __attribute__((noinline)) void move_rivals(void)
{
    u16 i, ahead = 0; s32 mine = ptot;
    Rider *r = rv;
    for (i = 0; i < N_RIVAL; i++, r++)
    {
        s32 d = r->tot - mine;
        u16 far = d > 28000 || d < -2500;                       /* out of sight: every fourth tick, four steps at once */
        if (state != ST_GRID && (!far || !((tick + i) & 3)))
        {
            s16 x = r->x, k = r->line;
            if ((tick + i) & 1 && !far) goto move;              /* in sight they move in every picture, but make up their minds in every other one */
            u16 seg = (u16) (r->pos >> 11), v = r->v;
            s16 vt = (s16) (mulu16(trk_vmax[seg], r->skill) >> 4), cv = trk_curve[seg];
            if (d > 90000) vt -= vt >> 3; else if (d < -60000) vt += vt >> 4;       /* keeps the pack together */
            if ((s16) v < vt) v += far ? 68 : 34; else if ((s16) v > vt + 30) v -= far ? 280 : 140;
            r->v = v; r->step = mulu16(v, 13) >> (far ? 4 : 6);
            /* racing line: inside of the corner, own lane elsewhere */
            if (((((tick + i) >> 2) + i * 5) & 15) == 0) r->tx = ((s16) (rnd() % 2600)) - 1300;
            k = r->line = r->tx + (cv > 100 ? 350 : cv < -100 ? -350 : 0);
            s16 l = cv >> 2; if (l > 64) l = 64; else if (l < -64) l = -64;
            r->lean += (l - r->lean) >> (far ? 2 : 1);
        move:
            r->pos += r->step; r->tot += r->step;
            if (r->pos >= TRACK_LEN) r->pos -= TRACK_LEN;
            if (x < k - 12) r->x = x + 12; else if (x > k + 12) r->x = x - 12;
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

static vu32 last_flip;                           /* vtimer then */
#define VLINE (*(vu8*) 0xC00008)
/* 30 fps have priority: is there just enough time left to finish this frame? */
static u16 first_pic;                           /* the first picture is made with the screen off: no hurry, no limits */
static inline u16 out_of_time(u8 line) { u8 v; u16 t = vtimer - last_flip; return t && tick > 2 && (t > 1 || ((v = VLINE) >= line && v < 224)); }

volatile u16 dbg_gone, dbg_sr, dbg_cut, dbg_miss, dbg_near, dbg_s0, dbg_s1, dbg_s2, dbg_kerb;
__attribute__((externally_visible, used)) u16 spr_max = 80;      /* places in the sprite table that may be used now */
static u16 tile_budget;                          /* bytes of streaming allowed this frame */
#define N_DQ 32
static u16 dq[N_DQ][8], n_dq;
static void stream(u16 frame, u16 tile)
{
    const Frame *f = &frames[frame];
    u32 from = (u32) (bike_tiles + (u32) f->first * 64), a = from >> 1; u16 len = f->count * 16, to = tile * 32;
    if ((u16) (a & 0xFFFF) > (u16) (0 - len) || n_dq == N_DQ) DMA_queueDma(DMA_VRAM, (void*) from, to, len, 2);       /* crosses a 128 KB border */
    else
    {   /* as the function above, in a fraction of the time */
        u16 *q = dq[n_dq++];
        q[0] = 0x9300 | (u8) len; q[1] = 0x9400 | (len >> 8);
        q[2] = 0x9600 | (u8) ((u16) a >> 8); q[3] = 0x8F02;
        q[4] = 0x9700 | (u16) (a >> 16); q[5] = 0x9500 | (u8) a;
        q[6] = 0x4000 | (to & 0x3FFF); q[7] = 0x80 | (to >> 14);
    }
    u16 n = f->count * 32; tile_budget = n < tile_budget ? tile_budget - n : 0;
}

/* Rivals (3 teams) and everything beside the track are streamed from ROM into a pool of 4-tile pages.  What is not drawn
 * in the current frame may be overwritten, in turn, so that the drawings a wall goes through again and again stay. */
#define PAGE        4                           /* tiles */
#ifndef VRAM_SPARE
#define VRAM_SPARE  0                           /* tiles kept free, for larger pictures of the motorcycles */
#endif
#define POOL_PAGES  ((VR_WINDOW / 32 - T_POOL - VRAM_SPARE) / PAGE)
#define N_ENT       100
typedef struct { u16 frame, stamp; u8 page, n; u16 next; } Ent;   /* a stretch of the pool, frame 0 = nothing in it.  They hang together in order of place, all round */
static Ent ent[N_ENT];                          /* number 0 always begins at page 0 */
#define AT(o_) ((Ent*) ((u8*) ent + (s16) (o_)))        /* links are distances from the start of the table */
#define OFF(e_) ((u16) ((u8*) (e_) - (u8*) ent))
static u16 n_free, free_ent[N_ENT];
static Ent *hand;                               /* where to look first the next time */
static u8 where[N_STREAM];                      /* entry + 1 of each streamed frame, 0 = not in the pool */
static u16 no_room;                             /* so many pages in a row are not to be had any more in this frame: do not search again */

static void pool_init(void)
{
    u16 i; for (i = 1; i < N_ENT; i++) free_ent[i - 1] = i * sizeof(Ent);
    ent[0].frame = 0; ent[0].page = 0; ent[0].n = POOL_PAGES; ent[0].next = 0; n_free = N_ENT - 1; hand = ent;
    memset(where, 0, sizeof(where));
}

static inline Ent *pool_has(u16 f)
{
    u16 w = where[f - FR_STREAM]; if (!w) return NULL;
    Ent *e = &ent[w - 1]; e->stamp = tick; return e;
}

static __attribute__((noinline)) Ent *pool_load_(u16 f, u16 keep)
{
    u16 n = (frames[f].count + PAGE - 1) >> 2, now = tick, sum = 0; Ent *e = hand, *first = e, *nx, *cur; s16 left = POOL_PAGES + n;
    if (keep && n >= no_room) return NULL;
    while (TRUE)
    {   /* neighbours that nobody needs, until there is room enough */
        u16 k = e->n; if ((left -= k) <= 0) { if (keep) no_room = n; return NULL; }
        if (e == ent) { sum = 0; first = e; }
        nx = AT(e->next);
        if ((u16) (now - e->stamp) <= keep && e->frame) { sum = 0; first = nx; }        /* keep = 1: those of the last picture stay as well, they may have to stand in */
        else if ((sum += k) >= n) break;
        e = nx;
    }
    cur = e;
    for (e = first; ; e = nx)
    {   /* evicted */
        nx = AT(e->next); if (e->frame) where[e->frame - FR_STREAM] = 0;
        if (e != first) free_ent[n_free++] = OFF(e);
        if (e == cur) break;
    }
    e = first;
    if ((sum -= n))
    {   /* what is left over */
        if (n_free) { Ent *r = AT(free_ent[--n_free]); r->frame = 0; r->page = e->page + n; r->n = sum; r->next = OFF(nx); nx = r; }
        else n += sum;
    }
    e->n = n; e->next = OFF(nx); hand = nx; e->frame = f; e->stamp = now; where[f - FR_STREAM] = (OFF(e) >> 3) + 1;
    stream(f, T_POOL + ((u16) e->page << 2));
    return e;
}

static u16 loads;                                /* how many more may be fetched now.  The others make do with a drawing much like theirs for a frame */
static inline Ent *pool_load(u16 f)
{
    Ent *e; if (!loads || (u16) (frames[f].count << 5) > tile_budget) return NULL;
    if ((e = pool_load_(f, 1))) loads--;
    return e;
}
static u16 no_room0;                            /* not even like that: do not try again in this frame */
/* it has to be: over the limit if need be, and at the expense of the last picture.  Only small ones may go beyond the transfer time */
static Ent *pool_must(u16 f)
{
    u16 n = frames[f].count << 5; if (n > tile_budget && n > 700) return NULL;
    Ent *e = pool_load_(f, 1); if (e || no_room0) return e;
    e = pool_load_(f, 0); if (!e) no_room0 = 1; return e;
}

/* -> where the frame is, NULL = not possible this time */
static inline Ent *pool_get(u16 f) { Ent *e = pool_has(f); return e ? e : pool_load(f); }

/* out of transfer time: the closest drawing of lo..hi that is still in the pool */
static Ent *pool_near(u16 f, u16 lo, u16 hi, u16 far)
{
    u16 i; Ent *e;
    for (i = 1; i <= far; i++)
    {
        if (f + i <= hi && (e = pool_has(f + i))) return e;
        if (f >= lo + i && (e = pool_has(f - i))) return e;
    }
    return NULL;
}

static inline u16 off_screen(const Frame *q, s16 x, s16 y) { return x + q->r <= 0 || x - q->r >= 320 || y + q->up >= BAR_LINE || y + q->dn <= 16; }

/* things behind a crest wait here until the others are placed: see spr_back() */
static struct { u16 f, t, at; s16 x, y, lim; } later[16]; static u16 n_later;
/* spr_add() for a strip that starts at x: only as much of it as fits into lim pixels.  The tiles of a sprite go column by column, so a
 * narrower one needs no other drawing */
static __attribute__((noinline)) void spr_strip(u16 f, u16 t, s16 x, s16 y, u16 at, s16 lim)
{
    const Frame *q = &frames[f]; const Piece *p = q->p; u16 n = q->n, c = spr_count, *o = spr_ptr; at = (at ^ A_PRI) + t;
    if (y + q->up >= BAR_LINE || y + q->dn <= 16) return;
    for (; n && c < spr_max; n--, p++)
    {
        s16 left = lim - p->dx, X, Y; u16 sz = p->size, w = (sz >> 7 & 0x18) + 8, a = at + p->tile, v;
        if (left <= 0) continue;
        v = (left + 7) & ~7; if (v < w) { sz -= (w - v) << 7; w = v; }
        X = x + 128 + (at & A_FLIP ? - p->dx - (s16) w : p->dx); if (X < 97 || X >= 448) continue;
        Y = y + 128 + p->dy; if (Y <= 152) a &= 0x7FFF;
        c++; *o++ = Y; *o++ = (sz & 0xFF00) | c; *o++ = a; *o++ = X;
    }
    spr_count = c; spr_ptr = o;
}
static __attribute__((noinline)) void wait_for(u16 f, u16 t, s16 x, s16 y, u16 at, s16 lim)
{
    if (n_later == 16) return;
    later[n_later].f = f; later[n_later].t = t; later[n_later].x = x; later[n_later].y = y; later[n_later].lim = lim; later[n_later++].at = at;
}
static void add_or_wait(u16 f, u16 t, s16 x, s16 y, u16 at) { if (at & A_BEHIND) wait_for(f, t, x, y, at, 0); else spr_add(f, t, x, y, at); }

/* c times the same strip, step pixels apart (q = slope, 6 bits), until w pixels are full.  cut: no further than that, else whole ones */
static __attribute__((noinline)) void run_of_strips(u16 f, u16 t, u16 at, s16 x, s16 y, s16 w, s16 step, s16 q, u16 c, u16 cut)
{
    s16 dx = at & A_FLIP ? -step : step, dy = mul16(step, q) >> 6;
    do
    {
        s16 lim = cut && w < step + 2 ? w : 0;
        if (at & A_BEHIND) wait_for(f, t, x, y, at, lim); else if (lim) spr_strip(f, t, x, y, at, lim); else spr_add(f, t, x, y, at);
        x += dx; y += dy; w -= step;
    } while (w > 2 && --c && (dx < 0 ? x > 0 : x < 320));
}

static s16 roll_step;                           /* which of the angles things are drawn for.  With some play, so that they do not all change again at once */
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
        Rider *r = who[i]; u16 z = zz[i], sz = 0; s16 x, y;
        if (z > rival_z[N_RIVAL_SIZE - 2]) sz = N_RIVAL_SIZE - 1; else while (z > rival_z[sz]) sz++;
        s16 l = r->lean, al = l < 0 ? -l : l;
        u16 team = r->team, f = team + sz * N_LEAN + (al < 9 ? 0 : al < 25 ? 1 : al < 46 ? 2 : 3);
        /* they come before anything else that is fetched, and what they looked like in the last picture is still there: a machine never goes missing */
        Ent *e = pool_get(f);
        if (!e) e = pool_near(f, team, team + N_RIVAL_SIZE * N_LEAN - 1, 6);
        if (!e) e = pool_must(f);
        while (!e && (f += N_LEAN) < team + N_RIVAL_SIZE * N_LEAN) if (!(e = pool_has(f))) e = pool_must(f);      /* too large for what is left of the transfer time: the next smaller one for a frame */
        if (!e) { dbg_gone++; continue; }
        road_at(z); road_lat(r->x, &x, &y);
        spr_add(e->frame, T_POOL + e->page * PAGE, x, y, A_PAL(3) | (road_hidden(z) ? A_BEHIND : 0) | (l > 0 ? flip_of(e->frame) : 0));
    }
}

static u16 pick(u16 z, const u16 *lim, u16 n) { u16 i = 0; while (i < n - 1 && z > lim[i]) i++; return i; }
static const u16 patch_z[6] = { 1850, 2620, 3700, 5400, 8000, 0 };

/* Everything on and beside the track stands on a grid of 4 m, so each distance is worked out only once.
 * row m is the m-th line of the grid in front of the camera: row_z(m) away, number (cam >> 10) + 1 + m on the lap */
#define N_ROWS 36
static struct { s16 x, y, sc, up; } row[N_ROWS]; static u8 row_ok[N_ROWS]; static u16 row_z0, row_odd;
static void rows_init(s32 cam) { u16 i; for (i = 0; i < N_ROWS; i++) row_ok[i] = 0; row_z0 = 1024 - ((u16) cam & 1023); row_odd = (u16) cam & 1024 ? 0 : 1; }     /* row_odd: the first one that starts a segment */
static inline u16 row_at(u16 m)                 /* as road_at(), returns the distance */
{
    u16 z = row_z0 + (m << 10);
    if (row_ok[m]) { at_x = row[m].x; at_y = row[m].y; at_sc = row[m].sc; at_up = row[m].up; }
    else { road_at(z); row[m].x = at_x; row[m].y = at_y; row[m].sc = at_sc; row[m].up = at_up; row_ok[m] = 1; }
    return z;
}

/* Red and white bars lying across all along both edges: close by one at a time, then pairs in one drawing, 8 m, and two pairs from
 * KERB_2 on.  They mark the road, so they come first: transfer time and places in the table are theirs before anybody else's. */
#define KERB_2      6100
#define KERB_ONE    3000
typedef struct { u16 f, t, at; s16 x, y; } Kerb;
static Kerb kb[40], *kb_end;

/* not in the pool yet: load it, or take one that looks much the same - the next direction or the next size behind, never a larger one - or load it all the same */
#ifndef CUT
#define CUT 154
#endif
#ifndef KLD
#define KLD 3
#define SLD 4
#endif
static u16 kerb_loads;
static s16 kerb_turn;                           /* from the drawings for this roll to those for the last one, right hand side */
static __attribute__((noinline)) Ent *kerb_get(const u16 *q, s16 x, s16 y, u16 set, u16 at)
{
    Ent *e; u16 w;
    if (off_screen(&frames[*q], x, y)) return NULL;
    if (kerb_loads && !out_of_time(10) && (e = pool_load(*q))) { kerb_loads--; return e; }
#define TRY(d_) if (q[d_] && (w = where[q[d_] - FR_STREAM])) return &ent[w - 1];
    u16 k = q - kerb_frame; while (k >= N_KERB * KERB_SETS) k -= N_KERB * KERB_SETS;
    if (k >= KERB_PAIR * KERB_SETS)
    {
        k = set; while (k >= KERB_DIRS) k -= KERB_DIRS;
        if (k < KERB_DIRS - 1) TRY(1)
        if (k) TRY(-1)
        if (set >= KERB_DIRS) TRY(-KERB_DIRS)
        if (set < KERB_SETS - KERB_DIRS) TRY(KERB_DIRS)
    }
    else if (k != (KERB_SIZES - 1) * KERB_SETS && k != (KERB_PAIR - 1) * KERB_SETS) TRY(KERB_SETS)
#undef TRY
    if (kerb_turn)
    {   /* the roll has just changed: not all at once, those of a moment ago will do until their turn comes */
        u16 o = q[at & A_FLIP ? -kerb_turn : kerb_turn]; if (o && (w = where[o - FR_STREAM])) return &ent[w - 1];
    }
    if ((e = pool_must(*q))) return e;
    dbg_kerb++;
    return NULL;
}

typedef struct { const u16 *frame; const s16 *lim; u16 flip; s16 tan; } Side;   /* drawings for this roll, as [size][climb][direction], and the limits between them */

static inline __attribute__((always_inline)) void kerb_put(const u16 *q, u16 set, u16 at, s16 x, s16 y)
{
    u16 f = *q, w = where[f - FR_STREAM]; Ent *e; Kerb *k = kb_end;
    if (w) { e = &ent[(u16) (w - 1)]; e->stamp = tick; }
    else if (!(e = kerb_get(q, x, y, set, at))) return;
    else { f = e->frame; e->stamp = tick; }
    k->f = f; k->t = T_POOL + ((u16) e->page << 2); k->at = at; k->x = x; k->y = y; kb_end = k + 1;
}

/* Drawings of two or four bars, each the one that ends where the next one starts, (dx, up) from here.  All of one side in one go: this way
 * everything stays in registers */
typedef struct { s16 x, y, dx, up; u16 lim, frame; } Want;
static inline s16 hi16(s32 v) { asm ("swap %0" : "+d" (v)); return (s16) v; }
static __attribute__((noinline)) void kerb_side(const Side *s, const Want *w, const Want *end)
{
    const s16 *lim = s->lim; const u16 *frame = s->frame; s16 t = s->tan;
    for (; w < end; w++)
    {
        const s16 *p = lim + w->lim; const u16 *q = frame + w->frame; s16 dx = w->dx, up = w->up;
        if (t) { s16 a = hi16(mul16(up, t)); up -= hi16(mul16(dx, t)); dx += a; }
        dx = -dx;
        if (dx > p[KERB_DIRS / 2]) { q += KERB_DIRS / 2 + 1; lim = p; p += KERB_DIRS / 2 + 1; while (dx > *p++) q++; p = lim; lim = s->lim; }
        else { const s16 *o = p; while (dx > *o++) q++; }
        p += KERB_DIRS; while (up > *p++) q += KERB_DIRS;
        kerb_put(q, q - frame - w->frame, s->flip, w->x, w->y);
    }
}

static __attribute__((noinline)) void pick_kerbs(void)
{
    static Want wl[10], wr[10];
    u16 seg = cam_seg, z = row_z0 + (row_odd << 10), m = row_odd, have = 0xFFFF, end = 16500; s16 x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    const u16 *kz = kerb_z + KERB_PAIR, *nz = kerb_near; Side l, r; Want *pl = wl, *pr = wr;
    u16 one = 0, lo = KERB_PAIR * (KERB_DIRS + KERB_UPS), fo = KERB_PAIR * KERB_SETS, o;       /* first drawing of the size, close by; the limits and drawings of the size further away */
    static u16 was; if (was != roll_step) { if (!first_pic) kerb_turn = (s16) (was - roll_step) * (N_KERB * KERB_SETS); was = roll_step; }
    o = roll_step; r.tan = kerb_tan[o]; o *= N_KERB; r.lim = kerb_lim + o * (KERB_DIRS + KERB_UPS); r.frame = kerb_frame + o * KERB_SETS;
    o = N_WROLL - 1 - roll_step; l.tan = kerb_tan[o]; o *= N_KERB; l.lim = kerb_lim + o * (KERB_DIRS + KERB_UPS); l.frame = kerb_frame + o * KERB_SETS;
    r.flip = A_PAL(3); l.flip = A_PAL(3) | A_FLIP; kb_end = kb;
    /* each bar by itself */
    for (; z < KERB_ONE; z += 2048, m += 2)
    {
        seg++;
#define SINGLE(o_) { road_kerbs(&x0, &y0, &x1, &y1); if (x1 < 336) kerb_put(r.frame + (o_), 0, r.flip, x1, y1); if (x0 > -16) kerb_put(l.frame + (o_), 0, l.flip, x0, y0); }
        if (z > 1100)
        {
            while (z > *nz) { nz++; one += KERB_SETS; }
            row_at(m); SINGLE(one)
        }
        while (z + 1024 > *nz) { nz++; one += KERB_SETS; }
        row_at(m + 1); SINGLE(one + KERB_SIZES * KERB_SETS)
#undef SINGLE
    }
    while (z < end)
    {
        u16 len = 2, zz = z, mm = m; s16 d;
        if (++seg >= N_SEG) seg -= N_SEG;                            /* the segment the piece starts in; two pairs start in an even one */
        if (z >= KERB_2 - 2048 && !(seg & 1))
        {
            if (kz < kerb_z + KERB_FAR) { kz = kerb_z + KERB_FAR; lo = KERB_FAR * (KERB_DIRS + KERB_UPS); fo = KERB_FAR * KERB_SETS; }
            len = 4; seg++; z += 2048; m += 2;
        }
        z += 2048; m += 2;
        if (have != mm) { row_at(mm); road_kerbs(&x0, &y0, &x1, &y1); }
        d = row[mm].up; pr->x = x1; pr->y = y1; pl->x = x0; pl->y = y0;
        have = mm + len; row_at(have); road_kerbs(&x0, &y0, &x1, &y1);
        at_up = d; if (road_hidden(zz)) continue;
        while (zz > *kz) { kz++; lo += KERB_DIRS + KERB_UPS; fo += KERB_SETS; }
        if (pr->x < 336 || x1 < 336) { pr->dx = x1 - pr->x; pr->up = pr->y - y1; pr->lim = lo; pr->frame = fo; pr++; }
        if (pl->x > -16 || x0 > -16) { pl->dx = pl->x - x0; pl->up = pl->y - y0; pl->lim = lo; pl->frame = fo; pl++; }
    }
    kerb_side(&r, wr, pr); kerb_side(&l, wl, pl);
}

static __attribute__((noinline)) void draw_kerbs(void)
{   /* spr_add() for small things of one or two sprites: each of them is looked at, not the whole */
    Kerb *k = kb, *end = kb_end; u16 c = spr_count, *o = spr_ptr;
    for (; k < end; k++)
    {
        const Frame *f = &frames[k->f]; const Piece *p = f->p; u16 n = f->n, a = (k->at ^ A_PRI) + k->t; s16 x = k->x + 128, y = k->y + 128;
        do
        {
            s16 Y = y + p->dy, X = x + (a & A_FLIP ? p->dxf : p->dx); u16 v = a + p->tile, sz = p->size; p++;
            if ((u16) (X - 97) >= 351 || (u16) (Y - 113) >= 223) continue;
            if (Y <= 152) v &= 0x7FFF;
            *o++ = Y; *o++ = sz | ++c; *o++ = v; *o++ = X;
        } while (--n);
    }
    spr_count = c; spr_ptr = o;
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

static __attribute__((noinline)) void draw_patches(s32 cam, u16 n, u16 rows)
{   /* rows n .. rows - 1 */
    u16 cnt = spr_count, *sp = spr_ptr, lim = spr_max; u8 last = speed < 300 ? 200 : 154;
    const Patch1 *set = pat[roll > 26];
    if (roll < -26 || roll > 26) set += 6;
    u16 b = (u16) (cam >> 10) + 1 + n, z = row_z0 + (n << 10);                   /* a row every 4 m, more than a frame's travel */

#define ROT 0x1800                               /* upside down: a second drawing for free, same slope */
#define PUT(q_, x_, y_, attr_) \
        if ((u16) ((x_) + 14 * 8) < 348 * 8 && (y_) < 214 * 8 && cnt < lim) { \
            *sp++ = ((y_) >> 3) + (q_)->dy; *sp++ = (q_)->size | ++cnt; *sp++ = (q_)->attr ^ (attr_); *sp++ = ((x_) >> 3) + (q_)->dx; }
#define OFFS(lat_, dx_, dy_) dx_ = sh13(mul16(lat_, at_sc)); dy_ = -sh14(mul16(dx_, r_sin))

    for (; n < rows; n++, b++, z += 1024)
    {
        if (cnt >= lim || out_of_time(last)) break;                          /* only the farthest, least visible ones are missing then */
        if (z < 1200) continue;
        u16 h = hash(b >= N_SEG * 2 ? b - N_SEG * 2 : b); s16 x, y, dx, dy, ex, ey;
        const Patch1 *q = set + pick(z, patch_z, 6);
        row_at(n); if (road_hidden(z)) continue;
        OFFS((s16) (h & 511) - 1800, x, y); x += at_x; y += at_y;       /* one random start, ... */
        OFFS(860, dx, dy);                                              /* ... then a random walk across by additions */
        ex = dx >> 2; ey = dy >> 2;
        PUT(q, x, y, (h & 0x200) ? ROT : 0);
        x += dx; y += dy; if (h & 0x1000) { x += ex; y += ey; }
        PUT(q, x, y, (h & 0x400) ? ROT : 0);
        x += dx; y += dy; if (h & 0x2000) { x += ex; y += ey; }
        PUT(q, x, y, (h & 0x800) ? ROT : 0);
        x += dx; y += dy; if (h & 0x4000) { x -= ex; y -= ey; }
        PUT(q, x, y, (h & 0x100) ? ROT : 0);
        if (n < 2)                                                      /* the grass too */
        {
            s16 lat = 2700 + ((h >> 5) & 1023); if (h & 1) lat = -lat;
            OFFS(lat, dx, dy); dx += at_x; dy += at_y; q += 12; PUT(q, dx, dy, A_PAL(1));
        }
    }
#undef OFFS
#undef PUT
#undef ROT
    spr_ptr = sp; spr_count = cnt;
}


static u16 grow;                                 /* things come into view from nothing: 256 = all of their size */
static __attribute__((noinline)) void put_object(u16 kind, s16 x, s16 y, u16 at)
{
    u16 h = (u16) (mulu16(at_sc, scen_h[kind]) >> 16); if (grow < 256) h = mulu16(h, grow) >> 8; if (h > scen_max[kind]) h = scen_max[kind];
    const u16 *tab = scen_frame + kind * 121; u16 f = tab[h];
    if (off_screen(&frames[f], x, y)) return;
    Ent *b = pool_get(f); if (!b) b = pool_near(f, tab[0], f, 3); if (!b) b = pool_must(f);
    if (b) add_or_wait(b->frame, T_POOL + b->page * PAGE, x, y, at);
}

/* Rails, fences, hoardings, trees, stands: strips along the road, running away from us, placed by the far end and joined.  There is a
 * drawing for each of N_WSIZE distances and N_SLOPE slopes of the foot on the screen.  16 m each, low ones 8 m as long as they are near. */
#define WALL_END 25600
#define WALL_TALL 19000
#define OVER_END 32000
#define WALL_PER (N_SLOPE * N_WSIZE)

/* it cannot be fetched now: another slope, or one size smaller.  Never a bigger one, that jumps to the eye */
static __attribute__((noinline)) Ent *wall_near(const u16 *p, u16 kind)
{
    static const s8 dr[] = { 0, 1, -1 };                        /* about the same slope, or it seems to be turned the wrong way */
    const u16 *lo = wall_frame + kind * WALL_PER; u16 at = p - lo, r = divu16(at, N_WSIZE), k = at - r * N_WSIZE, i, j; Ent *b;
    for (i = 0; i < 3; i++)
    {
        u16 kk = k + i; if (kk >= N_WSIZE) continue;
        for (j = 0; j < 3; j++) { u16 rr = r + dr[j]; if (rr < N_SLOPE && (b = pool_has(lo[rr * N_WSIZE + kk]))) { dbg_near++; return b; } }
    }
    if ((b = pool_must(*p))) return b;
    dbg_miss++; return NULL;
}

/* gantries and the bridge: one drawing from 24 m on, nearer - and the bridge always - a row of slices */
static __attribute__((noinline)) void put_over(u16 kind, u16 z, u16 hid)
{
    s16 x, y, r = roll + 80; u16 i, at = A_PAL(0) | hid; r = r < 0 ? 0 : r >> 5; if (r >= N_WROLL) r = N_WROLL - 1;
    road_lat(0, &x, &y);
    if (kind < N_OVER && z > 6000)
    {
        if (z > 25600) z += (z - 25600) * 4;                    /* just coming up: smaller still */
        for (i = 0; z > over_z[i]; i++);
        const u16 *q = over_frame + (kind * N_WROLL + r) * N_OVERZ + i; Ent *b = pool_get(*q);
        if (!b && i < N_OVERZ - 1) b = pool_has(q[1]);
        if (!b && i) b = pool_has(q[-1]);
        if (b) { add_or_wait(b->frame, T_POOL + b->page * PAGE, x, y, at); return; }
    }
    if (z < 2800) return;
    for (i = 0; z > bridge_z[i]; i++);
    Ent *b = pool_get(bridge_frame[(kind * N_WROLL + r) * N_BRIDGEZ + i]); if (!b) return;
    s16 hgt = sh13(mul16(CAM_H, at_sc)) >> 3, t = (s16) (((s32) r_sin * 2) >> 7), n = 10, wd = 32;       /* back up to the height of the eye */
    y -= hgt; x -= mul16(hgt, t) >> 8;
    s16 x0 = 0, half = sh13(mul16(2816, at_sc)) >> 3;
    if (kind < N_OVER) { x0 = x - half; n = (half * 2 + 16) >> 5; if (x0 < -32) { n -= (-x0) >> 5; x0 += ((-x0) >> 5) << 5; } if (x0 + n * 32 > 352) n = (352 - x0) >> 5; }
    for (; n > 0; n--, x0 += wd) add_or_wait(b->frame, T_POOL + b->page * PAGE, x0, y - (s16) (mul16(x0 - x, t) >> 8), at);
}

#define IS_TALL(what_) (((what_) >> 24) >= WALL_STAND || (u8) ((what_) >> 16) >= WALL_STAND)
#define TOWER(k_) ((k_) && (((k_) & 7) == SC_TOWER + 1 || (k_) >> 3 == SC_TOWER + 1))      /* seen from further away, and alone: it has a longer way to grow */
#define TOWER_END 35000
#define CROWDED(p_) (IS_TALL((p_)[0]) || IS_TALL((p_)[1]))             /* stands have a drawing on every other segment only */
/* segments from here to the next with a gantry, a tower, or something in front of a stand, and how many follow on without a gap */
static u8 to_next[N_SEG];
static __attribute__((noinline)) void find_specials(void)
{
    u16 i, d = 255, n = N_SEG * 2;
    while (n--)
    {
        i = n >= N_SEG ? n - N_SEG : n; const u32 *p = trk_side + i; u32 what = *p;
        if ((what & 0xFF00) || TOWER((u8) what) || ((u8) what && CROWDED(p))) d = 0; else if (d < 255) d++;
        to_next[i] = d;
    }
}
static __attribute__((noinline)) void put_singles(u32 what, u16 hid)      /* row_at() is where they are */
{
    u16 k = (u8) what; s16 x, y;
    if (k & 7) { road_lat(-(OBJ_LAT + (what >> 24 ? OBJ_BACK : 0)), &x, &y); put_object((k & 7) - 1, x, y, A_PAL(1) | hid | A_FLIP); }
    if (k >> 3) { road_lat(OBJ_LAT + ((u8) (what >> 16) ? OBJ_BACK : 0), &x, &y); put_object((k >> 3) - 1, x, y, A_PAL(1) | hid); }
}

/* How far they reach follows the time there is, slowly: near the limit the far end draws in a little, instead of coming and going */
static u16 reach;
static __attribute__((noinline)) void draw_scenery(s32 cam)
{
    if (reach < 12000 || tick < 3) reach = 19000;
    u16 seg = (u16) (cam >> 11) + 1, z = 2048 - ((u16) cam & 2047), m = row_odd, now = tick; const u16 *zz = wall_z;
    s16 r = roll_step;
    static const u8 usual[] = { 5, 4, 3, 2, 0 };     /* slope for each angle of the camera, where nothing better is known */
    u16 sz = 0;
    if (seg >= N_SEG) seg = 0;
    const u32 *sd = trk_side + seg, *line = seg > 20 ? trk_side + N_SEG : trk_side;
    if (z < 1500) { z += 2048; m += 2; sd++; }
    {   /* gantries, and lamps in front of the stands: first, so that they get their share of the crowded lines */
        u16 z1 = z, m1 = m; const u32 *s1 = sd;
        for (; z1 < TOWER_END; z1 += 2048, m1 += 2, s1++)
        {
            if (s1 >= trk_side + N_SEG) s1 -= N_SEG;
            u16 skip = to_next[s1 - trk_side]; if (skip) { if (skip > (u16) (TOWER_END - z1) >> 11) break; z1 += skip << 11; m1 += skip * 2; s1 += skip; if (s1 >= trk_side + N_SEG) s1 -= N_SEG; }
            u32 what = *s1; u8 k = what, far = TOWER(k);
            row_at(m1); u16 hid = road_hidden(z1) ? A_BEHIND : 0;
            if (k && (far || z1 < WALL_END)) { grow = far ? (u16) (TOWER_END - z1) >> 6 : (WALL_END - z1) >> 5; put_singles(what, hid); row_at(m1); }
            if ((u8) (what >> 8) && z1 < OVER_END) put_over((u8) (what >> 8) - 1, z1, hid);
        }
    }
    for (; z < reach; z += 2048, m += 2, sd++)
    {
        u32 what = *sd; u16 k; s16 x, y;
        if (z > WALL_ODD && ((u16) (sd - trk_side) & 1)) what &= 0xFFFF;
        if (z > WALL_TALL)
        {   /* stands and pits: small by now, and there is too much on these lines already */
            if ((what >> 24) >= WALL_STAND) what &= 0xFFFFFF;
            if ((u8) (what >> 16) >= WALL_STAND) what &= 0xFF00FFFF;
        }
        if (!what && sd != line) continue;
        if (loads > 1 && out_of_time(104)) loads = 1;                       /* short of time: make do with what is there, but leave nothing out */
        if (out_of_time(CUT)) { dbg_cut++; reach = z; break; }                    /* emergency only */
        row_at(m); u16 hid = road_hidden(z) ? A_BEHIND : 0;
        while (z > *zz) { zz++; sz++; }
        s16 cx = at_x, cy = at_y, sc = at_sc, near;
        if (sd == line && !hid && z < 10000)
        {   /* start / finish line */
            u16 s = z < 4200 ? 0 : z < 7000 ? 1 : z < 12000 ? 2 : 3; s16 k, st = s ? 512 : 420;
            if (s && r == N_WROLL / 2) { st = z >> 3; s = 4; }           /* level: 32 pixels at a time, that is a third of the sprites */
            for (k = -HALF_W + (st >> 1); k < HALF_W; k += st) { road_lat(k, &x, &y); spr_add(FR_CHECK + s, T_SHEET, x, y, A_PAL(1)); }
        }
        /* a strip goes from here to where the next one nearer by starts, no more and no less: cut off there, or repeated */
#define PANEL(r_, sx_, sy_, fl_) \
        { \
            s16 L = sh13(mul16(wall_lat[k - 1], sc)), d = sh14(mul16(L, r_sin)), X = cx sx_ L, Y = cy sy_ d, N, M, q = 0, w_, g, len, s2; \
            if ((0 sx_ 1) < 0 ? X > 0 : X < 320 << 3) {           /* else it starts beside the picture, and leads away from it */ \
            u16 wide = k > N_WLOW || z > WALL_ODD + 2048;           /* the next one is 16 m nearer, not 8 */ \
            g = usual[r_]; \
            if (k > N_WLOW) { s16 a = (k > WALL_STAND && WALL_TALL < reach ? WALL_TALL : reach) - z; s2 = a < 0 ? N_WSIZE - 1 : N_WSIZE - 1 - (a >> 10); if (s2 < (s16) sz) s2 = sz; } else s2 = sz; \
            {   /* where it goes from here to the next row this side, or how it got here from the row beyond: on the screen that is the same line */ \
                row_at(!near ? m + 2 : wide && z >= 5400 ? m - 4 : m - 2); \
                L = sh13(mul16(wall_lat[k - 1], at_sc)); d = sh14(mul16(L, r_sin)); N = at_x sx_ L; M = (at_y sy_ d) - Y; N = (0 sx_ 1) * (N - X); if (!near) { N = -N; M = -M; } \
                w_ = N > 0 ? N >> 3 : 0; \
                if (N >= 16 && M < 8000 && M > -8000) { q = div16((s32) M << 6, N); const s16 *t = wall_slim; for (g = 0; q > *t; t++) g++; } \
                else if (N < 16 && M > 40) g = N_SLOPE - 1; \
                else if (N < 16 && M < -40) g = 0; \
                if (!near || (wide && z < 5400)) w_ = 200;          /* up to the edge of the picture */ \
                if (w_ < 6) w_ = 6; else if (w_ > 200) w_ = 200; \
            } \
            len = wall_len[(k - 1) * N_WSIZE + s2]; \
            const u16 *p = wall_frame + mulu16(k - 1, WALL_PER) + g * N_WSIZE + s2; u16 f = *p, w; Ent *b; \
            x = X >> 3; y = Y >> 3; \
            if ((w = where[f - FR_STREAM])) { b = &ent[(u16) (w - 1)]; b->stamp = now; } \
            else if (off_screen(&frames[f], x, y) && !(w_ > len && k <= WALL_STAND + 2)) b = NULL; \
            else if (!(b = pool_load(f)) && (b = wall_near(p, k - 1))) { f = b->frame; if (len > frames[f].r) len = frames[f].r; } \
            if (b) \
            { \
                u16 t = T_POOL + ((u16) b->page << 2), at = A_PAL(wall_pal[k - 1]) | hid | (fl_), c = 4; s16 step = len - 2; \
                if (k > WALL_STAND + 2) c = 1;                      /* with an end wall: there is only one end */ \
                if (k > N_WLOW && s2 < 5 && w_ < 200)                         /* trees and boards are not cut, but moved together */ \
                { \
                    if (w_ > step) { u16 n = 2; while (n < 4 && mulu16(n, step) < (u16) w_) n++; if (c > 1) { c = n; step = divu16(w_, n); } } \
                    else if (w_ * 2 > len) c = 1; \
                } \
                run_of_strips(f, t, at, x, y, w_, step, q, c, k <= N_WLOW || s2 >= 5 || c == 4); \
            } } \
        }
        if (what >> 16)
        {
            near = z >= 3300;                                       /* else the next row is beside the camera or behind it */
            if ((k = what >> 24)) PANEL(N_WROLL - 1 - r, -, +, A_FLIP)
            if ((k = (u8) (what >> 16))) PANEL(r, +, -, 0)
        }
#undef PANEL
        if ((u8) what && !(what & 0xFF00) && !CROWDED(sd) && !TOWER((u8) what)) { at_x = cx; at_y = cy; at_sc = sc; grow = (u16) (reach - z) >> 5; put_singles(what, hid); }
    }
}

static s16 yaw;                                  /* background pan */
static __attribute__((noinline)) void draw_far(s32 cam)
{   /* bushes on the true horizon, clouds behind: all of it behind the ground */
    s16 i;
    spr_back(0);
    for (i = 0; i < n_later; i++)
        if (later[i].lim) spr_strip(later[i].f, later[i].t, later[i].x, later[i].y, later[i].at, later[i].lim); else spr_add(later[i].f, later[i].t, later[i].x, later[i].y, later[i].at);
    n_later = 0;
    s16 y0 = world_hy, x0 = 160 - (s16) (((s32) GROUND_DY * r_sin) >> 14);
    s16 t = (s16) (((s32) r_sin * 2) >> 7);      /* tan, 8 bits */
    s16 dip = ((t < 0 ? -t : t) >> 5) - 5;       /* no gap below them on the slope */
    for (i = 0; i < 3; i++)
    {
        s16 x = ((i * 170 + yaw) & 511) - 80;
        if (x > 340) continue;
        spr_add(FR_HILL + (i & 1), T_SHEET, x, y0 - (s16) (mul16(x - x0, t) >> 8) + dip, A_PAL(1) | A_BEHIND);
    }
    s16 wx = trk_wheel[cam_seg], wn = wx == 999 ? 999 : trk_wheel[cam_seg + 1];       /* the last segments have none */
    if (wn != 999)
    {   /* the ferris wheel where it really is, moving evenly from segment to segment */
        static u16 had; u16 f = wheel_frame[trk_wsize[cam_seg]];
        s16 x = 160 + wx + (s16) (mul16(wn - wx, (u16) cam & 2047) >> 11);
        if (x > -30 && x < 350)
        {
            Ent *e = pool_get(f); if (e) had = f; else if (had) e = pool_get(had);      /* the new size is not there yet: one more picture of the old one */
            if (e) spr_add(e->frame, T_POOL + e->page * PAGE, x, y0 - (s16) (mul16(x - x0, t) >> 8) + 2, A_PAL(1) | A_BEHIND);
        }
    }
    {   /* banks of cumulus put together from one drawing and its mirror image, streaks higher up */
        static const struct { s16 x, y, f; } sky[] = { { 0, 6, 0 }, { 30, 2, 2 }, { 200, 26, 1 }, { 334, 9, 0 } };
        for (i = 0; i < 4; i++)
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
    u16 i, k = speed >> 4, seg = (u16) (ppos >> 11), *sp = spr_ptr, c = spr_count; static u16 old = 0xFFFF; static char s[4];
#define RAW(x_, y_, sz_, at_) { *sp++ = (y_) + 128; *sp++ = (sz_) << 8 | ++c; *sp++ = at_; *sp++ = (x_) + 128; }
    RAW(-127, 0, SPRITE_SIZE(1, 2), T_PLANE) RAW(-128, 0, SPRITE_SIZE(1, 2), T_PLANE)
    RAW(-127, BAR_LINE, SPRITE_SIZE(1, 2), T_PLANE) RAW(-128, BAR_LINE, SPRITE_SIZE(1, 2), T_PLANE)
    if (k != old) { unum(s, k, 3); old = k; }
    for (i = 0; i < 3; i++) if (s[i] != ' ') RAW(70 + i * 9, 188, SPRITE_SIZE(1, 2), (T_FONT + TI_FONT16 + (s[i] - '0') * 2) | A_PRI)
    RAW(99, 194, SPRITE_SIZE(3, 1), (T_FONT + TI_KMH) | A_PRI)
    spr_ptr = sp; spr_count = c;
#undef RAW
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
    /* course map */
    /* it does not blink: a sprite more or less on its lines, and something else at the far end of them comes and goes with it */
    spr_add(FR_DOT, T_SHEET, 250 + trk_mapx[seg], 60 + trk_mapy[seg], 0);
    {   Rider *r = &rv[N_RIVAL - 1]; seg = (u16) (r->pos >> 11); spr_add(FR_DOT + 1, T_SHEET, 250 + trk_mapx[seg], 60 + trk_mapy[seg], 0); }
    spr_add(FR_MAP, T_SHEET, 250, 60, 0);
}

#define WAVE 1                                  /* frames between the two pictures of the player: hair and tyre */
#define POSE_STEP (63 / (N_POSE - 1))
static u16 pose;
static void pick_pose(void)                      /* before anything else is streamed: this one cannot wait */
{   /* with some play, so that it does not flicker between two drawings */
    s16 al = lean < 0 ? -lean : lean;
    if (pose == N_POSE) pose = 0;
    if (al > pose * POSE_STEP + POSE_STEP / 2 + 2 || al + POSE_STEP / 2 + 2 < pose * POSE_STEP) pose = (al + POSE_STEP / 2) / POSE_STEP;
    if (al >= 62 || pose > N_POSE - 1) pose = N_POSE - 1; else if (al < 4) pose = 0;
    if (state == ST_CRASH) pose = st_timer < 44 ? N_POSE - 1 - ((st_timer >> 2) & 1) : 0;
    /* one foot on the ground until she moves off */
    if (state == ST_GRID || (pframe_vram == N_POSE && state == ST_RACE && speed < 60)) pose = N_POSE;
    if (pose != pframe_vram) { stream(FR_PLAYER + (pose << 1), T_PLAYER); pframe_vram = pose; }      /* with the hair of both pictures */
}

static __attribute__((noinline)) void draw_player(void)
{
    s16 y = HORIZON + GROUND_DY - (shake ? 1 : 0); u16 f = pose;
    u16 fl = lean > 0 ? A_FLIP : 0;
    if (state == ST_CRASH)
    {   /* tumbling */
        u16 t = st_timer >> 2;
        if (st_timer < 44) { fl = (t & 2) ? A_FLIP : 0; y -= (t & 1) * 5; spr_add(FR_SMOKE + ((t + 1) % 3), T_SHEET, 134 + (hash(t) & 50), y - 10, A_PAL(1)); }
    }
    else if ((skid_t > 2 || offroad) && speed > 700) spr_add(FR_SMOKE + (tick & 1), T_SHEET, 160 - (lean >> 1) + ((tick & 3) << 2) - 6, y - 5, A_PAL(1));
    else if (f == N_POSE - 1 && speed > 1500 && (tick & 2)) spr_add(FR_SMOKE + (tick & 1), T_SHEET, 160 - (lean >> 1) + ((tick & 1) << 2), y - 4, A_PAL(1));     /* sliding */
    static u8 wave, wave_t;                         /* her hair in the wind: another picture every WAVE frames */
    if (speed > 300 && ++wave_t >= WAVE) { wave_t = 0; wave ^= 1; }
    if (f == N_POSE) fl = wave = 0;
    if (!f && state != ST_CRASH) fl = 0;            /* upright there is one drawing only: flipping it would throw the hair across */
    spr_add(FR_PLAYER + (f << 1) + wave, T_PLAYER, 160, y, A_PAL(2) | fl);
}

static volatile u16 pending;                    /* a picture is waiting for its vblank */
static inline void wait_flip(void) { while (pending); }
static __attribute__((noinline)) void draw_scene(void)
{
    s32 cam = wrap(ppos - CAM_BACK);
    { s16 a = (roll_step << 5) - 80; if (roll < a - 5 || roll >= a + 37) { a = (roll + 80) >> 5; roll_step = a < 0 ? 0 : a >= N_WROLL ? N_WROLL - 1 : a; } }
    road_setup(cam, px, roll, shake);
    road_raster();
    wait_flip();                                    /* everything up to here may be done before the last picture is on the screen */
    tile_budget = first_pic ? 60000 : 4300;
    no_room = 255; no_room0 = 0;
    pick_pose();
    spr_begin();
    rows_init(cam);
    draw_hud_sprites();
    loads = first_pic ? 99 : 3;
    draw_rivals(cam, 1);
    draw_player();
    draw_rivals(cam, 0);
    dbg_sr = spr_count;
    loads = kerb_loads = first_pic ? 99 : KLD; pick_kerbs(); if (loads < 2) loads = 2;
    draw_kerbs();
    dbg_s0 = spr_count;
    loads = first_pic ? 99 : SLD; spr_max = 77; draw_scenery(cam); spr_max = 80;        /* some places are for the horizon */
    dbg_s1 = spr_count;
    if (spr_count >= 77 || out_of_time(CUT - 22)) { if (reach > 14000) reach -= 800; } else if (speed > 300 && spr_count < 71 && !out_of_time(CUT - 40) && reach < WALL_END) reach += 80;
    loads = first_pic ? 9 : 1; draw_far(cam);
    dbg_s2 = spr_count;
    /* the grain: what is left of the table, of the time and of the 320 pixels a line; one less does not show.  But standing still nothing may come and go: always the same few then */
    if (speed < 300 && spr_count < 68) spr_max = spr_count + 12;
    draw_patches(cam, 0, 7); spr_max = 80;
    spr_end();
    yaw -= (s16) (mul16(trk_curve[cam_seg], speed >> 4) >> 13);
    if (!out_of_time(198)) hud_update();            /* it can wait */
    first_pic = 0;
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
    for (q = (const u32*) dq, n = n_dq; n; n--) { *p = *q++; *p = *q++; *p = *q++; *p = *q++; }
    n_dq = 0;
}

/* Sound driver calls wait for the Z80 with interrupts masked, for up to a dozen lines or more: fatal for the raster code.
 * So they are made from the V-int of the vblank in the middle of a game frame, the one without any transfers. */
void sound_vint(void)
{
    if (!(req_song || req_smp[2] || req_smp[3])) return;
    z80_int_passed();
    if (req_song) { XGM2_play(req_song); req_song = NULL; }
    if (req_smp[2]) { XGM2_playPCM(req_smp[2], req_len[2], SOUND_PCM_CH2); req_smp[2] = NULL; }
    if (req_smp[3]) { XGM2_playPCM(req_smp[3], req_len[3], SOUND_PCM_CH3); req_smp[3] = NULL; }
}

/* Everything is queued while the picture is still being displayed: vblank is just long enough for the transfers. */
static u16 queued;
static void queue_text(void)
{
    u16 i; for (i = 0; win_dirty >> i; i++) if (win_dirty & (1 << i)) DMA_queueDmaFast(DMA_VRAM, win[i], VR_WINDOW + i * 128, 40, 2);
    win_dirty = 0;
}
static __attribute__((noinline)) void prepare(void)
{
    u16 i;
    static u16 line0[16];                                       /* whole line every time: also repairs stray writes */
    for (i = 0; i < 16; i++) line0[i] = game_pal[i];
    DMA_queueDmaFast(DMA_CRAM, line0, 0, 16, 2);
    raster_queue();
    queue_text();
    if (bar_dirty) { DMA_queueDmaFast(DMA_VRAM, bar[0], VR_PLANE_A + 30 * 256, 40, 2); DMA_queueDmaFast(DMA_VRAM, bar[1], VR_PLANE_A + 31 * 256, 40, 2); bar_dirty = 0; }
    queued = 1;
}

static u16 told;                                /* the Z80 knows that there will be transfers */
static void text_only(void) { queue_text(); VDP_waitVSync(); dma_flush(); *((vu16*) VDP_CTRL_PORT) = 0x8F00; *((vu32*) VDP_CTRL_PORT) = 0x40000010; }        /* pause */
/* called at the very start of vblank */
static __attribute__((noinline)) void commit(void)
{
    if (!queued) prepare();
    queued = 0;
    raster_flip();
    { u8 v; do v = VLINE; while (v >= 222 && v < 226); }        /* the Z80 must have taken its interrupt, or the music loses a step */
    if (!told) z80_keep_off(1);
    dma_flush();
    z80_int_passed(); z80_keep_off(0);
    *((vu16*) VDP_CTRL_PORT) = 0x8F00; *((vu32*) VDP_CTRL_PORT) = 0x40000010;      /* park the port on VSRAM */
    JOY_update();                                               /* SGDK only polls from SYS_doVBlankProcess() */
}

/* The picture changes in the V-int, on the 2nd vblank after the last change (30 fps), or the next one after that.  So the main program need
 * not wait for it, but goes on with the road of the next picture: what one has left over helps the next. */
u16 dbg_frames, dbg_late;                       /* frame counters for debugging */
u16 flip_vint(void)
{
    u16 t; if (!pending || (t = vtimer - last_flip) < 2) return 0;
    commit();
    if (t > 2) dbg_late++;
    dbg_frames++; last_flip = vtimer; pending = 0;
    return 1;
}
static void hand_over(void)
{
    u8 v;
    while (vtimer - last_flip < 1);
    /* not too early, the Z80 has to live on what it has got until after the transfers.  At the very end commit() has to do it */
    do v = VLINE; while ((v < 130 || v >= 228) && vtimer - last_flip < 2);
    if (v < 212 || v >= 228) { z80_keep_off(1); told = 1; } else told = 0;
    pending = 1;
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

__attribute__((externally_visible)) volatile u16 dbg_auto;      /* poked by the test script */
static u16 demo;

void race_run(u16 manual)
{
    demo = manual == 2; manual_box = manual == 1;
    raster_init(); find_specials(); patches_init(); pool_init(); road_reset(); reset_race(); hud_init(); hud_update();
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
    first_pic = 1; n_dq = 0;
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
            u16 s = (u16) (ppos >> 11); s16 c = trk_curve[s + 1]; s16 aim = px + lean * 7;
            s += 3; if (s >= N_SEG) s -= N_SEG;
            pad = 0; if ((speed >> 4) < trk_vmax[s] - 4) pad |= BUTTON_B; else if ((speed >> 4) > trk_vmax[s] + 6) pad |= BUTTON_A;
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
            wait_flip(); engine_off(); XGM2_pause(); put16(16, 5, "PAUSE", CH16W, TI_FONT16W);
            text_only();
            do { VDP_waitVSync(); pad_old = pad; pad = JOY_readJoypad(JOY_1); } while (!PUSHED(BUTTON_START));
            put16(16, 5, "     ", CH16W, TI_FONT16W); XGM2_resume();
        }
        move_player();
        move_rivals();
        if (demo && (tick & 31) == 1) put16(18, 5, (tick & 32) ? "DEMO" : "    ", CH16W, TI_FONT16W);
        if (state == ST_GOAL && st_timer == 20) put16(18, 5, "GOAL", CH16W, TI_FONT16W);
        if (state == ST_OVER && st_timer == 2) put16(16, 5, "TIME UP", CH16W, TI_FONT16W);
        draw_scene();

        prepare();
        hand_over();
        if ((state == ST_GOAL && (st_timer > 300 || (st_timer > 90 && PUSHED(BUTTON_START)))) || (state == ST_OVER && st_timer > 150)) break;
    }
    wait_flip(); raster_stop(); engine_off(); XGM2_stop();
    VDP_setVerticalScroll(BG_A, 0); VDP_setWindowVPos(FALSE, 0);
}
