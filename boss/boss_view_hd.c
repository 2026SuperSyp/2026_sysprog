/* 보스전 그리기(픽셀 그림). 화면을 Sixel 그림으로 보낼 때 쓴다. 글자 칸으로 보낼 때는 boss_view.c가 그린다.
 *
 * 그리는 것은 boss_view.c와 같다. 다른 점은 색과 해상도가 넉넉하다는 것이다. 그래서
 *   - 3D 화면이 그림 전체를 쓰고, 상태 표시는 그 위에 작게 띄운다(둠 같은 1인칭 게임의 배치).
 *   - 맵이 셋(경북대 IT대학 강의실, 일청담 광장, 밤의 IT대학 실습실, boss_arena_look.inc)이다. 방의 구조는 같고
 *     벽과 바닥과 천장(하늘)의 무늬, 창 밖의 풍경, 교표와 KNU, 큰 화면의 초파리 뇌를 맵마다 식으로 칠한다(그림 파일을
 *     쓰지 않는다). 무늬는 벽과 바닥의 자리에 붙어 있어서 움직여도 따라 움직이고, 멀수록 그 맵의 안개 색에 묻힌다.
 *   - 바닥과 천장은 줄마다 "그 줄이 눈에서 얼마나 먼가"를 구해 픽셀이 가리키는 바닥의 자리를 찾는다(바닥 캐스팅).
 *   - 가장자리는 픽셀이 덮인 만큼만 칠한다. 벽의 위아래 끝, 초파리와 참가자의 윤곽, 상태 표시의 도형이 모두 그렇다.
 *   - 초파리와 다른 참가자는 타원체, 둥근 막대, 얇은 판 수십 개로 된 둥근 모형이다. 화면의 점마다 선을 그어 닿는
 *     덩어리를 찾아 그리므로 어느 쪽에서 보든 이어진 모습이 나오고 가까이 가도 계단이 생기지 않는다. 초파리는 실제
 *     초파리의 생김새(붉은 겹눈, 센털, 배의 띠, 시맥이 있는 날개, 마디가 꺾인 다리)를 따르고 색은 등장 컷과 같다.
 *     참가자는 머리가 큰 둥근 꼬마이고 참가자 색 옷이 온몸을 덮는다.
 *   - 벽이 높다(6칸). 눈높이는 0.5칸이고 뛰어오르면 그만큼 올라가서 바닥이 멀어지고 벽이 내려간다.
 *   - 글자는 큰 글꼴로 그린다(ui/hd.c).
 * 상태 표시의 자리는 화면을 960x536으로 본 단위(U)로 적는다. 배율 10(2400x1340)에서 한 단위가 2.5픽셀이다.
 * 바닥의 줄들, 벽의 세로줄들, 모형과 그림자의 줄들은 서로 무관해서 여러 스레드에 나눠 그린다(par_for).
 * 배경(바닥, 천장, 벽)은 눈이 움직이는 동안에는 절반 해상도로 그려 두 배로 키우고, 눈이 멈추면 제 해상도로 한 번
 * 그려 두었다가 다시 쓴다(draw_background). 초파리와 상태 표시는 늘 제 해상도로 그린다. */
#include "boss/boss_view.h"
#include "brain.h"
#include "ui/arcade.h"
#include "ui/brain3d.h"
#include "ui/fx_big.h"
#include "ui/hd.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define PLANE       0.66f            /* 시야의 넓이(약 66도) */
#define TWO_PI      6.2831853f
#define UNIT_PER_W  (104.0f / 240.0f)    /* 거리 1에 있는 벽의 높이 = 화면 너비 x 이 값(boss_view.c와 같다) */
#define CELL        12.0f            /* 글자 한 칸의 크기(U) */
#define FOG_K       fog_k            /* 멀수록 안개에 묻히는 빠르기. 맵마다 다르다(arena_set_look) */
#define WALL_H      BOSS_VIEW_WALL_H /* 벽의 높이(칸) */
#define STILL_MS    120              /* 눈이 이만큼 멈춰 있으면 배경을 제 해상도로 그린다 */

typedef struct { float r, g, b; } col_t;
typedef struct { float r, g, b, a; } acc_t;          /* 겹쳐 칠한 결과. 색에는 덮는 정도가 곱해져 있다 */

static col_t FOG = { 12.0f, 15.0f, 27.0f };         /* 먼 곳이 묻히는 색. 맵마다 다르다 */
static float fog_k = 0.075f, lamp_a = 1.12f, lamp_k = 0.34f;
static const rgb_t INK = { 235, 235, 225 }, DIM = { 150, 155, 170 }, KEY = { 250, 220, 70 }, SKY = { 70, 200, 220 };
/* 참가자 색: 로비, 규칙 카드, 판정 화면과 같은 색(ui/arcade.h의 ARCADE_SEAT, 자리 번호 순서) */
static rgb_t seat_rgb(const boss_view_t *v, int i)
{
    int k = v && i >= 0 && i < BOSS_PLAYERS && v->color[i] > 0 ? v->color[i] - 1 : i;
    return ARCADE_SEAT[(k % 3 + 3) % 3];
}

static uint8_t wall[BOSS_MAP][BOSS_MAP];
static int     have_map;
static float   zbuf[SCREEN_W * HD_MAX_SCALE];
/* 지금 그리는 그림에서: 상태 표시의 한 단위의 픽셀 수(U), 무기의 한 단위의 픽셀 수(G), 3D 화면의 위쪽 끝과 높이,
 * 지평선의 높이, 거리 1에 있는 벽의 높이 */
static float   U, G;
static int     VY, VH, VW;
static float   MID, UNIT, EZ;       /* EZ: 눈의 높이(칸). 서 있으면 BOSS_VIEW_EYE_H이고 뛰어오르면 높아진다 */

static void load_map(void)
{
    static boss_state_t tmp;
    boss_cfg_t c;
    boss_cfg_default(&c);
    boss_init(&tmp, &c, 0, 1, NULL);
    for (int y = 0; y < BOSS_MAP; y++)
        for (int x = 0; x < BOSS_MAP; x++) wall[y][x] = (uint8_t)boss_solid(&tmp, x, y);
    have_map = 1;
}

static int solid(int cx, int cy)
{
    return cx < 0 || cy < 0 || cx >= BOSS_MAP || cy >= BOSS_MAP || wall[cy][cx];
}

static inline float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
static inline float minf(float a, float b) { return a < b ? a : b; }
static inline float maxf(float a, float b) { return a > b ? a : b; }
static inline float smooth(float a, float b, float v) { float t = clamp01((v - a) / (b - a)); return t * t * (3.0f - 2.0f * t); }
static inline col_t cmix(col_t a, col_t b, float t) { return (col_t){ a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t }; }
static inline col_t cmul(col_t a, float k) { return (col_t){ a.r * k, a.g * k, a.b * k }; }
static inline uint8_t to8(float v) { return (uint8_t)(v < 0.0f ? 0.0f : (v > 255.0f ? 255.0f : v)); }

/* 두 수를 고르게 섞은 0~1의 값. 돌과 널빤지마다 밝기를 조금씩 다르게 하는 데 쓴다 */
static float hash2(int a, int b)
{
    uint32_t h = (uint32_t)a * 374761393u + (uint32_t)b * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 0xffffu) / 65535.0f;
}

/* 부드럽게 이어지는 무늬(0~1). 정수 자리마다 정해진 값을 두고 그 사이를 매끄럽게 잇는다 */
static float noise(float x, float y, int seed)
{
    float gx = floorf(x), gy = floorf(y), fx = x - gx, fy = y - gy;
    int ix = (int)gx, iy = (int)gy;
    fx = fx * fx * (3.0f - 2.0f * fx);
    fy = fy * fy * (3.0f - 2.0f * fy);
    float a = hash2(ix + seed * 57, iy), b = hash2(ix + 1 + seed * 57, iy);
    float c = hash2(ix + seed * 57, iy + 1), d = hash2(ix + 1 + seed * 57, iy + 1);
    return (a + (b - a) * fx) * (1.0f - fy) + (c + (d - c) * fx) * fy;
}

/* 결: 같은 무늬를 크기를 줄여 가며 세 층 겹친다(0~1). 큰 얼룩 위에 잔 알갱이가 얹힌다.
 * px는 무늬의 좌표 1이 화면에서 몇 픽셀인가다. 픽셀만큼 잘아진 층은 뺀다. 그런 층은 멀리서 어른거리기만 하고
 * 그림을 보내는 양만 늘린다 */
static float grain(float x, float y, int seed, float px)
{
    float w1 = clamp01((px - 2.0f) / 4.0f), w2 = clamp01((px / 2.3f - 2.0f) / 4.0f), w3 = clamp01((px / 5.1f - 2.0f) / 4.0f);
    float v = 0.5f;
    if (w1 > 0.0f) v += (noise(x, y, seed) - 0.5f) * 0.5f * w1;
    if (w2 > 0.0f) v += (noise(x * 2.3f, y * 2.3f, seed + 1) - 0.5f) * 0.3f * w2;
    if (w3 > 0.0f) v += (noise(x * 5.1f, y * 5.1f, seed + 2) - 0.5f) * 0.2f * w3;
    return v;
}

/* 화면 가운데가 더 밝다(손전등). x는 화면의 가로 자리 */
static inline float lamp(int x) { float r = ((float)x / (float)VW - 0.5f) * 2.0f; return lamp_a - lamp_k * r * r; }

static inline void px_set(image_t *im, int x, int y, col_t c)
{
    uint8_t *p = im->px + ((size_t)y * (size_t)im->w + (size_t)x) * 3;
    p[0] = to8(c.r); p[1] = to8(c.g); p[2] = to8(c.b);
}

static inline void px_mix(image_t *im, int x, int y, col_t c, float a)
{
    if (a <= 0.0f) return;
    uint8_t *p = im->px + ((size_t)y * (size_t)im->w + (size_t)x) * 3;
    if (a >= 1.0f) { p[0] = to8(c.r); p[1] = to8(c.g); p[2] = to8(c.b); return; }
    p[0] = to8((float)p[0] + (c.r - (float)p[0]) * a);
    p[1] = to8((float)p[1] + (c.g - (float)p[1]) * a);
    p[2] = to8((float)p[2] + (c.b - (float)p[2]) * a);
}

/* 겹쳐 칠한 것(acc)을 픽셀에 얹는다 */
static inline void px_over(image_t *im, int x, int y, const acc_t *o)
{
    if (o->a <= 0.003f) return;
    uint8_t *p = im->px + ((size_t)y * (size_t)im->w + (size_t)x) * 3;
    float k = 1.0f - o->a;
    p[0] = to8((float)p[0] * k + o->r); p[1] = to8((float)p[1] * k + o->g); p[2] = to8((float)p[2] * k + o->b);
}

/* c색을 cov만큼 위에 덧칠한다 */
static inline void over(acc_t *o, col_t c, float cov)
{
    if (cov <= 0.0f) return;
    if (cov > 1.0f) cov = 1.0f;
    o->r += (c.r - o->r) * cov; o->g += (c.g - o->g) * cov; o->b += (c.b - o->b) * cov;
    o->a += (1.0f - o->a) * cov;
}

#include "boss_arena_look.inc"

/* ---- 배경을 빨리 그리기 ---------------------------------------------------------------- */
/* 배경을 dst의 크기에 맞춰 그린다. 그리는 함수들이 보는 전역 값(화면의 크기, 지평선, 거리 1의 높이)을 dst에 맞췄다가
 * 되돌린다. zbuf에는 dst의 세로줄마다 벽까지의 거리가 남는다 */
static void render_background(image_t *dst, float px, float py, float dx, float dy)
{
    int vw = VW, vh = VH;
    float mid = MID, unit = UNIT;
    view_job_t job = { dst, px, py, dx, dy };
    VW = dst->w; VH = dst->h; MID = (float)dst->h * 0.5f; UNIT = (float)dst->w * UNIT_PER_W;
    par_for(VH, 8, arena_ground, &job);
    par_for(VW, 16, arena_walls, &job);
    VW = vw; VH = vh; MID = mid; UNIT = unit;
}

typedef struct { image_t *dst; const image_t *src; } double_job_t;

/* src의 줄들을 가로세로 두 배로 dst에 옮긴다 */
static void double_rows(int from, int to, void *arg)
{
    const double_job_t *j = arg;
    int w = j->src->w;
    for (int y = from; y < to; y++) {
        const uint8_t *s = j->src->px + (size_t)y * (size_t)w * 3;
        uint8_t *d = j->dst->px + (size_t)y * 2 * (size_t)j->dst->w * 3;
        for (int x = 0; x < w; x++, s += 3, d += 6) { d[0] = d[3] = s[0]; d[1] = d[4] = s[1]; d[2] = d[5] = s[2]; }
        d -= (size_t)w * 6;
        memcpy(d + (size_t)j->dst->w * 3, d, (size_t)w * 6);
    }
}

/* 배경을 im에 채운다. 배경은 눈의 자리, 방향, 높이로만 정해진다.
 *   눈이 지난 프레임과 달라졌다(움직이는 중) -> 절반 해상도로 그려 두 배로 키운다. 그릴 픽셀이 1/4이라 빠르고,
 *                                            같은 색이 두 픽셀씩 이어져서 보낼 양도 준다. 움직이는 동안은 거친 것이 보이지 않는다
 *   같은 눈으로 STILL_MS가 지났다(멈췄다)  -> 제 해상도로 그려서 따로 적어 둔다. 그 전까지는 절반 해상도의 것을 다시 쓴다
 *                                            (걷는 동안에도 틱 사이에는 눈이 같아서, 곧바로 제 해상도로 그리면 안 된다)
 *   적어 둔 것과 같다                      -> 적어 둔 것을 그대로 옮긴다(초파리만 움직일 때)
 * 적어 둘 그림을 못 만들면 늘 제 해상도로 그린다 */
static void draw_background(image_t *im, float px, float py, float ang, float dx, float dy)
{
    static image_t *kept, *half;
    static float k_px, k_py, k_ang, k_ez;
    static int k_ok, k_full;
    static double k_at;                              /* 눈이 마지막으로 달라진 때(ms) */
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    double now = (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
    size_t bytes = (size_t)im->w * (size_t)im->h * 3;
    if (kept && (kept->w != im->w || kept->h != im->h)) { image_free(kept); image_free(half); kept = half = NULL; k_ok = 0; }
    if (!kept) kept = image_new(im->w, im->h);
    if (!half) half = image_new(im->w / 2, im->h / 2);
    if (!kept || !half || (im->w & 1) || (im->h & 1)) { render_background(im, px, py, dx, dy); return; }
    if (bg_reset) { k_ok = 0; bg_reset = 0; }        /* 맵이 바뀌었거나 맵 뽑기의 카드를 그렸다 */
    int same = k_ok && k_px == px && k_py == py && k_ang == ang && k_ez == EZ;
    if (same && k_full) {
        memcpy(im->px, kept->px, bytes);             /* zbuf도 그때 것 그대로다 */
    } else if (same && now - k_at >= STILL_MS) {
        render_background(im, px, py, dx, dy);
        memcpy(kept->px, im->px, bytes);
        k_full = 1;
    } else {
        double_job_t job = { im, half };
        if (!same) {
            render_background(half, px, py, dx, dy);
            for (int x = im->w - 1; x >= 0; x--) zbuf[x] = zbuf[x / 2];
            k_px = px; k_py = py; k_ang = ang; k_ez = EZ;
            k_at = now;
            k_ok = 1;
            k_full = 0;
        }
        par_for(half->h, 16, double_rows, &job);
    }
}

/* ---- 모양 --------------------------------------------------------------------------- */
/* 타원이 그 점을 덮는 정도. (u, v)와 타원은 같은 단위이고 pp는 그 단위 하나의 픽셀 수다 */
static inline float in_ell(float u, float v, float cx, float cy, float rx, float ry, float pp)
{
    float nx = (u - cx) / rx, ny = (v - cy) / ry, f2 = nx * nx + ny * ny;
    if (f2 > 4.0f) return 0.0f;
    if (f2 < 0.04f) return 1.0f;
    float f = sqrtf(f2), g = sqrtf(nx * nx / (rx * rx) + ny * ny / (ry * ry)) / f;
    return clamp01(0.5f - (f - 1.0f) / g * pp);
}

/* 둥근 덩어리에 왼쪽 위 앞에서 빛을 비춘다. nx, ny는 덩어리의 가운데에서 가장자리까지를 -1~1로 본 자리다.
 * 밝기를 돌려주고, 번쩍이는 점의 세기를 spec에 준다 */
static inline float lit(float nx, float ny, float *spec)
{
    float nz2 = 1.0f - nx * nx - ny * ny, nz = nz2 > 0.0f ? sqrtf(nz2) : 0.0f;
    float diff = -0.42f * nx - 0.55f * ny + 0.72f * nz, h = -0.2265f * nx - 0.2967f * ny + 0.9277f * nz;
    if (spec) { h = h > 0.0f ? h * h : 0.0f; h *= h; h *= h; h *= h; *spec = h * h; }     /* 32제곱 */
    return 0.40f + 0.74f * (diff > 0.0f ? diff : 0.0f);
}

/* ---- 세워 그리는 것들 ---------------------------------------------------------------- */
typedef struct { float x, y, depth, side; int kind, idx; } thing_t;   /* kind 0: 초파리, 1: 참가자, 2: 끈끈이, 3: 먹이 */

/* 바닥에 깔리는 둥근 얼룩(그림자, 끈끈이 웅덩이). (cx, fy)는 발밑, rx는 가로 반지름(픽셀) */
static void blot(image_t *im, const thing_t *t, float cx, float fy, float rx, col_t col, float strength)
{
    float ry = rx * 0.22f;
    int x0 = (int)floorf(cx - rx), x1 = (int)ceilf(cx + rx), y0 = (int)floorf(fy - ry), y1 = (int)ceilf(fy + ry);
    if (x0 < 0) x0 = 0;
    if (x1 > VW) x1 = VW;
    if (y0 < VY) y0 = VY;
    if (y1 > VY + VH) y1 = VY + VH;
    for (int x = x0; x < x1; x++) {
        if (t->depth >= zbuf[x]) continue;
        float nx = ((float)x + 0.5f - cx) / rx;
        for (int y = y0; y < y1; y++) {
            float ny = ((float)y + 0.5f - fy) / ry, f = nx * nx + ny * ny;
            if (f < 1.0f) px_mix(im, x, y, col, strength * (1.0f - f));
        }
    }
}

static void shadow(image_t *im, const thing_t *t, float cx, float fy, float rx, float strength)
{
    blot(im, t, cx, fy, rx, (col_t){ 0, 0, 0 }, strength);
}

/* ---- 바닥에 긋는 예고 ------------------------------------------------------------------- */
/* 돌진의 띠와 날갯짓의 고리는 바닥에 그린 표시다. 바닥 캐스팅(ground_rows)과 같은 식으로 화면의 줄마다 그 줄이 가리키는
 * 바닥의 선분을 구하고, 그 선분이 표시와 겹치는 가로 범위만 픽셀마다 칠한다. 벽 너머의 바닥(zbuf보다 먼 곳)은 칠하지
 * 않는다. 배경을 적어 두는 것(draw_background)과 따로 그 위에 얹으므로, 표시가 있어도 배경은 다시 그리지 않는다.
 * 가장자리는 픽셀이 바닥에서 덮는 길이(가로와 깊이 쪽 가운데 큰 것)만큼 부드럽게 칠한다 */
typedef struct {
    float ax, ay, bx, by;            /* 그 줄의 바닥: x번째 픽셀의 가운데는 (ax + bx x, ay + by x) */
    float dist, fp, fade;            /* 눈에서의 거리, 픽셀 하나가 바닥에서 덮는 길이, 멀어서 흐려지는 몫 */
} floor_row_t;

static int floor_row(int y, float px, float py, float dx, float dy, floor_row_t *r)
{
    float p = (float)y + 0.5f - MID;
    if (p < 0.5f) return 0;                          /* 지평선 위(천장) */
    float plx = -dy * PLANE, ply = dx * PLANE, lx = dx - plx, ly = dy - ply;
    r->dist = EZ * UNIT / p;
    r->bx = r->dist * 2.0f * plx / (float)VW;
    r->by = r->dist * 2.0f * ply / (float)VW;
    r->ax = px + r->dist * lx + r->bx * 0.5f;
    r->ay = py + r->dist * ly + r->by * 0.5f;
    r->fp = maxf(sqrtf(r->bx * r->bx + r->by * r->by), r->dist / p);
    r->fade = 0.45f + 0.55f * expf(-r->dist * FOG_K);
    return 1;
}

/* f0 + f1 x가 [lo, hi] 안인 x의 범위를 [*x0, *x1)에 좁힌다 */
static void clip_lin(float f0, float f1, float lo, float hi, float *x0, float *x1)
{
    if (fabsf(f1) < 1e-9f) { if (f0 < lo || f0 > hi) *x1 = *x0; return; }
    float a = (lo - f0) / f1, b = (hi - f0) / f1;
    if (a > b) { float t = a; a = b; b = t; }
    if (a > *x0) *x0 = a;
    if (b + 1.0f < *x1) *x1 = b + 1.0f;
}

/* 돌진의 띠: 초파리가 달려갈 길. 바탕은 옅게, 겨누기가 지난 만큼(초파리 쪽부터) 짙게 채운다. 다 차면 달린다.
 * 양쪽 가장자리와 멈추는 끝에 선을 긋고, 안에는 달려갈 쪽을 가리키는 꺾쇠(>)를 한 칸마다 둔다. 깜빡이지 않는다 */
static void draw_lane(image_t *im, const boss_charge_fx_t *fx, float px, float py, float dx, float dy)
{
    static const col_t base = { 255, 104, 40 }, edge = { 255, 176, 72 }, mark = { 255, 222, 130 };
    float ux = fx->x1 - fx->x0, uy = fx->y1 - fx->y0, len = sqrtf(ux * ux + uy * uy), hw = fx->half;
    if (len < 0.05f) return;
    ux /= len; uy /= len;
    float nx = -uy, ny = ux, filled = fx->ready * len;
    for (int y = VY; y < VY + VH; y++) {
        floor_row_t r;
        if (!floor_row(y, px, py, dx, dy, &r)) continue;
        float sa = (r.ax - fx->x0) * ux + (r.ay - fx->y0) * uy, ta = r.bx * ux + r.by * uy;     /* 띠를 따라 */
        float sb = (r.ax - fx->x0) * nx + (r.ay - fx->y0) * ny, tb = r.bx * nx + r.by * ny;     /* 띠를 가로질러 */
        float m = r.fp * 1.5f, x0 = 0.0f, x1 = (float)VW;
        clip_lin(sa, ta, -m, len + m, &x0, &x1);
        clip_lin(sb, tb, -hw - m, hw + m, &x0, &x1);
        int i0 = (int)floorf(x0), i1 = (int)ceilf(x1);
        if (i0 < 0) i0 = 0;
        if (i1 > VW) i1 = VW;
        float lw = maxf(0.035f, r.fp * 1.2f);                                /* 선의 굵기(칸). 멀어도 한 픽셀은 넘게 */
        for (int x = i0; x < i1; x++) {
            if (r.dist >= zbuf[x]) continue;                                 /* 벽 너머 */
            float a = sa + ta * (float)x, b = fabsf(sb + tb * (float)x);
            float inside = clamp01(0.5f + minf(minf(a, len - a), hw - b) / r.fp);
            if (inside <= 0.0f) continue;
            float k = filled > 0.0f ? clamp01(0.5f + (filled - a) / r.fp) : 0.0f;            /* 채워진 몫 */
            px_mix(im, x, y, base, inside * (0.10f + 0.20f * k) * r.fade);
            /* 꺾쇠: 끝이 앞을 향한 V. 초파리 몸 밖(0.9칸)부터 한 칸마다 */
            float q = a - 0.9f + 0.55f * b / hw;
            if (q > -0.3f && b < hw * 0.72f && a < len - 0.15f) {
                float c = fabsf(q - floorf(q + 0.5f)) * 0.85f;                 /* 가장 가까운 꺾쇠까지(칸) */
                px_mix(im, x, y, mark, clamp01(0.5f + (lw * 0.5f - c) / r.fp) * inside * (0.30f + 0.50f * k) * r.fade);
            }
            /* 가장자리와 끝의 선 */
            float e = minf(fabsf(hw - b), fabsf(len - a));
            px_mix(im, x, y, edge, clamp01(0.5f + (lw * 0.5f - e) / r.fp) * clamp01(0.5f + (hw + lw - b) / r.fp) * 0.9f * r.fade);
        }
    }
}

/* 날갯짓의 고리: 밀려나는 넓이(wave_radius). 날갯짓이 가까워질수록 짙어진다(left는 남은 틱) */
static void draw_wave_ring(image_t *im, float fx, float fy, float rad, int left, float px, float py, float dx, float dy)
{
    static const col_t ring = { 245, 252, 255 }, fill = { 215, 238, 255 };
    float near = 1.0f - (float)left / (float)BOSS_VIEW_WAVE_WARN;
    for (int y = VY; y < VY + VH; y++) {
        floor_row_t r;
        if (!floor_row(y, px, py, dx, dy, &r)) continue;
        /* |(a + b x) - 가운데|가 rad + 여유 안인 x: x의 이차식 */
        float ox = r.ax - fx, oy = r.ay - fy, R = rad + r.fp * 2.0f + 0.1f;
        float qa = r.bx * r.bx + r.by * r.by, qb = 2.0f * (ox * r.bx + oy * r.by), qc = ox * ox + oy * oy - R * R;
        float disc = qb * qb - 4.0f * qa * qc;
        if (qa < 1e-12f || disc < 0.0f) continue;
        float sq = sqrtf(disc), x0 = (-qb - sq) / (2.0f * qa), x1 = (-qb + sq) / (2.0f * qa) + 1.0f;
        int i0 = x0 < 0.0f ? 0 : (int)x0, i1 = x1 > (float)VW ? VW : (int)x1;
        float lw = maxf(0.12f, r.fp * 1.4f);
        for (int x = i0; x < i1; x++) {
            if (r.dist >= zbuf[x]) continue;
            float wx = ox + r.bx * (float)x, wy = oy + r.by * (float)x, d = sqrtf(wx * wx + wy * wy);
            px_mix(im, x, y, fill, clamp01(0.5f + (rad - d) / r.fp) * (0.12f + 0.18f * near) * r.fade);
            px_mix(im, x, y, ring, clamp01(0.5f + (lw * 0.5f - fabsf(d - rad)) / r.fp) * (0.7f + 0.3f * near) * r.fade);
        }
    }
}

/* 바닥의 예고 둘. 날갯짓의 고리를 먼저, 돌진의 띠를 위에 */
static void draw_floor_marks(image_t *im, const boss_snap_t *b, const boss_view_t *v, float px, float py, float dx, float dy)
{
    boss_charge_fx_t fx;
    int w = boss_view_wave_warn(b);
    if (w >= 0) {
        float rad = v->cfg ? v->cfg->wave_radius : 3.0f;
        draw_wave_ring(im, (float)b->fly.x / BOSS_FIX, (float)b->fly.y / BOSS_FIX, rad, w, px, py, dx, dy);
    }
    if (boss_view_charge(b, v->cfg, &fx)) draw_lane(im, &fx, px, py, dx, dy);
}

/* 돌진 예고의 "!": 세로로 선 둥근 막대와 그 밑의 점. 어두운 테를 먼저 두르고 노랗게 채운다. (cx, by)는 밑의 점의 아래 끝,
 * h는 높이(픽셀), pop은 크기의 배율(처음 두 틱은 크게 찍힌다) */
static void bang(image_t *im, float cx, float by, float h, float pop)
{
    h *= pop;
    float top = by - h, stem_end = by - h * 0.34f, dot = by - h * 0.1f;
    const rgb_t ink = hd_rgb(40, 16, 8), yel = hd_rgb(255, 214, 64);
    float o = maxf(h * 0.06f, 1.5f);
    hd_capsule(im, cx, top + h * 0.13f, cx, stem_end, h * 0.15f + o, h * 0.09f + o, ink, 1.0f);
    hd_ellipse(im, cx, dot, h * 0.11f + o, h * 0.11f + o, ink, 1.0f);
    hd_capsule(im, cx, top + h * 0.13f, cx, stem_end, h * 0.15f, h * 0.09f, yel, 1.0f);
    hd_ellipse(im, cx, dot, h * 0.11f, h * 0.11f, yel, 1.0f);
}

/* ---- 둥근 모형 ------------------------------------------------------------------------- */
/* 초파리와 다른 참가자는 둥근 덩어리 수십 개로 된 모형이다: 타원체(머리, 겹눈, 가슴, 배, 몸), 둥근 막대(다리의 마디,
 * 센털, 팔다리), 얇은 판(날개, 파리채의 머리). 화면의 점마다 보는 방향으로 곧은 선을 그어 가장 먼저 닿는 덩어리를 찾는다.
 * 선들은 서로 나란하다(모형이 작아서 원근을 넣지 않아도 어색하지 않다).
 * 덩어리는 그리기 전에 한 번 화면의 좌표(오른쪽 a, 위 b, 안쪽 t. 단위는 칸, 원점은 모형의 발밑)로 옮겨 둔다. 그러면 한
 * 점에서 그은 선은 t축과 나란해서, 타원체와 만나는 곳은 t의 이차식 하나로, 판과 만나는 곳은 (a, b)의 일차식으로 나온다.
 * 판은 비쳐 보이는 것이라, 가장 앞의 덩어리보다 앞에 있는 것만 모아 두었다가 먼 것부터 얹는다.
 * 가장자리: 픽셀마다 두 점을 떠 보고, 둘이 다른 것에 닿았을 때만 네 점을 떠서 섞는다.
 * 줄을 32픽셀씩 나눈 토막마다 거기에 걸친 덩어리만 추려서 본다(rm_rows). 초파리가 화면을 채울 때도 한 점에서 견주는
 * 덩어리는 열 개 남짓이다. */
enum { RP_ELL, RP_CAP, RP_PLATE };
#define RM_PRIMS  96
#define RM_PLATES 14                 /* 한 점에서 겹쳐 보는 판의 수의 한도(날개 둘이 여섯 장씩 번진 것 + 여유) */

typedef struct {
    int   kind, mat, side, part;     /* side: 왼쪽 -1, 오른쪽 1. part: 같은 재질 안의 번호(다리의 마디, 날개의 몇째 장) */
    float x0, x1, y0, y1;            /* 화면에서 차지하는 네모(픽셀) */
    float c[3], L[9], Q[6], rad;     /* 타원체: 가운데, 화면 좌표를 단위 공의 좌표로 바꾸는 행렬, L^T L(00 11 22 01 02 12), 평균 반지름 */
    float pa[3], ba[3], r, baba;     /* 둥근 막대: 한 끝, 다른 끝까지, 반지름 */
    float pt[3], pu[3], pv[3];       /* 판: 깊이와 판 위의 좌표 u, v = k0 + k1 a + k2 b */
    float nrm[3], len, wid, w, fp;   /* 판: 법선, 길이(u는 0~len), 너비(v는 -wid~wid), 덮는 몫, 한 픽셀이 판에서 덮는 길이 */
} rprim_t;

typedef struct {
    float rv[3], up[3], dir[3];      /* 모형의 좌표로 본 화면의 오른쪽, 위, 안쪽 */
    float cx, fy, S;                 /* 모형의 원점이 오는 화면의 자리(픽셀), 한 칸의 픽셀 수 */
    float minr;                      /* 둥근 막대의 가장 작은 반지름. 픽셀보다 가늘면 끊겨 보인다 */
    int   n;
    rprim_t p[RM_PRIMS];
} rmodel_t;

/* 한 점에서 닿은 것. n은 화면 좌표의 법선(x 오른쪽, y 위, z 나를 향함), q는 덩어리 안의 좌표(타원체는 단위 공 위의 점,
 * 막대는 q[0]에 막대를 따라 간 몫). 판은 앞에 있는 것들의 번호와 판 위의 좌표 */
typedef struct {
    int   id, np;
    float a, b, t, n[3], q[3];
    int   pid[RM_PLATES];
    float pt[RM_PLATES], pu[RM_PLATES], pv[RM_PLATES];
} rhit_t;

static inline float dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

static void rm_begin(rmodel_t *m, const float rv[3], const float up[3], const float dir[3], float cx, float fy, float S)
{
    for (int k = 0; k < 3; k++) { m->rv[k] = rv[k]; m->up[k] = up[k]; m->dir[k] = dir[k]; }
    m->cx = cx; m->fy = fy; m->S = S;
    m->minr = 0.55f / S;
    m->n = 0;
}

/* 모형의 좌표를 화면의 좌표로 */
static inline void rm_view(const rmodel_t *m, const float p[3], float o[3])
{
    o[0] = dot3(p, m->rv); o[1] = dot3(p, m->up); o[2] = dot3(p, m->dir);
}

static rprim_t *rm_add(rmodel_t *m, int kind, int mat, int side, int part)
{
    if (m->n >= RM_PRIMS) return NULL;
    rprim_t *P = &m->p[m->n++];
    P->kind = kind; P->mat = mat; P->side = side; P->part = part;
    return P;
}

static void rm_box(const rmodel_t *m, rprim_t *P, float a0, float a1, float b0, float b1)
{
    P->x0 = m->cx + a0 * m->S - 1.0f; P->x1 = m->cx + a1 * m->S + 1.0f;
    P->y0 = m->fy - b1 * m->S - 1.0f; P->y1 = m->fy - b0 * m->S + 1.0f;
}

/* 화면의 축 a(모형의 좌표)를, 머리를 pitch만큼 들고 오른쪽으로 roll만큼 기울인 몸의 좌표로 바꾼다.
 * 모형의 좌표는 x가 앞, y가 오른쪽, z가 위다 */
static void to_body(const float a[3], float pitch, float roll, float out[3])
{
    float cp = cosf(pitch), sp = sinf(pitch), cr = cosf(roll), sr = sinf(roll);
    float x = cp * a[0] + sp * a[2], y = a[1], z = -sp * a[0] + cp * a[2];
    out[0] = x;
    out[1] = cr * y - sr * z;
    out[2] = sr * y + cr * z;
}

/* 축 셋: 앞(x)을 위로 pitch만큼 들고 오른쪽으로 yaw만큼 돌린 뒤, 앞을 축으로 roll만큼 굴린다(오른쪽이 올라간다) */
static void axes(float yaw, float pitch, float roll, float ax[3][3])
{
    float cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch), cr = cosf(roll), sr = sinf(roll);
    const float f[3] = { cp * cy, cp * sy, sp }, r[3] = { -sy, cy, 0.0f }, u[3] = { -sp * cy, -sp * sy, cp };
    for (int k = 0; k < 3; k++) {
        ax[0][k] = f[k];
        ax[1][k] = cr * r[k] + sr * u[k];
        ax[2][k] = -sr * r[k] + cr * u[k];
    }
}

