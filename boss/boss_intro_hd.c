/* 보스전이 시작하기 전의 등장 컷(픽셀 그림, 2초). 글자 칸으로 보낼 때는 boss_view.c의 draw_warning이 그린다.
 *
 * 왼쪽에 거대 초파리, 오른쪽에 그 초파리의 뇌(ui/brain_art.c)를 놓는다. 이 초파리가 진짜 초파리 뇌의 배선(FlyWire)으로
 * 움직인다는 것이 게임의 바탕이라, 컷도 "진짜 뇌가 있는 상대"로 보이게 한다.
 *   0.00-0.25  아래위로 검은 띠가 들어오고, 어둠 속에서 초파리의 두 눈만 먼저 떠오른다
 *   0.25-0.55  WARNING이 가운데 위에 꽂히듯 나타나고(1.3배에서 1배로) 그 밑에 경고 띠와 한 줄
 *   0.45-1.00  왼쪽 위에서 빛이 쓸고 지나가며 초파리가 드러난다. 날개가 떨리기 시작한다
 *   0.90-1.50  초파리의 머리에서 뇌로 신호가 건너가고, 뉴런이 바깥의 시신경엽부터 안쪽으로 물결처럼 켜진다
 *   1.20       초파리 밑에 이름, 뇌 밑에 뉴런과 연결의 수
 *   1.50-1.90  아래에 체력 막대가 차오른다. 1.90에 한 번 하얗게 번쩍이고 검은 띠가 물러나기 시작한다
 * 색은 배경, 빨강, 노랑, 흰 글씨 넷과 초파리의 색, 뇌의 하늘색뿐이다. 한꺼번에 움직이는 것은 되도록 둘까지로 한다
 * (경고 띠는 초파리가 드러날 때까지만 흐른다).
 *
 * 초파리는 입장 화면의 글자 그림처럼 글자로 찍는다: 머리, 가슴, 배, 겹눈을 타원체로, 다리를 원기둥으로, 날개를
 * 비치는 판으로 두고, 글자 칸마다 앞에 있는 것을 찾아 왼쪽 위의 빛으로 밝기를 정한 뒤 그 밝기의 글자를 찍는다
 * (art_grid.h의 글자와 찍는 법). 자리는 모두 그림의 너비와 높이에 대한 비율이라 어느 배율에서도 같은 모습이다.
 * 글자 칸은 화면에 붙어 있고 초파리만 움직이므로, 움직이지 않는 곳은 장마다 똑같다(sixel.c는 바뀐 줄만 보낸다) */
#include "boss/boss_view.h"
#include "ui/hd.h"
#include "ui/art_grid.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define PI_F 3.14159265f
#define DEG  (PI_F / 180.0f)

static inline float sat(float v) { return art_clamp01(v); }
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static inline float smooth01(float t) { t = sat(t); return t * t * (3.0f - 2.0f * t); }
static inline float ease_out(float t) { t = sat(t); return 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t); }
static inline float ease_inout(float t) { t = sat(t); return t < 0.5f ? 4.0f * t * t * t : 1.0f - powf(-2.0f * t + 2.0f, 3.0f) / 2.0f; }
static inline float span(float t, float a, float b) { return sat((t - a) / (b - a)); }   /* a 전에는 0, b 뒤에는 1 */

typedef struct { float r, g, b; } c3;
static inline c3 HC(unsigned v) { return (c3){ (float)((v >> 16) & 255), (float)((v >> 8) & 255), (float)(v & 255) }; }
static inline c3 mixc(c3 a, c3 b, float t) { return (c3){ a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t }; }
static inline rgb_t RGB(c3 c)
{
    return hd_rgb((int)(c.r < 0 ? 0 : c.r > 255 ? 255 : c.r), (int)(c.g < 0 ? 0 : c.g > 255 ? 255 : c.g),
                  (int)(c.b < 0 ? 0 : c.b > 255 ? 255 : c.b));
}

static const c3 BG = { 10, 11, 16 }, INK = { 245, 241, 232 }, DIMC = { 138, 144, 166 }, RED = { 224, 38, 60 }, YEL = { 255, 194, 26 };

