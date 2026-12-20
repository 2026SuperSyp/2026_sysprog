/* 게임의 가장 큰 순간에 화면 전체를 쓰는 연출. 무엇이 언제 보이는지는 ui/fx_big.h에 있다.
 *
 * 근거(조사 노트 "아케이드 닌텐도 게임 재미 설계"): 가장 큰 단계(T4, 라운드 승부와 보스 격파)는 배경색을 한 번 바꾸고 큰
 * 글자와 색종이, 2~3발의 불꽃을 쓰며 화면 전체의 흰 장은 한 번만 쓴다(vfx_effect_design 2, 4). 햇살 무늬 대신 동심 고리,
 * 떨어지는 색종이와 별, 위에서 내려오는 띠와 큰 글자, 승자 둘레의 조명을 쓴다(같은 곳 4). 불꽃은 올라간 자리에서 고리 모양
 * 점 8~12개로 터진다. 결과는 바로 보이지 않고 뜸 뒤에 공개하며 1위 앞에서만 길게 멈춘다(staging_presentation 4). 반응은 보상보다
 * 보상을 알리는 단서로 옮겨 가므로 공개 직전의 뜸이 공개만큼 중요하다(reward_loops_dopamine 3). 깜빡임은 1초에 세 번
 * 이하(한 상태 4틱 이상)로 둔다(effects_game_feel 4).
 * 그리는 것은 모두 픽셀 격자(ui/arcade.h)에 한다. 무작위로 고르는 것이 없다: 같은 때에는 같은 그림이다. */
#include "ui/fx_big.h"
#include "ui/fx_end.h"
#include "ui/snd_cue.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const rgb_t INK = { 0x1c, 0x16, 0x30 }, PAPER = { 0xff, 0xff, 0xff }, ACC = { 0xff, 0xd8, 0x2a }, ACC2 = { 0xff, 0x7c, 0x1c },
                   SHADE = { 0x0e, 0x0a, 0x1a }, GOLD = { 0xff, 0xc4, 0x30 }, GOLD_HI = { 0xff, 0xf2, 0xb0 }, GOLD_LO = { 0xff, 0x9a, 0x2c },
                   WARM = { 0xff, 0xf4, 0xd0 }, RED = { 0xf0, 0x2c, 0x44 }, BLUE = { 0x16, 0x8c, 0xe8 },
                   BG_TOP = { 0xff, 0xdc, 0x64 }, BG_MID = { 0xff, 0xb4, 0x34 }, BG_BOT = { 0xff, 0x86, 0x2a };
static const rgb_t RB[7] = { { 0xf0, 0x2c, 0x44 }, { 0xff, 0x7c, 0x1c }, { 0xff, 0xd8, 0x2a }, { 0x3e, 0xc0, 0x34 },
                             { 0x2e, 0xe0, 0xf0 }, { 0x16, 0x8c, 0xe8 }, { 0x9a, 0x5a, 0xe8 } };

static rgb_t lighten(rgb_t c, float k) { return hd_mix(c, PAPER, k); }
static rgb_t darken(rgb_t c, float k) { return hd_mix(c, (rgb_t){ 0, 0, 0 }, k); }
static int K(double s) { return (int)lround(s * 20.0); }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

static uint32_t hsh(uint32_t a, uint32_t b)
{
    uint32_t h = a * 0x9e3779b1u ^ (b + 0x7f4a7c15u) * 0x85ebca6bu;
    h ^= h >> 15; h *= 0x2c1b3c6du; h ^= h >> 12; h *= 0x297a2d39u; h ^= h >> 15;
    return h;
}

/* ---- 때 ---- */
int fxb_letter_age(int k, int i)
{
    int at = 1 + i * FXB_LETTER_GAP;
    return i >= 0 && k >= at ? k - at : -1;
}

int fxb_letters_shown(int k, int n)
{
    int c = 0;
    for (int i = 0; i < n; i++) c += fxb_letter_age(k, i) >= 0;
    return c;
}

int fxb_letter_scale(int age, int base) { return age == 0 ? base + 1 : base; }

int fxb_cycle(int k, int stop)
{
    if (k < 0) return 0;
    if (k > stop) k = stop;
    return k / FXB_CYCLE;
}

float fxb_pillar(int i, int k)
{
    int a = k - (1 + i);
    if (a < 0) return 0.0f;
    return a >= 2 ? 1.0f : (float)(a + 1) / 3.0f;
}

int fxb_win_on(const round_result_t *r)
{
    if (!r || r->me < 0 || r->me >= r->n || r->me >= 8) return 0;
    return r->passed[r->me] && !fx_end_draw(r);
}

int fxb_dim_level(double te)
{
    int k = fx_end_tick(te);
    if (k < K(FXB_DIM1) || k >= K(FX_END_REVEAL)) return 0;
    return k < K(FXB_DIM2) ? 1 : 2;
}

int fxb_win_k(double te)
{
    int k = fx_end_tick(te) - K(FX_END_REVEAL);
    return k >= 0 ? k : -1;
}

int fxb_win_flash(double te) { return fxb_win_k(te) == 0; }

int fxb_win_motion(double te)
{
    int k = fxb_win_k(te), stop = K(FXB_WIN_STOP) - K(FX_END_REVEAL);
    return k < 0 ? -1 : (k < stop ? k : stop);
}

int fxb_champ_tick(double t)
{
    if (t < 0.0) return -1;
    int c = (int)floor(t * 20.0 + 1e-6);
    return c < FXB_CHAMP_TICKS ? c : -1;
}

int fxb_champ_flash(int c) { return c == FXB_CHAMP_HIT; }

float fxb_champ_sweep(int side, int c)
{
    return side ? fxb_slide(c, 0, FXB_CHAMP_RISE, 268.0f, 20.0f) : fxb_slide(c, 0, FXB_CHAMP_RISE, 20.0f, 268.0f);
}

/* 단상: 북을 치는 동안 모두 STEP_BASE 줄에 있다가 FXB_CHAMP_RISE틱부터 한 틱에 STEP_V칸씩 함께 오르고, 제 높이에 닿은
 * 틱(멈춘 틱)에 2칸 더 튕겼다가 다음 틱 1칸, 그다음 틱부터 제자리 */
#define STEP_BASE 142
#define STEP_V    2
static int step_top(int place) { return place == 1 ? 120 : (place == 2 ? 128 : 134); }

int fxb_champ_stop(int place)
{
    place = clampi(place, 1, 3);
    return FXB_CHAMP_RISE + (STEP_BASE - step_top(place) + STEP_V - 1) / STEP_V;
}

int fxb_champ_step_top(int place, int c)
{
    place = clampi(place, 1, 3);
    int s = fxb_champ_stop(place), fin = step_top(place);
    if (c <= FXB_CHAMP_RISE) return STEP_BASE;
    if (c < s) return STEP_BASE - STEP_V * (c - FXB_CHAMP_RISE);
    return c == s ? fin - 2 : (c == s + 1 ? fin - 1 : fin);
}

/* 북: 처음에는 3틱마다, 단상이 오르기 시작하면 2틱마다, 오른 지 6틱부터 한 틱마다 치고, 1등이 멈추는 틱에 둘이 함께 친다 */
static int drum_on(int c)
{
    int s1 = fxb_champ_stop(1);
    if (c < 0 || c > s1) return 0;
    if (c < FXB_CHAMP_RISE) return c % 3 == 0;
    if (c < FXB_CHAMP_RISE + 6) return (c - FXB_CHAMP_RISE) % 2 == 0;
    return 1;
}

int fxb_drum_count(int c)
{
    int n = 0;
    for (int i = 0; i <= c; i++) n += drum_on(i);
    return n;
}

int fxb_drum_hit(int c)
{
    if (!drum_on(c)) return 0;
    if (c == fxb_champ_stop(1)) return 3;
    return fxb_drum_count(c) % 2 ? 1 : 2;               /* 첫 타는 왼쪽, 그 뒤 번갈아 */
}

float fxb_slide(int c, int c0, int c1, float from, float to)
{
    if (c <= c0) return from;
    if (c >= c1) return to;
    float u = (float)(c - c0) / (float)(c1 - c0);
    return from + (to - from) * u * u * (3.0f - 2.0f * u);
}

void fxb_places(const art_champ_t *v, int place[3])
{
    int n = v->n < 0 ? 0 : (v->n > 3 ? 3 : v->n);
    for (int i = 0; i < 3; i++) {
        place[i] = 1;
        for (int j = 0; j < n; j++) place[i] += i < n && v->total[j] > v->total[i];
    }
}

float fxb_award_beam(int k, float from, float to)
{
    return fxb_slide(k, FXB_AW_SWEEP, AWARD_SHOW_REVEAL, from, to);
}

int fxb_award_burst(int k) { return k >= AWARD_SHOW_REVEAL ? k - AWARD_SHOW_REVEAL : -1; }

int fxb_ko_flash(int e_ms) { return e_ms >= 0 && e_ms < 50; }