/* 타원체. c는 가운데, ax는 세 축(모형의 좌표, 길이 1, 서로 수직), r은 축마다의 반지름 */
static void rm_ell(rmodel_t *m, int mat, int side, int part, const float c[3], const float ax[3][3], const float r[3])
{
    rprim_t *P = rm_add(m, RP_ELL, mat, side, part);
    if (!P) return;
    float ha = 0.0f, hb = 0.0f;
    rm_view(m, c, P->c);
    for (int i = 0; i < 3; i++) {
        float v[3];
        rm_view(m, ax[i], v);
        for (int k = 0; k < 3; k++) P->L[3 * i + k] = v[k] / r[i];
        ha += r[i] * r[i] * v[0] * v[0];
        hb += r[i] * r[i] * v[1] * v[1];
    }
    const float *L = P->L;
    P->Q[0] = L[0] * L[0] + L[3] * L[3] + L[6] * L[6];
    P->Q[1] = L[1] * L[1] + L[4] * L[4] + L[7] * L[7];
    P->Q[2] = L[2] * L[2] + L[5] * L[5] + L[8] * L[8];
    P->Q[3] = L[0] * L[1] + L[3] * L[4] + L[6] * L[7];
    P->Q[4] = L[0] * L[2] + L[3] * L[5] + L[6] * L[8];
    P->Q[5] = L[1] * L[2] + L[4] * L[5] + L[7] * L[8];
    P->rad = (r[0] + r[1] + r[2]) / 3.0f;
    ha = sqrtf(ha); hb = sqrtf(hb);
    rm_box(m, P, P->c[0] - ha, P->c[0] + ha, P->c[1] - hb, P->c[1] + hb);
}