/* ---- 초파리 ------------------------------------------------------------------------------------------------- */
/* 모양은 머리 너비(U)를 1로 본 좌표로 적는다. 머리의 가운데가 (0, 0)이고 아래가 +다 */
typedef struct { float cx, cy, U, wing_beat, t; } pose_t;
typedef struct { int hit; c3 col; float nx, ny, nz; int mat; float spec; } hit_t;
enum { M_BODY, M_EYE, M_WING, M_DARK, M_LEG };
/* 자세. 기운 타원(겹눈, 날개)의 cos, sin은 여기서 한 번만 구한다(점마다 구하면 컷 한 장에 수십만 번이다) */
typedef struct {
    float J[3][2][8];
    int n_wing;
    float wing_w[8], wing_cs[2][8], wing_sn[2][8];
    float eye_cs[2], eye_sn[2];
} model_t;

/* 타원체를 앞에서 본 자리: 안이면 1과 겉면의 방향(n), 타원 안의 좌표(u, v: -1~1). (cs, sn)은 기운 각의 cos, sin */
static int ellip(float x, float y, float cx, float cy, float rx, float ry, float cs, float sn, float flat, float *u, float *v, float n[3])
{
    float dx = x - cx, dy = y - cy;
    float lu = (dx * cs + dy * sn) / rx, lv = (-dx * sn + dy * cs) / ry, q = lu * lu + lv * lv;
    if (q >= 1.0f) return 0;
    float w = sqrtf(1.0f - q), nx = lu * cs - lv * sn, ny = lu * sn + lv * cs, nz = w * flat, l = sqrtf(nx * nx + ny * ny + nz * nz);
    n[0] = nx / l; n[1] = ny / l; n[2] = nz / l;
    if (u) { *u = lu; *v = lv; }
    return 1;
}

/* 둥근 막대(다리 마디): 안이면 1과 겉면의 방향, 막대를 따라 간 몫(along) */
static int caps(float x, float y, float x0, float y0, float x1, float y1, float r0, float r1, float n[3], float *along)
{
    float vx = x1 - x0, vy = y1 - y0, l2 = vx * vx + vy * vy, s = l2 > 1e-9f ? sat(((x - x0) * vx + (y - y0) * vy) / l2) : 0.0f;
    float ex = x - x0 - vx * s, ey = y - y0 - vy * s, r = lerpf(r0, r1, s), d = sqrtf(ex * ex + ey * ey);
    if (d >= r) return 0;
    float k = d / r, w = sqrtf(1.0f - k * k);
    n[0] = d > 1e-9f ? ex / d * k : 0.0f; n[1] = d > 1e-9f ? ey / d * k : 0.0f; n[2] = w;
    if (along) *along = s;
    return 1;
}

static int in_poly(const float *p, int n, float x, float y)
{
    int in = 0;
    for (int i = 0, j = n - 1; i < n; j = i++)
        if ((p[2 * i + 1] > y) != (p[2 * j + 1] > y) &&
            x < (p[2 * j] - p[2 * i]) * (y - p[2 * i + 1]) / (p[2 * j + 1] - p[2 * i + 1]) + p[2 * i]) in = !in;
    return in;
}

static void model_pose(model_t *m, const pose_t *p)
{
    static const float legs[3][8] = {                       /* 마디 끝 넷: 뿌리, 무릎, 발목, 발끝 */
        { 0.22f, 0.35f, 0.52f, 0.50f, 0.15f, 0.60f, 0.05f, 0.52f },          /* 앞다리: 들어 안쪽으로 굽혔다 */
        { 0.30f, 0.30f, 0.70f, 0.13f, 0.79f, 0.56f, 0.91f, 0.62f },
        { 0.36f, 0.22f, 0.84f, 0.16f, 1.03f, 0.58f, 1.15f, 0.64f },
    };
    for (int k = 0; k < 3; k++)
        for (int s = 0; s < 2; s++) {
            float side = s ? 1.0f : -1.0f;
            for (int i = 0; i < 4; i++) { m->J[k][s][2 * i] = side * legs[k][2 * i]; m->J[k][s][2 * i + 1] = legs[k][2 * i + 1]; }
        }
    for (int e = 0; e < 2; e++) {                             /* 겹눈은 바깥 위로 12도 기울었다 */
        float side = e ? 1.0f : -1.0f;
        m->eye_cs[e] = cosf(-side * 12.0f * DEG);
        m->eye_sn[e] = sinf(-side * 12.0f * DEG);
    }
    /* 날개: 가만히 있거나, 떨리는 동안은 여러 각도를 평균한다(흔들려 번진 모습). 오른쪽 날개는 왼쪽을 뒤집은 각이다 */
    float base = -18.0f * DEG;
    m->n_wing = p->wing_beat <= 0.01f ? 1 : 6;
    for (int k = 0; k < m->n_wing; k++) {
        float a = m->n_wing == 1 ? base : base - 16.0f * DEG * p->wing_beat * (float)k / 5.0f;
        m->wing_w[k] = 1.0f / (float)m->n_wing;
        for (int s = 0; s < 2; s++) {
            float ra = s ? a : -a;
            m->wing_cs[s][k] = cosf(ra);
            m->wing_sn[s][k] = sinf(ra);
        }
    }
}

