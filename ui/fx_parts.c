/* fx_parts.c : 칸 안 손맛의 알갱이, 의성어, 자국. 무엇이 보이는지는 fx_parts.h에 있다.
 *
 * 수치의 근거(20틱/초로 바꾼 것). PICO-8 교재의 알갱이(자리, 속도, 나이, 수명, 크기, 나이별 색표)를 틱 단위로 옮겼다:
 * 속도는 틱마다 감속을 곱해 "빠르게 튀어 나가 천천히 멈춤"이 되고, 색은 수명의 몫으로 고른다(흰색 -> 주된 색 -> 어두운 색).
 * 알갱이가 적을 때 완전한 난수는 한쪽으로 쏠려 보이므로 각도는 고르게 나누고 조금만 흩는다. 수명은 3~8틱이고 첫 틱에 이미
 * 바깥으로 퍼져 있어 가장 크고 밝다(이펙트 수명의 앞 4분의 1 안에 정점). 자국은 한 번 그리면 다음 장에서 바뀌는 것이 없어
 * Sixel로 보내는 양이 가장 적은 효과다. 개수만 막는다. */
#include "ui/fx_parts.h"

#include <math.h>
#include <string.h>

static const rgb_t INK = { 0x1c, 0x16, 0x30 }, WHITE = { 0xff, 0xff, 0xff };

/* ---- 알갱이 ---- */
typedef struct {
    int n[4], life[4];           /* 세기(1~3)별 수와 수명 */
    float sp0, sp1;              /* 첫 속도(칸/틱)의 범위 */
    float drag, grav;            /* 틱마다 속도에 곱하는 값, 틱마다 세로 속도에 더하는 값(음수는 위로) */
    float a0, a1;                /* 각도의 범위(도, 0이 오른쪽, 90이 아래) */
    int size0[4];                /* 첫 틱의 크기(칸) */
    rgb_t ramp[4];               /* 첫 틱의 색, 그 뒤 세 단계 */
} preset_t;

static const preset_t PRE[FXQ_PRESETS] = {
    /* 타격 불꽃: 흰 -> 노랑 -> 주황 -> 어두운 주황. 세기 2 이상은 가운데 흰 덩어리 한 틱 */
    [FXQ_SPARK] = { { 0, 3, 6, 9 }, { 0, 3, 5, 7 }, 2.8f, 4.0f, 0.68f, 0.0f, 0.0f, 360.0f, { 0, 2, 3, 3 },
                    { { 0xff, 0xff, 0xff }, { 0xff, 0xe1, 0x4a }, { 0xff, 0x9a, 0x2a }, { 0xb8, 0x50, 0x1c } } },
    /* 득점 팝: 흰 -> 금색, 고르게 여섯 갈래 */
    [FXQ_POP] = { { 0, 4, 6, 8 }, { 0, 4, 4, 5 }, 2.2f, 2.8f, 0.70f, 0.0f, 0.0f, 360.0f, { 0, 2, 2, 2 },
                  { { 0xff, 0xff, 0xff }, { 0xff, 0xcc, 0x2a }, { 0xe8, 0xa8, 0x1c }, { 0xa8, 0x74, 0x1a } } },
    /* 먼지: 발밑에서 좌우로 낮게, 조금 떠오른다. 무채색(누구의 색도 아니다) */
    [FXQ_DUST] = { { 0, 2, 3, 3 }, { 0, 4, 5, 5 }, 0.9f, 1.5f, 0.60f, -0.2f, 0.0f, 0.0f, { 0, 2, 2, 2 },
                   { { 0xc8, 0xc8, 0xd0 }, { 0xa8, 0xa8, 0xb4 }, { 0x84, 0x84, 0x8f }, { 0x5c, 0x5c, 0x68 } } },
    /* 색종이: 가장 큰 득점에만. 위쪽 반원으로 튀어 올라 떨어진다. 금색이 주되고 셋에 하나는 분홍 */
    [FXQ_CONFETTI] = { { 0, 0, 0, 10 }, { 0, 0, 0, 8 }, 2.0f, 3.4f, 0.85f, 0.45f, 200.0f, 340.0f, { 0, 2, 2, 2 },
                       { { 0xff, 0xff, 0xff }, { 0xff, 0xcc, 0x2a }, { 0xff, 0x8f, 0xc8 }, { 0x9a, 0x7a, 0x30 } } },
};

typedef struct {
    float x, y, vx, vy;          /* 첫 틱의 자리와 속도(칸 기준) */
    int born;
    uint8_t life, preset, tier, pane, idx, core;
} part_t;
static part_t P[FXQ_POOL];

