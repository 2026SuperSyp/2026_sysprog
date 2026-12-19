/* brain3d.c : 점으로 된 입체 뇌. 무엇이 보이는지와 자료 파일의 형식은 brain3d.h와 tools/brain_points.c에 있다.
 *
 * 돌리기: 세로축으로 돌리고(틱마다 B3_ANG / B3_TURN_TICKS씩) 위에서 15도 내려다본다. 정수 연산과 미리 계산한 사인표(1024칸,
 * 14비트)만 쓴다. 깊이로 정렬하지 않는다: 점마다 가까운 정도를 밝기로 쌓아서 앞뒤가 보이게 한다.
 * 크기: 읽을 때 점들을 싼 상자의 가운데와, 세로축에서 상자의 가장 먼 모서리의 거리(R), 가운데에서 상자의 위아래 끝의 거리(HY)를 잰다. 어느 각도에서도
 * 가로는 2R, 세로는 2(HY cos15 + R sin15) 안에 들므로 이것이 네모에 들게 줄인다.
 * 뇌의 값: 뇌 지도는 앞에서 본 칸이라 칸의 발화를 그 칸에 든 점 모두에(깊이와 상관없이) 칠한다. 집단의 자극과 반응은 그 집단의
 * 점과 중심에 칠한다. 둘 다 서버가 보낸 값 그대로다. */
#include "ui/brain3d.h"
#include "ui/brain_fx.h"
#include "brain.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SIN_ONE  16384           /* 사인표의 1 */
#define TILT_S   4240            /* sin 15도 x 16384 */
#define TILT_C   15826           /* cos 15도 x 16384 */
#define CMD_FIRE 0.49f           /* 명령이 기준을 넘었다(ui/brain_fx.c의 CMD_ON과 같다) */

static const rgb_t BG = { 0x12, 0x14, 0x22 }, DOT = { 0x7a, 0x96, 0xe0 }, SENSE = { 0x4c, 0xb8, 0xff }, INK = { 0x1c, 0x16, 0x30 },
                   PAPER = { 0xff, 0xff, 0xff };
static const rgb_t FIRE[3] = { { 0xa0, 0x4c, 0x18 }, { 0xff, 0x8c, 0x28 }, { 0xff, 0xf2, 0x80 } };   /* 약함, 보통, 강함 */

static struct {
    int tried, n, nc;
    int16_t *dx, *dy, *dz;       /* 가운데에서 잰 자리 */
    int16_t *cell;               /* 뇌 지도의 칸(없으면 -1) */
    uint8_t *grp;                /* 집단 + 1(0이면 없음) */
    int has_c[BRAIN_GROUP_COUNT];
    int16_t cx[BRAIN_GROUP_COUNT], cy[BRAIN_GROUP_COUNT], cz[BRAIN_GROUP_COUNT];
    int r, hy, mx, my, mz;          /* 가운데에서 가장 먼 가로-깊이 거리, 가장 먼 세로 거리, 가운데(자료 단위) */
    int sn[B3_ANG];
} D;

static rgb_t mix(rgb_t a, rgb_t b, float k)
{
    if (k < 0.0f) k = 0.0f;
    if (k > 1.0f) k = 1.0f;
    return (rgb_t){ (uint8_t)((float)a.r + (float)(b.r - a.r) * k + 0.5f), (uint8_t)((float)a.g + (float)(b.g - a.g) * k + 0.5f),
                    (uint8_t)((float)a.b + (float)(b.b - a.b) * k + 0.5f) };
}

int brain3d_points(void) { return D.n; }
int brain3d_centers(void) { return D.nc; }

