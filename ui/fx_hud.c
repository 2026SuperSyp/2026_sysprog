/* 미니게임 진행 화면의 보상 연출: 득점의 "+N", 콤보 마디, 역전, 마지막 10초. 설명은 ui/fx_hud.h에 있다.
 *
 * 때(틱, 20틱이 1초)는 docs/guide.md의 "보상 연출"에 표로 적었다. 숫자의 근거: 득점 숫자는 8~12틱 동안 떠오르고 끝 몇 틱은
 * 깜빡이는 대신 어두워진다. 콤보 마디의 강조는 8~10틱, 판세 변화(역전, 마지막 10초)는 10~20틱. 큰 연출은 드물게 두고
 * 마디 사이의 보통 득점은 작게 둔다(매번 같은 크기의 효과는 금세 배경이 된다). 역전은 점수가 붙어 있을 때 거듭 뒤집히므로
 * 1.5~2초 다시 띄우지 않는다. 깜빡임은 한 상태를 4틱 이상 둔다(20틱 화면에서 1초에 2.5번).
 * 무늬는 동심 고리만 쓴다(한 점에서 사방으로 뻗는 햇살 무늬는 쓰지 않는다). */
#include "ui/fx_hud.h"
#include "ui/fx_big.h"
#include "ui/fx_pane.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* ---- 계산 ---- */
#define SCORE_CAP 1000000            /* 점수를 이 범위로 잘라서 견준다(core/combo.h의 COMBO_SCORE_CAP과 같다) */
#define POP_CAP   999                /* "+N"의 N의 한도 */

static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

void fxh_reset(fxh_state_t *s)
{
    memset(s, 0, sizeof *s);
    s->tick = s->stamp_tick = s->flip_tick = s->ten_tick = s->sky_tick = s->banner_tick = FXH_NEVER;
    for (int i = 0; i < FXH_SLOTS; i++) s->pop[i].tick = FXH_NEVER;
}

int fxh_mark(int prev, int cur)
{
    static const int M[5] = { 30, 20, 10, 5, 3 };
    for (int i = 0; i < 5; i++)
        if (prev < M[i] && cur >= M[i]) return M[i];
    return 0;
}

int fxh_pop_rise(int age)
{
    static const int R[FXH_POP_LIFE] = { 0, 2, 3, 3, 4, 4, 4, 4, 4, 4, 4, 4 };   /* 빨리 올라가서 머문다 */
    return R[clampi(age, 0, FXH_POP_LIFE - 1)];
}

int fxh_pop_on(int age) { return age >= 0 && age < FXH_POP_LIFE; }

int fxh_pop_shade(int age) { return age <= 0 ? 0 : (age >= FXH_POP_LIFE - 3 ? 2 : 1); }

int fxh_pop_at(const fxh_state_t *s, int slot, int *age)
{
    *age = 0;
    if (slot < 0 || slot >= FXH_SLOTS || s->pop[slot].amount <= 0) return 0;
    int a = s->tick - s->pop[slot].tick;
    if (!fxh_pop_on(a)) return 0;
    *age = a;
    return s->pop[slot].amount;
}

int fxh_stamp_life(int stamp, int val)
{
    switch (stamp) {
    case FXH_STAMP_MARK: return val >= 20 ? 16 : (val >= 10 ? 14 : (val >= 5 ? 12 : 10));
    case FXH_STAMP_TEN:  return FXH_NOTICE_LIFE;
    case FXH_STAMP_FLIP: return 16;
    default:             return 0;
    }
}

static int stamp_at(const fxh_state_t *s, int tick, int *age)
{
    *age = 0;
    if (s->stamp == FXH_STAMP_NONE) return FXH_STAMP_NONE;
    int a = tick - s->stamp_tick;
    if (a < 0 || a >= fxh_stamp_life(s->stamp, s->stamp_val)) return FXH_STAMP_NONE;
    *age = a;
    return s->stamp;
}