/* ---- 큰 글자 ---- */
#define WMW 320
#define WMH 18
#define WTOP 3                           /* 작업 판에서 대문자와 한글의 위 */
static uint8_t WM[WMW * WMH];
static int gx_at[40];                    /* 글자 i가 차지하는 작업 판의 가로 [gx_at[i], gx_at[i + 1]) */

static int word_mask(const char *s, int *n_out)
{
    memset(WM, 0, sizeof WM);
    int w = pf_mask(WM, WMW, WMH, 0, WTOP, s), n = 0;
    char pre[160];
    const char *q = s;
    gx_at[0] = 0;
    while (*q && n < 39) {
        q++;
        while (*q && ((unsigned char)*q & 0xC0) == 0x80) q++;
        size_t len = (size_t)(q - s) < sizeof pre - 1 ? (size_t)(q - s) : sizeof pre - 1;
        memcpy(pre, s, len);
        pre[len] = '\0';
        gx_at[++n] = pf_mask(NULL, 0, 0, 0, 0, pre);
        if (gx_at[n] > WMW) gx_at[n] = WMW;
    }
    *n_out = n;
    return w > WMW ? WMW : w;
}

/* 글자 하나(작업 판의 가로 [x0, x1))를 sc배로. (gx, gy)는 대문자 위의 자리 */
static void glyph(px_t *p, int x0, int x1, int gx, int gy, int sc, rgb_t top, rgb_t bot, int sdy)
{
    int cap = pf_cap();
    for (int pass = 0; pass < 3; pass++)
        for (int my = 0; my < WMH; my++)
            for (int mx = x0; mx < x1; mx++) {
                if (!WM[my * WMW + mx]) continue;
                int X = gx + (mx - x0) * sc, Y = gy + (my - WTOP) * sc;
                if (pass == 0) px_rect(p, X - 1, Y - 1 + sdy, sc + 2, sc + 2, SHADE);
                else if (pass == 1) px_rect(p, X - 1, Y - 1, sc + 2, sc + 2, INK);
                else px_rect(p, X, Y, sc, sc, (my - WTOP) * 2 < cap ? top : bot);
            }
}

static int word_draw_at(px_t *p, int cx, int y, const char *s, int scale, int k, rgb_t top, rgb_t bot, int shift, int grow_down);
static int word_draw(px_t *p, int cx, int y, const char *s, int scale, int k, rgb_t top, rgb_t bot, int shift)
{
    return word_draw_at(p, cx, y, s, scale, k, top, bot, shift, 0);
}

/* grow_down이면 막 박힌 글자(한 배 더 크다)가 위로 넘치지 않고 아래로 커진다(위 끝이 y 그대로) */
static int word_draw_at(px_t *p, int cx, int y, const char *s, int scale, int k, rgb_t top, rgb_t bot, int shift, int grow_down)
{
    int n, mw = word_mask(s, &n), cap = pf_cap();
    if (scale < 1) scale = 1;
    if (!p) return mw * scale + 2;
    int left = cx - mw * scale / 2;
    for (int i = 0; i < n; i++) {
        int age = k < 0 ? 1 : fxb_letter_age(k, i);
        if (age < 0) continue;
        int sc = k < 0 ? scale : fxb_letter_scale(age, scale), gw = gx_at[i + 1] - gx_at[i];
        int fcx = left + gx_at[i] * scale + gw * scale / 2, fcy = y + cap * scale / 2;
        rgb_t t = top, b = bot;
        if (shift >= 0) { b = RB[(i + shift) % 7]; t = lighten(b, 0.55f); }
        if (age == 0 && k >= 0) t = b = PAPER;                  /* 막 박힌 틱: 크고 희다 */
        glyph(p, gx_at[i], gx_at[i + 1], fcx - gw * sc / 2, grow_down ? y : fcy - cap * sc / 2, sc, t, b, sc >= 3 ? 3 : 2);
    }
    return mw * scale + 2;
}

int fxb_word(px_t *p, int cx, int y, const char *s, int scale, int k, rgb_t top, rgb_t bot)
{
    return word_draw(p, cx, y, s, scale, k, top, bot, -1);
}

int fxb_word_rainbow(px_t *p, int cx, int y, const char *s, int scale, int k, int shift)
{
    return word_draw(p, cx, y, s, scale, k, PAPER, PAPER, shift < 0 ? 0 : shift);
}

/* ---- 그리는 조각 ---- */
void fxb_gold(px_t *p, float a)
{
    int x0, y0, w, h;
    px_bounds(p, &x0, &y0, &w, &h);
    const int nb = 10;
    for (int i = 0; i < nb; i++) {
        float u = (float)i / (float)(nb - 1);
        rgb_t c = u < 0.5f ? hd_mix(BG_TOP, BG_MID, u * 2.0f) : hd_mix(BG_MID, BG_BOT, (u - 0.5f) * 2.0f);
        int ya = y0 + h * i / nb, yb = y0 + h * (i + 1) / nb;
        if (a >= 1.0f) px_rect(p, x0, ya, w, yb - ya, c);
        else px_blend(p, x0, ya, w, yb - ya, c, a);
    }
}

void fxb_arch(px_t *p, int cx, int cy, int r, int band, int cycle, float a)
{
    int x0, y0, w, h;
    px_bounds(p, &x0, &y0, &w, &h);
    int ya = cy - r < y0 ? y0 : cy - r, yb = cy + r > y0 + h ? y0 + h : cy + r, inner = r - 7 * band;
    for (int y = ya; y < yb; y++) {
        float dy = (float)y + 0.5f - (float)cy;
        if (fabsf(dy) >= (float)r) continue;
        float xo = sqrtf((float)r * (float)r - dy * dy), xi = fabsf(dy) < (float)inner ? sqrtf((float)inner * (float)inner - dy * dy) : 0.0f;
        int span[2][2] = { { (int)floorf((float)cx - xo), (int)ceilf((float)cx - xi) }, { (int)floorf((float)cx + xi), (int)ceilf((float)cx + xo) } };
        int ns = xi > 0.0f ? 2 : 1;
        if (ns == 1) span[0][1] = span[1][1];
        for (int s = 0; s < ns; s++) {
            int xa = span[s][0] < x0 ? x0 : span[s][0], xb = span[s][1] > x0 + w ? x0 + w : span[s][1];
            int run = xa, cur = -1;
            for (int x = xa; x <= xb; x++) {
                int j = -1;
                if (x < xb && x >= x0 && x < x0 + w) {
                    float dx = (float)x + 0.5f - (float)cx, d = sqrtf(dx * dx + dy * dy);
                    if (d <= (float)r && d > (float)inner) j = clampi((int)(((float)r - d) / (float)band), 0, 6);
                }
                if (j != cur) {
                    if (cur >= 0) px_blend(p, run, y, x - run, 1, RB[(cur + cycle) % 7], a);
                    run = x;
                    cur = j;
                }
            }
        }
    }
}

void fxb_beam(px_t *p, int cx, int w, int y0, int y1, rgb_t c, float a)
{
    if (y1 <= y0) return;
    int half = w / 2;
    for (int x = cx - half - 3; x <= cx + half + 3; x++) {
        int d = abs(x - cx) - half;
        float k = d <= 0 ? 1.0f : 1.0f - (float)d / 4.0f;
        if (k <= 0.0f) continue;
        px_blend(p, x, y0, 1, y1 - y0, c, a * k * (abs(x - cx) < half / 2 ? 1.0f : 0.8f));
    }
}

static void ring_w(px_t *p, int cx, int cy, int r, float th, rgb_t c)
{
    if (r <= 0) return;
    int m = (int)th + 1;
    for (int y = cy - r - m; y <= cy + r + m; y++)
        for (int x = cx - r - m; x <= cx + r + m; x++) {
            float dx = (float)x + 0.5f - (float)cx, dy = (float)y + 0.5f - (float)cy, d = sqrtf(dx * dx + dy * dy);
            if (fabsf(d - (float)r) < th * 0.5f + 0.1f) px_dot(p, x, y, c);
        }
}

void fxb_ring(px_t *p, int cx, int cy, int r, rgb_t c) { ring_w(p, cx, cy, r, 1.0f, c); }

/* 납작한 고리(타원, 굵기 한 칸) */
static void oval(px_t *p, int cx, int cy, int rx, int ry, rgb_t c)
{
    if (rx <= 0 || ry <= 0) return;
    for (int y = cy - ry - 1; y <= cy + ry + 1; y++)
        for (int x = cx - rx - 1; x <= cx + rx + 1; x++) {
            float dx = (float)x + 0.5f - (float)cx, dy = (float)y + 0.5f - (float)cy, ax = (float)(rx * rx), ay = (float)(ry * ry);
            float f = dx * dx / ax + dy * dy / ay - 1.0f, g = 2.0f * sqrtf(dx * dx / (ax * ax) + dy * dy / (ay * ay));
            if (g > 0.0f && fabsf(f / g) < 0.55f) px_dot(p, x, y, c);
        }
}