int brain3d_load(const char *path)
{
    if (D.tried) return D.n;
    D.tried = 1;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    uint8_t h[16];
    uint32_t n = 0;
    uint16_t nc = 0;
    uint8_t *raw = NULL;
    if (fread(h, 1, 16, f) != 16 || memcmp(h, "SSPB", 4) != 0 || h[4] != 1) goto bad;
    memcpy(&n, h + 8, 4);
    memcpy(&nc, h + 12, 2);
    if (n == 0 || n > 400000 || nc > BRAIN_GROUP_COUNT) goto bad;
    raw = malloc(4 * (size_t)n + 4 * (size_t)nc);
    if (!raw || fread(raw, 1, 4 * (size_t)n + 4 * (size_t)nc, f) != 4 * (size_t)n + 4 * (size_t)nc) goto bad;
    fclose(f);
    f = NULL;
    D.dx = malloc(sizeof(int16_t) * n); D.dy = malloc(sizeof(int16_t) * n); D.dz = malloc(sizeof(int16_t) * n);
    D.cell = malloc(sizeof(int16_t) * n); D.grp = malloc(n);
    if (!D.dx || !D.dy || !D.dz || !D.cell || !D.grp) goto bad;
    int x0 = 255, x1 = 0, y0 = 255, y1 = 0, z0 = 255, z1 = 0;
    for (uint32_t i = 0; i < n; i++) {
        const uint8_t *q = raw + 4 * (size_t)i;
        if (q[0] < x0) x0 = q[0];
        if (q[0] > x1) x1 = q[0];
        if (q[1] < y0) y0 = q[1];
        if (q[1] > y1) y1 = q[1];
        if (q[2] < z0) z0 = q[2];
        if (q[2] > z1) z1 = q[2];
    }
    int mx = (x0 + x1) / 2, my = (y0 + y1) / 2, mz = (z0 + z1) / 2;
    D.mx = mx; D.my = my; D.mz = mz;
    /* 크기는 점들을 싼 상자로 잰다: 상자 안의 어느 자리도 네모에 든다 */
    long ax = x1 - mx > mx - x0 ? x1 - mx : mx - x0, az = z1 - mz > mz - z0 ? z1 - mz : mz - z0;
    long r2 = ax * ax + az * az;
    D.hy = y1 - my > my - y0 ? y1 - my : my - y0;
    for (uint32_t i = 0; i < n; i++) {
        const uint8_t *q = raw + 4 * (size_t)i;
        D.dx[i] = (int16_t)(q[0] - mx); D.dy[i] = (int16_t)(q[1] - my); D.dz[i] = (int16_t)(q[2] - mz);
        int cx, cy;
        D.cell[i] = brain_fx_cell(q[0], q[1], &cx, &cy) ? (int16_t)(cy * BRAIN_MAP_W + cx) : -1;
        D.grp[i] = q[3] <= BRAIN_GROUP_COUNT ? q[3] : 0;
    }
    D.r = (int)ceil(sqrt((double)r2)) + 1;
    for (int k = 0; k < nc; k++) {
        const uint8_t *q = raw + 4 * (size_t)n + 4 * (size_t)k;
        if (q[0] >= BRAIN_GROUP_COUNT) continue;
        D.has_c[q[0]] = 1;
        D.cx[q[0]] = (int16_t)(q[1] - mx); D.cy[q[0]] = (int16_t)(q[2] - my); D.cz[q[0]] = (int16_t)(q[3] - mz);
    }
    for (int a = 0; a < B3_ANG; a++) D.sn[a] = (int)lround(sin(2.0 * 3.14159265358979 * a / B3_ANG) * SIN_ONE);
    free(raw);
    D.n = (int)n;
    D.nc = nc;
    return D.n;
bad:
    if (f) fclose(f);
    free(raw);
    free(D.dx); free(D.dy); free(D.dz); free(D.cell); free(D.grp);
    D.dx = D.dy = D.dz = D.cell = NULL;
    D.grp = NULL;
    D.n = D.nc = 0;
    return 0;
}

int brain3d_angle(int tick)
{
    long a = (long)(tick < 0 ? 0 : tick) * B3_ANG / B3_TURN_TICKS;
    return (int)(a % B3_ANG);
}