int fxh_stamp_now(const fxh_state_t *s, int *age) { return stamp_at(s, s->tick, age); }

int fxh_notice_now(const fxh_state_t *s, int *age)
{
    *age = 0;
    if (s->ten_tick <= FXH_NEVER) return FXH_STAMP_NONE;
    int a = s->tick - s->ten_tick;
    if (a < 0 || a >= FXH_NOTICE_LIFE) return FXH_STAMP_NONE;
    *age = a;
    return FXH_STAMP_TEN;
}

float fxh_notice_scale(int age) { return age <= 0 ? 1.25f : (age == 1 ? 1.12f : 1.0f); }

/* 큰 글자를 띄운다. 떠 있는 것보다 낮은 층이면 띄우지 않는다(같은 층이면 새것이 밀어낸다) */
static void stamp(fxh_state_t *s, int kind, int val, int tick)
{
    int age, cur = stamp_at(s, tick, &age);
    if (cur != FXH_STAMP_NONE && kind < cur) return;
    s->stamp = kind;
    s->stamp_tick = tick;
    s->stamp_val = val;
}

int fxh_ring(int val, int k, int age)
{
    int n = (val == 3 || val == 5) ? 1 : (val == 10 ? 2 : (val == 20 || val == 30 ? 3 : 0));
    int a = age - 2 * k;
    if (k < 0 || k >= n || a < 0 || a >= FXH_RING_LIFE) return 0;
    return 2 + 2 * a;
}

fxh_timer_t fxh_timer(int n_ticks, int ticks_left, int ten_age)
{
    fxh_timer_t L = { 0 };
    if (n_ticks <= FXH_TEN || ticks_left <= 0 || ticks_left > FXH_TEN) return L;
    L.last10 = 1;
    L.flash = ten_age >= 0 && ten_age < FXH_FLASH;
    L.pulse = ((FXH_TEN - ticks_left) / FXH_PULSE) % 2;
    L.beat = (ticks_left + 1) % 20 == 19;                /* 시간 판의 초 숫자((남은 틱 + 1) / 20)가 막 바뀌었다 */
    return L;
}

/* ---- 피버의 하늘과 가로지르는 큰 글자 ---- */
static int sky_of(const fxh_in_t *in)
{
    if (!in->fever) return FXH_SKY_PLAIN;
    return in->combo >= 30 ? FXH_SKY_NEON : (in->combo >= 20 ? FXH_SKY_NIGHT : (in->combo >= 10 ? FXH_SKY_SPEED : FXH_SKY_FEVER));
}

static void set_sky(fxh_state_t *s, int sky, int tick)
{
    if (sky == s->sky) return;
    s->sky_from = s->sky;
    s->sky = sky;
    s->sky_tick = tick;
}

int fxh_sky_now(const fxh_state_t *s, int *from, float *fill)
{
    int a = s->sky_tick > FXH_NEVER ? s->tick - s->sky_tick : 1 << 20;
    if (a < 0 || a >= 3 * FXH_SKY_STEP) { *from = s->sky; *fill = 1.0f; return s->sky; }
    *from = s->sky_from;
    *fill = (float)(a / FXH_SKY_STEP + 1) / 3.0f;      /* 걸음마다 아래에서 3분의 1씩 */
    return s->sky;
}

int fxh_banner_now(const fxh_state_t *s, int *age)
{
    *age = 0;
    if (s->banner == FXH_BANNER_NONE) return FXH_BANNER_NONE;
    int a = s->tick - s->banner_tick;
    if (a < 0 || a >= FXH_BANNER_LIFE) return FXH_BANNER_NONE;
    *age = a;
    return s->banner;
}

/* 0~7틱: 오른쪽 밖에서 빠르게 들어와 머무는 곳의 오른쪽에서 느려진다. 8~19틱: 머무는 곳을 천천히 지난다(읽는 때).
 * 20~27틱: 점점 빨라지며 왼쪽 밖으로 나간다. 머무는 곳은 [lo, hi)의 가운데이고, 글자 둘레에 남는 칸(28칸까지)만큼
 * 오른쪽에서 왼쪽으로 지난다(남는 칸이 없으면 가운데에 선다) */
