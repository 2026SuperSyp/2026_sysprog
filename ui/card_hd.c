/* 미니게임 앞의 규칙 설명(픽셀 그림). 글자 칸으로 보낼 때는 core/scenes.c의 scene_card가 그린다.
 *
 * 읽는 차례대로 놓는다: 할 일 한 마디(가장 크게) → 목표와 피할 것과 보너스 → 누를 키 → 누가 준비했는지.
 *   위 띠        왼쪽에 게임 이름(흐리게), 오른쪽에 몇째 판인지
 *   왼쪽         할 일 한 마디(노랑, 그림 높이의 15.5%), 그 밑에 규칙 세 줄. 줄 앞의 표시(초록 동그라미에 체크, 빨간 X,
 *                노란 느낌표)는 왼쪽 여백에 내어 건다. [ ]로 싼 낱말은 목표 줄에서 초록, 피할 것 줄에서 빨강
 *   오른쪽       키보드의 생김새대로 놓은 자판: W 밑에 A S D, D 오른쪽에 F. 이 게임이 쓰는 키만 밝고(노란 테두리),
 *                안 쓰는 키는 바탕보다 조금 밝은 그림자로만 둔다(F는 쓸 때만 그린다). 키마다 하는 일을 비어 있는 바깥쪽에
 *                적는다: W는 위, 아래 줄의 키는 밑. A와 D가 한 묶음이면 두 키를 잇는 막대 밑에, S가 따로 하는 일이 있어
 *                막대 안에 들어가게 되면 A의 왼쪽과 D의 오른쪽에. 밝은 키는 1초에 하나씩 차례로 눌러 보이고, 사람이
 *                실제로 누르고 있는 키가 있으면 그 키를 눌린 모양으로 보여 준다
 *   아래 줄      자리 셋과 초파리. 준비한 자리는 그 사람의 색으로 칠해지고, 아직인 자리는 어둡다. 내 자리는 노란 테두리
 *                이고, 내가 아직이면 SPACE 자판이 1초에 한 번 밝아진다. 그 위 왼쪽에 시프봇이 서 있다
 * 자리는 1440x804 그림으로 본 픽셀로 적고 그림의 크기에 맞춰 늘린다. 그림은 정수배로만 키운다. */
