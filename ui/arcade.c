/* 미니게임 진행 화면과 판정 화면의 픽셀 조각. 설명은 ui/arcade.h에 있다.
 *
 * 모양은 2026-12-16~17에 일본 아케이드 파티 게임들의 실제 화면을 보고 뽑은 원리를 따른다(팀장 결정 12/17):
 * 어두운 게임 칸을 굵은 색 틀과 흰 안쪽 테로 두르고, 큰 숫자와 큰 한마디는 윤곽선과 아래로 떨어진 그림자를 준 픽셀 글자로,
 * 작은 안내는 또렷한 매끈한 글자로(그 게임들도 그렇게 나눈다).
 * 한 점에서 사방으로 퍼지는 무늬(햇살, 별 폭발, 사방으로 뻗는 불꽃)와 특정 문화의 전통 문양은 쓰지 않는다. */
#include "ui/arcade.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- 격자 ---- */
int px_scale(int img_w)
{
    int n = img_w / SCREEN_W, s = n * 5 / 6;
    return s < 1 ? 1 : s;
}

px_t px_begin(image_t *im)
{
    px_t p = { im, px_scale(im->w), 0, 0 };
    p.ox = (im->w - PX_GW * p.s) / 2;
    p.oy = (im->h - PX_GH * p.s) / 2;
    return p;
}

void px_bounds(const px_t *p, int *x0, int *y0, int *w, int *h)
{
    *x0 = -(p->ox / p->s) - 1;
    *y0 = -(p->oy / p->s) - 1;
    *w = p->im->w / p->s + 3;
    *h = p->im->h / p->s + 3;
}

/* 격자 칸은 늘 정수 픽셀이라 섞을 일이 없다: 바로 칠한다 */
void px_rect(px_t *p, int x, int y, int w, int h, rgb_t c)
{
    if (w <= 0 || h <= 0) return;
    int x0 = p->ox + x * p->s, y0 = p->oy + y * p->s, x1 = x0 + w * p->s, y1 = y0 + h * p->s;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > p->im->w) x1 = p->im->w;
    if (y1 > p->im->h) y1 = p->im->h;
    for (int yy = y0; yy < y1; yy++) {
        uint8_t *q = p->im->px + ((size_t)yy * (size_t)p->im->w + (size_t)x0) * 3;
        for (int xx = x0; xx < x1; xx++, q += 3) { q[0] = c.r; q[1] = c.g; q[2] = c.b; }
    }
}

void px_blend(px_t *p, int x, int y, int w, int h, rgb_t c, float a)
{
    if (w <= 0 || h <= 0) return;
    int x0 = p->ox + x * p->s, y0 = p->oy + y * p->s, x1 = x0 + w * p->s, y1 = y0 + h * p->s;
    for (int yy = y0 < 0 ? 0 : y0; yy < y1 && yy < p->im->h; yy++)
        for (int xx = x0 < 0 ? 0 : x0; xx < x1 && xx < p->im->w; xx++) hd_blend(p->im, xx, yy, c, a);
}

static rgb_t lighten(rgb_t c, float k) { return hd_mix(c, (rgb_t){ 255, 255, 255 }, k); }
static rgb_t darken(rgb_t c, float k) { return hd_mix(c, (rgb_t){ 0, 0, 0 }, k); }

/* ---- 꾸민 픽셀 글자: 작업 판(mask)에 몸통을 찍고 윤곽선과 그림자를 만든다 ---- */
#define MW 480
#define MH 40
#define PAD 4
static uint8_t body[MW * MH], tmp[MW * MH], ring[MW * MH];
static int used_w;                                   /* 작업 판에서 쓰인 너비(이 오른쪽은 비어 있다) */

static void dilate(const uint8_t *src, uint8_t *dst, int r)
{
    int lim = used_w + 2 * PAD < MW ? used_w + 2 * PAD : MW;
    memset(dst, 0, MW * MH);
    for (int y = 0; y < MH; y++)
        for (int x = 0; x < lim; x++) {
            if (!src[y * MW + x]) continue;
            for (int dy = -r; dy <= r; dy++)
                for (int dx = -r; dx <= r; dx++) {
                    int xx = x + dx, yy = y + dy;
                    if (xx >= 0 && yy >= 0 && xx < MW && yy < MH) dst[yy * MW + xx] = 1;
                }
        }
}

static void put(px_t *p, int ox, int oy, const uint8_t *m, rgb_t c)
{
    int lim = used_w + 2 * PAD < MW ? used_w + 2 * PAD : MW;
    for (int y = 0; y < MH; y++)
        for (int x = 0; x < lim; x++)
            if (m[y * MW + x]) px_dot(p, ox + x, oy + y, c);
}

