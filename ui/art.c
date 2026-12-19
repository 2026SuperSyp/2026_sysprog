/* 글자로 찍는 그림: 입장 화면, 지난 랭킹, 에어팟 설정, 설정, 로비, 랭킹의 배경(픽셀 그림으로 보낼 때).
 *
 * 화면을 작은 글자 칸(가로 400, 세로 134)으로 나누고, 칸마다 "얼마나 밝은가"와 색을 정한 뒤 밝기에 맞는 글자를
 * 그 색으로 찍는다. 밝은 곳에는 획이 많은 글자(@, #)가, 어두운 곳에는 점(. :)이 찍혀서 멀리서 보면 명암이 있는
 * 그림이 되고 가까이서 보면 글자다. 터미널에서 글자만으로 그리는 그림(코드 아트)의 방식이다.
 *
 * 그리는 것: 화면마다 다른 배경 장면(입장 화면은 숲의 햇살 art_forest.c, 로비는 눈 오는 밤의 방 art_room.c, 랭킹과
 * 에어팟 설정과 설정은 언 호수 위의 오로라 art_aurora.c)을 깔고, 그 위에 진행자 시프봇이 서 있고(그림 파일의 픽셀 하나를 글자 두 칸으로
 * 옮긴다), 그 둘레를 초파리가 돈다(상자 몇 개로 된 모형의 겉을 점으로 찍는다). 칸마다 깊이를 적어 두어 초파리가
 * 시프봇의 뒤로 돌아가면 가려진다. 오른쪽에는 참가자와 안내를 작은 글자로 적는다(그 뒤의 배경은 어둡게 한다).
 * 움직임은 모두 시각 t의 식이라 상태를 들고 있지 않다. */
#include "ui/hd.h"
#include "ui/art_grid.h"
#include "ui/guide.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define COLS ART_COLS
#define ROWS ART_ROWS

art_cell_t art_grid[ROWS][COLS];
static float GW, GH;                 /* 글자 칸의 크기(픽셀) */

float art_noise(float x, float y)
{
    float fx = floorf(x), fy = floorf(y), tx = x - fx, ty = y - fy;
    int ix = (int)fx, iy = (int)fy;
    tx = tx * tx * (3.0f - 2.0f * tx);
    ty = ty * ty * (3.0f - 2.0f * ty);
    float top = art_mix(art_hash2(ix, iy), art_hash2(ix + 1, iy), tx);
    float bot = art_mix(art_hash2(ix, iy + 1), art_hash2(ix + 1, iy + 1), tx);
    return art_mix(top, bot, ty);
}

float art_cloud(float x, float y, int oct)
{
    float sum = 0.0f, amp = 0.5f, all = 0.0f;
    for (int i = 0; i < oct; i++) {
        sum += amp * art_noise(x, y);
        all += amp;
        x = x * 2.03f + 17.1f;
        y = y * 2.03f + 9.7f;
        amp *= 0.5f;
    }
    return all > 0.0f ? sum / all : 0.0f;
}

/* 화면의 점(픽셀)이 든 칸을 칠한다 */
static inline void put(int col, int row, float z, float r, float g, float b, float lum) { art_put(col, row, z, r, g, b, lum); }
static inline void put_px(float x, float y, float z, float r, float g, float b, float lum)
{
    art_put((int)floorf(x / GW), (int)floorf(y / GH), z, r, g, b, lum);
}

/* ---- 초파리 ------------------------------------------------------------------------- */
/* 상자의 겉을 점으로 찍는다. c는 가운데, h는 반 크기(초파리의 좌표: 앞 +x, 오른쪽 +y, 위 +z), roll은 x축으로 돌린
 * 각도다. 초파리는 (ox, oy)에 있고(화면 픽셀, oz는 깊이), yaw만큼 돌아 있고, 한 단위가 s픽셀이다.
 * kind 0: 몸(뒤쪽에 짙은 줄), 1: 눈, 2: 날개 */
static void fly_box(const float c[3], const float h[3], float roll, float ox, float oy, float oz, float yaw, float s, int kind)
{
    static const float col[3][3] = { { 226, 170, 88 }, { 228, 48, 54 }, { 196, 226, 246 } };
    float cy = cosf(yaw), sy = sinf(yaw), cr = cosf(roll), sr = sinf(roll), step = 0.45f * GW / s;
    for (int ax = 0; ax < 3; ax++) {
        int ua = (ax + 1) % 3, va = (ax + 2) % 3;
        for (int sg = -1; sg <= 1; sg += 2) {
            /* 면의 바깥쪽이 받는 빛(왼쪽 위 앞에서 온다). 뒤를 향한 면은 가려지므로 찍지 않아도 된다 */
            float n[3] = { 0, 0, 0 };
            n[ax] = (float)sg;
            float ny = cr * n[1] - sr * n[2], nz = sr * n[1] + cr * n[2];
            float wx = n[0] * cy - ny * sy, wd = n[0] * sy + ny * cy;      /* 화면의 오른쪽, 화면 쪽(가까운 쪽) */
            float lum = 0.42f + 0.58f * art_clamp01(-0.35f * wx + 0.62f * nz + 0.55f * wd);
            for (float u = -h[ua]; u <= h[ua]; u += step)
                for (float v = -h[va]; v <= h[va]; v += step) {
                    float p[3];
                    p[ax] = (float)sg * h[ax]; p[ua] = u; p[va] = v;
                    float k = 1.0f;
                    if (kind == 0 && ax != 0 && ((p[0] > -0.41f && p[0] < -0.28f) || (p[0] > -0.16f && p[0] < -0.03f))) k = 0.3f;
                    float py = c[1] + cr * p[1] - sr * p[2], pz = c[2] + sr * p[1] + cr * p[2], px = c[0] + p[0];
                    float X = px * cy - py * sy, D = px * sy + py * cy;
                    put_px(ox + X * s, oy - (pz + 0.22f * D) * s, oz + D * s,
                           col[kind][0] * k, col[kind][1] * k, col[kind][2] * k, kind == 2 ? 0.62f : lum * (0.5f + 0.5f * k));
                }
        }
    }
}

static void draw_fly(float ox, float oy, float oz, float yaw, float s, double t)
{
    float flap = sinf((float)t * 46.0f) > 0.0f ? 0.85f : 0.10f;
    fly_box((float[3]){ 0, 0, 0 }, (float[3]){ 0.50f, 0.40f, 0.34f }, 0.0f, ox, oy, oz, yaw, s, 0);
    for (int e = -1; e <= 1; e += 2) {
        fly_box((float[3]){ 0.47f, (float)e * 0.27f, 0.09f }, (float[3]){ 0.07f, 0.15f, 0.16f }, 0.0f, ox, oy, oz, yaw, s, 1);
        float roll = (float)e * flap, w = (float)e * 0.22f;
        fly_box((float[3]){ -0.07f, (float)e * 0.17f + cosf(roll) * w, 0.36f + sinf(roll) * w }, (float[3]){ 0.28f, 0.22f, 0.012f },
                roll, ox, oy, oz, yaw, s, 2);
    }
}

/* ---- 시프봇 ------------------------------------------------------------------------- */
/* 그림(.spr)의 픽셀 하나를 글자 두 칸(가로)으로 옮긴다. 글자 칸이 세로로 길어서 그래야 비율이 맞는다.
 * (cx, by)는 발밑 가운데의 화면 자리(픽셀).
 * 그림은 윤곽선만 있고 몸 안쪽이 비어 있어서, 글자로 찍으면 내리는 색종이에 묻힌다. 그래서 윤곽선으로 둘러싸인
 * 안쪽을 찾아 옅은 글자로 채운다(윤곽선과 무늬는 그대로 밝다). 안쪽은 "그림의 바깥 테두리에서 빈 픽셀을 따라가도
 * 닿지 못하는 빈 픽셀"이다. 윤곽선에 한두 픽셀씩 끊긴 데가 있어서, 따라갈 때는 윤곽선 바로 옆의 픽셀도 막힌
 * 것으로 친다 */