/* (x, y)에서 가장 앞에 있는 것. 부분마다 그것을 둘러싼 네모 밖이면 건너뛴다(한 장에 수만 점을 보므로).
 * 다리, 더듬이, 날개는 몸의 가운데 줄을 넘지 않으니 x와 같은 쪽의 것만 본다 */
static hit_t sample(const model_t *m, float x, float y)
{
    hit_t h = { 0 };
    float n[3], u, v, s, ax_ = fabsf(x);
    int near = x > 0.0f;                                      /* x와 같은 쪽(0: 왼쪽, 1: 오른쪽) */
    static const float BROW[8] = { 0.04f, -0.20f, 0.09f, -0.275f, 0.42f, -0.395f, 0.37f, -0.335f };
    for (int e = 0; e < 2 && ax_ < 0.62f && y > -0.37f && y < 0.29f; e++) {   /* 겹눈과 그 안쪽 위를 덮은 눈썹(찡그린 얼굴) */
        float side = e ? 1.0f : -1.0f, w[8];
        for (int i = 0; i < 4; i++) { w[2 * i] = side * BROW[2 * i]; w[2 * i + 1] = BROW[2 * i + 1]; }
        if (ellip(x, y, side * 0.29f, -0.04f, 0.25f, 0.32f, m->eye_cs[e], m->eye_sn[e], 0.75f, &u, &v, n)) {
            if (in_poly(w, 4, x, y)) return (hit_t){ 1, HC(0x3B1A10), n[0], n[1], n[2], M_DARK, 0 };
            /* 겹눈: 육각형의 낱눈마다 가운데가 밝다 */
            float hx = u * 7.0f, hy = v * 7.0f * 0.866f, row = floorf(hy), odd = fmodf(row, 2.0f) != 0.0f ? 0.5f : 0.0f;
            float col = floorf(hx + odd), fx = hx + odd - col - 0.5f, fy = hy - row - 0.5f;
            float facet = 1.0f - 0.35f * sat((fx * fx + fy * fy) * 3.2f);
            c3 c = mixc(HC(0xE23A2C), HC(0xA01E16), smooth01((v - 0.10f) / 0.25f));
            c = mixc(c, (c3){ c.r * 0.65f, c.g * 0.5f, c.b * 0.5f }, 1.0f - facet);
            return (hit_t){ 1, c, n[0], n[1], n[2], M_EYE, facet };
        }
    }
    for (int e = 0; e < 2 && ax_ < 0.43f && y > -0.40f && y < -0.19f; e++) {   /* 눈썹은 눈 안쪽의 머리 위에도 걸쳐 있다 */
        float side = e ? 1.0f : -1.0f, w[8];
        for (int i = 0; i < 4; i++) { w[2 * i] = side * BROW[2 * i]; w[2 * i + 1] = BROW[2 * i + 1]; }
        if (in_poly(w, 4, x, y)) return (hit_t){ 1, HC(0x3B1A10), 0, -0.3f, 0.95f, M_DARK, 0 };
    }
    if (ax_ < 0.38f && y > -0.68f && y < -0.30f) {           /* 더듬이: 짧은 마디와 가는 털 */
        float side = near ? 1.0f : -1.0f;
        if (caps(x, y, side * 0.07f, -0.36f, side * 0.11f, -0.46f, 0.032f, 0.026f, n, NULL))
            return (hit_t){ 1, HC(0x8A5A2C), n[0], n[1], n[2], M_LEG, 0 };
        for (int i = 0; i < 4; i++) {
            float q0 = (float)i / 4.0f, q1 = (float)(i + 1) / 4.0f;
            float ax = side * (0.11f + 0.20f * q0 + 0.04f * q0 * q0), ay = -0.46f - 0.24f * q0 + 0.06f * q0 * q0;
            float bx = side * (0.11f + 0.20f * q1 + 0.04f * q1 * q1), by = -0.46f - 0.24f * q1 + 0.06f * q1 * q1;
            if (caps(x, y, ax, ay, bx, by, 0.014f, 0.010f, n, NULL)) return (hit_t){ 1, HC(0x3B2414), n[0], n[1], n[2], M_LEG, 0 };
        }
    }
    if (ax_ < 0.12f && y > 0.28f && y < 0.46f) {               /* 주둥이와 그 끝의 두 쪽 */
        for (int e = 0; e < 2; e++)
            if (ellip(x, y, (e ? 1.0f : -1.0f) * 0.055f, 0.415f, 0.06f, 0.04f, 1, 0, 1.0f, NULL, NULL, n))
                return (hit_t){ 1, HC(0x5A3A1E), n[0], n[1], n[2], M_BODY, 0 };
        if (ellip(x, y, 0, 0.36f, 0.10f, 0.07f, 1, 0, 1.0f, NULL, NULL, n)) return (hit_t){ 1, HC(0x6B4423), n[0], n[1], n[2], M_BODY, 0 };
    }
    if (ellip(x, y, 0, 0, 0.5f, 0.425f, 1, 0, 0.8f, &u, &v, n)) {   /* 머리. 두 눈 사이는 밝은 얼굴 */
        c3 c = fabsf(x) < 0.11f && y > -0.30f && y < 0.30f ? HC(0xE3B46E) : HC(0xC9924A);
        return (hit_t){ 1, c, n[0], n[1], n[2], M_BODY, 0 };
    }
    for (int b = 0; b < 6 && ax_ < 0.45f && y > -0.85f && y < -0.35f; b++) {   /* 가슴 위의 센털 여섯 */
        float bx = -0.34f + 0.136f * (float)b, by = -0.42f - 0.35f * sqrtf(fmaxf(0.0f, 1.0f - (bx / 0.525f) * (bx / 0.525f))) + 0.04f;
        if (caps(x, y, bx, by, bx * 1.25f, by - 0.09f, 0.013f, 0.009f, n, NULL))
            return (hit_t){ 1, HC(0x2A1A12), n[0], n[1], n[2], M_LEG, 0 };
    }
    if (ellip(x, y, 0, -0.42f, 0.525f, 0.35f, 1, 0, 0.8f, &u, &v, n)) return (hit_t){ 1, HC(0xA8743A), n[0], n[1], n[2], M_BODY, 0 };
    static const float r[4] = { 0.030f, 0.024f, 0.019f, 0.015f };
    if (ax_ < 0.56f && y > 0.31f && y < 0.64f)               /* 앞다리는 배 앞에 */
        for (int sg = 0; sg < 3; sg++) {
            const float *J = m->J[0][near];
            if (caps(x, y, J[2 * sg], J[2 * sg + 1], J[2 * sg + 2], J[2 * sg + 3], r[sg] * 1.15f, r[sg + 1] * 1.15f, n, &s))
                return (hit_t){ 1, (s < 0.12f && sg > 0) ? HC(0x3B2414) : HC(0x6B4423), n[0], n[1], n[2], M_LEG, 0 };
        }
    if (ellip(x, y, 0, 0.55f, 0.35f, 0.175f, 1, 0, 0.9f, &u, &v, n)) {   /* 배와 그 위의 검은 띠 둘 */
        float b1 = smooth01((v + 0.30f) / 0.08f) * (1.0f - smooth01((v + 0.02f) / 0.08f));
        float b2 = smooth01((v - 0.28f) / 0.08f) * (1.0f - smooth01((v - 0.58f) / 0.08f));
        return (hit_t){ 1, mixc(HC(0xA8743A), HC(0x2B1A1F), fmaxf(b1, b2) * 0.92f), n[0], n[1], n[2], M_BODY, 0 };
    }
    if (ax_ > 0.26f && ax_ < 1.19f && y > 0.09f && y < 0.68f)   /* 가운데 다리와 뒷다리는 배 뒤에 */
        for (int k = 1; k < 3; k++)
            for (int sg = 0; sg < 3; sg++) {
                const float *J = m->J[k][near];
                if (caps(x, y, J[2 * sg], J[2 * sg + 1], J[2 * sg + 2], J[2 * sg + 3], r[sg] * 1.15f, r[sg + 1] * 1.15f, n, &s))
                    return (hit_t){ 1, (s < 0.12f && sg > 0) ? HC(0x3B2414) : HC(0x6B4423), n[0], n[1], n[2], M_LEG, 0 };
            }
    /* 날개: 납작하고 비친다. 굵은 맥 셋과 가로 맥 하나, 가장자리(떨리는 동안은 각도마다의 평균) */
    float cover = 0.0f, vein = 0.0f;
    for (int e = near; e == near && ax_ > 0.19f && ax_ < 1.91f && y > -1.26f && y < 0.46f; e++) {
        float side = e ? 1.0f : -1.0f;
        for (int k = 0; k < m->n_wing; k++) {
            if (!ellip(x, y, side * 1.05f, -0.40f, 0.85f, 0.275f, m->wing_cs[e][k], m->wing_sn[e][k], 1.0f, &u, &v, n)) continue;
            float wv = 0.0f, uu = side > 0 ? u : -u;
            static const float V[3][3] = { { -0.30f, -0.12f, 0.20f }, { 0.00f, 0.00f, 0.02f }, { 0.30f, 0.20f, 0.35f } };
            for (int i = 0; i < 3; i++) {
                float vy = V[i][0] + (V[i][2] - V[i][0]) * (uu + 1.0f) * 0.5f;
                if (fabsf(v - vy) < 0.05f) wv = 1.0f;
            }
            if (fabsf(uu - 0.08f) < 0.03f && v > -0.30f && v < 0.35f) wv = 1.0f;
            float edge = sat((sqrtf(u * u + v * v) - 0.90f) / 0.10f);
            cover += m->wing_w[k];
            vein += m->wing_w[k] * fmaxf(wv * 0.75f, edge);
        }
    }
    if (cover > 0.0f) return (hit_t){ 1, HC(0xCFE6F0), 0, 0, 1, M_WING, sat(cover) * 0.55f + vein * 0.55f };
    return h;
}

