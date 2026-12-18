/* 초파리의 뇌를 앞에서 본 모습을 글자로 찍는다(보스전의 등장 컷).
 *
 * 진짜 뉴런의 자리(FlyWire v783, 138,625개)를 칸마다 세어 둔 파일(ui/assets/brain_front.bin)을 읽는다.
 * 파일 형식(숫자는 리틀 엔디언): 머리 12바이트("SSPFRONT", 가로 칸 수 W 2바이트, 세로 칸 수 H 2바이트), 그 뒤로
 * W x H바이트(위 줄부터, 줄마다 왼쪽 칸부터, 그 칸에 있는 뉴런 수를 255에서 자른 것). 칸 하나가 make brain-data가 만드는
 * 뉴런 위치(data/brain_map.bin)의 단위 하나이고, 위치를 모르는 뉴런은 세지 않았다. 바뀌지 않는 자료라 저장소에 넣어 둔다.
 * 그림의 글자 칸마다 뉴런 수를 모으고, 빽빽한 곳일수록 획이 많은 글자를 찍는다. 뇌 자료(data/)가 없는 클라이언트와
 * 뇌를 진짜 배선으로 돌리지 않는 방에서도 같은 모양이 나온다. 파일이 없거나 틀리면 같은 모양(시신경엽 둘, 가운데 뇌,
 * 그 아래 작은 엽 둘)을 식으로 만들어 쓴다.
 *
 * 글자 칸은 입장 화면의 글자 그림(art.c)과 같은 크기다. 초파리(boss/boss_intro_hd.c)보다 촘촘한데, 시신경엽과 가운데
 * 뇌 사이의 틈과 가운데의 식도 구멍이 이 정도로 촘촘해야 보이기 때문이다.
 * 뉴런 수를 모으고 고르는 일은 그림의 크기와 자리가 바뀔 때만 한다. 장마다 하는 일은 켜진 정도와 반짝임뿐이다 */
#include "ui/hd.h"
#include "ui/art_grid.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FRONT_PATH "ui/assets/brain_front.bin"
#define FRONT_W    256
#define FRONT_HMAX 160
#define CELL_W     (3.6f / 1440.0f)          /* 글자 칸의 크기(그림 너비, 높이에 대한 비율) */
#define CELL_H     (6.05f / 804.0f)
#define MAXC       200
#define MAXR       80

#define sat01 art_clamp01

static uint8_t front[FRONT_HMAX][FRONT_W];   /* 위치 칸마다 뉴런 수 */
static int front_h, front_real, front_tried;

/* 식으로 만든 뇌: 그 자리가 뇌 안이면 0보다 크다(가운데일수록 크다) */
static float in_shape(float x, float y)
{
    float d = 0.0f;
    static const float E[6][5] = {           /* 가운데 x, y, 반지름 x, y, 무게 */
        { 34.0f, 64.0f, 32.0f, 50.0f, 1.0f }, { 222.0f, 64.0f, 32.0f, 50.0f, 1.0f },     /* 시신경엽 */
        { 128.0f, 52.0f, 70.0f, 40.0f, 0.9f },                                             /* 가운데 뇌 */
        { 104.0f, 90.0f, 20.0f, 15.0f, 1.1f }, { 152.0f, 90.0f, 20.0f, 15.0f, 1.1f },     /* 더듬이엽 */
        { 128.0f, 98.0f, 26.0f, 18.0f, 0.6f },                                             /* 식도 아래 */
    };
    for (int i = 0; i < 6; i++) {
        float u = (x - E[i][0]) / E[i][2], v = (y - E[i][1]) / E[i][3], q = u * u + v * v;
        if (q < 1.0f) d = fmaxf(d, E[i][4] * (1.0f - 0.35f * q));
    }
    return d;
}

static void front_load(void)
{
    front_tried = 1;
    FILE *f = fopen(FRONT_PATH, "rb");
    if (f) {
        uint8_t head[12];
        int w = 0, h = 0, ok = fread(head, 1, sizeof head, f) == sizeof head && memcmp(head, "SSPFRONT", 8) == 0;
        if (ok) { w = head[8] | head[9] << 8; h = head[10] | head[11] << 8; }
        ok = ok && w == FRONT_W && h > 0 && h <= FRONT_HMAX && fread(front, FRONT_W, (size_t)h, f) == (size_t)h && fgetc(f) == EOF;
        fclose(f);
        if (ok) { front_h = h; front_real = 1; return; }
    }
    /* 파일이 없거나 틀리다: 같은 모양 안에 점 60,000개를 뿌린다(언제나 같은 점들) */
    memset(front, 0, sizeof front);
    front_h = 123;
    uint32_t s = 12345u;
    for (int n = 0; n < 60000;) {
        s = s * 1664525u + 1013904223u; float x = (float)(s >> 8) / 16777216.0f * 256.0f;
        s = s * 1664525u + 1013904223u; float y = (float)(s >> 8) / 16777216.0f * 123.0f;
        s = s * 1664525u + 1013904223u; float k = (float)(s >> 8) / 16777216.0f;
        if (k < in_shape(x, y) * (0.75f + 0.25f * art_noise(x * 0.08f, y * 0.08f))) {
            if (front[(int)y][(int)x] < 255) front[(int)y][(int)x]++;
            n++;
        }
    }
}