#define CAT_MAX (96 * 96)
static void draw_cat(float cx, float by, double t)
{
    static uint8_t near_ink[CAT_MAX], outside[CAT_MAX];
    static int queue[CAT_MAX];
    int w = 0, h = 0;
    sprite_id_t id = ui_sprite_load("sipbot_idle");
    int frames = ui_sprite_frames(id);
    const color_t *px = ui_sprite_pixels(id, frames > 0 ? (int)(t * 3.0) % frames : 0, &w, &h);
    if (!px || w * h > CAT_MAX) return;
    int c0 = (int)(cx / GW) - w, r0 = (int)(by / GH) - h, head = 0, tail = 0;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int ink = 0;
            for (int q = 0; q < 9; q++) {
                int nx = x + q % 3 - 1, ny = y + q / 3 - 1;
                ink |= nx >= 0 && ny >= 0 && nx < w && ny < h && px[ny * w + nx] != C_NONE;
            }
            near_ink[y * w + x] = (uint8_t)ink;
            outside[y * w + x] = 0;
            if ((x == 0 || y == 0 || x == w - 1 || y == h - 1) && !ink) { outside[y * w + x] = 1; queue[tail++] = y * w + x; }
        }
    while (head < tail) {                            /* 바깥에서 빈 픽셀을 따라 퍼진다 */
        int at = queue[head++], x = at % w, y = at / w;
        for (int q = 0; q < 4; q++) {
            int nx = x + (q == 0) - (q == 1), ny = y + (q == 2) - (q == 3);
            if (nx < 0 || ny < 0 || nx >= w || ny >= h || outside[ny * w + nx] || near_ink[ny * w + nx]) continue;
            outside[ny * w + nx] = 1;
            queue[tail++] = ny * w + nx;
        }
    }
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            color_t c = px[y * w + x];
            if (c == C_NONE) {                           /* 안쪽이면 옅게 채운다. 바깥과 맞닿은 픽셀은 바깥이다 */
                int edge = outside[y * w + x] || x == 0 || y == 0 || x == w - 1 || y == h - 1;
                for (int q = 0; q < 9 && !edge; q++) edge = outside[(y + q / 3 - 1) * w + x + q % 3 - 1];
                if (!edge)
                    for (int d = 0; d < 2; d++) put(c0 + x * 2 + d, r0 + y, 0.0f, 196, 204, 226, 0.22f + 0.08f * art_hash2(x * 2 + d, y));
                continue;
            }
            rgb_t k = hd_color(c);
            float lum = c == C_WHITE ? 1.0f : (c == C_GRAY3 ? 0.78f : 0.86f);
            for (int d = 0; d < 2; d++)
                put(c0 + x * 2 + d, r0 + y, 0.0f, (float)k.r, (float)k.g, (float)k.b, lum * (0.9f + 0.1f * art_hash2(x * 2 + d, y)));
        }
}

/* ---- 화면 --------------------------------------------------------------------------- */
static const rgb_t ink = { 226, 228, 236 }, dim = { 120, 126, 146 }, key = { 250, 215, 70 }, sky = { 70, 200, 220 }, good = { 110, 220, 150 };
#define PANEL_X 600.0f               /* 오른쪽 글자들의 왼쪽 끝(화면을 960으로 본 단위) */

enum { BG_FOREST, BG_ROOM, BG_AURORA };

static void text(image_t *im, float u, float x, float y, const char *s, rgb_t c, float k, float a)
{
    hd_text(im, x * u, y * u, s, c, 12.0f * k * u, a);
}

/* ---- 글자 찍기 ---- */
/* 밝기의 단계마다 글자 하나(ART_RAMP). 글자의 모양(덮는 정도)은 크기가 바뀔 때 한 번만 구해 두고 칸마다 그대로 옮겨
 * 찍는다. 보스전의 등장 컷도 이 두 함수로 찍는다(art_grid.h) */
#define MASK_PAD 3
static const char ramp[] = ART_RAMP;
#define LEVELS ART_LEVELS

int art_glyphs_build(art_glyphs_t *g, float cell)
{
    if (g->cell == cell && g->a[1]) return 1;
    int w = (int)ceilf(cell * 0.5f) + 2 * MASK_PAD, h = (int)ceilf(cell) + 2 * MASK_PAD;
    image_t *tmp = image_new(w, h);
    if (!tmp) return 0;
    for (int i = 1; i < LEVELS; i++) {
        const char s[2] = { ramp[i], '\0' };
        uint8_t *a = realloc(g->a[i], (size_t)w * (size_t)h);
        if (!a) { image_free(tmp); return 0; }
        hd_fill(tmp, hd_rgb(0, 0, 0));
        hd_text(tmp, (float)MASK_PAD, (float)MASK_PAD, s, hd_rgb(255, 255, 255), cell, 1.0f);
        for (int k = 0; k < w * h; k++) a[k] = tmp->px[(size_t)k * 3];
        g->a[i] = a;
    }
    image_free(tmp);
    g->w = w; g->h = h; g->cell = cell;
    return 1;
}

void art_glyph_put(image_t *im, const art_glyphs_t *g, int i, float cx, float cy, int r, int gr, int b, int y_lo, int y_hi)
{
    if (i < 1 || i >= LEVELS || !g->a[i]) return;
    int bx = (int)floorf(cx - g->cell * 0.25f + 0.5f) - MASK_PAD, by = (int)floorf(cy - g->cell * 7.0f / 12.0f + 0.5f) - MASK_PAD;
    int w = g->w, h = g->h;
    if (y_lo < 0) y_lo = 0;
    if (y_hi > im->h) y_hi = im->h;
    int py0 = by < y_lo ? y_lo - by : 0, py1 = by + h > y_hi ? y_hi - by : h;
    for (int py = py0; py < py1; py++) {
        const uint8_t *row = g->a[i] + (size_t)py * (size_t)w;
        for (int px = 0; px < w; px++) {
            int a = row[px], x = bx + px;
            a = a < 48 ? 0 : (a < 160 ? 128 : 255);        /* 가장자리의 섞임도 세 단계로 묶는다 */
            if (!a || x < 0 || x >= im->w) continue;
            uint8_t *p = im->px + ((size_t)(by + py) * (size_t)im->w + (size_t)x) * 3;
            p[0] = (uint8_t)(p[0] + (r - p[0]) * a / 255);
            p[1] = (uint8_t)(p[1] + (gr - p[1]) * a / 255);
            p[2] = (uint8_t)(p[2] + (b - p[2]) * a / 255);
        }
    }
}

static art_glyphs_t glyphs;
typedef struct { image_t *im; float cell; int beat; } glyph_job_t;
#define q16 art_q16

/* 글자 칸의 줄 from부터 to 앞까지가 차지하는 픽셀 줄들을 그린다. 글자는 칸보다 조금 커서 위아래 줄로 넘어가므로
 * 이웃한 줄의 글자도 찍되 자기 픽셀 줄만 건드린다(여러 스레드가 같은 픽셀을 쓰지 않는다) */
static void glyph_rows(int from, int to, void *arg)
{
    const glyph_job_t *job = arg;
    image_t *im = job->im;
    int y_lo = (int)floorf((float)from * GH), y_hi = to >= ROWS ? im->h : (int)floorf((float)to * GH);
    /* 칸의 바탕: 밝은 칸은 그 색으로 옅게 물들인다. 글자 사이가 메워져서 빛이 번진 것처럼 보인다 */
    for (int r = from; r < to; r++) {
        int ya = (int)floorf((float)r * GH), yb = (int)floorf((float)(r + 1) * GH);
        if (yb > y_hi) yb = y_hi;
        for (int c = 0; c < COLS; c++) {
            const art_cell_t *g = &art_grid[r][c];
            float k = g->lum * g->lum * 0.34f;
            if (k < 0.012f) continue;
            int xa = (int)floorf((float)c * GW), xb = (int)floorf((float)(c + 1) * GW);
            uint8_t v[3] = { q16(g->r * k), q16(g->g * k), q16(g->b * k) };
            for (int y = ya; y < yb; y++) {
                uint8_t *p = im->px + ((size_t)y * (size_t)im->w + (size_t)xa) * 3;
                for (int x = xa; x < xb && x < im->w; x++, p += 3) { p[0] = v[0]; p[1] = v[1]; p[2] = v[2]; }
            }
        }
    }
    for (int r = from > 0 ? from - 1 : 0; r <= to && r < ROWS; r++)
        for (int c = 0; c < COLS; c++) {
            const art_cell_t *g = &art_grid[r][c];
            if (g->lum < 0.04f) continue;
            int i = (int)(g->lum * (float)(LEVELS - 1) + 0.5f + (art_hash2(c * 31 + job->beat, r) - 0.5f) * 1.6f);
            i = i < 1 ? 1 : (i >= LEVELS ? LEVELS - 1 : i);
            float k = 0.45f + 0.55f * g->lum;
            art_glyph_put(im, &glyphs, i, ((float)c + 0.5f) * GW, ((float)r + 0.5f) * GH, q16(g->r * k), q16(g->g * k), q16(g->b * k),
                          y_lo, y_hi);
        }
}

/* 배경 장면을 격자에 적고 글자로 찍는다. panel이 1이면 시프봇과 초파리를 더하고 오른쪽 글자 자리를 어둡게 한다.
 * 화면을 960으로 본 단위의 픽셀 수를 돌려준다. 그리지 못했으면 0.
 * 배경은 1초에 BG_FPS장만 바뀐다. 화면 전체가 바뀌는 장면이라 장마다 다시 보내면 터미널이 따라오지 못한다(초파리는
 * 제 줄만 바뀌므로 그대로 매 장 움직인다) */