/* 불꽃 고리: 점 열넷이 고리 모양으로 퍼지며 처진다(점만 쓴다. 한 점에서 뻗는 줄은 긋지 않는다) */
void fxb_burst(px_t *p, int cx, int cy, int age, rgb_t c)
{
    if (age < 0 || age >= 8) return;
    if (age == 0) { px_disc(p, cx, cy, 3, PAPER, c); return; }
    float u = (float)age / 7.0f, r = 4.0f + 26.0f * (1.0f - (1.0f - u) * (1.0f - u)), sag = (float)(age * age) * 0.22f;
    rgb_t c2 = age >= 6 ? darken(c, 0.2f) : c;
    for (int j = 0; j < 14; j++) {
        float a = (float)j * 0.4487989f + 0.2f;
        int x = cx + (int)lroundf(cosf(a) * r), y = cy + (int)lroundf(sinf(a) * r * 0.9f + sag), sz = age < 3 ? 3 : (age < 6 ? 2 : 1);
        px_rect(p, x - 1, y - 1, sz + 2, sz + 2, INK);
        px_rect(p, x, y, sz, sz, j % 2 ? c2 : (age < 3 ? PAPER : lighten(c2, 0.55f)));
    }
}

/* 쏟아지는 것 하나. kind 0~1 별, 2 메달, 3~5 꽃가루 */
static void piece(px_t *p, int kind, int x, int y, uint32_t h, int k, int gold)
{
    if (kind <= 1) {                                     /* 별: 십자 반짝임(큰 것은 팔이 길고 가운데가 굵다), 어두운 테 */
        rgb_t c = gold ? ((h >> 3) % 2 ? ACC : GOLD_HI) : ((h >> 3) % 3 ? PAPER : GOLD_HI);
        int a = 2 + (int)((h >> 12) % 2), big = a > 2;
        px_rect(p, x - a - 1, y - 1 - big, 2 * a + 3, 3 + 2 * big, INK);
        px_rect(p, x - 1 - big, y - a - 1, 3 + 2 * big, 2 * a + 3, INK);
        px_rect(p, x - a, y - big, 2 * a + 1, 1 + 2 * big, c);
        px_rect(p, x - big, y - a, 1 + 2 * big, 2 * a + 1, c);
        px_dot(p, x, y, PAPER);
    } else if (kind == 2) {                              /* 메달: 리본 둘과 금빛 원판(가운데 밝은 점) */
        px_rect(p, x - 4, y - 8, 4, 6, INK);
        px_rect(p, x + 1, y - 8, 4, 6, INK);
        px_rect(p, x - 3, y - 7, 2, 5, RED);
        px_rect(p, x + 2, y - 7, 2, 5, BLUE);
        px_disc(p, x, y, 3, GOLD, INK);
        px_rect(p, x - 1, y - 1, 2, 2, GOLD_HI);
    } else {                                             /* 꽃가루: 두 틱마다 가로와 세로가 바뀐다(도는 것처럼) */
        rgb_t c = gold ? ((h >> 5) % 2 ? GOLD_HI : ACC) : RB[(h >> 5) % 7];
        if (((uint32_t)(k / 2) + h) % 2) px_rect(p, x, y, 4, 2, c);
        else px_rect(p, x, y, 2, 4, c);
    }
}

static void shower(px_t *p, int x0, int x1, int n, uint32_t seed, int k, int gold)
{
    if (k < 0 || x1 <= x0) return;
    for (int i = 0; i < n; i++) {
        uint32_t h = hsh((uint32_t)i, seed);
        int v = 6 + (int)((h >> 16) % 5), y = -10 - (int)((h >> 8) % 150) + v * k;
        while (y > PX_GH + 10) y -= 210;                 /* 바닥을 지나면 위에서 다시 */
        if (y < -8) continue;
        int x = x0 + (int)(h % (uint32_t)(x1 - x0)) + (((k + (int)((h >> 20) % 8)) / 4) % 2);   /* 4틱마다 한 칸 흔들린다 */
        piece(p, (int)((h >> 24) % 6), x, y, h, k, gold);
    }
}

void fxb_shower(px_t *p, int x0, int x1, int n, uint32_t seed, int k) { shower(p, x0, x1, n, seed, k, 0); }

void fxb_trophy(px_t *p, int x, int y)
{
    static const char *const T[14] = { ".##############.", "#.#o##########.#", "#.#o##########.#", ".#.#o########.#.",
                                       "..#.#o######.#..", "....#o######....", ".....#o####.....", "......####......",
                                       ".......##.......", ".......##.......", "......####......", ".....######.....",
                                       "....########....", "....########...." };
    for (int pass = 0; pass < 2; pass++)
        for (int j = 0; j < 14; j++)
            for (int i = 0; i < 16; i++) {
                char ch = T[j][i];
                if (ch == '.') continue;
                if (pass == 0) px_rect(p, x + i - 1, y + j - 1, 3, 3, INK);
                else px_dot(p, x + i, y + j, ch == 'o' ? GOLD_HI : (i >= 9 && j < 8 ? GOLD_LO : GOLD));
            }
    px_rect(p, x + 2, y + 1, 12, 1, INK);                /* 잔의 입 */
}

/* ---- 4틱보다 짧게 깜빡이지 않는 둘레의 반짝임 ---- */
static void twinkle(px_t *p, int x, int y, rgb_t c)
{
    px_rect(p, x - 2, y, 5, 1, c);
    px_rect(p, x, y - 2, 1, 5, c);
}

/* ======== 2. 1등 발표 ======== */
#define FLOOR_Y FXB_CHAMP_FLOOR
static const rgb_t STEP_COL[3] = { { 0xff, 0xc4, 0x30 }, { 0xc8, 0xd4, 0xe8 }, { 0xd8, 0x8c, 0x4c } };

/* 사람 그림을 그 사람 자리 색 옷으로(그림의 옷 색 19와 그늘 20을 바꾼다. 규칙 카드의 사람과 같다) */
static void seat_person(px_t *p, int x, int y, rgb_t shirt)
{
    int w = 0, h = 0;
    px_sprite(p, "person", 0, x, y, PAPER, INK, &w, &h);
    const color_t *px = ui_sprite_pixels(ui_sprite_load("person"), 0, &w, &h);
    if (!px) return;
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            color_t c = px[j * w + i];
            if (c == 19) px_dot(p, x + i, y + j, shirt);
            else if (c == 20) px_dot(p, x + i, y + j, darken(shirt, 0.3f));
        }
}

/* 사람 그림을 두 배로: 격자 한 칸을 두 칸 크기로 본 격자에 그린다. (gx, gy)는 왼쪽 위(격자 칸) */
static void person_x2(px_t *p, int gx, int gy, rgb_t shirt)
{
    px_t q = *p;
    q.s = p->s * 2;
    q.ox = p->ox + gx * p->s;
    q.oy = p->oy + gy * p->s;
    seat_person(&q, 0, 0, shirt);
}

static void crown_x2(px_t *p, int gx, int gy)
{
    px_t q = *p;
    q.s = p->s * 2;
    q.ox = p->ox + gx * p->s;
    q.oy = p->oy + gy * p->s;
    px_crown(&q, 0, 0, ACC, INK);
}
static int step_cx(int order, int n)
{
    static const int X3[3] = { 144, 84, 204 };
    return n == 1 ? 144 : X3[order];
}

static void stage_dark(px_t *p)
{
    int x0, y0, w, h;
    px_bounds(p, &x0, &y0, &w, &h);
    static const rgb_t wall[3] = { { 0x0e, 0x10, 0x2c }, { 0x14, 0x14, 0x38 }, { 0x1c, 0x18, 0x44 } };
    px_bands(p, x0, y0, w, FLOOR_Y - y0, wall, 3);
    px_rect(p, x0, FLOOR_Y, w, y0 + h - FLOOR_Y, (rgb_t){ 0x2a, 0x20, 0x50 });
    px_rect(p, x0, FLOOR_Y, w, 1, (rgb_t){ 0x44, 0x38, 0x78 });
}

/* 발표 뒤의 밤 무대. 뜸의 어두운 무대(stage_dark)에 불이 들어온 모습이다: 남색에서 보라로 은은하게 바뀌는 바탕,
 * 양옆의 막, 위에서 1등 단상으로 모이는 조명 줄기 셋, 단상 둘레를 밝히는 바닥의 빛 웅덩이 */
static const rgb_t SKY_TOP = { 0x0c, 0x10, 0x36 }, SKY_BOT = { 0x3c, 0x1e, 0x70 }, NFLOOR = { 0x30, 0x22, 0x5c },
                   SPOT_W = { 0xf2, 0xf6, 0xff }, SPOT_B = { 0x9c, 0xd8, 0xff },
                   CURT = { 0xd0, 0x24, 0x4c }, CURT_LO = { 0x8c, 0x12, 0x34 }, CURT_HI = { 0xf2, 0x5c, 0x7c };
/* 조명 줄기: 0 가운데(세로), 1 왼쪽, 2 오른쪽. 등의 가로 자리와 바닥의 가로 자리 */
static const int SPOT[FXB_CHAMP_SPOTS][2] = { { 144, 144 }, { 72, 134 }, { 216, 154 } };

