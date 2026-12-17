/* 규칙 카드의 미리보기 자료를 만들고 읽는다. 형식은 ui/preview.h에 있다. */
#include "ui/preview.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PV_MAGIC   "SSPV"
#define PV_VERSION 1
#define PV_MS_MIN  100
#define PV_MS_MAX  5000
#define PV_FILE_MAX (1 << 20)        /* 파일 하나의 한도 */
#define PV_FILES   32                /* 읽어 두는 파일 수의 한도 */
#define N_PX (PANE_W * PANE_H)

static uint32_t fnv1a(const uint8_t *p, size_t n)
{
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 16777619u; }
    return h;
}

/* ---- 쓰기 ---- */
typedef struct { uint8_t *p; size_t n, cap; } wbuf_t;
static void w8(wbuf_t *w, uint32_t v) { if (w->p && w->n < w->cap) w->p[w->n] = (uint8_t)v; w->n++; }
static void w16(wbuf_t *w, uint32_t v) { w8(w, v & 0xFF); w8(w, (v >> 8) & 0xFF); }
static void w32(wbuf_t *w, uint32_t v) { w16(w, v & 0xFFFF); w16(w, v >> 16); }

static size_t rle_len(const uint8_t *px)
{
    size_t n = 0;
    for (int i = 0; i < N_PX;) {
        int run = 1;
        while (i + run < N_PX && run < 255 && px[i + run] == px[i]) run++;
        n += 2;
        i += run;
    }
    return n;
}

size_t pv_encode(const pv_t *p, uint8_t *out, size_t cap)
{
    if (!p || p->n < 1 || p->n > PV_MAX_SCENES || p->spot < 0 || p->spot > PV_SPOTS) return 0;
    size_t tl = strlen(p->title);
    if (tl < 1 || tl >= PV_TITLE_MAX) return 0;
    for (int s = 0; s < p->n; s++) {
        const pv_scene_t *sc = &p->scene[s];
        if (!sc->px || strlen(sc->key) >= PV_KEY_MAX || sc->ms < PV_MS_MIN || sc->ms > PV_MS_MAX) return 0;
        for (int i = 0; i < N_PX; i++) if (sc->px[i] >= PV_COLOR_MAX) return 0;
    }
    /* 크기를 먼저 잰다(out에 쓰지 않는다). 모자라면 크기만 돌려준다 */
    wbuf_t w = { NULL, 0, 0 };
    for (int pass = 0; pass < 2; pass++) {
        if (pass == 1) {
            if (!out || cap < w.n) return w.n;
            w = (wbuf_t){ out, 0, cap };
        }
        for (int i = 0; i < 4; i++) w8(&w, (uint8_t)PV_MAGIC[i]);
        w8(&w, PV_VERSION); w8(&w, (uint32_t)p->n); w8(&w, PANE_W); w8(&w, PANE_H); w8(&w, (uint32_t)p->spot);
        w8(&w, (uint32_t)tl);
        for (size_t i = 0; i < tl; i++) w8(&w, (uint8_t)p->title[i]);
        for (int s = 0; s < p->n; s++) {
            const pv_scene_t *sc = &p->scene[s];
            size_t kl = strlen(sc->key);
            w8(&w, (uint32_t)kl);
            for (size_t i = 0; i < kl; i++) w8(&w, (uint8_t)sc->key[i]);
            w16(&w, (uint32_t)sc->ms);
            w32(&w, (uint32_t)rle_len(sc->px));
            for (int i = 0; i < N_PX;) {
                int run = 1;
                while (i + run < N_PX && run < 255 && sc->px[i + run] == sc->px[i]) run++;
                w8(&w, (uint32_t)run);
                w8(&w, sc->px[i]);
                i += run;
            }
        }
        if (pass == 1) {
            uint32_t h = fnv1a(out, w.n);
            w32(&w, h);
        } else {
            w.n += 4;
        }
    }
    return w.n;
}