#define BG_FPS 4.0
static art_stage_t stage;            /* 마지막으로 그린 장면의 자리(로비의 말풍선이 시프봇 자리를 본다) */
static float art_draw(image_t *im, int bg, double t, int panel)
{
    if (!im || im->w < 400) return 0.0f;
    GW = (float)im->w / COLS;
    GH = (float)im->h / ROWS;
    float u = (float)im->w / ART_W;

    hd_fill(im, hd_rgb(4, 5, 10));
    for (int r = 0; r < ROWS; r++)
        for (int c = 0; c < COLS; c++) art_grid[r][c] = (art_cell_t){ 0, 0, 0, 0, ART_FAR };

    art_stage_t st = { 300.0f, 420.0f, 300.0f, 210.0f, 92.0f, 0.0f };
    double bt = floor(t * BG_FPS) / BG_FPS;
    if (bg == BG_FOREST) art_bg_forest(bt, &st);
    else if (bg == BG_ROOM) art_bg_room(bt, &st);
    else art_bg_aurora(bt, &st);
    stage = st;

    if (panel) draw_cat(st.bot_x * u, st.bot_y * u, t);

    /* 초파리: 장면이 정한 자리를 돌고 위아래로 흔들린다. 가는 쪽을 본다 */
    float fa = (float)t * 0.85f, fr = st.fly_r * u, fs = (st.fly_size > 0.0f ? st.fly_size : 53.0f) * u;
    if (panel) draw_fly(st.fly_x * u + cosf(fa) * fr, st.fly_y * u + sinf((float)t * 2.3f) * 0.13f * fs - sinf(fa) * fr * 0.22f, sinf(fa) * fr,
                        fa + 1.5708f, fs, t);

    /* 오른쪽 글자 뒤의 배경은 어둡게 눌러서 글자가 읽히게 한다 */
    if (panel)
        for (int r = 0; r < ROWS; r++)
            for (int c = (int)(540.0f * COLS / ART_W); c < COLS; c++)
                art_grid[r][c].lum *= 1.0f - 0.74f * art_smooth(548.0f, PANEL_X - 6.0f, ART_X(c));

    /* 칸마다 밝기에 맞는 글자를 찍는다. 같은 밝기여도 칸마다 글자를 조금 흩지만 시간에 따라 바꾸지는 않는다.
     * 움직이지 않는 곳은 프레임마다 똑같아야 터미널에 다시 보내지 않는다(sixel.c는 바뀐 곳만 보낸다) */
    float cell = GH * 1.2f;
    if (!art_glyphs_build(&glyphs, cell)) return 0.0f;
    glyph_job_t job = { im, cell, 0 };
    par_for(ROWS, 6, glyph_rows, &job);
    return u;
}

/* 입장 화면, 지난 랭킹, 에어팟 설정, 로비: 배경 위에 터미널에서 돌리는 프로그램이라는 표시 한 줄을 더한다 */
static float art_scene(image_t *im, int bg, double t)
{
    float u = art_draw(im, bg, t, 1);
    if (u <= 0.0f) return 0.0f;
    float bx = 138.0f, by = (float)im->h / u - 34.0f;
    text(im, u, bx, by, "$ ./client", ink, 0.8f, 0.9f);
    if (((int)(t * 2.0) & 1) == 0) hd_rect(im, (bx + 54.0f) * u, (by + 2.0f) * u, 4.0f * u, 8.0f * u, ink, 0.9f);
    hd_ellipse(im, (bx + 232.0f) * u, (by + 6.0f) * u, 2.4f * u, 2.4f * u, good, 1.0f);
    text(im, u, bx + 239.0f, by, "running", dim, 0.8f, 1.0f);
    return u;
}

/* 오른쪽 위의 제목과 꼬리표. 그 아래 첫 줄의 높이를 돌려준다 */
static float art_head(image_t *im, float u, const char *tag)
{
    const float x = PANEL_X, y = 96.0f, tw = (float)ui_text_w(tag) * 0.75f + 14.0f;
    text(im, u, x, y, "슈퍼 시프 파티", key, 1.9f, 1.0f);
    hd_rrect(im, x * u, (y + 34.0f) * u, tw * u, 14.0f * u, 7.0f * u, hd_rgb(84, 132, 240), 1.0f);
    text(im, u, x + 7.0f, y + 36.5f, tag, hd_rgb(255, 255, 255), 0.75f, 1.0f);
    text(im, u, x + tw + 8.0f, y + 36.5f, "초파리의 뇌와 겨루는 파티", dim, 0.75f, 1.0f);
    return y + 76.0f;
}

/* 역대 순위를 max줄까지 적는다 */
static void art_top(image_t *im, float u, float y, const char *const top[], int n_top, int max)
{
    const float x = PANEL_X;
    text(im, u, x, y, "역대 순위", dim, 0.75f, 1.0f);
    hd_rect(im, x * u, (y + 13.0f) * u, 210.0f * u, 0.6f * u, hd_rgb(60, 64, 84), 1.0f);
    for (int i = 0; i < n_top && i < max; i++) text(im, u, x, y + 18.0f + 14.0f * (float)i, top[i], i == 0 ? ink : dim, 0.75f, 1.0f);
}

/* ---- 로비의 말풍선 ---- */
/* 아래로 좁아지는 세모(말풍선의 꼬리). 윗변의 가운데 cx, 반폭 hw, 높이 h, 끝 tipx. 단위 좌표다 */
static void tail_tri(image_t *im, float u, float cx, float top, float hw, float h, float tipx, rgb_t c)
{
    int y0 = (int)floorf(top * u), y1 = (int)ceilf((top + h) * u);
    for (int py = y0; py < y1; py++) {
        float f = ((float)py + 0.5f - top * u) / (h * u);
        if (f < 0.0f || f > 1.0f) continue;
        float l = art_mix(cx - hw, tipx, f), r = art_mix(cx + hw, tipx, f);
        hd_rect(im, l * u, (float)py, (r - l) * u, 1.0f, c, 1.0f);
    }
}

/* 시프봇 머리 위의 말풍선. 4초마다 상태에 맞는 한 마디와 잡담을 번갈아 한다.
 * 말이 바뀌는 처음 0.3초만 살짝 커졌다 돌아오고, 그 밖에는 그대로라 Sixel로 다시 보낼 것이 없다 */
#define TALK_SEC 4.0
static void art_bubble(image_t *im, float u, const char *state, double t)
{
    static const char *const chat[3] = { "초파리 뇌는 진짜 배선이에요", "보스전까지 살아남아요!", "초파리가 제 머리 위를 돌아요" };
    static char last[64];
    static double changed = -1e9;                    /* 상태가 바뀌어 말이 바뀐 시각 */
    long turn = (long)floor(t / TALK_SEC);
    const char *msg = (turn & 1) ? chat[(turn / 2) % 3] : state;
    if (t < changed) changed = -1e9;                 /* 화면이 다시 열렸다 */
    if (strcmp(msg, last) != 0) {
        if (last[0] && !(turn & 1)) changed = t;
        snprintf(last, sizeof last, "%s", msg);
    }
    double age = fmin(t - (double)turn * TALK_SEC, t - changed);
    float s = 1.0f;
    if (age < 0.3) { float p = (float)(age / 0.3); s = 0.88f + 0.12f * p + 0.06f * sinf(3.14159f * p); }

    int sw = 0, sh = 0;
    ui_sprite_pixels(ui_sprite_load("sipbot_idle"), 0, &sw, &sh);
    float head = stage.bot_y - (float)sh * (ART_H / ROWS);           /* 시프봇 그림의 위 끝 */
    float k = 1.0f * s, tw = hd_text_w(msg, 12.0f * k), pad = 9.0f * s;
    float bw = tw + 2.0f * pad + 9.0f * s, bh = 12.0f * k + 2.0f * 6.0f * s, tail = 10.0f * s;   /* 오른쪽에 ▼ 자리 */
    float tip_x = stage.bot_x - 6.0f, tip_y = head - 4.0f;
    float bx = stage.bot_x - bw * 0.5f, by = tip_y - tail - bh;
    if (bx + bw > 540.0f) bx = 540.0f - bw;          /* 오른쪽 글자 판에 닿지 않게 */
    if (bx < 8.0f) bx = 8.0f;
    rgb_t line = hd_rgb(140, 150, 186), fill = hd_rgb(12, 14, 26);

    hd_rrect(im, (bx - 1.2f) * u, (by - 1.2f) * u, (bw + 2.4f) * u, (bh + 2.4f) * u, 8.2f * u, line, 1.0f);
    tail_tri(im, u, stage.bot_x, by + bh - 1.0f, 7.6f * s, tail + 2.4f, tip_x, line);
    hd_rrect(im, bx * u, by * u, bw * u, bh * u, 7.0f * u, fill, 1.0f);
    tail_tri(im, u, stage.bot_x, by + bh - 2.0f, 6.0f * s, tail, tip_x, fill);
    text(im, u, bx + pad, by + 7.0f * s, msg, (turn & 1) ? sky : ink, k, 1.0f);

    /* NPC라는 표시: 게임 속 대화창처럼 왼쪽 위 테두리에 이름표(노란 "NPC" 딱지와 "시프봇")를 걸고, 오른쪽 끝에 ▼를
     * 깜빡인다. 이름표는 말이 바뀌어도 그대로이고 ▼는 0.5초마다 켜고 꺼서 터미널로 다시 보내는 양이 작다 */
    const float nk = 0.8f, nh = 13.5f, ny = by - nh + 2.0f, nx = bx + 7.0f;
    float w1 = hd_text_w("NPC", 12.0f * nk) + 7.0f, w2 = hd_text_w("시프봇", 12.0f * nk) + 8.0f;
    hd_rrect(im, (nx - 1.0f) * u, (ny - 1.0f) * u, (w1 + w2 + 2.0f) * u, (nh + 2.0f) * u, 4.0f * u, line, 1.0f);
    hd_rrect(im, nx * u, ny * u, (w1 + w2) * u, nh * u, 3.5f * u, fill, 1.0f);
    hd_rrect(im, nx * u, ny * u, w1 * u, nh * u, 3.5f * u, key, 1.0f);
    text(im, u, nx + 3.5f, ny + 2.2f, "NPC", hd_rgb(20, 20, 30), nk, 1.0f);
    text(im, u, nx + w1 + 4.0f, ny + 2.2f, "시프봇", key, nk, 1.0f);
    if (((int)(t * 2.0) & 1) == 0) {
        float mx = bx + bw - pad - 2.0f, my = by + bh * 0.5f - 1.5f;
        tail_tri(im, u, mx, my, 3.2f * s, 4.0f * s, mx, key);
    }
}

