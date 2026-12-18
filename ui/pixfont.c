/* 픽셀 글꼴(Galmuri11 Bold)을 격자에 찍는다. 큰 한마디("이겼어요!", "피해!", "PERFECT")에만 쓴다(ui/arcade.h).
 * 글자는 설계 크기 그대로 찍는다(격자 한 칸 = 글자 픽셀 하나).
 * 파일 형식(숫자는 리틀 엔디언)
 *   머리 8바이트   "SSPP", 버전(1), 글꼴 수 N(지금은 1), 0 두 바이트
 *   글꼴 N개, 각각: 글꼴 머리 12바이트(대문자와 한글의 높이 1바이트, 0 세 바이트, 글자 수 4바이트, 글자들의 바이트 수
 *   4바이트), 그 뒤로 글자들(코드가 작은 것부터). 글자 하나는 코드(2바이트), 나아가는 폭(1바이트), 폭과 높이(위 4비트가
 *   폭, 아래 4비트가 높이), 그림의 자리(위 4비트가 가로, 아래 4비트가 세로. 부호 있는 4비트로 BDF의 BBX x, y와 같다),
 *   그림(폭 x 높이 비트를 한 줄씩 이어 붙여 8비트씩 끊은 것. 앞 비트가 왼쪽, 마지막 바이트는 0으로 채움)
 * 글꼴에 없는 글자는 12x12 글꼴(ui/font.c)의 픽셀을 쓴다. 파일이 없거나 틀리면 경고를 한 번 남기고 모든 글자를
 * 12x12 글꼴로 찍는다. */
#include "ui/arcade.h"
#include "core/log.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PFONT_PATH "ui/assets/galmuri.fnt"
#define PFONT_FALLBACK_CAP 12    /* 12x12 글꼴로 찍을 때의 높이 */

static struct {
    int ok, cap, n;
    uint8_t *file;
    uint16_t *cp;                /* 글자 코드. 작은 것부터 */
    const uint8_t **rec;         /* 글자마다 기록이 시작하는 자리 */
} pf;
static pthread_once_t pf_once = PTHREAD_ONCE_INIT;

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int nib(int v) { return v >= 8 ? v - 16 : v; }     /* 부호 있는 4비트 */

/* 글꼴 하나를 읽는다. 틀리면 0 */
static int read_font(const uint8_t *p, const uint8_t *end)
{
    if (end - p < 12) return 0;
    uint32_t n = rd32(p + 4), size = rd32(p + 8);
    pf.cap = p[0];
    p += 12;
    if (n == 0 || n > 20000 || (size_t)(end - p) < size || pf.cap < 1 || pf.cap > 15) return 0;
    const uint8_t *q = p, *stop = p + size;
    pf.cp = malloc(sizeof *pf.cp * n);
    pf.rec = malloc(sizeof *pf.rec * n);
    if (!pf.cp || !pf.rec) return 0;
    for (uint32_t i = 0; i < n; i++) {
        if (stop - q < 5) return 0;
        uint16_t code = (uint16_t)(q[0] | (q[1] << 8));
        int w = q[3] >> 4, h = q[3] & 15;
        size_t bytes = ((size_t)(w * h) + 7) / 8;
        if ((size_t)(stop - q) < 5 + bytes || (i > 0 && code <= pf.cp[i - 1])) return 0;
        pf.cp[i] = code;
        pf.rec[i] = q;
        q += 5 + bytes;
    }
    pf.n = (int)n;
    return 1;
}