/* 네모 w x h에 드는 배율(16비트 고정 소수점) */
static long fit_k(int w, int h)
{
    long half_h = ((long)D.hy * TILT_C + (long)D.r * TILT_S) / SIN_ONE + 1;
    long kw = ((long)(w - 1) << 16) / (2L * D.r), kh = ((long)(h - 1) << 16) / (2L * half_h);
    return kw < kh ? kw : kh;
}

/* 가운데에서 잰 자리를 돌려 놓는다 */
static void place(int dx, int dy, int dz, int ang, long k, int w, int h, int *sx, int *sy, int *near)
{
    int s = D.sn[ang], c = D.sn[(ang + B3_ANG / 4) % B3_ANG];
    long X = ((long)dx * c - (long)dz * s) / SIN_ONE, Z = ((long)dx * s + (long)dz * c) / SIN_ONE;   /* Z: 멀수록 크다 */
    long Y = ((long)dy * TILT_C - Z * TILT_S) / SIN_ONE;                                                /* 먼 것이 위로 */
    long far = (Z * TILT_C + (long)dy * TILT_S) / SIN_ONE;
    *sx = (int)((w - 1) / 2 + X * k / 65536);       /* 0 쪽으로 버린다: 양쪽 끝이 (w - 1) / 2를 넘지 않는다 */
    *sy = (int)((h - 1) / 2 + Y * k / 65536);
    long nr = 128 - far * 128 / (D.r + D.hy);
    *near = (int)(nr < 0 ? 0 : (nr > 256 ? 256 : nr));
}


void brain3d_project(int x, int y, int z, int ang, int w, int h, int *sx, int *sy, int *near)
{
    if (!D.n) { *sx = w / 2; *sy = h / 2; *near = 128; return; }
    place(x - D.mx, y - D.my, z - D.mz, ((ang % B3_ANG) + B3_ANG) % B3_ANG, fit_k(w, h), w, h, sx, sy, near);
}

/* 명령 종류의 집단 가운데 중심이 있는 것들(좌우). 반응이 큰 것부터 */
static int kind_groups(int kind, int *out)
{
    int n = 0;
    for (int g = 0; g < BRAIN_GROUP_COUNT && n < 4; g++)
        if (D.has_c[g] && brain_fx_kind(g) == kind) out[n++] = g;
    return n;
}

/* 고리: 반지름 r 픽셀. 바깥 테는 어둡게, 고리는 line, 속은 fill을 fa만큼 */
static void ring(image_t *im, int cx, int cy, int r, rgb_t line, rgb_t fill, float fa, int x0, int y0, int x1, int y1)
{
    for (int y = cy - r - 1; y <= cy + r + 1; y++)
        for (int x = cx - r - 1; x <= cx + r + 1; x++) {
            if (x < x0 || y < y0 || x >= x1 || y >= y1) continue;     /* 네모 밖은 그리지 않는다 */
            int d2 = (x - cx) * (x - cx) + (y - cy) * (y - cy);
            uint8_t *o = im->px + ((size_t)y * (size_t)im->w + (size_t)x) * 3;
            rgb_t c = { o[0], o[1], o[2] };
            if (d2 <= (r - 2) * (r - 2)) { if (fa > 0.0f) c = mix(c, fill, fa); }
            else if (d2 <= (r - 1) * (r - 1) + 1) c = line;
            else if (d2 <= (r + 1) * (r + 1)) c = mix(c, INK, 0.7f);
            else continue;
            o[0] = c.r; o[1] = c.g; o[2] = c.b;
        }
}

int brain3d_spot(int g, int x, int y, int w, int h, int tick, int *gx, int *gy)
{
    if (!brain3d_load(B3_PATH) || g < 0 || g >= BRAIN_GROUP_COUNT || !D.has_c[g]) return 0;
    int sx, sy, nr;
    place(D.cx[g], D.cy[g], D.cz[g], brain3d_angle(tick), fit_k(w, h), w, h, &sx, &sy, &nr);
    *gx = x + sx;
    *gy = y + sy;
    return 1;
}