#include "ui/hd.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PI_F 3.14159265f
static inline float sat(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
static inline float smooth01(float t) { t = sat(t); return t * t * (3.0f - 2.0f * t); }

static const rgb_t BG0 = { 10, 11, 16 }, BG1 = { 16, 19, 31 }, INK = { 245, 241, 232 }, DIMC = { 138, 144, 166 }, ACC = { 255, 194, 26 },
                   RED = { 224, 38, 60 }, OK = { 110, 220, 150 }, DARK = { 10, 11, 16 }, PANEL = { 20, 24, 39 }, FACE = { 27, 32, 50 };
static const rgb_t SEATC[3] = { { 70, 200, 220 }, { 60, 180, 75 }, { 245, 130, 180 } };     /* 참가자 색(보스전과 같다) */

/* 지금 그리는 그림: 1440x804로 본 단위 하나의 픽셀 수(K), 그림의 높이(H) */
static float K, H;
#define HY(f) ((f) * H)
#define LM (0.07f * 1440.0f * K)                 /* 왼쪽, 오른쪽 여백 */
#define RM (0.93f * 1440.0f * K)

/* 영문과 숫자만 있는 글은 한글과 같은 크기로 보이게 칸을 키운다(윤곽선 글꼴에서 영문 대문자는 칸의 55% 높이다) */
static inline float ascii_cell(float cell) { return cell * 1.38f; }
static int is_ascii(const char *s) { for (; *s; s++) if ((unsigned char)*s >= 128) return 0; return 1; }
static void tx(image_t *im, float x, float y, const char *s, rgb_t c, float cell, float a) { hd_text(im, x, y, s, c, cell, a); }

/* 한글과 영문, 숫자가 섞인 글. 영문과 숫자 조각만 칸을 키우고 한글의 가운데 높이에 맞춘다(그대로 쓰면 "보스전 2페이즈"의
 * 2가 아래첨자처럼 작게 보인다). 빈칸은 앞 조각에 붙인다. y는 한글 칸의 위. 너비를 돌려준다. im이 NULL이면 재기만 한다 */
static float mixed(image_t *im, float x, float y, const char *s, rgb_t c, float cell, float a)
{
    char seg[96];
    float x0 = x, ac = ascii_cell(cell);
    while (*s) {
        int ascii = (unsigned char)*s < 128 && *s != ' ';
        size_t n = 0;
        while (*s && (*s == ' ' || ((unsigned char)*s < 128) == ascii) && n < sizeof seg - 1) seg[n++] = *s++;
        seg[n] = '\0';
        float sc = ascii ? ac : cell;
        if (im) tx(im, x, ascii ? y + cell * 0.5f - ac * 0.31f : y, seg, c, sc, a);
        x += hd_text_w(seg, sc);
    }
    return x - x0;
}

/* ---- 규칙 줄 ---- */
/* 여백에 내어 거는 표시. (cx, cy)가 가운데, d가 지름 */
static void mark(image_t *im, char kind, float cx, float cy, float d)
{
    float r = d * 0.5f;
    if (kind == '+') {                                   /* 목표: 초록 동그라미 안에 체크 */
        float p[6] = { cx - 0.42f * r, cy + 0.02f * r, cx - 0.10f * r, cy + 0.34f * r, cx + 0.46f * r, cy - 0.30f * r };
        hd_ellipse(im, cx, cy, r, r, OK, 1.0f);
        hd_polyline(im, p, 3, d * 0.13f, DARK, 1.0f);
    } else if (kind == '-') {                            /* 피할 것: 빨간 X */
        float q = 0.62f * r, a[4] = { cx - q, cy - q, cx + q, cy + q }, b[4] = { cx - q, cy + q, cx + q, cy - q };
        hd_polyline(im, a, 2, d * 0.17f, RED, 1.0f);
        hd_polyline(im, b, 2, d * 0.17f, RED, 1.0f);
    } else {                                             /* 보너스: 노란 느낌표 */
        hd_capsule(im, cx, cy - 0.78f * r, cx, cy + 0.22f * r, d * 0.10f, d * 0.065f, ACC, 1.0f);
        hd_ellipse(im, cx, cy + 0.68f * r, d * 0.085f, d * 0.085f, ACC, 1.0f);
    }
}

/* 규칙 한 줄. [ ]로 싼 낱말은 hi_on이면 hi 색으로(괄호는 그리지 않는다) */
static void rule_line(image_t *im, float x, float y, const char *s, rgb_t ink, float ink_a, rgb_t hi, int hi_on, float cell)
{
    char seg[128];
    int on = 0, wide = !is_ascii(s);
    while (*s) {
        size_t n = 0;
        while (*s && *s != '[' && *s != ']' && n < sizeof seg - 1) seg[n++] = *s++;
        seg[n] = '\0';
        if (n) {
            float dy = wide && is_ascii(seg) ? cell * 3.0f / 12.0f : 0.0f;    /* 한글 줄 안의 영문 조각은 한글 가운데 높이로 */
            tx(im, x, y + dy, seg, on && hi_on ? hi : ink, cell, on && hi_on ? 1.0f : ink_a);
            x += hd_text_w(seg, cell);
        }
        if (*s == '[') on = 1;
        else if (*s == ']') on = 0;
        if (*s) s++;
    }
}

/* ---- 자판 ---- */
enum { K_W, K_A, K_S, K_D, K_F, K_SPACE, K_N };
static const char *const KNAME[K_N] = { "W", "A", "S", "D", "F", "SPACE" };
typedef struct { float x, y, w, h; } box_t;

/* 자판 하나. mode 0: 그림자(안 쓰는 키), 1: 밝은 키, 2: 눌린 키(노랗게 3단위 내려앉는다) */
static void keycap(image_t *im, box_t b, const char *label, int mode, float cell, float r)
{
    float lc = ascii_cell(cell), tw = hd_text_w(label, lc);
    if (mode == 0) {
        hd_rrect(im, b.x, b.y, b.w, b.h, r, hd_rgb(21, 24, 35), 1.0f);
        tx(im, b.x + (b.w - tw) * 0.5f, b.y + b.h * 0.5f - lc * 0.31f, label, INK, lc, 0.18f);
        return;
    }
    float dy = mode == 2 ? 3.0f * K : 0.0f;
    if (mode == 1) hd_rrect(im, b.x, b.y + 4.0f * K, b.w, b.h, r, hd_rgb(12, 14, 22), 1.0f);    /* 자판의 옆면 */
    hd_rrect(im, b.x, b.y + dy, b.w, b.h, r, mode == 2 ? ACC : FACE, 1.0f);
    hd_rrect_stroke(im, b.x, b.y + dy, b.w, b.h, r, 3.0f * K, ACC, 1.0f);
    tx(im, b.x + (b.w - tw) * 0.5f, b.y + dy + b.h * 0.5f - lc * 0.31f, label, mode == 2 ? DARK : INK, lc, 1.0f);
}

static int key_index(const char *k)
{
    if (!strcmp(k, "스페이스")) return K_SPACE;
    for (int i = 0; i < K_N; i++) if (!strcmp(k, KNAME[i])) return i;
    return -1;                                           /* 마우스, 클릭: 자판으로 그리지 않는다 */
}

static int bottom_row(int k) { return k == K_A || k == K_S || k == K_D || k == K_F; }

/* 자판들과 하는 일 */
static void keys(image_t *im, const art_card_t *c, double t, float top)
{
    keycap_group_t g[KEYCAP_GROUPS];
    int ng = keycap_parse(c->controls, c->verb, g), used[K_N] = { 0 }, group_of[K_N];
    for (int k = 0; k < K_N; k++) group_of[k] = -1;
    int order[KEYCAP_GROUPS * KEYCAP_GROUP_KEYS], nl = 0, held = 0;
    for (int i = 0; i < ng; i++)
        for (int k = 0; k < g[i].n; k++) {
            int ki = key_index(g[i].key[k]);
            if (ki < 0 || used[ki]) continue;
            used[ki] = 1; group_of[ki] = i; order[nl++] = ki;
            int bit = keycap_bit(KNAME[ki]);
            if (bit >= 0 && (c->keys_down >> bit) & 1u) held = 1;
        }
    const float cap = HY(0.11f), gap = HY(0.01f), rad = HY(0.014f), lcell = HY(0.036f), kcell = HY(0.058f);
    int cols = used[K_F] ? 4 : 3;
    float cw = (float)cols * cap + (float)(cols - 1) * gap;
    int w_label = used[K_W] && group_of[K_W] >= 0 && g[group_of[K_W]].n == 1;
    float kx = 0.56f * 1440.0f * K + (0.37f * 1440.0f * K - cw) * 0.5f, ky = top + (w_label ? lcell + HY(0.014f) : HY(0.02f));
    box_t kb[K_N] = {
        [K_W] = { kx + cap + gap, ky, cap, cap },
        [K_A] = { kx, ky + cap + gap, cap, cap },
        [K_S] = { kx + cap + gap, ky + cap + gap, cap, cap },
        [K_D] = { kx + 2.0f * (cap + gap), ky + cap + gap, cap, cap },
        [K_F] = { kx + 3.0f * (cap + gap), ky + cap + gap, cap, cap },
        [K_SPACE] = { kx, ky + 2.0f * (cap + gap), 3.0f * cap + 2.0f * gap, cap * 0.8f },     /* 쓸 때만 A S D 밑에 */
    };
    /* 누르는 모습: 사람이 누르고 있는 키가 있으면 그것, 없으면 밝은 키를 1초에 하나씩 0.14초 동안 */
    int demo = -1;
    if (!held && nl > 0 && t >= 0.4) {
        double tt = t - 0.4;
        if (fmod(tt, 1.0) < 0.14) demo = order[(int)floor(tt) % nl];
    }
    for (int k = 0; k < K_N; k++) {
        if ((k == K_F || k == K_SPACE) && !used[k]) continue;
        int bit = keycap_bit(KNAME[k]), down = held ? (bit >= 0 && ((c->keys_down >> bit) & 1u)) : k == demo;
        keycap(im, kb[k], KNAME[k], used[k] ? (down ? 2 : 1) : 0, kcell, rad);
    }
    /* 하는 일: 키의 비어 있는 바깥쪽에. W는 위, 아래 줄의 키 하나는 밑. 아래 줄의 키 여럿(A D, W A S D의 A S D)은 양 끝을
     * 잇는 막대 밑에 적는데, S가 따로 하는 일이 있어 막대 안에 들어가게 되면 A의 왼쪽과 D의 오른쪽에 적는다.
     * 그 밖의 묶음("스페이스 또는 W")은 첫 키에 적는다 */
    float row_bottom = ky + 2.0f * cap + gap + 4.0f * K, line1 = row_bottom + HY(0.016f);
    int s_label = used[K_S] && group_of[K_S] >= 0 && g[group_of[K_S]].n == 1;
    for (int i = 0; i < ng; i++) {
        int k0 = -1, lo = -1, hi = -1, nb = 0;
        for (int k = 0; k < g[i].n; k++) {
            int ki = key_index(g[i].key[k]);
            if (ki < 0 || group_of[ki] != i) continue;
            if (k0 < 0) k0 = ki;
            if (!bottom_row(ki)) continue;
            nb++;
            if (lo < 0 || kb[ki].x < kb[lo].x) lo = ki;
            if (hi < 0 || kb[ki].x > kb[hi].x) hi = ki;
        }
        if (k0 < 0) continue;
        const char *what = g[i].what;
        float w = hd_text_w(what, lcell);
        if (nb >= 2 && s_label && group_of[K_S] != i) {  /* 가운데 S가 따로 하는 일이 있다: 양 바깥에 */
            float my = kb[lo].y + (cap - lcell) * 0.5f;
            tx(im, kb[lo].x - gap * 1.5f - w, my, what, ACC, lcell, 1.0f);
            tx(im, kb[hi].x + kb[hi].w + gap * 1.5f, my, what, ACC, lcell, 1.0f);
        } else if (nb >= 2) {                            /* 양 끝을 잇는 막대 밑에 */
            float ax = kb[lo].x + kb[lo].w * 0.5f, bx = kb[hi].x + kb[hi].w * 0.5f, by = row_bottom + HY(0.016f);
            float pts[8] = { ax, row_bottom + 4.0f * K, ax, by, bx, by, bx, row_bottom + 4.0f * K };
            hd_polyline(im, pts, 4, 2.5f * K, ACC, 0.6f);
            tx(im, (ax + bx - w) * 0.5f, by + HY(0.012f), what, ACC, lcell, 1.0f);
        } else if (k0 == K_W) {
            tx(im, kb[K_W].x + (cap - w) * 0.5f, kb[K_W].y - lcell - HY(0.012f), what, ACC, lcell, 1.0f);
        } else {
            float y = k0 == K_SPACE ? kb[K_SPACE].y + kb[K_SPACE].h + 4.0f * K + HY(0.016f) : line1;
            tx(im, kb[k0].x + (kb[k0].w - w) * 0.5f, y, what, ACC, lcell, 1.0f);
        }
    }
}

/* ---- 준비한 사람들 ---- */
static void check_icon(image_t *im, float cx, float cy, float s, rgb_t c)
{
    float p[6] = { cx - 0.45f * s, cy + 0.02f * s, cx - 0.12f * s, cy + 0.36f * s, cx + 0.48f * s, cy - 0.34f * s };
    hd_polyline(im, p, 3, s * 0.16f, c, 1.0f);
}

/* 작은 자판. 글자는 한글로 치면 그림 높이의 2.8%보다 작아지지 않는다. glow 0~1: 노랗게 밝아진 정도 */
static float small_cap_w(float h, const char *label) { return hd_text_w(label, ascii_cell(fmaxf(h * 0.70f, HY(0.028f)))) + h * 0.6f; }
static void small_cap(image_t *im, float x, float y, float h, const char *label, float glow, int down)
{
    float lc = ascii_cell(fmaxf(h * 0.70f, HY(0.028f))), w = small_cap_w(h, label), dy = down ? 2.0f * K : 0.0f;
    hd_rrect(im, x, y + dy, w, h, h * 0.22f, hd_mix(hd_rgb(38, 44, 64), ACC, glow), 1.0f);
    tx(im, x + (w - hd_text_w(label, lc)) * 0.5f, y + dy + h * 0.5f - lc * 0.31f, label, hd_mix(INK, DARK, smooth01(glow * 1.6f)),
       lc, 1.0f);
}

/* 자리의 이름. 영문만이면 키운 칸으로, 섞여 있으면 영문 조각만 키워서 */
static void seat_name(image_t *im, float x, float y, const char *name, rgb_t c, float cell, float a)
{
    if (is_ascii(name)) tx(im, x, y + cell * 0.02f, name, c, ascii_cell(cell), a);
    else mixed(im, x, y, name, c, cell, a);
}

static void seat_panel(image_t *im, box_t b, const art_card_seat_t *s, double t, int space_down)
{
    const float r = HY(0.016f), pad = 26.0f * K, name_cell = HY(0.040f), small = HY(0.030f);
    float sy = b.y + b.h - 20.0f * K - small;
    if (s->state == ART_SEAT_EMPTY) {
        hd_rrect(im, b.x, b.y, b.w, b.h, r, PANEL, 0.5f);
        tx(im, b.x + pad, b.y + (b.h - small) * 0.5f, "빈 자리", DIMC, small, 0.6f);
        return;
    }
    if (s->state == ART_SEAT_OUT) {                      /* 자리에 있지만 이번 판은 뛰지 않는다(보스전 2페이즈에서 쓰러진 사람) */
        hd_rrect(im, b.x, b.y, b.w, b.h, r, PANEL, 0.5f);
        seat_name(im, b.x + pad, b.y + 20.0f * K, s->name, DIMC, name_cell, 0.8f);
        tx(im, b.x + pad, sy, "관전", DIMC, small, 0.8f);
        if (s->me) hd_rrect_stroke(im, b.x - 5.0f * K, b.y - 5.0f * K, b.w + 10.0f * K, b.h + 10.0f * K, r + 5.0f * K, 3.0f * K, ACC, 0.6f);
        return;
    }
    rgb_t sc = SEATC[s->color % 3];
    float fill = s->state == ART_SEAT_READY ? s->fill : 0.0f;
    hd_rrect(im, b.x, b.y, b.w, b.h, r, PANEL, 1.0f);
    if (fill > 0.0f) {
        hd_rrect(im, b.x, b.y, fmaxf(b.w * fill, 2.0f * r), b.h, r, sc, 0.85f * fminf(1.0f, fill * 3.0f));
    } else {                                             /* 그 사람의 색: 왼쪽 가장자리의 줄 */
        hd_rrect(im, b.x, b.y, 2.0f * r, b.h, r, sc, 1.0f);
        hd_rrect(im, b.x + 4.0f * K, b.y, 2.0f * r, b.h, fminf(r, 6.0f * K), PANEL, 1.0f);
    }
    int ready = fill >= 0.5f;
    seat_name(im, b.x + pad, b.y + 20.0f * K, s->name, ready ? DARK : INK, name_cell, 1.0f);
    if (ready) {
        check_icon(im, b.x + pad + small * 0.45f, sy + small * 0.5f, small, DARK);
        tx(im, b.x + pad + small * 1.45f, sy, "준비 완료", DARK, small, 1.0f);
    } else if (!s->me) {                                 /* 다른 사람이 아직이다: 조용히 한마디만 */
        tx(im, b.x + pad, sy, "준비 전", DIMC, small, 1.0f);
    } else {                                             /* 나: SPACE 자판이 1초에 한 번 밝아진다. 누르는 동안은 눌린 모양 */
        float glow = space_down ? 1.0f : 0.5f - 0.5f * cosf((float)t * 2.0f * PI_F);
        glow = floorf(glow * 8.0f + 0.5f) / 8.0f;        /* 여덟 단계: 장마다 조금씩 달라져 다시 보내는 일을 줄인다 */
        float kh = small * 1.3f;
        small_cap(im, b.x + pad, sy + (small - kh) * 0.5f, kh, "SPACE", glow, space_down);
        tx(im, b.x + pad + small_cap_w(kh, "SPACE") + 12.0f * K, sy, "준비", INK, small, 0.9f);
    }
    if (s->me) hd_rrect_stroke(im, b.x - 5.0f * K, b.y - 5.0f * K, b.w + 10.0f * K, b.h + 10.0f * K, r + 5.0f * K, 3.0f * K, ACC, 1.0f);
}

/* 그림(.spr)을 정수배로 */
static void sprite(image_t *im, const char *name, int frame, int x, int y, int scale)
{
    int w = 0, h = 0;
    const color_t *px = ui_sprite_pixels(ui_sprite_load(name), frame, &w, &h);
    if (!px) return;
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++)
            if (px[j * w + i] != C_NONE)
                hd_rect(im, (float)(x + i * scale), (float)(y + j * scale), (float)scale, (float)scale, hd_color(px[j * w + i]), 1.0f);
}