static art_glyphs_t fly_glyphs;

/* 초파리를 글자로 찍는다. light: 왼쪽 위에서 쓸고 지나가는 빛이 간 몫(0~1), eyes: 눈만 먼저 보이는 정도,
 * body: 몸이 보이는지(0이면 눈만) */
static void draw_fly(image_t *im, const pose_t *p, float light, float eyes, float body)
{
    const float GW = 5.5f / 1440.0f * (float)im->w, GH = 9.24f / 804.0f * (float)im->h, cell = GH * 1.25f;
    if (!art_glyphs_build(&fly_glyphs, cell)) return;
    model_t m;
    model_pose(&m, p);
    const float Lx = -0.42f, Ly = -0.50f, Lz = 0.757f, Hx = Lx, Hy = Ly, Hz = Lz + 1.0f, Hn = sqrtf(Hx * Hx + Hy * Hy + Hz * Hz);
    int c0 = (int)((p->cx - 1.95f * p->U) / GW), c1 = (int)((p->cx + 1.95f * p->U) / GW) + 1;
    int r0 = (int)((p->cy - 1.05f * p->U) / GH), r1 = (int)((p->cy + 0.80f * p->U) / GH) + 1;
    float sx0 = p->cx - 1.9f * p->U, sy0 = p->cy - 1.0f * p->U, span_d = (3.8f + 1.8f) * p->U * 0.7071f, soft = 0.45f * p->U;
    for (int r = r0; r <= r1; r++)
        for (int c = c0; c <= c1; c++) {
            /* 칸마다 3 x 3 점을 본다. 가는 것(다리, 더듬이)이 칸을 조금만 덮으면 옅은 글자가 된다 */
            float R = 0, G = 0, B = 0, lum = 0, wsum = 0, litsum = 0;
            int n_hits = 0, wing_hits = 0;
            for (int sy = 0; sy < 3; sy++)
                for (int sx = 0; sx < 3; sx++) {
                    float px = ((float)c + ((float)sx + 0.5f) / 3.0f) * GW, py = ((float)r + ((float)sy + 0.5f) / 3.0f) * GH;
                    hit_t h = sample(&m, (px - p->cx) / p->U, (py - p->cy) / p->U);
                    if (!h.hit) continue;
                    float l;
                    c3 col = h.col;
                    if (h.mat == M_WING) {
                        l = 0.07f + 0.40f * fmaxf(0.0f, h.spec - 0.5f) * 2.0f;     /* 막은 거의 안 보이고 맥과 가장자리만 */
                    } else {
                        float dif = fmaxf(0.0f, h.nx * Lx + h.ny * Ly + h.nz * Lz);
                        float rim = powf(1.0f - h.nz, 2.2f) * sat(0.4f - 0.6f * h.nx - 0.7f * h.ny);
                        l = 0.30f + 0.72f * dif + 0.45f * rim;
                        if (h.mat == M_EYE) {
                            float sp = powf(fmaxf(0.0f, (h.nx * Hx + h.ny * Hy + h.nz * Hz) / Hn), 60.0f);
                            l = 0.40f + 0.55f * dif * h.spec + 2.0f * sp;
                            col = mixc(col, HC(0xFFE3D6), sat(sp * 2.5f));
                        } else if (h.mat == M_DARK) {
                            l *= 0.45f;
                        } else {
                            col = mixc(col, HC(0xFFB46B), sat(rim * 0.9f));
                        }
                    }
                    /* 드러남: 눈은 처음부터 밝고, 나머지는 쓸고 지나가는 빛을 따라 밝아진다 */
                    float lit = 1.0f;
                    if (h.mat != M_EYE) {
                        float d = (px - sx0) * 0.7071f + (py - sy0) * 0.7071f;
                        lit = smooth01((light * (span_d + soft) - d) / soft);
                        if (body <= 0.0f) continue;
                    }
                    float vis = h.mat == M_EYE ? fmaxf(eyes, body) : body;
                    l = lerpf(0.05f, l, lit) * vis;
                    col = mixc((c3){ col.r * 0.25f, col.g * 0.2f, col.b * 0.2f }, col, lit);
                    R += col.r; G += col.g; B += col.b; lum += l; wsum += 1.0f; litsum += lit;
                    wing_hits += h.mat == M_WING;
                    n_hits++;
                }
            if (n_hits == 0) continue;
            float cov = (float)n_hits / 9.0f;
            R /= wsum; G /= wsum; B /= wsum;
            lum = sat(powf(sat(lum / wsum), 0.8f) * (0.35f + 0.65f * cov));
            if (lum < 0.035f) continue;
            /* 칸의 바탕: 그 색으로 옅게 물들인다(글자 사이로 빛이 번진 것처럼). 날개는 비치므로 물들이지 않고, 빛을 받은
             * 칸은 밝게만 한다. 빛이 아직 오지 않은 몸은 바탕을 어둡게 해서 그림자 모양이 먼저 보인다 */
            float k = lum * lum * 0.30f, lit_avg = litsum / wsum, wa = 0.9f * cov * (1.0f - (float)wing_hits / (float)n_hits);
            c3 wash = { R * k, G * k, B * k };
            if (lit_avg > 0.5f && wash.r + wash.g + wash.b < 3.0f * 14.0f) wa = 0.0f;
            if (wa > 0.0f) {
                rgb_t wc = RGB(wash);
                for (int y = (int)((float)r * GH); y < (int)((float)(r + 1) * GH); y++)
                    for (int x = (int)((float)c * GW); x < (int)((float)(c + 1) * GW); x++) hd_blend(im, x, y, wc, wa);
            }
            /* 글자: 밝기에 맞는 획. 같은 밝기여도 칸마다 조금 흩는다(넓은 면이 줄무늬로 보이지 않게). 시간에 따라서는
             * 바꾸지 않는다 */
            int i = (int)(lum * (float)(ART_LEVELS - 1) + 0.5f + (art_hash2(c * 31, r) - 0.5f) * 1.2f);
            i = i < 1 ? 1 : (i >= ART_LEVELS ? ART_LEVELS - 1 : i);
            float g = 0.50f + 0.65f * lum;
            art_glyph_put(im, &fly_glyphs, i, ((float)c + 0.5f) * GW, ((float)r + 0.5f) * GH,
                          art_q16(R * g), art_q16(G * g), art_q16(B * g), 0, im->h);
        }
}