/* 축이 모형의 축과 같은 타원체 */
static void rm_ell0(rmodel_t *m, int mat, int side, int part, const float c[3], const float r[3])
{
    static const float I[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
    rm_ell(m, mat, side, part, c, I, r);
}

/* 둥근 막대: a에서 b까지, 반지름 r */
static void rm_cap(rmodel_t *m, int mat, int side, int part, const float a[3], const float b[3], float r)
{
    rprim_t *P = rm_add(m, RP_CAP, mat, side, part);
    if (!P) return;
    float pb[3];
    if (r < m->minr) r = m->minr;
    rm_view(m, a, P->pa);
    rm_view(m, b, pb);
    for (int k = 0; k < 3; k++) P->ba[k] = pb[k] - P->pa[k];
    P->r = r;
    P->baba = dot3(P->ba, P->ba);
    rm_box(m, P, minf(P->pa[0], pb[0]) - r, maxf(P->pa[0], pb[0]) + r, minf(P->pa[1], pb[1]) - r, maxf(P->pa[1], pb[1]) + r);
}

/* 얇은 판. h는 뿌리, e1은 판을 따라 뻗는 쪽, e2는 판 위에서 그에 수직인 쪽(모형의 좌표, 길이 1).
 * 판의 좌표 u는 e1 쪽으로 0~len, v는 e2 쪽으로 -wid~wid다. w는 덮는 몫(번진 날개는 여러 장이 나눠 가진다) */
static void rm_plate(rmodel_t *m, int mat, int side, int part, const float h[3], const float e1[3], const float e2[3],
                     float len, float wid, float w)
{
    float H[3], E1[3], E2[3], N[3];
    rm_view(m, h, H); rm_view(m, e1, E1); rm_view(m, e2, E2);
    N[0] = E1[1] * E2[2] - E1[2] * E2[1];
    N[1] = E1[2] * E2[0] - E1[0] * E2[2];
    N[2] = E1[0] * E2[1] - E1[1] * E2[0];
    if (fabsf(N[2]) < 0.03f) return;                 /* 옆으로 선 판은 선 하나라 그리지 않는다 */
    rprim_t *P = rm_add(m, RP_PLATE, mat, side, part);
    if (!P) return;
    /* 판 위의 점: (a - H0) N0 + (b - H1) N1 + (t - H2) N2 = 0 */
    P->pt[0] = H[2] + (H[0] * N[0] + H[1] * N[1]) / N[2];
    P->pt[1] = -N[0] / N[2];
    P->pt[2] = -N[1] / N[2];
    float he1 = dot3(H, E1), he2 = dot3(H, E2);
    P->pu[0] = E1[2] * P->pt[0] - he1; P->pu[1] = E1[0] + E1[2] * P->pt[1]; P->pu[2] = E1[1] + E1[2] * P->pt[2];
    P->pv[0] = E2[2] * P->pt[0] - he2; P->pv[1] = E2[0] + E2[2] * P->pt[1]; P->pv[2] = E2[1] + E2[2] * P->pt[2];
    for (int k = 0; k < 3; k++) P->nrm[k] = N[k];
    P->len = len; P->wid = wid; P->w = w;
    P->fp = maxf(sqrtf(P->pu[1] * P->pu[1] + P->pu[2] * P->pu[2]), sqrtf(P->pv[1] * P->pv[1] + P->pv[2] * P->pv[2])) / m->S;
    float a0 = 1e9f, a1 = -1e9f, b0 = 1e9f, b1 = -1e9f;
    for (int k = 0; k < 4; k++) {
        float u = (k & 1) ? len : 0.0f, v = (k & 2) ? wid : -wid;
        float pa = H[0] + E1[0] * u + E2[0] * v, pb = H[1] + E1[1] * u + E2[1] * v;
        a0 = minf(a0, pa); a1 = maxf(a1, pa); b0 = minf(b0, pb); b1 = maxf(b1, pb);
    }
    rm_box(m, P, a0, a1, b0, b1);
}

/* 둥근 막대와 만나는 깊이(없으면 1e9). 원기둥과 먼저 만나 보고, 끝을 넘었으면 그 끝의 공과 만난다 */
static float cap_hit(const rprim_t *P, float a, float b)
{
    float o0 = a - P->pa[0], o1 = b - P->pa[1], o2 = -P->pa[2], rr = P->r * P->r;
    float bard = P->ba[2], qa = P->baba - bard * bard;
    if (qa > 1e-6f * P->baba && P->baba > 1e-12f) {
        float baoa = P->ba[0] * o0 + P->ba[1] * o1 + P->ba[2] * o2, oaoa = o0 * o0 + o1 * o1 + o2 * o2;
        float qb = P->baba * o2 - baoa * bard, qc = P->baba * oaoa - baoa * baoa - rr * P->baba, hh = qb * qb - qa * qc;
        if (hh < 0.0f) return 1e9f;
        float t = (-qb - sqrtf(hh)) / qa, y = baoa + t * bard;
        if (y > 0.0f && y < P->baba) return t;
        if (y > 0.0f) { o0 -= P->ba[0]; o1 -= P->ba[1]; o2 -= P->ba[2]; }
    } else if (bard < 0.0f) {                        /* 막대가 나를 향해 섰다: 가까운 끝의 공 */
        o0 -= P->ba[0]; o1 -= P->ba[1]; o2 -= P->ba[2];
    }
    float h2 = rr - o0 * o0 - o1 * o1;
    return h2 > 0.0f ? -o2 - sqrtf(h2) : 1e9f;
}

static int plate_in(const rprim_t *P, float u, float v);

/* 화면의 점 (sx, sy)(픽셀)에서 그은 선이 닿는 것을 찾는다. ids는 이 점이 든 토막에 걸친 덩어리들이다.
 * 무엇에 닿았는지를 한 수로 돌려준다(아무것도 없으면 0). 두 점의 수가 같으면 같은 것들을 보고 있는 것이다 */
static int rm_cast(const rmodel_t *m, const uint8_t *ids, int k, float sx, float sy, rhit_t *h)
{
    float a = (sx - m->cx) / m->S, b = (m->fy - sy) / m->S, best = 1e9f;
    int win = -1, mask = 0;
    for (int i = 0; i < k; i++) {
        const rprim_t *P = &m->p[ids[i]];
        if (sx < P->x0 || sx >= P->x1 || P->kind == RP_PLATE) continue;
        float t;
        if (P->kind == RP_ELL) {
            const float *Q = P->Q;
            float e0 = a - P->c[0], e1 = b - P->c[1], e2 = -P->c[2];
            float B = Q[4] * e0 + Q[5] * e1 + Q[2] * e2;
            float C = Q[0] * e0 * e0 + Q[1] * e1 * e1 + Q[2] * e2 * e2 + 2.0f * (Q[3] * e0 * e1 + Q[4] * e0 * e2 + Q[5] * e1 * e2) - 1.0f;
            float D = B * B - Q[2] * C;
            if (D < 0.0f) continue;
            t = (-B - sqrtf(D)) / Q[2];
        } else {
            t = cap_hit(P, a, b);
        }
        if (t < best) { best = t; win = ids[i]; }
    }
    h->id = win; h->a = a; h->b = b; h->t = best; h->np = 0;
    if (win >= 0) {                                  /* 닿은 곳의 법선과 덩어리 안의 좌표 */
        const rprim_t *P = &m->p[win];
        float n[3];
        if (P->kind == RP_ELL) {
            float e[3] = { a - P->c[0], b - P->c[1], best - P->c[2] };
            for (int i = 0; i < 3; i++) h->q[i] = P->L[3 * i] * e[0] + P->L[3 * i + 1] * e[1] + P->L[3 * i + 2] * e[2];
            for (int c = 0; c < 3; c++) n[c] = P->L[c] * h->q[0] + P->L[3 + c] * h->q[1] + P->L[6 + c] * h->q[2];
        } else {
            float p[3] = { a - P->pa[0], b - P->pa[1], best - P->pa[2] };
            float s = P->baba > 1e-12f ? clamp01(dot3(p, P->ba) / P->baba) : 0.0f;
            for (int c = 0; c < 3; c++) n[c] = p[c] - P->ba[c] * s;
            h->q[0] = s; h->q[1] = h->q[2] = 0.0f;
        }
        float l = sqrtf(dot3(n, n));
        l = l > 1e-12f ? 1.0f / l : 0.0f;
        h->n[0] = n[0] * l; h->n[1] = n[1] * l; h->n[2] = -n[2] * l;
    }
    for (int i = 0; i < k; i++) {                    /* 그보다 앞에 있는 판 */
        const rprim_t *P = &m->p[ids[i]];
        if (P->kind != RP_PLATE || sx < P->x0 || sx >= P->x1) continue;
        float t = P->pt[0] + P->pt[1] * a + P->pt[2] * b;
        if (t >= best) continue;
        float u = P->pu[0] + P->pu[1] * a + P->pu[2] * b, v = P->pv[0] + P->pv[1] * a + P->pv[2] * b;
        if (!plate_in(P, u, v)) continue;
        mask |= P->side > 0 ? 2 : 1;
        if (h->np < RM_PLATES) {
            h->pid[h->np] = ids[i]; h->pt[h->np] = t; h->pu[h->np] = u; h->pv[h->np] = v;
            h->np++;
        }
    }
    return (win + 1) * 4 + mask;
}

/* 판들을 먼 것부터 늘어놓는다 */
static void rm_sort_plates(rhit_t *h)
{
    for (int i = 1; i < h->np; i++)
        for (int j = i; j > 0 && h->pt[j] > h->pt[j - 1]; j--) {
            int ti = h->pid[j]; h->pid[j] = h->pid[j - 1]; h->pid[j - 1] = ti;
            float tf = h->pt[j]; h->pt[j] = h->pt[j - 1]; h->pt[j - 1] = tf;
            tf = h->pu[j]; h->pu[j] = h->pu[j - 1]; h->pu[j - 1] = tf;
            tf = h->pv[j]; h->pv[j] = h->pv[j - 1]; h->pv[j - 1] = tf;
        }
}

/* 그리는 일 하나. shade는 닿은 것의 색(덮는 정도가 곱해진 것), post는 그 뒤에 덧칠하는 것(없으면 NULL) */
typedef struct {
    image_t *im;
    const rmodel_t *m;
    acc_t (*shade)(const void *ctx, const rhit_t *h);
    void (*post)(const void *ctx, int x, int y, acc_t *o);
    const void *ctx;
    float depth;
    int   x0, x1, y0, y1, whole;     /* whole: 덩어리가 없는 곳까지 줄 전체를 본다(post가 모형 밖에도 칠할 때) */
} rjob_t;

/* 줄 하나를 32픽셀씩 토막 내어, 토막마다 거기에 걸친 덩어리만 적어 둔다. 한 점에서는 그 토막의 것만 견준다
 * (다리와 센털이 많아서 줄 전체의 것을 다 보면 점마다 수십 개를 견주게 된다) */
#define RM_TILE   32
#define RM_TILES  ((SCREEN_W * HD_MAX_SCALE + RM_TILE - 1) / RM_TILE + 1)

static void rm_rows(int from, int to, void *arg)
{
    const rjob_t *j = arg;
    const rmodel_t *m = j->m;
    uint8_t tl[RM_TILES][RM_PRIMS];
    int tn[RM_TILES];
    for (int y = j->y0 + from; y < j->y0 + to; y++) {
        float lo = 1e9f, hi = -1e9f;
        int any = 0, nt = (j->x1 - j->x0 + RM_TILE - 1) / RM_TILE;
        if (nt > RM_TILES) nt = RM_TILES;
        for (int t = 0; t < nt; t++) tn[t] = 0;
        for (int i = 0; i < m->n; i++) {
            const rprim_t *P = &m->p[i];
            if (!((float)y + 1.0f > P->y0 && (float)y < P->y1)) continue;
            int t0 = (int)floorf((P->x0 - (float)j->x0) / RM_TILE), t1 = (int)floorf((P->x1 - (float)j->x0) / RM_TILE);
            if (t0 < 0) t0 = 0;
            if (t1 >= nt) t1 = nt - 1;
            for (int t = t0; t <= t1; t++) tl[t][tn[t]++] = (uint8_t)i;
            lo = minf(lo, P->x0);
            hi = maxf(hi, P->x1);
            any = 1;
        }
        if (!any && !j->whole) continue;
        int xa = j->x0, xb = j->x1;
        if (!j->whole) {
            if ((float)xa < lo) xa = (int)floorf(lo);
            if ((float)xb > hi) xb = (int)ceilf(hi);
            if (xa < j->x0) xa = j->x0;
            if (xb > j->x1) xb = j->x1;
        }
        for (int x = xa; x < xb; x++) {
            if (j->depth >= zbuf[x]) continue;
            acc_t o = { 0, 0, 0, 0 };
            int t = (x - j->x0) / RM_TILE;
            if (any && (float)x + 1.0f > lo && (float)x < hi && t < nt && tn[t]) {
                const uint8_t *ids = tl[t];
                int k = tn[t];
                rhit_t A, B;
                int ia = rm_cast(m, ids, k, (float)x + 0.25f, (float)y + 0.25f, &A);
                int ib = rm_cast(m, ids, k, (float)x + 0.75f, (float)y + 0.75f, &B);
                if (ia == ib) {
                    if (ia) o = j->shade(j->ctx, &A);
                } else {                             /* 가장자리: 네 점을 섞는다 */
                    rhit_t C, D;
                    rm_cast(m, ids, k, (float)x + 0.75f, (float)y + 0.25f, &C);
                    rm_cast(m, ids, k, (float)x + 0.25f, (float)y + 0.75f, &D);
                    const rhit_t *all[4] = { &A, &B, &C, &D };
                    for (int q = 0; q < 4; q++) {
                        if (all[q]->id < 0 && !all[q]->np) continue;
                        acc_t p = j->shade(j->ctx, all[q]);
                        o.r += p.r * 0.25f; o.g += p.g * 0.25f; o.b += p.b * 0.25f; o.a += p.a * 0.25f;
                    }
                }
            }
            if (j->post) j->post(j->ctx, x, y, &o);
            px_over(j->im, x, y, &o);
        }
    }
}

static void rm_draw(rjob_t *j)
{
    const rmodel_t *m = j->m;
    if (!j->whole) {                                 /* 덩어리들이 차지한 네모 */
        float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
        for (int i = 0; i < m->n; i++) {
            x0 = minf(x0, m->p[i].x0); x1 = maxf(x1, m->p[i].x1);
            y0 = minf(y0, m->p[i].y0); y1 = maxf(y1, m->p[i].y1);
        }
        j->x0 = (int)floorf(maxf(x0, -1.0f)); j->x1 = (int)ceilf(minf(x1, (float)VW + 1.0f));
        j->y0 = (int)floorf(maxf(y0, (float)VY - 1.0f)); j->y1 = (int)ceilf(minf(y1, (float)(VY + VH) + 1.0f));
    }
    if (j->x0 < 0) j->x0 = 0;
    if (j->x1 > VW) j->x1 = VW;
    if (j->y0 < VY) j->y0 = VY;
    if (j->y1 > VY + VH) j->y1 = VY + VH;
    if (j->x1 > j->x0 && j->y1 > j->y0) par_for(j->y1 - j->y0, 8, rm_rows, j);
}

/* 빛. 위에서(조금 왼쪽 앞에서) 오는 빛, 내 쪽에서 비추는 손전등, 위아래로 다른 어스름, 반짝임, 가장자리의 빛.
 * n은 화면 좌표의 법선(x 오른쪽, y 위, z 나를 향함). gloss는 반짝임의 세기, rim은 가장자리 빛의 색과 세기 */
#define LGT_X (-0.36f)
#define LGT_Y 0.80f
#define LGT_Z 0.48f

static col_t light_round(col_t base, const float n[3], float gloss, col_t rim, float rim_k)
{
    float dif = n[0] * LGT_X + n[1] * LGT_Y + n[2] * LGT_Z;
    float wrap = clamp01((dif + 0.3f) / 1.3f);                   /* 빛이 넘어가는 곳을 부드럽게(속이 비치는 몸처럼) */
    float k = 0.18f + 0.06f * n[1] + 0.72f * wrap + 0.26f * maxf(n[2], 0.0f);
    col_t c = cmul(base, k);
    /* 반짝임: 빛과 눈의 가운데 쪽을 향한 곳. 잔털이 덮인 큐티클과 천이라 넓고 옅은 윤기다(16제곱) */
    const float hx = LGT_X, hy = LGT_Y, hz = LGT_Z + 1.0f, hn = 0.6097f;    /* 1 / |(hx, hy, hz)| */
    float s = maxf((n[0] * hx + n[1] * hy + n[2] * hz) * hn, 0.0f);
    s *= s; s *= s; s *= s; s *= s;
    s *= gloss * 255.0f;
    /* 가장자리 빛: 나를 비껴 향한 곳, 위쪽과 빛이 오는 쪽일수록 세다. 벽돌과 바닥 앞에서 윤곽이 서게 한다 */
    float e = 1.0f - maxf(n[2], 0.0f);
    e = e * e;
    e = e * e * clamp01(0.45f + 0.7f * n[1] - 0.35f * n[0]) * rim_k;
    return (col_t){ c.r + s + rim.r * e, c.g + s + rim.g * e, c.b + s + rim.b * e };
}

/* x가 가운데 c에서 반너비 w 안에 드는 정도(0~1). fw는 픽셀 하나의 크기(같은 단위) */
static inline float in_band(float x, float c, float w, float fw) { return clamp01(0.5f + (w - fabsf(x - c)) / fw); }

/* 바닥의 그림자: 모형의 발밑을 지나는 바닥에 타원을 부드럽게 깐다. (fx, fy)는 화면에서 바닥에 놓인 모형의 원점,
 * k는 바닥이 안쪽으로 줄어 보이는 몫(모형을 내려다보는 각의 sin. 모형과 같아야 발과 그늘이 맞는다),
 * (hx, hy)는 모형의 앞이 화면에서 향한 쪽(안쪽, 오른쪽), ax와 ay는 앞뒤와 옆의 반지름, ox는 가운데를 앞으로 옮긴 만큼(칸).
 * spots는 발 자리(칸, 몸 기준의 앞과 오른쪽)의 작은 그늘. 초파리가 가까우면 그림자가 화면의 큰 몫이라 줄을 나눠 칠한다 */
typedef struct {
    image_t *im;
    const thing_t *t;
    float fx, fy, S, k, hx, hy, ax, ay, ox, strength;
    const float (*spots)[2];
    int n_spots, x0, x1, y0;
} shadow_job_t;

static void shadow_rows(int from, int to, void *arg)
{
    const shadow_job_t *j = arg;
    for (int y = j->y0 + from; y < j->y0 + to; y++) {
        float d = (j->fy - (float)y - 0.5f) / (j->S * j->k);       /* 안쪽으로(칸) */
        for (int x = j->x0; x < j->x1; x++) {
            if (j->t->depth >= zbuf[x]) continue;
            float r = ((float)x + 0.5f - j->fx) / j->S;              /* 오른쪽으로(칸) */
            float px = d * j->hx - r * j->hy, py = r * j->hx + d * j->hy;      /* 모형의 앞과 오른쪽 */
            float qx = (px - j->ox) / j->ax, qy = py / j->ay;
            float a = j->strength * (1.0f - smooth(0.15f, 1.0f, qx * qx + qy * qy));
            for (int i = 0; i < j->n_spots; i++) {
                float sx = px - j->spots[i][0], sy = py - j->spots[i][1];
                a = maxf(a, 0.55f * (1.0f - smooth(0.0f, 0.0036f, sx * sx + sy * sy)));
            }
            if (a > 0.003f) px_mix(j->im, x, y, (col_t){ 0, 0, 0 }, a);
        }
    }
}

static void floor_shadow(image_t *im, const thing_t *t, float fx, float fy, float S, float k, float hx, float hy, float ax, float ay,
                         float ox, float strength, const float (*spots)[2], int n_spots)
{
    float ext = maxf(ax, ay) + fabsf(ox) + 0.1f;
    k = maxf(k, 0.05f);
    shadow_job_t j = { im, t, fx, fy, S, k, hx, hy, ax, ay, ox, strength, spots, n_spots,
                       (int)floorf(fx - ext * S), (int)ceilf(fx + ext * S), (int)floorf(fy - ext * S * k) };
    int y1 = (int)ceilf(fy + ext * S * k);
    if (j.x0 < 0) j.x0 = 0;
    if (j.x1 > VW) j.x1 = VW;
    if (j.y0 < VY) j.y0 = VY;
    if (y1 > VY + VH) y1 = VY + VH;
    if (j.x1 > j.x0 && y1 > j.y0) par_for(y1 - j.y0, 8, shadow_rows, &j);
}

/* ---- 초파리 -------------------------------------------------------------------------- */
/* 초파리(Drosophila melanogaster)를 둥근 덩어리로 만든 모형이다.
 *   머리: 작은 타원체. 양옆에 크고 붉은 겹눈(낱눈의 육각 결, 반짝이는 점, 나를 향한 곳이 어두운 "가짜 눈동자"),
 *         앞에 더듬이(셋째 마디와 거기서 뻗은 가는 털), 밑에 주둥이(먹을 때는 바닥까지 내민다), 정수리에 홑눈 셋.
 *         등장 컷의 얼굴(1)이면 겹눈의 안쪽 위를 눈썹이 덮고, 두 눈썹이 얼굴 위에서 V로 이어진다.
 *   가슴: 황갈색 타원체. 등에 희미한 세로 무늬와 잔털, 굵은 검은 센털 몇 가닥. 뒤에 작은 방패판(소순판).
 *   배: 끝으로 갈수록 가는 타원체 둘. 마디마다 뒤쪽에 검은 가로 띠(등과 옆에만).
 *   날개: 비치는 판 둘. 가장자리와 시맥(세로 맥 다섯, 가로 맥 둘)이 보이고 보는 각도에 따라 무지갯빛이 돈다.
 *         날갯짓은 한 번 치는 동안의 여러 각도를 겹쳐 그려서 흐릿하게 번진다.
 *   다리: 여섯. 마디(넓적다리, 정강이, 발목 마디)가 꺾인 둥근 막대다. 걸을 때는 서버의 몸(boss/body.c)이 보낸 걸음대로
 *         딛고, 날 때는 몸 밑에 접고, 내려앉을 때는 뻗는다.
 * 빛깔과 비례는 둘을 두었다(FLY_LOOK): 0은 실제 초파리에 가까운 황갈색, 1은 등장 컷(boss_intro_hd.c)의 색과 큰 머리,
 * 찡그린 눈썹이다. 전투 중의 초파리가 등장 컷의 그 초파리로 보여야 해서 1을 쓴다.
 * 좌표: 초파리의 앞이 +x, 오른쪽이 +y, 위가 +z이고 원점은 발밑이다. 단위는 칸(몸길이가 fly_radius x 2 = 1.2칸).
 * 등과 날개가 보이도록 조금 위에서 내려다본다(FLY_TILT). */
#define FLY_TILT   0.20f             /* 같은 높이에서 볼 때 내려다보는 각도(라디안) */
#define FLY_SIZE   1.12f             /* 모형을 발밑에서 키우는 배율. 게임의 몸길이(1.2칸)보다 조금 크게 보여야 거대한 보스답다 */
#ifndef FLY_LOOK
#define FLY_LOOK   1
#endif

enum {
    FM_HEAD = 1, FM_EYE, FM_THORAX, FM_ABDOMEN, FM_LEG, FM_BRISTLE, FM_ANTENNA, FM_MOUTH, FM_WING,     /* 초파리 */
    PM_HEAD, PM_BODY, PM_LIMB, PM_HAND, PM_SHOE, PM_HANDLE, PM_ITEM, PM_MESH, PM_HAIR                  /* 참가자 */
};

typedef struct {
    col_t head, face, eye, eye_dark, thorax, stripe, abd, band, leg, tarsus, antenna, dark, brow, wing, vein, rim;
    float bz;                                /* 몸 가운데의 높이 */
    float head_c[3], head_r[3];              /* 머리(높이는 bz에서 잰다) */
    float eye_c[3], eye_r[3], eye_yaw;       /* 오른쪽 겹눈(왼쪽은 y를 뒤집는다). eye_r은 바깥, 옆, 위의 반지름 */
    float tho_c[3], tho_r[3];                /* 가슴 */
    float abd_c[3], abd_r[3], abd_tilt;      /* 배. abd_tilt만큼 꽁무니가 처진다 */
    float wing_len, wing_wid, wing_open;     /* 날개의 길이, 너비의 반, 가만히 있을 때 벌린 각 */
    float femur;                             /* 넓적다리의 반지름(정강이와 발목 마디는 이보다 가늘다) */
    int   angry;                             /* 겹눈의 안쪽 위를 덮은 눈썹(등장 컷의 찡그린 얼굴) */
} fly_look_t;

static const fly_look_t FLY_LOOKS[2] = {
    {   /* 0: 실제 초파리에 가까운 황갈색. 노르스름한 배에 짙은 띠, 벽돌색 겹눈 */
        .head = { 196, 132, 66 }, .face = { 226, 170, 98 }, .eye = { 214, 40, 32 }, .eye_dark = { 120, 16, 18 },
        .thorax = { 176, 122, 64 }, .stripe = { 120, 80, 42 }, .abd = { 214, 170, 100 }, .band = { 46, 30, 26 },
        .leg = { 184, 132, 76 }, .tarsus = { 112, 74, 42 }, .antenna = { 210, 150, 80 }, .dark = { 26, 18, 14 },
        .brow = { 59, 26, 16 }, .wing = { 214, 220, 228 }, .vein = { 128, 100, 74 }, .rim = { 255, 226, 180 },
        .bz = 0.44f,
        .head_c = { 0.40f, 0.0f, 0.07f }, .head_r = { 0.12f, 0.19f, 0.165f },
        .eye_c = { 0.43f, 0.145f, 0.08f }, .eye_r = { 0.075f, 0.115f, 0.15f }, .eye_yaw = 1.0f,
        .tho_c = { 0.08f, 0.0f, 0.05f }, .tho_r = { 0.27f, 0.23f, 0.23f },
        .abd_c = { -0.37f, 0.0f, -0.01f }, .abd_r = { 0.34f, 0.24f, 0.215f }, .abd_tilt = 0.14f,
        .wing_len = 0.66f, .wing_wid = 0.15f, .wing_open = 0.42f,
        .femur = 0.040f, .angry = 0,
    },
    {   /* 1: 등장 컷의 색(머리 C9924A, 얼굴 E3B46E, 가슴과 배 A8743A, 띠 2B1A1F, 겹눈 E23A2C, 다리 6B4423, 날개 CFE6F0)과
         *    큰 머리, 큰 겹눈, 찡그린 눈썹 */
        .head = { 201, 146, 74 }, .face = { 227, 180, 110 }, .eye = { 226, 58, 44 }, .eye_dark = { 160, 30, 22 },
        .thorax = { 168, 116, 58 }, .stripe = { 118, 78, 38 }, .abd = { 176, 124, 64 }, .band = { 43, 26, 31 },
        .leg = { 120, 78, 40 }, .tarsus = { 59, 36, 20 }, .antenna = { 138, 90, 44 }, .dark = { 42, 26, 18 },
        .brow = { 59, 26, 16 }, .wing = { 207, 230, 240 }, .vein = { 150, 176, 196 }, .rim = { 255, 180, 107 },
        .bz = 0.46f,
        .head_c = { 0.41f, 0.0f, 0.08f }, .head_r = { 0.14f, 0.225f, 0.195f },
        .eye_c = { 0.45f, 0.165f, 0.085f }, .eye_r = { 0.085f, 0.135f, 0.175f }, .eye_yaw = 0.92f,
        .tho_c = { 0.07f, 0.0f, 0.06f }, .tho_r = { 0.27f, 0.25f, 0.24f },
        .abd_c = { -0.37f, 0.0f, -0.03f }, .abd_r = { 0.33f, 0.225f, 0.20f }, .abd_tilt = 0.16f,
        .wing_len = 0.70f, .wing_wid = 0.16f, .wing_open = 0.85f,
        .femur = 0.044f, .angry = 1,
    },
};

typedef struct {
    const fly_look_t *lk;
    const rmodel_t *m;
    float fw, charge, flash, vis, lamp;      /* 픽셀 하나의 크기(칸), 돌진의 붉은 기운, 맞은 번쩍임, 안개에 묻히지 않은 몫, 손전등 */
    int   stun;
    float eye_lit;                           /* 겹눈의 빛(1이 살아 있을 때, 0이면 꺼짐: 쓰러진 뒤) */
    float rage;                              /* 화났다(분노 전환 뒤 1): 겹눈이 짙은 빨강이고 더 붉게 빛난다 */
    float brain, brain_flash, brain_l, brain_r;   /* 머리 속 뇌의 빛(0이면 없다), 번쩍임, 왼쪽과 오른쪽 반의 배율 */
    float abd_z;                             /* 배의 가운데 높이(띠가 등과 옆에만 있게) */
    float gx, gy, gr;                        /* 붉은 기운의 가운데와 반지름(픽셀) */
} fly_ctx_t;

/* 화면의 좌표(a, b, t)를 몸의 좌표로 */
static inline void fly_body_pt(const rmodel_t *m, float a, float b, float t, float p[3])
{
    for (int k = 0; k < 3; k++) p[k] = a * m->rv[k] + b * m->up[k] + t * m->dir[k];
}

/* 날개의 꼴: s는 뿌리에서 끝까지(0~1), c는 너비(앞 가장자리가 1, 뒤 가장자리가 -1). 앞 가장자리는 곧고 뒤는 둥글다.
 * 뿌리 쪽은 좁은 자루다. 안이면 앞 가장자리와 뒤 가장자리까지의 거리(c의 단위)를 lead, trail에 준다 */
static int wing_shape(float s, float c, float *lead, float *trail)
{
    if (s < 0.0f || s > 1.04f) return 0;
    float el = (s - 0.55f) / 0.48f, et = (s - 0.60f) / 0.44f;
    float l = 1.0f - el * el, tr = 1.0f - et * et;
    float top = l > 0.0f ? 0.62f * sqrtf(sqrtf(l)) : 0.0f, bot = tr > 0.0f ? -0.95f * sqrtf(tr) : 0.0f;
    if (s < 0.22f) { top = maxf(top, 0.20f); bot = minf(bot, -0.04f); }       /* 자루 */
    if (c > top || c < bot) return 0;
    *lead = top - c;
    *trail = c - bot;
    return 1;
}

/* 파리채의 머리: 흔한 플라스틱 파리채처럼 끝 쪽이 조금 넓은 사다리꼴이고 네 모서리가 둥글다. 밑(자루 쪽)의 반너비는 끝의
 * SWAT_BOT배, 모서리의 반지름은 끝의 반너비의 SWAT_RAD배다. 1인칭(draw_weapon)과 다른 참가자가 쥔 것이 같은 꼴을 쓴다 */
#define SWAT_BOT 0.74f
#define SWAT_RAD 0.30f

/* 위의 꼴에서 가장자리까지의 거리(안이 음수). (x, y)는 머리의 가운데에서 잰 자리(y는 끝 쪽으로), rb, rt는 밑과 끝의
 * 반너비, he는 반높이, rad는 모서리의 반지름이다. 사다리꼴을 rad만큼 줄였다가 그만큼 부풀린다 */
static float swat_head_sd(float x, float y, float rb, float rt, float he, float rad)
{
    rb -= rad; rt -= rad; he -= rad;
    x = fabsf(x);
    float k2x = rt - rb, k2y = 2.0f * he;
    float cax = x - minf(x, y < 0.0f ? rb : rt), cay = fabsf(y) - he;
    float t = clamp01(((rt - x) * k2x + (he - y) * k2y) / (k2x * k2x + k2y * k2y));
    float cbx = x - rt + k2x * t, cby = y - he + k2y * t;
    float s = (cbx < 0.0f && cay < 0.0f) ? -1.0f : 1.0f;
    return s * sqrtf(minf(cax * cax + cay * cay, cbx * cbx + cby * cby)) - rad;
}

/* 머리에 뚫린 작은 구멍들: 줄마다 반 칸씩 어긋난 촘촘한 둥근 구멍. (u, v)는 판 위의 자리, g는 간격, r은 반지름, fp는 픽셀
 * 하나가 덮는 길이. 구멍인 몫(0~1)을 돌려준다. 구멍이 픽셀만큼 작아지면 고르게 옅어진다(물결무늬가 생기지 않게) */
static float swat_hole(float u, float v, float g, float r, float fp)
{
    float row = floorf(u / g + 0.5f);
    if ((long)row & 1) v += g * 0.5f;
    float gu = u - row * g, gv = v - floorf(v / g + 0.5f) * g, d = sqrtf(gu * gu + gv * gv);
    float sharp = clamp01(0.5f + (r - d) / fp), avg = 3.14159f * r * r / (g * g), k = clamp01(fp / r - 1.0f);
    return sharp + (avg - sharp) * k;
}

static int plate_in(const rprim_t *P, float u, float v)
{
    if (P->mat == FM_WING) {
        float l, t;
        return wing_shape(u / P->len, v / P->wid, &l, &t);
    }
    /* 파리채의 머리 */
    float hu = P->len * 0.5f;
    return swat_head_sd(v, u - hu, P->wid * SWAT_BOT, P->wid, hu, P->wid * SWAT_RAD) < 0.0f;
}

/* 시맥: 세로 맥 다섯(L1은 앞 가장자리와 하나다)과 가로 맥 둘. 꺾인 선 하나에 점 셋 (s, c) */
static const float WING_VEINS[6][6] = {
    { 0.08f, 0.22f, 0.50f, 0.36f, 0.82f, 0.43f },    /* L2: 앞 가장자리에 닿는다 */
    { 0.08f, 0.10f, 0.60f, 0.12f, 1.00f, 0.06f },    /* L3: 날개 끝으로 */
    { 0.12f, -0.02f, 0.60f, -0.22f, 0.98f, -0.40f }, /* L4 */
    { 0.18f, -0.08f, 0.50f, -0.44f, 0.80f, -0.80f }, /* L5: 뒤 가장자리에 닿는다 */
    { 0.38f, 0.11f, 0.38f, -0.03f, 0.38f, -0.15f },  /* 앞 가로 맥 */
    { 0.61f, -0.23f, 0.60f, -0.40f, 0.58f, -0.56f }, /* 뒤 가로 맥 */
};

/* 점 (u, v)에서 선분까지의 거리의 제곱 */
static inline float seg_d2(float u, float v, float ax, float ay, float bx, float by)
{
    float vx = bx - ax, vy = by - ay, wx = u - ax, wy = v - ay, l2 = vx * vx + vy * vy;
    float t = l2 > 1e-12f ? clamp01((wx * vx + wy * vy) / l2) : 0.0f, ex = wx - vx * t, ey = wy - vy * t;
    return ex * ex + ey * ey;
}

static inline float seg_dist(float u, float v, float ax, float ay, float bx, float by) { return sqrtf(seg_d2(u, v, ax, ay, bx, by)); }

/* cos(2 pi x)를 닮은 꺾인 물결(-1~1). 무지갯빛에 쓴다(날개가 여러 장 겹치는 곳에서 cos를 수십 번 부르지 않게) */
static inline float tri_wave(float x) { x -= floorf(x); return fabsf(x - 0.5f) * 4.0f - 1.0f; }

/* 날개 한 장의 색과 덮는 정도를 o에 얹는다 */
static void wing_over(const fly_ctx_t *f, const rprim_t *P, float u, float v, acc_t *o)
{
    const fly_look_t *lk = f->lk;
    float s = u / P->len, c = v / P->wid, lead, trail;
    if (!wing_shape(s, c, &lead, &trail)) return;
    float fp = P->fp, hw = 0.0045f;                  /* 맥의 반굵기(칸). 픽셀보다 가늘면 굵게 그리고 옅게 한다 */
    float hw_d = maxf(hw, fp * 0.6f), thin = hw / hw_d;
    float d2 = 1e9f;
    for (int i = 0; i < 6; i++) {
        const float *L = WING_VEINS[i];
        d2 = minf(d2, minf(seg_d2(u, v, L[0] * P->len, L[1] * P->wid, L[2] * P->len, L[3] * P->wid),
                           seg_d2(u, v, L[2] * P->len, L[3] * P->wid, L[4] * P->len, L[5] * P->wid)));
    }
    float vein = clamp01(0.5f + (hw_d - sqrtf(d2)) / fp);
    /* 가장자리: 앞 가장자리(맥 L1, 굵다)와 뒤 가장자리. 바깥으로 갈수록 짙다 */
    float costa = s < 0.80f ? hw_d * 1.8f : hw_d;
    float rim = maxf(clamp01(0.5f + (costa - lead * P->wid) / fp), clamp01(0.5f + (hw_d * 0.8f - trail * P->wid) / fp));
    vein = maxf(vein, rim) * minf(1.0f, thin * 1.4f);
    /* 막: 거의 비치고, 보는 각도와 자리에 따라 무지갯빛(얇은 막의 간섭)이 돈다. 빛을 받는 쪽으로 기울면 하얗게 번쩍인다 */
    float nz = fabsf(P->nrm[2]), hue = 1.6f * s + 0.8f * c + 2.2f * (1.0f - nz);
    col_t irid = { 128.0f + 110.0f * tri_wave(hue), 128.0f + 110.0f * tri_wave(hue + 0.33f), 128.0f + 110.0f * tri_wave(hue + 0.67f) };
    col_t mem = cmix(lk->wing, irid, 0.32f);
    const float hx = LGT_X * 0.6097f, hy = LGT_Y * 0.6097f, hz = (LGT_Z + 1.0f) * 0.6097f;
    float nh = fabsf(P->nrm[0] * hx + P->nrm[1] * hy + P->nrm[2] * hz), gl = nh * nh;
    gl *= gl; gl *= gl; gl *= gl;
    float alpha = 0.13f + 0.10f * (1.0f - nz) + 0.35f * gl;
    col_t col = cmix(mem, (col_t){ 255, 255, 255 }, minf(gl, 1.0f) * 0.8f);
    col = cmix(col, lk->vein, vein);
    alpha = alpha + (0.78f - alpha) * vein;
    col = cmul(col, 0.62f + 0.38f * f->lamp);
    col = cmix(col, (col_t){ 255, 255, 255 }, f->flash);
    over(o, cmix(FOG, col, f->vis), alpha * P->w);
}

/* 한 점의 색. 색에는 덮는 정도가 곱해져 있다 */
static acc_t fly_shade(const void *ctx, const rhit_t *h0)
{
    static const col_t grey = { 128, 128, 136 }, white = { 255, 255, 255 }, hot = { 255, 92, 52 }, pupil = { 30, 6, 10 };
    const fly_ctx_t *f = ctx;
    const fly_look_t *lk = f->lk;
    const rmodel_t *m = f->m;
    acc_t o = { 0, 0, 0, 0 };
    const rhit_t *h = h0;
    if (h->id >= 0) {
        const rprim_t *P = &m->p[h->id];
        const float *q = h->q, *n = h->n;
        float fw = f->fw, fq = P->kind == RP_ELL ? fw / P->rad : fw;     /* 픽셀 하나가 덩어리 안의 좌표로 얼마인가 */
        float gloss = 0.12f, rim_k = 0.32f, emit_k = 0.0f;
        col_t c, emit = { 0, 0, 0 };
        switch (P->mat) {
        case FM_HEAD: {
            /* 두 눈 사이의 앞쪽은 옅은 얼굴. 정수리에 홑눈 셋(작고 검붉은 점) */
            c = cmix(lk->head, lk->face, smooth(0.35f, 0.75f, q[0]) * smooth(0.45f, 0.1f, fabsf(q[1])));
            if (q[2] > 0.6f) {
                float oc = 0.0f;
                for (int k = 0; k < 3; k++) {
                    float ox = k ? -0.28f : -0.05f, oy = k == 1 ? -0.14f : (k == 2 ? 0.14f : 0.0f);
                    float d = sqrtf((q[0] - ox) * (q[0] - ox) + (q[1] - oy) * (q[1] - oy));
                    oc = maxf(oc, clamp01(0.5f + (0.075f - d) / fq));
                }
                c = cmix(c, (col_t){ 120, 30, 24 }, oc * 0.85f);
            }
            if (lk->angry && q[0] > 0.0f)                /* 두 눈썹을 잇는 V: 가운데가 낮고 바깥으로 올라간다(찡그린 얼굴) */
                c = cmix(c, lk->brow, in_band(q[2], 0.18f + 0.95f * fabsf(q[1]), 0.075f, fq) * smooth(0.55f, 0.35f, fabsf(q[1])) * smooth(0.1f, 0.4f, q[0]));
            if (f->brain > 0.0f) {
                /* 머리 속의 뇌: 두 눈 사이 위쪽으로 좌우 두 덩이가 비쳐 보이고 스스로 빛난다(방의 조명을 받지 않는다).
                 * 가까이서는 주름(구불구불한 골)이 보이고, 멀리서는 머리에 작은 빛이다. 평소에는 청록,
                 * 명령 뉴런이 발화한 틱에는 주황에서 밝은 노랑으로 번쩍인다. 겹눈의 빨강과 섞이지 않는 색이다 */
                float lobe = 0.0f, side_k = 0.0f;
                for (int sd = -1; sd <= 1; sd += 2) {
                    float dy = (q[1] - (float)sd * 0.24f) / 0.27f, dz = (q[2] - 0.40f) / 0.40f;
                    float l = smooth(1.0f, 0.5f, dy * dy + dz * dz);
                    lobe = maxf(lobe, l);
                    side_k = maxf(side_k, l * (sd < 0 ? f->brain_l : f->brain_r));
                }
                if (lobe > 0.0f) {
                    float show = clamp01(0.045f / fq - 1.0f);                 /* 머리가 크게 보일 때만 주름 */
                    float gy = 0.5f + 0.5f * sinf(64.0f * q[1] + 38.0f * q[2] + 3.0f * sinf(40.0f * q[0] + 21.0f * q[2] - 17.0f * q[1]));
                    float wr = 1.0f - 0.6f * show * (1.0f - gy);
                    c = cmix(c, (col_t){ 34, 30, 52 }, 0.55f * lobe);          /* 비쳐 보이는 머리 속(조금 어둡다) */
                    const col_t teal = { 70, 230, 215 }, orange = { 255, 140, 40 }, yellow = { 255, 244, 150 };
                    emit = cmix(teal, cmix(orange, yellow, f->brain_flash), minf(1.0f, f->brain_flash * 1.5f));
                    emit_k = side_k * wr * (f->brain * 0.5f + f->brain_flash * 1.0f);
                }
            }
            break;
        }
        case FM_EYE: {
            /* 겹눈: 단위 공 위의 점을 바깥 축(q[0])을 중심으로 본 각도 둘로 펴서 육각형으로 낱눈을 깐다 */
            float side = (float)P->side, fwd = -side * q[1];              /* 몸의 앞쪽으로(1이 가장 앞) */
            if (f->stun) {                               /* 붙었거나 막혔다: 눈이 X가 된다(화면에서 눈의 가운데로부터) */
                float sa = (h->a - P->c[0]) / P->rad, sb = (h->b - P->c[1]) / P->rad;
                float cross = minf(fabsf(sa - sb), fabsf(sa + sb)) * 0.7071f, in = clamp01(0.5f + (0.62f - maxf(fabsf(sa), fabsf(sb))) / fq);
                c = cmix(grey, lk->dark, clamp01(0.5f + (0.12f - cross) / fq) * in);
                gloss = 0.2f;
            } else {
                const float cell = 0.13f;                /* 낱눈 하나의 크기(각도) */
                float au = atan2f(q[1], q[0]) / cell, av = atan2f(q[2], q[0]) / (cell * 0.866f);
                float row = floorf(av + 0.5f), off = ((int)row & 1) ? 0.5f : 0.0f;
                float du = au + off - floorf(au + off + 0.5f), dv = (av - row) * 0.866f, r2 = du * du + dv * dv;
                float show = clamp01((cell * P->rad / fw - 3.0f) / 4.0f) * smooth(0.10f, 0.45f, n[2]);
                c = cmix(lk->eye, lk->eye_dark, smooth(0.1f, -0.75f, q[2]) * 0.55f);
                if (f->rage > 0.0f) c = cmix(c, (col_t){ 112, 0, 12 }, 0.8f * f->rage);   /* 화난 눈: 짙은 빨강 */
                c = cmul(c, 1.0f - 0.30f * smooth(0.10f, 0.24f, r2) * show);              /* 낱눈의 테두리 */
                c = cmix(c, (col_t){ 255, 120, 96 }, (1.0f - smooth(0.0f, 0.07f, r2)) * 0.22f * show);
                c = cmix(c, pupil, smooth(0.94f, 0.995f, n[2]) * 0.5f);                  /* 나를 향한 곳: 가짜 눈동자 */
                /* 반짝임: 넓은 윤기와 하얀 점. 가까이서는 하얀 점이 낱눈마다 부서져 반짝인다 */
                const float hx = LGT_X * 0.6097f, hy = LGT_Y * 0.6097f, hz = (LGT_Z + 1.0f) * 0.6097f;
                float nh = maxf(n[0] * hx + n[1] * hy + n[2] * hz, 0.0f), s8 = nh * nh;
                s8 *= s8; s8 *= s8;
                float s128 = s8 * s8; s128 *= s128; s128 *= s128; s128 *= s128;
                float brow = 0.0f;
                if (lk->angry)                           /* 안쪽 위를 덮은 눈썹: 앞쪽일수록 낮게 내려온다. 윤기가 없다 */
                    brow = clamp01(0.5f + (q[2] - (0.74f - 0.62f * (fwd - 0.3f))) / (fq * 1.2f));
                c = cmix(c, (col_t){ 255, 190, 170 }, s8 * 0.16f * (1.0f - brow) * f->eye_lit);
                c = cmix(c, white, minf(1.0f, s128 * 2.2f) * 0.9f * (1.0f - 0.75f * smooth(0.0f, 0.12f, r2) * show) * (1.0f - brow) * f->eye_lit);
                c = cmix(c, lk->eye_dark, 0.4f * (1.0f - f->eye_lit));      /* 빛이 꺼진 눈은 조금 어둡다 */
                c = cmix(c, lk->brow, brow);
                gloss = 0.0f;
                c = cmix(c, hot, f->charge);
            }
            rim_k = 0.35f;
            break;
        }
        case FM_THORAX: {
            /* 등: 희미한 세로 무늬 셋, 고르게 박힌 잔털(작은 점. 픽셀 셋보다 작으면 그리지 않는다). 배 쪽은 옅다 */
            float top = smooth(0.0f, 0.5f, q[2]);
            float st = maxf(in_band(q[1], 0.0f, 0.06f, fq), maxf(in_band(q[1], -0.34f, 0.07f, fq), in_band(q[1], 0.34f, 0.07f, fq)));
            c = cmix(lk->thorax, lk->stripe, st * top * 0.5f);
            c = cmix(c, lk->face, smooth(-0.2f, -0.8f, q[2]) * 0.3f);
            float g = 0.085f, show = clamp01((g * P->rad / fw - 4.0f) / 4.0f) * top;
            if (show > 0.0f && P->part == 0) {
                float gu = q[0] / g, gv = q[1] / g, iu = floorf(gu), iv = floorf(gv);
                float jx = 0.3f + 0.4f * hash2((int)iu + 41, (int)iv + 7), jy = 0.3f + 0.4f * hash2((int)iu + 13, (int)iv + 71);
                float dx = gu - iu - jx, dy = gv - iv - jy;
                c = cmix(c, lk->dark, clamp01(0.5f + (0.09f - sqrtf(dx * dx + dy * dy)) * g / fq) * 0.3f * show);
            }
            gloss = 0.1f;
            break;
        }
        case FM_ABDOMEN: {
            /* 마디마다 뒤쪽 끝에 검은 띠. 몸의 앞뒤 좌표로 잰다(배의 두 덩어리에 이어지게). 배 밑에는 없다 */
            float p[3];
            fly_body_pt(m, h->a, h->b, h->t, p);
            float x = -0.16f - p[0], seg = x / 0.125f, fr = seg - floorf(seg);
            float bw = 0.30f * 0.125f, d = (1.0f - fr) * 0.125f;          /* 띠의 너비, 그 마디의 끝까지(칸) */
            float on = clamp01(0.5f + (bw - d) / fw) * clamp01(0.5f + (d - 0.004f) / fw);
            if (seg < 0.0f || seg > 4.0f) on = 0.0f;               /* 띠는 넷. 꽁무니는 민무늬다 */
            float dorsal = smooth(-0.45f, 0.2f, (p[2] - f->abd_z) / 0.2f);
            c = cmix(lk->abd, lk->band, on * dorsal * 0.94f);
            c = cmix(c, lk->face, smooth(-0.3f, -0.9f, (p[2] - f->abd_z) / 0.2f) * 0.35f);
            gloss = 0.14f;
            break;
        }
        case FM_LEG:                                     /* 넓적다리, 정강이, 발목 마디. 끝으로 갈수록 짙다 */
            c = P->part == 0 ? lk->leg : (P->part == 1 ? cmix(lk->leg, lk->tarsus, 0.35f + 0.3f * q[0]) : cmix(lk->tarsus, lk->dark, q[0] * 0.7f));
            gloss = 0.16f;
            break;
        case FM_ANTENNA:                                 /* 셋째 마디와, 거기서 뻗은 가는 털(조금 짙다) */
            c = P->part ? cmix(lk->antenna, lk->dark, 0.45f) : lk->antenna;
            break;
        case FM_MOUTH:
            /* 주둥이와 끝의 빨판(가운데의 골로 두 쪽이 갈린다) */
            c = P->part == 0 ? cmix(lk->leg, lk->tarsus, 0.5f) : cmix(cmix(lk->head, lk->tarsus, 0.5f), lk->dark, in_band(q[1], 0.0f, 0.05f, fq) * 0.7f);
            break;
        default:                                         /* 센털 */
            c = lk->dark;
            gloss = 0.12f;
            rim_k = 0.12f;
            break;
        }
        if (P->mat != FM_EYE && P->mat != FM_BRISTLE && P->kind == RP_ELL) {
            /* 큐티클의 얼룩: 몸의 자리에 붙은 잔잔한 무늬로 밝기를 조금씩 달리한다(매끈한 장난감처럼 보이지 않게) */
            float p[3];
            fly_body_pt(m, h->a, h->b, h->t, p);
            float g = noise(p[0] * 16.0f + p[2] * 5.0f, p[1] * 16.0f + p[2] * 11.0f, 61) - 0.5f;
            c = cmul(c, 1.0f + 0.28f * g * clamp01((0.0625f / fw - 2.0f) / 4.0f));
        }
        if (f->stun && P->mat != FM_EYE) c = cmix(c, grey, 0.5f);
        if (P->mat != FM_EYE) c = cmix(c, hot, f->charge * 0.38f);
        c = light_round(c, n, gloss, lk->rim, rim_k);
        if (P->mat == FM_EYE && f->charge > 0.0f) c = cmix(c, (col_t){ 255, 140, 90 }, f->charge * 0.5f);   /* 돌진하려 할 때는 눈이 빛난다 */
        c = cmul(c, f->lamp);
        if (emit_k > 0.0f) { c.r += emit.r * emit_k; c.g += emit.g * emit_k; c.b += emit.b * emit_k; }
        if (P->mat == FM_EYE && !f->stun) {          /* 겹눈은 어둠 속에서도 조금 붉게 빛난다(멀리서도 눈이 먼저 보이게) */
            float glow = 0.14f * f->eye_lit;
            col_t e = f->rage > 0.0f ? cmix(lk->eye, (col_t){ 200, 0, 16 }, f->rage) : lk->eye;
            c.r += e.r * glow; c.g += e.g * glow; c.b += e.b * glow;
        }
        c = cmix(c, white, f->flash);
        c = cmix(FOG, c, f->vis);
        o = (acc_t){ c.r, c.g, c.b, 1.0f };
    }
    if (h->np == 1) wing_over(f, &m->p[h->pid[0]], h->pu[0], h->pv[0], &o);
    else if (h->np > 1) {                            /* 날개: 먼 것부터 얹는다 */
        rhit_t hs = *h;
        rm_sort_plates(&hs);
        for (int i = 0; i < hs.np; i++) wing_over(f, &m->p[hs.pid[i]], hs.pu[i], hs.pv[i], &o);
    }
    return o;
}

static void fly_post(const void *ctx, int x, int y, acc_t *o)
{
    static const col_t hot = { 255, 80, 50 };
    const fly_ctx_t *f = ctx;
    if (f->charge <= 0.0f || o->a >= 1.0f) return;   /* 돌진하려 한다: 몸 둘레에 붉은 기운 */
    float gx = ((float)x + 0.5f - f->gx) / f->gr, gy = ((float)y + 0.5f - f->gy) / f->gr, r = sqrtf(gx * gx + gy * gy);
    if (r >= 1.0f) return;
    float g = (1.0f - r) * 0.5f * f->charge * (1.0f - o->a);
    o->r += hot.r * g; o->g += hot.g * g; o->b += hot.b * g; o->a += g;
}

/* 다리 하나: 가슴 밑의 뿌리 R에서 넓적다리가 바깥 위로 솟아 무릎에 이르고, 정강이가 내려와, 발목 마디가 발 F에 닿는다.
 * raise는 무릎이 뿌리보다 높은 만큼(칸) */
static void fly_leg(rmodel_t *m, const fly_look_t *lk, int side, const float R[3], const float F[3], float raise)
{
    float hx = F[0] - R[0], hy = F[1] - R[1];
    float K[3] = { R[0] + hx * 0.42f, R[1] + hy * 0.42f, R[2] + raise };
    float A[3] = { R[0] + hx * 0.86f, R[1] + hy * 0.86f, F[2] + 0.06f };
    /* 넓적다리는 가운데가 굵은 방추형(타원체), 정강이와 발목 마디는 가는 막대다 */
    float d[3] = { K[0] - R[0], K[1] - R[1], K[2] - R[2] }, l = sqrtf(dot3(d, d)), ax[3][3];
    if (l > 1e-4f) {
        axes(atan2f(d[1], d[0]), asinf(clamp01(fabsf(d[2]) / l) * (d[2] < 0.0f ? -1.0f : 1.0f)), 0.0f, ax);
        const float c[3] = { (R[0] + K[0]) * 0.5f, (R[1] + K[1]) * 0.5f, (R[2] + K[2]) * 0.5f }, r[3] = { l * 0.5f + lk->femur * 0.4f, lk->femur, lk->femur };
        rm_ell(m, FM_LEG, side, 0, c, ax, r);
    }
    rm_cap(m, FM_LEG, side, 1, K, A, lk->femur * 0.62f);
    rm_cap(m, FM_LEG, side, 2, A, F, lk->femur * 0.42f);
}

/* 날개 한 장. psi: 몸의 뒤쪽에서 바깥으로 벌린 각, th: 들어 올린 각, w: 덮는 몫 */
static void fly_wing(rmodel_t *m, const fly_look_t *lk, int side, int part, float psi, float th, float w)
{
    float s = (float)side, cp = cosf(psi), sp = sinf(psi), ct = cosf(th), st = sinf(th);
    const float h[3] = { -0.02f, s * lk->tho_r[1] * 0.55f, lk->bz + lk->tho_c[2] + lk->tho_r[2] * 0.78f };
    const float e1[3] = { -cp * ct, s * sp * ct, st };       /* 뿌리에서 끝으로 */
    const float e2[3] = { sp, s * cp, 0.0f };                /* 앞 가장자리 쪽: 펴면 앞, 접으면 바깥을 향한다 */
    rm_plate(m, FM_WING, side, part, h, e1, e2, lk->wing_len, lk->wing_wid, w);
}

/* 가슴의 겉에서 (x, y)에 있는 점의 높이 */
static float thorax_top(const fly_look_t *lk, float x, float y)
{
    float u = (x - lk->tho_c[0]) / lk->tho_r[0], v = y / lk->tho_r[1], w = 1.0f - u * u - v * v;
    return lk->bz + lk->tho_c[2] + lk->tho_r[2] * (w > 0.0f ? sqrtf(w) : 0.0f);
}

static float fly_sx = -1.0f, fly_sy = -1.0f;        /* 이번 장에 초파리 몸이 그려진 자리(그림 픽셀). 격파 연출이 여기서 터진다 */
/* 이번 장에 초파리 머리 위 끝의 높이(그림 픽셀)와 모형 한 칸의 픽셀 수, 벽에 가리지 않고 보였는가. 손맛 연출이 여기에 붙는다 */
static float fly_top = -1.0f, fly_px = 0.0f;
static int   fly_seen;

static void draw_fly(image_t *im, const boss_snap_t *b, const boss_view_t *v, const thing_t *t, float eye_x, float eye_y)
{
    static int stun_full;                            /* 이번 멈춤의 처음 길이(남은 틱에서 알아낸다) */
    static body_cfg_t bc;                            /* 발의 자리를 구하는 수치. 계산부의 기본값과 같다 */
    static int have_bc;
    static rmodel_t model;
    const fly_look_t *lk = &FLY_LOOKS[FLY_LOOK];
    const float bz = lk->bz;
    float scale = UNIT / t->depth, cx = (float)VW * 0.5f * (1.0f + t->side / t->depth), fy = MID + EZ * scale;
    float S = scale * FLY_SIZE;                      /* 모형의 한 칸이 화면에서 몇 픽셀인가 */
    int stun = b->fly.stun, tick = b->tick;
    stun_full = stun > stun_full ? stun : (stun == 0 ? 0 : stun_full);
    float lift = boss_view_fly_lift(b);              /* 떠 있는 높이 */
    /* 결정타로 쓰러졌다: 정지가 풀린 뒤 쓰러지는 모션(boss_view_die). 튀어 올라 반 바퀴 돌며 배를 위로 떨어진다.
     * 떠 있었으면 그 높이에서 튀어 오른다. 때린 사람(모르면 보는 눈)의 반대쪽으로 조금 밀리고 그쪽으로 돈다 */
    int die_ms = boss_view_die_ms(b, v->end_ms), dying = die_ms >= 0;
    boss_die_t dd;
    float jump = 0.0f, ax_ = eye_x, ay_ = eye_y;
    if (dying) {
        /* 뛰는 높이 1칸(몸 높이의 1.2배쯤). 끈끈이에 붙어 있었으면 낮게. 옆으로 누운 몸과 펼친 날개(1.3칸쯤)가 화면 위로
         * 잘리지 않게 줄인다 */
        float room = (fy - 0.06f * (float)VH) / scale - 1.3f - lift;
        jump = minf(stun ? 0.35f : 1.0f, maxf(room, 0.25f));
        for (int k = 0; k < b->n_ev && k < BOSS_EVENTS; k++)
            if ((b->ev[k].kind == BOSS_EV_SWAT_HIT || b->ev[k].kind == BOSS_EV_SPRAY_HIT) && b->ev[k].who < BOSS_PLAYERS) {
                ax_ = (float)b->p[b->ev[k].who].x / BOSS_FIX;
                ay_ = (float)b->p[b->ev[k].who].y / BOSS_FIX;
            }
    }
    boss_view_die(die_ms, lift, jump, &dd);
    if (dying) {
        lift = dd.fall;
        float ex = t->x - eye_x, ey = t->y - eye_y, el = sqrtf(ex * ex + ey * ey), px_ = t->x - ax_, py_ = t->y - ay_, pl = sqrtf(px_ * px_ + py_ * py_);
        if (el > 1e-4f && pl > 1e-4f) cx += (-px_ * ey + py_ * ex) / (pl * el) * dd.push * scale;     /* 밀린 만큼 화면에서 옆으로 */
    }
    fly_sx = cx;
    fly_sy = fy - (bz + lift) * S;
    int perched = !dying && (b->fly.pose & BOSS_POSE_PERCH) != 0;
    int flying = !dying && lift > 0.08f && !perched;
    int landing = (b->fly.pose & BOSS_POSE_LANDING) != 0;
    int charging = !dying && (b->fly.windup || b->fly.charging);
    int wave_warn = boss_view_wave_warn(b);          /* 날갯짓이 곧 온다: 날개를 들고 떨기 시작한다(몸의 준비) */
    int waving = !dying && ((v->wave_ms >= 0 && v->wave_ms < 450) || (wave_warn >= 0 && wave_warn <= 6));
    if (!have_bc) { boss_cfg_t dc; boss_cfg_default(&dc); boss_body_cfg(&dc, &bc); have_bc = 1; }

    /* 모형의 좌표로 본 화면의 오른쪽, 위, 보는 방향. 초파리의 앞은 (hx, hy), 오른쪽은 (-hy, hx)다 */
    float fa = (float)b->fly.ang * TWO_PI / 65536.0f, hx = cosf(fa), hy = sinf(fa);
    float vx = t->x - eye_x, vy = t->y - eye_y, len = sqrtf(vx * vx + vy * vy);
    if (len < 1e-4f) { vx = 1.0f; vy = 0.0f; len = 1.0f; }
    vx /= len; vy /= len;
    float dvx = vx * hx + vy * hy, dvy = -vx * hy + vy * hx;

    /* 발 자리(몸 기준). 걸을 때는 서버의 걸음대로, 날 때는 몸 밑에 접고, 내려앉을 때는 뻗는다 */
    float feet[6][3];
    for (int k = 0; k < 6; k++) {
        int no = ((k & 1) ? 3 : 0) + k / 2, seg = k / 2;     /* 몸의 다리 번호: 왼쪽 앞, 가운데, 뒤, 오른쪽 앞, 가운데, 뒤 */
        float s = (k & 1) ? 1.0f : -1.0f;
        if (flying && !landing) {
            static const float tuck[3][3] = { { 0.32f, 0.13f, -0.27f }, { 0.04f, 0.17f, -0.30f }, { -0.22f, 0.13f, -0.28f } };
            feet[k][0] = tuck[seg][0]; feet[k][1] = s * tuck[seg][1]; feet[k][2] = bz + tuck[seg][2];
        } else if (flying) {
            feet[k][0] = 0.40f * (1.0f - (float)seg); feet[k][1] = s * 0.40f; feet[k][2] = 0.02f;
        } else {
            body_foot(&bc, no, (float)b->fly.leg[no] * TWO_PI / 256.0f, (float)b->fly.leg_mag[no] / 127.0f, feet[k]);
        }
        if (dying) {                                 /* 힘이 풀려 벌어지고, 끝에는 몸 쪽(가슴 밑)으로 오므린다 */
            feet[k][0] *= 1.0f + 0.25f * dd.spread;
            feet[k][1] *= 1.0f + 0.45f * dd.spread;
            const float tuck[3] = { 0.24f - 0.14f * (float)seg, s * (0.13f + 0.035f * (float)seg), bz + lk->tho_c[2] - lk->tho_r[2] * 0.72f - 0.11f };
            for (int q = 0; q < 3; q++) feet[k][q] += (tuck[q] - feet[k][q]) * dd.curl;
        }
    }
    if (!perched) {                                  /* 그림자: 몸만 한 부드러운 타원과, 딛은 발마다 작은 그늘 */
        float spots[6][2];
        int ns = 0;
        for (int k = 0; k < 6 && !flying && !dying; k++)
            if (feet[k][2] < 0.03f) { spots[ns][0] = feet[k][0]; spots[ns][1] = feet[k][1]; ns++; }
        float l = clamp01(lift);
        floor_shadow(im, t, cx, fy, S, sinf(FLY_TILT + atan2f(EZ - BOSS_VIEW_EYE_H, t->depth)), dvx, dvy, 0.62f + 0.25f * l, 0.36f + 0.25f * l,
                     -0.10f, 0.55f - 0.3f * l, (const float (*)[2])spots, ns);
    }
    if (dd.dust > 0.0f)                              /* 등으로 떨어진 자리: 옅은 먼지 셋이 바닥을 따라 퍼지며 사라진다 */
        for (int k = -1; k <= 1; k++)
            blot(im, t, cx + (float)k * (0.25f + 0.45f * dd.dust) * S, fy - 0.02f * S, (0.30f + 0.35f * dd.dust) * S * (k ? 0.8f : 1.0f),
                 (col_t){ 190, 186, 178 }, 0.45f * (1.0f - dd.dust));
    if (stun > 0 && stun_full > 30)                  /* 끈끈이에 붙었다(막혀서 멈춘 것은 짧다) */
        blot(im, t, cx, fy, scale * 0.8f, (col_t){ 240, 140, 40 }, 0.9f);

    /* 내려다보는 각도: 기본 기울기에, 내 눈이 초파리보다 높은 만큼을 더한다(내가 뛰어오르면 등이 더 보이고,
     * 초파리가 떠오르면 배가 보인다) */
    float tilt = FLY_TILT + atan2f(EZ - BOSS_VIEW_EYE_H - lift, t->depth);
    tilt = tilt < -0.7f ? -0.7f : (tilt > 0.9f ? 0.9f : tilt);
    float cp = cosf(tilt), sp = sinf(tilt);
    /* 모형의 좌표로 본 화면의 축. 몸이 머리를 들거나(pitch) 옆으로 기울면(roll) 그 축들을 몸의 좌표로 돌린다.
     * 도는 중심은 몸통의 가운데다 */
    const float dir0[3] = { dvx * cp, dvy * cp, -sp }, rv0[3] = { -dvy, dvx, 0.0f }, up0[3] = { dvx * sp, dvy * sp, cp };
    float dir[3], rv[3], up[3];
    float pitch = (float)b->fly.pitch / 127.0f * (TWO_PI / 4.0f), roll_b = (float)b->fly.roll / 127.0f * (TWO_PI / 4.0f), sink = 0.0f;
    if (dying) {
        /* 때린 사람의 반대쪽으로 넘어간다(그 사람을 모르면 보는 눈의 반대쪽). 앞에서 맞으면 머리가 젖혀진다.
         * 누운 만큼 몸의 가운데를 내려 기운 몸(가슴과 배)의 가장 낮은 곳이 바닥에 닿게 한다 */
        float dx = t->x - ax_, dy = t->y - ay_, fwd = dx * hx + dy * hy, right = -dx * hy + dy * hx;
        pitch = (fwd < 0.0f ? 1.0f : -1.0f) * dd.pitch;
        roll_b = (right > 0.0f ? -1.0f : 1.0f) * dd.roll;
        float sr = sinf(dd.roll), cr = cosf(dd.roll);
        float ht = sqrtf(lk->tho_r[1] * lk->tho_r[1] * sr * sr + lk->tho_r[2] * lk->tho_r[2] * cr * cr) - lk->tho_c[2] * cr;
        float ha = sqrtf(lk->abd_r[1] * lk->abd_r[1] * sr * sr + lk->abd_r[2] * lk->abd_r[2] * cr * cr) - lk->abd_c[2] * cr;
        sink = dd.sink * (bz - maxf(ht, ha)) + 0.10f * dd.squash;      /* 맞은 충격에 눌리면 조금 더 내려간다 */
    }
    to_body(dir0, pitch, roll_b, dir);
    to_body(rv0, pitch, roll_b, rv);
    to_body(up0, pitch, roll_b, up);
    rmodel_t *m = &model;
    rm_begin(m, rv, up, dir, cx + bz * (rv0[2] - rv[2]) * S, fy - lift * scale - bz * (up0[2] - up[2]) * S + sink * S, S);

    /* 몸통: 가슴, 소순판, 배(앞의 큰 덩어리와 가늘어지는 끝) */
    float ax[3][3], c[3], r[3];
    axes(0.0f, 0.10f, 0.0f, ax);
    c[0] = lk->tho_c[0]; c[1] = 0.0f; c[2] = bz + lk->tho_c[2];
    rm_ell(m, FM_THORAX, 0, 0, c, ax, lk->tho_r);
    c[0] = lk->tho_c[0] - lk->tho_r[0] * 0.92f; c[2] = bz + lk->tho_c[2] + lk->tho_r[2] * 0.56f;
    r[0] = 0.085f; r[1] = lk->tho_r[1] * 0.46f; r[2] = 0.055f;
    rm_ell(m, FM_THORAX, 0, 1, c, ax, r);
    axes(0.0f, lk->abd_tilt, 0.0f, ax);
    c[0] = lk->abd_c[0]; c[2] = bz + lk->abd_c[2];
    rm_ell(m, FM_ABDOMEN, 0, 0, c, ax, lk->abd_r);
    c[0] = lk->abd_c[0] - lk->abd_r[0] * 0.78f; c[2] = bz + lk->abd_c[2] - lk->abd_r[0] * 0.78f * sinf(lk->abd_tilt) - 0.02f;
    r[0] = lk->abd_r[0] * 0.42f; r[1] = lk->abd_r[1] * 0.52f; r[2] = lk->abd_r[2] * 0.55f;
    rm_ell(m, FM_ABDOMEN, 0, 1, c, ax, r);

    /* 머리와 겹눈. 먹을 때는 머리를 조금 숙인다 */
    float nod = b->fly.feeding ? 0.25f : 0.0f;
    axes(0.0f, -nod, 0.0f, ax);
    c[0] = lk->head_c[0]; c[1] = 0.0f; c[2] = bz + lk->head_c[2];
    rm_ell(m, FM_HEAD, 0, 0, c, ax, lk->head_r);
    for (int s = -1; s <= 1; s += 2) {
        float ex[3][3];
        axes((float)s * lk->eye_yaw, 0.0f, (float)s * 0.18f, ex);
        c[0] = lk->eye_c[0]; c[1] = (float)s * lk->eye_c[1]; c[2] = bz + lk->eye_c[2] - nod * 0.06f;
        rm_ell(m, FM_EYE, s, 0, c, ex, lk->eye_r);
    }
    /* 더듬이: 두 눈 사이 앞에 매달린 셋째 마디와, 거기서 바깥 앞으로 뻗은 가는 털. 멀어서 털이 픽셀보다 한참 가늘면 뺀다 */
    for (int s = -1; s <= 1; s += 2) {
        float hf = lk->head_c[0] + lk->head_r[0] * 0.88f, fs = (float)s;
        c[0] = hf + 0.012f; c[1] = fs * 0.05f; c[2] = bz + lk->head_c[2] + 0.02f - nod * 0.04f;
        r[0] = 0.034f; r[1] = 0.026f; r[2] = 0.058f;
        axes(0.0f, -0.25f, 0.0f, ax);
        rm_ell(m, FM_ANTENNA, s, 0, c, ax, r);
        const float a0[3] = { c[0] + 0.015f, c[1] + fs * 0.02f, c[2] + 0.01f }, a1[3] = { c[0] + 0.075f, c[1] + fs * 0.06f, c[2] + 0.03f };
        if (0.003f * S >= 0.35f) rm_cap(m, FM_ANTENNA, s, 1, a0, a1, 0.003f);
    }
    /* 주둥이와 그 끝의 빨판. 먹을 때는 바닥까지 내민다 */
    {
        float tip_z = b->fly.feeding ? 0.05f : bz + lk->head_c[2] - lk->head_r[2] - 0.07f;
        const float m0[3] = { lk->head_c[0] + 0.01f, 0.0f, bz + lk->head_c[2] - lk->head_r[2] * 0.55f };
        const float m1[3] = { lk->head_c[0] + 0.05f, 0.0f, tip_z + 0.02f };
        rm_cap(m, FM_MOUTH, 0, 0, m0, m1, 0.03f);
        c[0] = m1[0] + 0.006f; c[1] = 0.0f; c[2] = tip_z;
        r[0] = 0.042f; r[1] = 0.058f; r[2] = 0.022f;
        rm_ell0(m, FM_MOUTH, 0, 1, c, r);
    }
    /* 센털: 가슴 등의 두 줄(뒤로 누워 뻗는다), 옆의 둘, 소순판의 둘(뒤로 길게), 정수리의 둘.
     * 멀어서 털이 픽셀의 1/3보다 가늘면 뺀다(굵게 그리면 털이 아니라 가시처럼 보인다) */
    if (0.005f * S >= 0.35f) {
        static const float BR[5][6] = {      /* 뿌리의 x, y, 방향의 x, y, z, 길이 */
            { 0.12f, 0.085f, -0.86f, 0.10f, 0.50f, 0.10f },
            { -0.04f, 0.085f, -0.90f, 0.10f, 0.42f, 0.12f },
            { 0.20f, 0.19f, -0.70f, 0.55f, 0.45f, 0.09f },
            { -0.10f, 0.17f, -0.80f, 0.45f, 0.40f, 0.10f },
            { -0.20f, 0.05f, -0.95f, 0.26f, 0.18f, 0.15f },
        };
        for (int i = 0; i < 5; i++)
            for (int s = -1; s <= 1; s += 2) {
                float x0 = BR[i][0], y0 = (float)s * BR[i][1], z0 = i == 4 ? bz + lk->tho_c[2] + lk->tho_r[2] * 0.62f : thorax_top(lk, x0, y0) - 0.01f;
                if (i == 4) x0 = lk->tho_c[0] - lk->tho_r[0] * 1.08f;
                /* 뿌리 쪽 절반은 굵고, 끝 쪽 절반은 가늘며 조금 더 눕는다(휘어 보인다) */
                const float p0[3] = { x0, y0, z0 }, h = BR[i][5] * 0.5f;
                const float p1[3] = { x0 + BR[i][2] * h, y0 + (float)s * BR[i][3] * h, z0 + BR[i][4] * h };
                const float p2[3] = { p1[0] + BR[i][2] * h * 1.1f, p1[1] + (float)s * BR[i][3] * h, p1[2] + BR[i][4] * h * 0.55f };
                rm_cap(m, FM_BRISTLE, s, 1, p0, p1, 0.0062f);
                rm_cap(m, FM_BRISTLE, s, 1, p1, p2, 0.0036f);
            }
        for (int s = -1; s <= 1; s += 2) {
            const float p0[3] = { lk->head_c[0] - 0.02f, (float)s * 0.07f, bz + lk->head_c[2] + lk->head_r[2] * 0.92f };
            const float p1[3] = { p0[0] - 0.09f, p0[1] + (float)s * 0.03f, p0[2] + 0.07f };
            rm_cap(m, FM_BRISTLE, s, 2, p0, p1, 0.005f);
        }
    }
    /* 다리: 뿌리는 모두 가슴 밑이다(곤충의 다리는 가슴에 붙는다) */
    for (int k = 0; k < 6; k++) {
        int seg = k / 2, s = (k & 1) ? 1 : -1;
        const float R[3] = { 0.20f - 0.12f * (float)seg, (float)s * (0.07f + 0.025f * (float)seg), bz + lk->tho_c[2] - lk->tho_r[2] * 0.72f };
        float raise = flying && !landing ? -0.02f : (flying ? 0.02f : 0.10f - 0.02f * (float)seg);
        if (dying) raise = raise * (1.0f - 0.6f * dd.spread) * (1.0f - dd.curl) + 0.05f * dd.curl;
        fly_leg(m, lk, s, R, feet[k], raise);
    }
    /* 날개: 가만히 있을 때는 등 위에 V자로 벌려 둔다. 날 때와 날갯짓할 때는 빠르게 쳐서, 한 번 치는 동안의 여섯 각도를
     * 겹쳐 그린다(흐릿하게 번진 날개). 돌진하려 할 때는 작게 떤다. 멈췄을 때는 처진다 */
    for (int s = -1; s <= 1; s += 2) {
        if (dying) {                                 /* 한 번 크게 떤 뒤, 뒤집히며 펼쳐져 바닥에 붙는다 */
            fly_wing(m, lk, s, 0, lk->wing_open * 0.6f + (1.35f - lk->wing_open * 0.6f) * dd.wing, -0.22f * (1.0f - dd.wing) + dd.flap, 1.0f);
        } else if (stun || b->fly.hp <= 0) {
            fly_wing(m, lk, s, 0, lk->wing_open * 0.6f, -0.22f, 1.0f);
        } else if (flying || waving || charging) {
            float amp = charging && !flying ? 0.35f : 0.95f, mid = charging && !flying ? lk->wing_open + 0.25f : 0.95f;
            float ph = (float)tick * 2.39996f;           /* 틱마다 날개가 다른 자리에 있다(황금각만큼 건너뛴다) */
            for (int k = 0; k < 6; k++) {
                float q = ph + ((float)k - 2.5f) * 0.36f;
                fly_wing(m, lk, s, k, mid + amp * sinf(q), 0.18f + 0.22f * cosf(q), 0.55f);
            }
        } else {
            fly_wing(m, lk, s, 0, lk->wing_open, 0.10f, 1.0f);
        }
    }

    static fly_ctx_t ctx;
    ctx.lk = lk;
    ctx.m = m;
    ctx.fw = 1.0f / S;
    ctx.stun = stun > 0;
    ctx.eye_lit = dd.eye;
    ctx.rage = v->juice && v->juice->have && v->juice->rage ? 1.0f : 0.0f;
    /* 머리 속 뇌의 빛: 진짜 뇌로 도는 판(뇌 지도가 왔다)에서만, 받은 자극과 반응으로(boss_view_brain_glow).
     * 발화는 틱마다 한 번 보고, 번쩍임 사이는 BOSS_GLOW_GAP틱 넘게 둔다. 쓰러지면 눈의 빛과 함께 꺼진다 */
    ctx.brain = ctx.brain_flash = 0.0f;
    ctx.brain_l = ctx.brain_r = 1.0f;
    if (v->brain_map && v->brain_rate) {
        static float prev_rate[BRAIN_GROUP_COUNT];
        static int glow_tick = -1, last_fire = -1000;
        if (tick != glow_tick) {
            if (glow_tick < 0 || tick < glow_tick) last_fire = -1000;          /* 새 판 */
            else if (tick - last_fire >= BOSS_GLOW_GAP && boss_view_brain_fired(v->brain_rate, prev_rate, v->takeoff)) last_fire = tick;
            memcpy(prev_rate, v->brain_rate, sizeof prev_rate);
            glow_tick = tick;
        }
        boss_glow_t g;
        boss_view_brain_glow(v->brain_stim, v->brain_rate, tick - last_fire, tick, &g);
        ctx.brain = (0.30f + 0.70f * g.level) * g.pulse * dd.eye;
        ctx.brain_flash = g.flash * dd.eye;
        ctx.brain_l = g.left;
        ctx.brain_r = g.right;
    }
    /* 돌진하려 할 때의 붉은 기운은 8틱에 한 번 오르내린다(초당 2.5번. 같은 곳이 그보다 자주 밝아졌다 어두워지면 눈에 해롭다) */
    ctx.charge = charging ? 0.55f + 0.45f * sinf((float)tick * (TWO_PI / 8.0f)) : 0.0f;
    ctx.flash = v->hit_ms >= 0 && v->hit_ms < 160 ? 0.7f * (1.0f - (float)v->hit_ms / 160.0f) : 0.0f;
    ctx.vis = 0.35f + 0.65f * expf(-t->depth * FOG_K);
    ctx.lamp = lamp((int)cx < 0 ? 0 : ((int)cx >= VW ? VW - 1 : (int)cx));
    ctx.abd_z = bz + lk->abd_c[2];
    ctx.gx = cx;
    ctx.gy = m->fy - bz * S;
    ctx.gr = 1.05f * S;
    static rjob_t job;
    job = (rjob_t){ im, m, fly_shade, fly_post, &ctx, t->depth, 0, 0, 0, 0, 0 };
    if (ctx.charge > 0.0f) {                         /* 붉은 기운이 모형보다 넓게 번진다 */
        job.whole = 1;
        job.x0 = (int)(cx - 1.1f * S); job.x1 = (int)(cx + 1.1f * S) + 1;
        job.y0 = (int)(ctx.gy - 1.1f * S); job.y1 = (int)(ctx.gy + 1.1f * S) + 1;
    }
    rm_draw(&job);

    /* 돌진 예고의 "!": 겨누는 동안 머리 위에. 처음 두 틱은 크게 찍힌다. 초파리가 벽에 가려 있으면 그리지 않는다 */
    int col = (int)cx < 0 ? 0 : ((int)cx >= VW ? VW - 1 : (int)cx);
    fly_top = m->fy - 0.98f * S;
    fly_px = S;
    fly_seen = t->depth < zbuf[col] && cx > -0.5f * S && cx < (float)VW + 0.5f * S;
    if (b->fly.windup && !stun && t->depth < zbuf[col]) {
        int full = v->cfg ? v->cfg->charge_windup : 12, since = full - (int)b->fly.windup;
        float h = minf(maxf(0.62f * S, 26.0f * U), 74.0f * U);
        bang(im, cx, m->fy - 0.98f * S, h, since <= 0 ? 1.4f : (since == 1 ? 1.15f : 1.0f));
    }
}

/* ---- 다른 참가자 ---------------------------------------------------------------------- */
/* 로비와 규칙 카드, 판정 화면의 그 사람(ui/assets/person.spr)을 입체로 옮긴 머리 큰 꼬마다. 갈색 머리카락이 정수리와 옆과
 * 뒤통수를 덮고(정수리에 삐친 머리 한 가닥), 앞에 살색 얼굴과 반짝이는 까만 눈, 볼, 웃는 입. 참가자 색 윗옷과 소매, 아래는
 * 그 색을 짙게 한 반바지, 맨살 다리와 흰 신발. 옷 색은 로비와 같다(seat_rgb). 오른손에 든 것: 파리채(연두색 자루와
 * 빨간 머리), 스프레이, 끈끈이, 먹이. 파리채는 1인칭과 같은 시간표로 오른쪽에서 왼쪽으로 휘두른다.
 * 걸을 때는 다리와 팔을 번갈아 흔들고 몸이 위아래로 흔들린다. 맞았을 때는 눈을 질끈 감고(> <) 입을 벌리며 뒤로 젖혀지고
 * 깜빡인다. 쓰러지면 바닥에 눕는다(눈은 X). 살금살금이면 조금 웅크린다.
 * 보낸 것에는 맞았는지와 걷는지가 없어서, 사건과 자리의 변화로 짐작해 적어 둔다.
 * 좌표: 그 사람의 앞이 +x, 오른쪽이 +y, 위가 +z이고 원점은 발밑이다. 키는 1칸쯤이다 */
#define OUCH_TICKS 16                /* 맞은 뒤 이만큼 찡그리고 깜빡인다(0.8초) */
#define MAN_TILT   0.08f             /* 정수리가 조금 보이게 내려다보는 각도 */

static struct { int hit, moved; int16_t x, y; } memo[BOSS_PLAYERS];
static int memo_tick = -1;

static void remember_players(const boss_snap_t *b)
{
    int tick = (int)b->tick;
    if (tick == memo_tick) return;
    if (memo_tick < 0 || tick < memo_tick)           /* 새 판 */
        for (int i = 0; i < BOSS_PLAYERS; i++) { memo[i].hit = memo[i].moved = -1000; memo[i].x = b->p[i].x; memo[i].y = b->p[i].y; }
    for (int k = 0; k < b->n_ev && k < BOSS_EVENTS; k++)
        if (b->ev[k].kind == BOSS_EV_HIT_PLAYER && b->ev[k].who < BOSS_PLAYERS) memo[b->ev[k].who].hit = tick;
    for (int i = 0; i < BOSS_PLAYERS; i++) {
        if (b->p[i].x != memo[i].x || b->p[i].y != memo[i].y) memo[i].moved = tick;
        memo[i].x = b->p[i].x;
        memo[i].y = b->p[i].y;
    }
    memo_tick = tick;
}

typedef struct {
    const rmodel_t *m;
    col_t cloth, deep;               /* 참가자 색과 그것을 짙게 한 것(다리, 모자의 테) */
    float fw, vis, lamp, flash;
    int   ouch, dead, blink, item;
} man_ctx_t;

/* 얼굴 위의 점 (u, v)(머리의 단위 공에서 오른쪽, 위)가 꺾인 선 "> "에서 떨어진 거리. dir이 1이면 ">", -1이면 "<" */
static inline float chevron(float u, float v, float cu, float cv, float dir)
{
    float x = (u - cu) * dir, y = v - cv;
    return seg_dist(x, fabsf(y), -0.06f, 0.07f, 0.06f, 0.0f);
}

static acc_t man_shade(const void *ctx, const rhit_t *h)
{
    /* 색은 로비의 사람 그림(ui/assets/person.spr)에서: 살색 CX_TAN, 갈색 머리 C_BROWN과 밝은 쪽 CX_CLAY, 흰 신발 */
    static const col_t skin = { 240, 196, 150 }, ink = { 30, 24, 30 }, white = { 255, 255, 255 }, blush = { 245, 130, 160 };
    static const col_t mouth = { 120, 36, 44 }, shoe = { 246, 246, 250 }, sole = { 178, 182, 196 };
    static const col_t hair = { 140, 95, 60 }, hair_hi = { 193, 137, 88 }, hair_dk = { 92, 60, 38 };
    static const col_t swat_green = { 118, 222, 70 }, swat_groove = { 46, 128, 34 }, swat_red = { 218, 38, 32 }, swat_rim = { 240, 74, 58 };
    static const col_t item_col[BOSS_ITEMS] = { { 96, 102, 120 }, { 84, 212, 232 }, { 240, 140, 40 }, { 250, 200, 60 } };
    const man_ctx_t *f = ctx;
    const rmodel_t *m = f->m;
    acc_t o = { 0, 0, 0, 0 };
    if (h->id >= 0) {
        const rprim_t *P = &m->p[h->id];
        const float *q = h->q;
        float fq = P->kind == RP_ELL ? f->fw / P->rad : f->fw, gloss = 0.12f, rim_k = 0.6f;
        col_t c;
        switch (P->mat) {
        case PM_HEAD: {
            /* 로비의 그 사람: 갈색 머리가 정수리와 옆과 뒤통수를 덮고, 앞에 넓은 살색 얼굴(이마에 물결진 앞머리).
             * 머리카락은 정수리에서 내려오는 결(옅은 줄)과 위쪽의 밝은 빛. 뒤에서 보면 머리카락이다 */
            float fd = q[0] * 0.985f - q[2] * 0.17f, u = q[1], vv = q[2] + 0.06f;
            float fringe = 0.30f + 0.05f * cosf(u * 19.0f) - 0.12f * u * u;
            float face = clamp01(0.5f + (fd - 0.42f) / (fq * 1.2f)) * clamp01(0.5f + (fringe - q[2]) / (fq * 1.2f));
            float lon = atan2f(q[1], q[0]), strand = 0.5f + 0.5f * sinf(lon * 22.0f + q[2] * 3.0f);
            col_t hc = cmix(hair, hair_hi, smooth(0.3f, 0.95f, q[2]) * 0.55f);
            hc = cmix(hc, hair_dk, strand * 0.10f * clamp01((0.05f / fq) - 0.5f));
            c = cmix(hc, skin, face);
            if (face > 0.0f && q[0] > 0.0f) {
                float feat = 0.0f, glint = 0.0f;
                for (int s = -1; s <= 1; s += 2) {
                    float eu = (float)s * 0.30f, ev = 0.02f;
                    if (f->dead) {                       /* X */
                        float du = u - eu, dvv = vv - ev;
                        float d = minf(fabsf(du - dvv), fabsf(du + dvv)) * 0.7071f;
                        feat = maxf(feat, clamp01(0.5f + (0.022f - d) / fq) * clamp01(0.5f + (0.075f - maxf(fabsf(du), fabsf(dvv))) / fq));
                    } else if (f->ouch) {                /* 질끈 감은 눈: > < */
                        feat = maxf(feat, clamp01(0.5f + (0.022f - chevron(u, vv, eu, ev, (float)-s)) / fq));
                    } else {                             /* 까만 눈과 왼쪽 위의 하얀 반짝임, 눈 밑의 볼 */
                        float du = (u - eu) / 0.088f, dvv = (vv - ev) / 0.125f, e = sqrtf(du * du + dvv * dvv);
                        float in = clamp01(0.5f + (1.0f - e) * 0.088f / fq);
                        float gu = u - eu + 0.025f, gv = vv - ev - 0.04f;
                        feat = maxf(feat, in);
                        glint = maxf(glint, clamp01(0.5f + (0.026f - sqrtf(gu * gu + gv * gv)) / fq) * in);
                        float bu = u - (float)s * 0.43f, bv = vv + 0.17f;
                        c = cmix(c, blush, clamp01(1.0f - (bu * bu + bv * bv) / 0.008f) * 0.5f);
                    }
                }
                c = cmix(c, ink, feat * face);
                c = cmix(c, white, glint * 0.9f * face);
                /* 입: 웃는 입. 맞았으면 크게 벌린다 */
                float mv = vv + 0.27f, md;
                if (f->ouch || f->dead) {
                    float du = u / 0.075f, dvv = mv / 0.06f;
                    md = clamp01(0.5f + (1.0f - sqrtf(du * du + dvv * dvv)) * 0.06f / fq);
                    c = cmix(c, mouth, md * face);
                } else {
                    md = fabsf(mv - 2.2f * u * u + 0.012f);
                    c = cmix(c, mouth, clamp01(0.5f + (0.017f - md) / fq) * smooth(0.11f, 0.08f, fabsf(u)) * face);
                }
            }
            break;
        }
        case PM_BODY:                                    /* 몸: 참가자 색 윗옷, 아래쪽은 짙은 같은 색 반바지 */
            c = cmix(f->cloth, f->deep, clamp01(0.5f + (-0.38f - q[2]) / (fq * 1.2f)));
            break;
        case PM_LIMB:                                    /* 팔은 소매(참가자 색), 다리는 맨살 */
            c = P->part == 0 ? f->cloth : skin;
            break;
        case PM_HAIR:                                    /* 정수리에 삐친 머리 */
            c = cmix(hair, hair_hi, 0.35f);
            break;
        case PM_HAND:
            c = skin;
            break;
        case PM_SHOE:
            c = cmix(shoe, sole, smooth(-0.35f, -0.6f, q[2]));
            gloss = 0.2f;
            break;
        case PM_HANDLE: {                                /* 파리채의 연두색 자루. 손잡이(part 1)에는 가로 홈이 촘촘하다 */
            c = swat_green;
            gloss = 0.35f;
            if (P->part == 1) {
                float n = 9.0f, dq = f->fw / sqrtf(maxf(P->baba, 1e-8f)) * n, t = q[0] * n;
                float gr = clamp01(0.5f + (0.2f - fabsf(t - floorf(t) - 0.5f)) / maxf(dq, 1e-4f));
                gr += (0.4f - gr) * clamp01(dq * 2.0f - 0.6f);          /* 홈이 픽셀보다 가늘면 고르게 */
                c = cmix(c, swat_groove, gr);
            }
            break;
        }
        default:                                         /* 든 것 */
            c = item_col[f->item < BOSS_ITEMS ? f->item : 0];
            gloss = 0.5f;
            break;
        }
        c = light_round(c, h->n, gloss, (col_t){ 255, 240, 220 }, rim_k);
        c = cmul(c, f->lamp * (f->dead ? 0.8f : 1.0f));
        c = cmix(c, white, f->flash);
        c = cmix(FOG, c, f->vis);
        o = (acc_t){ c.r, c.g, c.b, 1.0f };
    }
    for (int i = 0; i < h->np; i++) {                /* 파리채의 빨간 머리: 구멍이 촘촘해서 그 사이로 비친다. 테두리는 막혔다 */
        const rprim_t *P = &m->p[h->pid[i]];
        float u = h->pu[i], vv = h->pv[i], fp = maxf(P->fp, 1e-4f), hu = P->len * 0.5f;
        float sd = swat_head_sd(vv, u - hu, P->wid * SWAT_BOT, P->wid, hu, P->wid * SWAT_RAD);
        float rim = clamp01(0.5f + (sd + 0.016f) / fp);
        float hole = swat_hole(u, vv, 0.019f, 0.0062f, fp) * (1.0f - rim);
        col_t c = cmix(swat_red, swat_rim, rim * 0.6f);
        float a = 1.0f - 0.8f * hole;
        float k = 0.70f + 0.30f * clamp01(fabsf(P->nrm[2]));
        c = cmul(c, k * f->lamp);
        c = cmix(c, white, f->flash);
        over(&o, cmix(FOG, c, f->vis), a);
    }
    return o;
}

static void man_post(const void *ctx, int x, int y, acc_t *o)
{
    const man_ctx_t *f = ctx;
    (void)x; (void)y;
    if (f->blink) { o->r *= 0.35f; o->g *= 0.35f; o->b *= 0.35f; o->a *= 0.35f; }     /* 맞았다: 반쯤 비친다 */
}

static void draw_player(image_t *im, const boss_snap_t *b, const boss_view_t *v, const thing_t *t, float eye_x, float eye_y)
{
    static rmodel_t model;
    float scale = UNIT / t->depth, cx = (float)VW * 0.5f * (1.0f + t->side / t->depth), fy = MID + EZ * scale;
    int i = t->idx, alive = b->p[i].alive, tick = (int)b->tick;
    float z = alive ? (float)b->p[i].z / 100.0f : 0.0f;          /* 뛰어올랐으면 그만큼 위에 그린다 */
    rgb_t pc = seat_rgb(v, i);
    int ago = tick - memo[i].hit, ouch = alive && ago >= 0 && ago < OUCH_TICKS, blink = ouch && (ago / 2) % 2;
    int walking = alive && tick - memo[i].moved < 4;
    int sneak = alive && b->p[i].sneak, item = b->p[i].item, swing = alive && b->p[i].cool >= 6;

    /* 그 사람의 앞과 오른쪽에서 본 화면의 축. 나에게서 그 사람으로 가는 방향에 견준다 */
    float pa = (float)b->p[i].ang * TWO_PI / 65536.0f, hx = cosf(pa), hy = sinf(pa);
    float vx = t->x - eye_x, vy = t->y - eye_y, len = sqrtf(vx * vx + vy * vy);
    if (len < 1e-4f) { vx = 1.0f; vy = 0.0f; len = 1.0f; }
    vx /= len; vy /= len;
    float dvx = vx * hx + vy * hy, dvy = -vx * hy + vy * hx;
    floor_shadow(im, t, cx, fy, scale, sinf(MAN_TILT + atan2f(EZ - 0.5f, t->depth)), dvx, dvy, alive ? 0.24f : 0.55f, alive ? 0.22f : 0.26f, alive ? 0.0f : -0.25f,
                 0.42f - 0.25f * clamp01(z), NULL, 0);
    float tilt = MAN_TILT + atan2f(EZ - 0.5f - z, t->depth);
    tilt = tilt < -0.7f ? -0.7f : (tilt > 0.9f ? 0.9f : tilt);
    float cp = cosf(tilt), sp = sinf(tilt);
    const float dir0[3] = { dvx * cp, dvy * cp, -sp }, rv0[3] = { -dvy, dvx, 0.0f }, up0[3] = { dvx * sp, dvy * sp, cp };
    /* 자세: 맞으면 뒤로 젖혀지고, 쓰러지면 등을 대고 눕는다. 도는 중심의 높이 */
    float lean = !alive ? TWO_PI / 4.0f : (ouch ? 0.30f * (1.0f - (float)ago / OUCH_TICKS) : 0.0f), piv = alive ? 0.0f : 0.25f;
    float dir[3], rv[3], up[3];
    to_body(dir0, lean, 0.0f, dir);
    to_body(rv0, lean, 0.0f, rv);
    to_body(up0, lean, 0.0f, up);
    rmodel_t *m = &model;
    rm_begin(m, rv, up, dir, cx + piv * (rv0[2] - rv[2]) * scale, fy - z * scale - piv * (up0[2] - up[2]) * scale, scale);

    /* 걸음: 다리와 팔을 번갈아 흔들고 몸이 위아래로 흔들린다 */
    float w = (float)tick * 1.1f, sw = walking ? sinf(w) : 0.0f, bob = walking ? 0.018f * fabsf(cosf(w)) : 0.0f;
    float k = sneak ? 0.86f : 1.0f;                  /* 살금살금: 웅크린다 */
    float c[3], r[3];
    c[0] = 0.0f; c[1] = 0.0f; c[2] = (0.70f + bob) * k + (1.0f - k) * 0.12f;
    r[0] = 0.245f; r[1] = 0.25f; r[2] = 0.235f;
    rm_ell0(m, PM_HEAD, 0, 0, c, r);
    {                                                /* 정수리에 뒤로 삐친 머리 한 가닥(로비 그림의 꼭대기) */
        const float t0[3] = { -0.02f, 0.0f, c[2] + r[2] - 0.04f }, t1[3] = { -0.07f, 0.02f, c[2] + r[2] + 0.035f };
        const float t2[3] = { -0.03f, 0.06f, c[2] + r[2] + 0.06f };
        rm_cap(m, PM_HAIR, 0, 0, t0, t1, 0.04f);
        rm_cap(m, PM_HAIR, 0, 1, t1, t2, 0.026f);
    }
    c[2] = (0.33f + bob) * k;
    r[0] = 0.155f; r[1] = 0.175f; r[2] = 0.19f * k;
    rm_ell0(m, PM_BODY, 0, 0, c, r);
    for (int s = -1; s <= 1; s += 2) {
        float fs = (float)s, step = -fs * sw;            /* 이 발이 앞으로 나간 만큼 */
        float lift = walking ? 0.05f * maxf(0.0f, fs * cosf(w)) : 0.0f;
        const float hip[3] = { 0.0f, fs * 0.08f, 0.2f * k + bob };
        const float ank[3] = { 0.08f * step, fs * 0.085f, 0.075f + lift };
        rm_cap(m, PM_LIMB, s, 1, hip, ank, 0.056f);
        c[0] = ank[0] + 0.03f; c[1] = ank[1]; c[2] = ank[2] - 0.03f;
        r[0] = 0.09f; r[1] = 0.062f; r[2] = 0.048f;
        rm_ell0(m, PM_SHOE, s, 0, c, r);
    }
    /* 왼팔은 걸음에 맞춰 흔들고, 오른팔은 든 것을 쥐었다(방금 썼으면 앞으로 휘두른다) */
    const float shl[3] = { 0.0f, -0.16f, 0.45f * k }, shr[3] = { 0.0f, 0.16f, 0.45f * k };
    const float hl[3] = { 0.07f * sw, -0.225f, 0.27f * k };
    float hr[3] = { 0.02f, 0.245f, 0.34f * k };
    /* 파리채를 휘두르면 1인칭과 같은 시간표로 그 사람의 오른쪽에서 왼쪽으로 가로로 크게 돈다. 자세의 가로 자리를 채가
     * 가리키는 방향(오른쪽 +)으로, 높이를 채의 들린 정도로 옮긴다. sw_w는 휘두르는 자세의 몫이다(되돌아오며 0이 된다) */
    float sw_up[3] = { 0.0f, 0.0f, 1.0f }, sw_w = 0.0f;
    int sk = item == BOSS_SWATTER ? boss_view_swing_tick(b, i, v->cfg, v->end_ms) : -1;
    if (sk >= 0 && sk < BOSS_SWING_TICKS) {
        boss_swing_pose_t sp;
        boss_view_swing_pose((float)sk, &sp);
        float yaw = 1.6f * maxf(-1.0f, minf(1.0f, sp.x / 185.0f)), el = 0.55f - 0.0075f * sp.y;
        sw_w = 1.0f - smooth(2.5f, 6.0f, (float)sk);
        sw_up[0] = cosf(el) * cosf(yaw); sw_up[1] = cosf(el) * sinf(yaw); sw_up[2] = sinf(el);
        float ya = 0.8f * yaw, ea = 0.6f * el - 0.1f, arm[3] = { shr[0] + 0.26f * cosf(ea) * cosf(ya), shr[1] + 0.26f * cosf(ea) * sinf(ya), shr[2] + 0.26f * sinf(ea) };
        for (int q = 0; q < 3; q++) hr[q] += (arm[q] - hr[q]) * sw_w;
    } else if (swing && item != BOSS_SWATTER) {
        hr[0] = 0.24f; hr[1] = 0.16f; hr[2] = 0.42f * k;
    }
    rm_cap(m, PM_LIMB, -1, 0, shl, hl, 0.05f);
    rm_cap(m, PM_LIMB, 1, 0, shr, hr, 0.05f);
    r[0] = r[1] = r[2] = 0.058f;
    rm_ell0(m, PM_HAND, -1, 0, hl, r);
    rm_ell0(m, PM_HAND, 1, 0, hr, r);
    if (item == BOSS_SWATTER) {                      /* 파리채: 어깨에 메듯 뒤로 기울여 쥐어서, 옆에서 볼 때 얼굴을 가리지 않는다 */
        float up_[3] = { -0.50f, 0.22f, 0.84f };
        float l = sqrtf(dot3(up_, up_));
        for (int q = 0; q < 3; q++) up_[q] = up_[q] / l + (sw_up[q] - up_[q] / l) * sw_w;
        l = sqrtf(dot3(up_, up_));
        for (int q = 0; q < 3; q++) up_[q] /= l;
        /* 머리는 앞쪽으로 40도 돌려 세워서 앞에서도 옆에서도 보인다. 휘두를 때는 넓은 면이 가는 쪽을 보게 세운다
         * (오른쪽이나 왼쪽으로 뻗은 순간에는 앞에서 넓은 면이 보인다) */
        float e2[3] = { 0.55f * (1.0f - sw_w), 0.84f * (1.0f - sw_w), sw_w };
        float dd = dot3(e2, up_);
        for (int q = 0; q < 3; q++) e2[q] -= up_[q] * dd;
        l = sqrtf(dot3(e2, e2));
        for (int q = 0; q < 3; q++) e2[q] /= l;
        /* 손을 따라 자루의 자리: 홈이 파인 굵은 손잡이(-0.09~0.07), 가는 자루(~0.31), 두 갈래로 갈라진 목, 머리(0.35~) */
        float g0[3], g1[3], nk[3], tip[3];
        for (int q = 0; q < 3; q++) {
            g0[q] = hr[q] - up_[q] * 0.09f; g1[q] = hr[q] + up_[q] * 0.07f;
            nk[q] = hr[q] + up_[q] * 0.31f; tip[q] = hr[q] + up_[q] * 0.35f;
        }
        rm_cap(m, PM_HANDLE, 1, 1, g0, g1, 0.021f);
        rm_cap(m, PM_HANDLE, 1, 0, g1, nk, 0.010f);
        for (int s = -1; s <= 1; s += 2) {
            float fk[3];
            for (int q = 0; q < 3; q++) fk[q] = tip[q] + e2[q] * (float)s * 0.045f + up_[q] * 0.012f;
            rm_cap(m, PM_HANDLE, 1, 2, nk, fk, 0.0075f);
        }
        rm_plate(m, PM_MESH, 1, 0, tip, up_, e2, 0.25f, 0.115f, 1.0f);
    } else if (item == BOSS_SPRAY) {
        const float a0[3] = { hr[0] + 0.02f, hr[1], hr[2] - 0.02f }, a1[3] = { hr[0] + 0.02f, hr[1], hr[2] + 0.16f };
        rm_cap(m, PM_ITEM, 1, 0, a0, a1, 0.05f);
    } else {
        c[0] = hr[0] + 0.05f; c[1] = hr[1]; c[2] = hr[2] + 0.04f;
        r[0] = r[1] = r[2] = item == BOSS_TRAP ? 0.075f : 0.07f;
        if (item == BOSS_BAIT) r[2] = 0.05f;
        rm_ell0(m, PM_ITEM, 1, 0, c, r);
    }

    static man_ctx_t ctx;
    ctx.m = m;
    ctx.cloth = (col_t){ (float)pc.r, (float)pc.g, (float)pc.b };
    ctx.deep = cmul(ctx.cloth, 0.7f);                /* 로비 그림의 그늘(30% 짙게) */
    ctx.fw = 1.0f / scale;
    ctx.vis = 0.35f + 0.65f * expf(-t->depth * FOG_K);
    ctx.lamp = lamp((int)cx < 0 ? 0 : ((int)cx >= VW ? VW - 1 : (int)cx));
    ctx.flash = ouch && ago < 3 ? 0.45f * (1.0f - (float)ago / 3.0f) : 0.0f;
    ctx.ouch = ouch; ctx.dead = !alive; ctx.blink = blink; ctx.item = item;
    static rjob_t job;
    job = (rjob_t){ im, m, man_shade, man_post, &ctx, t->depth, 0, 0, 0, 0, 0 };
    rm_draw(&job);
}

static void draw_trap(image_t *im, const thing_t *t)
{
    static const col_t goo = { 240, 140, 40 };
    float scale = UNIT / t->depth, cx = (float)VW * 0.5f * (1.0f + t->side / t->depth), cy = MID + (EZ - 0.4f) * scale;
    float r = maxf(0.12f * scale, 1.5f);
    shadow(im, t, cx, MID + EZ * scale, r * 0.9f, 0.4f);
    int x0 = (int)floorf(cx - r - 1.0f), x1 = (int)ceilf(cx + r + 1.0f), y0 = (int)floorf(cy - r - 1.0f), y1 = (int)ceilf(cy + r + 1.0f);
    if (x0 < 0) x0 = 0;
    if (x1 > VW) x1 = VW;
    if (y0 < VY) y0 = VY;
    if (y1 > VY + VH) y1 = VY + VH;
    for (int x = x0; x < x1; x++) {
        if (t->depth >= zbuf[x]) continue;
        for (int y = y0; y < y1; y++) {
            float nx = ((float)x + 0.5f - cx) / r, ny = ((float)y + 0.5f - cy) / r, spec;
            float cov = in_ell(nx, ny, 0.0f, 0.0f, 1.0f, 1.0f, r);
            if (cov <= 0.0f) continue;
            col_t c = cmul(goo, lit(nx, ny, &spec));
            c.r += spec * 120.0f; c.g += spec * 120.0f; c.b += spec * 120.0f;
            px_mix(im, x, y, c, cov);
        }
    }
}

/* 먹이: 바닥에 놓인 과일 조각(노란 껍질에 밝은 속). 초파리가 먹을수록 작아진다 */
static void draw_bait(image_t *im, const boss_snap_t *b, const thing_t *t)
{
    static const col_t peel = { 250, 196, 56 }, flesh = { 255, 240, 170 };
    float scale = UNIT / t->depth, cx = (float)VW * 0.5f * (1.0f + t->side / t->depth), fy = MID + EZ * scale;
    float left = (float)b->bait[t->idx].left / 255.0f, rx = maxf((0.12f + 0.14f * left) * scale, 2.0f), ry = rx * 0.62f;
    float cy = fy - ry * 0.9f;
    shadow(im, t, cx, fy, rx * 1.2f, 0.4f);
    int x0 = (int)floorf(cx - rx - 1.0f), x1 = (int)ceilf(cx + rx + 1.0f), y0 = (int)floorf(cy - ry - 1.0f), y1 = (int)ceilf(cy + ry + 1.0f);
    if (x0 < 0) x0 = 0;
    if (x1 > VW) x1 = VW;
    if (y0 < VY) y0 = VY;
    if (y1 > VY + VH) y1 = VY + VH;
    for (int x = x0; x < x1; x++) {
        if (t->depth >= zbuf[x]) continue;
        for (int y = y0; y < y1; y++) {
            float nx = ((float)x + 0.5f - cx) / rx, ny = ((float)y + 0.5f - cy) / ry, spec;
            float cov = in_ell(nx, ny, 0.0f, 0.0f, 1.0f, 1.0f, ry);
            if (cov <= 0.0f) continue;
            col_t c = cmul(cmix(peel, flesh, smooth(0.1f, -0.6f, ny) * 0.7f), lit(nx, ny, &spec));
            c.r += spec * 90.0f; c.g += spec * 90.0f; c.b += spec * 90.0f;
            px_mix(im, x, y, c, cov);
        }
    }
}

static void draw_things(image_t *im, const boss_snap_t *b, const boss_view_t *v, int eye, float px, float py, float dx, float dy)
{
    thing_t list[1 + BOSS_PLAYERS + BOSS_PROJ + BOSS_BAITS];
    float plx = -dy * PLANE, ply = dx * PLANE, inv = 1.0f / (plx * dy - dx * ply);
    int n = 0;
    const boss_snap_t *hf = b->outcome == BOSS_GOING ? boss_juice_held(v->juice, b->tick) : NULL;     /* 멈춰 그리는 동안은 그 자리 */
    list[n++] = (thing_t){ (float)(hf ? hf : b)->fly.x / BOSS_FIX, (float)(hf ? hf : b)->fly.y / BOSS_FIX, 0, 0, 0, 0 };
    for (int i = 0; i < b->n_players && i < BOSS_PLAYERS; i++)
        if (i != eye) list[n++] = (thing_t){ (float)b->p[i].x / BOSS_FIX, (float)b->p[i].y / BOSS_FIX, 0, 0, 1, i };
    for (int k = 0; k < b->n_proj && k < BOSS_PROJ; k++)
        list[n++] = (thing_t){ (float)b->proj[k].x / BOSS_FIX, (float)b->proj[k].y / BOSS_FIX, 0, 0, 2, k };
    for (int k = 0; k < b->n_bait && k < BOSS_BAITS; k++)
        list[n++] = (thing_t){ (float)b->bait[k].x / BOSS_FIX, (float)b->bait[k].y / BOSS_FIX, 0, 0, 3, k };
    for (int i = 0; i < n; i++) {                    /* 눈 기준 좌표: side는 오른쪽으로, depth는 앞으로 */
        float rx = list[i].x - px, ry = list[i].y - py;
        list[i].side = inv * (dy * rx - dx * ry);
        list[i].depth = inv * (-ply * rx + plx * ry);
    }
    for (int i = 1; i < n; i++)                      /* 먼 것부터 */
        for (int j = i; j > 0 && list[j].depth > list[j - 1].depth; j--) {
            thing_t tmp = list[j]; list[j] = list[j - 1]; list[j - 1] = tmp;
        }
    remember_players(b);
    draw_floor_marks(im, b, v, px, py, dx, dy);
    /* 손맛 연출이 초파리를 몇 틱 멈춰 그린다(분노 전환, 막기 성공. boss_juice_held): 그 틱의 자세와 자리로. 체력은 지금 것 */
    const boss_snap_t *fb = b;
    static boss_snap_t frozen;
    if (hf) {
        frozen = *b;
        frozen.fly = hf->fly;
        frozen.fly.hp = b->fly.hp;
        frozen.tick = hf->tick;
        frozen.n_ev = 0;
        fb = &frozen;
    }
    for (int i = 0; i < n; i++) {
        if (list[i].depth < 0.2f) continue;          /* 등 뒤에 있다 */
        if (list[i].kind == 0) draw_fly(im, fb, v, &list[i], px, py);
        else if (list[i].kind == 1) draw_player(im, b, v, &list[i], px, py);
        else if (list[i].kind == 2) draw_trap(im, &list[i]);
        else draw_bait(im, b, &list[i]);
    }
}

/* ---- 손에 든 무기 --------------------------------------------------------------------- */
/* 가로줄 하나(가운데에서 dy)에서, 자루 쪽 좌표(s = dx ax + dy ay, u = dx bx + dy by)로 s0~s1, u0~u1인 기울인 네모에 드는
 * dx의 범위. 없으면 0 */
static int tilt_span(float dy, float ax, float ay, float bx, float by, float s0, float s1, float u0, float u1, float *x0, float *x1)
{
    const float k[2] = { ax, bx }, c[2] = { dy * ay, dy * by }, lo_[2] = { s0, u0 }, hi_[2] = { s1, u1 };
    float lo = -1e9f, hi = 1e9f;
    for (int i = 0; i < 2; i++) {
        if (fabsf(k[i]) < 1e-6f) {
            if (c[i] < lo_[i] || c[i] > hi_[i]) return 0;
            continue;
        }
        float p = (lo_[i] - c[i]) / k[i], q = (hi_[i] - c[i]) / k[i];
        lo = maxf(lo, minf(p, q));
        hi = minf(hi, maxf(p, q));
    }
    *x0 = lo; *x1 = hi;
    return lo <= hi;
}

/* 1인칭의 파리채: 흔한 플라스틱 파리채. 빨간 머리(둥근 모서리의 사다리꼴, 구멍이 촘촘하고 테두리는 막혔다), 연두색의 가늘고
 * 긴 자루(머리 밑에서 두 갈래로 갈라져 머리를 잡는다), 가로 홈이 촘촘한 굵은 손잡이와 그 끝의 걸이 구멍.
 * (ox, oy)는 머리의 밑 가운데, th는 자루가 기운 각도(머리가 왼쪽으로), scale은 크기(1이면 머리의 길이 48G, 끝의 반너비 26G,
 * 머리 밑에서 손잡이까지 18G, 손잡이 34G)다. alpha는 진하기, head_only가 1이면 머리만 그린다(휘두를 때의 잔상).
 * 한 번 훑으며 픽셀마다 자루 쪽 좌표 (s, u)를 구해 거리로 칠하고 무늬는 좌표로 정한다(덩어리를 늘리지 않는다).
 * 손에 든 그림이라 방의 조명을 받지 않는다. 색을 밝게 두어 어두운 방에서도 빨강과 연두가 또렷하고, 구멍으로 뒤가 비친다 */
static void fp_swatter(image_t *im, float ox, float oy, float th, float scale, float alpha, int head_only)
{
    static const col_t red = { 226, 40, 34 }, red_rim = { 248, 92, 72 }, red_ink = { 118, 12, 14 };
    static const col_t green = { 126, 228, 74 }, green_dk = { 40, 124, 30 }, green_hi = { 222, 255, 196 };
    const float g = G * scale, hl = 48.0f * g, rt = 26.0f * g, sl = 18.0f * g, gl = 34.0f * g;
    const float ax = -sinf(th), ay = -cosf(th), bx = cosf(th), by = -sinf(th);    /* 자루를 따라 머리 쪽, 그에 수직인 오른쪽 */
    const float rb = rt * SWAT_BOT, rad = rt * SWAT_RAD, he = hl * 0.5f;
    const float rs = 1.7f * g, rg = 2.9f * g, rf = 1.1f * g, fk = 7.5f * g, pitch = 2.3f * g, rim_w = 2.6f * g;
    const float end = head_only ? 0.0f : -(sl + gl), hang = end + 1.4f * rg;      /* 손잡이의 끝, 걸이 구멍의 가운데 */
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
    for (int k = 0; k < 6; k++) {                    /* 그리는 네모: 머리의 네 귀와 손잡이의 끝 */
        float s = k < 2 ? hl : (k < 4 ? 0.0f : end - rg), u = ((k & 1) ? 1.0f : -1.0f) * (k < 4 ? rt : rg);
        float px = ox + ax * s + bx * u, py = oy + ay * s + by * u;
        x0 = minf(x0, px); x1 = maxf(x1, px); y0 = minf(y0, py); y1 = maxf(y1, py);
    }
    int ix0 = (int)maxf(floorf(x0) - 1.0f, 0.0f), ix1 = (int)minf(ceilf(x1) + 1.0f, (float)im->w);
    int iy0 = (int)maxf(floorf(y0) - 1.0f, 0.0f), iy1 = (int)minf(ceilf(y1) + 1.0f, (float)im->h);
    const float wg = maxf(rg, rb * 0.55f + rf) + 1.0f;          /* 연두가 있는 너비(자루 쪽 좌표) */
    for (int y = iy0; y < iy1; y++) {
        /* 이 줄에서 머리와 자루를 덮는 기울인 네모 둘에 드는 곳만 본다(둘러싼 네모를 다 훑지 않는다) */
        float dy = (float)y + 0.5f - oy, ha, hb, ga, gb;
        int on_h = tilt_span(dy, ax, ay, bx, by, -1.0f, hl + 1.0f, -rt - 1.0f, rt + 1.0f, &ha, &hb);
        int on_g = !head_only && tilt_span(dy, ax, ay, bx, by, end - rg - 1.0f, rim_w + 1.0f, -wg, wg, &ga, &gb);
        if (!on_h && !on_g) continue;
        float lo = on_h ? (on_g ? minf(ha, ga) : ha) : ga, hi = on_h ? (on_g ? maxf(hb, gb) : hb) : gb;
        int xa = (int)maxf(floorf(ox + lo), (float)ix0), xb = (int)minf(ceilf(ox + hi) + 1.0f, (float)ix1);
        for (int x = xa; x < xb; x++) {
            float dx = (float)x + 0.5f - ox, s = dx * ax + dy * ay, u = dx * bx + dy * by;
            /* 연두: 자루와 손잡이는 한 막대(손잡이 쪽이 굵다), 목의 두 갈래 */
            if (!head_only && s < rim_w + 1.0f && fabsf(u) < wg) {
                float sc = s < end ? end : (s > -fk ? -fk : s), groove = 0.0f;
                if (sc < -sl - 3.0f * g && sc > hang + rg) {
                    float ph = (s + sl) / pitch;
                    groove = clamp01(0.5f + (0.22f - fabsf(ph - floorf(ph) - 0.5f)) * pitch);
                }
                float r = rs + (rg - rs) * smooth(-sl, -sl - 3.0f * g, sc) - 0.35f * g * groove;
                float d = sqrtf(u * u + (s - sc) * (s - sc)), dg = d - r, lat = u / r;
                if (s > -fk - rf - 1.0f)
                    for (int k = -1; k <= 1; k += 2) {
                        float df = seg_dist(u, s, 0.0f, -fk, (float)k * rb * 0.55f, rim_w) - rf;
                        if (df < dg) { dg = df; lat = 0.0f; }
                    }
                float cg = clamp01(0.5f - dg);
                if (s < hang + 2.0f * g) cg *= 1.0f - clamp01(0.5f + 0.95f * g - sqrtf(u * u + (s - hang) * (s - hang)));
                if (cg > 0.0f) {
                    float l = clamp01(fabsf(lat)), sh = sqrtf(1.0f - 0.9f * l * l), e = (lat + 0.35f) / 0.22f;
                    e = maxf(0.0f, 1.0f - 0.5f * e * e);            /* 하이라이트: 가운데가 1인 좁은 띠 */
                    col_t c = cmix(green_dk, green, 0.3f + 0.7f * sh);
                    c = cmix(c, green_hi, 0.5f * e * e);
                    px_mix(im, x, y, cmix(c, green_dk, groove * 0.75f), cg * alpha);
                }
            }
            if (s < -1.0f) continue;
            /* 빨강: 머리. 테두리는 밝고 막혔으며, 그 안쪽에 가는 골이 있고, 안은 구멍이 촘촘하다 */
            float sd = swat_head_sd(u, s - he, rb, rt, he, rad), ch = clamp01(0.5f - sd);
            if (ch <= 0.0f) continue;
            float rim = clamp01(0.5f + sd + rim_w);
            if (head_only) {                         /* 잔상: 구멍 무늬 없이 테두리만 밝은 옅은 머리(빨리 지나가 흐릿하다) */
                px_mix(im, x, y, cmix(red, red_rim, rim * 0.8f), ch * (0.6f + 0.4f * rim) * alpha);
                continue;
            }
            float line = clamp01(0.5f + 0.45f * g - fabsf(sd + rim_w));
            float hole = swat_hole(s, u, 2.5f * g, 0.8f * g, 1.0f) * (1.0f - rim);
            col_t c = cmix(red, red_rim, rim * 0.6f);
            c = cmix(c, red_ink, maxf(line * 0.55f, clamp01(0.5f + sd + 0.9f * g) * 0.5f));
            c = cmix(c, red_ink, hole * 0.6f);
            px_mix(im, x, y, c, ch * (1.0f - 0.72f * hole) * alpha);
        }
    }
}

/* 휘두름의 한 자세(boss_view_swing_pose)로 파리채를 그린다. 자세의 자리는 머리의 가운데라서 머리의 밑으로 옮겨 넘긴다 */
static void fp_swatter_at(image_t *im, const boss_swing_pose_t *p, float alpha, int head_only)
{
    float he = 24.0f * G * p->k, cx = (float)VW * 0.5f + p->x * G, cy = MID + p->y * G;
    fp_swatter(im, cx + sinf(p->th) * he, cy + cosf(p->th) * he, p->th, p->k, alpha, head_only);
}

/* 무기는 3D 화면의 일부라서 크게 그린다. 자리는 화면 너비를 480으로 나눈 단위(G)로 적는다 */
static void draw_weapon(image_t *im, const boss_snap_t *b, const boss_view_t *v, int me)
{
    int item = b->p[me].item, used = b->p[me].cool >= 6;         /* 방금 썼다 */
    float bx = (float)VW * 0.5f + 92.0f * G, by = (float)(VY + VH) + 2.0f * G;      /* 손이 있는 자리(화면 아래 오른쪽) */
    if (item == BOSS_SWATTER) {
        /* 쥐고 있을 때는 오른쪽 아래에서 비스듬히 세운다. 휘두르면 오른쪽 위에서 조준 표시 바로 아래를 지나 왼쪽 아래로
         * 크게 가로지르고(빨리 지나가는 틱에는 지나온 자리에 머리의 잔상), 화면 아래로 내려갔다가 제자리로 올라온다 */
        boss_swing_t sw;
        boss_view_swing(boss_view_swing_tick(b, me, v->cfg, v->end_ms), &sw);
        for (int g = 0; g < sw.n_ghost; g++) fp_swatter_at(im, &sw.ghost[g], sw.ghost_a[g], 1);
        fp_swatter_at(im, &sw.at, 1.0f, 0);
    } else if (item == BOSS_SPRAY) {
        float x = bx - 22.0f * G, y = by - (used ? 62.0f : 54.0f) * G;
        hd_vgrad(im, x, y + 10.0f * G, 26.0f * G, 60.0f * G, 5.0f * G, hd_rgb(84, 212, 232), hd_rgb(36, 128, 160), 1.0f);
        hd_rrect(im, x + 3.0f * G, y + 26.0f * G, 20.0f * G, 13.0f * G, 2.0f * G, hd_rgb(236, 240, 244), 0.92f);
        hd_rrect(im, x + 6.0f * G, y + 1.0f * G, 14.0f * G, 11.0f * G, 3.0f * G, hd_rgb(226, 230, 236), 1.0f);
        hd_rrect(im, x + 2.0f * G, y + 3.0f * G, 6.0f * G, 4.0f * G, 1.5f * G, hd_rgb(60, 64, 78), 1.0f);
        if (used)                                                 /* 뿜는 물줄기: 화면 가운데 쪽으로 퍼진다 */
            for (int k = 0; k < 12; k++) {
                float t = (float)k / 11.0f;
                hd_ellipse(im, x - t * 70.0f * G, y + 4.0f * G - t * 42.0f * G, (3.0f + 11.0f * t) * G, (2.5f + 8.0f * t) * G,
                           hd_rgb(220, 244, 250), 0.42f * (1.0f - t * 0.7f));
            }
    } else if (item == BOSS_BAIT) {                              /* 먹이: 노란 과일 조각 */
        float x = bx - 14.0f * G, y = by - (used ? 44.0f : 30.0f) * G, r = 18.0f * G;
        hd_ellipse(im, x, y, r * 1.25f, r * 0.8f, hd_rgb(196, 140, 30), 1.0f);
        hd_ellipse(im, x - r * 0.06f, y - r * 0.08f, r * 1.15f, r * 0.7f, hd_rgb(250, 200, 60), 1.0f);
        hd_ellipse(im, x - r * 0.3f, y - r * 0.3f, r * 0.5f, r * 0.22f, hd_rgb(255, 240, 170), 0.85f);
    } else {
        float x = bx - 14.0f * G, y = by - (used ? 46.0f : 32.0f) * G, r = 17.0f * G;
        hd_ellipse(im, x, y, r, r * 0.9f, hd_rgb(180, 92, 20), 1.0f);
        hd_ellipse(im, x - r * 0.08f, y - r * 0.1f, r * 0.9f, r * 0.8f, hd_rgb(240, 140, 40), 1.0f);
        hd_ellipse(im, x - r * 0.35f, y - r * 0.4f, r * 0.3f, r * 0.2f, hd_rgb(255, 226, 170), 0.8f);
    }
}

/* ---- 상태 표시 ------------------------------------------------------------------------ */
/* 상태 표시는 3D 화면 위에 작게 띄운다(화면을 가리는 띠를 두지 않는다). 둠 같은 1인칭 게임의 배치를 따랐다:
 * 맨 위 가운데에 상대의 체력, 왼쪽 아래에 내 체력, 오른쪽 아래에 무기와 남은 수, 가운데에 조준 표시.
 * 자리는 화면을 960x536으로 본 단위(U)로 적는다. 글자 한 줄이 화면 높이의 2%쯤이다(2400x1340에서 30픽셀). */
#define HW 960.0f
#define HH 536.0f

/* 글자. 자리는 U 단위, k는 글자 크기의 배율(1이면 12U), a는 진하기. 폭(U)을 돌려준다 */
static float text(image_t *im, float x, float y, const char *s, rgb_t c, float k, float a)
{
    hd_text(im, x * U, y * U, s, c, CELL * k * U, a);
    return (float)ui_text_w(s) * k;
}

static void plate(image_t *im, float x, float y, float w, float h, float a)
{
    hd_rrect(im, x * U, y * U, w * U, h * U, 5.0f * U, hd_rgb(8, 10, 18), a);
}

/* 막대 하나. 값(0~1)만큼 차고, mark가 0보다 크면 그 자리에 세로줄(기준)을 긋는다 */
static void bar(image_t *im, float x, float y, float w, float h, float v, float mark, rgb_t c)
{
    hd_rrect(im, x * U, y * U, w * U, h * U, h * 0.5f * U, hd_rgb(40, 44, 60), 0.9f);
    if (v > 0.01f) hd_rrect(im, x * U, y * U, maxf(w * clamp01(v), h) * U, h * U, h * 0.5f * U, c, 1.0f);
    if (mark > 0.0f) hd_rrect(im, (x + w * clamp01(mark) - 0.5f) * U, (y - 2.0f) * U, 1.0f * U, (h + 4.0f) * U, 0.5f * U, hd_rgb(255, 255, 255), 1.0f);
}

/* 초파리 뇌: 왼쪽 위. 그림은 미니게임 화면의 뇌 표시 자리와 크기 그대로, 위에 입체 뇌(ui/brain3d.h)를, 아래에 반응 막대
 * (ui/compose.c)를 그리고 그 안의 글자만 다시 그린다.
 * "자극"은 참가자가 다가가서 초파리에게 주는 다가옴 자극이고 "도약"은 뇌의 달아남 반응이다. 도약 막대가 세로줄
 * (뛰는 기준)을 넘으면 초파리가 뛰어올라 달아난다. "단맛"은 먹이에 닿았을 때 들어가는 맛 자극이고 "먹기"는 뇌의 먹기
 * 반응(진짜 뇌에서는 주둥이를 내미는 운동 뉴런)이다. 먹기 막대가 세로줄을 넘으면 먹는다. 맨 아래에 초파리가 지금
 * 무엇을 하는지 적는다. 차지한 자리의 오른쪽 끝(U)을 돌려준다 */
static float draw_brain(image_t *im, const boss_snap_t *b, const boss_view_t *v)
{
    static canvas_t *small;
    static const float zero[BRAIN_GROUP_COUNT];
    const float *stim = v->brain_stim ? v->brain_stim : zero, *rate = v->brain_rate;
    if (!rate) return 0.0f;
    if (!small) small = canvas_new(BRAIN_PANEL_W + 2, BRAIN_PANEL_H + 2);
    if (!small) return 0.0f;
    int n = im->w / SCREEN_W / 2 > 0 ? im->w / SCREEN_W / 2 : 1;                 /* 그림의 픽셀 하나가 몇 픽셀인가 */
    float pw = (float)((BRAIN_PANEL_W + 2) * n) / U, ph = (float)((BRAIN_PANEL_H + 2) * n) / U, x = 10.0f, y = 10.0f, w = pw + 10.0f;
    plate(im, x, y, w, 13.0f + ph + 84.0f, 0.72f);
    text(im, x + 5.0f, y + 3.0f, "초파리 뇌", SKY, 0.8f, 1.0f);
    /* 진짜 뇌인가(뇌 지도가 왔다). 그림이 같은 입체 뇌라 이름 곁에 적어 가린다 */
    const char *kind = v->brain_map ? "진짜 뇌" : "가짜 뇌";
    text(im, x + w - 5.0f - (float)ui_text_w(kind) * 0.7f, y + 4.0f, kind, v->brain_map ? KEY : DIM, 0.7f, 1.0f);

    /* 그림: 위는 미니게임 화면과 같은 천천히 도는 입체 뇌(ui/brain3d.h), 아래는 반응 막대 다섯(L E B F R).
     * 점 자료가 없으면 전의 평면 그림(진짜 뇌이면 뇌 지도, 아니면 점 격자) */
    const ui_text_item_t *items;
    int ox = (int)((x + 5.0f) * U), oy = (int)((y + 13.0f) * U);
    int solid = brain3d_load(B3_PATH) > 0;
    ui_clear(small, C_BLACK);
    ui_text_capture_begin(small);
    if (solid) compose_brain_frame(small, 1, 1, rate);
    else compose_brain_panel(small, 1, 1, stim, rate, v->brain_map, b->tick / 2);
    int k = ui_text_capture_end(&items);
    hd_canvas(im, ox, oy, small, n);
    if (solid) {
        px_t p = { im, n, ox, oy };
        brain3d_draw(&p, 1, 1, BRAIN_PANEL_W - 1, BRAIN_PANEL_GRAPH_H, b->tick,      /* 오른쪽 테두리는 남긴다 */
                     &(brain3d_act_t){ stim, rate, v->brain_map });
    }
    for (int i = 0; i < k; i++)
        if (items[i].kind == UI_HD_TEXT)
            hd_text(im, (float)(ox + items[i].x * n), (float)(oy + items[i].y * n), items[i].s, hd_color(items[i].col), (float)(UI_KFONT_H * n), 1.0f);

    float gy = y + 13.0f + ph + 3.0f, loom = stim[BR_LOOM_L] > stim[BR_LOOM_R] ? stim[BR_LOOM_L] : stim[BR_LOOM_R];
    int jump = v->takeoff > 0.0f && rate[BR_ESCAPE] >= v->takeoff;
    float lw = text(im, x + 5.0f, gy, "자극", DIM, 0.75f, 1.0f) + 5.0f;
    bar(im, x + 5.0f + lw, gy + 3.0f, w - 10.0f - lw, 4.0f, loom, 0.0f, SKY);
    text(im, x + 5.0f, gy + 11.0f, "도약", DIM, 0.75f, 1.0f);
    bar(im, x + 5.0f + lw, gy + 14.0f, w - 10.0f - lw, 4.0f, rate[BR_ESCAPE], v->takeoff, jump ? hd_rgb(245, 190, 60) : SKY);
    /* 물체: 보이는 사람과 먹이(물체를 보는 시각 뉴런). 걷기: 뇌가 몸으로 내려보내는 걷기 명령 뉴런의 반응 */
    float obj = maxf(stim[BR_OBJECT_L], stim[BR_OBJECT_R]), walk = maxf(rate[BR_WALK_L], rate[BR_WALK_R]);
    text(im, x + 5.0f, gy + 22.0f, "물체", DIM, 0.75f, 1.0f);
    bar(im, x + 5.0f + lw, gy + 25.0f, w - 10.0f - lw, 4.0f, obj, 0.0f, hd_rgb(196, 160, 240));
    text(im, x + 5.0f, gy + 33.0f, "걷기", DIM, 0.75f, 1.0f);
    bar(im, x + 5.0f + lw, gy + 36.0f, w - 10.0f - lw, 4.0f, walk, 0.0f, hd_rgb(196, 160, 240));
    text(im, x + 5.0f, gy + 44.0f, "단맛", DIM, 0.75f, 1.0f);
    bar(im, x + 5.0f + lw, gy + 47.0f, w - 10.0f - lw, 4.0f, stim[BR_SUGAR], 0.0f, hd_rgb(250, 200, 60));
    text(im, x + 5.0f, gy + 55.0f, "먹기", DIM, 0.75f, 1.0f);
    bar(im, x + 5.0f + lw, gy + 58.0f, w - 10.0f - lw, 4.0f, rate[BR_FEED], 0.5f, b->fly.feeding ? hd_rgb(85, 200, 120) : SKY);
    const char *doing = b->fly.hp <= 0 ? "쓰러짐" : (b->fly.stun ? "멈춤" : ((b->fly.pose & BOSS_POSE_PERCH) ? "벽에 붙음" : b->fly.air ? ((b->fly.pose & BOSS_POSE_LANDING) ? "내려앉음" : "날아감") : (b->fly.windup ? "돌진 준비" : b->fly.charging ? "돌진" :
                        (b->fly.feeding ? "먹는 중" : (b->fly.lured ? "먹이로 감" : (loom > 0.1f ? "경계" : (walk > 0.15f ? "다가옴" : "가만히")))))));
    text(im, x + 5.0f, gy + 67.0f, "상태", DIM, 0.75f, 1.0f);
    text(im, x + 5.0f + lw, gy + 67.0f, doing, b->fly.feeding ? hd_rgb(85, 200, 120) : INK, 0.75f, 1.0f);
    return x + w;
}

/* 작은 지도: 오른쪽 위. my_ang은 내가 보는 방향이다(me가 0 이상일 때). 왼쪽 끝(U)을 돌려준다 */
static float draw_minimap(image_t *im, const boss_snap_t *b, const boss_view_t *v, int me, float my_ang)
{
    const float cell = 76.8f / BOSS_MAP, size = BOSS_MAP * cell, x = HW - size - 14.0f, y = 30.0f;
    plate(im, x - 4.0f, y - 4.0f, size + 8.0f, size + 8.0f, 0.72f);
    for (int cy = 0; cy < BOSS_MAP; cy++)
        for (int cx = 0; cx < BOSS_MAP; cx++) {
            if (!wall[cy][cx]) continue;
            int edge = cx == 0 || cy == 0 || cx == BOSS_MAP - 1 || cy == BOSS_MAP - 1;
            hd_rect(im, (x + (float)cx * cell) * U, (y + (float)cy * cell) * U, cell * U + 0.5f, cell * U + 0.5f,
                    edge ? hd_rgb(74, 80, 98) : hd_rgb(196, 146, 100), 1.0f);
        }
    float fx = (x + (float)b->fly.x * cell / BOSS_FIX) * U, fy = (y + (float)b->fly.y * cell / BOSS_FIX) * U;
    rgb_t fc = b->fly.stun ? hd_rgb(240, 140, 40) : (b->fly.air ? hd_rgb(250, 220, 70) : hd_rgb(232, 60, 54));
    boss_charge_fx_t lane;
    if (boss_view_charge(b, v->cfg, &lane))                     /* 돌진이 달려갈 길 */
        hd_line(im, fx, fy, (x + lane.x1 * cell) * U, (y + lane.y1 * cell) * U, 1.8f * U, hd_rgb(255, 150, 60), 0.85f);
    if (b->fly.windup || b->fly.charging) hd_ring(im, fx, fy, (4.0f + (float)(b->tick % 8) * 0.75f) * U, 0.9f * U, fc, 0.7f);
    hd_ellipse(im, fx, fy, 2.6f * U, 2.6f * U, fc, 1.0f);
    for (int i = 0; i < b->n_players && i < BOSS_PLAYERS; i++) {
        if (!b->p[i].alive) continue;
        float pxx = (x + (float)b->p[i].x * cell / BOSS_FIX) * U, pyy = (y + (float)b->p[i].y * cell / BOSS_FIX) * U;
        float a = i == me ? my_ang : (float)b->p[i].ang * TWO_PI / 65536.0f;
        rgb_t c = i == me ? hd_rgb(255, 255, 255) : seat_rgb(v, i);
        if (i == me)                                              /* 내가 보는 범위 */
            for (int s = -1; s <= 1; s += 2)
                hd_line(im, pxx, pyy, pxx + cosf(a + (float)s * 0.58f) * 12.0f * U, pyy + sinf(a + (float)s * 0.58f) * 12.0f * U,
                        0.7f * U, c, 0.35f);
        hd_line(im, pxx, pyy, pxx + cosf(a) * 4.2f * U, pyy + sinf(a) * 4.2f * U, 1.4f * U, c, 1.0f);
        hd_ellipse(im, pxx, pyy, 2.1f * U, 2.1f * U, c, 1.0f);
    }
    return x - 4.0f;
}

/* 하트 하나. (cx, cy)는 가운데, s는 반 너비(픽셀). 식 (x^2 + y^2 - 1)^3 < x^2 y^3 의 안쪽을 아홉 군데 떠서 칠한다 */
static void heart(image_t *im, float cx, float cy, float s, rgb_t c)
{
    for (int py = (int)(cy - s * 1.3f); py <= (int)(cy + s * 1.3f); py++)
        for (int px = (int)(cx - s * 1.3f); px <= (int)(cx + s * 1.3f); px++) {
            int in = 0;
            for (int k = 0; k < 9; k++) {
                float x = ((float)px + 0.17f + 0.33f * (float)(k % 3) - cx) / s * 1.2f;
                float y = -((float)py + 0.17f + 0.33f * (float)(k / 3) - cy) / s * 1.2f + 0.15f;
                float q = x * x + y * y - 1.0f;
                in += q * q * q - x * x * y * y * y < 0.0f;
            }
            hd_blend(im, px, py, c, (float)in / 9.0f);
        }
}

/* 맨 위 가운데: 초파리의 체력. 오른쪽 위 구석: 남은 시간 */
static void draw_boss_bar(image_t *im, const boss_snap_t *b)
{
    char line[32];
    const float w = 360.0f, x = (HW - w) * 0.5f, y = 14.0f;
    plate(im, x - 62.0f, y - 6.0f, w + 124.0f, 19.0f, 0.6f);
    text(im, x - 54.0f, y - 3.0f, "초파리", INK, 0.9f, 1.0f);
    hd_rrect(im, x * U, y * U, w * U, 7.0f * U, 3.5f * U, hd_rgb(44, 48, 64), 1.0f);
    /* 막타 찬스(boss_last_hp): 막대가 8틱에 한 번 금빛과 흰빛 사이를 숨쉬듯 오간다(밝기가 뒤집히는 번쩍임은 없다) */
    int last = boss_last_hp(b->fly.hp, b->fly.hp_max);
    float breathe = 0.5f - 0.5f * cosf((float)b->tick * (TWO_PI / 8.0f));
    rgb_t top = last ? hd_mix(hd_rgb(255, 196, 48), hd_rgb(255, 255, 246), breathe) : hd_rgb(244, 92, 76);
    rgb_t bot = last ? hd_mix(hd_rgb(214, 132, 16), hd_rgb(255, 226, 150), breathe) : hd_rgb(176, 34, 36);
    if (b->fly.hp > 0 && b->fly.hp_max > 0)
        hd_vgrad(im, x * U, y * U, maxf(w * (float)b->fly.hp / (float)b->fly.hp_max, 7.0f) * U, 7.0f * U, 3.5f * U, top, bot, 1.0f);
    if (last) hd_rrect_stroke(im, (x - 1.5f) * U, (y - 1.5f) * U, (w + 3.0f) * U, 10.0f * U, 5.0f * U, 1.2f * U, hd_mix(hd_rgb(200, 140, 30), hd_rgb(255, 240, 190), breathe), 0.9f);
    snprintf(line, sizeof line, "%d/%d", b->fly.hp, b->fly.hp_max);
    text(im, x + w + 8.0f, y - 1.5f, line, last ? hd_rgb(255, 214, 90) : INK, 0.85f, 1.0f);
    int sec = b->ticks_left / 20;
    snprintf(line, sizeof line, "%d:%02d", sec / 60, sec % 60);
    float tw = (float)ui_text_w(line) * 1.1f;
    plate(im, HW - tw - 24.0f, 8.0f, tw + 14.0f, 17.0f, 0.6f);
    text(im, HW - tw - 17.0f, 11.0f, line, sec < 30 ? hd_rgb(245, 190, 60) : INK, 1.1f, 1.0f);
}

/* 왼쪽 아래: 내 체력과 막기. 오른쪽 아래: 고른 무기와 남은 수, 그 아래에 무기 셋과 고르는 숫자 키 */
static void draw_status(image_t *im, const boss_snap_t *b, const boss_view_t *v, int eye)
{
    static const char *item_name[BOSS_ITEMS] = { "파리채", "스프레이", "끈끈이", "먹이" };
    char line[64];
    const float y = HH - 46.0f;
    if (eye < 0 || !b->p[eye].alive) {              /* 모두 쓰러졌다(쓰러진 눈으로 마지막 순간을 본다) */
        plate(im, 12.0f, y + 14.0f, 120.0f, 20.0f, 0.65f);
        text(im, 20.0f, y + 18.0f, "모두 쓰러졌어요", DIM, 1.0f, 1.0f);
        return;
    }
    if (eye != v->me) {
        snprintf(line, sizeof line, "관전 %.10s   TAB 다른 사람", v->name[eye] ? v->name[eye] : "");
        plate(im, 12.0f, y + 14.0f, (float)ui_text_w(line) + 16.0f, 20.0f, 0.65f);
        text(im, 20.0f, y + 18.0f, line, seat_rgb(v, eye), 1.0f, 1.0f);
        return;
    }
    /* 체력(하트)과 막기. 막기는 쉬는 동안 막대가 차오르고, 다 차면 다시 쓸 수 있다 */
    int hp = b->p[eye].hp < 5 ? b->p[eye].hp : 5, cool = b->p[eye].guard_cool;
    plate(im, 12.0f, y, 132.0f, 34.0f, 0.65f);
    for (int k = 0; k < 3 || k < hp; k++)
        heart(im, (26.0f + (float)k * 17.0f) * U, (y + 11.0f) * U, 6.6f * U, k < hp ? hd_rgb(236, 72, 80) : hd_rgb(56, 58, 74));
    float lw = text(im, 20.0f, y + 21.0f, "R", KEY, 0.75f, 1.0f) + 3.0f;
    lw += text(im, 20.0f + lw, y + 21.0f, "막기", cool ? DIM : INK, 0.75f, 1.0f) + 6.0f;
    bar(im, 20.0f + lw, y + 24.5f, 112.0f - lw, 3.6f, 1.0f - (float)cool / 50.0f, 0.0f, cool ? hd_rgb(110, 115, 130) : SKY);
    if (b->p[eye].sneak) {
        plate(im, 150.0f, y + 16.0f, 62.0f, 18.0f, 0.65f);
        text(im, 157.0f, y + 20.0f, "살금살금", SKY, 0.8f, 1.0f);
    }

    /* 무기 */
    int item = b->p[eye].item;
    const float rw = 240.0f, rx = HW - rw - 12.0f;
    plate(im, rx, y, rw, 34.0f, 0.65f);
    text(im, rx + 9.0f, y + 4.0f, item_name[item], KEY, 1.05f, 1.0f);
    if (item != BOSS_SWATTER) {
        snprintf(line, sizeof line, "%d", item == BOSS_SPRAY ? b->p[eye].ammo : (item == BOSS_TRAP ? b->p[eye].traps : b->p[eye].baits));
        float nw = (float)ui_text_w(line) * 1.5f;
        text(im, rx + rw - nw - 10.0f, y + 2.5f, line, INK, 1.5f, 1.0f);
    }
    float sx = rx + 9.0f;
    for (int k = 0; k < BOSS_ITEMS; k++) {
        const char key[2] = { (char)('1' + k), '\0' };               /* 무기 k를 고르는 키는 SK_1 + k다 */
        sx += text(im, sx, y + 21.0f, key, k == item ? KEY : DIM, 0.75f, 1.0f) + 2.0f;
        sx += text(im, sx, y + 21.0f, item_name[k], k == item ? INK : hd_rgb(110, 115, 130), 0.75f, 1.0f) + 8.0f;
    }
}

/* 아래 가운데에 작게 한 줄: 키 안내. 조작이 바뀌면 boss_view.c의 draw_guide, draw_legend와 docs/guide.md를 같이 고친다 */
static void draw_hint(image_t *im, int pause_can)
{
    static const char *const part[][2] = { { "WASD", "이동" }, { "마우스", "시선" }, { "클릭", "쓰기" }, { "SPACE", "점프" },
                                           { "R", "막기" }, { "SHIFT", "살금살금" }, { "H", "안내" }, { "ESC", "일시 정지" } };
    const int n = (int)(sizeof part / sizeof part[0]) - (pause_can ? 0 : 1);     /* ESC 일시 정지는 혼자일 때만 */
    float w = 0.0f, k = 0.7f;
    for (int i = 0; i < n; i++) w += (float)(ui_text_w(part[i][0]) + ui_text_w(part[i][1])) * k + 3.0f + (i + 1 < n ? 10.0f : 0.0f);
    float x = (HW - w) * 0.5f, y = HH - 12.0f;
    for (int i = 0; i < n; i++) {
        x += text(im, x, y, part[i][0], KEY, k, 0.8f) + 3.0f;
        x += text(im, x, y, part[i][1], INK, k, 0.7f) + 10.0f;
    }
}


/* ---- 끝 연출과 등장 컷의 공용 수 ----
 * 폭죽: FW_BURSTS발이 FW_GAP초 간격으로 터진다. 한 발은 FW_PARTS개의 불티가 둥글게 퍼지며 떨어지고 FW_LIFE초에 꺼진다.
 * 자리와 색은 발 번호로 정한다(그릴 때마다 같다).
 * 졌을 때: 화면이 BOSS_LOSE_WAIT ms 동안 검붉게 가라앉은 뒤, "졌어요..."가 윤곽선 큰 글자(이긴 쪽의 "격파!"와 같은 글꼴, 조금 작게)로
 * 조금 위에서 나타나 조용히 내려앉는다(boss_view_lose_rise). 번쩍임과 흔들림은 없고 BOSS_LOSE_SETTLE ms 뒤에는 움직이는 것이
 * 없다(Sixel로 다시 보낼 것이 없게) */
#define FW_BURSTS 9
#define FW_GAP    0.32f
#define FW_PARTS  28
#define FW_LIFE   1.1f
#define LOSE_WORD "졌어요..."
#define LOSE_Y    64                 /* 다 내려앉은 글자의 위 끝(격자 줄, PX_GH 160 가운데). 결과 상자 위에 들어간다 */
#define LOSE_DROP 16                 /* 나타날 때 제자리보다 이만큼 위에 있다(격자 줄) */

static float fx_hash(int a, int b)
{
    uint32_t h = (uint32_t)a * 374761393u + (uint32_t)b * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 0xffffu) / 65535.0f;
}