static void sprite_size(const char *name, int *w, int *h)
{
    *w = *h = 0;
    ui_sprite_pixels(ui_sprite_load(name), 0, w, h);
}

/* 초파리의 자리: 언제나 준비한 것으로 빨갛게. 작은 초파리 그림은 어두운 원 위에 놓아 빨간 칸에서도 눈과 날개가 보인다 */
static void fly_panel(image_t *im, box_t b)
{
    const float r = HY(0.016f), small = HY(0.030f);
    hd_rrect(im, b.x, b.y, b.w, b.h, r, RED, 0.85f);
    int sw, sh, sc = (int)lroundf(4.0f * K);
    sprite_size("fly_idle", &sw, &sh);
    if (sc < 1) sc = 1;
    sw *= sc; sh *= sc;
    float lw = hd_text_w("초파리", small), dr = (float)sw * 0.62f, total = 2.0f * dr + 14.0f * K + lw;
    float x = b.x + (b.w - total) * 0.5f, cy = b.y + b.h * 0.5f;
    hd_ellipse(im, x + dr, cy, dr, dr, hd_rgb(28, 8, 14), 1.0f);
    sprite(im, "fly_idle", 0, (int)(x + dr - (float)sw * 0.5f), (int)(cy - (float)sh * 0.5f), sc);
    tx(im, x + 2.0f * dr + 14.0f * K, cy - small * 0.5f, "초파리", DARK, small, 1.0f);
}