/* 로비의 준비 안내 한 줄(ui/guide.h)을 (x, y)에 쓰고 그 밑의 높이를 돌려준다. 키가 있으면 자판 그림(노란 테두리, 눌러야
 * 하면 0.8초마다 노랗게 눌렸다 떼졌다) 뒤에 말을 잇는다. 눌러야 할 때의 말은 흰색과 노란색 사이를 천천히 오간다 */
static float lobby_guide(image_t *im, float u, float x, float y, guide_t g, double t)
{
    if (g.tone == GUIDE_NONE) return y;
    const float k = 1.15f, kk = 0.85f, kh = 20.0f, top = y - 3.0f;
    float pulse = guide_pulse(t);
    int down = g.tone == GUIDE_PRESS && pulse > 0.5f;
    if (g.key) {
        float kw = hd_text_w(g.key, 12.0f * kk) + 14.0f, dy = down ? 1.5f : 0.0f;
        rgb_t face = down ? key : hd_rgb(26, 32, 56), label = down ? hd_rgb(20, 20, 30) : key;
        if (!down) hd_rrect(im, x * u, (top + 1.0f) * u, kw * u, (kh + 1.5f) * u, 4.0f * u, hd_rgb(110, 92, 30), 1.0f);   /* 옆면 */
        hd_rrect(im, x * u, (top + dy) * u, kw * u, kh * u, 4.0f * u, key, 1.0f);
        hd_rrect(im, (x + 1.3f) * u, (top + 1.3f + dy) * u, (kw - 2.6f) * u, (kh - 2.6f) * u, 3.0f * u, face, 1.0f);
        text(im, u, x + 7.0f, top + (kh - 12.0f * kk) * 0.5f - 0.5f + dy, g.key, label, kk, 1.0f);
        x += kw + 4.0f;
    }
    rgb_t c = g.tone == GUIDE_PRESS ? hd_mix(ink, key, pulse) : hd_mix(dim, ink, 0.55f);
    text(im, u, x, y - 1.0f, g.say, c, k, 1.0f);
    y += 28.0f;
    if (g.sub[0]) {
        text(im, u, PANEL_X, y - 3.0f, g.sub, dim, 0.75f, 1.0f);
        y += 15.0f;
    }
    return y;
}

/* 로비: 참가자, 안내, 역대 순위. 글자는 작게 */
void art_lobby(image_t *im, const art_seat_t *seat, int n_seats, const char *const top[], int n_top, double t)
{
    float u = art_scene(im, BG_ROOM, t);
    if (u <= 0.0f) return;
    float x = PANEL_X, y = art_head(im, u, "LOBBY");
    int ready = 0, me_host = 0, me_wait = 0, me_in = 0, me_ready = 0;
    char line[64];
    for (int i = 0; i < n_seats; i++) {
        const art_seat_t *s = &seat[i];
        rgb_t c = s->me ? sky : ink;
        ready += s->ready;
        me_host |= s->me && s->host;
        me_wait |= s->me && !s->ready;
        me_in |= s->me;
        me_ready |= s->me && s->ready;
        snprintf(line, sizeof line, "%d", i + 1);
        text(im, u, x, y, line, dim, 0.9f, 1.0f);
        text(im, u, x + 16.0f, y, s->name ? s->name : "", c, 0.9f, 1.0f);
        if (s->host) text(im, u, x + 122.0f, y, "방장", key, 0.75f, 1.0f);
        hd_ellipse(im, (x + 166.0f) * u, (y + 6.5f) * u, 3.0f * u, 3.0f * u, s->ready ? good : hd_rgb(70, 74, 92), 1.0f);
        text(im, u, x + 174.0f, y, s->ready ? "준비" : "대기", s->ready ? good : dim, 0.9f, 1.0f);
        y += 19.0f;
    }
    if (n_seats == 0) { text(im, u, x, y, "아직 아무도 없어요", dim, 0.9f, 1.0f); y += 19.0f; }
    y += 8.0f;
    snprintf(line, sizeof line, "참가 %d   준비 %d", n_seats, ready);
    text(im, u, x, y, line, dim, 0.75f, 1.0f);
    y += 22.0f;
    y = lobby_guide(im, u, x, y, guide_lobby(me_in, me_ready, me_host, ready, n_seats), t);
    text(im, u, x, y, "SPACE", key, 0.8f, 1.0f);
    text(im, u, x + 34.0f, y, "준비", ink, 0.8f, 1.0f);
    text(im, u, x + 70.0f, y, "R", key, 0.8f, 1.0f);
    text(im, u, x + 80.0f, y, me_host ? "시작" : "시작(방장)", ink, 0.8f, 1.0f);
    text(im, u, x + 150.0f, y, "Q", key, 0.8f, 1.0f);
    text(im, u, x + 160.0f, y, "나가기", ink, 0.8f, 1.0f);
    text(im, u, x + 215.0f, y, "M", key, 0.8f, 1.0f);              /* 효과음 켜고 끄기 */
    text(im, u, x + 227.0f, y, "소리", ink, 0.8f, 1.0f);
    if (me_host) {                                   /* 방장에게만: 미니게임을 건너뛰는 키 */
        text(im, u, x, y + 16.0f, "B", key, 0.75f, 0.8f);
        text(im, u, x + 10.0f, y + 16.0f, "미니게임 건너뛰고 보스전으로", dim, 0.75f, 1.0f);
        y += 16.0f;
    }
    if (n_top > 0) art_top(im, u, y + 36.0f, top, n_top, 6);

    const char *say = n_seats == 0 ? "어서 와요!"
                    : me_wait ? "SPACE로 준비해요!"
                    : ready < n_seats ? "다들 준비되면 시작해요"
                    : me_host ? "R을 눌러 시작해요!" : "방장이 R을 누르면 시작!";
    art_bubble(im, u, say, t);
}

/* ---- 입장 화면과 설정 화면들(에어팟, 방 만들기, 방 참가)이 같이 쓰는 것 ---- */
static const rgb_t soft = { 173, 177, 191 }, warn = { 240, 170, 80 }, bad = { 235, 90, 90 };   /* soft: dim과 ink의 가운데 */

typedef struct { const char *key, *what; } art_key_t;

/* 키 안내를 (x, y)부터 늘어놓는다: 노란 키 이름과 그 뒤의 할 일(0.8배). 영문만 있는 키 이름은 한글의 가운데 높이로 내린다 */
static void art_keys(image_t *im, float u, float x, float y, const art_key_t *k, int n)
{
    const float s = 0.8f, cell = 12.0f * s;
    for (int i = 0; i < n; i++) {
        text(im, u, x, y + (float)UI_KFONT_LATIN_DY * s, k[i].key, key, s, 1.0f);
        x += hd_text_w(k[i].key, cell) + 5.0f;
        text(im, u, x, y, k[i].what, ink, s, 1.0f);
        x += hd_text_w(k[i].what, cell) + 16.0f;
    }
}