/* ---- 글자와 띠 ---------------------------------------------------------------------------------------------- */
static void text(image_t *im, float x, float y, const char *s, c3 c, float cell, float a) { hd_text(im, x, y, s, RGB(c), cell, a); }

/* WARNING: 글자 사이를 15% 벌려 한 글자씩. 크기 s배로 가운데를 축으로. 글자를 다 그린 뒤 통째로 바탕 쪽으로 흐리게 한다
 * (글자마다 흐리게 하면 뒤의 빨간 그림자가 비쳐 분홍이 된다) */
#define WARN_H  0.10f                /* 대문자의 높이(그림 높이에 대한 비율) */
#define WARN_CY 0.155f               /* 가운데 높이 */
static float warning_w(float H) { float cell = WARN_H * H / 0.555f; return cell * 0.5f * 1.15f * 6.0f + cell * 0.48f; }
static void warning_word(image_t *im, float cx, float cy, float s, float a)
{
    const char *w = "WARNING";
    const float H = (float)im->h, cell = WARN_H * H / 0.555f * s, adv = cell * 0.5f * 1.15f;
    float total = adv * 6.0f + cell * 0.48f, x = cx - total * 0.5f, y = cy - cell * 0.31f, off = 0.006f * H * s;
    for (int i = 0; w[i]; i++) {
        char ch[2] = { w[i], 0 };
        text(im, x + (float)i * adv + off, y + off, ch, RED, cell, 1.0f);
    }
    for (int i = 0; w[i]; i++) {
        char ch[2] = { w[i], 0 };
        text(im, x + (float)i * adv, y, ch, INK, cell, 1.0f);
    }
    float m = 8.0f * H / 804.0f;
    if (a < 1.0f) hd_rect(im, x - m, y - m, total + off + 2.0f * m, cell * 0.62f + off + 2.0f * m, RGB(BG), 1.0f - a);
}