/* 몸통이 찍혀 있을 때 꾸며서 놓는다. top, h는 몸통의 위와 높이(두 색의 경계) */
static void dress(px_t *p, int ox, int oy, int top, int h, const pf_ink_t *k)
{
    if (k->outline > 0) dilate(body, ring, k->outline); else memcpy(ring, body, sizeof ring);
    if (k->sdy) put(p, ox, oy + k->sdy, ring, k->shadow);          /* 그림자는 아래로만 */
    if (k->outline > 0) put(p, ox, oy, ring, k->line);
    int lim = used_w + 2 * PAD < MW ? used_w + 2 * PAD : MW;
    for (int y = 0; y < MH; y++)
        for (int x = 0; x < lim; x++)
            if (body[y * MW + x]) px_dot(p, ox + x, oy + y, y < top + (h + 1) / 2 ? k->fill : k->fill2);
}

int px_text(px_t *p, int x, int y, const char *s, const pf_ink_t *k)
{
    memset(body, 0, sizeof body);
    used_w = pf_mask(body, MW, MH, PAD, PAD, s);
    int w = used_w + 2 * k->outline;
    if (p) dress(p, x - PAD + k->outline, y - PAD, PAD, pf_cap(), k);
    return w;
}

int px_text_c(px_t *p, int cx, int y, const char *s, const pf_ink_t *k)
{
    int w = px_text(NULL, 0, 0, s, k);
    return px_text(p, cx - w / 2, y, s, k);
}

/* ---- 큰 숫자: 9x13, 획 3칸 ---- */
static const char *const BIG[15][13] = {
    { ".#######.", "#########", "###...###", "###...###", "###...###", "###...###", "###...###", "###...###", "###...###", "###...###", "###...###", "#########", ".#######." },
    { "..####...", ".#####...", "######...", "..####...", "..####...", "..####...", "..####...", "..####...", "..####...", "..####...", "..####...", "#########", "#########" },
    { ".#######.", "#########", "###...###", "......###", "......###", ".#######.", "########.", "###......", "###......", "###......", "###......", "#########", "#########" },
    { ".#######.", "#########", "###...###", "......###", "......###", "..######.", "..######.", "......###", "......###", "###...###", "###...###", "#########", ".#######." },
    { "###...###", "###...###", "###...###", "###...###", "###...###", "#########", "#########", "......###", "......###", "......###", "......###", "......###", "......###" },
    { "#########", "#########", "###......", "###......", "###......", "########.", "#########", "......###", "......###", "###...###", "###...###", "#########", ".#######." },
    { ".#######.", "#########", "###......", "###......", "###......", "########.", "#########", "###...###", "###...###", "###...###", "###...###", "#########", ".#######." },
    { "#########", "#########", "###...###", "......###", ".....###.", ".....###.", "....###..", "....###..", "...###...", "...###...", "...###...", "...###...", "...###..." },
    { ".#######.", "#########", "###...###", "###...###", "###...###", ".#######.", ".#######.", "###...###", "###...###", "###...###", "###...###", "#########", ".#######." },
    { ".#######.", "#########", "###...###", "###...###", "###...###", "#########", ".########", "......###", "......###", "......###", "###...###", "#########", ".#######." },
    { ".........", ".........", "...###...", "...###...", "...###...", "#########", "#########", "#########", "...###...", "...###...", "...###...", ".........", "........." },   /* + */
    { ".........", ".........", ".........", ".........", ".........", "#########", "#########", "#########", ".........", ".........", ".........", ".........", "........." },   /* - */
    { "......###", "......###", ".....###.", ".....###.", "....###..", "....###..", "...###...", "...###...", "..###....", "..###....", ".###.....", ".###.....", "###......" },   /* / */
    { "...", "...", "###", "###", "###", "...", "...", "...", "###", "###", "###", "...", "..." },                                                                                  /* : */
    { "...", "...", "...", "...", "...", "...", "...", "...", "...", "...", "###", "###", "###" },                                                                                  /* . */
};

static int big_index(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    switch (c) { case '+': return 10; case '-': return 11; case '/': return 12; case ':': return 13; case '.': return 14; default: return -1; }
}

static int num_mask(const char *s)
{
    memset(body, 0, sizeof body);
    int x = PAD;
    for (; *s; s++) {
        int i = big_index(*s);
        if (*s == ' ') { x += 4; continue; }
        if (i < 0) continue;
        int w = (int)strlen(BIG[i][0]);
        for (int r = 0; r < PX_NUM_H; r++)
            for (int c = 0; c < w && x + c < MW; c++)
                if (BIG[i][r][c] == '#') body[(PAD + r) * MW + x + c] = 1;
        x += w + 1;
    }
    used_w = x - 1 - PAD;
    return used_w;
}

int px_num(px_t *p, int x, int y, const char *s, const pf_ink_t *k)
{
    int w = num_mask(s) + 2 * k->outline;
    if (p) dress(p, x - PAD + k->outline, y - PAD, PAD, PX_NUM_H, k);
    return w;
}

int px_num_r(px_t *p, int xr, int y, const char *s, const pf_ink_t *k)
{
    int w = px_num(NULL, 0, 0, s, k);
    return px_num(p, xr - w + 1, y, s, k);
}

int px_num_c(px_t *p, int cx, int y, const char *s, const pf_ink_t *k)
{
    int w = px_num(NULL, 0, 0, s, k);
    return px_num(p, cx - w / 2, y, s, k);
}