/* 폭죽(이겼을 때). t는 승패가 난 뒤 지난 초 */
static void draw_fireworks(image_t *im, float t)
{
    static const rgb_t pal[5] = { { 255, 215, 80 }, { 255, 120, 160 }, { 120, 220, 255 }, { 150, 255, 150 }, { 255, 255, 255 } };
    for (int k = 0; k < FW_BURSTS; k++) {
        float tau = t - (float)k * FW_GAP;
        if (tau < 0.0f || tau > FW_LIFE) continue;
        float cx = HW * (0.12f + 0.76f * fx_hash(k, 1)), cy = HH * (0.10f + 0.36f * fx_hash(k, 2)), sp = 150.0f + 90.0f * fx_hash(k, 3);
        rgb_t c = pal[(int)(fx_hash(k, 4) * 4.99f)];
        float fade = 1.0f - tau / FW_LIFE;
        if (tau < 0.12f) hd_ellipse(im, cx * U, cy * U, (26.0f - tau * 120.0f) * U, (26.0f - tau * 120.0f) * U, hd_rgb(255, 250, 220), 0.8f);
        for (int i = 0; i < FW_PARTS; i++) {
            float a = TWO_PI * (float)i / FW_PARTS + fx_hash(k, i + 10) * 0.2f, v = sp * (0.75f + 0.25f * fx_hash(k, i + 50));
            float d = v * tau * (1.0f - 0.35f * tau), x = cx + cosf(a) * d, y = cy + sinf(a) * d + 70.0f * tau * tau;
            float d0 = v * maxf(tau - 0.08f, 0.0f) * (1.0f - 0.35f * maxf(tau - 0.08f, 0.0f));
            float x0 = cx + cosf(a) * d0, y0 = cy + sinf(a) * d0 + 70.0f * (tau - 0.08f) * (tau - 0.08f);
            hd_line(im, x0 * U, y0 * U, x * U, y * U, 2.2f * U * fade + 0.5f, c, 0.9f * fade);
            hd_ellipse(im, x * U, y * U, 2.6f * U * fade + 0.6f, 2.6f * U * fade + 0.6f, hd_rgb(255, 255, 235), fade);
        }
    }
}