int brain_art_real(void)
{
    if (!front_tried) front_load();
    return front_real;
}

/* 위치 칸마다의 뉴런 수(가로 FRONT_W칸, 세로 *h칸, 한 줄 FRONT_W바이트). 미니게임 진행 화면의 뇌 칸(ui/brain_fx.c)이 같은 모양을
 * 쓰려고 부른다. 파일이 없으면 식으로 만든 모양이다 */
const uint8_t *brain_art_front(int *h)
{
    if (!front_tried) front_load();
    *h = front_h;
    return &front[0][0];
}

/* 지금 그림의 칸들: 자리와 크기가 바뀔 때만 다시 센다 */
static float rank[MAXR][MAXC];               /* 빽빽한 정도의 순위(0~1). 0이면 빈 칸 */
static int c0, r0, nc, nr;
static float key_cx = -1.0f, key_cy, key_w, key_iw;
static art_glyphs_t glyphs;

static int cmp_float(const void *a, const void *b) { float x = *(const float *)a, y = *(const float *)b; return (x > y) - (x < y); }

static void count(float cx, float cy, float w, float gw, float gh)
{
    static float dens[MAXR][MAXC], blur[MAXR][MAXC], vals[MAXR * MAXC];
    float s = w / (float)FRONT_W, h = (float)front_h * s, x0 = cx - w * 0.5f, y0 = cy - h * 0.5f;
    c0 = (int)floorf(x0 / gw); r0 = (int)floorf(y0 / gh);
    nc = (int)ceilf((x0 + w) / gw) - c0 + 1; nr = (int)ceilf((y0 + h) / gh) - r0 + 1;
    if (nc > MAXC) nc = MAXC;
    if (nr > MAXR) nr = MAXR;
    memset(dens, 0, sizeof dens);
    for (int y = 0; y < front_h; y++)
        for (int x = 0; x < FRONT_W; x++) {
            if (!front[y][x]) continue;
            int c = (int)floorf((x0 + ((float)x + 0.5f) * s) / gw) - c0, r = (int)floorf((y0 + ((float)y + 0.5f) * s) / gh) - r0;
            if (c >= 0 && r >= 0 && c < nc && r < nr) dens[r][c] += (float)front[y][x];
        }
    /* 조금 흐리게 해서(가로 셋, 세로 둘: 칸이 세로로 길다) 밝기가 자잘하게 튀지 않고 덩어리로 보이게 한다.
     * 빈 칸은 그대로 비워 둔다(윤곽과 구멍의 모양을 지킨다) */
    for (int r = 0; r < nr; r++)
        for (int c = 0; c < nc; c++) {
            if (dens[r][c] <= 0.0f) { blur[r][c] = 0.0f; continue; }
            float sum = 0.0f, n = 0.0f;
            for (int dr = -1; dr <= 1; dr++)
                for (int dc = -1; dc <= 1; dc++) {
                    int rr = r + dr, cc = c + dc;
                    if (rr < 0 || cc < 0 || rr >= nr || cc >= nc) continue;
                    float wgt = (dr == 0 ? 1.0f : 0.6f) * (dc == 0 ? 1.0f : 0.8f);
                    sum += dens[rr][cc] * wgt; n += wgt;
                }
            blur[r][c] = sum / n;
        }
    /* 순위로 바꾼다: 다섯 단계의 글자가 고르게 쓰여서 시신경엽, 틈, 덩어리가 한 가지 무늬로 뭉개지지 않는다 */
    int nv = 0;
    for (int r = 0; r < nr; r++) for (int c = 0; c < nc; c++) if (blur[r][c] > 0.0f) vals[nv++] = blur[r][c];
    qsort(vals, (size_t)nv, sizeof vals[0], cmp_float);
    for (int r = 0; r < nr; r++)
        for (int c = 0; c < nc; c++) {
            if (blur[r][c] <= 0.0f) { rank[r][c] = 0.0f; continue; }
            int lo = 0, hi = nv;
            while (lo < hi) { int mid = (lo + hi) / 2; if (vals[mid] < blur[r][c]) lo = mid + 1; else hi = mid; }
            rank[r][c] = 0.001f + (float)lo / (float)nv;
        }
}