#define BANNER_DRIFT 28.0f

float fxh_banner_cx_in(int age, int w, int lo, int hi)
{
    float mid = (float)(lo + hi) * 0.5f, room = (float)(hi - lo - w);
    room = room < 0.0f ? 0.0f : (room > BANNER_DRIFT ? BANNER_DRIFT : room);
    float in_x = (float)PX_GW + (float)w * 0.5f + 1.0f, a_x = mid + room * 0.5f, b_x = mid - room * 0.5f;
    float out_x = -(float)w * 0.5f - 1.0f;
    if (age <= 0) return in_x;
    if (age < 8) { float u = (float)age / 8.0f; return in_x + (a_x - in_x) * (1.0f - (1.0f - u) * (1.0f - u)); }
    if (age < 20) return a_x + (b_x - a_x) * (float)(age - 8) / 12.0f;
    float u = (float)(age - 20) / (float)(FXH_BANNER_LIFE - 21);
    if (u > 1.0f) u = 1.0f;
    return b_x + (out_x - b_x) * u * u;
}

float fxh_banner_cx(int age, int w) { return fxh_banner_cx_in(age, w, 0, PX_GW); }

const char *fxh_banner_text(const char *s, int left, int lo)
{
    if (!s || left >= lo - 2) return s;                      /* 두 칸까지는 반올림과 테두리(머무는 동안에도 생긴다) */
    while (*s >= '0' && *s <= '9') s++;
    return s;
}