/* 졌을 때: 화면을 검붉게 가라앉히고(결정타 정지에서 지면 쓰는 배경색의 결), "졌어요..."를 회청색 윤곽선 큰 글자로
 * 내려앉힌다. ms는 결과가 뜬 뒤 지난 시간 */
static void draw_lose(image_t *im, int ms)
{
    float dark = ms < BOSS_LOSE_WAIT ? (float)ms / (float)BOSS_LOSE_WAIT : 1.0f;
    hd_rect(im, 0.0f, 0.0f, (float)im->w, (float)im->h, hd_rgb(30, 8, 14), 0.55f * dark);
    int rise = boss_view_lose_rise(ms);
    if (rise < 0) return;
    px_t P = px_begin(im);
    fxb_word(&P, PX_GW / 2, LOSE_Y - LOSE_DROP * rise / 1000, LOSE_WORD, 3, -1, hd_rgb(196, 206, 226), hd_rgb(124, 138, 168));
}

/* 보스전이 끝났으면 결과를 알린다: 이기면 폭죽과 금빛 띠, 지면 가라앉은 화면과 "졌어요...". end_ms는 승패가 난 뒤 지난 시간.
 * 결정타(boss_view_finisher)면 처음 BOSS_FINISH_MS는 장면을 멈춰 두고(배경만 단색으로 바뀐다) 그 뒤에 띄운다.
 * 초파리를 쓰러뜨린 결정타는 그 앞에 격파 연출(ui/fx_big.h의 5)이 FXB_KO_MS 동안 먼저 터지고, 큰 "격파!"와 쏟아지는 금빛은
 * 결과 띠가 뜬 뒤에도 남는다 */