rgb_t fxb_champ_sky(float u)
{
    if (u < 0.0f) u = 0.0f;
    if (u > 1.0f) u = 1.0f;
    return hd_mix(SKY_TOP, SKY_BOT, u);
}

int fxb_champ_spot(int i, int *top_x, int *bot_x)
{
    if (i < 0 || i >= FXB_CHAMP_SPOTS) return 0;
    *top_x = SPOT[i][0];
    *bot_x = SPOT[i][1];
    return 1;
}

/* 위가 좁고 아래가 넓은 조명 줄기 하나. y 0에서 y1까지, 가장자리 세 칸은 흐리다 */
static void spot_cone(px_t *p, int tx, int bx, int w0, int w1, int y1, rgb_t c, float a)
{
    for (int y = 0; y < y1; y++) {
        float u = (float)y / (float)FLOOR_Y, cx = (float)tx + (float)(bx - tx) * u, hw = (float)w0 + (float)(w1 - w0) * u;
        int xa = (int)lroundf(cx - hw), xb = (int)lroundf(cx + hw);
        px_blend(p, xa, y, xb - xa, 1, c, a);
        px_blend(p, xa + (xb - xa) / 4, y, (xb - xa) / 2, 1, c, a * 0.5f);   /* 가운데가 더 밝다 */
        for (int e = 1; e <= 3; e++) {
            px_blend(p, xa - e, y, 1, 1, c, a * (1.0f - (float)e / 4.0f));
            px_blend(p, xb + e - 1, y, 1, 1, c, a * (1.0f - (float)e / 4.0f));
        }
    }
}

/* 막: x에서 w칸, 5칸마다 주름(어두운 골과 밝은 등) */
static void curtain(px_t *p, int x, int w, int y0, int y1)
{
    px_rect(p, x, y0, w, y1 - y0, CURT);
    for (int i = 0; i < w; i += 5) {
        px_rect(p, x + i, y0, 1, y1 - y0, CURT_LO);
        px_rect(p, x + i + 2, y0, 1, y1 - y0, CURT_HI);
    }
}

static void stage_lit(px_t *p, int c)
{
    int x0, y0, w, h, k = c - FXB_CHAMP_HIT;
    px_bounds(p, &x0, &y0, &w, &h);
    for (int i = 0; i < 24; i++) {                       /* 바탕: 위의 남색에서 무대 바닥의 보라로 */
        int ya = y0 + (FLOOR_Y - y0) * i / 24, yb = y0 + (FLOOR_Y - y0) * (i + 1) / 24;
        px_rect(p, x0, ya, w, yb - ya, fxb_champ_sky((float)i / 23.0f));
    }
    px_rect(p, x0, FLOOR_Y, w, y0 + h - FLOOR_Y, NFLOOR);
    for (int x = x0; x < x0 + w; x += 12) px_rect(p, x, FLOOR_Y + 1, 1, y0 + h - FLOOR_Y, darken(NFLOOR, 0.25f));
    px_rect(p, x0, FLOOR_Y, w, 1, (rgb_t){ 0x9a, 0x84, 0xf0 });                 /* 무대 앞 끝의 밝은 줄 */
    curtain(p, x0, 16 - x0, y0, FLOOR_Y);
    curtain(p, PX_GW - 16, x0 + w - (PX_GW - 16), y0, FLOOR_Y);
    px_rect(p, 15, y0, 1, FLOOR_Y - y0, INK);
    px_rect(p, PX_GW - 16, y0, 1, FLOOR_Y - y0, INK);
    /* 조명 줄기: 가운데가 먼저, 양옆이 한 틱씩 늦게 내려와 1등 단상에 모인다 */
    for (int i = 0; i < FXB_CHAMP_SPOTS; i++) {
        float d = fxb_pillar(i, k);
        if (d <= 0.0f) continue;
        int y1 = (int)((float)FLOOR_Y * d);
        if (i == 0) spot_cone(p, SPOT[i][0], SPOT[i][1], 10, 24, y1, SPOT_W, 0.2f);
        else spot_cone(p, SPOT[i][0], SPOT[i][1], 4, 16, y1, SPOT_B, 0.24f);
    }
    if (fxb_pillar(FXB_CHAMP_SPOTS - 1, k) >= 1.0f)      /* 줄기가 다 닿으면 바닥에 빛 웅덩이 */
        for (int j = 0; j < 6; j++) px_blend(p, 144 - 56 + j * 7, FLOOR_Y + 1 + j, 112 - j * 14, 1, SPOT_W, 0.7f - 0.08f * (float)j);
    for (int i = 1; i < FXB_CHAMP_SPOTS; i++) {          /* 등: 화면 위 끝의 작은 조명기 */
        int lx = SPOT[i][0];
        px_rect(p, lx - 8, -2, 17, 9, INK);
        px_rect(p, lx - 7, -1, 15, 6, (rgb_t){ 0x4a, 0x50, 0x70 });
        px_rect(p, lx - 7, 1, 15, 1, (rgb_t){ 0x6a, 0x72, 0x96 });
        px_rect(p, lx - 6, 5, 13, 2, SPOT_W);
    }
}

/* 밤 무대의 1등 단상 둘레: 조명을 받아 둘레가 빛난다(단상 그리기 전에) */
static void step_glow(px_t *p, int cx, int top, int sw)
{
    for (int r = 1; r <= 4; r++)
        px_blend(p, cx - sw / 2 - r, top - r, sw + 2 * r, FLOOR_Y - top + r + 3, SPOT_W, 0.16f);
}

/* 납작한 타원 하나를 채운다(북의 가죽 면) */
static void flat_oval(px_t *p, int cx, int cy, int rx, int ry, rgb_t c)
{
    for (int y = -ry; y <= ry; y++) {
        float u = (float)y / ((float)ry + 0.5f);
        int hw = (int)lroundf((float)rx * sqrtf(1.0f - u * u));
        px_rect(p, cx - hw, cy + y, 2 * hw + 1, 1, c);
    }
}

/* 북채 하나: (ax, ay)에서 (bx, by)까지 두 칸 굵기, 끝에 둥근 머리 */
static void stick(px_t *p, int ax, int ay, int bx, int by)
{
    static const rgb_t WOOD = { 0xc8, 0x8a, 0x48 }, WOOD_HI = { 0xf0, 0xc8, 0x8c };
    int n = abs(bx - ax) > abs(by - ay) ? abs(bx - ax) : abs(by - ay);
    for (int pass = 0; pass < 2; pass++)
        for (int s = 0; s <= n; s++) {
            int x = ax + (bx - ax) * s / (n ? n : 1), y = ay + (by - ay) * s / (n ? n : 1);
            if (pass == 0) px_rect(p, x - 1, y - 1, 4, 4, INK);
            else px_rect(p, x, y, 2, 2, WOOD);
        }
    px_rect(p, bx - 2, by - 2, 6, 6, INK);
    px_rect(p, bx - 1, by - 1, 4, 4, WOOD_HI);
}

/* 무대 앞 가운데의 북(옆에서 조금 위로 본 둥근 몸통과 가죽 면)과 북채 둘. 친 틱에는 친 쪽으로 한 칸 흔들리고 한 칸
 * 눌리며 가죽 면이 밝다. 북채는 치는 틱에만 가죽에 닿고 나머지는 들려 있다 */
static void drum_draw(px_t *p, int c)
{
    static const rgb_t BODY = { 0xd8, 0x2c, 0x3c }, BODY_HI = { 0xf2, 0x5c, 0x68 }, BODY_LO = { 0x96, 0x18, 0x2a },
                       SKIN = { 0xf2, 0xe2, 0xc0 };
    int hit = fxb_drum_hit(c), cx = 144 + (hit == 1 ? -1 : (hit == 2 ? 1 : 0)), top = 146 + (hit ? 1 : 0), bot = top + 9;
    flat_oval(p, cx, bot, 29, 4, INK);                   /* 몸통: 둥근 아래 끝과 옆면 */
    px_rect(p, cx - 29, top, 59, bot - top, INK);
    flat_oval(p, cx, bot, 28, 3, BODY);
    px_rect(p, cx - 28, top, 57, bot - top, BODY);
    px_rect(p, cx - 28, top, 5, bot - top + 2, BODY_HI);
    px_rect(p, cx + 21, top, 8, bot - top + 2, BODY_LO);
    px_rect(p, cx - 28, top + 2, 57, 1, GOLD);           /* 위와 아래의 테, 그 사이의 죔쇠 */
    px_rect(p, cx - 28, bot, 57, 1, GOLD);
    for (int j = 0; j < 6; j++) px_rect(p, cx - 23 + j * 9, top + 4, 2, bot - top - 5, GOLD_LO);
    flat_oval(p, cx, top, 30, 4, INK);                   /* 가죽 면 */
    flat_oval(p, cx, top, 28, 3, hit ? PAPER : SKIN);
    int lt = hit == 1 || hit == 3, rt = hit == 2 || hit == 3;
    stick(p, 98, top - 10, lt ? cx - 14 : 114, lt ? top - 1 : top - 22);
    stick(p, 190, top - 10, rt ? cx + 14 : 174, rt ? top - 1 : top - 22);
}