int fxh_step(fxh_state_t *s, const fxh_in_t *in)
{
    int tick = in->n_ticks - 1 - in->ticks_left, n = clampi(in->n, 0, FXH_PANES);
    if (!s->have || in->round != s->round || in->n_ticks != s->n_ticks || in->phase2 != s->phase2 || n != s->n ||
        tick < s->tick) {
        fxh_reset(s);
        s->have = 1;
        s->round = in->round;
        s->n_ticks = in->n_ticks;
        s->phase2 = in->phase2;
        s->n = n;
        s->me = in->me;
        s->tick = tick;
        for (int q = 0; q < n; q++) s->score[q] = clampi(in->score[q], -SCORE_CAP, SCORE_CAP);
        s->score[FXH_FLY] = clampi(in->fly, -SCORE_CAP, SCORE_CAP);
        s->left = s->first_left = in->ticks_left;
        s->combo = in->combo;
        s->flip = in->flip;
        s->fever = in->fever;
        s->sky = s->sky_from = sky_of(in);              /* 기준: 바뀌는 걸음 없이 지금 하늘 */
        s->gold = in->gold;
        return FXH_EV_RESET;
    }
    if (tick == s->tick) return 0;

    int ev = 0;
    /* 득점: 자리마다 "+N". 뜬 지 얼마 안 됐으면 같은 숫자에 더한다 */
    for (int slot = 0; slot < FXH_SLOTS; slot++) {
        if (slot >= n && slot != FXH_FLY) continue;
        int cur = clampi(slot == FXH_FLY ? in->fly : in->score[slot], -SCORE_CAP, SCORE_CAP), d = cur - s->score[slot];
        s->score[slot] = cur;
        if (d <= 0 || in->quiet) continue;
        fxh_pop_t *pp = &s->pop[slot];
        if (pp->amount > 0 && tick - pp->tick < FXH_POP_MERGE) pp->amount = clampi(pp->amount + d, 1, POP_CAP);
        else { pp->amount = clampi(d, 1, POP_CAP); pp->tick = tick; }
        ev |= FXH_EV_GAIN;
    }
    /* 콤보 마디와 피버. 크게 보는 칸이 바뀌었으면 그 사람의 콤보와 피버로 기준만 옮긴다 */
    if (in->me == s->me) {
        int m = in->quiet ? 0 : fxh_mark(s->combo, in->combo), big = 0;
        if (!in->fever && s->fever) {                    /* 끊겼다: 바로 보통 하늘 */
            s->sky = s->sky_from = FXH_SKY_PLAIN;
            s->sky_tick = FXH_NEVER;
        } else if (in->fever && sky_of(in) != s->sky) {  /* 피버에 들어갔거나 단계가 바뀌었다: 다음 하늘이 아래에서 차오른다 */
            if (in->quiet) { s->sky = s->sky_from = sky_of(in); s->sky_tick = FXH_NEVER; }
            else set_sky(s, sky_of(in), tick);
        }
        if (in->fever && !s->fever && !in->quiet && ++s->fever_n == 1) big = FXH_BANNER_FEVER;   /* 라운드의 첫 피버만 */
        if (m == 20 && in->fever) big = FXH_BANNER_20;
        if (m == 30 && in->fever) big = FXH_BANNER_30;
        if (big) {                                       /* 큰 글자가 알림 자리의 작은 글자를 대신한다 */
            ev |= FXH_EV_BANNER;
            s->banner = big;
            s->banner_tick = tick;
            s->stamp = FXH_STAMP_NONE;
        } else if (m) {
            ev |= FXH_EV_MARK;
            stamp(s, FXH_STAMP_MARK, m, tick);
        }
    } else {
        s->sky = s->sky_from = sky_of(in);
        s->sky_tick = FXH_NEVER;
    }
    s->fever = in->fever;
    s->me = in->me;
    s->combo = in->combo;
    /* 골든 타임(core/late.h)이 시작한 틱: "골든 타임!"이 위 띠를 가로지른다(같은 틱의 피버 글자보다 먼저) */
    if (in->gold == 2 && s->gold != 2 && !in->quiet) {
        ev |= FXH_EV_BANNER;
        s->banner = FXH_BANNER_GOLD;
        s->banner_tick = tick;
        s->stamp = FXH_STAMP_NONE;
    }
    s->gold = in->gold;
    /* 역전: 앞지른 알림이 새로 뜬 틱. 따라잡힌 알림은 점수 차이 딱지가 보이게 콤보 마디 글자를 거둔다 */
    if (in->flip > 0 && s->flip <= 0 && !in->quiet && tick - s->flip_tick >= FXH_FLIP_GAP) {
        ev |= FXH_EV_FLIP;
        s->flip_tick = tick;
        stamp(s, FXH_STAMP_FLIP, 0, tick);
    }
    if (in->flip < 0 && s->flip >= 0 && s->stamp == FXH_STAMP_MARK) s->stamp = FXH_STAMP_NONE;
    s->flip = in->flip;
    /* 10초 진입: 10초보다 많이 남은 것을 본 뒤에 10초 이하가 된 틱 */
    if (!in->quiet && in->n_ticks > FXH_TEN && s->first_left > FXH_TEN && s->left > FXH_TEN && in->ticks_left <= FXH_TEN &&
        in->ticks_left > 0) {
        ev |= FXH_EV_TEN;
        s->ten_tick = tick;                              /* 알림 자리가 아니라 초파리 칸 위의 알림(fxh_notice_now) */
    }
    s->left = in->ticks_left;
    s->tick = tick;
    return ev;
}

/* ---- 그리기 ---- */
static const rgb_t INK = { 0x1c, 0x16, 0x30 }, PAPER = { 0xff, 0xff, 0xff }, ACC = { 0xff, 0xd8, 0x2a }, ACC2 = { 0xff, 0x7c, 0x1c },
                   PINK = { 0xff, 0x8f, 0xc8 }, FLY_HI = { 0xff, 0xa6, 0xb8 }, LEAF = { 0x7c, 0xf0, 0x8a }, SHADE = { 0x0e, 0x0a, 0x1a };

#define POP_SIZE   8.0f              /* 큰 명찰 위 "+N"의 글자 크기(격자 칸) */
#define POP_SIZE_S 5.5f              /* 오른쪽 열 작은 명찰 위 */