/* 경고 띠: 45도의 노랑과 검정 줄. off만큼 옆으로 흐른다 */
static void hazard(image_t *im, float x, float y, float w, float h, float off)
{
    const float period = h * 1.6f;
    for (int py = (int)y; py < (int)(y + h + 1.0f) && py < im->h; py++)
        for (int px = (int)x; px < (int)(x + w + 1.0f) && px < im->w; px++) {
            float cov = sat(fminf((float)px + 1.0f - x, 1.0f)) * sat(fminf(x + w - (float)px, 1.0f)) *
                        sat(fminf((float)py + 1.0f - y, 1.0f)) * sat(fminf(y + h - (float)py, 1.0f));
            if (cov <= 0.0f) continue;
            float u = fmodf((float)px + (float)py + off, period);
            if (u < 0.0f) u += period;
            float yel = u < period * 0.5f ? sat(fminf(u, period * 0.5f - u) + 0.5f)
                                          : 1.0f - sat(fminf(u - period * 0.5f, period - u) + 0.5f);
            hd_blend(im, px, py, RGB(mixc(BG, YEL, yel)), cov);
        }
}

/* ---- 컷 ------------------------------------------------------------------------------------------------------ */
#define FLY_X  0.29f                 /* 초파리: 머리의 가운데(그림 너비, 높이에 대한 비율), 머리 너비(높이에 대한 비율) */
#define FLY_Y  0.53f
#define FLY_U  0.22f
#define BR_X   0.725f                /* 뇌: 가운데, 너비(그림 너비에 대한 비율) */
#define BR_Y   0.505f
#define BR_W   0.34f
#define NAME_Y 0.715f                /* 이름과 뉴런 수의 줄 */