/* "두구두구": 한 타에 한 자씩 나오고, 다 나온 뒤에는 친 틱에 그 차례의 글자가 희게 세 칸 뛴다 */
static void drum_word(px_t *p, int c, int y)
{
    static const char *const L[4] = { "두", "구", "두", "구" };
    int m = fxb_drum_count(c), hit = fxb_drum_hit(c) != 0, ww = fxb_word(NULL, 0, 0, "두구두구", 3, -1, PAPER, PAPER);
    int shown = m < 4 ? m : 4, cur = hit && m > 0 ? (m - 1) % 4 : -1;
    for (int i = 0; i < shown; i++) {
        int lx = PX_GW / 2 - ww / 2 + ww * (2 * i + 1) / 8, up = i == cur ? 3 : 0;
        rgb_t top = i == cur ? PAPER : (rgb_t){ 0xff, 0xf2, 0xc8 }, bot = i == cur ? PAPER : ACC2;
        fxb_word(p, lx, y - up, L[i], 3, -1, top, bot);
    }
}

int art_champion(image_t *im, const art_champ_t *v, double t)
{
    if (!im || !v || im->w < SCREEN_W * 4) return 0;
    int c = fxb_champ_tick(t);
    snd_cue_champ(t);                                /* 북채가 치는 틱에 북, 쾅에 심벌(ui/snd_cue.h). 시간으로 넘겨 앞서 맞춘다 */
    if (c < 0) c = FXB_CHAMP_TICKS - 1;
    px_t P = px_begin(im), *p = &P;
    int x0, y0, w, h;
    px_bounds(p, &x0, &y0, &w, &h);
    if (fxb_champ_flash(c)) { px_rect(p, x0, y0, w, h, PAPER); return 1; }   /* 발표: 한 틱 하얀 화면 */
    int n = clampi(v->n, 1, 3), lit = c > FXB_CHAMP_HIT, k = c - FXB_CHAMP_HIT, place[3], pw, ph;
    fxb_places(v, place);
    px_sprite_size("person", &pw, &ph);
    char buf[96], nm[64];
    if (lit) {                                           /* 바탕 위, 단상과 사람과 글자 뒤에: 불꽃 고리와 쏟아지는 꽃가루 */
        stage_lit(p, c);
        static const int fw[6][3] = { { 4, 40, 30 }, { 9, 248, 26 }, { 14, 56, 78 }, { 19, 232, 74 }, { 26, 40, 30 }, { 32, 248, 26 } };
        for (int i = 0; i < 6; i++) fxb_burst(p, fw[i][1], fw[i][2], k - fw[i][0], RB[(i * 2) % 7]);
        shower(p, x0, x0 + w, 110, 0xc4a3u, k - 1, 0);
    } else {
        stage_dark(p);
    }

    /* 단상: 북을 치는 동안은 셋이 같은 높이에 같은 빛깔(등수를 숨긴다). 함께 오르다 3등, 2등, 1등 차례로 멈추고, 멈춘
     * 틱부터 제 빛깔과 앞면의 등수가 보인다. 발표 뒤에는 순위가 높을수록 높다 */
    int top_of[3], shown[3];
    for (int i = 0; i < n; i++) {
        int cx = step_cx(i, n), sw = 52;
        top_of[i] = lit ? fxb_champ_step_top(place[i], FXB_CHAMP_TICKS - 1) : fxb_champ_step_top(place[i], c);
        shown[i] = lit || c >= fxb_champ_stop(place[i]);
        int top = top_of[i];
        rgb_t col = STEP_COL[place[i] - 1];
        if (!lit) col = shown[i] ? darken(col, 0.1f) : (rgb_t){ 0x8a, 0x84, 0xb8 };
        else if (place[i] == 1) { step_glow(p, cx, top, sw); col = lighten(col, 0.18f); }
        px_plate(p, cx - sw / 2, top, sw, FLOOR_Y - top + 4, col, INK, 3);
        if (!shown[i]) continue;
        snprintf(buf, sizeof buf, "%d", place[i]);
        pf_ink_t nk = { PAPER, lighten(col, 0.5f), INK, SHADE, 1, 1 };
        if (place[i] == 1) px_num_x2(p, cx, top + 2, buf, &nk);
        else px_num_c(p, cx, top + (place[i] == 2 ? 4 : 2), buf, &nk);
    }
    /* 발표 앞: 북을 치는 동안 조명 둘이 양 끝에서 엇갈려 반대 끝까지 한 번 훑고, 단상이 오르면 멈춘 단상마다 조명이
     * 켜진다. 조명 밖은 어둡다(단상이 멈추기 전에는 무대 전체가 어둡다) */
    if (!lit) {
        float sx[3];
        int ns = 0;
        if (c < FXB_CHAMP_RISE) { sx[ns++] = fxb_champ_sweep(0, c); sx[ns++] = fxb_champ_sweep(1, c); }
        else
            for (int i = 0; i < n; i++) if (shown[i]) sx[ns++] = (float)step_cx(i, n);
        for (int x = x0; x < x0 + w; x++) {
            float d = 1e9f;
            for (int j = 0; j < ns; j++) d = fminf(d, fabsf((float)x + 0.5f - sx[j]));
            float a = d < 13.0f ? 0.0f : (d < 19.0f ? (d - 13.0f) / 6.0f : 1.0f);
            if (a > 0.0f) px_blend(p, x, y0, 1, h, SHADE, 0.55f * a);
        }
        for (int j = 0; j < ns; j++) {
            fxb_beam(p, (int)sx[j], 22, y0, FLOOR_Y, WARM, 0.22f);
            for (int r = -2; r <= 2; r++) px_blend(p, (int)sx[j] - 16 + abs(r) * 4, FLOOR_Y + 3 + r, 33 - abs(r) * 8, 1, WARM, 0.35f);
        }
    }
    /* 사람: 단상과 함께 오른다. 북을 치는 동안은 머리 위에 "?"만, 단상이 멈추면 이름과 점수. 1등은 발표 뒤 두 배 크기로
     * 커져 뛰고 왕관을 쓴다 */
    static const int hop[8] = { 0, -2, -3, -4, -4, -3, -2, 0 };
    int ones = 0;
    for (int i = 0; i < n; i++) ones += place[i] == 1;
    for (int i = 0; i < n; i++) {
        int cx = step_cx(i, n), top = top_of[i], y = top - ph - 1;
        /* 자리 색 옷(다른 화면과 같은 파랑, 초록, 분홍). 단상이 멈추기 전에는 누가 어디인지 숨기려고 회색 옷 */
        rgb_t shirt = shown[i] ? ARCADE_SEAT[clampi(v->color[i], 0, 2)] : (rgb_t){ 0x9c, 0x9c, 0xb4 };
        if (place[i] == 1 && lit) {
            int big = ones == 1, hh = big ? 2 * ph : ph, ww = big ? 2 * pw : pw;
            y = top - hh - 1;
            if (k >= 4) y += hop[(k - 4) % 8];
            if (big) { person_x2(p, cx - ww / 2, y, shirt); crown_x2(p, cx - 14, y - 23); }
            else { seat_person(p, cx - pw / 2, y, shirt); px_crown(p, cx - 7, y - 13, ACC, INK); }
            if (k >= 1 && k <= 8) {                      /* 커진 자리에서 퍼지는 고리 둘 */
                ring_w(p, cx, y + hh / 2, 10 + k * 5, 2.0f, k < 6 ? PAPER : GOLD_HI);
                if (k >= 3) ring_w(p, cx, y + hh / 2, 10 + (k - 2) * 5, 2.0f, ACC);
            }
            continue;
        }
        seat_person(p, cx - pw / 2, y, shirt);
        if (!shown[i]) {                                 /* 아직 모른다: 머리 위에 "?"(판 없이 테와 그림자) */
            tx_ink_t qk = { ACC, INK, 1, 1, 1 };
            tx_c(p, (float)cx, (float)(y - 14), 10.0f, "?", &qk);
            continue;
        }
        /* 머리 위에 이름과 점수(판 없이 테와 그림자) */
        tx_ink_t ik = { i == v->me ? ACC : PAPER, INK, 1, 1, 1 };
        tx_fit(7.0f, v->name[i] ? v->name[i] : "", 56.0f, nm, sizeof nm);
        tx_c(p, (float)cx, (float)(y - 19), 7.0f, nm, &ik);
        snprintf(buf, sizeof buf, "%d점", v->total[i]);
        tx_ink_t sk = { lit ? lighten(ACC, 0.6f) : (rgb_t){ 0xb8, 0xc0, 0xd8 }, INK, 1, 1, 1 };
        tx_c(p, (float)cx, (float)(y - 11), 6.5f, buf, &sk);
    }

    /* 위: 발표 앞에는 "최종 1등은?"과 박자에 맞춰 나오는 "두구두구", 무대 앞의 북. 발표 뒤에는 "최종 1등"과 큰 이름
     * (한 글자씩), 양옆에 트로피 */
    if (!lit) {
        pf_ink_t qk = { PAPER, lighten(ACC, 0.2f), INK, SHADE, 1, 2 };
        px_text_x2(p, PX_GW / 2, 6, "최종 1등은?", &qk);
        drum_word(p, c, 36);
        drum_draw(p, c);
        return 1;
    }
    int n1 = 0, first = -1;
    char who[96] = "";
    for (int i = 0; i < n; i++) {
        if (place[i] != 1) continue;
        if (first < 0) first = i;
        snprintf(who + strlen(who), sizeof who - strlen(who), "%s%s", n1 ? " " : "", v->name[i] ? v->name[i] : "");
        n1++;
    }
    snprintf(buf, sizeof buf, "%s · %d점", n1 > 1 ? "공동 1등" : "최종 1등", first >= 0 ? v->total[first] : 0);
    tx_ink_t lk = { ACC, INK, 1, 1, 1 };
    tx_c(p, (float)(PX_GW / 2), 1.0f, 8.0f, buf, &lk);
    int scale = fxb_word(NULL, 0, 0, who, 3, -1, PAPER, PAPER) <= 230 ? 3 : 2;
    if (fxb_word(NULL, 0, 0, who, scale, -1, PAPER, PAPER) > 270) {   /* 이름이 아주 길면 줄여서 */
        tx_fit(7.0f, who, 120.0f, nm, sizeof nm);
        snprintf(who, sizeof who, "%s", nm);
        scale = 2;
    }
    /* 밤 무대에서 금빛 이름. 위의 "최종 1등 · N점"(1~10칸) 밑 두 칸부터: 막 박힌 큰 글자도 아래로만 커져 겹치지 않는다 */
    int nw = word_draw_at(p, PX_GW / 2, 13, who, scale, k, (rgb_t){ 0xff, 0xf6, 0xd0 }, GOLD, -1, 1);
    if (k >= 2) {
        int tx0 = PX_GW / 2 - nw / 2 - 24, tx1 = PX_GW / 2 + nw / 2 + 8;
        if (tx0 < 2) tx0 = 2;
        if (tx1 > PX_GW - 18) tx1 = PX_GW - 18;
        fxb_trophy(p, tx0, 16);
        fxb_trophy(p, tx1, 16);
        int ph2 = (k / 4) % 2;                          /* 트로피 둘레의 반짝임: 4틱마다 자리를 바꾼다 */
        twinkle(p, tx0 + (ph2 ? 2 : 14), 13, PAPER);
        twinkle(p, tx1 + (ph2 ? 14 : 2), 13, PAPER);
    }
    return 1;
}