static fxh_state_t S;
static struct { int on, x0, x1, y, small; } A[FXH_SLOTS];      /* 이번 장에 알린 점수 자리 */
static rgb_t slot_col[FXH_SLOTS];

static int notice_for = FXH_NEVER, notice_y;   /* 판 전체 알림의 줄을 고른 10초 진입 틱과 고른 줄(초파리 칸 기준) */
static struct { int on, x0, y0, x1, y1; } NB;  /* 이 장에 그린 판 전체 알림의 네모 */

void fx_hud_reset(void)
{
    fxh_reset(&S);
    memset(A, 0, sizeof A);
    notice_for = FXH_NEVER;
    NB.on = 0;
}

void fx_hud_step(const art_play_t *v)
{
    const hud_t *h = v->hud;
    fxh_in_t in = { .round = h->round, .n_ticks = h->n_ticks, .ticks_left = h->ticks_left, .phase2 = v->phase2,
                    .n = clampi(v->n, 0, FXH_PANES), .me = v->me, .fly = h->fly_score,
                    .combo = h->juice.on ? h->juice.combo : 0, .flip = h->flip, .quiet = h->fast,
                    .fever = h->juice.on && h->juice.fever, .gold = h->gold };
    for (int q = 0; q < in.n; q++) {
        in.score[q] = q == v->me ? h->my_score : v->score[q];
        slot_col[q] = q == v->me ? ACC : hd_mix(ARCADE_SEAT[v->color[q] % 3], PAPER, 0.55f);
    }
    slot_col[FXH_FLY] = FLY_HI;
    fxh_step(&S, &in);
    memset(A, 0, sizeof A);
}

void fx_hud_anchor(int slot, int x0, int x1, int y, int small)
{
    if (slot < 0 || slot >= FXH_SLOTS) return;
    A[slot].on = 1;
    A[slot].x0 = x0;
    A[slot].x1 = x1;
    A[slot].y = y;
    A[slot].small = small;
}

int fx_hud_busy(void)
{
    int age;
    return S.have && (fxh_stamp_now(&S, &age) != FXH_STAMP_NONE || fxh_banner_now(&S, &age) != FXH_BANNER_NONE);
}

int fx_hud_sky(int *from, float *fill)
{
    if (!S.have) { *from = FXH_SKY_PLAIN; *fill = 1.0f; return FXH_SKY_PLAIN; }
    return fxh_sky_now(&S, from, fill);
}

int fx_hud_sky_age(void)
{
    if (!S.have) return 0;
    return S.sky_tick > FXH_NEVER ? S.tick - S.sky_tick : S.tick;
}

/* 골든 타임의 큰 글자: 매끈한 글자(위 띠 높이 안에 드는 크기)에 금빛, 어두운 윤곽선과 그림자. 꼬리 띠도 금빛 세 가지 */
#define GOLD_WORD "골든 타임!"
#define GOLD_SIZE 14.0f
static const rgb_t GOLD_FILL = { 0xff, 0xd0, 0x3a };

/* 지금 떠 있는 큰 글자의 글, 뜬 뒤 지난 틱, 너비. 없으면 NULL */
static const char *banner_word(int *age, int *w)
{
    int kind = S.have ? fxh_banner_now(&S, age) : FXH_BANNER_NONE;
    if (kind == FXH_BANNER_NONE) return NULL;
    if (kind == FXH_BANNER_GOLD) {
        *w = (int)ceilf(tx_w(GOLD_SIZE, GOLD_WORD)) + 2;
        return GOLD_WORD;
    }
    const char *s = kind == FXH_BANNER_30 ? "30콤보!" : (kind == FXH_BANNER_20 ? "20콤보!" : "FEVER!");
    *w = fxb_word_rainbow(NULL, 0, 0, s, 2, -1, 0);
    return s;
}

