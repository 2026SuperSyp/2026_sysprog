/* brain_fx.c : 미니게임 진행 화면의 뇌 연출. 무엇이 보이는지는 brain_fx.h에 있다.
 *
 * 때 맞춤. 서버는 틱마다 그 틱에 초파리를 움직인 반응(rate)과 그 틱에 넣은 자극(stim)을 같은 화면 메시지에 싣는다.
 * 자극에 대한 반응은 빨라야 다음 틱이라 한 번의 "보고 -> 움직임"은 두 틱 이상에 걸친다.
 *   자극이 오른 틱 k     감각 빛이 초파리에서 뇌 쪽으로 반쯤 올라간다
 *   반응이 오른 틱       감각 빛이 뇌에 닿고, 같은 장에서 명령 빛이 선 전체를 채운다. 맨 앞 알갱이는 이미 초파리에 닿아 있다.
 *                       초파리도 이 장에서 움직인다. 빛이 한참 걸려 닿으면 몸이 먼저 움직인 것처럼 보여서 이렇게 했다
 *   그 뒤 세 틱         뒤의 알갱이들이 하나씩 초파리 쪽으로 빨려 들어가고, 닿은 자리(초파리 윤곽 또는 칸의 틀)가 잦아든다
 * 반응이 이어지는 동안(걷기, 방향)은 그 가닥의 속심이 그 색으로 은은하게 켜져 있다. 알갱이를 틱마다 흘리지 않는 것은
 * 터미널로 보내는 양 때문이다(바뀐 곳만 보내므로 선 위의 칸이 틱마다 바뀌면 선 전체를 다시 보낸다).
 *
 * 정직하게 보이는 것과 도식인 것. 뇌의 윤곽과 집단의 자리는 실제 뉴런의 자리(앞에서 본 모습)이고 발화는 서버가 보낸 뇌 지도
 * 그대로다(진짜 뇌일 때만 온다. 가짜 뇌에서는 집단의 점만 값대로 켠다). 뇌 칸 안에서 집단의 자리로부터 아래 배선 줄로
 * 내려가는 선과 칸 밖의 광섬유는 도식이다: 명령 뉴런이 목을 지나 몸으로 내려간다는 방향만 맞다.
 *
 * 그리는 것은 모두 격자 칸(ui/arcade.h)이다. 상태는 하나뿐이다(그리는 스레드). */
#include "ui/brain_fx.h"
#include "brain.h"
#include "brain/brain_host.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ui/brain3d.h"
#include "ui/brain_spots.h"

static const rgb_t INK = { 0x1c, 0x16, 0x30 }, PAPER = { 0xff, 0xff, 0xff }, METAL = { 0xc4, 0xc8, 0xdc },
                   METAL_D = { 0x70, 0x74, 0x94 }, REST = { 0x5c, 0x4a, 0xb0 }, REST_HI = { 0xa4, 0x90, 0xf8 },
                   PANEL_BG = { 0x12, 0x14, 0x22 },
                   ZAP = { 0xc8, 0xf8, 0xff };   /* 받는 쪽에 닿은 빛: 종류와 상관없는 한 색(초파리 칸 틀의 빨강은 초파리 득점이다) */

static rgb_t mixc(rgb_t a, rgb_t b, float k)
{
    if (k < 0.0f) k = 0.0f;
    if (k > 1.0f) k = 1.0f;
    return (rgb_t){ (uint8_t)((float)a.r + (float)(b.r - a.r) * k + 0.5f), (uint8_t)((float)a.g + (float)(b.g - a.g) * k + 0.5f),
                    (uint8_t)((float)a.b + (float)(b.b - a.b) * k + 0.5f) };
}
static rgb_t darkc(rgb_t c, float k) { return mixc(c, (rgb_t){ 0, 0, 0 }, k); }

/* ---- 신호의 종류 ----
 * 감각은 차가운 색, 명령은 따뜻한 색. 옆의 주석은 그 집단의 뉴런이다(brain/brain_groups.h의 집단 표) */
static const struct { const char *name; rgb_t col; } KIND[BFX_KINDS] = {
    { "다가옴", { 0x3c, 0xec, 0xff } },          /* LC4, LPLC2 */
    { "물체", { 0xa8, 0x96, 0xff } },            /* LC9 */
    { "맛", { 0x6c, 0xff, 0xc4 } },              /* 맛 감각 뉴런(단맛, 쓴맛, 짠맛, 물) */
    { "달아남", { 0xff, 0x46, 0x5a } },          /* 거대 섬유 DNp01 */
    { "방향", { 0xff, 0xd8, 0x2a } },            /* DNa02, DNa01 */
    { "걷기", { 0x8c, 0xe8, 0x3c } },            /* DNp09 */
    { "먹기", { 0xff, 0x7c, 0xd0 } },            /* 주둥이를 내미는 운동 뉴런 MN9 */
};

int brain_fx_kind(int group)
{
    switch (group) {
    case BR_LOOM_L: case BR_LOOM_R: return BFX_LOOM;
    case BR_OBJECT_L: case BR_OBJECT_R: return BFX_OBJECT;
    case BR_SUGAR: case BR_BITTER: case BR_SALT: case BR_WATER: return BFX_TASTE;
    case BR_ESCAPE: return BFX_ESCAPE;
    case BR_TURN_L: case BR_TURN_R: case BR_STEER_L: case BR_STEER_R: return BFX_TURN;
    case BR_WALK_L: case BR_WALK_R: return BFX_WALK;
    case BR_FEED: return BFX_FEED;
    default: return -1;
    }
}

rgb_t brain_fx_color(int kind) { return kind >= 0 && kind < BFX_KINDS ? KIND[kind].col : PAPER; }
const char *brain_fx_name(int kind) { return kind >= 0 && kind < BFX_KINDS ? KIND[kind].name : ""; }

/* ---- 뇌 지도의 칸과 윤곽 ---- */
#define MW BRAIN_MAP_W
#define MH BRAIN_MAP_H

int brain_fx_cell(int px, int py, int *cx, int *cy)
{
    if (px < 0 || px > 255 || py < 0 || py >= 255) return 0;          /* 세로 255는 위치를 모르는 뉴런 */
    int x = px * (MW - 1) / 255, y = py * (MW - 1) / 255;             /* brain/brain_real.c의 load_map과 같은 식 */
    if (y >= MH) return 0;
    *cx = x;
    *cy = y;
    return 1;
}

/* 칸마다 0 밖, 1~3 빽빽한 정도(셋으로 나눈 순위), 4 윤곽 */
static uint8_t sil[MH][MW];
static int sil_done;

static void shape_init(void)
{
    sil_done = 1;
    int h;
    const uint8_t *front = brain_art_front(&h);
    static int cnt[MH][MW];
    memset(cnt, 0, sizeof cnt);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < 256; x++) {
            int cx, cy;
            if (front[y * 256 + x] && brain_fx_cell(x, y, &cx, &cy)) cnt[cy][cx] += front[y * 256 + x];
        }
    /* 뉴런이 열둘이 안 되는 칸은 밖으로 본다(떨어져 나온 몇 개가 윤곽을 흐리지 않게) */
    static int vals[MW * MH];
    int nv = 0;
    for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++) if (cnt[y][x] >= 12) vals[nv++] = cnt[y][x];
    if (nv == 0) return;
    for (int i = 1; i < nv; i++) { int v = vals[i], j = i; while (j > 0 && vals[j - 1] > v) { vals[j] = vals[j - 1]; j--; } vals[j] = v; }
    int t1 = vals[nv / 3], t2 = vals[2 * nv / 3];
    for (int y = 0; y < MH; y++)
        for (int x = 0; x < MW; x++) sil[y][x] = cnt[y][x] < 12 ? 0 : (cnt[y][x] < t1 ? 1 : (cnt[y][x] < t2 ? 2 : 3));
    static const int D[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
    for (int y = 0; y < MH; y++)
        for (int x = 0; x < MW; x++) {
            if (!sil[y][x]) continue;
            for (int d = 0; d < 4; d++) {
                int nx = x + D[d][0], ny = y + D[d][1];
                if (nx < 0 || ny < 0 || nx >= MW || ny >= MH || !sil[ny][nx]) { sil[y][x] = 4; break; }
            }
        }
}