/* ======== 3. 숨은 보너스 "+20" ======== */
void art_award_fx(image_t *im, const award_view_t *v, double t, int cs, int ox, int oy)
{
    if (!im || !v || cs < 1 || im->w < SCREEN_W * 4) return;
    award_spot_t a;
    award_show_spot(v, t, &a);
    if (a.cur < 0 || a.rows <= 0 || a.k < FXB_AW_SWEEP) return;
    px_t P = px_begin(im), *p = &P;
    int x0, y0, w, h;
    px_bounds(p, &x0, &y0, &w, &h);
#define GX(cx) ((ox + (cx) * cs - p->ox) / p->s)
#define GY(cy) ((oy + (cy) * cs - p->oy) / p->s)
    int k = a.k, b = fxb_award_burst(k), band0 = GY(a.line_y) - 1, band1 = GY(SCREEN_H) + 1;
    int colw = GX(SCREEN_W / a.rows) - GX(0), bw = colw * 7 / 10, nw = 0, wi[AWARD_SEATS];
    for (int i = 0; i < a.rows; i++) if ((a.winners >> i) & 1) wi[nw++] = i;
    if (nw == 0) return;
    /* 조명: 공개 전에는 하나가 후보들 위를 한 칸씩 오가며 느려지고(award_show_path, 버금 후보에서 멈췄다가) 공개 틱에
     * 받는 사람에 닿는다. 공동 수상이면 공개 틱에 받는 사람마다 하나씩 */
    float bx[AWARD_SEATS];
    int nl = nw;
    for (int j = 0; j < nw; j++) bx[j] = (float)GX(a.col_x[wi[j]]);
    if (b < 0 && a.beam >= 0.0f) {
        bx[0] = ((float)ox + a.beam * (float)cs - (float)p->ox) / (float)p->s;
        nl = 1;
    }
    /* 아래 띠를 어둡게 하고 조명 안만 밝게 둔다(공개 뒤에도 받은 사람만 밝다) */
    for (int x = GX(0) - 2; x < GX(SCREEN_W) + 2; x++) {
        float d = 1e9f;
        for (int j = 0; j < nl; j++) d = fminf(d, fabsf((float)x + 0.5f - bx[j]));
        float half = (float)bw * 0.5f, al = d < half ? 0.0f : (d < half + 4.0f ? (d - half) / 4.0f : 1.0f);
        if (al > 0.0f) px_blend(p, x, band0, 1, band1 - band0, SHADE, 0.5f * al);
    }
    const rgb_t beam = { 0xff, 0xe2, 0x8c };
    for (int j = 0; j < nl; j++) {
        fxb_beam(p, (int)bx[j], bw, y0, band1, beam, b < 0 ? 0.24f : 0.34f);
        for (int r = -2; r <= 2; r++)
            px_blend(p, (int)bx[j] - bw / 2 - 4 + abs(r) * 3, band1 - 4 + r, bw + 8 - abs(r) * 6, 1, beam, 0.4f);
    }
    if (b < 0) return;
    /* 터짐: 화면 위 양옆의 불꽃 고리, 화면 가득 내리는 금빛, 받는 사람 자리의 고리와 별, 떠오르는 "+20" */
    int lm = (x0 + GX(0)) / 2, rm = (GX(SCREEN_W) + x0 + w) / 2;    /* 캔버스 밖 양옆의 빈 곳 */
    fxb_burst(p, lm, 30, b - 1, ACC);
    fxb_burst(p, rm, 26, b - 4, GOLD_HI);
    fxb_burst(p, lm, 74, b - 7, RB[1]);
    fxb_burst(p, rm, 70, b - 10, ACC);
    shower(p, x0, x0 + w, 46, 0x77au, b - 1, 1);
    for (int j = 0; j < nw; j++) {
        int cx = (int)bx[j], sy = GY(a.sum_y + a.sum_h / 2);
        if (b == 0) px_blend(p, cx - bw / 2, y0, bw, band1 - y0, PAPER, 0.6f);      /* 받는 사람의 자리만 한 틱 밝게 */
        if (b < 8) {                                     /* 누적 점수를 둘러싸는 납작한 고리(이름 줄로 넘어가지 않는다) */
            oval(p, cx, sy + 1, 16 + b * 4, 9, b < 6 ? ACC : darken(ACC, 0.3f));
            if (b >= 2) oval(p, cx, sy + 1, 16 + (b - 2) * 4, 8, PAPER);
        }
        shower(p, cx - bw / 2, cx + bw / 2, 22, 0x9a1u + (uint32_t)j, b, 1);
        if (b < 14) {                                    /* 누적 점수 오른쪽에서 "+20"이 튀어 오른다 */
            char buf[16];
            snprintf(buf, sizeof buf, "+%d", v->a[a.cur].points);
            tx_ink_t pk = { b < 1 ? PAPER : (b >= 11 ? darken(ACC, 0.3f) : ACC), INK, 1, 1, 1 };
            static const int up[7] = { 0, 3, 5, 6, 6, 5, 5 };
            tx(p, (float)(cx + colw / 4 + 2), (float)GY(a.sum_y) + 3.0f - (float)up[b < 6 ? b : 6], 9.0f, buf, &pk);
        }
    }
    if (b < 12) {                                        /* 큰 "+20"의 네 귀퉁이에 반짝임(4틱마다 자리를 바꾼다) */
        int px0 = GX(a.plus_x) - 2, px1 = GX(a.plus_x + a.plus_w) + 2, py0 = GY(a.plus_y) - 2, py1 = GY(a.plus_y + a.plus_h) + 1;
        int ph2 = (b / 4) % 2;
        rgb_t tc = b < 8 ? PAPER : GOLD_HI;
        twinkle(p, ph2 ? px0 : px1, py0, tc);
        twinkle(p, ph2 ? px1 : px0, py1, tc);
        if (b < 8) { twinkle(p, ph2 ? px1 : px0, py0 - 3, ACC); twinkle(p, ph2 ? px0 : px1, py1 + 3, ACC); }
    }
#undef GX
#undef GY
}