int fx_hud_banner_span(int lo, int hi, int *x0, int *x1)
{
    int age, w;
    if (!banner_word(&age, &w)) return 0;
    float cx = fxh_banner_cx_in(age, w, lo, hi);
    *x0 = (int)cx - w / 2;
    *x1 = (int)cx - w / 2 + w;
    return 1;
}

/* 가로지르는 큰 글자: 두 배 픽셀 글자의 글자마다 무지개 색(4틱에 한 칸씩 돈다), 뒤에 가로 띠 셋(빠를수록 길다) */
int fx_hud_banner(px_t *p, int lo, int hi)
{
    int age, w;
    const char *s = banner_word(&age, &w);
    if (!s) return PX_GW;
    float cx = fxh_banner_cx_in(age, w, lo, hi), speed = fxh_banner_cx_in(age > 0 ? age - 1 : 0, w, lo, hi) - cx;
    int len = (int)(speed * 2.5f);
    len = len < 8 ? 8 : (len > 60 ? 60 : len);
    static const rgb_t tail[3] = { { 0xff, 0x5a, 0xa2 }, { 0xff, 0xd8, 0x2a }, { 0x2e, 0xe0, 0xf0 } };
    static const rgb_t gold_tail[3] = { { 0xff, 0xf0, 0x9a }, { 0xff, 0xc8, 0x2a }, { 0xe0, 0x96, 0x10 } };
    int gold = fxh_banner_now(&S, &age) == FXH_BANNER_GOLD, x1 = (int)(cx + (float)w * 0.5f) + 3;
    for (int i = 0; i < 3; i++) {
        int y = 6 + i * 6, l = len - (i == 1 ? 0 : len / 3);
        px_rect(p, x1 + (i == 1 ? 0 : 4), y - 1, l, 3, INK);
        px_rect(p, x1 + (i == 1 ? 0 : 4), y, l, 1, (gold ? gold_tail : tail)[(i + age / FXB_CYCLE) % 3]);
    }
    if (gold) {                                          /* 골든 타임: 숫자가 없어 그대로 지나간다 */
        tx_ink_t k = { GOLD_FILL, INK, 1, 1, 1 };
        tx_c(p, cx, 2.0f, GOLD_SIZE, s, &k);
        return (int)cx - w / 2;
    }
    /* 나가면서 시간 판 뒤로 들어가기 시작하면 앞의 숫자를 통째로 뺀다("0콤보!"로 읽히지 않게). 남은 글자는 제자리와 제 색 */
    const char *t = fxh_banner_text(s, (int)cx - w / 2, lo);
    int cut = (int)(t - s), left = (int)cx - w / 2;
    if (cut > 0) {
        int tw = fxb_word_rainbow(NULL, 0, 0, t, 2, -1, 0);
        left = (int)cx - w / 2 + w - tw;
        fxb_word_rainbow(p, left + tw / 2, 0, t, 2, -1, age / FXB_CYCLE + cut);
    } else {
        fxb_word_rainbow(p, (int)cx, 0, s, 2, -1, age / FXB_CYCLE);   /* 그림자까지 두 칸의 틀 위에서 끝난다(칸 안은 가리지 않는다) */
    }
    return left;
}

fxh_timer_t fx_hud_timer(void)
{
    if (!S.have) return (fxh_timer_t){ 0 };
    int ten_age = S.ten_tick > FXH_NEVER ? S.tick - S.ten_tick : -1;
    return fxh_timer(S.n_ticks, S.left, ten_age);
}

void fx_hud_fuse_mark(px_t *p, int x, int y, int w)
{
    if (!S.have || S.n_ticks <= FXH_TEN || S.left <= FXH_TEN) return;
    int nx = x + (int)((float)w * (float)FXH_TEN / (float)S.n_ticks + 0.5f);   /* px_fuse가 남은 줄을 재는 것과 같은 반올림 */
    /* 도화선 위의 작은 표: 아래를 가리키는 세모(윤곽선), 그리고 도화선을 가로지르는 눈금 */
    px_rect(p, nx - 2, y - 4, 5, 1, INK);
    px_rect(p, nx - 2, y - 3, 1, 1, INK); px_rect(p, nx - 1, y - 3, 3, 1, ACC2); px_rect(p, nx + 2, y - 3, 1, 1, INK);
    px_rect(p, nx - 1, y - 2, 1, 1, INK); px_rect(p, nx, y - 2, 1, 1, ACC2); px_rect(p, nx + 1, y - 2, 1, 1, INK);
    px_rect(p, nx, y - 1, 1, 4, INK);
}