/* 한글 줄에 맞춰 k배로 쓴다: 영문과 숫자만 있는 글은 한글이 섞였을 때처럼 조금 내려 쓴다 */
static void line_text(image_t *im, float u, float x, float y, const char *s, rgb_t c, float k)
{
    text(im, u, x, ui_text_h(s) > UI_FONT_H ? y : y + (float)UI_KFONT_LATIN_DY * k, s, c, k, 1.0f);
}

/* 단계의 표시(m은 PODS_MARK_*): 할 차례가 아니면 빈 동그라미, 하고 있으면 노란 테두리 안의 점이 1초에 두 번 깜빡이고
 * (still이면 흐린 빈 동그라미로 멈춘다), 끝났으면 초록, 안 됐으면 빨강으로 채운다. (x, y)는 가운데다.
 * 깜빡임은 켜고 끄기만 해서 그사이에는 다시 보낼 것이 없다 */
static void art_mark(image_t *im, float u, float x, float y, int m, int still, double t)
{
    float cx = x * u, cy = y * u, r = 4.0f * u;
    if (m == PODS_MARK_DOING && !still) {
        hd_ring(im, cx, cy, r, 1.3f * u, key, 1.0f);
        if (((int)(t * 4.0) & 1) == 0) hd_ellipse(im, cx, cy, 2.2f * u, 2.2f * u, key, 1.0f);
    } else if (m == PODS_MARK_DONE || m == PODS_MARK_BAD) {
        hd_ellipse(im, cx, cy, r + 0.6f * u, r + 0.6f * u, m == PODS_MARK_DONE ? good : bad, 1.0f);
    } else {
        hd_ring(im, cx, cy, r, 1.1f * u, dim, 1.0f);
    }
}

/* 안내 세 줄(첫 줄은 조금 크고 밝게)과 직전에 안 된 일(경고 색)을 y부터 쌓는다. 빈 줄은 건너뛴다 */
static void art_say(image_t *im, float u, float y, const char say[3][96], const char *note)
{
    /* 안내에는 사용자가 그대로 쳐야 하는 명령("sudo apt install bluez")과 프로그램, 파일, 기기 이름이 든다: 소문자를 그대로 */
    for (int i = 0; i < 3; i++) {
        if (!say[i][0]) continue;
        hd_text_keep(im, PANEL_X * u, y * u, say[i], i == 0 ? ink : soft, 12.0f * (i == 0 ? 0.8f : 0.75f) * u, 1.0f);
        y += 15.0f;
    }
    if (note[0]) hd_text_keep(im, PANEL_X * u, (y + 1.0f) * u, note, warn, 12.0f * 0.75f * u, 1.0f);
}

/* 꼬리표 줄과 첫 줄(art_head가 돌려주는 높이) 사이에 "이름  홍길동". editing이면 s(고치는 글)를 노란 테두리 칸에 깜빡이는
 * 막대와 함께 쓴다 */
#define NAME_Y 152.0f
static void art_name(image_t *im, float u, const char *s, int editing, double t)
{
    const float x = PANEL_X, k = 0.8f, nx = x + 34.0f, w = hd_text_w(s, 12.0f * k);
    text(im, u, x, NAME_Y, "이름", dim, k, 1.0f);
    if (editing) {
        float bw = w + 14.0f < 64.0f ? 64.0f : w + 14.0f;
        hd_rrect(im, (nx - 6.0f) * u, (NAME_Y - 4.5f) * u, bw * u, 18.6f * u, 4.0f * u, key, 1.0f);
        hd_rrect(im, (nx - 4.8f) * u, (NAME_Y - 3.3f) * u, (bw - 2.4f) * u, 16.2f * u, 3.0f * u, hd_rgb(26, 32, 56), 1.0f);
        if (((int)(t * 4.0) & 1) == 0) hd_rect(im, (nx + w + 1.5f) * u, (NAME_Y - 1.0f) * u, 1.6f * u, 11.6f * u, key, 1.0f);
    }
    line_text(im, u, nx, NAME_Y, s, ink, k);
}

/* 글을 k배로 쓸 때 너비 max_w(단위)에 맞춰 dst에 담는다. 넘치면 글자 경계에서 자르고 ".."를 붙인다 */
static void art_fit(char *dst, size_t cap, const char *src, float k, float max_w)
{
    const char *p = src ? src : "";
    int max_px = (int)(max_w / k), w = 0, cut = ui_text_w(p) > max_px;      /* 글자 폭은 ui_text_w의 k배다 */
    size_t n = 0;
    if (cut) max_px -= ui_text_w("..");
    for (;;) {
        const char *at = p;
        int cp = utf8_next(&p);
        if (!cp) break;
        w += cp < 128 ? UI_FONT_W : UI_KFONT_W;
        if (w > max_px || n + (size_t)(p - at) + 3 > cap) break;
        memcpy(dst + n, at, (size_t)(p - at));
        n += (size_t)(p - at);
    }
    if (cut) { memcpy(dst + n, "..", 2); n += 2; }
    dst[n] = '\0';
}

/* 입장 화면: 고를 것 여섯. sel은 고른 줄이다(0 방 만들기, 1 방 참가, 2 에어팟, 3 설정, 4 지난 랭킹, 5 나가기).
 * 에어팟 줄에는 그것이 무엇을 하는 것인지(조작 기기를 잇는다) 작은 글씨로 덧붙인다: 이름만으로는 게임과 무슨 상관인지
 * 모른다. pods_live가 1이면 에어팟이 연결돼 값이 오고 있다: 덧붙인 말 대신 초록 점과 "연결됨". name(적어 둔 내 이름)이
 * 있으면 꼬리표 줄 아래에 쓴다. 여섯 줄을 26 간격으로 쌓아도 키 안내와 인사가 "$ ./client" 줄(y 502) 위에 들어간다 */
void art_title(image_t *im, int sel, int pods_live, const char *name, double t)
{
    static const char *const item[6] = { "방 만들기", "방 참가", "에어팟 연결하기", "설정", "지난 랭킹", "나가기" };
    float u = art_scene(im, BG_FOREST, t);
    if (u <= 0.0f) return;
    float x = PANEL_X, y = art_head(im, u, "WELCOME") + 4.0f;
    if (name && name[0]) art_name(im, u, name, 0, t);
    for (int i = 0; i < 6; i++, y += 26.0f) {
        const char num[2] = { (char)('1' + i), '\0' };
        if (i == sel) {                              /* 고른 줄: 옅은 바탕과 왼쪽의 노란 막대 */
            hd_rrect(im, (x - 10.0f) * u, (y - 5.0f) * u, 250.0f * u, 22.0f * u, 6.0f * u, hd_rgb(26, 32, 56), 1.0f);
            hd_rrect(im, (x - 10.0f) * u, (y - 5.0f) * u, 3.0f * u, 22.0f * u, 1.5f * u, key, 1.0f);
        }
        text(im, u, x, y, num, i == sel ? key : dim, 1.0f, 1.0f);
        text(im, u, x + 18.0f, y, item[i], i == sel ? ink : dim, 1.0f, 1.0f);
        if (i == 2) {
            float lx = x + 18.0f + hd_text_w(item[i], 12.0f) + 10.0f;
            if (pods_live == ART_PODS_LIVE || pods_live == ART_PODS_HOLD) {
                hd_ellipse(im, lx * u, (y + 6.0f) * u, 3.0f * u, 3.0f * u, good, 1.0f);
                text(im, u, lx + 7.0f, y + 1.5f, pods_live == ART_PODS_HOLD ? "고개 인식 켜짐" : "연결됨", good, 0.75f, 1.0f);
            } else if (pods_live == ART_PODS_WAIT) {      /* 적어 둔 에어팟이 있다. 넘겨받기는 사람이 3을 눌러 확인해야 한다 */
                text(im, u, lx - 2.0f, y + 1.5f, "고개 인식: 3 연결", sky, 0.75f, 1.0f);
            } else {
                text(im, u, lx - 2.0f, y + 1.5f, "(외부 컨트롤러 연결)", dim, 0.75f, 1.0f);
            }
        }
    }
    y += 10.0f;
    text(im, u, x, y, "1 2 3 4 5 6", key, 0.8f, 1.0f);       /* 번호들(폭 53)과 "고르기" 사이는 11쯤 */
    text(im, u, x + 64.0f, y, "고르기", ink, 0.8f, 1.0f);
    text(im, u, x + 114.0f, y, "SPACE", key, 0.8f, 1.0f);
    text(im, u, x + 148.0f, y, "들어가기", ink, 0.8f, 1.0f);
    /* 고개 인식 때문에 윈도우의 블루투스를 넘겨받아 쓰는 중이면 소리가 안 나는 까닭을 인사 자리에 적는다 */
    if (pods_live == ART_PODS_HOLD) {                /* 한 단계 크게, 초록 점과 함께 */
        hd_ellipse(im, (x + 4.0f) * u, (y + 41.0f) * u, 4.0f * u, 4.0f * u, good, 1.0f);
        text(im, u, x + 14.0f, y + 33.0f, "고개 인식 켜짐 · 블루투스 소리 꺼짐", good, 1.1f, 1.0f);
    }
    else text(im, u, x, y + 34.0f, "어서 와요! 파티가 곧 시작돼요", sky, 0.85f, 1.0f);
}