/* ======== 5. 보스 격파 ======== */
void fxb_ko_draw(image_t *im, int e_ms, float fx, float fy)
{
    if (!im || e_ms < 0) return;
    px_t P = px_begin(im), *p = &P;
    int x0, y0, w, h;
    px_bounds(p, &x0, &y0, &w, &h);
    if (fxb_ko_flash(e_ms)) { px_rect(p, x0, y0, w, h, PAPER); return; }
    int k = e_ms / 50, km = k < 50 ? k : 50;           /* 2.5초 뒤로는 멈춘다 */
    int cx = fx >= 0.0f ? (int)((fx - (float)p->ox) / (float)p->s) : PX_GW / 2, cy = fy >= 0.0f ? (int)((fy - (float)p->oy) / (float)p->s) : 96;
    cx = clampi(cx, 20, PX_GW - 20);
    cy = clampi(cy, 60, PX_GH - 20);
    /* 금빛 쏟아짐(뒤), 초파리 자리에서 퍼지는 고리 셋과 점 알갱이 */
    shower(p, x0, x0 + w, 100, 0x6b0u, km - 1, 1);
    if (k >= 1 && k <= 2) px_disc(p, cx, cy, k == 1 ? 12 : 16, k == 1 ? PAPER : ACC, k == 1 ? ACC : ACC2);   /* 터진 알맹이 */
    for (int r = 0; r < 3; r++) {
        int a = k - r * 2;
        if (a >= 0 && a < 8) ring_w(p, cx, cy, 10 + a * 8, a < 4 ? 3.0f : 2.0f, r == 0 ? PAPER : (r == 1 ? ACC : ACC2));
    }
    fxb_burst(p, cx, cy, k - 1, ACC);
    fxb_burst(p, cx, cy, k - 3, PAPER);
    fxb_burst(p, cx - 40, cy - 20, k - 4, GOLD_HI);
    fxb_burst(p, cx + 42, cy - 26, k - 7, RB[1]);
    /* 큰 "격파!": 한 글자씩 박힌다 */
    fxb_word(p, PX_GW / 2, 10, "격파!", 4, km, (rgb_t){ 0xff, 0xf2, 0x9a }, ACC2);
}

/* ======== 4. 콤보 단계의 하늘 ========
 * 피버(주황 하늘), 이긴 판정(금빛, 무지개 고리), 1등 발표(막과 조명 줄기가 있는 밤 무대), 보스 격파(흰 장, 금빛)와 겹치지 않는 하늘 셋.
 * 바탕은 그림 크기가 바뀔 때만 그리고(ui/play_hd.c가 들고 있다), 움직이는 것은 바탕 위, 칸들 아래에 장마다 작게 그린다.
 * 화면 전체를 장마다 바꾸지 않는다: 움직이는 것은 별똥별, 가는 줄, 작은 구름, 전구뿐이다 */
int fxb_twinkle(int i, int k)
{
    if (k < 0) return 0;
    return ((k + (i * 3) % 5) / FXB_TWINKLE + i) % 2;   /* 별마다 0~4틱 어긋난다(첫 상태도 4틱 이상) */
}

int fxb_bulb(int i, int k)
{
    if (k < 0) return 0;
    return ((i - k / FXB_CHASE) % 3 + 3) % 3 == 0;
}

static const rgb_t NIGHT[8] = { { 0x0b, 0x10, 0x34 }, { 0x0e, 0x15, 0x3e }, { 0x11, 0x1a, 0x48 }, { 0x14, 0x20, 0x52 },
                                { 0x18, 0x26, 0x5c }, { 0x1c, 0x2c, 0x66 }, { 0x21, 0x33, 0x70 }, { 0x26, 0x3a, 0x7a } };
static const rgb_t FAST[6] = { { 0x16, 0x62, 0xd2 }, { 0x1c, 0x6e, 0xd8 }, { 0x22, 0x7c, 0xde }, { 0x28, 0x8a, 0xe4 },
                               { 0x2e, 0x98, 0xea }, { 0x34, 0xa4, 0xee } };
static const rgb_t NEON_BG[6] = { { 0x24, 0x0c, 0x4a }, { 0x20, 0x0e, 0x4c }, { 0x1c, 0x10, 0x4c }, { 0x18, 0x12, 0x4a },
                                  { 0x14, 0x13, 0x46 }, { 0x10, 0x14, 0x42 } };
static const rgb_t NEON_PINK = { 0xff, 0x4f, 0xd8 }, NEON_CYAN = { 0x3c, 0xf0, 0xff }, NEON_OFF = { 0x4a, 0x2a, 0x7a };
/* 바탕의 큰 원(ui/play_hd.c의 보통 하늘과 같은 자리): 밤에는 옅은 구름, 전광판에는 어두운 얼룩 */
static const int DISC[7][3] = { { 20, 20, 34 }, { 70, 150, 26 }, { 150, 40, 22 }, { 250, 30, 40 }, { 236, 130, 30 }, { 120, 100, 14 }, { 196, 150, 18 } };

/* 눈에 띄는 하늘 자리(위 띠, 두 칸 사이, 오른쪽 열 가장자리, 맨 밑)의 큰 별 */
static const int STAR[14][2] = { { 62, 2 }, { 76, 18 }, { 170, 4 }, { 188, 16 }, { 204, 3 }, { 218, 12 }, { 112, 60 },
                                 { 112, 104 }, { 222, 70 }, { 2, 80 }, { 2, 128 }, { 286, 122 }, { 148, 158 }, { 40, 158 } };

/* 틀 바깥의 밝은 테 한 줄(어두운 하늘에서 틀이 묻히지 않게) */
static void halo(px_t *p, const int (*f)[4], int n, rgb_t c)
{
    for (int i = 0; i < n; i++) {
        int x = f[i][0] - 1, y = f[i][1] - 1, w = f[i][2] + 2, h = f[i][3] + 2;
        px_rect(p, x, y, w, 1, c);
        px_rect(p, x, y + h - 1, w, 1, c);
        px_rect(p, x, y, 1, h, c);
        px_rect(p, x + w - 1, y, 1, h, c);
    }
}

void fxb_chase_backdrop(px_t *p, float danger, int tick, const int (*frames)[4], int n)
{
    int x0, y0, w, h;
    px_bounds(p, &x0, &y0, &w, &h);
    if (danger < 0.0f) danger = 0.0f;
    if (danger > 1.0f) danger = 1.0f;
    static const rgb_t TOP = { 0x16, 0x0c, 0x2c }, BOT = { 0x30, 0x0a, 0x1e }, HOT_TOP = { 0x3a, 0x06, 0x1a }, HOT_BOT = { 0x6a, 0x08, 0x14 };
    rgb_t band[8];
    for (int i = 0; i < 8; i++) {                            /* 위에서 아래로 남보라에서 검붉게, 위험할수록 붉게 */
        float u = (float)i / 7.0f;
        band[i] = hd_mix(hd_mix(TOP, BOT, u), hd_mix(HOT_TOP, HOT_BOT, u), danger * 0.8f);
    }
    px_bands(p, x0, y0, w, h, band, 8);
    /* 경고 빗금: 오른쪽 아래로 기운 옅은 줄이 3틱에 한 칸씩 흐른다. 바탕보다 조금 밝은 같은 빛이라 글자와 다투지 않는다 */
    int shift = (tick / 3) % 18;
    for (int y = y0; y < y0 + h; y++) {
        int bi = (y - y0) * 8 / (h > 0 ? h : 1);
        rgb_t c = hd_mix(band[bi < 0 ? 0 : (bi > 7 ? 7 : bi)], (rgb_t){ 0x9a, 0x2a, 0x4a }, 0.10f + 0.06f * danger);
        for (int x = x0 + ((y + shift) % 18); x < x0 + w; x += 18) px_rect(p, x, y, 4, 1, c);
    }
    if (frames) halo(p, frames, n, hd_mix((rgb_t){ 0x8c, 0x6a, 0xb4 }, (rgb_t){ 0xff, 0x6a, 0x6a }, danger));
}