/* 작업 판의 몸통(왼쪽 위가 PAD, PAD)을 가로세로 두 배로 키운다 */
static void body_x2(void)
{
    memset(tmp, 0, sizeof tmp);
    for (int y = PAD; y < MH; y++)
        for (int x = PAD; x < MW; x++)
            tmp[y * MW + x] = body[(PAD + (y - PAD) / 2) * MW + PAD + (x - PAD) / 2];
    memcpy(body, tmp, sizeof body);
    used_w *= 2;
}

int px_text_x2(px_t *p, int cx, int y, const char *s, const pf_ink_t *k)
{
    memset(body, 0, sizeof body);
    used_w = pf_mask(body, MW, MH, PAD, PAD, s);
    body_x2();
    int w = used_w + 2 * k->outline;
    if (p) dress(p, cx - w / 2 - PAD + k->outline, y - PAD, PAD, 2 * pf_cap(), k);
    return w;
}

int px_text_scaled(px_t *p, int cx, int y, const char *s, float scale, const pf_ink_t *k)
{
    if (scale <= 1.0f) return px_text_c(p, cx, y, s, k);
    if (scale > 3.0f) scale = 3.0f;
    memset(body, 0, sizeof body);
    int w0 = pf_mask(body, MW, MH, PAD, PAD, s), ws = (int)lroundf((float)w0 * scale);
    if (ws > MW - 2 * PAD) ws = MW - 2 * PAD;
    memset(tmp, 0, sizeof tmp);
    for (int y2 = PAD; y2 < MH; y2++) {                      /* 가장 가까운 칸을 옮긴다 */
        int sy = PAD + (int)((float)(y2 - PAD) / scale);
        if (sy >= MH) break;
        for (int x2 = PAD; x2 < PAD + ws; x2++) tmp[y2 * MW + x2] = body[sy * MW + PAD + (int)((float)(x2 - PAD) / scale)];
    }
    memcpy(body, tmp, sizeof body);
    used_w = ws;
    int w = used_w + 2 * k->outline;
    if (p) dress(p, cx - w / 2 - PAD + k->outline, y - PAD, PAD, (int)lroundf((float)pf_cap() * scale), k);
    return w;
}

int px_num_x2(px_t *p, int cx, int y, const char *s, const pf_ink_t *k)
{
    num_mask(s);
    body_x2();
    int w = used_w + 2 * k->outline;
    if (p) dress(p, cx - w / 2 - PAD + k->outline, y - PAD, PAD, 2 * PX_NUM_H, k);
    return w;
}

int px_num_big(px_t *p, int cx, int y, const char *s, int scale, const pf_ink_t *k)
{
    if (scale < 1) scale = 1;
    int nw = num_mask(s), w = nw * scale, o = k->outline;
    if (!p) return w + 2 * o;
    int x0 = cx - w / 2, lim = used_w + 2 * PAD < MW ? used_w + 2 * PAD : MW;
    for (int pass = 0; pass < 3; pass++)                    /* 그림자, 윤곽선, 몸통(위 절반 fill, 아래 절반 fill2) */
        for (int j = PAD; j < PAD + PX_NUM_H; j++)
            for (int i = PAD; i < lim; i++) {
                if (!body[j * MW + i]) continue;
                int gx = x0 + (i - PAD) * scale, gy = y + (j - PAD) * scale;
                if (pass == 0 && k->sdy) px_rect(p, gx - o, gy - o + k->sdy, scale + 2 * o, scale + 2 * o, k->shadow);
                if (pass == 1 && o) px_rect(p, gx - o, gy - o, scale + 2 * o, scale + 2 * o, k->line);
                if (pass == 2) px_rect(p, gx, gy, scale, scale, (j - PAD) * 2 < PX_NUM_H ? k->fill : k->fill2);
            }
    return w + 2 * o;
}

/* ---- 매끈한 글자: 윤곽선 글꼴(hd_text)을 실제 해상도로 ----
 * 글자 하나를 그릴 때마다 작업 그림에 흰 글자로 그려 진하기를 얻고(굵게는 가로로 밀어 한 번 더), 윤곽선은 그 진하기를
 * 사방으로 r픽셀 넓혀 만든다(가로로 넓히고 세로로 넓힌다). 진하기 둘을 적어 두고 같은 글자, 크기, 꾸밈이면 다시 쓴다:
 * 점수처럼 바뀌는 글만 새로 만든다 */
#define TX_ASCII_K 1.38f         /* 영문과 숫자 조각의 칸 배율(규칙 카드와 같다) */
#define TX_SLOTS 256             /* 적어 두는 글 수. 같은 글이 들어갈 수 있는 자리는 TX_WAYS곳이고 가장 오래 안 쓴 것을 버린다 */
#define TX_WAYS  4
#define TX_LEVELS 8              /* 진하기의 단계 수. 가장자리 색의 가짓수를 줄여 Sixel의 색 고르기를 가볍게 한다 */

typedef struct {
    uint32_t key, used;
    char s[96];
    int cell8, bold, outline;   /* 칸 크기(픽셀의 8배)와 꾸밈 */
    int w, h, pad;
    uint8_t *fa, *la;            /* 글자의 진하기, 윤곽선의 진하기 */
} tx_slot_t;
static tx_slot_t tx_cache[TX_SLOTS];
static uint32_t tx_clock;