void boss_view_warning_hd(image_t *im, int age_ms, int hp, int phase2)
{
    if (!im || im->w < SCREEN_W) return;
    const float W = (float)im->w, H = (float)im->h, k = W / 1440.0f, T = (float)age_ms / 1000.0f;
    hd_fill(im, RGB(BG));

    /* 초파리: 어둠 속의 눈, 그리고 쓸고 지나가는 빛(0.45-1.00). 드러나는 동안 조금 다가오고(0.92배에서 1배로),
     * 그 뒤로는 떠서 아래위로 흔들리고 날개가 떨린다 */
    pose_t p;
    float scale = 0.92f + 0.08f * ease_out(span(T, 0.45f, 1.00f)), U = FLY_U * H * scale;
    float bob = T > 0.45f ? 0.012f * 1.5f * FLY_U * H * sinf((T - 0.45f) * 2.0f * PI_F / 0.67f) : 0.0f;
    p.cx = W * FLY_X; p.cy = FLY_Y * H + bob; p.U = U; p.t = T;
    p.wing_beat = smooth01((T - 0.70f) / 0.30f);
    draw_fly(im, &p, ease_inout(span(T, 0.45f, 1.00f)), ease_out(span(T, 0.05f, 0.25f)), T >= 0.45f ? 1.0f : 0.0f);

    /* 뇌가 깨어난다: 초파리의 머리에서 뇌로 신호가 건너가고(0.90-1.05) 뉴런이 물결처럼 켜진다 */
    float bx = W * BR_X, by = BR_Y * H, bw = W * BR_W;
    float hx = p.cx + 0.56f * U, hy = FLY_Y * H - 0.02f * U, ex = bx - bw * 0.5f + 8.0f * k, ey = by + 6.0f * k;
    if (T >= 0.90f && T < 1.35f) {
        float q = ease_inout(span(T, 0.90f, 1.05f)), fade = 1.0f - span(T, 1.10f, 1.35f);
        float px = lerpf(hx, ex, q), py = lerpf(hy, ey, q);
        hd_line(im, hx, hy, px, py, 2.0f * k, hd_rgb(111, 227, 240), 0.45f * fade);
        if (T < 1.10f) {
            hd_ellipse(im, px, py, 9.0f * k, 9.0f * k, hd_rgb(111, 227, 240), 0.25f);
            hd_ellipse(im, px, py, 4.0f * k, 4.0f * k, hd_rgb(239, 255, 255), 1.0f);
        }
    }
    if (T >= 1.05f) brain_art(im, bx, by, bw, T - 1.05f, T);

    /* WARNING이 꽂힌다(0.25-0.37). 경고 띠는 0.90까지만 흐르고, 1.00-1.15에 글자와 띠가 55%로 흐려진다 */
    if (T >= 0.25f) {
        float q = ease_out(span(T, 0.25f, 0.37f)), s = 1.3f - 0.3f * q, a = q * (1.0f - 0.45f * span(T, 1.00f, 1.15f));
        float cy = WARN_CY * H, ww = warning_w(H), sy = cy + WARN_H * H * 0.5f + 0.014f * H, sh = 0.022f * H;
        warning_word(im, W * 0.5f, cy, s, a);
        hazard(im, W * 0.5f - ww * 0.5f, sy, ww, sh, -60.0f * k * (fminf(T, 0.90f) - 0.25f));
        if (a < 1.0f) hd_rect(im, W * 0.5f - ww * 0.5f - 2.0f * k, sy, ww + 4.0f * k, sh + k, RGB(BG), 1.0f - a);
        const char *sub = phase2 ? "보스전 2페이즈 · 거대 초파리와 3D 싸움" : "거대 초파리 접근 중";
        float sc = 0.034f * H;
        text(im, W * 0.5f - hd_text_w(sub, sc) * 0.5f, sy + sh + 0.014f * H, sub, YEL, sc, a);
    }

    /* 초파리 밑에 이름(1.20부터), 뇌 밑에 뉴런과 연결의 수(물결이 끝나면 흐린 색에서 흰색으로) */
    if (T >= 1.20f) {
        float q = ease_out(span(T, 1.20f, 1.40f)), nc = 0.07f * H, fc = 0.03f * H, rise = (1.0f - q) * 10.0f * k;
        const char *name = "거대 초파리", *facts = "뉴런 138,639개 · 연결 1,509만 개";
        text(im, W * FLY_X - hd_text_w(name, nc) * 0.5f, NAME_Y * H + rise, name, INK, nc, q);
        text(im, bx - hd_text_w(facts, fc) * 0.5f, NAME_Y * H + (nc - fc) * 0.5f + rise, facts,
             mixc(DIMC, INK, span(T, 1.45f, 1.60f)), fc, q);
    }

    /* 체력 막대(1.50-1.90). 1.90에 한 번 하얗게 번쩍인다 */
    if (T >= 1.50f) {
        float bwid = 0.64f * W, bh = 0.022f * H, bx0 = (W - bwid) * 0.5f, by0 = 0.86f * H;
        float f = ease_inout(span(T, 1.50f, 1.90f)), flash = sat(1.0f - fabsf(T - 1.94f) / 0.05f), in = span(T, 1.50f, 1.56f);
        hd_rrect(im, bx0, by0, bwid, bh, bh * 0.5f, hd_rgb(27, 30, 43), in);
        if (f > 0.0f) {
            float fw = fmaxf(bwid * f, bh);
            hd_rrect(im, bx0, by0, fw, bh, bh * 0.5f, RGB(mixc(RED, INK, flash)), 1.0f);
            if (f < 1.0f) hd_rrect(im, bx0 + fw - 0.004f * W, by0, 0.004f * W, bh, k, RGB(INK), 1.0f);
        }
        char line[32];
        snprintf(line, sizeof line, "체력 %d", (int)((float)hp * f + 0.5f));
        float lc = 0.03f * H;
        text(im, bx0 + bwid - hd_text_w(line, lc), by0 - lc - 0.012f * H, line, INK, lc, 0.9f * in);
    }

    /* 아래위의 검은 띠: 들어오고(0-0.25), 1.90부터 물러나기 시작한다 */
    float bar = 0.09f * H * (ease_out(span(T, 0.0f, 0.25f)) - 0.4f * ease_out(span(T, 1.90f, 2.0f)));
    if (bar > 0.0f) {
        hd_rect(im, 0.0f, 0.0f, W, bar, hd_rgb(0, 0, 0), 1.0f);
        hd_rect(im, 0.0f, H - bar, W, bar, hd_rgb(0, 0, 0), 1.0f);
    }
}