int fxb_combo_sky_base(px_t *p, int kind, const int (*frames)[4], int n)
{
    int x0, y0, w, h;
    px_bounds(p, &x0, &y0, &w, &h);
    if (kind == FXB_SKY_NIGHT) {
        px_bands(p, x0, y0, w, h, NIGHT, 8);
        for (int k = 0; k < 7; k++) px_disc(p, DISC[k][0], DISC[k][1], DISC[k][2], hd_mix(NIGHT[k % 8], (rgb_t){ 0x5a, 0x6e, 0xb4 }, 0.16f),
                                            hd_mix(NIGHT[k % 8], (rgb_t){ 0x5a, 0x6e, 0xb4 }, 0.16f));
        for (int i = 0; i < 260; i++) {                  /* 잔별: 한 칸 점, 흰빛, 옅은 파랑, 옅은 노랑 */
            uint32_t q = hsh((uint32_t)i, 0x5a17u);
            int x = x0 + (int)(q % (uint32_t)w), y = y0 + (int)((q >> 12) % (uint32_t)h);
            rgb_t c = (q >> 24) % 3 == 0 ? (rgb_t){ 0xc8, 0xd8, 0xff } : ((q >> 24) % 3 == 1 ? (rgb_t){ 0xff, 0xf0, 0xc0 } : (rgb_t){ 0x9a, 0xa8, 0xe0 });
            px_dot(p, x, y, c);
        }
        px_disc(p, 68, 10, 6, (rgb_t){ 0xff, 0xf6, 0xd2 }, (rgb_t){ 0xd8, 0xd0, 0xb0 });   /* 둥근 달(구멍 둘): 조작 키와 시간 판 사이 */
        px_rect(p, 65, 8, 2, 2, (rgb_t){ 0xe6, 0xdc, 0xb8 });
        px_rect(p, 69, 12, 3, 2, (rgb_t){ 0xe6, 0xdc, 0xb8 });
        halo(p, frames, n, (rgb_t){ 0x8c, 0x9c, 0xe0 });
        return 1;
    }
    if (kind == FXB_SKY_SPEED) {
        px_bands(p, x0, y0, w, h, FAST, 6);
        for (int i = 0; i < 40; i++) {                   /* 멈춰 있어도 달리는 느낌: 옅고 긴 가로줄 */
            uint32_t q = hsh((uint32_t)i, 0x5eedu);
            int y = y0 + (int)(q % (uint32_t)h), x = x0 + (int)((q >> 10) % (uint32_t)w), l = 30 + (int)((q >> 20) % 60);
            px_rect(p, x, y, l, 1, hd_mix(FAST[clampi((y - y0) * 6 / (h > 0 ? h : 1), 0, 5)], PAPER, 0.22f));
        }
        return 1;
    }
    if (kind == FXB_SKY_NEON) {
        px_bands(p, x0, y0, w, h, NEON_BG, 6);
        for (int k = 0; k < 7; k++) px_disc(p, DISC[k][0], DISC[k][1], DISC[k][2], hd_mix(NEON_BG[k % 6], (rgb_t){ 0x6a, 0x2a, 0xa8 }, 0.22f),
                                            hd_mix(NEON_BG[k % 6], (rgb_t){ 0x6a, 0x2a, 0xa8 }, 0.22f));
        halo(p, frames, n, (rgb_t){ 0xa8, 0x8c, 0xe8 });
        return 1;
    }
    return 0;
}

/* 별똥별: 머리(테 안의 2x2 흰빛)에서 오른쪽 위로 꼬리(한 마디 4칸에 1칸 오른다) */
static void meteor(px_t *p, int hx, int hy, int len)
{
    static const rgb_t tail[4] = { { 0xff, 0xff, 0xff }, { 0xd4, 0xe4, 0xff }, { 0x8c, 0xa6, 0xec }, { 0x4a, 0x5c, 0xa8 } };
    for (int s = len - 1; s >= 1; s--) {
        int t = clampi(s * 4 / len, 0, 3);
        px_rect(p, hx + s * 4, hy - s, 4, 1, tail[t]);
        if (s < len / 2) px_rect(p, hx + s * 4, hy - s + 1, 4, 1, tail[clampi(t + 1, 0, 3)]);
    }
    px_rect(p, hx - 1, hy - 1, 4, 4, (rgb_t){ 0xc8, 0xd8, 0xff });
    px_rect(p, hx, hy, 2, 2, PAPER);
}

/* 전구 줄 하나: (x, y)부터 n칸(horiz이면 가로), dir 방향으로 5칸 간격. 번호는 base부터, 다음 번호를 돌려준다 */
static int bulbs(px_t *p, int x, int y, int n, int horiz, int dir, int base, int k, rgb_t on)
{
    int m = 0;
    for (int s = 0; s < n; s += 5, m++) {
        int bx = horiz ? x + dir * s : x, by = horiz ? y : y + dir * s;
        if (fxb_bulb(base + m, k)) {
            px_blend(p, bx - 1, by - 1, 4, 4, on, 0.35f);
            px_rect(p, bx, by, 2, 2, on);
            px_dot(p, bx, by, PAPER);
        } else px_rect(p, bx, by, 2, 2, NEON_OFF);
    }
    return base + m;
}

/* 네모 둘레를 시계 방향으로: 위(오른쪽으로), 오른쪽(아래로), 아래(왼쪽으로), 왼쪽(위로) */
static void marquee(px_t *p, int x, int y, int w, int h, int k, rgb_t on)
{
    int i = bulbs(p, x, y, w, 1, 1, 0, k, on);
    i = bulbs(p, x + w, y, h, 0, 1, i, k, on);
    i = bulbs(p, x + w, y + h, w, 1, -1, i, k, on);
    bulbs(p, x, y + h, h, 0, -1, i, k, on);
}

void fxb_combo_sky_fx(px_t *p, int kind, int k, const int panes[2][4])
{
    if (k < 0) return;
    if (kind == FXB_SKY_NIGHT) {
        for (int i = 0; i < 14; i++) {                   /* 큰 별: 8틱마다 작은 점과 십자를 오간다 */
            int x = STAR[i][0], y = STAR[i][1];
            rgb_t c = i % 3 ? PAPER : (rgb_t){ 0xff, 0xf0, 0xb8 };
            if (fxb_twinkle(i, k)) {
                px_rect(p, x - 2, y, 5, 1, hd_mix(c, NIGHT[3], 0.4f));
                px_rect(p, x, y - 2, 1, 5, hd_mix(c, NIGHT[3], 0.4f));
                px_rect(p, x - 1, y, 3, 1, c);
                px_rect(p, x, y - 1, 1, 3, c);
            } else px_dot(p, x, y, hd_mix(c, NIGHT[3], 0.3f));
        }
        /* 별똥별 넷: 갈래마다 24틱에 한 번, 16틱 동안 한 틱에 왼쪽 아래로 (8, 2)칸. 위 띠의 빈 하늘(시간 판 왼쪽, 점수 딱지와
         * 시프봇 사이)과 오른쪽 열을 지나게 출발점을 둔다. 칸과 판 뒤로는 숨는다 */
        static const int SX[4] = { 240, 150, 262, 296 }, SY[4] = { -10, -12, -4, 26 };
        for (int j = 0; j < 4; j++) {
            int a = k + 24 - j * 6, n = a / 24;
            a %= 24;
            if (a >= 16) continue;
            uint32_t q = hsh((uint32_t)j, (uint32_t)n);
            meteor(p, SX[j] + (int)(q % 24) - a * 8, SY[j] + (int)((q >> 8) % 6) + a * 2, a < 3 ? 4 + a * 3 : 14);
        }
        return;
    }
    if (kind == FXB_SKY_SPEED) {
        int x0, y0, w, h;
        px_bounds(p, &x0, &y0, &w, &h);
        int span = w + 160;
        for (int i = 0; i < 4; i++) {                    /* 작은 구름: 한 틱에 4~5칸 */
            static const int CY[4] = { -2, 8, 148, 34 };
            uint32_t q = hsh((uint32_t)i, 0xc10du);
            int v = 4 + i % 2, cw = 24 + (int)(q % 12), x = x0 + w + 20 - (int)(((uint32_t)k * (uint32_t)v + q) % (uint32_t)span);
            px_cloud(p, x, CY[i], cw, PAPER, (rgb_t){ 0xd6, 0xee, 0xff }, (rgb_t){ 0xb4, 0xdc, 0xfa });
        }
        /* 속도선 쉰여섯: 세 줄에 하나꼴로 화면 높이를 고르게 채운다(칸과 판 사이로 보이는 하늘마다 지나가게). 한 틱에 12~19칸,
         * 앞은 희고(넷에 하나는 두 줄 굵기) 뒤로 옅어진다 */
        for (int i = 0; i < 56; i++) {
            uint32_t q = hsh((uint32_t)i, 0x115eu);
            int y = (i * 23 + 1) % PX_GH, v = 12 + (int)(q % 8), l = 40 + (int)((q >> 8) % 60);
            int x = x0 + w + 40 - (int)(((uint32_t)k * (uint32_t)v + (q >> 4)) % (uint32_t)(span + 60)), th = i % 4 == 0 ? 2 : 1;
            px_rect(p, x, y, l / 2, th, PAPER);
            px_rect(p, x + l / 2, y, l / 4, th, (rgb_t){ 0xc8, 0xe8, 0xff });
            px_rect(p, x + l / 2 + l / 4, y, l - l / 2 - l / 4, 1, (rgb_t){ 0x86, 0xc4, 0xf6 });
        }
        return;
    }
    if (kind == FXB_SKY_NEON) {
        marquee(p, 0, 0, PX_GW - 2, PX_GH - 2, k, NEON_PINK);             /* 화면 가장자리 */
        /* 두 칸을 한 둘레로 감싸고, 두 칸 사이에 한 줄 */
        int x = panes[0][0] - 3, y = panes[0][1] - 3, r = panes[1][0] + panes[1][2] + 1, b = panes[0][1] + panes[0][3] + 1;
        marquee(p, x, y, r - x, b - y, k, NEON_CYAN);
        int mid = (panes[0][0] + panes[0][2] + panes[1][0]) / 2 - 1;
        bulbs(p, mid, y + 5, b - y - 5, 0, 1, 1, k, NEON_CYAN);
    }
}