/* ---- 읽기 ---- */
typedef struct { const uint8_t *p; size_t n, at; int bad; } rbuf_t;
static uint32_t r8(rbuf_t *r) { if (r->at >= r->n) { r->bad = 1; return 0; } return r->p[r->at++]; }
static uint32_t r16(rbuf_t *r) { uint32_t a = r8(r); return a | (r8(r) << 8); }
static uint32_t r32(rbuf_t *r) { uint32_t a = r16(r); return a | (r16(r) << 16); }

void pv_free(pv_t *p)
{
    if (!p) return;
    for (int s = 0; s < PV_MAX_SCENES; s++) free(p->scene[s].px);
    memset(p, 0, sizeof *p);
}

int pv_decode(const uint8_t *buf, size_t len, pv_t *out)
{
    if (!out) return -1;
    memset(out, 0, sizeof *out);
    if (!buf || len < 4 + 4 + 2 + 4) return -1;
    uint32_t h = (uint32_t)buf[len - 4] | ((uint32_t)buf[len - 3] << 8) | ((uint32_t)buf[len - 2] << 16) | ((uint32_t)buf[len - 1] << 24);
    if (fnv1a(buf, len - 4) != h) return -1;
    rbuf_t r = { buf, len - 4, 0, 0 };
    char magic[4];
    for (int i = 0; i < 4; i++) magic[i] = (char)r8(&r);
    uint32_t ver = r8(&r), n = r8(&r), w = r8(&r), hh = r8(&r), spot = r8(&r);
    if (memcmp(magic, PV_MAGIC, 4) != 0 || ver != PV_VERSION || n < 1 || n > PV_MAX_SCENES || w != PANE_W || hh != PANE_H ||
        spot > PV_SPOTS)
        return -1;
    out->spot = (int)spot;
    uint32_t tl = r8(&r);
    if (tl < 1 || tl >= PV_TITLE_MAX) return -1;
    for (uint32_t i = 0; i < tl; i++) out->title[i] = (char)r8(&r);
    out->n = (int)n;
    for (uint32_t s = 0; s < n && !r.bad; s++) {
        pv_scene_t *sc = &out->scene[s];
        uint32_t kl = r8(&r);
        if (kl >= PV_KEY_MAX) { r.bad = 1; break; }
        for (uint32_t i = 0; i < kl; i++) sc->key[i] = (char)r8(&r);
        sc->ms = (int)r16(&r);
        uint32_t dl = r32(&r);
        if (sc->ms < PV_MS_MIN || sc->ms > PV_MS_MAX || dl % 2 != 0 || dl > r.n - r.at) { r.bad = 1; break; }
        sc->px = malloc(N_PX);
        if (!sc->px) { r.bad = 1; break; }
        size_t end = r.at + dl;
        int filled = 0;
        while (r.at < end) {
            uint32_t run = r8(&r), col = r8(&r);
            if (run < 1 || col >= PV_COLOR_MAX || filled + (int)run > N_PX) { r.bad = 1; break; }
            memset(sc->px + filled, (int)col, run);
            filled += (int)run;
        }
        if (filled != N_PX) r.bad = 1;
    }
    if (r.bad || r.at != r.n) { pv_free(out); return -1; }
    return 0;
}

const pv_t *pv_lookup(const pv_t *list, int n, const char *title)
{
    if (!list || !title || !title[0]) return NULL;
    for (int i = 0; i < n; i++) if (strcmp(list[i].title, title) == 0) return &list[i];
    return NULL;
}

/* ---- 저장소의 자료 ---- */
static pv_t loaded[PV_FILES];
static int n_loaded = -1;

static void load_all(void)
{
    n_loaded = 0;
    DIR *d = opendir(PV_DIR);
    if (!d) return;
    uint8_t *buf = malloc(PV_FILE_MAX);
    struct dirent *e;
    while (buf && n_loaded < PV_FILES && (e = readdir(d))) {
        size_t len = strlen(e->d_name);
        if (len < 5 || strcmp(e->d_name + len - 4, ".pvw") != 0) continue;
        char path[512];
        snprintf(path, sizeof path, "%s/%s", PV_DIR, e->d_name);
        FILE *f = fopen(path, "rb");
        if (!f) continue;
        size_t n = fread(buf, 1, PV_FILE_MAX, f);
        int too_big = n == PV_FILE_MAX;
        fclose(f);
        if (too_big || pv_decode(buf, n, &loaded[n_loaded]) != 0) continue;    /* 틀린 파일은 건너뛴다 */
        if (pv_lookup(loaded, n_loaded, loaded[n_loaded].title)) { pv_free(&loaded[n_loaded]); continue; }   /* 같은 이름이 둘이면 앞의 것 */
        n_loaded++;
    }
    free(buf);
    closedir(d);
}

