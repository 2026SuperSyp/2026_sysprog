/* Sixel로 보내기(ui/sixel.c): 내보낸 글자열을 여기서 직접 풀어 가상의 터미널 화면에 그리고, 원래 그림과 같은지 본다.
 * 바뀐 곳만 잘라 보내므로 조각이 제자리에 붙는지가 중요하다: 작은 네모 하나, 한 띠의 멀리 떨어진 두 곳, 글자 칸 너비로
 * 나눠떨어지지 않는 오른쪽 끝, 아무것도 안 바뀐 장, 처음부터 다시 보내기, 글자 그림 화면(ui/art.c). */
#include "ui/hd.h"
#include "t.h"

#include <stdlib.h>
#include <string.h>

#define CW 10
#define CH 20

typedef struct { int w, h; uint8_t *px; } screen_t;

static int num(const char **p)
{
    int v = 0;
    while (**p >= '0' && **p <= '9') v = v * 10 + (*(*p)++ - '0');
    return v;
}

/* 글자열 s(길이 n)를 화면에 그린다. 그림은 커서 자리(글자 칸)의 왼쪽 위부터 놓인다 */
static void decode(screen_t *sc, const char *s, size_t n)
{
    static uint8_t reg[256][3];
    const char *p = s, *end = s + n;
    int row = 1, col = 1;
    while (p < end) {
        if (p[0] == '\033' && p + 1 < end && p[1] == '[') {
            p += 2;
            if (*p == '?') p++;
            int a = num(&p), b = 0;
            if (*p == ';') { p++; b = num(&p); }
            if (*p == 'H') { row = a; col = b; }
            else if (*p == 'J' && a == 2) memset(sc->px, 0, (size_t)sc->w * (size_t)sc->h * 3);
            p++;
        } else if (p[0] == '\033' && p + 1 < end && p[1] == 'P') {
            while (p < end && *p != 'q') p++;
            p++;
            int ox = (col - 1) * CW, oy = (row - 1) * CH, x = 0, band = 0, cur = 0, pw = 0, ph = 0;
            while (p < end && !(p[0] == '\033')) {
                char ch = *p;
                if (ch == '"') { p++; num(&p); p++; num(&p); p++; pw = num(&p); p++; ph = num(&p); continue; }
                if (ch == '#') {
                    p++;
                    cur = num(&p) & 255;
                    if (*p == ';') {
                        p++; num(&p); p++;
                        int r = num(&p); p++;
                        int g = num(&p); p++;
                        int b = num(&p);
                        reg[cur][0] = (uint8_t)((r * 255 + 50) / 100);
                        reg[cur][1] = (uint8_t)((g * 255 + 50) / 100);
                        reg[cur][2] = (uint8_t)((b * 255 + 50) / 100);
                    }
                    continue;
                }
                if (ch == '$') { x = 0; p++; continue; }
                if (ch == '-') { x = 0; band += 6; p++; continue; }
                int rep = 1;
                if (ch == '!') { p++; rep = num(&p); ch = *p; }
                if (ch >= 63 && ch <= 126) {
                    for (int r = 0; r < rep; r++, x++)
                        for (int k = 0; k < 6; k++) {
                            int px = ox + x, py = oy + band + k;
                            if (!(((ch - 63) >> k) & 1) || x >= pw || band + k >= ph || px >= sc->w || py >= sc->h) continue;
                            memcpy(sc->px + ((size_t)py * (size_t)sc->w + (size_t)px) * 3, reg[cur], 3);
                        }
                }
                p++;
            }
            p += 2;                                       /* ESC \ */
        } else {
            p++;
        }
    }
}

/* 화면과 그림의 차이: 평균(채널 하나의 차이)과 크게 다른 픽셀 수 */
static void compare(const screen_t *sc, const image_t *im, double *mean, long *bad)
{
    long sum = 0;
    *bad = 0;
    for (int y = 0; y < im->h; y++)
        for (int x = 0; x < im->w; x++) {
            const uint8_t *a = sc->px + ((size_t)y * (size_t)sc->w + (size_t)x) * 3, *b = im->px + ((size_t)y * (size_t)im->w + (size_t)x) * 3;
            int d = 0;
            for (int k = 0; k < 3; k++) { int e = abs(a[k] - b[k]); sum += e; if (e > d) d = e; }
            if (d > 96) (*bad)++;
        }
    *mean = (double)sum / ((double)im->w * im->h * 3);
}