int brain_fx_inside(int cx, int cy)
{
    if (!sil_done) shape_init();
    return cx >= 0 && cy >= 0 && cx < MW && cy < MH && sil[cy][cx] != 0;
}

/* ---- 초파리 찾기 ----
 * 스테이지가 그린 초파리(ui/assets/fly_*.spr)는 겹눈 두 덩어리가 같은 높이에 6칸 떨어져 나란히 있다. 맞은 모습만 눈이 어둡다
 * (CX_MAROON). 한 색의 칸을 이어진 덩어리로 묶고, 크기가 비슷하고 높이가 같고 덩어리 너비의 1.2~3.5배 떨어진 둘을 찾는다.
 * 겹눈 색이 칸에 너무 많으면(초파리의 눈으로 보는 1인칭 화면, 보스전 1페이즈의 초파리 추격) 찾지 않는다 */
#define EYE_MAX 400

static int find_pair(const canvas_t *c, color_t eye, float *ox, float *oy)
{
    static uint8_t seen[PANE_W * PANE_H];
    static int16_t qx[PANE_W * PANE_H], qy[PANE_W * PANE_H];
    struct { int n, w; float cx, cy; } comp[24];
    int nc = 0;
    memset(seen, 0, sizeof seen);
    for (int y = 0; y < PANE_H; y++)
        for (int x = 0; x < PANE_W; x++) {
            int i = y * PANE_W + x;
            if (c->px[i] != eye || seen[i]) continue;
            int qh = 0, qt = 0, n = 0, x0 = x, x1 = x, y0 = y, y1 = y;
            float sx = 0.0f, sy = 0.0f;
            seen[i] = 1; qx[qt] = (int16_t)x; qy[qt] = (int16_t)y; qt++;
            while (qh < qt) {
                int px = qx[qh], py = qy[qh];
                qh++;
                n++; sx += (float)px; sy += (float)py;
                if (px < x0) x0 = px;
                if (px > x1) x1 = px;
                if (py < y0) y0 = py;
                if (py > y1) y1 = py;
                static const int D[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
                for (int d = 0; d < 4; d++) {
                    int nx = px + D[d][0], ny = py + D[d][1];
                    if (nx < 0 || ny < 0 || nx >= PANE_W || ny >= PANE_H) continue;
                    int k = ny * PANE_W + nx;
                    if (c->px[k] == eye && !seen[k]) { seen[k] = 1; qx[qt] = (int16_t)nx; qy[qt] = (int16_t)ny; qt++; }
                }
            }
            if (nc < 24 && n >= 6 && n <= 80 && x1 - x0 < 10 && y1 - y0 < 10) {
                comp[nc].n = n; comp[nc].w = x1 - x0 + 1; comp[nc].cx = sx / (float)n; comp[nc].cy = sy / (float)n;
                nc++;
            }
        }
    float best = 1e9f;
    int bi = -1, bj = -1;
    for (int i = 0; i < nc; i++)
        for (int j = i + 1; j < nc; j++) {
            float dy = fabsf(comp[i].cy - comp[j].cy), dx = fabsf(comp[i].cx - comp[j].cx), w = 0.5f * (float)(comp[i].w + comp[j].w);
            int big = comp[i].n > comp[j].n ? comp[i].n : comp[j].n, small = comp[i].n < comp[j].n ? comp[i].n : comp[j].n;
            if (dy > 1.5f || dx < 1.2f * w || dx > 3.5f * w || big > 2 * small) continue;
            float score = dy + fabsf(dx - 1.5f * w) * 0.3f;
            if (score < best) { best = score; bi = i; bj = j; }
        }
    if (bi < 0) return 0;
    float w = 0.5f * (float)(comp[bi].w + comp[bj].w);
    *ox = 0.5f * (comp[bi].cx + comp[bj].cx);
    *oy = 0.5f * (comp[bi].cy + comp[bj].cy) + 0.5f * w;              /* 눈 아래가 머리와 가슴이다 */
    return 1;
}

int brain_fx_find_fly(const canvas_t *c, int *x, int *y)
{
    if (!c || c->w != PANE_W || c->h != PANE_H) return 0;
    int red = 0, dark = 0;
    for (int i = 0; i < PANE_W * PANE_H; i++) { red += c->px[i] == C_FLY_EYE; dark += c->px[i] == CX_MAROON; }
    if (red > EYE_MAX || dark > EYE_MAX) return 0;
    float fx, fy;
    if (!(red >= 12 && find_pair(c, C_FLY_EYE, &fx, &fy)) && !(dark >= 12 && find_pair(c, CX_MAROON, &fx, &fy))) return 0;
    *x = (int)lroundf(fx);
    *y = (int)lroundf(fy);
    return 1;
}

/* ---- 띠에 올릴 종류 ---- */
int brain_fx_pick(const float *busy, const int *seen, int max, int *out)
{
    int pick[BFX_KINDS] = { 0 }, n = 0, n_cmd = 0;
    for (int k = BFX_SENSES; k < BFX_KINDS; k++) n_cmd += seen[k] != 0;
    int keep = n_cmd < 2 ? n_cmd : 2;                     /* 명령에 남겨 둘 줄 */
    int max_in = n_cmd >= 3 ? 1 : 2;
    if (max_in > max - keep) max_in = max - keep;
    for (int pass = 0; pass < 2; pass++) {
        int lo = pass ? BFX_SENSES : 0, hi = pass ? BFX_KINDS : BFX_SENSES, lim = pass ? max : max_in;
        for (;;) {
            int best = -1;
            for (int k = lo; k < hi; k++)
                if (seen[k] && !pick[k] && (best < 0 || busy[k] > busy[best])) best = k;
            if (best < 0 || n >= lim) break;
            pick[best] = 1;
            n++;
        }
    }
    n = 0;
    for (int k = 0; k < BFX_KINDS; k++) if (pick[k]) out[n++] = k;
    return n;
}

/* ---- 틱마다의 기록 ---- */
#define HIST       160           /* 틱. 띠(3틱에 한 칸, 47칸까지)를 채울 만큼 */
#define CMD_ON     0.49f         /* 명령: 이 값을 넘어서는 틱이 한 번의 발화다. 스테이지가 읽는 brain_fired의 기준(0.5)에 맞추되
                                    화면 메시지의 반응은 0~255로 실려 오므로(0.5가 127이 될 수 있다) 조금 낮게 */
#define SENSE_ON   0.10f         /* 감각: 다가오는 것은 서서히 오르므로 낮게 잡는다 */
#define GLOW_ON    0.30f         /* 이 값 이상이 이어지면 그 가닥의 속심이 켜져 있다 */
#define GLOW_OFF   0.15f
#define HOLD_TICKS 6             /* 초파리를 못 찾아도 마지막 자리를 이만큼 쓴다(맞은 순간의 깜빡임) */

static struct {
    int tick, n, round, n_ticks;
    float v[HIST][BFX_KINDS];    /* 종류별 값(0~1): 감각은 자극, 명령은 반응. 종류 안의 집단 가운데 가장 큰 것 */
    float g[HIST][BRAIN_GROUP_COUNT];      /* 집단별 값(감각 집단은 자극, 나머지는 반응) */
    uint8_t burst[HIST][BFX_KINDS];
    uint8_t found[HIST], moved[HIST];
    int16_t x[HIST], y[HIST];
    int seen[BFX_KINDS];
    float busy[BFX_KINDS];       /* 최근 5초쯤 0.2를 넘은 틱 수와 발화(하나에 6), 틱마다 1%씩 잊는다 */
    int glow[2];                 /* 가닥마다 지금 켜져 있는 종류(-1이면 꺼짐). 0: 명령, 1: 감각 */
    int hx, hy, hold;
    color_t fly[PANE_W * PANE_H];          /* 이번 틱의 초파리 칸(초파리 윤곽과 선이 지나갈 바탕을 본다) */
    color_t bgc;                 /* 그 칸에서 가장 많은 색(바탕) */
    int has_fly;
    int cause_k, cause_at;       /* 떠 있는 원인 한 줄의 종류(-1이면 없음)와 띄운 틱 */
    float heat[BRAIN_MAP_W * BRAIN_MAP_H];   /* 되찾은 칸의 값(서버의 버림하기 전 값) */
    int map_tick;                /* 지난번 받은 지도의 틱. -1이면 이번 판에 받은 지도가 없다 */
    float fire_rate;             /* 이번 틱의 발화를 초당으로 바꾼 것 */
    int cause_last[BFX_KINDS];   /* 종류마다 마지막으로 원인 한 줄을 띄운 틱 */
} S = { .tick = -1, .glow = { -1, -1 }, .cause_k = -1 };

#define CAUSE_TICKS 12           /* 원인 한 줄을 두는 틱(0.6초) */
#define CAUSE_GAP   20           /* 같은 행동의 원인 한 줄은 이만큼(1초)에 한 번 */

static int slot(int age) { return age >= 0 && age < S.n ? ((S.tick - age) % HIST + HIST) % HIST : -1; }
static float val(int age, int k) { int s = slot(age); return s < 0 ? 0.0f : S.v[s][k]; }

static int age_of(int kind, int max_age)
{
    for (int a = 0; a <= max_age; a++) {
        int s = slot(a);
        if (s < 0) return -1;
        if (S.burst[s][kind]) return a;
    }
    return -1;
}

int brain_fx_burst_age(int kind) { return kind >= 0 && kind < BFX_KINDS ? age_of(kind, HIST - 1) : -1; }

void brain_fx_reset(void)
{
    S.tick = -1;
    S.n = 0;
    memset(S.seen, 0, sizeof S.seen);
    memset(S.busy, 0, sizeof S.busy);
    S.glow[0] = S.glow[1] = -1;
    S.hold = HOLD_TICKS + 1;
    S.has_fly = 0;
    S.cause_k = -1;
    S.map_tick = -1;
    memset(S.heat, 0, sizeof S.heat);
    for (int k = 0; k < BFX_KINDS; k++) S.cause_last[k] = -CAUSE_GAP;
}

int brain_fx_fire_rate(float *per_sec)
{
    if (S.map_tick < 0 || S.n == 0) return 0;
    *per_sec = S.fire_rate;
    return 1;
}

#define B_AROUSAL_HALF 1000.0     /* 서버의 각성(brain/brain_real.c): 이번 틱의 발화 수 s를 s / (s + 1000)으로 */
/* 각성 값(0~255로 버림해 온 것을 255로 나눈 것)이 뜻하는 이번 틱의 발화 수의 범위 [lo, hi) */
static void arousal_span(float r, double *lo, double *hi)
{
    long b = lroundf(r * 255.0f);
    double f0 = (double)b / 255.0, f1 = (double)(b + 1) / 255.0;
    *lo = f0 >= 1.0 ? 1e9 : B_AROUSAL_HALF * f0 / (1.0 - f0);
    *hi = f1 >= 1.0 ? 1e9 : B_AROUSAL_HALF * f1 / (1.0 - f1);
}

/* 받은 뇌 지도에서 이번 틱의 발화 수를 되찾는다. 서버(brain/brain_real.c)는 틱마다 칸의 값을 절반으로 줄이고 그 틱에 그
 * 칸에서 발화한 횟수(정수)를 더한다. 화면 메시지에는 그 값을 4배 해서 버림한 것(0~255, core/frame.c)이 온다. 칸마다 지난
 * 값을 들고 있으면, 버림의 폭(0.25)이 발화 한 번(1)보다 작아서 이번 틱에 더해진 정수가 하나로 정해진다: 지난 틱의 지도를
 * 받았으면 정확하다. 판은 0에서 시작한다(brain_real_reset이 지도를 지운다).
 * 정확하지 않은 때: 그리는 쪽이 늦어 틱을 건너뛰었으면 그 사이가 고르다고 보고 나눈다(다음 틱부터 다시 정확하다). 칸의 값이
 * 63.75(255)에 닿으면 그 칸은 덜 센다(진짜 뇌에서 뉴런이 빽빽한 칸은 자주 닿는다). 그래서 뇌 전체의 이번 틱 발화 수를 담은
 * 각성 값(arousal_span)의 범위에 맞춘다 */
static void fire_rate_step(const hud_t *h, int tick)
{
    const brain_map_t *m = h->brain_map;
    if (!m || m->w != MW || m->h != MH || !m->heat) return;
    int k = S.map_tick < 0 ? tick + 1 : tick - S.map_tick;
    if (k < 1) k = 1;
    int exact = k == 1 || (S.map_tick < 0 && tick == 0);
    double spikes = 0.0, decay = ldexp(1.0, -(k > 30 ? 30 : k)), share = 2.0 * (1.0 - decay);   /* 1 + 1/2 + ... (k개) */
    for (int i = 0; i < MW * MH; i++) {
        float q = m->heat[i], was = (float)(decay * S.heat[i]);
        if (exact) {
            long add = lroundf(q + 0.125f - was);           /* q <= was + add < q + 0.25 인 정수 */
            if (add < 0) add = 0;
            S.heat[i] = was + (float)add;
            spikes += (double)add;
        } else {
            float now = q > 0.0f ? q + 0.125f : (was < 0.25f ? was : 0.125f);
            if (now > was) spikes += (double)(now - was) / share;
            S.heat[i] = now;
        }
    }
    /* 지도로 센 것을 각성이 뜻하는 범위에 맞춘다. 지도가 정확하면(넘친 칸이 없고 지난 틱을 받았으면) 범위 안에 있다.
     * 넘친 칸이 있거나 틱을 건너뛰어 범위를 벗어나면 범위의 가운데를 쓴다(1,800번 근처에서 +-15번) */
    if (h->brain_rate) {
        double lo, hi;
        arousal_span(h->brain_rate[BR_AROUSAL], &lo, &hi);
        if (hi < 1e9 && (spikes < lo - 0.5 || spikes > hi + 0.5)) spikes = 0.5 * (lo + hi);
    }
    S.fire_rate = (float)(spikes * (h->fast ? 100.0 : 20.0));   /* 한 틱: 뇌의 50ms, 빨리 감을 때 화면의 10ms */
    S.map_tick = tick;
}

int brain_fx_cause(int *age)
{
    int a = S.cause_k >= 0 && S.n > 0 ? S.tick - S.cause_at : -1;
    if (a < 0 || a >= CAUSE_TICKS) return -1;
    if (age) *age = a;
    return S.cause_k;
}

/* 명령 종류마다 반응을 읽는 뉴런과 그것이 일으키는 행동(brain/brain_groups.h의 집단 표, README C-8). 방향은 DNa02(BR_STEER)와
 * DNa02, DNa01(BR_TURN)의 두 집단이 있고 둘 다 DNa02를 읽는다 */
const char *brain_fx_neuron(int kind)
{
    static const char *const N[BFX_KINDS] = { [BFX_ESCAPE] = "DNp01", [BFX_TURN] = "DNa02", [BFX_WALK] = "DNp09", [BFX_FEED] = "MN9" };
    return kind >= 0 && kind < BFX_KINDS && N[kind] ? N[kind] : "";
}

const char *brain_fx_act(int kind)
{
    static const char *const A[BFX_KINDS] = { [BFX_ESCAPE] = "도약", [BFX_TURN] = "방향 전환", [BFX_WALK] = "걷기", [BFX_FEED] = "먹기" };
    return kind >= 0 && kind < BFX_KINDS && A[kind] ? A[kind] : "";
}

static int sense_group(int g) { int k = brain_fx_kind(g); return k >= 0 && k < BFX_SENSES; }

void brain_fx_step(const hud_t *h, const canvas_t *fly)
{
    if (!h) return;
    /* 판의 길이를 모르는 화면(카운트다운)은 아직 판이 시작하지 않았다: 지난 판의 기록을 지워 선과 뇌 칸이 빈 초파리 칸에
     * 먼저 뜨지 않게 한다(첫 판처럼, 진행 화면의 첫 장에 다른 것과 함께 나타난다) */
    if (h->n_ticks <= 0) { if (S.n) brain_fx_reset(); return; }
    int tick = h->n_ticks - 1 - h->ticks_left;
    if (tick < 0) tick = 0;
    if (S.tick >= 0 && tick == S.tick && h->round == S.round) return;
    if (S.tick < 0 || tick < S.tick || h->round != S.round || h->n_ticks != S.n_ticks) brain_fx_reset();
    /* 그리는 쪽이 늦어 틱을 건너뛰었으면 건너뛴 틱은 앞 틱의 값으로 채운다(발화와 움직임은 없던 것으로) */
    int prev = slot(0);
    for (int t = S.tick + 1; S.tick >= 0 && prev >= 0 && t < tick; t++) {
        S.tick = t;
        if (S.n < HIST) S.n++;
        int q = slot(0);
        memcpy(S.v[q], S.v[prev], sizeof S.v[q]);
        memcpy(S.g[q], S.g[prev], sizeof S.g[q]);
        memset(S.burst[q], 0, sizeof S.burst[q]);
        S.found[q] = S.found[prev]; S.x[q] = S.x[prev]; S.y[q] = S.y[prev]; S.moved[q] = 0;
        prev = q;
    }
    S.tick = tick;
    S.round = h->round;
    S.n_ticks = h->n_ticks;
    fire_rate_step(h, tick);
    if (S.n < HIST) S.n++;
    int s = slot(0);
    static const float zero[BRAIN_GROUP_COUNT];
    const float *stim = h->brain_stim ? h->brain_stim : zero, *rate = h->brain_rate ? h->brain_rate : zero;
    for (int g = 0; g < BRAIN_GROUP_COUNT; g++) S.g[s][g] = sense_group(g) ? stim[g] : rate[g];
    for (int k = 0; k < BFX_KINDS; k++) S.v[s][k] = 0.0f;
    for (int g = 0; g < BRAIN_GROUP_COUNT; g++) {
        int k = brain_fx_kind(g);
        if (k >= 0 && S.g[s][g] > S.v[s][k]) S.v[s][k] = S.g[s][g];
    }
    memset(S.burst[s], 0, sizeof S.burst[s]);
    for (int k = 0; k < BFX_KINDS; k++) {               /* 달아남이 먼저다: 같은 틱에 함께 넘으면 달아남으로 묶인다 */
        float v = S.v[s][k], on = k < BFX_SENSES ? SENSE_ON : CMD_ON;
        S.busy[k] *= 0.99f;
        if (v > 0.2f) { S.seen[k] = 1; S.busy[k] += 1.0f; }
        if (v < on || val(1, k) >= on || age_of(k, 4) >= 0) continue;
        int grouped = 0;
        for (int o = BFX_SENSES; k >= BFX_SENSES && o < BFX_KINDS && !grouped; o++) grouped = o != k && age_of(o, 3) >= 0;
        if (!grouped) { S.burst[s][k] = 1; S.busy[k] += 6.0f; }   /* 발화는 띠에 올릴 종류를 고를 때 더 친다 */
    }
    /* 원인 한 줄: 명령이 기준(스테이지가 행동을 일으키는 brain_fired의 기준)을 넘은 틱. 한 줄이 떠 있는 동안은 기다리고,
     * 같은 행동은 CAUSE_GAP에 한 번(번쩍임이 초당 2번을 넘지 않는다) */
    if (brain_fx_cause(NULL) < 0)
        for (int k = BFX_SENSES; k < BFX_KINDS; k++)
            if (S.burst[s][k] && tick - S.cause_last[k] >= CAUSE_GAP) { S.cause_k = k; S.cause_at = S.cause_last[k] = tick; break; }
    /* 이어지는 반응: 가닥마다 가장 센 종류. 켜고 끄는 값을 달리 해서 깜빡이지 않게 하고, 켜진 종류는 다른 것이 0.2 넘게
     * 셀 때만 바꾼다(바뀔 때마다 선을 다시 보내야 한다) */
    for (int lane = 0; lane < 2; lane++) {
        int lo = lane ? 0 : BFX_SENSES, hi = lane ? BFX_SENSES : BFX_KINDS, best = -1;
        for (int k = lo; k < hi; k++) if (best < 0 || S.v[s][k] > S.v[s][best]) best = k;
        int cur = S.glow[lane];
        float on = lane ? SENSE_ON : GLOW_ON, off = lane ? SENSE_ON * 0.5f : GLOW_OFF;
        if (cur >= 0 && S.v[s][cur] < off) cur = -1;
        if (cur < 0 && best >= 0 && S.v[s][best] >= on) cur = best;
        else if (cur >= 0 && best != cur && S.v[s][best] > S.v[s][cur] + 0.2f) cur = best;
        S.glow[lane] = cur;
    }
    /* 초파리 */
    int x = 0, y = 0, f = 0;
    S.has_fly = fly && fly->w == PANE_W && fly->h == PANE_H;
    if (S.has_fly) {
        memcpy(S.fly, fly->px, sizeof S.fly);
        int cnt[256] = { 0 }, best = 0;
        for (int i = 0; i < PANE_W * PANE_H; i++) cnt[S.fly[i]]++;
        for (int c = 1; c < 256; c++) if (cnt[c] > cnt[best]) best = c;
        S.bgc = (color_t)best;
        f = brain_fx_find_fly(fly, &x, &y);
    }
    if (f) { S.hx = x; S.hy = y; S.hold = 0; }
    else if (S.hold < HOLD_TICKS) { x = S.hx; y = S.hy; S.hold++; f = 2; }
    S.found[s] = (uint8_t)f;
    S.x[s] = (int16_t)x;
    S.y[s] = (int16_t)y;
    int p = slot(1);
    S.moved[s] = f == 1 && p >= 0 && S.found[p] && abs(x - S.x[p]) + abs(y - S.y[p]) >= 4;
}

/* ---- 선(칸의 줄) ---- */
#define PMAX 512
typedef struct { int n; int16_t x[PMAX], y[PMAX]; } path_t;

static void padd(path_t *pa, int x, int y)
{
    if (pa->n > 0 && pa->x[pa->n - 1] == x && pa->y[pa->n - 1] == y) return;
    if (pa->n < PMAX) { pa->x[pa->n] = (int16_t)x; pa->y[pa->n] = (int16_t)y; pa->n++; }
}

static void pline(path_t *pa, int x0, int y0, int x1, int y1)          /* 가로 또는 세로 */
{
    int n = abs(x1 - x0) > abs(y1 - y0) ? abs(x1 - x0) : abs(y1 - y0);
    for (int i = 0; i <= n; i++) padd(pa, x0 + (x1 - x0) * i / (n ? n : 1), y0 + (y1 - y0) * i / (n ? n : 1));
}

/* 2차 곡선. 대각선으로 이어지는 칸 사이에는 칸을 하나 끼워 선이 끊겨 보이지 않게 한다 */
static void pcurve(path_t *pa, float x0, float y0, float cx, float cy, float x1, float y1)
{
    int steps = (int)(fabsf(x1 - x0) + fabsf(y1 - y0)) * 2 + 4;
    for (int i = 0; i <= steps; i++) {
        float t = (float)i / (float)steps, u = 1.0f - t;
        int x = (int)lroundf(u * u * x0 + 2.0f * u * t * cx + t * t * x1), y = (int)lroundf(u * u * y0 + 2.0f * u * t * cy + t * t * y1);
        if (pa->n > 0 && pa->x[pa->n - 1] != x && pa->y[pa->n - 1] != y) padd(pa, x, pa->y[pa->n - 1]);
        padd(pa, x, y);
    }
}

/* 자리 */
#define BUS_C 26                 /* 뇌 칸 안: 명령 배선의 줄(뇌 칸 위에서부터) */
#define BUS_S 27                 /* 감각 배선의 줄 */
#define SHAPE_TOP 1              /* 뇌 그림은 뇌 칸의 둘째 줄부터 */
static int port_y(const brain_fx_geo_t *g) { return g->by + BUS_C; }
static int sock_y(const brain_fx_geo_t *g) { return g->fy + 62; }

/* 칸 밖의 가닥: 뇌 칸 틀의 플러그 -> 아래로 -> 초파리 칸 틀의 소켓. lane 0이 명령, 1이 감각. 둘이 한 피복 안에 나란하고
 * 모퉁이에서 안쪽 가닥이 먼저 꺾인다 */
static void outside_path(path_t *pa, const brain_fx_geo_t *g, int lane)
{
    int py = port_y(g) + lane, sy = sock_y(g) + lane, vx = g->lane_x + (lane == 0);
    pline(pa, g->bx - 6, py, vx, py);
    pline(pa, vx, py, vx, sy);
    pline(pa, vx, sy, g->fx + g->fw + g->t, sy);
}

/* 칸 안의 선: 소켓 -> 초파리 몸 앞. 초파리를 못 찾았으면 0 */
static int inside_path(path_t *pa, const brain_fx_geo_t *g)
{
    int s = slot(0);
    if (s < 0 || !S.found[s]) return 0;
    float x0 = (float)(g->fx + g->fw - 1), y0 = (float)sock_y(g), x1 = (float)(g->fx + S.x[s]), y1 = (float)(g->fy + S.y[s]);
    float dx = x0 - x1, dy = y0 - y1, d = sqrtf(dx * dx + dy * dy);
    if (d < 9.0f) return 0;
    float ex = x1 + dx / d * 7.0f, ey = y1 + dy / d * 7.0f;          /* 몸에 닿기 전에 멈춘다(초파리 그림을 덮지 않게) */
    float mx = ex + (x0 - ex) * 0.55f, my = (y0 > ey ? y0 : ey) + 6.0f;   /* 소켓에서 가로로 나와 처지듯 휜다 */
    if (my > (float)(g->fy + g->fh - 2)) my = (float)(g->fy + g->fh - 2);
    pcurve(pa, x0, y0, mx, my, ex, ey);
    return 1;
}

/* ---- 빛 ----
 * 선의 칸마다 밝기(0~1)와 색을 모은다. 칸 0이 뇌 쪽 끝이다 */
typedef struct { float a[PMAX]; rgb_t c[PMAX]; } light_t;

static void lput(light_t *L, int n, int i, float a, rgb_t c)
{
    if (i < 0 || i >= n || a <= L->a[i]) return;
    L->a[i] = a;
    L->c[i] = c;
}

/* 한 번의 발화: 빛 알갱이 넷이 선 길이의 0.22씩 떨어져 줄지어 받는 쪽으로 간다. age 0에 맨 앞 알갱이는 이미 받는 쪽 끝에
 * 있고 맨 뒤 알갱이부터 끝까지 선이 옅게 찬다. 틱마다 한 간격씩 나아가 하나씩 빨려 들어간다(넷째가 age 3에 닿는다).
 * rev이면 받는 쪽이 뇌다(감각). travel이면 한 틱 늦게 닿는다(age 0에 맨 앞이 0.6에 있다) */
#define BEADS    4
#define BEAD_GAP 0.22f
static void burst_light(light_t *L, int n, int age, rgb_t c, int rev, int travel)
{
    float shift = travel ? (age == 0 ? -0.4f / BEAD_GAP : (float)(age - 1)) : (float)age;
    float back = 1.0f - (float)(BEADS - 1) * BEAD_GAP + shift * BEAD_GAP, head = 1.0f + shift * BEAD_GAP;
    if (back > 1.0f) return;
    if (back < 0.0f) back = 0.0f;
    float base = age == 0 ? 0.5f : 0.38f;
    for (int i = (int)(back * (float)(n - 1)); i < n && (float)i <= head * (float)(n - 1); i++) lput(L, n, rev ? n - 1 - i : i, base, c);
    for (int k = 0; k < BEADS; k++) {
        float pos = 1.0f - (float)k * BEAD_GAP + shift * BEAD_GAP;
        if (pos > 1.0001f || pos < 0.0f) continue;
        int hi = (int)(pos * (float)(n - 1) + 0.5f);
        for (int q = 0; q < 6; q++) lput(L, n, rev ? n - 1 - (hi - q) : hi - q, q == 0 ? 1.0f : 0.9f - 0.12f * (float)q, c);
    }
}

/* 가닥에서 지금 그릴 발화: 가장 최근 것(같으면 앞 종류 먼저). 없으면 -1 */
static int lane_burst(int lane, int *age)
{
    int lo = lane ? 0 : BFX_SENSES, hi = lane ? BFX_SENSES : BFX_KINDS, max_age = lane ? 4 : 3, best = -1, ba = 99;
    for (int k = lo; k < hi; k++) {
        int a = age_of(k, max_age);
        if (a >= 0 && a < ba) { ba = a; best = k; }
    }
    *age = ba;
    return best;
}

static void lane_light(light_t *L, int n, int lane)
{
    memset(L->a, 0, sizeof(float) * (size_t)n);
    int age, k = lane_burst(lane, &age);
    if (k >= 0) burst_light(L, n, age, KIND[k].col, lane == 1, lane == 1);
}

/* 쉬는 빛: 칸 밖 선의 느린 숨(3초마다 한 단계, 네 단계). 바뀔 때마다 그 선을 다시 보내므로 느리게, 칸 밖의 선에만 둔다 */
static rgb_t rest_color(void)
{
    static const float breath[4] = { 0.0f, 0.15f, 0.3f, 0.15f };
    return mixc(REST, REST_HI, breath[(S.tick / 60) % 4]);
}

/* 가닥의 쉬는 속심: 반응이 이어지는 동안은 그 종류의 색으로 은은하게 */
static rgb_t lane_rest(int lane, rgb_t rest)
{
    int k = S.glow[lane];
    if (k >= 0) return darkc(KIND[k].col, 0.35f);
    return lane == 0 ? mixc(rest, (rgb_t){ 0xff, 0x70, 0x60 }, 0.25f) : mixc(rest, (rgb_t){ 0x40, 0xe0, 0xff }, 0.25f);
}

static rgb_t lit_color(rgb_t rest, float a, rgb_t c)
{
    if (a <= 0.0f) return rest;
    rgb_t o = mixc(darkc(c, 0.45f), c, a * 1.4f);
    if (a > 0.85f) o = mixc(o, PAPER, (a - 0.85f) / 0.15f * 0.85f);
    return o;
}

/* ---- 그리기 ---- */
/* 플러그(뇌 칸 틀)와 소켓(초파리 칸 틀). lamp가 가운데 줄의 색이다 */
static void plug(px_t *p, int x, int y, int h, rgb_t lamp)
{
    px_rect(p, x - 1, y - 1, 5, h + 2, INK);
    px_rect(p, x, y, 3, h, METAL);
    px_rect(p, x, y + h - 1, 3, 1, METAL_D);
    px_rect(p, x + 1, y + 1, 1, h - 2, lamp);
}

/* 초파리 칸의 흰 안쪽 테를 따라 소켓에서 위아래로 빛이 돈다(초파리를 못 찾았을 때 받는 쪽). age 0~2 */
static void rim_run(px_t *p, const brain_fx_geo_t *g, int age)
{
    if (age < 0 || age > 2) return;
    static int16_t rx[1024], ry[1024];
    int n = 0, x0 = g->fx - 2, y0 = g->fy - 2, x1 = g->fx + g->fw + 1, y1 = g->fy + g->fh + 1;
    for (int x = x0 + 1; x < x1 && n < 1024; x++) { rx[n] = (int16_t)x; ry[n++] = (int16_t)y0; }
    for (int y = y0 + 1; y < y1 && n < 1024; y++) { rx[n] = (int16_t)x1; ry[n++] = (int16_t)y; }
    for (int x = x1 - 1; x > x0 && n < 1024; x--) { rx[n] = (int16_t)x; ry[n++] = (int16_t)y1; }
    for (int y = y1 - 1; y > y0 && n < 1024; y--) { rx[n] = (int16_t)x0; ry[n++] = (int16_t)y; }
    int i0 = 0, sy = sock_y(g);
    for (int i = 0; i < n; i++) if (rx[i] == x1 && ry[i] == sy) { i0 = i; break; }
    float half = (float)n * 0.5f, head = (float)(age + 1) / 3.0f * half, tail = head - 0.4f * half;
    for (int k = 0; k <= (int)head && k <= n / 2; k++) {
        if ((float)k < tail) continue;
        float t = (head - (float)k) / (head - tail);                  /* 0이 머리, 1이 꼬리 */
        rgb_t col = k >= (int)head - 1 ? PAPER : mixc(ZAP, darkc(ZAP, 0.5f), t);
        if (age == 2) col = mixc(col, darkc(ZAP, 0.4f), 0.5f);
        for (int side = 0; side < 2; side++) {
            int q = side ? (i0 - k + n) % n : (i0 + k) % n, x = rx[q], y = ry[q];
            int ox = x == x0 ? -1 : (x == x1 ? 1 : 0), oy = y == y0 ? -1 : (y == y1 ? 1 : 0);
            px_dot(p, x, y, col);
            for (int d = 1; d <= 3; d++) px_blend(p, x + ox * d, y + oy * d, 1, 1, ZAP, (age == 2 ? 0.35f : 0.75f) * (1.0f - 0.6f * t));
        }
    }
}

/* 초파리 윤곽: 초파리의 색인 칸에 붙은 바깥 칸을 칠한다(그림 자체는 덮지 않는다). (cx, cy)는 칸 기준 */
static int fly_px(int x, int y)
{
    if (x < 0 || y < 0 || x >= PANE_W || y >= PANE_H) return 0;
    color_t c = S.fly[y * PANE_W + x];
    return c == C_FLY_EYE || c == C_FLY_BODY || c == C_WING || c == CX_TAN || c == CX_CLAY || c == CX_MAROON || c == C_BROWN;
}

static void fly_aura(px_t *p, const brain_fx_geo_t *g, int cx, int cy, rgb_t c, float a)
{
    for (int y = cy - 11; y <= cy + 9; y++)
        for (int x = cx - 12; x <= cx + 12; x++) {
            if (x < 0 || y < 0 || x >= PANE_W || y >= PANE_H || fly_px(x, y)) continue;
            int near = 0;
            for (int dy = -1; dy <= 1 && !near; dy++)
                for (int dx = -1; dx <= 1 && !near; dx++) near = fly_px(x + dx, y + dy);
            if (near) px_blend(p, g->fx + x, g->fy + y, 1, 1, c, a);
        }
}

void brain_fx_wire(px_t *p, const brain_fx_geo_t *g)
{
    if (S.n == 0) return;
    rgb_t rest = rest_color();
    static path_t out[2], in, whole[2];
    static light_t L[2];
    in.n = 0;
    int has_in = S.has_fly && inside_path(&in, g);
    for (int l = 0; l < 2; l++) {
        out[l].n = 0;
        outside_path(&out[l], g, l);
        whole[l] = out[l];
        for (int i = 0; has_in && i < in.n; i++) padd(&whole[l], in.x[i], in.y[i]);   /* 밖과 안을 하나로 이어 빛을 모은다 */
        lane_light(&L[l], whole[l].n, l);
    }
    /* 밖의 두 가닥: 밝은 곳 둘레의 빛 무리, 검은 피복, 속심 */
    for (int l = 0; l < 2; l++)
        for (int i = 0; i < out[l].n; i += 2)
            if (L[l].a[i] >= 0.7f) px_blend(p, out[l].x[i] - 2, out[l].y[i] - 2, 5, 5, L[l].c[i], L[l].a[i] >= 0.95f ? 0.3f : 0.18f);
    for (int l = 0; l < 2; l++)
        for (int i = 0; i < out[l].n; i++) px_rect(p, out[l].x[i] - 1, out[l].y[i] - 1, 3, 3, INK);
    for (int l = 0; l < 2; l++) {
        rgb_t r = lane_rest(l, rest);
        for (int i = 0; i < out[l].n; i++) px_dot(p, out[l].x[i], out[l].y[i], lit_color(r, L[l].a[i], L[l].c[i]));
    }
    /* 칸 안의 선: 한 가닥, 바탕 위에만(게임의 것 뒤로 지나간다). 쉴 때는 세 칸에 하나 찍은 점선 */
    if (has_in) {
        rgb_t r = REST;                                    /* 칸 안의 쉬는 점선은 한 색으로 둔다(게임 칸은 늘 다시 보내는 곳이다) */
        for (int i = 0; i < in.n; i++) {
            int x = in.x[i], y = in.y[i], lx = x - g->fx, ly = y - g->fy;
            if (lx < 0 || ly < 0 || lx >= g->fw || ly >= g->fh || S.fly[ly * PANE_W + lx] != S.bgc) continue;
            float a = 0.0f;
            rgb_t c = rest;
            for (int l = 0; l < 2; l++) {
                int k = out[l].n + i;
                if (k < whole[l].n && L[l].a[k] > a) { a = L[l].a[k]; c = L[l].c[k]; }
            }
            if (a > 0.0f) px_dot(p, x, y, lit_color(r, a, c));
            else if (i % 3 == 0) px_dot(p, x, y, r);
        }
    }
    /* 행동의 원인(brain_fx_cause)이 막 뜬 두 틱: 명령 가닥이 굵고 밝게 한 번 번쩍인다(뇌에서 초파리 몸까지) */
    int fage, fk = brain_fx_cause(&fage);
    if (fk >= 0 && fage <= 1) {
        rgb_t hi = fage == 0 ? mixc(KIND[fk].col, PAPER, 0.55f) : KIND[fk].col, glow = KIND[fk].col;
        float ga = fage == 0 ? 0.4f : 0.22f;
        for (int i = 0; i < out[0].n; i += 2) px_blend(p, out[0].x[i] - 3, out[0].y[i] - 3, 7, 7, glow, ga);   /* 칸 밖만(게임 그림은 덮지 않는다) */
        for (int i = 0; i < out[0].n; i++) px_rect(p, out[0].x[i] - 1, out[0].y[i] - 1, 3, 3, hi);
        for (int i = 0; has_in && i < in.n; i++) {
            int x = in.x[i], y = in.y[i], lx = x - g->fx, ly = y - g->fy;
            if (lx < 0 || ly < 0 || lx >= g->fw || ly >= g->fh || S.fly[ly * PANE_W + lx] != S.bgc) continue;
            px_rect(p, x, y, 2, 2, hi);
        }
    }
    /* 플러그와 소켓. 명령이 막 나가고 감각이 막 닿을 때 가운데 줄이 그 색으로 */
    int cage, ck = lane_burst(0, &cage), sage, sk = lane_burst(1, &sage);
    rgb_t lamp = rest;
    if (ck >= 0 && cage <= 1) lamp = mixc(KIND[ck].col, PAPER, cage == 0 ? 0.6f : 0.2f);
    else if (sk >= 0 && sage >= 1 && sage <= 2) lamp = mixc(KIND[sk].col, PAPER, sage == 1 ? 0.6f : 0.2f);
    plug(p, g->bx - 5, port_y(g) - 2, 5, lamp);
    rgb_t sl = rest;
    if (ck >= 0 && cage <= 1) sl = mixc(KIND[ck].col, PAPER, cage == 0 ? 0.9f : 0.4f);
    plug(p, g->fx + g->fw + 1, sock_y(g) - 2, 5, sl);
    if (ck >= 0 && cage == 0) {
        px_blend(p, g->fx + g->fw - 1, sock_y(g) - 4, 7, 9, KIND[ck].col, 0.35f);
        px_rect(p, g->fx + g->fw + 1, sock_y(g) - 1, 3, 3, PAPER);
    }
    /* 받는 쪽: 초파리 윤곽, 초파리를 못 찾았으면 틀을 도는 빛 */
    int s = slot(0);
    if (ck >= 0) {
        if (!has_in) rim_run(p, g, cage);
        else if (cage == 0) fly_aura(p, g, S.x[s], S.y[s], ZAP, 1.0f);
        else if (cage == 1) fly_aura(p, g, S.x[s], S.y[s], KIND[ck].col, 0.5f);
    }
    /* 감각이 초파리에서 막 떠날 때 초파리 윤곽이 그 색으로 한 번 */
    if (sk >= 0 && sage == 0 && has_in && (ck < 0 || cage > 1)) fly_aura(p, g, S.x[s], S.y[s], KIND[sk].col, 0.6f);
}

/* ---- 뇌 칸 ---- */
/* 종류 k의 가장 센 집단의 자리(뇌 지도 칸) */
/* 입체 뇌로 그리는 중이면 그 네모(brain_fx_picture가 채운다) */
static struct { int on, x, y, w, h, tick; } P3;

/* 종류 k의 가장 센 집단의 자리(격자 칸). 입체 뇌면 그 집단 중심이 지금 놓인 칸, 아니면 앞에서 본 뇌 지도의 칸 */
static int group_spot(const brain_fx_geo_t *geo, int k, int age, int *mx, int *my)
{
    int s = slot(age), best = -1, bx = 0, by = 0;
    float bv = -1.0f;
    for (int g = 0; g < BRAIN_GROUP_COUNT; g++) {
        if (brain_fx_kind(g) != k) continue;
        float v = s < 0 ? 0.0f : S.g[s][g];
        int any = 0, x = 0, y = 0;
        if (P3.on) any = brain3d_spot(g, P3.x, P3.y, P3.w, P3.h, P3.tick, &x, &y);
        else
            for (size_t i = 0; i < sizeof BRAIN_SPOTS / sizeof BRAIN_SPOTS[0] && !any; i++)
                if (BRAIN_SPOTS[i].group == g) { any = 1; x = geo->bx + BRAIN_SPOTS[i].x; y = geo->by + SHAPE_TOP + BRAIN_SPOTS[i].y; }
        if (any && v > bv) { bv = v; best = g; bx = x; by = y; }
    }
    if (best < 0) return 0;
    *mx = bx;
    *my = by;
    return 1;
}

static void draw_shape(px_t *p, const brain_fx_geo_t *g, const hud_t *h)
{
    static const rgb_t tone[5] = { { 0, 0, 0 }, { 0x1c, 0x26, 0x40 }, { 0x24, 0x32, 0x54 }, { 0x2c, 0x3e, 0x68 }, { 0x4c, 0x62, 0x9c } };
    static const rgb_t hot[4] = { { 0x1a, 0x7e, 0x86 }, { 0x3a, 0xc4, 0xd8 }, { 0xa8, 0xf0, 0xff }, { 0xff, 0xff, 0xff } };
    const brain_map_t *m = h->brain_map;
    if (m && (m->w != MW || m->h != MH)) m = NULL;
    if (S.n == 0) m = NULL;          /* 판이 아직 시작하지 않았다(카운트다운): 받아 둔 뇌 지도는 지난 판의 마지막 것이다 */
    for (int y = 0; y < MH; y++)
        for (int x = 0; x < MW && x < g->bw; x++) {
            float heat = m ? m->heat[y * MW + x] : 0.0f;
            int in = sil[y][x];
            if (!in && !(m && m->density[y * MW + x] >= 3 && heat >= 0.5f)) continue;
            rgb_t c = in ? tone[in] : tone[1];
            if (heat >= 0.5f) c = heat < 4.0f ? hot[0] : (heat < 15.0f ? hot[1] : (heat < 40.0f ? hot[2] : hot[3]));   /* 방금 발화한 곳 */
            px_dot(p, g->bx + x, g->by + SHAPE_TOP + y, c);
        }
    /* 집단의 자리. 감각은 자극을 받은 칸이 그 색으로, 명령은 뉴런 하나하나가 점으로(쉴 때도 어둡게 보인다) */
    int s = slot(0);
    for (size_t i = 0; i < sizeof BRAIN_SPOTS / sizeof BRAIN_SPOTS[0]; i++) {
        int gr = BRAIN_SPOTS[i].group, k = brain_fx_kind(gr);
        if (k < 0) continue;
        float v = s < 0 ? 0.0f : S.g[s][gr];
        int X = g->bx + BRAIN_SPOTS[i].x, Y = g->by + SHAPE_TOP + BRAIN_SPOTS[i].y;
        if (k < BFX_SENSES) {
            if (v >= 0.1f && BRAIN_SPOTS[i].n >= 3) px_dot(p, X, Y, mixc(darkc(KIND[k].col, 0.4f), KIND[k].col, v));
            continue;
        }
        if (age_of(k, 0) == 0) {
            px_dot(p, X, Y, PAPER);
            px_dot(p, X - 1, Y, KIND[k].col); px_dot(p, X + 1, Y, KIND[k].col);
            px_dot(p, X, Y - 1, KIND[k].col); px_dot(p, X, Y + 1, KIND[k].col);
        } else {
            px_dot(p, X, Y, v >= GLOW_ON ? KIND[k].col : darkc(KIND[k].col, 0.5f));
        }
    }
}

/* 뇌 칸 안의 배선: 배선 줄 둘은 늘 어둡게, 발화한 종류는 그 집단의 자리에서 배선 줄로 내려와 왼쪽 틀까지 빛으로 */
static void draw_bus(px_t *p, const brain_fx_geo_t *g)
{
    rgb_t rest = rest_color();
    for (int lane = 0; lane < 2; lane++) {
        int bus = lane ? BUS_S : BUS_C;
        px_rect(p, g->bx, g->by + bus, 38, 1, darkc(lane ? (rgb_t){ 0x40, 0xa0, 0xc0 } : (rgb_t){ 0xc0, 0x60, 0x70 }, 0.55f));
        int age, k = lane_burst(lane, &age);
        if (k < 0) continue;
        int gx, gy;
        if (!group_spot(g, k, lane ? (age > 0 ? age - 1 : 0) : age, &gx, &gy)) continue;
        static path_t pa;
        static light_t L;
        pa.n = 0;
        int x = gx, y = gy;
        pline(&pa, x, y, x, g->by + bus);
        pline(&pa, x, g->by + bus, g->bx, g->by + bus);
        memset(L.a, 0, sizeof(float) * (size_t)pa.n);
        if (lane == 0) burst_light(&L, pa.n, age, KIND[k].col, 0, 0);
        else if (age >= 1) burst_light(&L, pa.n, age - 1, KIND[k].col, 1, 0);
        for (int i = 1; i < pa.n; i++)                                /* 자리의 칸 자체는 draw_shape가 그린다 */
            if (L.a[i] > 0.0f) px_dot(p, pa.x[i], pa.y[i], lit_color(rest, L.a[i], L.c[i]));
    }
}

/* 발화 줄: 병원의 심전도처럼 명령 뉴런마다 한 줄. 새 값이 오른쪽 끝에 나타나 왼쪽으로 흘러간다. 한 칸이 STRIP_BIN틱(그 틱들
 * 가운데 큰 반응)이고 그 틱이 다 지나면 한 칸 민다. 반응이 셀수록 높이 솟고, 기준을 넘은 칸(발화)은 끝이 희다.
 * 칸을 세 틱으로 묶는 것은 보내는 양 때문이다: 터미널로는 바뀐 가로 구간만 보내는데 흐르는 줄은 밀 때마다 띠 전체가 바뀐다.
 * 세 틱에 한 번만 민다 */
#define STRIP_LABEL 3.6f
#define STRIP_BIN   3         /* 한 칸이 몇 틱인가 */
#define STRIP_ROWS  4         /* 줄 수의 한도 */
#define PIC_H       28        /* 뇌 칸의 위 28줄: 뇌 그림(나중에 다른 뇌 그림이 들어올 한 덩어리의 자리). 배선 줄(26, 27)까지 */
#define INFO_TOP    (PIC_H + 1)
#define STRIP_TOP   (PIC_H + 10)
static float bin_val(int bin, int k, int *any, int *burst)
{
    float v = 0.0f;
    *any = 0;
    if (burst) *burst = 0;
    for (int q = 0; q < STRIP_BIN; q++) {
        int age = S.tick - (bin * STRIP_BIN + q), s;
        if (age < 0 || (s = slot(age)) < 0) continue;
        *any = 1;
        if (S.v[s][k] > v) v = S.v[s][k];
        if (burst && S.burst[s][k]) *burst = 1;
    }
    return v;
}

static int bin_moved(int bin)
{
    for (int q = 0; q < STRIP_BIN; q++) {
        int s = slot(S.tick - (bin * STRIP_BIN + q));
        if (s >= 0 && S.moved[s]) return 1;
    }
    return 0;
}

/* 띠의 칸 col(0이 왼쪽 끝, cols - 1이 오른쪽 끝)에 놓이는 값. 오른쪽 끝이 다 찬 마지막 칸(bin)이다 */
int brain_fx_strip_at(int kind, int col, int cols, float *v, int *burst)
{
    *v = 0.0f;
    *burst = 0;
    if (kind < 0 || kind >= BFX_KINDS || col < 0 || col >= cols || S.n == 0) return 0;
    int now = (S.tick + 1) / STRIP_BIN - 1, bin = now - (cols - 1 - col), any;
    if (bin < 0) return 0;
    *v = bin_val(bin, kind, &any, burst);
    return any;
}

static void draw_strip(px_t *p, int x0, int y0, int w, int rh, const int *ks, int nr)
{
    float lw = 0.0f;
    for (int r = 0; r < nr; r++) { float t = tx_w(STRIP_LABEL, brain_fx_neuron(ks[r])); if (t > lw) lw = t; }
    int tx0 = x0 + (int)ceilf(lw) + 1, cols = x0 + w - tx0;
    if (cols < 6) return;
    int now = (S.tick + 1) / STRIP_BIN - 1;
    for (int c = 0; c < cols; c++)                                       /* 초파리가 크게 움직인 칸: 흐린 세로줄 */
        if (now - (cols - 1 - c) >= 0 && bin_moved(now - (cols - 1 - c))) px_blend(p, tx0 + c, y0, 1, rh * nr, PAPER, 0.22f);
    for (int r = 0; r < nr; r++) {
        int k = ks[r], ry = y0 + r * rh, base = ry + rh - 1;
        rgb_t col = KIND[k].col;
        tx_ink_t ink = { col, INK, 1, 0, 0 };
        tx(p, (float)x0 + 0.3f, (float)ry + ((float)rh - STRIP_LABEL) * 0.5f - 0.3f, STRIP_LABEL, brain_fx_neuron(k), &ink);
        int py = -1;
        for (int c = 0; c < cols; c++) {
            float v;
            int burst;
            px_dot(p, tx0 + c, base, darkc(col, 0.72f));
            if (!brain_fx_strip_at(k, c, cols, &v, &burst)) { py = -1; continue; }
            int y = base - (int)lroundf(v * (float)(rh - 1));
            int a = py >= 0 && py < y ? py : y, b = py > y ? py : y;          /* 앞 칸과 이어 그린다 */
            px_rect(p, tx0 + c, a, 1, b - a + 1, col);
            if (burst) { px_rect(p, tx0 + c, ry, 1, base - ry + 1, col); px_dot(p, tx0 + c, ry, PAPER); }   /* 발화: 끝까지 솟는다 */
            py = y;
        }
    }
}

/* 뇌 칸의 둘째 부분: 뉴런 수와, 진짜 뇌일 때 초당 발화(brain_fx_fire_rate: 이번 틱의 발화 수를 초당으로. 틱마다 바뀐다).
 * 숫자는 칸의 오른쪽 끝에 맞춰 써서 자리 수가 바뀌어도 "초당 발화"와 "회"가 움직이지 않는다 */
static void draw_info(px_t *p, const brain_fx_geo_t *g)
{
    tx_ink_t lk = { (rgb_t){ 0xc8, 0xcc, 0xe0 }, INK, 1, 0, 0 }, vk = { (rgb_t){ 0xff, 0xe0, 0x70 }, INK, 1, 0, 0 };
    float x = (float)g->bx + 1.0f, y = (float)(g->by + INFO_TOP), xr = (float)(g->bx + g->bw) - 1.0f;
    tx(p, x, y, STRIP_LABEL, "뉴런 138,639개", &lk);
    float r;
    if (!brain_fx_fire_rate(&r)) return;
    char b[40];
    long n = r >= 1000.0f ? lround(r / 100.0f) * 100 : lround(r);   /* 오차(평균 약 190회)보다 잘게 쓰지 않는다 */
    if (n >= 1000000) snprintf(b, sizeof b, "%ld,%03ld,%03ld", n / 1000000, n / 1000 % 1000, n % 1000);
    else if (n >= 1000) snprintf(b, sizeof b, "%ld,%03ld", n / 1000, n % 1000);
    else snprintf(b, sizeof b, "%ld", n);
    tx(p, x, y + 4.4f, STRIP_LABEL, "초당 발화", &lk);
    float wu = tx_w(STRIP_LABEL, "회");
    tx_r(p, xr - wu, y + 4.4f, STRIP_LABEL, b, &vk);
    tx_r(p, xr, y + 4.4f, STRIP_LABEL, "회", &lk);
}

void brain_fx_panel(px_t *p, const brain_fx_geo_t *g, const hud_t *h)
{
    if (!sil_done) shape_init();
    px_rect(p, g->bx, g->by, g->bw, g->bh, PANEL_BG);
    brain_fx_picture(p, g->bx, g->by, g->bw, PIC_H, h);
    draw_info(p, g);
    /* 발화 줄: 이번 판에 켜진 명령 뉴런(많이 켜진 것부터 STRIP_ROWS개). 아직 없으면 거대 섬유 뉴런(DNp01) 한 줄 */
    int seen[BFX_KINDS], ks[BFX_KINDS];
    for (int k = 0; k < BFX_KINDS; k++) seen[k] = k >= BFX_SENSES && S.seen[k];
    int nr = brain_fx_pick(S.busy, seen, STRIP_ROWS, ks);
    if (nr == 0) { ks[0] = BFX_ESCAPE; nr = 1; }
    int y0 = g->by + STRIP_TOP, avail = g->bh - STRIP_TOP - 1, rh = avail / nr;
    if (rh > 6) rh = 6;
    draw_strip(p, g->bx + 1, y0, g->bw - 2, rh, ks, nr);
}

/* 뇌 그림 한 덩어리: (x, y)부터 w x h칸. 지금은 앞에서 본 뇌의 윤곽과 뇌 지도, 집단의 자리, 배선 줄이다 */
void brain_fx_picture(px_t *p, int x, int y, int w, int h, const hud_t *hud)
{
    brain_fx_geo_t g = { .bx = x, .by = y, .bw = w, .bh = h };
    /* 입체 뇌(ui/brain3d.c)를 위 26줄에(아래 두 줄은 배선 줄). 자료가 없으면 앞에서 본 뇌 */
    brain3d_act_t a = { hud->brain_stim, hud->brain_rate, S.n ? hud->brain_map : NULL };
    int tick = S.n ? S.tick : 0;
    P3.on = brain3d_draw(p, x, y, w, BUS_C, tick, &a);
    if (P3.on) { P3.x = x; P3.y = y; P3.w = w; P3.h = BUS_C; P3.tick = tick; }
    else draw_shape(p, &g, hud);
    draw_bus(p, &g);
}

/* 행동의 원인 한 줄: 뇌 칸 이름표 자리(뇌 칸 위 10칸)에 "DNp01 발화 → 도약!". 판 없이 테 두른 글자로 하늘 위에 쓴다.
 * 오른쪽 끝을 넘으면 왼쪽으로 민다(선이 지나가는 빈 띠 위로). 떠 있지 않으면 0 */
int brain_fx_cause_line(px_t *p, const brain_fx_geo_t *g, float size)
{
    int age, k = brain_fx_cause(&age);
    if (k < 0) return 0;
    char a[48];
    snprintf(a, sizeof a, " 발화 → %s!", brain_fx_act(k));
    const char *nm = brain_fx_neuron(k);
    float w = tx_w(size, nm) + tx_w(size, a), x = (float)(g->bx - 2), y = (float)(g->by - 10) + (10.0f - size) * 0.5f;
    if (x + w > (float)(PX_GW - 2)) x = (float)(PX_GW - 2) - w;
    tx_ink_t nk = { KIND[k].col, INK, 1, 1, 0 }, ak = { PAPER, INK, 1, 1, 0 };
    x += tx(p, x, y, size, nm, &nk);
    tx(p, x, y, size, a, &ak);
    return 1;
}