/* "+N" 하나 */
static void pop(px_t *p, int slot, int amount, int age)
{
    char buf[16];
    snprintf(buf, sizeof buf, "+%d", amount);
    int small = A[slot].small, sh = fxh_pop_shade(age);
    float size = small ? POP_SIZE_S : POP_SIZE, rise = (float)fxh_pop_rise(age) * (small ? 0.75f : 1.0f);
    rgb_t fill = sh == 0 ? PAPER : (sh == 2 ? hd_mix(slot_col[slot], INK, 0.45f) : slot_col[slot]);
    tx_ink_t k = { fill, INK, 1, 1, 1 };
    if (small) {                                         /* 작은 명찰: 점수 숫자 위로 */
        float cx = (float)(A[slot].x0 + A[slot].x1 + 1) * 0.5f;
        tx_c(p, cx, (float)A[slot].y - 2.0f - rise, size, buf, &k);
    } else {                                             /* 큰 명찰: 점수 숫자 왼쪽에서 명찰의 윗변까지 떠오른다 */
        tx_r(p, (float)A[slot].x0 - 1.5f, (float)A[slot].y + 3.0f - rise, size, buf, &k);
    }
}

/* 타원 고리(굵기 한 칸). 위 띠 안(y는 top..bot)만 칠한다 */
static void ring(px_t *p, float cx, float cy, float rx, float ry, rgb_t c, int x0, int x1, int top, int bot)
{
    for (int y = (int)floorf(cy - ry - 1.0f); y <= (int)ceilf(cy + ry + 1.0f); y++)
        for (int x = (int)floorf(cx - rx - 1.0f); x <= (int)ceilf(cx + rx + 1.0f); x++) {
            if (x < x0 || x > x1 || y < top || y > bot) continue;
            float dx = (float)x + 0.5f - cx, dy = (float)y + 0.5f - cy;
            float f = dx * dx / (rx * rx) + dy * dy / (ry * ry) - 1.0f;
            float g = 2.0f * sqrtf(dx * dx / (rx * rx * rx * rx) + dy * dy / (ry * ry * ry * ry));
            if (g > 0.0f && fabsf(f / g) < 0.55f) px_dot(p, x, y, c);
        }
}

static void stamp_draw(px_t *p, int x, int y, int w)
{
    int age, kind = fxh_stamp_now(&S, &age), val = S.stamp_val;
    if (kind == FXH_STAMP_NONE) return;
    if (fxh_banner_now(&S, &val) != FXH_BANNER_NONE) return;     /* 큰 글자가 위 띠를 가로지르는 동안은 쉰다 */
    val = S.stamp_val;
    char buf[32];
    rgb_t top = PAPER, bot = ACC, rc = ACC;
    if (kind == FXH_STAMP_MARK) {
        snprintf(buf, sizeof buf, "%d콤보!", val);
        if (val >= 10) { bot = PINK; rc = PINK; }
        else if (val >= 5) { top = ACC; bot = ACC2; rc = ACC2; }
    } else {
        snprintf(buf, sizeof buf, "역전!");
        bot = LEAF;
    }
    int life = fxh_stamp_life(kind, val);
    if (age == 0) top = bot = PAPER;                         /* 막 떴을 때: 흰 글자로 한 번 */
    else if (age >= life - 3) { top = hd_mix(top, INK, 0.35f); bot = hd_mix(bot, INK, 0.35f); }
    pf_ink_t k = { top, bot, INK, SHADE, 1, 2 };
    int tw = px_text(NULL, 0, 0, buf, &k), x0 = x + (w - tw) / 2, y0 = y + 4 - (age == 0);
    if (kind == FXH_STAMP_MARK) {                            /* 고리: 글자 둘레에서 바깥으로 퍼진다(글자 뒤에) */
        static const rgb_t more[3] = { { 0 }, { 0xff, 0xff, 0xff }, { 0xff, 0xd8, 0x2a } };
        for (int r = 2; r >= 0; r--) {
            int g = fxh_ring(val, r, age);
            if (!g) continue;
            rgb_t c = r == 0 ? rc : more[r];
            if (age - 2 * r >= FXH_RING_LIFE - 2) c = hd_mix(c, INK, 0.4f);
            ring(p, (float)x0 + (float)tw * 0.5f, (float)y0 + 6.5f, (float)tw * 0.5f + (float)g, 7.0f + (float)g * 0.5f, c,
                 x - 1, x + w, y - 3, y + 19);
        }
    }
    px_text(p, x0, y0, buf, &k);
}