static void draw_outcome(image_t *im, const boss_snap_t *b, const boss_view_t *v, int end_ms)
{
    if (b->outcome == BOSS_GOING) return;
    if (boss_view_finisher(b) != BOSS_FINISH_NONE) end_ms -= BOSS_FINISH_MS;
    if (end_ms < 0) return;
    if (b->outcome == BOSS_PLAYERS_WIN && boss_view_finisher(b) == BOSS_FINISH_BLOW) {
        fxb_ko_draw(im, end_ms, fly_sx, fly_sy);
        if (fxb_ko_flash(end_ms)) return;            /* 한 틱 하얀 화면 */
        end_ms -= FXB_KO_MS;
        if (end_ms < 0) return;
    }
    float t = (float)end_ms / 1000.0f;
    int win = b->outcome == BOSS_PLAYERS_WIN, alive = 0;
    if (win) draw_fireworks(im, t);
    else draw_lose(im, end_ms);
    for (int i = 0; i < b->n_players && i < BOSS_PLAYERS; i++) alive += b->p[i].alive;
    const char *head = win ? "초파리를 잡았어요!" : (alive ? "시간이 다 됐어요" : "모두 쓰러졌어요");
    const char *sub  = win ? "살아남은 사람은 점수를 더 받아요" : "초파리가 이겼어요";
    rgb_t col = win ? hd_rgb(85, 200, 120) : hd_rgb(230, 80, 80);
    /* 이겼으면 막타의 주인(boss_view_killer)을 셋째 줄에: "막타 +30 · 이름"(점수는 서버가 더했다) */
    char last[96] = "";
    int killer = win ? boss_view_killer(b) : -1;
    if (killer >= 0) {
        const char *nm = v->name[killer] ? v->name[killer] : "";
        snprintf(last, sizeof last, "막타 +%d%s%s", BOSS_LAST_BONUS, nm[0] ? " · " : "", nm);
    }
    float hw = (float)ui_text_w(head) * 2.2f, sw = (float)ui_text_w(sub), lw = (float)ui_text_w(last) * 1.2f;
    float bw = maxf(maxf(hw, sw), lw) + 48.0f, bh = last[0] ? 90.0f : 66.0f, bx = (HW - bw) * 0.5f, by = win ? HH * 0.5f + 18.0f : HH * 0.74f;
    if (win) {                                       /* 금빛 띠가 화면을 가로질러 펼쳐진다 */
        float wide = HW * (t < 0.35f ? t / 0.35f : 1.0f);
        hd_rect(im, (HW - wide) * 0.5f * U, (by - 12.0f) * U, wide * U, (bh + 24.0f) * U, hd_rgb(250, 200, 60), 0.85f);
    }
    hd_rrect(im, (bx - 1.5f) * U, (by - 1.5f) * U, (bw + 3.0f) * U, (bh + 3.0f) * U, 9.0f * U, col, 1.0f);
    hd_rrect(im, bx * U, by * U, bw * U, bh * U, 8.0f * U, hd_rgb(8, 9, 16), 1.0f);
    text(im, (HW - hw) * 0.5f, by + 10.0f, head, col, 2.2f, 1.0f);
    text(im, (HW - sw) * 0.5f, by + 44.0f, sub, INK, 1.0f, 1.0f);
    if (last[0]) text(im, (HW - lw) * 0.5f, by + 64.0f, last, hd_rgb(255, 210, 70), 1.2f, 1.0f);
}