static struct { int on, pane, x, y, w, tick; } W;  /* 떠 있는 의성어 하나 */

void fxq_reset(void)
{
    memset(P, 0, sizeof P);
    memset(&W, 0, sizeof W);
}

static int core_of(int preset, int tier) { return preset == FXQ_SPARK && tier >= 2; }

int fxq_count(int preset, int tier)
{
    if (preset < 0 || preset >= FXQ_PRESETS || tier < 1 || tier > 3) return 0;
    return PRE[preset].n[tier] + core_of(preset, tier);
}

int fxq_life(int preset, int tier)
{
    if (preset < 0 || preset >= FXQ_PRESETS || tier < 1 || tier > 3) return 0;
    return PRE[preset].life[tier];
}

static uint32_t rnd(uint32_t *s)
{
    uint32_t x = *s ? *s : 0x6d2b79f5u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    *s = x;
    return x;
}
static float rndf(uint32_t *s) { return (float)(rnd(s) >> 8) / 16777216.0f; }

static int alive(const part_t *q, int tick) { return q->life > 0 && tick >= q->born && tick - q->born < q->life; }

static part_t *slot_for(int tick)
{
    int oldest = 0;
    for (int i = 0; i < FXQ_POOL; i++) {
        if (!alive(&P[i], tick)) return &P[i];
        if (P[i].born < P[oldest].born) oldest = i;
    }
    return &P[oldest];
}

int fxq_emit(int preset, int tier, int pane, float x, float y, int tick, uint32_t seed)
{
    int n = fxq_count(preset, tier);
    if (n <= 0) return 0;
    const preset_t *pr = &PRE[preset];
    uint32_t s = seed * 2654435761u + (uint32_t)preset * 97u + (uint32_t)tier;
    int m = pr->n[tier];
    for (int i = 0; i < n; i++) {
        part_t *q = slot_for(tick);
        *q = (part_t){ .x = x, .y = y, .born = tick, .life = (uint8_t)pr->life[tier], .preset = (uint8_t)preset, .tier = (uint8_t)tier,
                       .pane = (uint8_t)pane, .idx = (uint8_t)i };
        if (i == m) { q->core = 1; q->life = 1; continue; }   /* 가운데 흰 덩어리(첫 틱만) */
        float ang, sp = pr->sp0 + (pr->sp1 - pr->sp0) * rndf(&s);
        if (preset == FXQ_DUST) ang = (i % 2 ? 0.0f : 180.0f) + (rndf(&s) - 0.5f) * 24.0f;
        else {
            float step = (pr->a1 - pr->a0) / (float)m;
            ang = pr->a0 + step * ((float)i + 0.5f) + (rndf(&s) - 0.5f) * (step < 60.0f ? step * 0.6f : 20.0f);
        }
        if (preset == FXQ_SPARK && tier == 3) sp *= 1.3f;
        float r = ang * 3.14159265f / 180.0f;
        q->vx = cosf(r) * sp;
        q->vy = sinf(r) * sp;
        if (preset == FXQ_DUST) q->vy = -0.3f;
        float lead = preset == FXQ_SPARK ? 1.2f : 0.8f;  /* 첫 틱에 이미 퍼져 있다(불꽃은 대상 밖까지) */
        q->x = x + q->vx * lead;
        q->y = y + q->vy * lead;
    }
    return n;
}

int fxq_alive(int tick)
{
    int n = 0;
    for (int i = 0; i < FXQ_POOL; i++) n += alive(&P[i], tick);
    return n;
}

int fxq_pane(int i) { return i >= 0 && i < FXQ_POOL && P[i].life > 0 ? P[i].pane : -1; }

static rgb_t mix(rgb_t a, rgb_t b, float k) { return hd_mix(a, b, k); }