static uint8_t tx_level(uint8_t v) { return (uint8_t)((v * (TX_LEVELS - 1) + 127) / 255 * 255 / (TX_LEVELS - 1)); }

/* 글을 영문·숫자 조각과 그 밖의 조각으로 나눠 차례로 넘긴다(빈칸은 앞 조각에 붙는다). 조각의 너비는 ui_text_w의 12분의 1 x 칸 */
typedef void (*tx_seg_fn)(const char *seg, int ascii, void *arg);
static void tx_segments(const char *s, tx_seg_fn fn, void *arg)
{
    char seg[128];
    while (*s) {
        int ascii = (unsigned char)*s < 128 && *s != ' ';
        size_t n = 0;
        while (*s && (*s == ' ' || ((unsigned char)*s < 128) == ascii) && n < sizeof seg - 4) seg[n++] = *s++;
        while (n > 0 && ((unsigned char)*s & 0xC0) == 0x80) seg[n++] = *s++;   /* 글자 하나를 가르지 않는다 */
        seg[n] = '\0';
        if (n == 0) break;
        fn(seg, ascii, arg);
    }
}

static void seg_width(const char *seg, int ascii, void *arg)
{
    float *w = arg;
    *w += (float)ui_text_w(seg) * (ascii ? TX_ASCII_K : 1.0f) / (float)UI_KFONT_W;
}

float tx_w(float size, const char *s)
{
    float w = 0.0f;
    if (s) tx_segments(s, seg_width, &w);
    return w * size;
}

typedef struct { image_t *im; float x, y, cell; } seg_draw_t;
static void seg_draw(const char *seg, int ascii, void *arg)
{
    seg_draw_t *d = arg;
    float sc = ascii ? d->cell * TX_ASCII_K : d->cell;
    hd_text(d->im, d->x, ascii ? d->y + d->cell * 0.5f - sc * 0.31f : d->y, seg, (rgb_t){ 255, 255, 255 }, sc, 1.0f);
    d->x += hd_text_w(seg, sc);
}

static uint32_t tx_hash(const char *s, int cell8, int bold, int outline)
{
    uint32_t h = 2166136261u ^ (uint32_t)cell8 * 16777619u ^ (uint32_t)(bold * 2 + outline) * 0x9e3779b9u;
    for (; *s; s++) { h ^= (uint8_t)*s; h *= 16777619u; }
    return h;
}

/* 글자의 진하기와 윤곽선의 진하기를 만들어 적어 둔 것을 준다 */
static const tx_slot_t *tx_make(const char *s, float cell, int bold, int outline)
{
    static image_t scratch;
    int cell8 = (int)(cell * 8.0f + 0.5f);
    uint32_t key = tx_hash(s, cell8, bold, outline);
    tx_slot_t *sl = NULL;
    tx_clock++;
    for (int k = 0; k < TX_WAYS; k++) {
        tx_slot_t *c = &tx_cache[(key + (uint32_t)k) % TX_SLOTS];
        if (c->fa && c->key == key && c->cell8 == cell8 && c->bold == bold && c->outline == outline && !strcmp(c->s, s)) {
            c->used = tx_clock;
            return c;
        }
        if (!sl || !c->fa || (sl->fa && c->used < sl->used)) sl = c;           /* 빈 자리, 아니면 가장 오래 안 쓴 자리 */
    }
    sl->used = tx_clock;
    int r = outline ? (int)(cell * 0.07f + 0.5f) : 0, bdx = bold ? (int)(cell / 28.0f + 0.5f) : 0;
    if (outline && r < 1) r = 1;
    if (bold && bdx < 1) bdx = 1;
    float wpx = 0.0f;
    tx_segments(s, seg_width, &wpx);
    int pad = r + 2, w = (int)(wpx * cell) + bdx + 2 * pad + 2, h = (int)(cell * 1.15f) + 2 * pad + 2;
    if (w < 1 || h < 1 || w > 4096 || h > 512) return NULL;
    size_t n = (size_t)w * (size_t)h;
    if ((size_t)scratch.w * (size_t)scratch.h < n) {
        uint8_t *px = realloc(scratch.px, n * 3);
        if (!px) return NULL;
        scratch.px = px;
    }
    scratch.w = w;
    scratch.h = h;
    memset(scratch.px, 0, n * 3);
    for (int b = 0; b <= bdx; b += bdx > 0 ? bdx : 1) {          /* 굵게: 가로로 밀어 한 번 더 */
        seg_draw_t d = { &scratch, (float)(pad + b), (float)pad, cell };
        tx_segments(s, seg_draw, &d);
        if (bdx == 0) break;
    }
    uint8_t *fa = realloc(sl->fa, n), *la = realloc(sl->la, n);
    if (!fa || !la) { free(fa ? fa : sl->fa); free(la ? la : sl->la); memset(sl, 0, sizeof *sl); return NULL; }
    for (size_t i = 0; i < n; i++) fa[i] = tx_level(scratch.px[i * 3]);
    /* 윤곽선: 가로로 r 넓히고(la에) 세로로 r 넓힌다(작업 그림의 둘째 채널을 빌려 쓴다) */
    memset(la, 0, n);
    if (r > 0) {
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                uint8_t m = 0;
                for (int dx = -r; dx <= r; dx++) {
                    int xx = x + dx;
                    if (xx >= 0 && xx < w && fa[(size_t)y * (size_t)w + (size_t)xx] > m) m = fa[(size_t)y * (size_t)w + (size_t)xx];
                }
                scratch.px[((size_t)y * (size_t)w + (size_t)x) * 3 + 1] = m;
            }
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                uint8_t m = 0;
                for (int dy = -r; dy <= r; dy++) {
                    int yy = y + dy;
                    if (yy >= 0 && yy < h) {
                        uint8_t v = scratch.px[((size_t)yy * (size_t)w + (size_t)x) * 3 + 1];
                        if (v > m) m = v;
                    }
                }
                la[(size_t)y * (size_t)w + (size_t)x] = m;
            }
    }
    sl->key = key;
    snprintf(sl->s, sizeof sl->s, "%s", s);
    sl->cell8 = cell8;
    sl->bold = bold;
    sl->outline = outline;
    sl->w = w;
    sl->h = h;
    sl->pad = pad;
    sl->fa = fa;
    sl->la = la;
    return sl;
}