/* ---- 손맛 연출(boss_view.h의 boss_juice_t) ----
 * 글은 판 없이 윤곽선과 그림자를 두른 매끈한 글자(ui/arcade.h의 tx)로 쓴다. 처음 한 틱은 하얗고 조금 크게 찍히고, 끝의 몇 틱은
 * 어두워지며 사라진다(번쩍이지 않는다). 자리와 크기는 그림 픽셀이다 */
static const rgb_t J_LINE = { 24, 12, 18 };

static float juice_text(image_t *im, float cx, float y, float size, const char *s, rgb_t fill)
{
    px_t p = { im, 1, 0, 0 };                        /* 격자 한 칸 = 그림 픽셀 하나 */
    tx_ink_t k = { fill, J_LINE, 1, 1, 1 };
    return tx_c(&p, cx, y, size, s, &k);
}

/* 피해 숫자: 머리 위에서 처음엔 빨리, 끝엔 천천히 떠오른다. 이어진 맞힘(연타 2부터)은 금빛. 둘이 겹치지 않게 번갈아 좌우로 비킨다 */
static void draw_pops(image_t *im, const boss_snap_t *b, const boss_juice_t *j)
{
    if (!fly_seen || fly_top < 0.0f) return;
    for (int n = j->n_pop - 1; n >= 0 && n >= j->n_pop - BOSS_POPS; n--) {
        const boss_pop_t *p = &j->pop[n % BOSS_POPS];
        int age = (int)b->tick - p->tick;
        if (age < 0 || age >= BOSS_POP_TICKS || p->dmg <= 0) continue;
        char buf[16];
        snprintf(buf, sizeof buf, "-%d", p->dmg);
        float a = (float)age / (float)BOSS_POP_TICKS, rise = (1.0f - (1.0f - a) * (1.0f - a)) * 70.0f * U;
        float side = (float)((n & 1) ? 1 : -1) * minf(0.22f * fly_px, 40.0f * U);
        float size = 26.0f * U * (age == 0 ? 1.35f : (age == 1 ? 1.12f : 1.0f));
        rgb_t c = age == 0 ? hd_rgb(255, 255, 255) : (p->chain >= 2 ? hd_rgb(255, 214, 72) : hd_rgb(255, 246, 232));
        if (age >= BOSS_POP_TICKS - 3) c = hd_mix(c, J_LINE, 0.25f * (float)(age - (BOSS_POP_TICKS - 4)));
        juice_text(im, fly_sx + side, fly_top - 12.0f * U - rise - size * 0.5f, size, buf, c);
    }
}