int fxq_look(int i, int tick, int *x, int *y, int *w, int *h, rgb_t *c)
{
    if (i < 0 || i >= FXQ_POOL || !alive(&P[i], tick)) return 0;
    const part_t *q = &P[i];
    const preset_t *pr = &PRE[q->preset];
    int age = tick - q->born;
    if (q->core) {                                       /* 가운데 흰 덩어리 */
        int s = q->tier >= 3 ? 5 : 3;
        *x = (int)lroundf(q->x) - s / 2; *y = (int)lroundf(q->y) - s / 2; *w = *h = s; *c = WHITE;
        return 1;
    }
    float px = q->x, py = q->y, vx = q->vx, vy = q->vy;
    for (int k = 0; k < age; k++) {
        px += vx; py += vy;
        vx *= pr->drag;
        vy = vy * pr->drag + pr->grav;
    }
    int s0 = pr->size0[q->tier], s;
    switch (q->preset) {
    case FXQ_SPARK: s = s0 - age; break;
    case FXQ_POP: s = age < 2 ? s0 : 1; break;
    case FXQ_DUST: s = age == 1 ? s0 + 1 : (age == 0 ? s0 : (age < q->life - 1 ? 2 : 1)); break;
    default: s = 1; break;
    }
    if (s < 1) s = 1;
    if (q->preset == FXQ_CONFETTI) { *w = (age + q->idx) % 2 ? 1 : 2; *h = 3 - *w; }   /* 가로세로를 바꿔 도는 것처럼 */
    else *w = *h = s;
    if (age == 0) *c = pr->ramp[0];
    else if (q->preset == FXQ_CONFETTI) {
        *c = q->idx % 3 == 2 ? pr->ramp[2] : pr->ramp[1];
        if (age >= q->life - 2) *c = mix(*c, pr->ramp[3], 0.5f);
    } else {
        int k = 1 + (age - 1) * 3 / q->life;
        *c = pr->ramp[k > 3 ? 3 : k];
    }
    *x = (int)lroundf(px) - *w / 2;
    *y = (int)lroundf(py) - *h / 2;
    return 1;
}

/* 칸 안으로 자른 네모 */
static void clip_rect(px_t *p, int ox, int oy, int x, int y, int w, int h, rgb_t c)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > PANE_W) w = PANE_W - x;
    if (y + h > PANE_H) h = PANE_H - y;
    if (w > 0 && h > 0) px_rect(p, ox + x, oy + y, w, h, c);
}

void fxq_draw(px_t *p, int pane, int ox, int oy, int tick)
{
    for (int i = 0; i < FXQ_POOL; i++) {
        int x, y, w, h;
        rgb_t c;
        if (P[i].pane != pane || !fxq_look(i, tick, &x, &y, &w, &h, &c)) continue;
        if (P[i].core) {                                 /* 가운데: 십자 하나(한 점에서 사방으로 뻗는 줄무늬는 쓰지 않는다) */
            clip_rect(p, ox, oy, x, y + h / 2, w, 1, c);
            clip_rect(p, ox, oy, x + w / 2, y, 1, h, c);
            clip_rect(p, ox, oy, x + w / 2 - 1, y + h / 2 - 1, 3, 3, c);
            continue;
        }
        int px, py, pw, ph;
        rgb_t pc;
        if (P[i].preset == FXQ_SPARK && tick > P[i].born && fxq_look(i, tick - 1, &px, &py, &pw, &ph, &pc))
            clip_rect(p, ox, oy, px + pw / 2, py + ph / 2, 1, 1, mix(c, INK, 0.45f));   /* 지나온 자리에 어두운 꼬리 한 칸 */
        clip_rect(p, ox, oy, x, y, w, h, c);
    }
}

/* ---- 의성어 ---- */
static const char *const WTXT[FXQ_WORDS] = { "탁!", "쾅!", "꿀꺽!", "웩!" };
const char *fxq_word_text(int w) { return w >= 0 && w < FXQ_WORDS ? WTXT[w] : ""; }

int fxq_word_ok(int pane_is_fly, const char *fly_say) { return !(pane_is_fly && fly_say && fly_say[0]); }

void fxq_word(int pane, int x, int y, int w, int tick)
{
    if (w < 0 || w >= FXQ_WORDS) return;
    W.on = 1; W.pane = pane; W.x = x; W.y = y; W.w = w; W.tick = tick;
}

int fxq_word_live(int tick) { return W.on && tick >= W.tick && tick - W.tick < FXQ_WORD_LIFE ? W.w : -1; }

/* 높이: 글자(쾅!만 두 배)와 윤곽선, 그림자 한 칸, 마지막 두 틱에 떠오르는 칸(fxq_word_draw) */
int fxq_word_h(int w) { return (w == FXQ_W_KWANG ? 2 : 1) * pf_cap() + 2 + 1 + (FXQ_WORD_LIFE - 3); }

static int rows_hit(int y, int th, const fxq_rows_t *ban, int n, int *lo, int *hi)
{
    int hit = 0;
    *lo = PANE_H;
    *hi = -1;
    for (int i = 0; i < n; i++)
        if (y - th + 1 <= ban[i].y1 + 1 && ban[i].y0 <= y + 1) {      /* 한 줄 안으로 붙어도 겹친 것으로 본다 */
            hit = 1;
            if (ban[i].y0 < *lo) *lo = ban[i].y0;
            if (ban[i].y1 > *hi) *hi = ban[i].y1;
        }
    return hit;
}