const pv_t *pv_find(const char *title)
{
    if (n_loaded < 0) load_all();
    return pv_lookup(loaded, n_loaded, title);
}

int pv_key_spot(const pv_t *p, int w, int h, int *x, int *y)
{
    enum { NC = PV_SPOTS };
    const int m = 2;                                     /* 칸 가장자리에서 띄우는 칸 수 */
    if (!p || p->n < 1 || w < 1 || h < 1 || w + 2 * m > PANE_W || h + 2 * m > PANE_H) return -1;
    for (int s = 0; s < p->n; s++) if (!p->scene[s].px) return -1;
    /* 자리 후보(앞의 것일수록 먼저): 아래 왼쪽, 아래 오른쪽, 가운데 왼쪽, 가운데 오른쪽, 위 왼쪽, 위 오른쪽, 아래 가운데, 위 가운데 */
    const int R = PANE_W - w - m, B = PANE_H - h - m, MID = (PANE_H - h) / 2, C = (PANE_W - w) / 2;
    const int cx[NC] = { m, R, m, R, m, R, C, C }, cy[NC] = { B, B, MID, MID, m, m, B, m };
    if (p->spot >= 1 && p->spot <= NC) { *x = cx[p->spot - 1]; *y = cy[p->spot - 1]; return 0; }   /* 만드는 도구가 정해 두었다 */
    /* 붐비는 정도: 장면마다 그 장면에서 가장 흔한 색이 아닌 픽셀 하나에 1, 장면 사이에 바뀌는 픽셀(움직이는 것)은 장면마다 3을
     * 더 준다. 가만히 있는 무늬(벽, 바닥)보다 움직이는 것(사람, 장애물, 안내 글)을 가리지 않게 */
    static uint8_t busy[N_PX];
    memset(busy, 0, sizeof busy);
    for (int s = 0; s < p->n; s++) {
        const uint8_t *px = p->scene[s].px;
        int hist[256] = { 0 }, mode = 0;
        for (int i = 0; i < N_PX; i++) hist[px[i]]++;
        for (int c = 1; c < 256; c++) if (hist[c] > hist[mode]) mode = c;
        for (int i = 0; i < N_PX; i++) {
            if (px[i] != mode && busy[i] < 250) busy[i]++;
            if (px[i] != p->scene[0].px[i]) busy[i] |= 0x80;            /* 장면 사이에 바뀐다(장면 차례와 무관하다) */
        }
    }
    long score[NC] = { 0 };
    for (int k = 0; k < NC; k++)
        for (int yy = cy[k]; yy < cy[k] + h; yy++)
            for (int xx = cx[k]; xx < cx[k] + w; xx++) {
                uint8_t b = busy[yy * PANE_W + xx];
                score[k] += (b & 0x7F) + ((b & 0x80) ? 3 * p->n : 0);
            }
    int best = 0;
    for (int k = 1; k < NC; k++) if (score[k] < score[best]) best = k;
    *x = cx[best];
    *y = cy[best];
    return 0;
}

int pv_scene_at(const pv_t *p, double t, double *at)
{
    if (!p || p->n < 1) return -1;
    int total = 0;
    for (int s = 0; s < p->n; s++) total += p->scene[s].ms > 0 ? p->scene[s].ms : 1;
    if (t < 0.0) t = 0.0;
    double ms = t * 1000.0;
    ms -= (double)total * (double)(long long)(ms / (double)total);
    for (int s = 0; s < p->n; s++) {
        int d = p->scene[s].ms > 0 ? p->scene[s].ms : 1;
        if (ms < (double)d || s == p->n - 1) {
            if (at) *at = ms / 1000.0;
            return s;
        }
        ms -= (double)d;
    }
    return 0;
}