float tx(px_t *p, float x, float y, float size, const char *s, const tx_ink_t *k)
{
    float w = tx_w(size, s);
    if (!p || !s || !s[0] || size <= 0.0f) return w;
    float cell = size * (float)p->s;
    const tx_slot_t *sl = tx_make(s, cell, k->bold, k->outline);
    if (!sl) return w;
    int bx = (int)floorf((float)p->ox + x * (float)p->s + 0.5f) - sl->pad, by = (int)floorf((float)p->oy + y * (float)p->s + 0.5f) - sl->pad;
    if (k->shadow && k->outline) {                       /* 그림자: 테를 아래로 밀어 먼저 깐다 */
        int sd = (int)(cell * 0.07f + 0.5f);
        if (sd < 1) sd = 1;
        for (int yy = 0; yy < sl->h; yy++)
            for (int xx = 0; xx < sl->w; xx++) {
                uint8_t v = sl->la[(size_t)yy * (size_t)sl->w + (size_t)xx];
                if (v) hd_blend(p->im, bx + xx, by + yy + sd, k->line, (float)v * (1.0f / 255.0f));
            }
    }
    for (int yy = 0; yy < sl->h; yy++)
        for (int xx = 0; xx < sl->w; xx++) {
            size_t i = (size_t)yy * (size_t)sl->w + (size_t)xx;
            if (sl->la[i]) hd_blend(p->im, bx + xx, by + yy, k->line, (float)sl->la[i] * (1.0f / 255.0f));
            if (sl->fa[i]) hd_blend(p->im, bx + xx, by + yy, k->fill, (float)sl->fa[i] * (1.0f / 255.0f));
        }
    return w;
}

float tx_c(px_t *p, float cx, float y, float size, const char *s, const tx_ink_t *k)
{
    return tx(p, cx - tx_w(size, s) * 0.5f, y, size, s, k);
}

float tx_r(px_t *p, float xr, float y, float size, const char *s, const tx_ink_t *k)
{
    return tx(p, xr - tx_w(size, s), y, size, s, k);
}

void tx_fit(float size, const char *s, float max_w, char *out, size_t cap)
{
    if (cap == 0) return;
    utf8_copy(out, cap, s ? s : "");
    if (tx_w(size, out) <= max_w) return;
    size_t len = strlen(out);                            /* 끝에서부터 한 글자씩 떼고 "…"를 붙여 본다 */
    while (len > 0) {
        do { len--; } while (len > 0 && ((unsigned char)out[len] & 0xC0) == 0x80);
        char t[96];
        snprintf(t, sizeof t, "%.*s\xE2\x80\xA6", (int)len, out);
        if (tx_w(size, t) <= max_w || len == 0) { utf8_copy(out, cap, t); return; }
    }
}

int px_tag(px_t *p, int x, int y, int h, float size, const char *s, rgb_t plate, rgb_t ink, int bold)
{
    int w = (int)ceilf(tx_w(size, s)) + 6;
    if (!p) return w;
    px_plate(p, x, y, w, h, plate, (rgb_t){ 0x1c, 0x16, 0x30 }, 0);
    tx_ink_t k = { ink, ink, bold, 0, 0 };
    tx(p, (float)x + 3.0f, (float)y + ((float)h - size) * 0.5f, size, s, &k);
    return w;
}