int brain3d_draw(px_t *p, int x, int y, int w, int h, int tick, const brain3d_act_t *a)
{
    if (!brain3d_load(B3_PATH) || !p || !p->im || w < 4 || h < 4) return 0;
    image_t *im = p->im;
    int s = p->s, X0 = p->ox + x * s, Y0 = p->oy + y * s, W = w * s, H = h * s;
    if (X0 < 0 || Y0 < 0 || X0 + W > im->w || Y0 + H > im->h) return 0;
    static float *base, *fw, *sw;
    static uint8_t *fl;
    static size_t cap;
    size_t np = (size_t)W * (size_t)H;
    if (np > cap) {
        float *b = realloc(base, np * sizeof *b), *f = realloc(fw, np * sizeof *f), *q = realloc(sw, np * sizeof *q);
        uint8_t *l = realloc(fl, np);
        if (b) base = b;
        if (f) fw = f;
        if (q) sw = q;
        if (l) fl = l;
        if (!b || !f || !q || !l) return 0;
        cap = np;
    }
    memset(base, 0, np * sizeof *base);
    memset(fw, 0, np * sizeof *fw);
    memset(sw, 0, np * sizeof *sw);
    memset(fl, 0, np);
    const brain_map_t *m = a ? a->map : NULL;
    if (m && (m->w != BRAIN_MAP_W || m->h != BRAIN_MAP_H || !m->heat)) m = NULL;
    const float *stim = a ? a->stim : NULL;
    int ang = brain3d_angle(tick);
    long k = fit_k(W, H);
    /* 점마다: 가까운 정도를 밝기로 쌓고, 발화한 칸이면 세기의 단계와 가장 가까운 정도를, 자극받은 집단이면 자극을 */
    for (int i = 0; i < D.n; i++) {
        int sx, sy, nr;
        place(D.dx[i], D.dy[i], D.dz[i], ang, k, W, H, &sx, &sy, &nr);
        size_t o = (size_t)sy * (size_t)W + (size_t)sx;
        float wgt = 0.3f + 0.7f * (float)nr * (1.0f / 256.0f);
        base[o] += wgt;
        if (m && D.cell[i] >= 0) {
            float hv = m->heat[D.cell[i]];
            int lv = hv >= 40.0f ? 3 : (hv >= 15.0f ? 2 : (hv >= 4.0f ? 1 : 0));   /* 앞에서 본 뇌(ui/brain_fx.c)의 단계와 같다 */
            if (lv) {
                int sp = lv == 3 ? 2 : 1;                   /* 강한 발화는 점이 크다(2x2) */
                for (int dy = 0; dy < sp; dy++)
                    for (int dx = 0; dx < sp; dx++) {
                        if (sx + dx >= W || sy + dy >= H) continue;
                        size_t q = o + (size_t)dy * (size_t)W + (size_t)dx;
                        if (lv > fl[q]) fl[q] = (uint8_t)lv;
                        if (wgt > fw[q]) fw[q] = wgt;
                    }
            }
        }
        int g = D.grp[i] - 1;
        if (stim && g >= 0) {
            int kd = brain_fx_kind(g);
            if (kd >= 0 && kd < BFX_SENSES && stim[g] >= 0.1f) {
                float v = stim[g] * wgt;
                for (int dy = 0; dy < 2; dy++)
                    for (int dx = 0; dx < 2; dx++)
                        if (sx + dx < W && sy + dy < H && v > sw[o + (size_t)dy * (size_t)W + (size_t)dx]) sw[o + (size_t)dy * (size_t)W + (size_t)dx] = v;
            }
        }
    }
    /* 칠하기. 점이 쌓인 정도는 픽셀이 작을수록(배율이 클수록) 적으므로 배율로 맞춘다 */
    float kb = 0.0045f * (float)(s * s);
    for (int yy = 0; yy < H; yy++) {
        uint8_t *row = im->px + ((size_t)(Y0 + yy) * (size_t)im->w + (size_t)X0) * 3;
        for (int xx = 0; xx < W; xx++) {
            size_t o = (size_t)yy * (size_t)W + (size_t)xx;
            float b = base[o] * kb;
            rgb_t c = BG;
            if (b > 0.0f) c = mix(BG, DOT, b > 1.0f ? 1.0f : sqrtf(b));
            if (fl[o]) c = mix(c, FIRE[fl[o] - 1], 0.35f + 0.65f * fw[o]);
            if (sw[o] > 0.0f) c = mix(c, SENSE, 0.4f + 0.6f * sw[o]);
            row[3 * xx] = c.r; row[3 * xx + 1] = c.g; row[3 * xx + 2] = c.b;
        }
    }
    /* 명령 뉴런: 집단 중심에 흰 고리. 반응이 기준을 넘으면 속이 그 색으로 밝다. 반응이 있는 것 둘까지 이름표 */
    const float *rate = a ? a->rate : NULL;
    float bv[BFX_KINDS];
    int bx[BFX_KINDS], by[BFX_KINDS], r = s + 1;   /* 명령 뉴런들은 가운데에 모여 있어 고리를 작게 */
    for (int kd = 0; kd < BFX_KINDS; kd++) bv[kd] = -1.0f;
    for (int kd = BFX_SENSES; kd < BFX_KINDS; kd++) {
        int gs[4], ng = kind_groups(kd, gs);
        for (int j = 0; j < ng; j++) {
            int g = gs[j], sx, sy, nr;
            place(D.cx[g], D.cy[g], D.cz[g], ang, k, W, H, &sx, &sy, &nr);
            float v = rate ? rate[g] : 0.0f;
            rgb_t col = brain_fx_color(kd);
            ring(im, X0 + sx, Y0 + sy, r, v >= 0.2f ? PAPER : mix(PAPER, BG, 0.45f), mix(col, PAPER, v >= CMD_FIRE ? 0.35f : 0.0f),
                 v >= CMD_FIRE ? 1.0f : (v >= 0.2f ? v : 0.0f), X0, Y0, X0 + W, Y0 + H);
            if (v > bv[kd]) { bv[kd] = v; bx[kd] = X0 + sx; by[kd] = Y0 + sy; }
        }
    }
    int lab_k[2] = { -1, -1 }, lab_x[2] = { 0, 0 }, lab_y[2] = { 0, 0 };
    for (int q = 0; q < 1; q++) {                        /* 반응이 0.2 이상인 것 가운데 가장 큰 것 하나(모여 있어 둘이면 겹친다) */
        int best = -1;
        for (int kd = BFX_SENSES; kd < BFX_KINDS; kd++)
            if (bv[kd] >= 0.2f && kd != lab_k[0] && (best < 0 || bv[kd] > bv[best])) best = kd;
        if (best < 0) break;
        lab_k[q] = best; lab_x[q] = bx[best]; lab_y[q] = by[best];
    }
    for (int q = 0; q < 2; q++) {
        if (lab_k[q] < 0) continue;
        const char *nm = brain_fx_neuron(lab_k[q]);
        float ts = 3.4f, tw = tx_w(ts, nm);
        float gx = (float)(lab_x[q] - p->ox) / (float)s, gy = (float)(lab_y[q] - p->oy) / (float)s;
        float lx = gx + (float)r / (float)s + 0.6f;
        if (lx + tw > (float)(x + w) - 1.0f) lx = gx - (float)r / (float)s - 0.6f - tw;
        if (lx < (float)x + 1.0f) lx = (float)x + 1.0f;                  /* 테까지 네모 안에 */
        float ly = gy - ts * 0.5f - 0.3f;
        if (ly < (float)y + 1.0f) ly = (float)y + 1.0f;
        if (ly + ts > (float)(y + h) - 1.0f) ly = (float)(y + h) - 1.0f - ts;
        tx_ink_t ink = { brain_fx_color(lab_k[q]), INK, 1, 1, 0 };
        tx(p, lx, ly, ts, nm, &ink);
    }
    return 1;
}