void brain_art(image_t *im, float cx, float cy, float w, float boot, double t)
{
    if (!im || boot < 0.0f) return;
    if (!front_tried) front_load();
    const float gw = CELL_W * (float)im->w, gh = CELL_H * (float)im->h, T = (float)t;
    if (!art_glyphs_build(&glyphs, gh * 1.25f)) return;
    if (cx != key_cx || cy != key_cy || w != key_w || (float)im->w != key_iw) {
        count(cx, cy, w, gw, gh);
        key_cx = cx; key_cy = cy; key_w = w; key_iw = (float)im->w;
    }
    static const int LEV[5] = { 1, 3, 7, 12, 14 };          /* ". : + # @" (ART_RAMP의 자리) */
    const float rest[3] = { 52, 64, 86 }, act[3] = { 111, 227, 240 }, hot[3] = { 235, 252, 255 };
    int win = (int)floorf(T * 20.0f / 3.0f);                /* 반짝임은 세 장(0.15초)씩 */
    for (int r = 0; r < nr; r++)
        for (int c = 0; c < nc; c++) {
            float l0 = sat01((rank[r][c] - 0.10f) / 0.90f);   /* 가장 성긴 열에 하나(떨어져 나온 칸, 틈)는 비운다 */
            if (l0 <= 0.0f) continue;
            int open = 0;                                      /* 윤곽의 칸은 밝게 */
            for (int q = 0; q < 4 && !open; q++) {
                int rr = r + (q == 0) - (q == 1), cc = c + (q == 2) - (q == 3);
                if (rr < 0 || cc < 0 || rr >= nr || cc >= nc || rank[rr][cc] <= 0.10f) open = 1;
            }
            if (open) l0 = fmaxf(l0, 0.75f);
            float X = ((float)(c + c0) + 0.5f) * gw, Y = ((float)(r + r0) + 0.5f) * gh;
            /* 물결: 바깥(시신경엽)부터 안쪽으로. 칸마다 조금씩 이르거나 늦고, 엽의 가운데가 위아래보다 먼저 켜진다 */
            float xr = fabsf(X - cx) / (w * 0.5f), yr = fabsf(Y - cy) / (w * 0.25f);
            float ta = 0.36f * (1.0f - fminf(1.0f, xr)) + 0.06f * fminf(1.0f, yr) + 0.10f * (art_hash2(c * 17 + 5, r * 29 + 3) - 0.5f);
            if (ta < 0.0f) ta = 0.0f;
            float since = boot - ta, a = 0.0f, flash = 0.0f, on;
            if (since >= 0.0f) {
                flash = 0.8f * sat01(1.0f - since / 0.09f);
                a = 0.55f + 0.18f * sinf((T - ta) * 2.0f * 3.14159265f * 0.75f + (float)r * 0.25f) * sat01(since / 0.3f);
                if (since > 0.25f && art_hash2(c * 131 + r, win * 7 + 3) < 0.010f) flash = 1.0f;
                on = 1.0f;
            } else {
                on = sat01(boot / 0.10f) * 0.35f;              /* 물결이 오기 전: 모양만 흐리게 */
            }
            if (on <= 0.0f) continue;
            float k1 = sat01(a * 1.3f), col[3];
            for (int i = 0; i < 3; i++) col[i] = rest[i] + (act[i] - rest[i]) * k1, col[i] += (hot[i] - col[i]) * flash;
            float lum = sat01(l0 * (a > 0.0f ? 0.62f + 0.38f * a : 0.6f) + flash * 0.5f), bright = (0.85f + 0.60f * lum) * on;
            if (a > 0.0f && l0 > 0.45f) {                     /* 빽빽하고 켜진 칸 뒤에 옅은 빛 */
                float kw = 0.10f * l0;
                uint8_t v[3] = { art_q16(col[0] * kw), art_q16(col[1] * kw), art_q16(col[2] * kw) };
                int xa = (int)((float)(c + c0) * gw), xb = (int)((float)(c + c0 + 1) * gw);
                int ya = (int)((float)(r + r0) * gh), yb = (int)((float)(r + r0 + 1) * gh);
                for (int y = ya > 0 ? ya : 0; y < yb && y < im->h; y++)
                    for (int x = xa > 0 ? xa : 0; x < xb && x < im->w; x++) {
                        uint8_t *p = im->px + ((size_t)y * (size_t)im->w + (size_t)x) * 3;
                        p[0] = v[0]; p[1] = v[1]; p[2] = v[2];
                    }
            }
            int lev = (int)(lum * 4.999f);
            art_glyph_put(im, &glyphs, LEV[lev < 0 ? 0 : lev], X, Y, art_q16(col[0] * bright), art_q16(col[1] * bright),
                          art_q16(col[2] * bright), 0, im->h);
        }
}