/* ---- 판 ---- */
void px_plate(px_t *p, int x, int y, int w, int h, rgb_t fill, rgb_t line, int lip)
{
    px_rect(p, x + 1, y, w - 2, 1, line);
    px_rect(p, x + 1, y + h - 1, w - 2, 1, line);
    px_rect(p, x, y + 1, 1, h - 2, line);
    px_rect(p, x + w - 1, y + 1, 1, h - 2, line);
    px_rect(p, x + 1, y + 1, w - 2, h - 2, fill);
    px_rect(p, x + 2, y + 1, w - 4, 1, lighten(fill, 0.35f));
    px_rect(p, x + 1, y + 2, 1, h - 3 - lip, lighten(fill, 0.18f));
    if (lip > 0) px_rect(p, x + 1, y + h - 1 - lip, w - 2, lip, darken(fill, 0.30f));
}

void px_frame(px_t *p, int x, int y, int w, int h, int t, rgb_t body_c, rgb_t line, rgb_t inner)
{
    px_plate(p, x - t, y - t, w + 2 * t, h + 2 * t, body_c, line, 2);
    px_rect(p, x - 2, y - 1, w + 4, h + 2, inner);              /* 흰 안쪽 테(모서리를 깎아 둥글게) */
    px_rect(p, x - 1, y - 2, w + 2, h + 4, inner);
    px_rect(p, x - 1, y - 1, w + 2, h + 2, line);
}

void px_spiky(px_t *p, int x, int y, int w, int h, rgb_t fill, rgb_t line, int tooth)
{
    px_rect(p, x, y + tooth, w, h - 2 * tooth, fill);
    px_rect(p, x - 1, y + tooth, 1, h - 2 * tooth, line);
    px_rect(p, x + w, y + tooth, 1, h - 2 * tooth, line);
    for (int i = 0; i < w; i++) {
        int k = i % (2 * tooth), t = k < tooth ? k : 2 * tooth - 1 - k;
        for (int d = 0; d <= t; d++) {
            px_dot(p, x + i, y + tooth - 1 - d, fill);
            px_dot(p, x + i, y + h - tooth + d, fill);
        }
        px_dot(p, x + i, y + tooth - 2 - t, line);
        px_dot(p, x + i, y + h - tooth + 1 + t, line);
    }
}

void px_dialog(px_t *p, int x, int y, int w, int h, const char *who, rgb_t tab, rgb_t paper, rgb_t line, int tail_x)
{
    px_plate(p, x, y, w, h, paper, line, 0);
    px_rect(p, x + 1, y + 1, w - 2, 1, paper);
    if (tail_x > 0)
        for (int i = 0; i < 4; i++) {
            px_rect(p, tail_x - 3 + i, y + h - 1 + i, 6 - 2 * i, 1, paper);
            px_dot(p, tail_x - 4 + i, y + h - 1 + i, line);
            px_dot(p, tail_x + 3 - i, y + h - 1 + i, line);
        }
    if (who && who[0]) px_tag(p, x + 3, y - 7, 10, 6.5f, who, tab, paper, 1);
}

void px_disc(px_t *p, int cx, int cy, int r, rgb_t fill, rgb_t line)
{
    for (int j = -r - 1; j <= r + 1; j++)
        for (int i = -r - 1; i <= r + 1; i++) {
            float d = sqrtf((float)(i * i + j * j));
            if (d <= (float)r + 0.5f) px_dot(p, cx + i, cy + j, d > (float)r - 0.5f ? line : fill);
        }
}

void px_checker(px_t *p, int x, int y, int w, int h, rgb_t a, rgb_t b, int cell)
{
    for (int j = 0; j < h; j += cell)
        for (int i = 0; i < w; i += cell)
            px_rect(p, x + i, y + j, i + cell <= w ? cell : w - i, j + cell <= h ? cell : h - j, ((i / cell + j / cell) % 2) ? b : a);
}

void px_stripes(px_t *p, int x, int y, int w, int h, rgb_t a, rgb_t b, int period)
{
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; ) {                           /* 같은 색이 이어지는 동안은 한 번에 칠한다 */
            int phase = ((x + i + y + j) % (2 * period) + 2 * period) % (2 * period);
            int run = phase < period ? period - phase : 2 * period - phase;
            if (i + run > w) run = w - i;
            px_rect(p, x + i, y + j, run, 1, phase < period ? a : b);
            i += run;
        }
}

void px_bands(px_t *p, int x, int y, int w, int h, const rgb_t *c, int n)
{
    for (int k = 0; k < n; k++) {
        int y0 = y + h * k / n, y1 = y + h * (k + 1) / n;
        px_rect(p, x, y0, w, y1 - y0, c[k]);
    }
}

void px_cloud(px_t *p, int x, int y, int w, rgb_t c, rgb_t shade, rgb_t line)
{
    int r = w / 4;
    int cx[4] = { x + r, x + w / 2 - r / 3, x + w / 2 + r / 2, x + w - r }, cy[4] = { y + r + 2, y + r - 2, y + r, y + r + 2 };
    int rr[4] = { r, r + 2, r + 1, r - 1 };
    for (int pass = 0; pass < 2; pass++)
        for (int k = 0; k < 4; k++) px_disc(p, cx[k], cy[k], rr[k] + (pass == 0), pass == 0 ? line : c, pass == 0 ? line : c);
    px_rect(p, x + r / 2, y + 2 * r, w - r, 2, shade);
}