/* 한 장을 보내고 풀어 본다. 보낸 길이를 돌려준다 */
static size_t send(sixel_state_t *st, screen_t *sc, const image_t *im, const char *what)
{
    int cols, rows;
    size_t len = 0;
    sixel_cells(im, CW, CH, &cols, &rows);
    const char *s = sixel_encode(st, im, cols, rows, CW, CH, &len);
    T_CHECK(s != NULL);
    if (s) decode(sc, s, len);
    double mean;
    long bad;
    compare(sc, im, &mean, &bad);
    if (mean > 10.0 || bad > (long)im->w * im->h / 500) {
        printf("  %s: 평균 차이 %.1f, 크게 다른 픽셀 %ld개\n", what, mean, bad);
        t_fail++;
    }
    return len;
}

static void fill_rect(image_t *im, int x0, int y0, int w, int h, uint8_t r, uint8_t g, uint8_t b)
{
    for (int y = y0; y < y0 + h && y < im->h; y++)
        for (int x = x0; x < x0 + w && x < im->w; x++) {
            uint8_t *p = im->px + ((size_t)y * (size_t)im->w + (size_t)x) * 3;
            p[0] = r; p[1] = g; p[2] = b;
        }
}

static void test_spans(void)
{
    image_t *im = image_new(483, 268);                     /* 너비가 글자 칸(10)으로 나눠떨어지지 않는다 */
    sixel_state_t *st = sixel_new();
    int cols, rows;
    sixel_cells(im, CW, CH, &cols, &rows);
    screen_t sc = { cols * CW, rows * CH, calloc((size_t)cols * CW * (size_t)rows * CH * 3, 1) };
    for (int y = 0; y < im->h; y++)                        /* 부드러운 바탕과 네모 몇 개 */
        for (int x = 0; x < im->w; x++) {
            uint8_t *p = im->px + ((size_t)y * (size_t)im->w + (size_t)x) * 3;
            p[0] = (uint8_t)(x * 255 / im->w); p[1] = (uint8_t)(y * 255 / im->h); p[2] = (uint8_t)((x + y) & 255);
        }
    fill_rect(im, 40, 30, 60, 50, 250, 210, 60);
    fill_rect(im, 300, 150, 100, 40, 40, 200, 220);
    size_t full = send(st, &sc, im, "처음 한 장");

    fill_rect(im, 103, 47, 27, 25, 255, 0, 0);             /* 띠 둘에 걸친 작은 네모 */
    size_t small = send(st, &sc, im, "작은 네모");
    T_CHECK(small > 0 && small * 8 < full);                /* 바뀐 곳만 보냈다 */

    fill_rect(im, 5, 205, 9, 10, 0, 255, 0);               /* 한 띠의 양 끝 두 곳 */
    fill_rect(im, 470, 200, 13, 15, 0, 0, 255);            /* 오른쪽 끝까지(나머지 3픽셀 포함) */
    send(st, &sc, im, "양 끝 두 곳");

    fill_rect(im, 0, 0, 483, 5, 255, 255, 255);            /* 맨 위 줄 전체 */
    fill_rect(im, 200, 250, 40, 18, 10, 10, 10);           /* 맨 아래 띠(높이가 모자란 띠) */
    send(st, &sc, im, "맨 위와 맨 아래");

    int cols2, rows2;
    size_t len = 1;
    sixel_cells(im, CW, CH, &cols2, &rows2);
    sixel_encode(st, im, cols2, rows2, CW, CH, &len);
    T_EQ_INT(len, 0);                                      /* 안 바뀐 장은 아무것도 보내지 않는다 */

    sixel_invalidate(st);
    memset(sc.px, 0, (size_t)sc.w * (size_t)sc.h * 3);
    size_t again = send(st, &sc, im, "처음부터 다시");
    T_CHECK(again * 2 > full);

    free(sc.px);
    sixel_free(st);
    image_free(im);
}

static void test_art(void)
{
    image_t *im = image_new(SCREEN_W * 2, SCREEN_H * 2);
    sixel_state_t *st = sixel_new();
    int cols, rows;
    sixel_cells(im, CW, CH, &cols, &rows);
    screen_t sc = { cols * CW, rows * CH, calloc((size_t)cols * CW * (size_t)rows * CH * 3, 1) };
    const art_seat_t seat[2] = { { "A", 1, 1, 1 }, { "가나", 0, 0, 0 } };
    double t = 3.0;
    for (int i = 0; i < 6; i++, t += 0.13) {               /* 배경이 바뀌는 장과 초파리만 움직이는 장이 섞인다 */
        art_lobby(im, seat, 2, NULL, 0, t);
        send(st, &sc, im, "로비 그림");
    }
    for (int i = 0; i < 3; i++, t += 0.3) {
        art_backdrop(im, t);
        send(st, &sc, im, "오로라");
    }
    free(sc.px);
    sixel_free(st);
    image_free(im);
}

int main(void)
{
    test_spans();
    test_art();
    T_DONE();
}