/* 바탕(위에서 아래로 조금 밝아지는 그러데이션). 그림 크기가 바뀔 때만 그려 두고 장마다 그대로 옮긴다. 그림 전체를
 * 섞어 칠하는 것이 규칙 설명 한 장을 그리는 시간의 2/3쯤이었다(2400x1340에서 7ms) */
static void background(image_t *im)
{
    static uint8_t *bg;
    static int bg_w, bg_h;
    size_t n = (size_t)im->w * (size_t)im->h * 3;
    if (bg && bg_w == im->w && bg_h == im->h) { memcpy(im->px, bg, n); return; }
    hd_vgrad(im, 0.0f, 0.0f, (float)im->w, (float)im->h, 0.0f, BG0, BG1, 1.0f);
    uint8_t *p = realloc(bg, n);
    if (!p) return;                                      /* 다음 장에 다시 해 본다. 이번 장은 이미 칠했다 */
    memcpy(p, im->px, n);
    bg = p; bg_w = im->w; bg_h = im->h;
}

int art_card(image_t *im, const art_card_t *c, double t)
{
    if (!im || im->w < 480) return 0;                    /* 이보다 작으면 글자가 읽히지 않는다. 캔버스로 그린 것을 쓴다 */
    K = (float)im->w / 1440.0f;
    H = (float)im->h;
    background(im);

    /* 위 띠: 게임 이름과 몇째 판(보스전 2페이즈이면 그렇다고) */
    const float tcell = HY(0.045f);
    tx(im, LM - tcell * 0.07f, HY(0.05f), c->title ? c->title : "", INK, tcell, 0.55f);
    char rnd[32];
    if (c->phase2) snprintf(rnd, sizeof rnd, "보스전 2페이즈");
    else snprintf(rnd, sizeof rnd, "%d / %d", c->round, c->n_rounds);
    mixed(im, RM - mixed(NULL, 0.0f, 0.0f, rnd, DIMC, tcell, 1.0f), HY(0.05f), rnd, DIMC, tcell, 1.0f);

    /* 할 일 한 마디, 그 밑에 규칙 세 줄(+ 목표, - 피할 것, ! 보너스) */
    const float vcell = HY(0.155f), vtop = HY(0.145f);
    tx(im, LM - vcell * 0.07f, vtop, c->verb ? c->verb : "", ACC, vcell, 1.0f);
    float y = vtop + vcell + HY(0.035f);
    for (const char *p = c->rule ? c->rule : ""; *p;) {
        char line[128];
        size_t len = strcspn(p, "\n");
        snprintf(line, sizeof line, "%.*s", (int)(len < sizeof line - 1 ? len : sizeof line - 1), p);
        p += len;
        if (*p == '\n') p++;
        char kind = line[0];
        int marked = (kind == '+' || kind == '-' || kind == '!') && line[1] == ' ';
        const char *s = marked ? line + 2 : line;
        if (!marked) kind = '!';
        float cell = kind == '+' ? HY(0.050f) : (kind == '-' ? HY(0.039f) : HY(0.036f)), d = cell * 0.60f;
        if (marked) mark(im, kind, LM - 14.0f * K - d * 0.5f, y + cell * 0.5f, d);
        rule_line(im, LM - cell * 0.07f, y, s, kind == '!' ? DIMC : INK, kind == '-' ? 0.85f : 1.0f, kind == '+' ? OK : RED,
                  kind != '!', cell);
        y += cell + HY(kind == '+' ? 0.032f : 0.024f);
    }

    keys(im, c, t, vtop);

    /* 아래 줄: 자리 셋과 초파리, 그 위 왼쪽에 시프봇 */
    const float ry = HY(0.715f), rh = HY(0.15f), gp = 16.0f * K;
    float pw = (RM - LM - 3.0f * gp) / 3.62f, fw = pw * 0.62f;
    int space_bit = keycap_bit("SPACE"), space_down = space_bit >= 0 && ((c->keys_down >> space_bit) & 1u);
    for (int i = 0; i < 3; i++) seat_panel(im, (box_t){ LM + (float)i * (pw + gp), ry, pw, rh }, &c->seat[i], t, space_down);
    fly_panel(im, (box_t){ LM + 3.0f * (pw + gp), ry, fw, rh });
    int cw, ch, ms = (int)lroundf(3.0f * K), frames = ui_sprite_frames(ui_sprite_load("sipbot_idle"));
    sprite_size("sipbot_idle", &cw, &ch);
    if (ms < 1) ms = 1;
    sprite(im, "sipbot_idle", frames > 0 ? (int)(t / 0.3) % frames : 0, (int)LM, (int)(ry - 6.0f * K) - ch * ms, ms);
    return 1;
}