static uint32_t hsh(uint32_t a, uint32_t b)
{
    uint32_t h = a * 2654435761u ^ (b + 0x9e3779b9u) * 2246822519u;
    h ^= h >> 15; h *= 0x85ebca6bu; h ^= h >> 13;
    return h;
}

void px_confetti(px_t *p, int x, int y, int w, int h, int n, const rgb_t *cols, int n_cols, uint32_t seed, double at)
{
    for (int i = 0; i < n; i++) {
        uint32_t k = hsh((uint32_t)i, seed);
        int cx = (int)(k % (uint32_t)w), cy = (int)((k >> 9) % (uint32_t)h), shape = (int)((k >> 20) % 3);
        if (at >= 0.0) {                                     /* 떨어지는 중: 조각마다 빠르기가 다르고, 바닥을 지나면 위로 돈다 */
            int fall = (int)(at * (double)(14 + (k >> 24) % 18));
            cy = (cy + fall) % h;
            shape = (shape + fall / 3) % 3;                  /* 떨어지며 뒤집힌다 */
        }
        rgb_t c = cols[(k >> 26) % (uint32_t)n_cols];
        int px = x + cx, py = y + cy;
        if (shape == 0) px_rect(p, px, py, 2, 1, c);
        else if (shape == 1) px_rect(p, px, py, 1, 2, c);
        else { px_dot(p, px, py, c); px_dot(p, px + 1, py + 1, c); }
    }
}

/* ---- 아이콘 ---- */
static void bits(px_t *p, const char *const *rows, int n, int x, int y, rgb_t c)
{
    for (int r = 0; r < n; r++)
        for (int i = 0; rows[r][i]; i++)
            if (rows[r][i] == '#') px_dot(p, x + i, y + r, c);
}

void px_heart(px_t *p, int x, int y, int full, rgb_t fill, rgb_t line, rgb_t empty)
{
    static const char *const R[8] = { ".##...##.", "#..#.#..#", "#...#...#", "#.......#", ".#.....#.", "..#...#..", "...#.#...", "....#...." };
    static const char *const F[8] = { ".........", ".##...##.", ".###.###.", ".#######.", "..#####..", "...###...", "....#....", "........." };
    bits(p, R, 8, x, y, line);
    bits(p, F, 8, x, y, full ? fill : empty);
    if (full) { px_dot(p, x + 2, y + 2, lighten(fill, 0.6f)); px_dot(p, x + 1, y + 1, lighten(fill, 0.3f)); }
}

void px_heart_small(px_t *p, int x, int y, rgb_t c)
{
    static const char *const H[6] = { ".##.##.", "#######", "#######", ".#####.", "..###..", "...#..." };
    bits(p, H, 6, x, y, c);
    px_dot(p, x + 1, y + 1, lighten(c, 0.55f));
}

void px_crown(px_t *p, int x, int y, rgb_t fill, rgb_t line)
{
    static const char *const C[12] = { "......##......", ".....####.....", ".#....##....#.", "##...####...##", ".#..######..#.",
                                       ".##.######.##.", ".############.", ".############.", "..##########..", "..##########..",
                                       "..##..##..##..", "...########..." };
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++)
            if (dx || dy) bits(p, C, 12, x + dx, y + dy, line);
    bits(p, C, 12, x, y, fill);
    px_rect(p, x + 3, y + 6, 8, 1, lighten(fill, 0.45f));
}

void px_watch(px_t *p, int x, int y, rgb_t face, rgb_t line)
{
    static const char *const L[11] = { "...###...", "....#....", "..#####..", ".#.....#.", "#.......#", "#.......#",
                                       "#.......#", "#.......#", "#.......#", ".#.....#.", "..#####.." };
    static const char *const F[11] = { ".........", ".........", ".........", "..#####..", ".#######.", ".#######.",
                                       ".#######.", ".#######.", ".#######.", "..#####..", "........." };
    bits(p, F, 11, x, y, face);
    bits(p, L, 11, x, y, line);
    px_rect(p, x + 4, y + 4, 1, 3, line);                    /* 바늘 둘: 위로 하나, 오른쪽으로 하나 */
    px_rect(p, x + 5, y + 6, 2, 1, line);
}

void px_xmark(px_t *p, int cx, int cy, int r, rgb_t fill, rgb_t line)
{
    for (int pass = 0; pass < 2; pass++)
        for (int j = -r - 2; j <= r + 2; j++)
            for (int i = -r - 2; i <= r + 2; i++) {
                int d1 = abs(i - j), d2 = abs(i + j), in = abs(i) <= r && abs(j) <= r;
                if (pass == 0 && (d1 <= 3 || d2 <= 3) && abs(i) <= r + 1 && abs(j) <= r + 1) px_dot(p, cx + i, cy + j, line);
                if (pass == 1 && in && (d1 <= 1 || d2 <= 1)) px_dot(p, cx + i, cy + j, fill);
            }
}