/* 팀 연타: 2번째 맞힘부터 "연타 x2". 초파리가 보이면 머리 오른쪽, 아니면 위 체력 막대 밑. 수가 늘 때 한 틱 크게 찍히고, 수가 클수록
 * 크고 색이 노랑, 주황, 분홍으로 바뀐다. 이어질 시간이 다해 가면(마지막 8틱) 어두워진다 */
static void draw_chain(image_t *im, const boss_snap_t *b, const boss_juice_t *j)
{
    int c = boss_juice_chain(j, b->tick);
    if (c < 2) return;
    int age = (int)b->tick - j->chain_tick, left = BOSS_CHAIN_GAP - age;
    char buf[24];
    snprintf(buf, sizeof buf, "연타 x%d", c);
    float size = (22.0f + 2.5f * (float)(c < 8 ? c : 8)) * U * (age == 0 ? 1.3f : (age == 1 ? 1.12f : 1.0f));
    rgb_t col = c >= 6 ? hd_rgb(255, 110, 170) : (c >= 4 ? hd_rgb(255, 150, 60) : hd_rgb(255, 220, 70));
    if (age == 0) col = hd_rgb(255, 255, 255);
    else if (left < 8) col = hd_mix(col, hd_rgb(120, 110, 120), (float)(8 - left) / 10.0f);
    float w = tx_w(size, buf), x, y;
    if (fly_seen && fly_top >= 0.0f) {
        x = fly_sx + minf(0.45f * fly_px, 120.0f * U) + w * 0.5f + 8.0f * U;
        y = fly_top - 10.0f * U - size * 0.5f;
        x = minf(x, (float)VW - w * 0.5f - 10.0f * U);
    } else {
        x = HW * 0.5f * U;
        y = 62.0f * U;
    }
    juice_text(im, x, y, size, buf, col);
}

/* 땀방울: 위가 뾰족하고 아래가 둥근 물방울(가운데 (x, y), 높이 h). 짙은 테를 먼저 깔고 하늘색, 작은 하얀 빛 */
static void sweat(image_t *im, float x, float y, float h)
{
    float o = maxf(h * 0.09f, 1.0f);
    hd_capsule(im, x, y - h * 0.5f, x, y + h * 0.18f, o * 0.6f, h * 0.30f + o, J_LINE, 1.0f);
    hd_capsule(im, x, y - h * 0.5f + o, x, y + h * 0.18f, h * 0.02f, h * 0.30f, hd_rgb(130, 205, 255), 1.0f);
    hd_ellipse(im, x - h * 0.09f, y + h * 0.10f, h * 0.06f, h * 0.09f, hd_rgb(240, 250, 255), 0.9f);
}

/* 초파리 망설임 게이지(boss_view.h의 boss_flee_level): 머리 위(돌진 예고의 "!"가 있으면 그 위)에 짧은 막대. 막대는 뇌의
 * 달아남 반응을 기준의 1/BOSS_FLEE_MARK배까지 담고, 기준 자리에 하얀 세로줄이 있다. 기준에 가까우면 막대가 주황으로
 * 바뀌며 한 틱마다 1픽셀씩 좌우로 떨리고 오른쪽에 땀방울이 맺혀 8틱마다 흘러내린다. 넘어서면 빨강, 그 틱부터 "도망!" */
static void draw_flee(image_t *im, const boss_snap_t *b, const boss_view_t *v, const boss_juice_t *j)
{
    if (!fly_seen || fly_top < 0.0f || !v->brain_rate || v->takeoff <= 0.0f || b->fly.hp <= 0) return;
    float esc = v->brain_rate[BR_ESCAPE], th = v->takeoff;
    int lvl = boss_flee_level(esc, th), stamp = (int)b->tick - j->flee_tick;
    int windup = b->fly.windup && !b->fly.stun;
    float top = fly_top - 10.0f * U;
    if (windup) top -= minf(maxf(0.62f * fly_px, 26.0f * U), 74.0f * U);     /* 돌진 예고의 "!" 위로 */
    if (windup || lvl != BOSS_FLEE_CALM) {
        float w = 76.0f * U, h = 7.0f * U, x = fly_sx - w * 0.5f, y = top - h;
        if (lvl >= BOSS_FLEE_EDGE) x += ((b->tick & 1) ? 1.0f : -1.0f) * maxf(1.0f, U);
        float fill = clamp01(esc / th * BOSS_FLEE_MARK);
        rgb_t c = lvl == BOSS_FLEE_OVER ? hd_rgb(240, 64, 56) : (lvl == BOSS_FLEE_EDGE ? hd_rgb(255, 150, 50) : SKY);
        hd_rrect(im, x - 1.5f * U, y - 1.5f * U, w + 3.0f * U, h + 3.0f * U, (h + 3.0f * U) * 0.5f, J_LINE, 0.9f);
        hd_rrect(im, x, y, w, h, h * 0.5f, hd_rgb(48, 52, 70), 1.0f);
        if (fill > 0.01f) hd_rrect(im, x, y, maxf(w * fill, h), h, h * 0.5f, c, 1.0f);
        float mx = x + w * BOSS_FLEE_MARK;
        hd_rect(im, mx - 1.2f * U, y - 3.5f * U, 2.4f * U, h + 7.0f * U, J_LINE, 1.0f);
        hd_rect(im, mx - 0.6f * U, y - 3.0f * U, 1.2f * U, h + 6.0f * U, hd_rgb(255, 255, 255), 1.0f);
        juice_text(im, x - 22.0f * U, y + h * 0.5f - 7.0f * U, 14.0f * U, "도약", hd_rgb(225, 232, 245));
        if (lvl >= BOSS_FLEE_EDGE) {
            float drip = (float)(b->tick % 8) / 8.0f;
            sweat(im, x + w + 13.0f * U, y - 5.0f * U + drip * 9.0f * U, 17.0f * U);
        }
    }
    if (stamp >= 0 && stamp < BOSS_FLEE_TICKS) {
        float size = 34.0f * U * (stamp == 0 ? 1.3f : (stamp == 1 ? 1.12f : 1.0f));
        rgb_t c = stamp == 0 ? hd_rgb(255, 255, 255) : hd_rgb(255, 110, 70);
        if (stamp >= BOSS_FLEE_TICKS - 3) c = hd_mix(c, J_LINE, 0.25f * (float)(stamp - (BOSS_FLEE_TICKS - 4)));
        juice_text(im, fly_sx, top - 14.0f * U - size - (float)stamp * 1.5f * U, size, "도망!", c);
    }
}

/* 꼭짓점 다섯의 별(가운데 (cx, cy), 바깥 반지름 r, 위로 한 꼭짓점). 가장자리는 반 픽셀 부드럽게 */
static void star(image_t *im, float cx, float cy, float r, float spin, rgb_t c, float a)
{
    const float seg = TWO_PI / 5.0f;
    for (int y = (int)(cy - r - 1.0f); y <= (int)(cy + r + 1.0f); y++)
        for (int x = (int)(cx - r - 1.0f); x <= (int)(cx + r + 1.0f); x++) {
            float dx = (float)x + 0.5f - cx, dy = (float)y + 0.5f - cy, d = sqrtf(dx * dx + dy * dy);
            float t = atan2f(dx, -dy) - spin;                 /* 위에서 시계 방향 */
            t -= floorf(t / seg) * seg;
            float u = fabsf(t / seg * 2.0f - 1.0f);           /* 꼭짓점에서 1, 두 꼭짓점 사이에서 0 */
            float edge = r * (0.45f + 0.55f * u * u);
            hd_blend(im, x, y, c, a * clamp01(0.5f + edge - d));
        }
}

/* 막혀서 멈춘 동안 머리 둘레를 도는 별 셋: 머리 위의 납작한 고리를 따라 돈다. 뒤쪽을 지나는 별은 작고 옅다 */
static void draw_dazed(image_t *im, const boss_snap_t *b)
{
    if (!fly_seen || fly_top < 0.0f) return;
    float rx = minf(maxf(0.34f * fly_px, 26.0f * U), 110.0f * U), ry = rx * 0.28f, cy = fly_top + 0.06f * fly_px;
    float sz = minf(maxf(0.07f * fly_px, 7.0f * U), 18.0f * U);
    for (int k = 0; k < 3; k++) {
        float a = (float)b->tick * 0.45f + (float)k * (TWO_PI / 3.0f), front = 0.5f + 0.5f * sinf(a);
        float x = fly_sx + cosf(a) * rx, y = cy + sinf(a) * ry, r = sz * (0.7f + 0.3f * front);
        star(im, x, y, r + maxf(1.2f, 0.16f * r), (float)b->tick * 0.3f, J_LINE, 0.55f + 0.45f * front);
        star(im, x, y, r, (float)b->tick * 0.3f, hd_rgb(255, 226, 80), 0.55f + 0.45f * front);
    }
}

/* 화면 가운데의 큰 알림 한 줄(분노 전환, 막기 성공, 막타 찬스). y는 글의 위 끝(U), age는 뜬 뒤 지난 틱, life는 길이(틱).
 * 처음 한 틱은 흰 글자로 1.3배, 다음 틱 1.12배, 그 뒤로는 8틱에 한 번 숨쉬듯 4%만큼 커졌다 작아지고(번쩍이지 않는다),
 * 끝 네 틱은 어두워진다 */
static void juice_stamp(image_t *im, float y, const char *s, rgb_t col, int age, int life, float size)
{
    if (age < 0 || age >= life) return;
    float k = age == 0 ? 1.3f : (age == 1 ? 1.12f : 1.0f + 0.04f * sinf((float)(age - 2) * (TWO_PI / 8.0f)));
    rgb_t c = age == 0 ? hd_rgb(255, 255, 255) : col;
    if (age >= life - 4) c = hd_mix(c, J_LINE, 0.2f * (float)(age - (life - 5)));
    float sz = size * U * k;
    juice_text(im, HW * 0.5f * U, y * U + size * U * 0.5f - sz * 0.5f, sz, s, c);
}

static void draw_juice(image_t *im, const boss_snap_t *b, const boss_view_t *v, int eye)
{
    const boss_juice_t *j = v->juice;
    if (!j || !j->have || eye < 0) return;
    /* 싸우는 동안과 결정타 정지 동안만(정지 동안은 멈춘 그대로 남는다). 결과가 뜬 뒤에는 그리지 않는다 */
    if (b->outcome != BOSS_GOING && (boss_view_finisher(b) == BOSS_FINISH_NONE || v->end_ms >= BOSS_FINISH_MS)) return;
    if (b->outcome == BOSS_GOING) draw_flee(im, b, v, j);
    draw_pops(im, b, j);
    draw_chain(im, b, j);
    if (b->outcome == BOSS_GOING) {
        if (boss_juice_dazed(j, b)) draw_dazed(im, b);
        juice_stamp(im, 62.0f, "초파리가 화났다!", hd_rgb(240, 64, 52), (int)b->tick - j->rage_tick, BOSS_RAGE_TICKS, 38.0f);
        juice_stamp(im, 146.0f, "지금 때려!", hd_rgb(110, 230, 140), (int)b->tick - j->block_tick, BOSS_BLOCK_TICKS, 36.0f);
        juice_stamp(im, 104.0f, "막타 찬스!", hd_rgb(255, 204, 60), (int)b->tick - j->last_tick, BOSS_LAST_TICKS, 38.0f);
    }
}

static void draw_hud(image_t *im, const boss_snap_t *b, const boss_view_t *v, int eye, float eye_ang)
{
    float mid_x = (float)im->w * 0.5f;
    if (eye >= 0 && eye == v->me && b->p[eye].alive) {
        /* 가운데 표시. 방금 맞혔으면 빨갛고, 살금살금이 켜져 있으면 하늘색이다 */
        int hit = v->hit_ms >= 0 && v->hit_ms < 250;
        rgb_t c = hit ? hd_rgb(255, 80, 70) : (b->p[eye].sneak ? SKY : hd_rgb(255, 255, 255));
        draw_weapon(im, b, v, eye);
        for (int k = 0; k < 4; k++) {
            float ax = (float)((k == 0) - (k == 1)), ay = (float)((k == 2) - (k == 3));
            hd_line(im, mid_x + ax * 5.0f * U, MID + ay * 5.0f * U, mid_x + ax * 11.0f * U, MID + ay * 11.0f * U, 1.6f * U, c, 0.95f);
        }
        hd_ellipse(im, mid_x, MID, 1.2f * U, 1.2f * U, c, 0.95f);
        if (hit) hd_ring(im, mid_x, MID, (9.0f + (float)v->hit_ms * 0.07f) * U, 1.6f * U, c, 1.0f - (float)v->hit_ms / 250.0f);
        /* 막는 자세: 가운데에 방패 고리. 막아 냈으면 고리가 하얗게 퍼진다 */
        if (b->p[eye].guard > 0) {
            hd_ring(im, mid_x, MID, 56.0f * U, 5.0f * U, SKY, 0.75f);
            hd_ring(im, mid_x, MID, 62.0f * U, 1.2f * U, hd_rgb(255, 255, 255), 0.8f);
        }
        if (v->block_ms >= 0 && v->block_ms < 400)
            hd_ring(im, mid_x, MID, (56.0f + (float)v->block_ms * 0.3f) * U, 4.0f * U, hd_rgb(255, 255, 255), 1.0f - (float)v->block_ms / 400.0f);
    }
    float right = draw_minimap(im, b, v, eye, eye_ang), left = draw_brain(im, b, v);
    (void)right;
    (void)left;

    /* 알림: 내가 맞았다(가장자리가 붉어진다), 돌진이 나를 겨눈다, 날갯짓, 끈끈이에 붙었다 */
    if (v->hurt_ms >= 0 && v->hurt_ms < 300) {
        float a = 0.55f * (1.0f - (float)v->hurt_ms / 300.0f), t = 52.0f * U;
        int band = (int)t;
        for (int y = VY; y < VY + VH; y++) {
            int inner = y - VY >= band && VY + VH - 1 - y >= band;       /* 가운데 줄들은 양 끝만 칠한다 */
            for (int x = 0; x < VW; x++) {
                if (inner && x == band) x = VW - band;
                float e = minf(minf((float)x, (float)(VW - 1 - x)), minf((float)(y - VY), (float)(VY + VH - 1 - y)));
                if (e < t) px_mix(im, x, y, (col_t){ 230, 40, 40 }, a * (1.0f - e / t));
            }
        }
    }
    const char *note = NULL;
    rgb_t note_col = hd_rgb(245, 190, 60);
    if (eye >= 0 && b->fly.windup && b->fly.target == eye) { note = "돌진이 온다!  R 막기  SPACE 점프"; note_col = hd_rgb(255, 90, 80); }
    else if (v->block_ms >= 0 && v->block_ms < 700) { note = "막았다!"; note_col = hd_rgb(85, 200, 120); }
    else if (v->dodge_ms >= 0 && v->dodge_ms < 700) { note = "뛰어넘었다!"; note_col = hd_rgb(85, 200, 120); }
    else if (v->wave_ms >= 0 && v->wave_ms < 500) note = "날갯짓!";
    else if (b->fly.feeding) { note = "먹고 있다!  SHIFT 누른 채 살금살금 다가가라"; note_col = hd_rgb(85, 200, 120); }
    else if (b->fly.stun && !(v->juice && v->juice->have && (int)b->tick - v->juice->block_tick < BOSS_BLOCK_TICKS))
        note = "멈췄다! 지금이다";                   /* 막아서 멈췄으면 큰 "지금 때려!"가 대신 뜬다 */
    else if (b->fly.air) note = "달아난다!  SHIFT 살금살금";
    else if (b->fly.lured) note = "먹이를 보고 다가간다";
    if (note && eye >= 0 && b->outcome == BOSS_GOING) {
        float w = (float)ui_text_w(note) * 1.1f, x = (HW - w) * 0.5f;
        plate(im, x - 10.0f, 38.0f, w + 20.0f, 19.0f, 0.7f);
        text(im, x, 41.0f, note, note_col, 1.1f, 1.0f);
    }
    draw_juice(im, b, v, eye);
    draw_boss_bar(im, b);
    draw_status(im, b, v, eye);
    if (eye >= 0 && eye == v->me && b->outcome == BOSS_GOING) draw_hint(im, v->pause_can);
    draw_outcome(im, b, v, v->end_ms);
}

void boss_view_draw_hd(image_t *im, const boss_snap_t *b, const boss_view_t *v)
{
    int eye = -1;
    if (!im || im->w < SCREEN_W || im->w > SCREEN_W * HD_MAX_SCALE) return;
    if (!have_map) load_map();
    arena_set_look(b->arena);
    U = (float)im->w / HW;
    G = (float)im->w / 480.0f;
    VW = im->w;
    VY = 0;                                          /* 3D 화면이 그림 전체를 쓴다. 상태 표시는 그 위에 띄운다 */
    VH = im->h;
    MID = (float)VH * 0.5f;
    UNIT = (float)im->w * UNIT_PER_W;

    eye = boss_view_eye(b, v);
    int fin = v->end_ms >= 0 ? boss_view_finisher(b) : BOSS_FINISH_NONE;
    fly_sx = fly_sy = fly_top = -1.0f;               /* 이번 장에 초파리가 보이면 draw_fly가 적는다 */
    fly_seen = 0;

    float eye_ang = 0.0f;
    EZ = BOSS_VIEW_EYE_H;
    if (eye >= 0) {
        float px = (float)b->p[eye].x / BOSS_FIX, py = (float)b->p[eye].y / BOSS_FIX;
        /* 내 눈이면 마우스로 돌린 방향을 쓴다. 서버가 알려 준 방향은 한두 틱 늦다 */
        eye_ang = (float)(eye == v->me && v->look_on ? v->look_ang : b->p[eye].ang) * TWO_PI / 65536.0f;
        EZ += eye == v->me && v->z_on ? v->z : (float)b->p[eye].z / 100.0f;      /* 뛰어오른 만큼 눈이 올라간다 */
        float dx = cosf(eye_ang), dy = sinf(eye_ang);
        if (fin != BOSS_FINISH_NONE) {
            /* 결정타: 벽과 바닥과 천장을 단색 하나로 바꿔 초파리와 사람만 남긴다(벽에 가리지 않는다). 승패가 난 상태가
             * 마지막이라 장면은 그대로 멈춰 있고, 바뀌는 것은 이 배경 한 번뿐이다(결과를 띄우는 동안에도 그대로 둔다).
             * 이기면 짙은 남색, 지면 검붉은색. 밝은 빨강으로 화면 전체를 번쩍이지 않는다 */
            hd_fill(im, fin == BOSS_FINISH_BLOW ? hd_rgb(22, 24, 58) : hd_rgb(46, 12, 18));
            for (int x = 0; x < VW; x++) zbuf[x] = 1e9f;
        } else {
            draw_background(im, px, py, eye_ang, dx, dy);
            arena_screen(im, b, v, px, py, dx, dy);
        }
        draw_things(im, b, v, eye, px, py, dx, dy);
    } else {
        hd_fill(im, hd_rgb(14, 16, 28));                 /* 볼 사람이 없다 */
    }
    draw_hud(im, b, v, eye, eye_ang);
}