int fxq_word_fit(int y, int th, const fxq_rows_t *ban, int n)
{
    int lo, hi, d = y;
    for (int k = 0; k < 4 && rows_hit(d, th, ban, n, &lo, &hi); k++) d = hi + 2 + th - 1;   /* 아래로 */
    if (d <= PANE_H - 2 && !rows_hit(d, th, ban, n, &lo, &hi)) return d;
    int u = y;
    for (int k = 0; k < 4 && rows_hit(u, th, ban, n, &lo, &hi); k++) u = lo - 2;           /* 위로 */
    if (u - th + 1 >= 1 && !rows_hit(u, th, ban, n, &lo, &hi)) return u;
    return y;
}

void fxq_word_draw(px_t *p, int pane, int ox, int oy, int tick)
{
    int w = fxq_word_live(tick);
    if (w < 0 || W.pane != pane) return;
    static const rgb_t top[FXQ_WORDS] = { { 0xff, 0xf2, 0xa8 }, { 0xff, 0xd8, 0x4a }, { 0xff, 0xd0, 0xec }, { 0xd8, 0xf0, 0xa0 } },
                       bot[FXQ_WORDS] = { { 0xff, 0xb0, 0x2a }, { 0xff, 0x6a, 0x2a }, { 0xff, 0x8f, 0xc8 }, { 0x9a, 0xc8, 0x50 } };
    int age = tick - W.tick, x2 = w == FXQ_W_KWANG;          /* 쾅!만 두 배. 나머지는 터진 틱에 흰 글자로만 */
    pf_ink_t k = { top[w], bot[w], INK, INK, 1, 1 };
    if (age == 0) k.fill = k.fill2 = WHITE;              /* 순수한 흰색은 터진 틱에만 */
    if (age >= FXQ_WORD_LIFE - 1) { k.fill = mix(k.fill, INK, 0.35f); k.fill2 = mix(k.fill2, INK, 0.35f); }
    const char *s = WTXT[w];
    int tw = x2 ? px_text_x2(NULL, 0, 0, s, &k) : px_text(NULL, 0, 0, s, &k);
    if (x2 && tw > PANE_W - 4) { x2 = 0; tw = px_text(NULL, 0, 0, s, &k); }
    int th = (x2 ? 2 : 1) * pf_cap() + 2;
    int rise = age >= 3 ? age - 2 : 0;                   /* 마지막 두 틱은 위로 한 칸씩 */
    int x = W.x - tw, y = W.y - th - rise;               /* (W.x, W.y)는 글자의 오른쪽 아래 */
    if (x < 1) x = 1;
    if (x + tw > PANE_W - 1) x = PANE_W - 1 - tw;
    if (y < 1) y = 1;
    if (y + th > PANE_H - 1) y = PANE_H - 1 - th;
    if (x2) px_text_x2(p, ox + x + tw / 2, oy + y, s, &k);
    else px_text(p, ox + x, oy + y, s, &k);
}

/* ---- 자국 ---- */
#define DPIX 24
typedef struct {
    int on, born, n;
    uint8_t x[DPIX], y[DPIX];
    color_t sub[DPIX];           /* 찍을 때 그 칸의 색(바탕) */
    rgb_t col[DPIX];
} decal_t;
static decal_t D[2][FXQ_DECALS];
static color_t prev[2][PANE_W * PANE_H];
static uint8_t still[2][PANE_W * PANE_H];        /* 칸마다 바뀌지 않고 지난 틱(255까지) */
static int st_have[2], st_tick[2];

/* 금: 가는 선이 꺾이며 갈라진 모양(9x3) */
static const char *const CRACK[3] = { "...#.....", "#.#.##.#.", ".#....#.#" };

void fxq_decal_reset(void)
{
    memset(D, 0, sizeof D);
    st_have[0] = st_have[1] = 0;
}