#define KEYCAP_TX 6.0f           /* 자판 글자의 크기(격자 칸) */
int px_keycap(px_t *p, int x, int y, const char *label, int down, rgb_t face, rgb_t ink, rgb_t on)
{
    float tw = tx_w(KEYCAP_TX, label);
    int w = (int)ceilf(tw) + 4, dy = down ? 1 : 0;
    if (w < 9) w = 9;
    if (!p) return w;
    if (!down) px_rect(p, x + 1, y + 9, w - 2, 1, darken(face, 0.5f));      /* 자판의 옆면 */
    px_plate(p, x, y + dy, w, 9, down ? on : face, ink, 0);
    tx_ink_t k = { ink, ink, 1, 0, 0 };
    tx(p, (float)x + ((float)w - tw) * 0.5f, (float)(y + dy) + (9.0f - KEYCAP_TX) * 0.5f, KEYCAP_TX, label, &k);
    return w;
}

void px_fuse(px_t *p, int x, int y, int w, float frac, rgb_t a, rgb_t b, rgb_t hot, rgb_t hot2, int spark)
{
    int left = (int)((float)w * frac + 0.5f);
    for (int i = 0; i < left && i < w; i++) {                /* 꼬인 줄: 두 색이 2칸마다 엇갈린다 */
        int k = (i / 2) % 2;
        px_dot(p, x + i, y, k ? a : b);
        px_dot(p, x + i, y + 1, k ? b : a);
        px_dot(p, x + i, y + 2, darken(k ? a : b, 0.3f));
    }
    if (left <= 0) return;
    int sx = x + left, sy = y + 1;
    static const int ox[6] = { 2, -2, 1, 3, -1, 0 }, oy[6] = { -2, -1, 2, 1, -3, 3 };
    for (int d = 0; d < 6; d++)
        if ((d + spark) % 3 != 0) px_dot(p, sx + ox[(d + spark) % 6], sy + oy[d], d % 2 ? hot2 : hot);
    px_rect(p, sx - 1, sy - 1, 3, 3, hot);
    px_dot(p, sx, sy, (rgb_t){ 255, 255, 255 });
}

/* ---- 그림 ---- */
void px_sprite_size(const char *name, int *w, int *h)
{
    *w = *h = 0;
    ui_sprite_pixels(ui_sprite_load(name), 0, w, h);
}

void px_sprite(px_t *p, const char *name, int frame, int x, int y, rgb_t body_c, rgb_t line, int *ow, int *oh)
{
    int w = 0, h = 0;
    const color_t *spx = ui_sprite_pixels(ui_sprite_load(name), frame, &w, &h);
    if (ow) *ow = w;
    if (oh) *oh = h;
    if (!spx || w <= 0 || h <= 0) return;
    /* 바깥: 그림 둘레에서 투명한 칸을 따라 닿는 곳. 나머지 투명한 칸이 속이다 */
    int W = w + 2, H = h + 2;
    uint8_t *out = calloc((size_t)(W * H), 1), *seen = calloc((size_t)(W * H), 1);
    int *st = malloc(sizeof *st * (size_t)(W * H)), n = 0;
    if (!out || !seen || !st) { free(out); free(seen); free(st); return; }
    #define SOLID(i, j) ((i) >= 1 && (j) >= 1 && (i) <= w && (j) <= h && spx[((j) - 1) * w + (i) - 1] != C_NONE)
    st[n++] = 0;
    seen[0] = 1;
    while (n > 0) {
        int k = st[--n], i = k % W, j = k / W;
        out[k] = 1;
        static const int di[4] = { 1, -1, 0, 0 }, dj[4] = { 0, 0, 1, -1 };
        for (int d = 0; d < 4; d++) {
            int ii = i + di[d], jj = j + dj[d];
            if (ii < 0 || jj < 0 || ii >= W || jj >= H) continue;
            int kk = jj * W + ii;
            if (seen[kk] || SOLID(ii, jj)) continue;
            seen[kk] = 1;
            st[n++] = kk;
        }
    }
    for (int j = 0; j < H; j++)
        for (int i = 0; i < W; i++) {
            if (!out[j * W + i]) continue;
            int touch = 0;
            for (int dj = -1; dj <= 1 && !touch; dj++)
                for (int di = -1; di <= 1; di++) if (SOLID(i + di, j + dj)) { touch = 1; break; }
            if (touch) px_dot(p, x + i - 1, y + j - 1, line);
        }
    for (int j = 1; j <= h; j++)
        for (int i = 1; i <= w; i++) {
            color_t c = spx[(j - 1) * w + i - 1];
            if (c != C_NONE) px_dot(p, x + i - 1, y + j - 1, hd_color(c));
            else if (!out[j * W + i]) px_dot(p, x + i - 1, y + j - 1, body_c);
        }
    #undef SOLID
    free(out);
    free(seen);
    free(st);
}

void px_canvas(px_t *p, int x, int y, const canvas_t *c, int half)
{
    if (!half) { hd_canvas(p->im, p->ox + x * p->s, p->oy + y * p->s, c, p->s); return; }
    static canvas_t *h;
    if (!h) h = canvas_new(PANE_W / 2, PANE_H / 2);
    if (!h) return;
    ui_clear(h, C_BG);
    canvas_blit_half(h, 0, 0, c);
    hd_canvas(p->im, p->ox + x * p->s, p->oy + y * p->s, h, p->s);
}