/* 지난 랭킹: 순위를 적는다. ok가 0이면 서버에 닿지 못했다 */
void art_past(image_t *im, const char *const top[], int n_top, int ok, double t)
{
    float u = art_scene(im, BG_AURORA, t);
    if (u <= 0.0f) return;
    float x = PANEL_X, y = art_head(im, u, "RANKING");
    if (!ok) {
        text(im, u, x, y, "서버에 닿지 않아요", ink, 0.9f, 1.0f);
        text(im, u, x, y + 18.0f, "서버가 켜져 있는지 봐 주세요", dim, 0.8f, 1.0f);
    } else if (n_top == 0) {
        text(im, u, x, y, "아직 기록이 없어요", dim, 0.9f, 1.0f);
    } else {
        art_top(im, u, y, top, n_top, 10);
    }
    text(im, u, x, 372.0f, "아무 키나 누르면 돌아가요", sky, 0.8f, 1.0f);
}

/* ---- 에어팟 설정 ---- */
/* 고개가 지금 누르고 있는 키(HEADKEY_*): 키보드에서처럼 W를 위에, A S D를 그 아래에 놓는다(자판 20, 사이 3).
 * 누르고 있는 키는 노랗게 채우고 글자를 어둡게, 아닌 키는 흐린 테두리와 흐린 글자. (x, y)는 A 자판의 왼쪽, W 자판의 위 */
#define CAP_S 20.0f
#define CAP_GAP 3.0f
static void art_caps(image_t *im, float u, float x, float y, int keys)
{
    static const struct { const char *label; int bit; float col, row; } cap[4] = {
        { "W", HEADKEY_W, 1, 0 }, { "A", HEADKEY_A, 0, 1 }, { "S", HEADKEY_S, 1, 1 }, { "D", HEADKEY_D, 2, 1 },
    };
    const float in = CAP_S - 2.6f;                   /* 테두리(1.3) 안쪽 */
    for (int i = 0; i < 4; i++) {
        float cx = x + cap[i].col * (CAP_S + CAP_GAP), cy = y + cap[i].row * (CAP_S + CAP_GAP);
        int on = (keys & cap[i].bit) != 0;
        hd_rrect(im, cx * u, cy * u, CAP_S * u, CAP_S * u, 4.0f * u, on ? key : dim, 1.0f);
        if (!on) hd_rrect(im, (cx + 1.3f) * u, (cy + 1.3f) * u, in * u, in * u, 2.8f * u, hd_rgb(12, 14, 26), 1.0f);
        /* 영문 한 글자(6 x 8칸)를 가운데에 */
        text(im, u, cx + 7.5f, cy + 6.5f, cap[i].label, on ? hd_rgb(20, 20, 30) : dim, 1.0f, 1.0f);
    }
}

/* "고개 +23도" 꼴의 한 줄. 반올림하고 -0은 +0으로 쓴다 */
static void art_deg(char *buf, size_t cap, const char *label, double deg)
{
    double d = round(deg);
    snprintf(buf, cap, "%s %+.0f도", label, d == 0.0 ? 0.0 : d);
}

/* 에어팟 설정: 네 단계, 안내와 직전에 안 된 일, 연결돼 있으면 시선 다이얼과 W A S D 자판과 세 값, 맨 아래 키 안내.
 * 다이얼 줄은 늘 같은 자리다(안내가 가장 많을 때(셋과 안 된 일)의 아래, 키 안내의 위). 줄 수가 바뀌어도 움직이지 않는다.
 * 그 줄의 가로: 다이얼 x+3~57, 자판 x+70~136, 값 x+150~ */
#define DIAL_Y 336.0f
#define DIAL_R 26.0f
void art_pods(image_t *im, const pods_view_t *v, double t)
{
    float u = art_scene(im, BG_AURORA, t);
    if (u <= 0.0f) return;
    float x = PANEL_X, y = art_head(im, u, "AIRPODS");

    /* 넘겨받기 전의 안내(ASK): 블루투스 소리가 끊긴다는 중요한 안내라 화면 가운데의 넓은 판에 크게 쓴다(메뉴와 그림은
     * 가린다). 물음과 가장 중요한 줄(소리가 끊긴다)은 크게, 그 줄은 주황으로 강조하고(깜빡이지 않는다), 나머지 두 줄은
     * 한 단계 크게. 판 안 아래쪽에 자판 모양의 ENTER 계속, Q 취소. 자리는 화면을 960 x 536으로 본 단위이고 가장 작은
     * 높이(536)에도 들어간다 */
    if (v->stage == PODS_ASK) {
        const float cx = 480.0f, bw = 700.0f, bh = 280.0f, bx = cx - bw * 0.5f, by = 152.0f;   /* 제목 꼬리표(y 144) 아래 */
        const float big = 1.8f, mid = 1.2f;
        hd_rrect(im, bx * u, by * u, bw * u, bh * u, 14.0f * u, hd_rgb(12, 15, 30), 0.96f);
        hd_rrect_stroke(im, bx * u, by * u, bw * u, bh * u, 14.0f * u, 2.4f * u, key, 1.0f);
        static const char *const q = "에어팟 고개 인식을 켤까요?";
        text(im, u, cx - hd_text_w(q, 12.0f * big) * 0.5f, by + 26.0f, q, key, big, 1.0f);
        text(im, u, cx - hd_text_w(v->say[0], 12.0f * big) * 0.5f, by + 84.0f, v->say[0], hd_rgb(255, 140, 90), big, 1.0f);
        for (int i = 1; i < 3; i++)
            text(im, u, cx - hd_text_w(v->say[i], 12.0f * mid) * 0.5f, by + 136.0f + (float)(i - 1) * 26.0f, v->say[i], ink, mid, 1.0f);
        /* 자판 두 개와 할 일: [ENTER] 계속    [Q] 취소 (가운데 맞춤) */
        static const struct { const char *key, *what; } kk[2] = { { "ENTER", "계속" }, { "Q", "취소" } };
        const float ks = 1.2f, kc = 12.0f * ks, pad = 8.0f, gap = 10.0f, sep = 46.0f, ky = by + bh - 62.0f, kh = kc + 12.0f;
        float total = 0.0f;
        for (int i = 0; i < 2; i++) total += hd_text_w(kk[i].key, kc) + 2.0f * pad + gap + hd_text_w(kk[i].what, kc) + (i ? 0.0f : sep);
        float kx = cx - total * 0.5f;
        for (int i = 0; i < 2; i++) {
            float kw = hd_text_w(kk[i].key, kc) + 2.0f * pad;
            hd_rrect(im, kx * u, (ky + 2.5f) * u, kw * u, kh * u, 5.0f * u, hd_rgb(110, 96, 40), 1.0f);   /* 옆면 */
            hd_rrect(im, kx * u, ky * u, kw * u, kh * u, 5.0f * u, key, 1.0f);                          /* 윗면 */
            text(im, u, kx + pad, ky + 6.0f + (float)UI_KFONT_LATIN_DY * ks, kk[i].key, hd_rgb(20, 20, 30), ks, 1.0f);
            kx += kw + gap;
            text(im, u, kx, ky + 6.0f, kk[i].what, ink, ks, 1.0f);
            kx += hd_text_w(kk[i].what, kc) + sep;
        }
        return;
    }

    /* 네 단계: 왼쪽의 표시와 이름. 할 차례가 아니면 흐리게, 끝난 것은 조금 흐리게 */
    for (int i = 0; i < PODS_STEPS; i++, y += 18.0f) {
        int m = v->mark[i];
        art_mark(im, u, x + 5.0f, y + 5.5f, m, 0, t);
        rgb_t name = m == PODS_MARK_DOING || m == PODS_MARK_BAD ? ink : (m == PODS_MARK_DONE ? soft : dim);
        text(im, u, x + 16.0f, y, pods_step_name[i], name, 0.9f, 1.0f);
    }
    art_say(im, u, y + 4.0f, v->say, v->note);

    /* 연결돼 있으면 시선 다이얼: 보스전에서 시선이 도는 각도(고개가 돈 각도 x 배율)만큼 바늘이 위에서 시계 방향으로 돈다.
     * 원 안쪽 위의 짧은 금이 0도(앞)다. 최근 1초 안에 값이 왔으면 바늘이 노랗고 아니면 흐리다.
     * 그 오른쪽에 미니게임이 받을 키(자판), 고개가 돈 각도, 숙인 각도, 배율. 숙인 각도는 끄덕임을 배운 뒤에만 뜻이 있다.
     * 그 전이나 쉬는 동안은 "끄덕 -"을 흐리게 쓴다 */
    if (v->stage == PODS_LIVE) {
        float cx = (x + 30.0f) * u, cy = DIAL_Y * u, r = DIAL_R * u, len = r - 6.0f * u, tx = x + 150.0f;
        float a = (float)(fmod(v->turned * v->gain, 360.0) * 3.14159265 / 180.0);
        rgb_t needle = v->fresh ? key : dim;
        int nod_ok = v->nod == PODS_NOD_OK;
        char line[48];
        hd_ellipse(im, cx, cy, r, r, hd_rgb(12, 14, 26), 0.7f);
        hd_ring(im, cx, cy, r, 1.5f * u, dim, 1.0f);
        hd_line(im, cx, cy - r + 2.5f * u, cx, cy - r + 6.5f * u, 1.5f * u, soft, 1.0f);
        hd_line(im, cx, cy, cx + len * sinf(a), cy - len * cosf(a), 2.6f * u, needle, 1.0f);
        hd_ellipse(im, cx, cy, 3.2f * u, 3.2f * u, needle, 1.0f);
        art_caps(im, u, x + 70.0f, DIAL_Y - CAP_S - CAP_GAP * 0.5f, v->keys);
        art_deg(line, sizeof line, "고개", v->turned);
        text(im, u, tx, DIAL_Y - 19.0f, line, ink, 0.8f, 1.0f);
        if (nod_ok) art_deg(line, sizeof line, "끄덕", v->pitch);
        else snprintf(line, sizeof line, "끄덕 -");
        text(im, u, tx, DIAL_Y - 5.0f, line, nod_ok ? ink : dim, 0.8f, 1.0f);
        snprintf(line, sizeof line, "배율 %.1f", v->gain);
        text(im, u, tx, DIAL_Y + 9.0f, line, soft, 0.8f, 1.0f);
    }

    /* 맨 아래 키 안내. 연결돼 있으면 배율 바꾸기, 끄덕임 다시 배우기, 다른 에어팟, 완료.
     * 아니면 다시 해 볼 수 있을 때 ENTER, 그리고 돌아가기 */
    art_key_t k[4];
    int n = 0;
    if (v->stage == PODS_LIVE) {
        k[n++] = (art_key_t){ "A D", "배율" };
        k[n++] = (art_key_t){ "N", "끄덕임 다시" };
        k[n++] = (art_key_t){ "R", "다른 에어팟" };
        k[n++] = (art_key_t){ "ENTER", "완료" };
    } else {
        int none = v->stage == PODS_NO_TOOL || v->stage == PODS_NO_DAEMON || v->stage == PODS_NO_ADAPTER;
        if (none || v->can_retry) k[n++] = (art_key_t){ "ENTER", none ? "다시 확인" : "다시 연결" };
        k[n++] = (art_key_t){ "Q", "돌아가기" };
    }
    art_keys(im, u, x, 372.0f, k, n);
}