/* ---- 판 전체의 알림: 초파리 칸 위의 "마지막 10초!" ----
 * 큰 픽셀 글자(위는 흰색, 아래는 주황)에 어두운 윤곽선과 두 칸 그림자, 판 없이. 첫 틱은 흰 글자로 1.25배, 다음 틱 1.12배,
 * 그 뒤 제 크기로 머물고 끝 네 틱은 어두워진다. 줄은 뜰 때 한 번 고르고 사라질 때까지 둔다 */
#define NOTICE_H 18                  /* 글이 쓰는 줄 수(커진 첫 틱의 윤곽선과 그림자까지) */

void fx_hud_notice(px_t *p, int fx, int py)
{
    int age;
    NB.on = 0;
    if (!S.have || fxh_notice_now(&S, &age) == FXH_STAMP_NONE) return;
    if (notice_for != S.ten_tick) { notice_y = fx_pane_notice_pick(NOTICE_H); notice_for = S.ten_tick; }
    rgb_t top = PAPER, bot = ACC2;
    if (age == 0) bot = PAPER;
    else if (age >= FXH_NOTICE_LIFE - 4) { top = hd_mix(top, INK, 0.35f); bot = hd_mix(bot, INK, 0.35f); }
    pf_ink_t k = { top, bot, INK, SHADE, 1, 2 };
    float sc = fxh_notice_scale(age);
    int th = (int)lroundf((float)pf_cap() * sc), rows = th + 2 + k.sdy;      /* 윤곽선 위아래와 그림자까지 */
    int cx = fx + PANE_W / 2, y = py + notice_y + (NOTICE_H - rows) / 2 + 1;  /* 줄 안에서 가운데: 커졌다 줄어도 제자리 */
    int w = px_text_scaled(p, cx, y, "마지막 10초!", sc, &k);
    NB.on = 1;
    NB.x0 = cx - w / 2;
    NB.x1 = NB.x0 + w - 1;
    NB.y0 = y - 1;
    NB.y1 = y + th + k.sdy;
    fx_pane_notice_rows(notice_y, notice_y + NOTICE_H - 1);   /* 그동안 초파리 도장은 이 줄을 피한다 */
}

int fx_hud_notice_box(int *x0, int *y0, int *x1, int *y1)
{
    if (!NB.on) return 0;
    *x0 = NB.x0; *y0 = NB.y0; *x1 = NB.x1; *y1 = NB.y1;
    return 1;
}

void fx_hud_draw(px_t *p, int x, int y, int w)
{
    if (!S.have) return;
    for (int slot = 0; slot < FXH_SLOTS; slot++) {
        int age, amount = A[slot].on ? fxh_pop_at(&S, slot, &age) : 0;
        if (amount > 0) pop(p, slot, amount, age);
    }
    stamp_draw(p, x, y, w);
    memset(A, 0, sizeof A);
}