static void pf_load(void)
{
    FILE *fp = fopen(PFONT_PATH, "rb");
    if (!fp) { log_warn_once("pixfont", "픽셀 글꼴 파일이 없습니다: %s (12픽셀 글꼴로 찍습니다)", PFONT_PATH); return; }
    long size = 0;
    if (fseek(fp, 0, SEEK_END) == 0 && (size = ftell(fp)) > 8 && size < (8L << 20) && fseek(fp, 0, SEEK_SET) == 0)
        pf.file = malloc((size_t)size);
    int good = pf.file && fread(pf.file, 1, (size_t)size, fp) == (size_t)size;
    fclose(fp);
    if (good) good = memcmp(pf.file, "SSPP", 4) == 0 && pf.file[4] == 1 && pf.file[5] == 1;
    if (good) good = read_font(pf.file + 8, pf.file + size);
    if (!good) {
        free(pf.cp); free(pf.rec); free(pf.file);
        pf.cp = NULL; pf.rec = NULL; pf.file = NULL; pf.n = 0;
        log_warn_once("pixfont", "픽셀 글꼴 파일의 형식이 틀렸습니다: %s (12픽셀 글꼴로 찍습니다)", PFONT_PATH);
        return;
    }
    pf.ok = 1;
}

static const uint8_t *find(int cp)
{
    int lo = 0, hi = pf.n - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (pf.cp[mid] == cp) return pf.rec[mid];
        if (pf.cp[mid] < cp) lo = mid + 1; else hi = mid - 1;
    }
    return NULL;
}

int pf_cap(void)
{
    pthread_once(&pf_once, pf_load);
    return pf.ok ? pf.cap : PFONT_FALLBACK_CAP;
}

/* 12x12 글꼴로 글자 하나를 찍는다(밑줄을 cap에 맞춘다). 나아가는 폭을 돌려준다 */
static int put_fallback(uint8_t *a, int aw, int ah, int cp, int x, int base)
{
    static canvas_t *tiny;
    char buf[8];
    int n = 0;
    if (!tiny) tiny = canvas_new(UI_KFONT_W, UI_KFONT_H);
    if (!tiny) return 6;
    if (cp < 0x80) buf[n++] = (char)cp;
    else if (cp < 0x800) { buf[n++] = (char)(0xC0 | (cp >> 6)); buf[n++] = (char)(0x80 | (cp & 0x3F)); }
    else { buf[n++] = (char)(0xE0 | (cp >> 12)); buf[n++] = (char)(0x80 | ((cp >> 6) & 0x3F)); buf[n++] = (char)(0x80 | (cp & 0x3F)); }
    buf[n] = '\0';
    ui_clear(tiny, C_NONE);
    ui_text(tiny, 0, 0, buf, C_WHITE);
    int w = cp < 128 ? UI_FONT_W : UI_KFONT_W, h = cp < 128 ? UI_FONT_H : UI_KFONT_H;
    if (a)
        for (int gy = 0; gy < h; gy++)
            for (int gx = 0; gx < w; gx++)
                if (tiny->px[gy * tiny->w + gx] == C_WHITE) {
                    int xx = x + gx, yy = base - h + gy;
                    if (xx >= 0 && yy >= 0 && xx < aw && yy < ah) a[yy * aw + xx] = 1;
                }
    return w;
}

int pf_mask(uint8_t *a, int aw, int ah, int x, int y, const char *s)
{
    pthread_once(&pf_once, pf_load);
    int x0 = x, base = y + pf_cap(), cp;
    while ((cp = utf8_next(&s)) != 0) {
        if (cp >= 'a' && cp <= 'z') cp -= 'a' - 'A';
        const uint8_t *g = pf.ok && cp <= 0xFFFF ? find(cp) : NULL;
        if (!g) { x += put_fallback(a, aw, ah, cp, x, base); continue; }
        int dw = g[2], w = g[3] >> 4, h = g[3] & 15, gx = nib(g[4] >> 4), gy = nib(g[4] & 15);
        const uint8_t *bits = g + 5;
        if (a)
            for (int r = 0; r < h; r++)
                for (int c = 0; c < w; c++) {
                    int i = r * w + c;
                    if (!(bits[i / 8] & (0x80 >> (i % 8)))) continue;
                    int xx = x + gx + c, yy = base - gy - h + r;
                    if (xx >= 0 && yy >= 0 && xx < aw && yy < ah) a[yy * aw + xx] = 1;
                }
        x += dw;
    }
    return x - x0;
}