/* ---- 방 만들기, 방 참가 ---- */
/* 꼬리표 줄 아래에 내 이름(고치는 중이면 깜빡이는 막대와 함께), 맨 아래(y 372)에 키 안내.
 *   방 만들기(눈 오는 밤의 방): 지금 하는 일(y 176), "방 번호"(198)와 크게 쓴 번호(211~231), 그 아래 전체 주소(236),
 *       다른 컴퓨터가 들어올 수 있는지(252), 안내와 안 된 일(274~329)
 *   방 참가(숲의 햇살): 방 번호 칸(170~192), 찾은 방 다섯 줄(204~282: 이름, 주소, 사람 수, 상태), 안내와 안 된 일(292~346)
 * 이름을 고치는 중에는 이름 칸만 살아 있고 나머지(하는 일의 깜빡임, 방 번호 칸의 막대와 노란 테두리, 목록의 노란 막대)는
 * 가라앉는다 */
static void art_room_host(image_t *im, float u, const room_view_t *v, double t)
{
    static const char *const what[] = {
        [RH_SERVER] = "방 만드는 중", [RH_ADDR] = "주소 알아보는 중", [RH_PORT] = "문 여는 중",
        [RH_READY] = "방이 열렸어요", [RH_FAIL] = "방을 만들지 못했어요",
    };
    const float x = PANEL_X;
    if (v->step >= RH_SERVER && v->step <= RH_FAIL) {
        int m = v->step == RH_READY ? PODS_MARK_DONE : (v->step == RH_FAIL ? PODS_MARK_BAD : PODS_MARK_DOING);
        art_mark(im, u, x + 5.0f, 181.5f, m, v->editing, t);
        text(im, u, x + 16.0f, 176.0f, what[v->step], m == PODS_MARK_DOING && v->editing ? soft : ink, 0.9f, 1.0f);
    }

    /* 방 번호: 친구에게 불러 줄 것이라 가장 크게. 그 아래 작고 흐리게 전체 주소 */
    if (v->code[0]) {
        text(im, u, x, 198.0f, "방 번호", dim, 0.75f, 1.0f);
        text(im, u, x, 211.0f, v->code, key, 2.5f, 1.0f);
        text(im, u, x, 236.0f, v->ip, dim, 0.75f, 1.0f);
    }

    /* 다른 컴퓨터가 들어올 수 있는지(열 필요가 없으면 쓰지 않는다) */
    if (v->open != ROOM_PORT_NA) {
        int open = v->open == ROOM_PORT_OPEN;
        hd_ellipse(im, (x + 4.0f) * u, 256.5f * u, 3.0f * u, 3.0f * u, open ? good : warn, 1.0f);
        text(im, u, x + 12.0f, 252.0f, open ? "다른 컴퓨터도 들어올 수 있어요" : "이 컴퓨터에서만 들어와요", ink, 0.75f, 1.0f);
    }
    art_say(im, u, 274.0f, v->say, v->note);
}

static void art_room_join(image_t *im, float u, const room_view_t *v, double t)
{
    const float x = PANEL_X, fx = x + 56.0f, fy = 170.0f, fw = 150.0f, fh = 22.0f, k = 1.1f;

    /* 방 번호 칸: 친 번호와 깜빡이는 막대. 아직 안 쳤으면 흐린 보기("예: 12") */
    float tw = hd_text_w(v->typed, 12.0f * k);
    text(im, u, x, fy + 6.2f, "방 번호", dim, 0.8f, 1.0f);
    hd_rrect(im, fx * u, fy * u, fw * u, fh * u, 5.0f * u, v->editing ? dim : key, 1.0f);
    hd_rrect(im, (fx + 1.3f) * u, (fy + 1.3f) * u, (fw - 2.6f) * u, (fh - 2.6f) * u, 4.0f * u, hd_rgb(12, 14, 26), 1.0f);
    if (v->typed[0]) text(im, u, fx + 8.0f, fy + 7.0f, v->typed, ink, k, 1.0f);
    else text(im, u, fx + 14.0f, fy + 5.9f, "예: 12", dim, 0.85f, 1.0f);   /* 막대(x fx+9)와 붙지 않게 */
    if (!v->editing && ((int)(t * 4.0) & 1) == 0) hd_rect(im, (fx + 9.0f + tw) * u, (fy + 4.0f) * u, 1.6f * u, 14.0f * u, key, 1.0f);

    /* 찾은 방: 고른 줄은 입장 화면처럼 옅은 바탕과 왼쪽의 노란 막대(이름을 고치는 중에는 바탕만).
     * 줄마다 이름(넘치면 줄인다), 주소, 사람 수, 상태(로비, 게임 중, 버전이 달라 못 들어감) */
    int n = v->n_found < 0 ? 0 : (v->n_found > ROOM_FOUND ? ROOM_FOUND : v->n_found);
    float y = 204.0f;
    if (n == 0) text(im, u, x, y, "아직 보이는 방이 없어요", dim, 0.8f, 1.0f);
    for (int i = 0; i < n; i++, y += 17.0f) {
        const room_found_t *f = &v->found[i];
        char host[64], seats[16];
        if (i == v->sel) {
            hd_rrect(im, (x - 10.0f) * u, (y - 4.0f) * u, 335.0f * u, 17.6f * u, 5.0f * u, hd_rgb(26, 32, 56), 1.0f);
            if (!v->editing) hd_rrect(im, (x - 10.0f) * u, (y - 4.0f) * u, 3.0f * u, 17.6f * u, 1.5f * u, key, 1.0f);
        }
        art_fit(host, sizeof host, f->host, 0.8f, 100.0f);
        line_text(im, u, x, y, host, ink, 0.8f);
        line_text(im, u, x + 108.0f, y, f->ip, dim, 0.75f);
        snprintf(seats, sizeof seats, "%d명", f->n_seats);
        text(im, u, x + 190.0f, y, seats, soft, 0.8f, 1.0f);
        text(im, u, x + 226.0f, y, !f->ok ? "버전 다름" : (f->lobby ? "로비" : "게임 중"), !f->ok ? warn : (f->lobby ? good : dim), 0.8f, 1.0f);
    }
    art_say(im, u, 292.0f, v->say, v->note);
}