void fxq_still_step(int slot, const canvas_t *c, int tick)
{
    if (slot < 0 || slot > 1 || !c || c->w != PANE_W || c->h != PANE_H) return;
    if (st_have[slot] && tick == st_tick[slot]) return;
    if (!st_have[slot] || tick < st_tick[slot]) {
        memcpy(prev[slot], c->px, sizeof prev[slot]);
        memset(still[slot], 0, sizeof still[slot]);
        st_have[slot] = 1;
        st_tick[slot] = tick;
        return;
    }
    int gap = tick - st_tick[slot];
    for (int i = 0; i < PANE_W * PANE_H; i++) {
        if (c->px[i] == prev[slot][i]) { int v = still[slot][i] + gap; still[slot][i] = (uint8_t)(v > 255 ? 255 : v); }
        else still[slot][i] = 0;
        prev[slot][i] = c->px[i];
    }
    st_tick[slot] = tick;
}

static rgb_t mark_color(color_t sub)
{
    rgb_t c = hd_color(sub);
    float l = 0.2126f * (float)c.r + 0.7152f * (float)c.g + 0.0722f * (float)c.b;
    return l < 60.0f ? mix(c, WHITE, 0.28f) : mix(c, (rgb_t){ 0, 0, 0 }, 0.42f);   /* 바탕보다 한 단계 어둡게(어두운 바닥은 밝게) */
}

int fxq_decal_add(int slot, const canvas_t *c, int cx, int foot, int tick)
{
    if (slot < 0 || slot > 1 || !c || c->w != PANE_W || c->h != PANE_H || !st_have[slot]) return 0;
    int cnt[256] = { 0 }, bg = 0;
    for (int i = 0; i < PANE_W * PANE_H; i++) cnt[c->px[i]]++;
    for (int k = 1; k < 256; k++) if (cnt[k] > cnt[bg]) bg = k;
    for (int y = foot + 1; y <= foot + 6; y++) {
        int rows = PANE_H - y < 3 ? PANE_H - y : 3;      /* 칸 맨 밑의 얇은 바닥은 두 줄만 */
        if (y < 0 || rows < 2) continue;
        int good = 0, tot = 0;
        for (int j = 0; j < rows; j++)
            for (int i = 0; i < 9; i++) {
                int x = cx - 4 + i, k = (y + j) * PANE_W + x;
                tot++;
                if (x >= 0 && x < PANE_W && c->px[k] != bg && c->px[k] != C_NONE && still[slot][k] >= FXQ_STILL) good++;
            }
        if (good * 10 < tot * 8) continue;               /* 가만히 있는 바닥이 아니다 */
        decal_t *d = &D[slot][0];
        for (int q = 0; q < FXQ_DECALS; q++) {
            if (!D[slot][q].on) { d = &D[slot][q]; break; }
            if (D[slot][q].born < d->born) d = &D[slot][q];
        }
        memset(d, 0, sizeof *d);
        d->on = 1;
        d->born = tick;
        for (int j = 0; j < rows; j++)
            for (int i = 0; i < 9 && d->n < DPIX; i++) {
                int x = cx - 4 + i, k = (y + j) * PANE_W + x;
                if (CRACK[j][i] != '#' || x < 0 || x >= PANE_W || c->px[k] == bg) continue;
                d->x[d->n] = (uint8_t)x;
                d->y[d->n] = (uint8_t)(y + j);
                d->sub[d->n] = c->px[k];
                d->col[d->n] = mark_color(c->px[k]);
                d->n++;
            }
        return 1;
    }
    return 0;
}

int fxq_decal_count(int slot)
{
    int n = 0;
    for (int q = 0; slot >= 0 && slot <= 1 && q < FXQ_DECALS; q++) n += D[slot][q].on;
    return n;
}

int fxq_decal_at(int slot, const canvas_t *shown, int x, int y, rgb_t *c)
{
    if (slot < 0 || slot > 1 || !shown || shown->w != PANE_W || shown->h != PANE_H) return 0;
    for (int q = 0; q < FXQ_DECALS; q++)
        for (int i = 0; D[slot][q].on && i < D[slot][q].n; i++)
            if (D[slot][q].x[i] == x && D[slot][q].y[i] == y && shown->px[y * PANE_W + x] == D[slot][q].sub[i]) {
                *c = D[slot][q].col[i];
                return 1;
            }
    return 0;
}

void fxq_decal_draw(px_t *p, int slot, int ox, int oy, const canvas_t *shown)
{
    if (slot < 0 || slot > 1 || !shown || shown->w != PANE_W || shown->h != PANE_H) return;
    for (int q = 0; q < FXQ_DECALS; q++)
        for (int i = 0; D[slot][q].on && i < D[slot][q].n; i++) {
            int x = D[slot][q].x[i], y = D[slot][q].y[i];
            if (shown->px[y * PANE_W + x] == D[slot][q].sub[i]) px_dot(p, ox + x, oy + y, D[slot][q].col[i]);
        }
}