void art_room(image_t *im, const room_view_t *v, double t)
{
    int host = v->mode == ROOM_HOST;
    float u = art_scene(im, host ? BG_ROOM : BG_FOREST, t);
    if (u <= 0.0f) return;
    art_head(im, u, host ? "HOST" : "JOIN");
    if (v->editing || v->name[0]) art_name(im, u, v->editing ? v->edit : v->name, v->editing, t);
    if (host) art_room_host(im, u, v, t);
    else art_room_join(im, u, v, t);

    /* 맨 아래 키 안내. 이름을 고치는 중이면 정하기만. 방 만들기는 열렸으면 들어가기와 이름, 안 됐으면 다시.
     * 방 참가는 들어가기와 이름 */
    art_key_t k[3];
    int n = 0;
    if (v->editing) {
        k[n++] = (art_key_t){ "ENTER", "정하기" };
    } else {
        if (!host || v->step == RH_READY) {
            k[n++] = (art_key_t){ "ENTER", "들어가기" };
            k[n++] = (art_key_t){ "N", "이름" };
        } else if (v->step == RH_FAIL) {
            k[n++] = (art_key_t){ "ENTER", "다시" };
        }
        k[n++] = (art_key_t){ "Q", "돌아가기" };
    }
    art_keys(im, u, PANEL_X, 372.0f, k, n);
}

/* ---- 설정 ---- */
/* 꼬리표 줄 아래(y 172)부터 네 줄을 46마다: 줄의 이름과 값(0.9배), 그 아래 17에 한 줄 설명(0.75배). 마지막 설명이
 * y 327쯤에서 끝나고 맨 아래(y 372)에 키 안내. 값은 이름의 120 오른쪽부터. 고른 줄은 입장 화면처럼 옅은 바탕과 왼쪽의
 * 노란 막대(이름을 고치는 중에는 바탕만). 마우스 감도(9칸)와 고개 감도(16칸)의 막대는 같은 너비(132)라 숫자가 한 줄에 선다 */
#define PF_Y     172.0f
#define PF_PITCH 46.0f
#define PF_VAL   120.0f
#define PF_BAR_W 132.0f

/* 단계를 칸으로: n칸 가운데 앞의 k칸을 채운다. 빈 칸은 흐린 테두리만. (x, y)는 첫 칸의 왼쪽 위, 높이 10 */
static void art_cells(image_t *im, float u, float x, float y, int n, int k, float gap, rgb_t on)
{
    const float w = (PF_BAR_W - gap * (float)(n - 1)) / (float)n, h = 10.0f;
    for (int i = 0; i < n; i++, x += w + gap) {
        if (i < k) hd_rrect(im, x * u, y * u, w * u, h * u, 1.5f * u, on, 1.0f);
        else hd_rrect_stroke(im, x * u, y * u, w * u, h * u, 1.5f * u, 1.1f * u, dim, 1.0f);
    }
}

/* 끔과 켬: 고른 쪽은 채운 알약에 어두운 글자, 아닌 쪽은 흐린 테두리와 흐린 글자. 끔이 왼쪽(왼쪽 키), 켬이 오른쪽이다 */
static void art_switch(image_t *im, float u, float x, float y, int on, int sel)
{
    static const char *const word[2] = { "끔", "켬" };
    const float w = 34.0f, h = 18.0f;
    for (int i = 0; i < 2; i++, x += w + 6.0f) {
        if (i == on) hd_rrect(im, x * u, (y - 3.5f) * u, w * u, h * u, 9.0f * u, i ? good : (sel ? soft : dim), 1.0f);
        else hd_rrect_stroke(im, x * u, (y - 3.5f) * u, w * u, h * u, 9.0f * u, 1.1f * u, dim, 1.0f);
        text(im, u, x + (w - 10.8f) * 0.5f, y, word[i], i == on ? hd_rgb(20, 20, 30) : dim, 0.9f, 1.0f);
    }
}

void art_prefs(image_t *im, const prefs_view_t *v, double t)
{
    static const char *const label[PREFS_ROWS] = { "이름", "마우스 감도", "고개로 움직이기", "고개 감도" };
    float u = art_scene(im, BG_AURORA, t);
    if (u <= 0.0f) return;
    const float x = PANEL_X, vx = x + PF_VAL, nx = vx + PF_BAR_W + 12.0f;
    art_head(im, u, "SETTINGS");
    for (int i = 0; i < PREFS_ROWS; i++) {
        float y = PF_Y + PF_PITCH * (float)i;
        int sel = i == v->sel;
        char num[16];
        if (sel) {
            hd_rrect(im, (x - 10.0f) * u, (y - 7.0f) * u, 340.0f * u, 38.0f * u, 6.0f * u, hd_rgb(26, 32, 56), 1.0f);
            if (!v->editing) hd_rrect(im, (x - 10.0f) * u, (y - 7.0f) * u, 3.0f * u, 38.0f * u, 1.5f * u, key, 1.0f);
        }
        text(im, u, x, y, label[i], sel ? ink : soft, 0.9f, 1.0f);
        text(im, u, x, y + 17.0f, v->about[i], i == PREFS_NAME && v->about_warn ? warn : (sel ? soft : dim), 0.75f, 1.0f);
        rgb_t on = sel ? key : soft;
        switch (i) {
        case PREFS_NAME:
            if (v->editing) {                        /* 입장 화면과 방 화면의 이름 칸과 같은 노란 테두리 칸과 깜빡이는 막대 */
                float w = hd_text_w(v->edit, 12.0f * 0.9f), bw = w + 14.0f < 64.0f ? 64.0f : w + 14.0f;
                hd_rrect(im, (vx - 6.0f) * u, (y - 4.5f) * u, bw * u, 19.6f * u, 4.0f * u, key, 1.0f);
                hd_rrect(im, (vx - 4.8f) * u, (y - 3.3f) * u, (bw - 2.4f) * u, 17.2f * u, 3.0f * u, hd_rgb(26, 32, 56), 1.0f);
                if (((int)(t * 4.0) & 1) == 0) hd_rect(im, (vx + w + 1.5f) * u, (y - 1.0f) * u, 1.6f * u, 12.6f * u, key, 1.0f);
                line_text(im, u, vx, y, v->edit, ink, 0.9f);
            } else {
                line_text(im, u, vx, y, v->name[0] ? v->name : "없음", v->name[0] ? ink : dim, 0.9f);
            }
            break;
        case PREFS_MOUSE:
            art_cells(im, u, vx, y + 0.5f, PREFS_MOUSE_MAX, v->mouse, 3.0f, on);
            snprintf(num, sizeof num, "%d", v->mouse);
            line_text(im, u, nx, y, num, ink, 0.9f);
            break;
        case PREFS_HEADKEYS:
            art_switch(im, u, vx, y, v->head_keys != 0, sel);
            break;
        case PREFS_HEADGAIN:
            art_cells(im, u, vx, y + 0.5f, v->gain_steps, v->gain_step, 2.0f, on);
            snprintf(num, sizeof num, "%.1f배", v->gain);
            text(im, u, nx, y, num, ink, 0.9f, 1.0f);
            break;
        }
    }

    /* 맨 아래 키 안내. 이름을 고치는 중이면 정하기와 그만두기. 아니면 줄 고르기, 그 줄에서 하는 일, 돌아가기 */
    art_key_t k[3];
    int n = 0;
    if (v->editing) {
        k[n++] = (art_key_t){ "ENTER", "정하기" };
        k[n++] = (art_key_t){ "ESC", "그만두기" };
    } else {
        k[n++] = (art_key_t){ "W S", "고르기" };
        k[n++] = v->sel == PREFS_NAME ? (art_key_t){ "ENTER", "고치기" } : (art_key_t){ "A D", "바꾸기" };
        k[n++] = (art_key_t){ "Q", "돌아가기" };
    }
    art_keys(im, u, PANEL_X, 372.0f, k, n);
}

/* 랭킹의 배경: 오로라만 화면 가득 그린다(글자는 부르는 쪽이 그 위에 그린다). 그리지 못했으면 0 */
int art_backdrop(image_t *im, double t)
{
    return art_draw(im, BG_AURORA, t, 0) > 0.0f;
}
