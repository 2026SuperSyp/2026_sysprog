/* 보스전 그리기(픽셀 그림). 화면을 Sixel 그림으로 보낼 때 쓴다. 글자 칸으로 보낼 때는 boss_view.c가 그린다.
 *
 * 그리는 것은 boss_view.c와 같다. 다른 점은 색과 해상도가 넉넉하다는 것이다. 그래서
 *   - 3D 화면이 그림 전체를 쓰고, 상태 표시는 그 위에 작게 띄운다(둠 같은 1인칭 게임의 배치).
 *   - 맵이 셋(경북대 IT대학 강의실, 일청담 광장, 밤의 IT대학 실습실, 이 파일의 "3D 싸움의 맵 셋" 부분)이다. 방의 구조는 같고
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

/* ---- 3D 싸움의 맵 셋(boss.h의 BOSS_ARENA_*) --------------------------------------------- */
/* boss_view_hd.c가 들여 쓴다(그 파일의 작은 함수들과 전역 값을 같이 쓴다). 셋 모두 경북대이고 방의 구조(벽과 상자의 자리,
 * 크기)는 같다. 칠하는 것만 다르다.
 *   강의실(BOSS_ARENA_CLASS): IT대학 강의실(낮). 앞 벽에 칠판(ELEC462 시스템프로그래밍 판서)과 교표, 빔 프로젝터 화면(초파리
 *      뇌의 활동), 동쪽 벽의 큰 창 밖으로 캠퍼스(돔 지붕의 본관, 유리 건물), 바닥에 창 모양의 햇빛(상자가 가린 곳은 그늘),
 *      뒤 벽에 교표와 KNU가 든 흰 현수막. 상자는 책장과 사물함
 *   광장(BOSS_ARENA_PLAZA): 일청담(사진을 따랐다, 그 절의 설명). 하늘, 회색 돌판과 붉은 벽돌 보행로. 북쪽과 동쪽은 흰 난간
 *      너머의 옥빛 연못, 북쪽 연못 가운데의 분수(짙은 회색 받침과 청동빛 조형물, 둘레의 고리에서 가운데로 휘어 떨어지는
 *      물줄기), 나무 사이로 본관과 KNU 돌 글자, 멀리 급수탑과 유리 건물. 남쪽과 서쪽은 벤치, 가로등, 나무. 상자는 둥근 돌
 *      벤치에 둘러싸인 벚나무와 수양버들
 *   실습실(BOSS_ARENA_LAB): 밤의 IT대학 실습실. 앞 벽의 모니터 벽에 초파리 뇌의 활동, 동쪽 창 밖의 밤 캠퍼스, 뒤 벽의
 *      화이트보드 판서와 'IT대학 실습실' 팻말, 서쪽 벽의 모니터 줄과 교표 포스터. 상자는 서버 랙
 * 교표와 KNU 워드마크는 학교의 UI 안내(en.knu.ac.kr의 Symbols)에 실린 모양과 비율을 식으로 옮겨 그린다: 다섯 꽃잎의 테두리,
 * 그 안의 원, 원 안의 별 여섯과 첨성대(가로 막대 여덟), 그리고 KNU 글자. 색은 KNU RED 하나이고 흰 바탕 위에만 놓는다.
 * 벽면의 가로 자리 u는 방 안에서 그 벽을 볼 때 왼쪽에서 오른쪽으로 늘어난다(바깥 벽은 1~17칸, 상자의 면은 0~2칸).
 * h는 바닥에서 잰 높이(칸)다 */
static int arena;                                    /* 지금 그리는 맵 */
static int bg_reset;                                 /* 1이면 적어 둔 배경을 버린다(맵이 바뀌었거나 미리보기를 그렸다) */

static const col_t KNU_RED = { 218, 34, 41 }, KNU_GRAY = { 128, 126, 122 }, KNU_INK = { 77, 77, 79 };   /* 지정색, 로고타입 글씨(K80) */

static inline col_t rgbc(float r, float g, float b) { return (col_t){ r, g, b }; }
static inline float cover(float sd, float ppu) { return clamp01(0.5f - sd * ppu); }      /* sd: 가장자리까지(안이 음수) */
static inline float box_sd(float u, float h, float u0, float u1, float h0, float h1)
{
    return maxf(maxf(u0 - u, u - u1), maxf(h0 - h, h - h1));
}
static inline float fract(float v) { return v - floorf(v); }
/* 덮는 정도가 a인 색 c를 아래(색 bc, 덮는 정도 ba)에 얹는다 */
static inline void layer(col_t *bc, float *ba, col_t c, float a)
{
    if (a <= 0.0f) return;
    float na = *ba + (1.0f - *ba) * a;
    *bc = cmix(*bc, c, a / maxf(na, 1e-4f));
    *ba = na;
}
/* 앞의 것(색 fc, 덮는 정도 fa)을 뒤의 것(bc, ba) 위에 놓은 결과 */
static inline col_t over2(col_t fc, float fa, col_t bc, float ba, float *a)
{
    *a = fa + (1.0f - fa) * ba;
    return cmix(bc, fc, fa / maxf(*a, 1e-4f));
}

/* ---- 경북대 교표와 워드마크 ---- */
/* 교표: 안내 그림(200 x 200)의 좌표 그대로. 원의 가운데가 (100, 107)이고 y는 아래로 늘어난다. 꽃잎의 바깥 테두리는 꽃잎의
 * 축에서 벌어진 각(도)마다의 반지름으로 적었다(뾰족한 끝, 평평한 머리, 둥근 어깨, 원에 닿는 골). 선의 굵기는 8이다 */
static const float PETAL_A[8] = { 0.0f, 4.7f, 10.7f, 16.7f, 24.4f, 30.0f, 34.5f, 36.0f };
static const float PETAL_R[8] = { 103.5f, 97.5f, 96.5f, 94.0f, 82.0f, 77.0f, 73.0f, 62.0f };
static const float BAR_Y[8] = { -15.5f, -7.0f, 2.0f, 10.5f, 19.0f, 28.0f, 36.5f, 45.0f };      /* 첨성대: 막대의 가운데(원의 가운데에서) */
static const float BAR_W[8] = { 28.0f, 28.0f, 24.0f, 27.0f, 31.0f, 38.0f, 44.0f, 48.0f };

/* 위가 꼭짓점인 별까지의 거리(y는 위가 +). r은 바깥 반지름, rf는 안쪽 반지름의 비 */
static float star5(float x, float y, float r, float rf)
{
    const float k1x = 0.809016994f, k1y = -0.587785252f, k2x = -0.809016994f, k2y = -0.587785252f;
    x = fabsf(x);
    float d = maxf(k1x * x + k1y * y, 0.0f);
    x -= 2.0f * d * k1x; y -= 2.0f * d * k1y;
    d = maxf(k2x * x + k2y * y, 0.0f);
    x -= 2.0f * d * k2x; y -= 2.0f * d * k2y;
    x = fabsf(x);
    y -= r;
    float bax = rf * -k1y * r, bay = (rf * k1x - 1.0f) * r;
    float h = clamp01((x * bax + y * bay) / (bax * bax + bay * bay));
    float ex = x - bax * h, ey = y - bay * h, s = y * bax - x * bay;
    return sqrtf(ex * ex + ey * ey) * (s < 0.0f ? -1.0f : 1.0f);
}

/* 교표가 점 (x, y)(안내 그림의 좌표)를 덮는 정도. px는 픽셀 하나의 크기(같은 좌표) */
static float knu_emblem(float x, float y, float px)
{
    float ex = x - 100.0f, ey = y - 107.0f, r = sqrtf(ex * ex + ey * ey);
    if (r > 106.0f + px) return 0.0f;
    float sd = fabsf(r - 58.0f) - 4.0f;                                      /* 원 */
    if (r > 58.0f) {                                                         /* 꽃잎 */
        float th = atan2f(ey, ex) * 57.29578f + 90.0f, phi = fabsf(th - 72.0f * roundf(th / 72.0f));
        int k = 0;
        while (k < 6 && phi > PETAL_A[k + 1]) k++;
        float t = clamp01((phi - PETAL_A[k]) / (PETAL_A[k + 1] - PETAL_A[k]));
        float R = PETAL_R[k] + (PETAL_R[k + 1] - PETAL_R[k]) * t;
        float slope = (PETAL_R[k + 1] - PETAL_R[k]) / ((PETAL_A[k + 1] - PETAL_A[k]) * 0.017453f);
        float corr = 1.0f / sqrtf(1.0f + (slope / r) * (slope / r));
        sd = minf(sd, fabsf(r - (R - 4.0f)) * corr - 4.0f);
    }
    if (r < 54.0f) {                                                         /* 별 여섯과 첨성대 */
        static const float SA[3] = { 16.0f, 52.0f, 87.0f };
        for (int i = 0; i < 3; i++) {
            float a = SA[i] * 0.017453f, sx = 39.0f * sinf(a), sy = -39.0f * cosf(a);
            sd = minf(sd, star5(fabsf(ex) - sx, -(ey - sy), 5.8f, 0.42f));
        }
        for (int i = 0; i < 8; i++) sd = minf(sd, box_sd(ex, ey, -BAR_W[i] * 0.5f, BAR_W[i] * 0.5f, BAR_Y[i] - 2.5f, BAR_Y[i] + 2.5f));
    }
    return clamp01(0.5f - sd / px);
}

/* KNU 워드마크가 점 (x, y)(안내 그림의 좌표: 글자가 x 8.5~191, y 22~79)를 덮는 정도 */
static float knu_word(float x, float y, float px)
{
    if (x < 6.0f - px || x > 194.0f + px || y < 19.0f - px || y > 82.0f + px) return 0.0f;
    float sd = box_sd(x, y, 8.5f, 22.5f, 22.0f, 79.0f);                       /* K의 기둥 */
    {                                                                         /* K의 위 팔과 아래 팔 */
        float dx = 24.0f, dy = -23.5f, l = sqrtf(dx * dx + dy * dy);
        float perp = fabsf((x - 32.0f) * dy / l - (y - 45.5f) * dx / l) - 7.25f * fabsf(dy) / l;
        sd = minf(sd, maxf(perp, maxf(22.0f - y, y - 45.5f)));
        dx = 25.0f; dy = 33.5f; l = sqrtf(dx * dx + dy * dy);
        perp = fabsf((x - 32.0f) * dy / l - (y - 45.5f) * dx / l) - 8.0f * fabsf(dy) / l;
        sd = minf(sd, maxf(perp, maxf(45.5f - y, y - 79.0f)));
    }
    float n = minf(minf(box_sd(x, y, 73.5f, 87.5f, 22.0f, 79.0f), box_sd(x, y, 73.5f, 125.0f, 22.0f, 30.5f)), box_sd(x, y, 110.5f, 125.0f, 22.0f, 79.0f));
    if (x > 118.0f && y < 29.0f) n = maxf(n, sqrtf((x - 118.0f) * (x - 118.0f) + (y - 29.0f) * (y - 29.0f)) - 7.0f);   /* n의 둥근 어깨 */
    float u = minf(minf(box_sd(x, y, 139.5f, 154.5f, 22.0f, 79.0f), box_sd(x, y, 176.5f, 191.0f, 22.0f, 79.0f)), box_sd(x, y, 139.5f, 191.0f, 70.0f, 79.0f));
    if (x < 149.5f && y > 69.0f) u = maxf(u, sqrtf((x - 149.5f) * (x - 149.5f) + (y - 69.0f) * (y - 69.0f)) - 10.0f);  /* u의 둥근 밑 */
    sd = minf(sd, minf(n, u));
    return clamp01(0.5f - sd / px);
}

/* 시그니처(교표와 KNU)의 크기. hh는 KNU 글자의 높이. above가 1이면 교표가 글자 위, 0이면 왼쪽 */
static inline float sig_emblem(float hh, int above) { return hh * (above ? 1.25f : 1.45f); }
static inline float knu_sig_w(float hh, int above)
{
    float word = hh * 182.5f / 57.0f;
    return above ? word : sig_emblem(hh, 0) + 0.35f * hh + word;
}
static inline float knu_sig_h(float hh, int above) { return above ? sig_emblem(hh, 1) + 0.3f * hh + hh : sig_emblem(hh, 0); }

/* 시그니처가 (x, y)를 덮는 정도. 좌표는 y가 아래로 늘어나는 아무 단위나 되고, (x0, y0)은 시그니처의 왼쪽 위, px는 픽셀
 * 하나의 크기다 */
static float knu_sig(float x, float y, float x0, float y0, float hh, int above, float px)
{
    float D = sig_emblem(hh, above), W = knu_sig_w(hh, above);
    if (x < x0 - px || x > x0 + W + px || y < y0 - px || y > y0 + knu_sig_h(hh, above) + px) return 0.0f;
    float ecx, ecy, wx0, wy0, se = D / 196.0f, sw = hh / 57.0f;
    if (above) { ecx = x0 + W * 0.5f; ecy = y0 + D * 0.5f; wx0 = x0; wy0 = y0 + D + 0.3f * hh; }
    else       { ecx = x0 + D * 0.5f; ecy = y0 + D * 0.5f; wx0 = x0 + D + 0.35f * hh; wy0 = y0 + (D - hh) * 0.5f; }
    float e = knu_emblem(98.5f + (x - ecx) / se, 99.5f + (y - ecy) / se, px / se);
    float w = knu_word(8.5f + (x - wx0) / sw, 22.0f + (y - wy0) / sw, px / sw);
    return maxf(e, w);
}
/* 벽 위: 시그니처의 왼쪽 위가 (u0, top)이다 */
static inline float knu_sig_wall(float u, float h, float u0, float top, float hh, int above, float ppu)
{
    return knu_sig(u, -h, u0, -top, hh, above, 1.0f / ppu);
}

/* ---- 글자: 처음 한 번 글꼴로 작은 그림에 써 두고 벽에서 읽는다 ---- */
enum { TX_ELEC, TX_CODE1, TX_CODE2, TX_BANNER, TX_BRAIN, TX_LAB, TX_MAKE, TX_DOOR, TX_UNIV, TX_ILCHEONG, TX_N };
static const char *const TX_STR[TX_N] = {
    "ELEC462 시스템프로그래밍", "fork()  exec()  pipe()", "signal()  mmap()  socket()", "경북대학교 IT대학",
    "초파리 뇌 활동 (실시간)", "ELEC462 실습", "make && ./server", "IT대학 실습실", "경북대학교", "일청담",
};
static image_t *tx_im[TX_N];
static float tx_asp[TX_N] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 };

static void tx_make(void)
{
    static int done;
    if (done) return;
    done = 1;
    const float cell = 64.0f;
    for (int i = 0; i < TX_N; i++) {
        int w = (int)hd_text_w(TX_STR[i], cell) + 12, h = (int)(cell * 1.2f);
        image_t *im = image_new(w, h);
        if (!im) continue;
        hd_fill(im, hd_rgb(0, 0, 0));
        hd_text_keep(im, 6.0f, cell * 0.1f, TX_STR[i], hd_rgb(255, 255, 255), cell, 1.0f);
        tx_im[i] = im;
        tx_asp[i] = (float)w / (float)h;
    }
}

/* 글자 i가 벽의 (u, h)를 덮는 정도. 글자 줄의 왼쪽 위가 (u0, top)이고 줄의 높이가 hh(칸)다 */
static float tx_at(int i, float u, float h, float u0, float top, float hh)
{
    const image_t *im = tx_im[i];
    if (!im) return 0.0f;
    float s = (u - u0) / (hh * tx_asp[i]), t = (top - h) / hh;
    if (s < 0.0f || s >= 1.0f || t < 0.0f || t >= 1.0f) return 0.0f;
    float fx = s * (float)(im->w - 1), fy = t * (float)(im->h - 1);
    int x = (int)fx, y = (int)fy;
    float ax = fx - (float)x, ay = fy - (float)y;
    const uint8_t *p = im->px + ((size_t)y * (size_t)im->w + (size_t)x) * 3;
    size_t dx = x + 1 < im->w ? 3 : 0, dy = y + 1 < im->h ? (size_t)im->w * 3 : 0;
    float a = p[0] + ((float)p[dx] - p[0]) * ax, b = p[dy] + ((float)p[dy + dx] - p[dy]) * ax;
    return (a + (b - a) * ay) / 255.0f;
}
static float tx_mid(int i, float u, float h, float uc, float top, float hh) { return tx_at(i, u, h, uc - hh * tx_asp[i] * 0.5f, top, hh); }

/* ---- 밖의 풍경 ---- */
static col_t day_sky(float t, float cu, float cv)
{
    col_t c = cmix(rgbc(206, 230, 248), rgbc(84, 156, 232), clamp01(t));
    float n = noise(cu, cv, 61) * 0.65f + noise(cu * 2.3f, cv * 2.3f, 62) * 0.35f;
    float cl = smooth(0.54f, 0.74f, n) * (0.35f + 0.65f * clamp01(t * 1.6f));
    return cmix(c, cmix(rgbc(255, 255, 255), rgbc(214, 222, 236), smooth(0.74f, 0.54f, n)), cl);
}

static col_t night_sky(float u, float h, float t, float ppu)
{
    col_t c = cmix(rgbc(34, 48, 96), rgbc(12, 18, 46), clamp01(t));
    float sx = fract(u * 6.0f), sy = fract(h * 6.0f);
    if (hash2((int)floorf(u * 6.0f), (int)floorf(h * 6.0f)) > 0.88f)
        c = cmix(c, rgbc(255, 255, 230), cover(sqrtf((sx - 0.5f) * (sx - 0.5f) + (sy - 0.5f) * (sy - 0.5f)) / 6.0f - 0.01f, ppu));
    return c;
}

/* 본관: 회색 화강암. 가운데에 사각 기둥 여섯의 현관과 삼각 지붕, 그 앞의 넓은 계단, 좌우 날개에 짙은 창이 격자로 늘어서고
 * 지붕 가운데에 청록 돔이 있다. cu는 가운데, s는 크기(1이면 좌우 11칸), y는 땅에서 잰 높이 */
static col_t bonkwan(float u, float y, float cu, float s, int night, float ppu, float *a)
{
    float x = (u - cu) / s, z = y / s, pp = ppu * s, ax = fabsf(x);
    col_t c = rgbc(0, 0, 0);
    *a = 0.0f;
    if (ax > 5.7f || z < 0.0f || z > 3.05f) return c;
    col_t granite = night ? rgbc(52, 56, 76) : rgbc(184, 184, 180), dark = night ? rgbc(22, 26, 40) : rgbc(70, 78, 92);
    col_t teal = night ? rgbc(40, 96, 96) : rgbc(66, 156, 146);
    /* 계단(맨 앞), 가운데 현관과 삼각 지붕, 날개, 돔(맨 뒤) 차례로 앞에서부터 얹는다 */
    float st = box_sd(x, z, -2.1f + z * 1.5f, 2.1f - z * 1.5f, 0.0f, 0.16f), sa = cover(st, pp);
    if (sa > 0.0f) layer(&c, a, cmul(granite, (fract(z / 0.04f) < 0.3f ? 0.8f : 1.06f)), sa);
    float mid = minf(box_sd(x, z, -1.72f, 1.72f, 0.15f, 1.62f), maxf(ax - 1.72f * (1.0f - (z - 1.62f) / 0.55f), maxf(1.6f - z, z - 2.17f)));
    float ma = cover(mid, pp);
    if (ma > 0.0f && *a < 1.0f) {
        col_t mc = cmul(granite, 1.04f);
        if (z < 1.45f) {
            float col = fabsf(ax - 0.25f - 0.5f * roundf((ax - 0.25f) / 0.5f));
            mc = col < 0.08f ? cmul(granite, 1.1f - 0.25f * smooth(0.0f, 0.08f, col)) : cmul(dark, 1.1f);
        } else if (z < 1.62f) mc = cmul(granite, 1.12f);
        else mc = cmul(granite, 0.98f + 0.1f * (1.0f - clamp01((z - 1.62f) / 0.55f)));
        col_t fc = c;
        float fa = *a;
        c = over2(fc, fa, mc, ma, a);
    }
    float wa = cover(box_sd(x, z, -5.6f, 5.6f, 0.15f, 1.38f), pp);
    if (wa > 0.0f && *a < 1.0f) {
        col_t wc = cmul(granite, 0.96f + 0.06f * noise(x * 3.0f, z * 3.0f, 121));
        float wx = fract(x / 0.42f + 0.5f), wz = (z - 0.25f) / 0.36f, fl = floorf(wz), fz = wz - fl;
        if (ax > 1.8f && fl >= 0.0f && fl < 3.0f && fabsf(wx - 0.5f) < 0.26f && fz > 0.15f && fz < 0.8f) {
            wc = dark;
            if (night && hash2((int)floorf(x / 0.42f), (int)fl) > 0.55f) wc = rgbc(255, 212, 120);
        }
        if (z > 1.3f) wc = cmul(granite, 1.08f);
        col_t fc = c;
        float fa = *a;
        c = over2(fc, fa, wc, wa, a);
    }
    float dome = minf(box_sd(x, z, -0.58f, 0.58f, 1.95f, 2.32f),
                      maxf((sqrtf(x * x / (0.62f * 0.62f) + (z - 2.32f) * (z - 2.32f) / (0.56f * 0.56f)) - 1.0f) * 0.56f, 2.32f - z));
    dome = minf(dome, box_sd(x, z, -0.07f, 0.07f, 2.8f, 3.0f));
    float da = cover(dome, pp);
    if (da > 0.0f && *a < 1.0f) {
        col_t dc = z < 2.32f ? cmul(granite, 0.92f) : cmul(teal, 0.85f + 0.35f * clamp01(0.5f - x));
        if (z < 2.32f && fabsf(fract(x * 4.0f) - 0.5f) < 0.18f) dc = dark;
        col_t fc = c;
        float fa = *a;
        c = over2(fc, fa, dc, da, a);
    }
    return c;
}

/* 유리로 된 높은 건물: 푸른 유리에 가는 창살, 위쪽은 하늘이 비친다. 밤에는 군데군데 불이 켜졌다 */
static col_t glass_tower(float u, float y, float cu, float s, int night, float ppu, float *a)
{
    float x = (u - cu) / s, z = y / s, pp = ppu * s;
    *a = cover(box_sd(x, z, -0.9f, 0.9f, 0.0f, 3.2f), pp);
    if (*a <= 0.0f) return rgbc(0, 0, 0);
    col_t c = night ? rgbc(26, 38, 62) : cmix(rgbc(96, 150, 176), rgbc(186, 214, 232), clamp01(z / 3.2f) * 0.8f + 0.2f * (x > 0.3f));
    float gx = fract(x / 0.2f), gz = fract(z / 0.26f);
    if (night && hash2((int)floorf(x / 0.2f) + 40, (int)floorf(z / 0.26f)) > 0.6f) c = rgbc(220, 236, 255);
    float bar = minf(minf(gx, 1.0f - gx) * 0.2f, minf(gz, 1.0f - gz) * 0.26f);
    c = cmix(c, night ? rgbc(14, 20, 34) : rgbc(70, 96, 116), cover(bar - 0.012f, pp));
    if (z > 3.05f) c = night ? rgbc(40, 50, 70) : rgbc(210, 214, 220);
    return c;
}

/* 나무 줄: 꼭대기가 구불구불하다. leaf는 잎의 색 */
static col_t trees(float u, float y, float top, col_t leaf, float ppu, float *a)
{
    float t = top + 0.25f * noise(u * 1.3f, 7.0f, 92) + 0.08f * noise(u * 6.0f, y * 2.0f, 93);
    *a = cover(y - t, ppu);
    float n = noise(u * 4.0f, y * 4.0f, 94);
    return cmul(leaf, 0.75f + 0.45f * n + 0.15f * clamp01((y - t + 0.4f) * 2.0f));
}

/* 창 밖의 캠퍼스(강의실과 실습실의 동쪽 창). u는 가로(칸), y는 지평선에서 잰 높이. 빈 곳(하늘)은 *a = 0 */
static col_t campus(float u, float y, int night, float ppu, float *a)
{
    float ta, la;
    col_t c = trees(u, y, 0.32f + 0.1f * noise(u * 2.0f, 1.0f, 64), night ? rgbc(22, 36, 34) : rgbc(86, 152, 82), ppu, &ta);
    *a = ta;
    if (*a > 0.99f) return c;
    col_t back = rgbc(0, 0, 0), t;
    float ba = 0.0f;
    t = bonkwan(u, y, 6.2f, 0.42f, night, ppu, &la);
    layer(&back, &ba, t, la);
    if (ba < 1.0f) {
        t = glass_tower(u, y, 12.8f, 0.62f, night, ppu, &la);
        back = over2(back, ba, t, la, &ba);
    }
    if (ba < 1.0f) {                                                         /* 그 밖의 낮은 건물 */
        float seg = floorf(u / 2.6f), fu = u / 2.6f - seg, bh = 0.5f + 0.5f * hash2((int)seg, 67);
        int brick = hash2((int)seg, 69) > 0.45f;
        float aa = cover(maxf(y - bh, fabsf(fu - 0.5f) - 0.42f), ppu);
        if (aa > 0.0f) {
            col_t bc = night ? rgbc(30, 34, 54) : (brick ? rgbc(184, 102, 82) : rgbc(214, 210, 200));
            if (fract(u * 3.2f) > 0.3f && fract(u * 3.2f) < 0.7f && fract(y * 4.0f) > 0.3f && y < bh - 0.08f)
                bc = night ? (hash2((int)(u * 3.2f), (int)(y * 4.0f)) > 0.5f ? rgbc(255, 214, 120) : rgbc(40, 46, 74)) : rgbc(120, 150, 180);
            back = over2(back, ba, bc, aa, &ba);
        }
    }
    return over2(c, ta, back, ba, a);
}

/* 동쪽 벽의 창 셋(강의실, 실습실): u 2.2~15.8, h 1.5~5.0. 가운데 세로살과 h 3.9의 가로살. 유리가 덮는 정도(0~1) */
static float east_glass(float u, float h, float soft)
{
    float c = u < 6.6f ? 4.2f : (u < 11.4f ? 9.0f : 13.8f), du = fabsf(u - c);
    float g = cover(maxf(du - 2.0f, maxf(1.5f - h, h - 5.0f)), 1.0f / soft);
    float bar = cover(minf(du - 0.05f, fabsf(h - 3.9f) - 0.05f), 1.0f / soft);
    return g * (1.0f - bar);
}

/* 바닥의 (wx, wy)에서 해 쪽으로 가는 길을 상자가 가리는 정도(0~1). 해는 동쪽 창(x = 17)에서 들어온다: 그 길은 x가 1 늘 때
 * y가 0.3 늘고 높이가 0.66 오른다. 상자는 천장까지 닿아 길이 그 칸을 지나면 가린다 */
static float sun_block(float wx, float wy, float soft)
{
    float k = 0.0f;
    for (int i = 0; i < 4; i++) {
        float x0 = (i & 1) ? 11.0f : 5.0f, y0 = (i & 2) ? 11.0f : 5.0f;
        if (x0 + 2.0f <= wx) continue;
        float xa = maxf(x0, wx), ya = wy + (xa - wx) * 0.3f, yb = wy + (x0 + 2.0f - wx) * 0.3f;
        k = maxf(k, clamp01((minf(yb, y0 + 2.0f) - maxf(ya, y0)) / soft + 0.5f));
    }
    return k;
}

/* ---- 바닥과 천장 ---- */
static col_t floor_class(float wx, float wy, float ppu, float gpx, float detail)
{
    /* 밝은 나무 마루. 너비 반 칸, 길이 세 칸의 널이 줄마다 어긋난다 */
    float rf = wy * 2.0f + 0.5f, r = floorf(rf), fy = rf - r;
    float cf = (wx + hash2((int)r, 7) * 3.0f) / 3.0f, cl = floorf(cf), fx = cf - cl;
    int id = (int)cl * 31 + (int)r * 7;
    float g = grain(wx * 1.2f, wy * 16.0f, 71, gpx / 16.0f);
    col_t c = cmul(rgbc(226, 200, 160), (0.9f + 0.14f * hash2(id, 3)) * (0.93f + 0.14f * g));
    float e = minf(minf(fy, 1.0f - fy) * 0.5f, minf(fx, 1.0f - fx) * 3.0f);
    c = cmul(c, 1.0f - 0.32f * cover(e - 0.008f, ppu) * (0.3f + 0.7f * detail));
    float tw = 17.0f - wx, soft = 0.03f + tw * 0.025f, sun = east_glass(wy + tw * 0.3f, tw * 0.66f, soft);
    if (sun > 0.0f) sun *= 1.0f - sun_block(wx, wy, soft * 3.0f);
    c = cmul(c, 0.9f + 0.5f * sun);
    return cmix(c, rgbc(255, 236, 190), 0.12f * sun);
}

static col_t ceil_class(float wx, float wy, float ppu)
{
    float fx = fract(wx + 0.5f), fy = fract(wy + 0.5f);
    col_t c = cmix(rgbc(236, 234, 226), rgbc(188, 186, 180), cover(minf(minf(fx, 1 - fx), minf(fy, 1 - fy)) - 0.012f, ppu));
    float lx = 3.0f + 6.0f * roundf((wx - 3.0f) / 6.0f), ly = 3.0f + 6.0f * roundf((wy - 3.0f) / 6.0f);
    float sd = box_sd(wx, wy, lx - 1.2f, lx + 1.2f, ly - 0.35f, ly + 0.35f);
    c = cmix(c, rgbc(255, 253, 240), 0.25f * smooth(0.6f, 0.0f, sd));
    return cmix(c, rgbc(300, 296, 280), cover(sd, ppu));
}

static col_t floor_plaza(float wx, float wy, float ppu, float gpx, float detail);   /* 일청담 절 */

static col_t floor_lab(float wx, float wy, float ppu, float gpx, float detail)
{
    float tx = wx + 0.25f, ty = wy + 0.25f, gx = floorf(tx), gy = floorf(ty), fx = tx - gx, fy = ty - gy;
    float g = grain(wx * 5.0f, wy * 5.0f, 75, gpx / 5.0f);
    col_t c = cmul(rgbc(150, 160, 182), (0.92f + 0.1f * hash2((int)gx, (int)gy)) * (0.94f + 0.12f * g * detail));
    float e = minf(minf(fx, 1.0f - fx), minf(fy, 1.0f - fy));
    c = cmix(c, rgbc(84, 92, 112), cover(e - 0.014f, ppu) * (0.3f + 0.7f * detail));
    float lx = wx - 3.0f - 4.0f * roundf((wx - 3.0f) / 4.0f);
    return cmul(c, 0.72f + 0.42f * expf(-lx * lx / 2.0f));
}

static col_t ceil_lab(float wx, float wy, float ppu)
{
    float fx = fract(wx), fy = fract(wy);
    col_t c = cmix(rgbc(64, 68, 86), rgbc(40, 44, 58), cover(minf(minf(fx, 1 - fx), minf(fy, 1 - fy)) - 0.015f, ppu));
    float lx = fabsf(wx - 3.0f - 4.0f * roundf((wx - 3.0f) / 4.0f));
    c = cmix(c, rgbc(120, 150, 190), 0.4f * smooth(0.8f, 0.0f, lx));
    return cmix(c, rgbc(290, 300, 310), cover(lx - 0.12f, ppu));
}

typedef struct { image_t *im; float px, py, dx, dy; } view_job_t;

/* 바닥과 천장. 화면의 줄 하나는 바닥(또는 천장)에서 눈으로부터 같은 거리에 있는 곳들이다. 지평선에서 p픽셀 아래의 줄은
 * 눈높이 x UNIT / p 만큼 멀고, p픽셀 위의 줄은 (벽 높이 - 눈높이) x UNIT / p 만큼 멀다. 그 줄의 왼쪽 끝과 오른쪽 끝이
 * 가리키는 자리를 고르게 나누면 픽셀마다 바닥의 자리가 나온다(바닥 캐스팅) */
static void arena_ground(int from, int to, void *arg)
{
    const view_job_t *j = arg;
    image_t *im = j->im;
    float px = j->px, py = j->py, plx = -j->dy * PLANE, ply = j->dx * PLANE;
    float lx = j->dx - plx, ly = j->dy - ply, rx = j->dx + plx, ry = j->dy + ply;
    for (int y = VY + from; y < VY + to; y++) {
        float p = (float)y + 0.5f - MID, ap = fabsf(p) < 0.5f ? 0.5f : fabsf(p);
        int floor_row = p > 0.0f;
        float dist = (floor_row ? EZ : WALL_H - EZ) * UNIT / ap, ppu = UNIT / dist;
        float sx = dist * (rx - lx) / (float)VW, sy = dist * (ry - ly) / (float)VW;
        float wx = px + dist * lx + sx * 0.5f, wy = py + dist * ly + sy * 0.5f;
        float vis = expf(-dist * FOG_K), detail = clamp01((ppu - 4.0f) / 22.0f);
        float gpx = minf(ppu, 4.0f * ap / dist), sky_t = ap / ((float)VH * 0.5f);
        /* 화면 아래쪽 바닥을 조금 어둡게: 아래의 키 안내가 밝은 바닥 위에서도 읽힌다 */
        float low = 1.0f - (arena == BOSS_ARENA_LAB ? 0.2f : 0.36f) * smooth(0.8f, 1.0f, (float)(y - VY) / (float)VH);
        uint8_t *o = im->px + (size_t)y * (size_t)im->w * 3;
        for (int x = 0; x < VW; x++, wx += sx, wy += sy, o += 3) {
            col_t c;
            if (floor_row) {
                c = arena == BOSS_ARENA_CLASS ? floor_class(wx, wy, ppu, gpx, detail)
                  : arena == BOSS_ARENA_PLAZA ? floor_plaza(wx, wy, ppu, gpx, detail) : floor_lab(wx, wy, ppu, gpx, detail);
                c = cmul(cmix(FOG, cmul(c, lamp(x)), vis), low);
            } else if (arena == BOSS_ARENA_PLAZA) {
                c = day_sky(sky_t * 1.3f, (wx - px) * 0.09f + 3.0f, (wy - py) * 0.09f);   /* 하늘은 안개 대신 지평선 쪽이 옅다 */
            } else {
                c = cmix(FOG, arena == BOSS_ARENA_CLASS ? ceil_class(wx, wy, ppu) : ceil_lab(wx, wy, ppu), vis);
            }
            o[0] = to8(c.r); o[1] = to8(c.g); o[2] = to8(c.b);
        }
    }
}

/* ---- 벽 ---- */
typedef struct { int wid; float u, h, ppu; } face_t;   /* wid: 0 북, 1 동, 2 남, 3 서(바깥 벽), 4 + 상자 번호(상자의 면) */

/* 강의실과 실습실 벽의 바탕: 아래는 징두리 판, 위는 칠한 벽, 맨 위는 몰딩 */
static col_t wall_plain(const face_t *f, col_t paint, col_t wain, col_t trim)
{
    float u = f->u, h = f->h, ppu = f->ppu;
    col_t c = cmul(paint, 0.97f + 0.06f * noise(u * 0.8f, h * 0.8f, 81));
    if (h < 1.05f) {
        float pu = fract(u / 1.6f) * 1.6f;
        c = cmul(wain, 0.92f + 0.12f * noise(u * 6.0f, h * 1.5f, 82));
        float inset = box_sd(pu, h, 0.12f, 1.48f, 0.2f, 0.85f);
        c = cmul(c, 1.0f - 0.12f * cover(fabsf(inset) - 0.02f, ppu));
        c = cmix(c, cmul(wain, 1.15f), cover(fabsf(h - 1.0f) - 0.05f, ppu));
    }
    c = cmix(c, cmul(wain, 0.6f), cover(h - 0.12f, ppu));
    c = cmix(c, trim, cover(5.75f - h, ppu));
    return cmul(c, 1.0f - 0.18f * smooth(5.75f, 5.4f, h) * (h < 5.75f));
}

/* 흰 판(현수막, 포스터, 깃발). 가장자리에 옅은 테 */
static void white_board(col_t *c, float u, float h, float u0, float u1, float h0, float h1, float ppu)
{
    float sd = box_sd(u, h, u0, u1, h0, h1);
    if (sd < 0.03f) *c = cmix(*c, cmix(rgbc(150, 150, 154), rgbc(250, 250, 248), cover(sd + 0.025f, ppu)), cover(sd, ppu));
}

/* 칠판: u 5.1~8.95, h 1.25~4.15. 초록 판에 분필 판서 */
static void chalkboard(float u, float h, float ppu, col_t *c)
{
    float sd = box_sd(u, h, 5.1f, 8.95f, 1.25f, 4.15f);
    if (sd > 0.2f) return;
    if (sd > 0.0f) {
        if (h < 1.25f && h > 1.12f && u > 5.1f && u < 8.95f) *c = cmix(*c, rgbc(196, 200, 206), cover(fabsf(h - 1.19f) - 0.06f, ppu));
        return;
    }
    col_t b = cmul(rgbc(46, 96, 72), 0.9f + 0.16f * noise(u * 1.2f, h * 1.2f, 83));
    float t1 = minf(0.46f, 3.4f / tx_asp[TX_ELEC]), t2 = minf(0.34f, 3.3f / tx_asp[TX_CODE2]);
    float chalk = tx_at(TX_ELEC, u, h, 5.3f, 3.9f, t1) + tx_at(TX_CODE1, u, h, 5.35f, 3.25f, t2) + tx_at(TX_CODE2, u, h, 5.35f, 2.75f, t2);
    b = cmix(b, rgbc(236, 240, 228), clamp01(chalk) * 0.92f);
    b = cmix(b, rgbc(240, 220, 120), cover(fabsf(h - 3.9f + t1 * 1.08f) - 0.012f, ppu) * (u > 5.3f && u < 5.3f + t1 * tx_asp[TX_ELEC]) * 0.8f);
    *c = cmix(rgbc(186, 190, 198), b, cover(sd + 0.08f, ppu));
}

static void door(col_t *c, float u, float h, float u0, float u1, float top, col_t wood, float ppu)
{
    float ds = box_sd(u, h, u0, u1, 0.0f, top);
    if (ds >= 0.1f) return;
    col_t d = cmul(wood, 0.92f + 0.1f * noise(u * 5.0f, h * 0.6f, 84));
    d = cmix(d, rgbc(220, 222, 226), cover(box_sd(u, h, u0 + 0.15f, u0 + 0.3f, 1.45f, 1.6f), ppu));
    *c = cmix(*c, cmix(cmul(wood, 0.7f), d, cover(ds + 0.06f, ppu)), cover(ds, ppu));
}

static col_t wall_class(const face_t *f)
{
    float u = f->u, h = f->h, ppu = f->ppu;
    col_t c = wall_plain(f, rgbc(240, 234, 220), rgbc(178, 126, 82), rgbc(216, 208, 192));
    if (f->wid == 0) {                                   /* 앞: 칠판과 그 위의 교표 판, 시계, 빔 프로젝터 화면 */
        chalkboard(u, h, ppu, &c);
        float er = sqrtf((u - 5.85f) * (u - 5.85f) + (h - 4.78f) * (h - 4.78f));
        if (er < 0.5f) {
            float D = 0.74f, hh = D / 1.45f;
            col_t p = cmix(rgbc(200, 200, 204), rgbc(252, 252, 250), cover(er - 0.43f, ppu));
            float e = knu_emblem(98.5f + (u - 5.85f) / (D / 196.0f), 99.5f + (4.78f - h) / (D / 196.0f), 1.0f / (ppu * D / 196.0f));
            p = cmix(p, KNU_RED, e);
            c = cmix(c, p, cover(er - 0.46f, ppu));
            (void)hh;
        }
        float sd = box_sd(u, h, 9.3f, 12.9f, 1.6f, 4.4f);
        c = cmix(c, rgbc(70, 74, 84), cover(box_sd(u, h, 9.1f, 13.1f, 4.4f, 4.56f), ppu));
        c = cmix(c, rgbc(248, 248, 244), cover(sd, ppu));                    /* 화면의 안은 arena_screen이 매 장 칠한다 */
        float cr = sqrtf((u - 8.3f) * (u - 8.3f) + (h - 4.8f) * (h - 4.8f));
        if (cr < 0.4f) {
            col_t k = cmix(rgbc(250, 250, 246), rgbc(40, 40, 46), cover(fabsf(cr - 0.31f) - 0.035f, ppu));
            float hu = u - 8.3f, hv = h - 4.8f;
            k = cmix(k, rgbc(30, 30, 36), cover(maxf(fabsf(hu) - 0.022f, maxf(-hv, hv - 0.2f)), ppu));
            k = cmix(k, rgbc(30, 30, 36), cover(maxf(fabsf(hv) - 0.022f, maxf(-hu, hu - 0.15f)), ppu));
            c = cmix(c, k, cover(cr - 0.35f, ppu));
        }
    } else if (f->wid == 1) {                            /* 동: 큰 창 셋, 밖은 낮의 캠퍼스 */
        float g = east_glass(u, h, 1.0f / ppu);
        if (g > 0.0f) {
            float a, y = h - 2.05f;
            col_t out = day_sky(clamp01(y / 3.0f), u * 0.35f, h * 0.9f);
            col_t cp = campus(u, y + 0.3f, 0, ppu, &a);
            out = cmix(out, cp, a);
            c = cmix(c, cmix(out, rgbc(230, 240, 248), 0.1f), g);
        }
        c = cmix(c, rgbc(250, 250, 248), cover(box_sd(u, h, 2.0f, 16.0f, 1.38f, 1.5f), ppu));
    } else if (f->wid == 2) {                            /* 뒤: 교표와 KNU가 든 흰 현수막, 화이트보드, 문 */
        white_board(&c, u, h, 3.0f, 15.0f, 4.25f, 5.3f, ppu);
        if (box_sd(u, h, 3.0f, 15.0f, 4.25f, 5.3f) < 0.0f) {
            float hh = 0.5f, sw = knu_sig_w(hh, 0), tw = 0.48f * tx_asp[TX_BANNER], u0 = 9.0f - (sw + 0.5f + tw) * 0.5f;
            c = cmix(c, KNU_RED, knu_sig_wall(u, h, u0, 4.775f + sig_emblem(hh, 0) * 0.5f, hh, 0, ppu));
            c = cmix(c, KNU_INK, clamp01(tx_at(TX_BANNER, u, h, u0 + sw + 0.5f, 5.02f, 0.48f)));
            c = cmix(c, KNU_RED, cover(fabsf(h - 4.33f) - 0.03f, ppu));
        }
        float ws = box_sd(u, h, 5.0f, 13.0f, 1.4f, 3.8f);
        if (ws < 0.1f) {
            col_t w = cmix(rgbc(246, 248, 250), rgbc(40, 80, 200), clamp01(tx_at(TX_CODE2, u, h, 5.4f, 3.5f, 0.4f)));
            w = cmix(w, rgbc(200, 40, 50), clamp01(tx_at(TX_CODE1, u, h, 5.4f, 2.9f, 0.4f)));
            c = cmix(c, cmix(rgbc(186, 190, 198), w, cover(ws + 0.06f, ppu)), cover(ws, ppu));
        }
        door(&c, u, h, 1.5f, 3.3f, 3.4f, rgbc(170, 120, 78), ppu);
    } else {                                             /* 서: 게시판(종이), 문 */
        float bs = box_sd(u, h, 3.0f, 9.0f, 1.6f, 3.9f);
        if (bs < 0.1f) {
            col_t k = cmul(rgbc(196, 150, 100), 0.9f + 0.18f * noise(u * 9.0f, h * 9.0f, 85));
            float cu = u - 3.0f, cv = (h - 1.6f) / 0.77f;
            int ci = (int)floorf(cu), cj = (int)floorf(cv);
            float lu = cu - (float)ci, lv = cv - (float)cj, hs = hash2(ci + 40, cj + 9);
            if (hs > 0.15f) {
                static const col_t pal[5] = { { 250, 250, 244 }, { 252, 236, 140 }, { 250, 196, 206 }, { 182, 222, 246 }, { 250, 250, 244 } };
                float ps = box_sd(lu, lv, 0.08f + 0.08f * hs, 0.9f, 0.08f, 0.92f - 0.1f * hs);
                col_t pc = cmix(pal[(int)(hs * 4.99f)], rgbc(90, 90, 100),
                                cover(fabsf(fract(lv * 6.0f) - 0.5f) - 0.08f, ppu * 0.17f) * (lu > 0.2f && lu < 0.8f && lv < 0.7f) * 0.6f);
                k = cmix(k, pc, cover(ps, ppu));
            }
            c = cmix(c, cmix(rgbc(140, 100, 62), k, cover(bs + 0.07f, ppu)), cover(bs, ppu));
        }
        door(&c, u, h, 11.5f, 13.3f, 3.4f, rgbc(170, 120, 78), ppu);
    }
    return c;
}

/* 책장: 칸마다 색이 다른 책이 꽂혀 있다 */
static col_t bookshelf(float u, float h, float ppu)
{
    static const col_t pal[7] = { { 214, 32, 40 }, { 40, 70, 140 }, { 232, 186, 60 }, { 40, 150, 140 }, { 236, 228, 206 }, { 70, 140, 70 }, { 150, 150, 160 } };
    col_t wood = rgbc(150, 104, 66);
    if (u < 0.09f || u > 1.91f || h > 5.7f) return cmul(wood, 0.86f);
    float sf = (h - 0.15f) / 0.92f, sh = floorf(sf), lb = (sf - sh) * 0.92f;
    if (h < 0.15f || lb < 0.07f) return cmix(cmul(wood, 1.1f), cmul(wood, 0.7f), clamp01(lb / 0.07f));
    lb -= 0.07f;
    float bu = u * 7.5f + hash2((int)sh, 87) * 3.0f, bi = floorf(bu), fb = bu - bi;
    int id = (int)bi * 13 + (int)sh * 7;
    float bh = 0.48f + 0.3f * hash2(id, 88);
    if (lb > bh) return rgbc(72, 52, 38);
    col_t c = cmul(pal[(int)(hash2(id, 89) * 6.99f)], 0.86f + 0.2f * hash2(id, 90));
    c = cmix(c, cmul(c, 1.35f), cover(fabsf(lb - bh * 0.78f) - 0.018f, ppu) * 0.7f);
    c = cmul(c, 1.0f - 0.35f * cover(minf(fb, 1.0f - fb) / 7.5f - 0.006f, ppu));
    return cmix(c, rgbc(140, 100, 84), smooth(3.0f, 1.2f, ppu * 0.13f) * 0.6f);    /* 멀면 한 빛깔로 */
}

/* 사물함: 한 칸 너비, 1.11칸 높이의 문이 쌓여 있다. 맨 위에 KNU RED 띠 */
static col_t lockers(float u, float h, float ppu, col_t metal)
{
    if (h < 0.2f) return rgbc(60, 64, 72);
    if (h > 5.95f) return KNU_RED;
    if (h > 5.75f) return cmix(KNU_RED, cmul(metal, 0.8f), cover(5.77f - h, ppu));
    float dv = (h - 0.2f) / 1.11f, row = floorf(dv), lv = 1.0f - (dv - row), lu = fract(u);
    col_t c = cmul(metal, 0.95f + 0.07f * noise(u * 3.0f, h * 3.0f, 91));
    for (int k = 0; k < 4; k++) {
        float sv = 0.1f + 0.05f * (float)k;
        c = cmix(c, cmul(metal, 0.55f), cover(maxf(fabsf(lv - sv) * 1.11f - 0.012f, fabsf(lu - 0.5f) - 0.2f), ppu));
    }
    c = cmix(c, rgbc(60, 62, 70), cover(box_sd(lu, lv * 1.11f, 0.8f, 0.86f, 0.45f, 0.62f), ppu));
    c = cmix(c, rgbc(250, 250, 250), cover(box_sd(lu, lv * 1.11f, 0.42f, 0.58f, 0.22f, 0.3f), ppu));
    float e = minf(minf(lu, 1.0f - lu), minf(lv, 1.0f - lv) * 1.11f);
    c = cmul(c, 1.0f + 0.1f * cover(lu - 0.03f, ppu) - 0.2f * cover((1.0f - lu) - 0.03f, ppu));
    return cmix(c, rgbc(70, 74, 84), cover(e - 0.015f, ppu));
}

/* ---- 일청담 광장 ---- */
/* 사진(경북대 일청담의 전경, 분수, 연못가, 항공 사진)에서 본 것을 따른다:
 *   - 연못은 둥글지 않고 굽이진 꼴이다. 둘레에 흰 난간(네모난 기둥과 가로대 둘)이 돌고 그 밑은 회색 돌 축대다. 물은 옥빛이다
 *   - 분수: 연못 가운데에 짙은 회색 받침(가는 기둥 위에 꽃잎처럼 굽이진 넓은 판)이 서고 그 위에 청동빛 조형물이 있다.
 *     받침을 둘러싼 고리에서 물줄기 여럿이 가운데로 활처럼 솟아 떨어진다(물 위에 흰 고리가 보인다)
 *   - 둘레: 회색 돌판과 붉은 벽돌의 보행로, 벚나무와 수양버들과 단풍, 벤치, 검은 기둥에 흰 등이 달린 가로등
 *   - 연못 너머로 본관(bonkwan_front: 회색 화강암, 돌계단 위 기둥 여섯의 현관과 박공, 세로 줄무늬 날개, 드럼 위 녹청 돔)과
 *     그 앞의 KNU 돌 글자, 태극기 둘, 둥근 나무. 같은 쪽 멀리 흰 급수탑과 파란 유리의 높은 건물
 * 방의 북쪽과 동쪽 벽 자리가 연못의 난간이고, 남쪽과 서쪽은 보행로 가의 화단과 벤치, 가로등, 나무다. 상자 넷은 둥근 돌
 * 벤치에 둘러싸인 큰 나무(벚나무 둘, 수양버들 둘)다 */

/* 분수. cu는 가운데, w는 물의 높이(칸). 받침과 조형물, 받침을 둘러싼 고리에서 가운데로 휘어 떨어지는 물줄기 */
static col_t fountain(float u, float h, float cu, float w, float ppu, float *a)
{
    col_t c = rgbc(0, 0, 0);
    float x = u - cu, ax = fabsf(x);
    *a = 0.0f;
    if (ax > 1.75f || h > w + 0.95f || h < w - 0.06f) return c;
    /* 물줄기: 고리 둘레의 열여섯 곳에서 가운데로. 앞쪽 것이 위에 얹힌다 */
    for (int k = 0; k < 16; k++) {
        float th = (float)k * 0.3927f, xs = 1.5f * cosf(th), xe = 0.22f * cosf(th), t = (x - xs) / (xe - xs);
        if (t < 0.0f || t > 1.0f) continue;
        float base = w + 0.03f * sinf(th), hh = base + 0.62f * 4.0f * t * (1.0f - t) - 0.1f * t;
        float j = cover(fabsf(h - hh) - 0.012f - 0.012f * t, ppu);
        if (j > 0.0f) layer(&c, a, cmix(rgbc(214, 236, 246), rgbc(255, 255, 255), noise(u * 14.0f, h * 9.0f, 97)), j * (sinf(th) < 0.0f ? 0.55f : 0.8f));
    }
    float ring = cover(maxf(fabsf(sqrtf(x * x / 2.25f + (h - w) * (h - w) / 0.0016f) - 1.0f) * 0.04f - 0.006f, -1.0f), ppu);   /* 물 위의 흰 고리 */
    layer(&c, a, rgbc(236, 246, 250), ring * 0.8f);
    float splash = smooth(0.12f, 0.0f, fabsf(h - w - 0.02f)) * smooth(0.5f, 0.15f, ax) * 0.6f;   /* 가운데에 떨어지는 물보라 */
    layer(&c, a, rgbc(240, 248, 252), splash * noise(u * 10.0f, h * 14.0f, 98));
    /* 받침: 물에서 솟는 가는 기둥(아래가 조금 넓다), 꽃잎처럼 굽이진 넓은 판, 그 위의 낮은 둔덕 */
    float stem = maxf(ax - (0.07f + 0.06f * clamp01((w + 0.3f - h) / 0.3f)), maxf(w - 0.02f - h, h - (w + 0.32f)));
    float lobe = 0.43f - 0.03f * (0.5f + 0.5f * cosf(x * 22.0f));
    float plate = maxf(ax - lobe, fabsf(h - (w + 0.36f)) - 0.045f);
    float mound = maxf(sqrtf(x * x / 0.0625f + (h - w - 0.4f) * (h - w - 0.4f) / 0.0036f) - 1.0f, w + 0.4f - h) * 0.06f;
    float ped = minf(minf(stem, plate), mound), pa = cover(ped, ppu);
    if (pa > 0.0f) {
        col_t pc = cmul(rgbc(98, 102, 104), 0.85f + 0.3f * clamp01(0.5f - x * 1.5f));
        if (plate <= ped + 1e-4f && h < w + 0.35f) pc = cmul(pc, 0.7f);                      /* 판의 아랫면은 그늘 */
        float fa = *a;
        c = over2(c, fa, pc, pa, a);
    }
    /* 청동빛 조형물: 판 위에서 바깥으로 휘어 오르는 팔 셋과 가운데 줄기 */
    float sd = 9.0f;
    for (int k = -1; k <= 1; k++) {
        float y0 = w + 0.42f, y1 = w + (k == 0 ? 0.82f : 0.7f), tt = clamp01((h - y0) / (y1 - y0));
        float cxk = (float)k * (0.03f + 0.17f * tt * tt);
        sd = minf(sd, maxf(fabsf(x - cxk) - (0.03f - 0.012f * tt), maxf(y0 - h, h - y1)));
    }
    sd = minf(sd, sqrtf(x * x + (h - w - 0.84f) * (h - w - 0.84f)) - 0.045f);
    float sa = cover(sd, ppu);
    if (sa > 0.0f) {
        float fa = *a;
        c = over2(c, fa, cmul(rgbc(92, 136, 116), 0.8f + 0.4f * clamp01(0.5f - x * 4.0f)), sa, a);
    }
    return c;
}

/* 흰 난간: 네모난 기둥(pitch칸마다)과 위아래 가로대. 기둥 높이 top. 덮는 정도를 돌려주고 색을 *c에 */
static float white_rail(float u, float h, float base, float top, float pitch, float ppu, col_t *c)
{
    float t = top - base;
    float post = maxf(fabsf(u - pitch * roundf(u / pitch)) - 0.055f * t, maxf(base - h, h - top));
    float r1 = maxf(fabsf(h - (top - 0.06f * t)) - 0.05f * t, -1.0f), r2 = maxf(fabsf(h - (base + 0.45f * t)) - 0.03f * t, -1.0f);
    float sd = minf(post, minf(r1, r2)), a = cover(sd, ppu);
    *c = cmul(rgbc(242, 242, 238), post < minf(r1, r2) ? 0.92f + 0.12f * clamp01(0.5f - fract(u / pitch) * 4.0f) : 1.0f - 0.12f * (float)(fabsf(h - (top - 0.06f * t)) > 0.02f * t));
    return a;
}

/* 가로등: 검은 기둥 위의 흰 등. cu는 자리, base는 땅의 높이 */
static float lamp_post(float u, float h, float cu, float base, float s, float ppu, col_t *c)
{
    float x = u - cu, z = h - base;
    float pole = maxf(fabsf(x) - 0.03f * s, maxf(-z, z - 1.55f * s));
    float foot = maxf(fabsf(x) - 0.06f * s, maxf(-z, z - 0.12f * s));
    float globe = sqrtf(x * x + (z - 1.66f * s) * (z - 1.66f * s)) - 0.1f * s;
    float cap = maxf(fabsf(x) - 0.07f * s, fabsf(z - 1.77f * s) - 0.02f * s);
    float metal = minf(minf(pole, foot), cap), sd = minf(metal, globe);
    *c = globe < metal ? cmix(rgbc(255, 252, 236), rgbc(220, 222, 214), clamp01(x / (0.1f * s) + 0.5f)) : rgbc(34, 36, 40);
    return cover(sd, ppu);
}

/* 벤치: 나무 등받이와 앉는 판, 쇠 다리. h는 벤치가 놓인 땅에서 잰 높이 */
static float bench(float u, float h, float cu, float ppu, col_t *c)
{
    float x = u - cu;
    float seat = box_sd(x, h, -0.55f, 0.55f, 0.24f, 0.29f), back = box_sd(x, h, -0.55f, 0.55f, 0.36f, 0.48f);
    float legs = box_sd(fabsf(x), h, 0.42f, 0.47f, 0.0f, 0.48f);
    *c = legs < minf(seat, back) ? rgbc(60, 62, 70) : cmul(rgbc(160, 110, 70), 0.9f + 0.2f * (float)(fract(h * 18.0f) > 0.5f));
    return cover(minf(minf(seat, back), legs), ppu);
}

/* 회색 돌 축대: 큰 돌을 줄지어 쌓았다 */
static col_t stone_curb(float u, float h, float ppu)
{
    float rf = h * 10.0f, fx = fract(u * 1.6f + (float)((int)floorf(rf) & 1) * 0.5f);
    col_t c = cmul(rgbc(150, 150, 146), 0.86f + 0.2f * hash2((int)floorf(u * 1.6f), (int)floorf(rf)));
    return cmix(c, rgbc(96, 96, 94), cover(minf(minf(fx, 1.0f - fx) / 1.6f, minf(fract(rf), 1.0f - fract(rf)) * 0.1f) - 0.006f, ppu));
}

/* 나무의 잎. kind 0 벚나무(분홍에 흰 꽃), 1 수양버들(연두, 늘어진 가지), 2 단풍(주황과 빨강), 3 소나무 */
static col_t leaves(int kind, float u, float h, float ppu)
{
    float n = noise(u * 5.0f, h * 5.0f, 131 + kind), m = noise(u * 13.0f, h * 13.0f, 137 + kind);
    if (kind == 0) return cmix(cmul(rgbc(244, 176, 200), 0.8f + 0.35f * n), rgbc(255, 238, 244), smooth(0.6f, 0.82f, m) * 0.7f);
    if (kind == 1) {
        float strand = fabsf(fract(u * 11.0f + 0.6f * noise(u * 3.0f, h * 1.5f, 139)) - 0.5f);
        return cmul(rgbc(150, 196, 96), 0.72f + 0.3f * n + 0.25f * smooth(0.25f, 0.05f, strand) * (ppu > 30.0f ? 1.0f : ppu / 30.0f));
    }
    if (kind == 2) return cmix(cmul(rgbc(222, 112, 52), 0.8f + 0.3f * n), rgbc(196, 46, 40), smooth(0.45f, 0.75f, m));
    return cmul(rgbc(58, 104, 64), 0.75f + 0.4f * n);
}

/* 나무 줄: 꼭대기가 구불구불하다. 자리마다 나무의 종류가 바뀐다(kinds의 둘 사이) */
static col_t tree_row(float u, float h, float top, float amp, int k0, int k1, float ppu, float *a)
{
    float t = top + amp * noise(u * 1.1f, 7.0f, 92) + 0.1f * noise(u * 6.0f, h * 2.0f, 93);
    *a = cover(h - t, ppu);
    int kind = noise(u * 0.45f, 3.0f, 94) > 0.5f ? k1 : k0;
    return cmul(leaves(kind, u, h, ppu), 0.82f + 0.25f * clamp01((h - t + 0.5f) * 1.5f));
}

/* 흰 급수탑: 가는 원통 위에 둥근 버섯 머리 */
static col_t water_tower(float u, float y, float cu, float s, float ppu, float *a)
{
    float x = (u - cu) / s, z = y / s;
    float sd = minf(maxf(fabsf(x) - 0.12f, maxf(-z, z - 2.0f)), (sqrtf(x * x / 0.16f + (z - 2.15f) * (z - 2.15f) / 0.04f) - 1.0f) * 0.2f);
    *a = cover(sd, ppu * s);
    return cmul(rgbc(236, 238, 240), 0.82f + 0.2f * clamp01(0.5f - x * 2.0f));
}

/* 본관 정면(일청담에서 보이는 모습, 사진을 따랐다). 회색~베이지의 거친 화강암.
 *   가운데 현관: 넓은 돌계단(높이 0.35) 위에 가늘고 높은 네모 돌기둥 여섯(간격 0.5, 너비 0.17, 높이 1.65)이 서고, 기둥
 *     사이는 어두운 유리. 그 위에 두꺼운 들보(0.25)와 낮고 넓은 박공(높이 0.42), 박공 가운데에 교표 부조. 현관이 가장 높다
 *   양 날개: 너비 각 4.15, 높이 1.6(4층). 돌 기둥 띠(간격 0.32) 사이에 짙은 남색 유리창이 층마다 끼어 세로 줄무늬가 강하다.
 *     옥상선은 평평하다
 *   돔: 현관 뒤의 원통(세로 창이 촘촘한 드럼, 너비 2.1) 위에 낮고 넓은 녹청색 돔(너비 2.3), 꼭대기에 작은 꼭지
 * 단위: s = 1이면 현관 너비 2.9칸, 전체 너비 11.2칸, 돔 꼭대기 3.3칸. cu는 가운데, y는 땅에서 잰 높이 */
static col_t bonkwan_front(float u, float y, float cu, float s, float ppu, float *a)
{
    float x = (u - cu) / s, z = y / s, pp = ppu * s, ax = fabsf(x);
    col_t c = rgbc(0, 0, 0);
    *a = 0.0f;
    if (ax > 5.7f || z < 0.0f || z > 3.35f) return c;
    float gn = noise(x * 6.0f, z * 6.0f, 161), gr = 0.9f + 0.16f * gn;                 /* 거친 화강암의 얼룩 */
    col_t granite = cmul(rgbc(178, 172, 160), gr), glass = rgbc(38, 48, 68), shade = rgbc(70, 72, 76);
    /* 계단(맨 앞): 아래가 넓다 */
    float st = box_sd(x, z, -1.9f + z * 1.0f, 1.9f - z * 1.0f, 0.0f, 0.35f);
    float sa = cover(st, pp);
    if (sa > 0.0f) {
        float cheek = cover(fabsf(ax - (1.9f - z * 1.0f)) - 0.06f, pp);                  /* 계단 양옆의 돌 난간벽 */
        col_t sc = cmul(rgbc(196, 190, 178), fract(z / 0.035f) < 0.3f ? 0.78f : 1.0f);
        layer(&c, a, cmix(sc, cmul(granite, 0.95f), cheek), sa);
    }
    /* 현관: 기둥 여섯, 기둥 사이의 어두운 유리, 들보, 박공과 교표 */
    float porch = maxf(box_sd(x, z, -1.45f, 1.45f, 0.35f, 2.25f), -1.0f);
    float ped = maxf(ax - 1.5f * (1.0f - (z - 2.25f) / 0.42f), maxf(2.25f - z, z - 2.67f));
    float pa = cover(minf(porch, ped), pp);
    if (pa > 0.0f && *a < 1.0f) {
        col_t pc;
        if (z < 2.0f) {
            float cx = ax - 0.25f - 0.5f * roundf((ax - 0.25f) / 0.5f), colw = 0.085f;
            int outer = ax > 1.36f;
            if (fabsf(cx) < colw || outer) {                                             /* 기둥: 빛을 받는 앞면과 그늘진 옆 */
                pc = cmul(granite, 1.06f - 0.3f * smooth(-colw, colw, cx) * (x > 0.0f ? 1.0f : 0.4f));
                pc = cmix(pc, cmul(granite, 0.8f), cover(fabsf(fabsf(cx) - colw) - 0.008f, pp) * 0.6f);
            } else {                                                                     /* 기둥 사이: 유리와 층마다 창살 */
                pc = cmul(glass, 0.8f + 0.4f * clamp01((z - 0.35f) / 1.6f));
                pc = cmix(pc, rgbc(90, 96, 104), cover(fabsf(fract((z - 0.35f) / 0.41f) - 0.5f) * 0.41f - 0.19f, pp));
                pc = cmix(pc, shade, smooth(1.7f, 2.0f, z) * 0.8f);                      /* 들보 밑의 그늘 */
            }
        } else if (z < 2.25f) {
            pc = cmul(granite, 1.08f);
            pc = cmix(pc, cmul(granite, 0.75f), cover(fabsf(z - 2.02f) - 0.012f, pp));
        } else {
            pc = cmul(granite, 1.0f + 0.05f * (1.0f - clamp01((z - 2.25f) / 0.42f)));
            pc = cmix(pc, cmul(granite, 0.7f), cover(fabsf(ped + 0.0f) - 0.02f, pp) * (float)(z > 2.27f));   /* 박공의 처마선 */
            float es = 0.2f / 196.0f;                                                    /* 박공 가운데의 교표 부조 */
            float e = knu_emblem(98.5f + x / es, 99.5f + (2.43f - z) / es, 1.0f / (pp * es));
            pc = cmix(pc, rgbc(96, 92, 86), e);
        }
        float fa = *a;
        c = over2(c, fa, pc, pa, a);
    }
    /* 날개: 돌 기둥 띠 사이의 짙은 남색 유리 */
    float wa = cover(box_sd(x, z, -5.6f, 5.6f, 0.0f, 1.6f), pp);
    if (wa > 0.0f && *a < 1.0f) {
        col_t wc;
        float bay = fract((ax - 1.45f) / 0.32f), pier = minf(bay, 1.0f - bay) * 0.32f;
        if (z > 1.48f || z < 0.12f || ax > 5.42f) wc = cmul(granite, z > 1.48f ? 1.08f : 0.95f);
        else if (pier < 0.045f) wc = cmul(granite, 1.02f - 0.25f * (float)(bay > 0.5f));
        else {
            float fl = fract((z - 0.12f) / 0.34f) * 0.34f;
            wc = fl < 0.05f ? cmul(granite, 0.9f) : cmul(glass, 0.9f + 0.25f * clamp01((z - 0.12f) / 1.4f));
            wc = cmix(wc, rgbc(84, 92, 104), cover(fabsf(fract((ax - 1.45f) / 0.16f) - 0.5f) * 0.16f - 0.074f, pp) * (float)(fl >= 0.05f) * 0.6f);
        }
        float fa = *a;
        c = over2(c, fa, wc, wa, a);
    }
    /* 드럼과 돔(맨 뒤) */
    float drum = box_sd(x, z, -1.05f, 1.05f, 1.6f, 2.5f);
    float dome = maxf((sqrtf(x * x / (1.15f * 1.15f) + (z - 2.5f) * (z - 2.5f) / (0.72f * 0.72f)) - 1.0f) * 0.72f, 2.5f - z);
    float tip = box_sd(x, z, -0.05f, 0.05f, 3.18f, 3.32f);
    float da = cover(minf(minf(drum, dome), tip), pp);
    if (da > 0.0f && *a < 1.0f) {
        col_t dc;
        if (z < 2.5f) {
            dc = cmul(rgbc(196, 192, 182), gr);
            if (fabsf(fract(x / 0.13f) - 0.5f) < 0.28f && z > 1.7f && z < 2.4f) dc = cmul(glass, 1.2f);
        } else if (tip < dome) dc = rgbc(70, 100, 90);
        else {
            float rib = fabsf(fract(asinf(clamp01(fabsf(x) / 1.15f)) * 4.0f) - 0.5f);
            dc = cmul(rgbc(112, 156, 134), 0.78f + 0.4f * clamp01(0.4f - x * 0.45f + (z - 2.5f) * 0.5f));
            dc = cmix(dc, cmul(dc, 0.82f), smooth(0.08f, 0.0f, rib - 0.4f));
        }
        float fa = *a;
        c = over2(c, fa, dc, da, a);
    }
    return c;
}

/* 태극기의 한 점(대한민국국기법 시행령의 그리는 법). (fx, fy)는 깃면의 왼쪽 위(깃대 쪽)에서 잰 자리로 세로가 1, 가로가
 * 1.5이고 y는 아래로 늘어난다. 흰 바탕의 한가운데에 지름 0.5의 태극: 왼쪽 위에서 오른쪽 아래로 가는 대각선을 지름으로
 * 반씩 나눈 위가 빨강, 아래가 파랑이고, 그 대각선 위 양쪽에 지름 0.25의 반원으로 경계를 굽혀 깃대 쪽(왼쪽 위)은 빨강이,
 * 반대쪽(오른쪽 아래)은 파랑이 머리가 된다. 네 모서리의 대각선 위에 검은 괘(태극에서 지름의 1/4 떨어져, 길이는 지름의 1/2,
 * 너비는 1/3, 막대 셋과 틈 둘이 2:1): 왼쪽 위 건(모두 이어짐), 오른쪽 아래 곤(모두 끊김), 오른쪽 위 감(끊김, 이어짐, 끊김),
 * 왼쪽 아래 리(이어짐, 끊김, 이어짐). px는 픽셀 하나의 크기(같은 단위) */
static col_t taegeukgi(float fx, float fy, float px)
{
    const float D = 0.5f, R = 0.25f, d = 0.70710678f;
    col_t c = rgbc(248, 248, 246), red = rgbc(205, 46, 58), blue = rgbc(0, 71, 160), ink = rgbc(24, 24, 26);
    float cx = fx - 0.75f, cy = fy - 0.5f, r = sqrtf(cx * cx + cy * cy);
    if (r < R + px) {
        float h = R * 0.5f;
        float r1 = sqrtf((cx + h * d) * (cx + h * d) + (cy + h * d) * (cy + h * d)), r2 = sqrtf((cx - h * d) * (cx - h * d) + (cy - h * d) * (cy - h * d));
        float sd_red = r1 < h ? -1.0f : (r2 < h ? 1.0f : (cy - cx) * d);          /* 음수가 빨강 */
        if (r1 < h + px) sd_red = minf(sd_red, r1 - h);
        if (r2 < h + px) sd_red = maxf(sd_red, h - r2);
        col_t t = cmix(blue, red, clamp01(0.5f - sd_red / px));
        return cmix(c, t, clamp01(0.5f - (r - R) / px));
    }
    static const float DIRX[4] = { -1, 1, 1, -1 }, DIRY[4] = { -1, 1, -1, 1 };   /* 건, 곤, 감, 리 */
    static const int BROKEN[4][3] = { { 0, 0, 0 }, { 1, 1, 1 }, { 1, 0, 1 }, { 0, 1, 0 } };
    for (int k = 0; k < 4; k++) {
        float along = (cx * DIRX[k] + cy * DIRY[k]) * d - (R + D * 0.25f), across = (cx * DIRY[k] - cy * DIRX[k]) * d;
        if (along < -px || along > D / 3.0f + px || fabsf(across) > D * 0.25f + px) continue;
        float bw = D / 12.0f, step = bw * 1.5f;
        for (int b = 0; b < 3; b++) {
            float sd = maxf(fabsf(along - (bw * 0.5f + step * (float)b)) - bw * 0.5f, fabsf(across) - D * 0.25f);
            if (BROKEN[k][b]) sd = maxf(sd, D / 48.0f - fabsf(across));
            c = cmix(c, ink, clamp01(0.5f - sd / px));
        }
    }
    return c;
}

/* 본관 앞의 것들: 잿빛의 큰 입체 KNU 돌 글자(돌 받침 위), 깃대 둘(둘 다 태극기), 둥근 나무 */
static col_t bonkwan_yard(float u, float y, float cu, float s, float ppu, float *a)
{
    float x = (u - cu) / s, z = y / s, pp = ppu * s;
    col_t c = rgbc(0, 0, 0), t;
    *a = 0.0f;
    /* KNU 글자: 오른쪽 앞. 옆면(짙게)을 조금 비껴 그려 입체로 */
    float hh = 0.62f, sw = hh / 57.0f, kx0 = 2.15f, kz0 = 0.95f;
    float front = knu_word(8.5f + (x - kx0) / sw, 22.0f + (kz0 - z) / sw, 1.0f / (pp * sw));
    float side = knu_word(8.5f + (x - kx0 - 0.05f) / sw, 22.0f + (kz0 + 0.03f - z) / sw, 1.0f / (pp * sw));
    layer(&c, a, cmul(rgbc(178, 182, 188), 0.92f + 0.12f * clamp01(0.5f - fract((x - kx0) * 3.0f))), front);
    if (*a < 1.0f) { float fa = *a; c = over2(c, fa, rgbc(104, 108, 114), side, a); }
    float base = box_sd(x, z, kx0 - 0.15f, kx0 + 2.2f, 0.0f, 0.3f);                  /* 거친 돌 받침 */
    if (*a < 1.0f) {
        float ba = cover(base, pp);
        col_t bc = cmul(rgbc(200, 188, 166), 0.85f + 0.25f * noise(x * 9.0f, z * 9.0f, 162));
        bc = cmix(bc, rgbc(140, 130, 116), cover(minf(fabsf(fract(x * 3.0f + floorf(z * 8.0f) * 0.5f) - 0.5f), fabsf(fract(z * 8.0f) - 0.5f)) / 8.0f - 0.004f, pp) * 0.5f);
        float fa = *a;
        c = over2(c, fa, bc, ba, a);
    }
    /* 깃대 둘에 모두 태극기(깃대가 왼쪽, 깃면 가로 0.54 x 세로 0.36 = 3:2) */
    for (int k = 0; k < 2; k++) {
        float fx = k ? 2.05f : -2.05f, pole = maxf(fabsf(x - fx) - 0.022f, maxf(-z, z - 2.45f));
        float flag = box_sd(x, z, fx + 0.03f, fx + 0.57f, 2.02f, 2.38f);
        float pa = cover(minf(pole, flag), pp);
        if (pa <= 0.0f || *a >= 1.0f) continue;
        col_t fc = flag < pole ? taegeukgi((x - fx - 0.03f) / 0.36f, (2.38f - z) / 0.36f, 1.0f / (pp * 0.36f)) : rgbc(220, 222, 226);
        float fa = *a;
        c = over2(c, fa, fc, pa, a);
    }
    /* 둥글게 다듬은 나무: 본관 앞을 따라 */
    if (*a < 1.0f && z < 0.5f) {
        float bx = x - 0.62f * roundf(x / 0.62f), sd = sqrtf(bx * bx / 0.09f + (z - 0.12f) * (z - 0.12f) / 0.04f) - 1.0f;
        float ta = cover(sd * 0.2f, pp) * (float)(fabsf(x) > 2.1f && (x < 2.0f || x > 4.6f));
        t = cmul(rgbc(66, 118, 60), 0.75f + 0.4f * clamp01(0.5f - bx * 2.0f + (z - 0.12f) * 3.0f));
        float fa = *a;
        c = over2(c, fa, t, ta, a);
    }
    return c;
}

static col_t floor_plaza(float wx, float wy, float ppu, float gpx, float detail)
{
    /* 회색 화강암 판(반 칸)이 깔리고, 연못 쪽(북, 동)을 따라 붉은 벽돌 보행로, 가운데에 돌판을 고리로 돌려 깐 둥근 마당 */
    float g = grain(wx * 5.0f, wy * 5.0f, 73, gpx / 5.0f), rr = sqrtf((wx - 9.0f) * (wx - 9.0f) + (wy - 9.0f) * (wy - 9.0f));
    col_t c;
    float walk = minf(wy - 1.0f, 17.0f - wx);                              /* 연못 난간에서 떨어진 거리 */
    if (walk < 1.6f) {                                                     /* 벽돌 보행로(헤링본) */
        float bu = (wx + wy) * 4.0f, bv = (wx - wy) * 4.0f, cu = floorf(bu), cv = floorf(bv * 0.5f);
        int flip = ((int)cu + (int)cv) & 1;
        float f1 = fract(flip ? bu : bv * 0.5f), f2 = fract(flip ? bv * 0.5f : bu);
        c = cmul(hash2((int)cu, (int)cv) > 0.5f ? rgbc(176, 98, 80) : rgbc(192, 112, 90), 0.95f + 0.1f * g);
        c = cmix(c, rgbc(204, 188, 176), cover(minf(minf(f1, 1.0f - f1), minf(f2, 1.0f - f2)) * 0.125f - 0.006f, ppu) * 0.7f * detail);
        c = cmix(c, rgbc(170, 168, 162), cover(fabsf(walk - 1.6f) - 0.06f, ppu));
    } else if (rr < 3.2f) {                                                /* 둥근 마당: 고리마다 돌판 */
        float ring = rr / 0.4f, ri = floorf(ring), ang = atan2f(wy - 9.0f, wx - 9.0f) * rr / 0.5f, ai = floorf(ang);
        c = cmul(((int)ri & 1) ? rgbc(206, 202, 196) : rgbc(176, 172, 166), (0.92f + 0.1f * hash2((int)ri, (int)ai)) * (0.96f + 0.08f * g));
        float e = minf(minf(fract(ring), 1.0f - fract(ring)) * 0.4f, minf(fract(ang), 1.0f - fract(ang)) * 0.5f);
        c = cmix(c, rgbc(130, 128, 124), cover(e - 0.008f, ppu) * detail);
        c = cmix(c, rgbc(176, 98, 80), cover(fabsf(rr - 3.05f) - 0.15f, ppu));
    } else {                                                               /* 화강암 판 */
        float tx = wx * 2.0f + 0.5f, ty = wy * 2.0f + 0.5f, gx = floorf(tx), gy = floorf(ty), fx = tx - gx, fy = ty - gy;
        float t = hash2((int)gx * 7 + 3, (int)gy * 13 + 1);
        c = cmul(t < 0.33f ? rgbc(200, 196, 190) : (t < 0.66f ? rgbc(186, 182, 176) : rgbc(212, 208, 202)), 0.95f + 0.1f * g * detail);
        float e = minf(minf(fx, 1.0f - fx), minf(fy, 1.0f - fy)) * 0.5f;
        c = cmix(c, rgbc(140, 138, 134), cover(e - 0.006f, ppu) * (0.25f + 0.75f * detail));
    }
    return c;
}

/* 연못 너머(북: 분수와 본관, 동: 벚나무와 버들). 난간 밑 축대와 난간은 wall_plaza가 얹는다 */
static col_t pond_side(int wid, float u, float h, float ppu, float *a)
{
    col_t c = rgbc(0, 0, 0), t;
    float ta, sa;
    *a = 0.0f;
    const float W = 0.45f;                                                 /* 건너편 물가가 보이는 높이 */
    if (h < W) {                                                           /* 옥빛 물: 건너편 쪽이 밝고 잔물결이 반짝인다 */
        *a = 1.0f;
        c = cmix(rgbc(70, 140, 128), rgbc(128, 186, 172), smooth(0.14f, W, h) * 0.8f);
        c = cmix(c, rgbc(56, 104, 80), smooth(0.5f, 0.75f, noise(u * 1.3f, h * 3.0f, 141)) * 0.35f * smooth(0.3f, W, h));   /* 나무 그림자 */
        c = cmix(c, rgbc(232, 246, 244), smooth(0.64f, 0.82f, noise(u * 2.5f, h * 30.0f, 95)) * 0.5f);
        if (wid == 0) { t = fountain(u, h, 6.8f, W - 0.04f, ppu, &ta); c = cmix(c, t, ta); }
        return c;
    }
    if (wid == 0) { t = fountain(u, h, 6.8f, W - 0.04f, ppu, &ta); layer(&c, a, t, ta); }
    if (*a > 0.99f) return c;
    col_t back = rgbc(0, 0, 0);
    float ba = 0.0f;
    /* 건너편: 돌 축대와 작은 흰 난간, 보행로와 잔디 */
    if (h < W + 0.03f) layer(&back, &ba, stone_curb(u * 3.0f, (h - W) * 3.0f, ppu / 3.0f), 1.0f);
    else {
        col_t rc;
        float ra = white_rail(u, h, W + 0.03f, W + 0.1f, 0.3f, ppu, &rc);
        layer(&back, &ba, rc, ra);
        if (ba < 1.0f && h < W + 0.08f) back = over2(back, ba, cmul(rgbc(190, 120, 100), 0.9f + 0.15f * noise(u * 8.0f, 1.0f, 142)), 1.0f, &ba);
        else if (ba < 1.0f && h < W + 0.13f) back = over2(back, ba, cmul(rgbc(110, 160, 88), 0.9f + 0.2f * noise(u * 6.0f, h * 9.0f, 96)), 1.0f, &ba);
    }
    if (ba < 1.0f) {
        if (wid == 0) {                                                    /* 북: 연못 너머의 본관과 그 앞, 멀리 급수탑과 유리 건물 */
            /* 항공 사진에서 일청담 너머로 본관(녹청 돔)이 보이고, 같은 쪽 멀리 왼편에 흰 급수탑, 오른편에 파란 유리 건물이
             * 선다. 본관은 알아볼 수 있게 크게(현관 기둥, 박공, 날개의 세로 줄무늬, 돔) 그리고 그 앞은 나무를 낮춘다 */
            float gap = smooth(5.5f, 6.4f, fabsf(u - 10.4f));
            t = tree_row(u, h, W + 0.25f + 1.45f * gap, 0.08f + 0.35f * gap, 1, 0, ppu, &ta);
            back = over2(back, ba, t, ta, &ba);
            if (ba < 1.0f) { t = bonkwan_yard(u, h - W - 0.14f, 10.4f, 1.0f, ppu, &sa); back = over2(back, ba, t, sa, &ba); }
            if (ba < 1.0f) { t = bonkwan_front(u, h - W - 0.14f, 10.4f, 1.0f, ppu, &sa); back = over2(back, ba, t, sa, &ba); }
            if (ba < 1.0f) { t = water_tower(u, h - W - 0.1f, 3.0f, 1.0f, ppu, &sa); back = over2(back, ba, t, sa, &ba); }
            if (ba < 1.0f) { t = glass_tower(u, h - W - 0.1f, 16.7f, 0.85f, 0, ppu, &sa); back = over2(back, ba, t, sa, &ba); }
        } else {                                                           /* 동: 건너편의 가로등, 벚나무와 버들 */
            col_t lc;
            float la = lamp_post(u, h, 2.6f + 3.4f * roundf((u - 2.6f) / 3.4f), W + 0.1f, 0.55f, ppu, &lc);
            back = over2(back, ba, lc, la, &ba);
            t = tree_row(u, h, W + 1.5f, 0.45f, 0, 1, ppu, &ta);
            back = over2(back, ba, t, ta, &ba);
        }
    }
    float fa = *a;
    return over2(c, fa, back, ba, a);
}

/* 보행로 가(남, 서): 낮은 돌 화단과 생울타리, 그 앞의 벤치와 가로등, 뒤로 나무와 캠퍼스 */
static col_t walk_side(int wid, float u, float h, float ppu, float *a)
{
    col_t c = rgbc(0, 0, 0), t;
    float ta, sa;
    *a = 0.0f;
    col_t lc, bc;
    float la = lamp_post(u, h, 3.0f + 4.0f * roundf((u - 3.0f) / 4.0f), 0.0f, 1.0f, ppu, &lc);
    layer(&c, a, lc, la);
    float bca = bench(u, h, 5.0f + 4.0f * roundf((u - 5.0f) / 4.0f), ppu, &bc);
    if (*a < 1.0f) c = over2(c, *a, bc, bca, a);
    if (*a > 0.99f) return c;
    col_t back = rgbc(0, 0, 0);
    float ba = 0.0f;
    if (h < 0.3f) layer(&back, &ba, stone_curb(u, h, ppu), 1.0f);
    else {
        t = tree_row(u, h, 0.62f, 0.06f, 3, 3, ppu * 2.0f, &ta);             /* 생울타리 */
        layer(&back, &ba, cmul(rgbc(64, 120, 64), 0.8f + 0.3f * noise(u * 9.0f, h * 9.0f, 143)), ta);
        if (ba < 1.0f) {
            t = wid == 2 ? tree_row(u, h, 1.6f, 0.4f, 0, 2, ppu, &ta) : tree_row(u, h, 2.0f, 0.5f, 1, 2, ppu, &ta);
            back = over2(back, ba, t, ta, &ba);
        }
        if (ba < 1.0f && wid == 2) {                                       /* 남: 붉은 벽돌 건물과 파란 유리 건물 */
            t = glass_tower(u, h - 0.5f, 6.0f, 0.9f, 0, ppu, &sa);
            back = over2(back, ba, t, sa, &ba);
            float seg = floorf(u / 2.6f), fu = u / 2.6f - seg, bh = 1.5f + 0.7f * hash2((int)seg, 67);
            col_t w = hash2((int)seg, 69) > 0.4f ? rgbc(184, 102, 82) : rgbc(214, 210, 200);
            if (fract(u * 3.2f) > 0.3f && fract(u * 3.2f) < 0.7f && fract(h * 4.0f) > 0.3f) w = rgbc(110, 140, 176);
            back = over2(back, ba, w, cover(maxf(h - 0.5f - bh, fabsf(fu - 0.5f) - 0.44f), ppu) * (float)(fabsf(u - 6.0f) > 1.0f), &ba);
        }
    }
    float fa = *a;
    return over2(c, fa, back, ba, a);
}

static col_t wall_plaza(const face_t *f, float *alpha)
{
    float u = f->u, h = f->h, ppu = f->ppu, a = 1.0f;
    col_t c;
    if (f->wid < 4) {
        if (f->wid == 0 || f->wid == 1) {                                  /* 연못가: 회색 돌 축대 위의 흰 난간 */
            if (h < 0.16f) { *alpha = 1.0f; return stone_curb(u, h, ppu); }
            c = pond_side(f->wid, u, h, ppu, &a);
            col_t rc;
            float ra = white_rail(u, h, 0.16f, 0.95f, 0.9f, ppu, &rc);
            if (ra > 0.0f) { float ba = a; c = over2(rc, ra, c, ba, &a); }
        } else {
            c = walk_side(f->wid, u, h, ppu, &a);
        }
        *alpha = a;
        return c;
    }
    /* 상자: 둥근 돌 벤치에 둘러싸인 큰 나무(0, 3 벚나무, 1, 2 수양버들). 줄기와 둥근 잎 덩이 사이, 잎의 꼭대기 위로는 그 뒤
     * (연못가의 난간, 나무, 하늘)가 비친다(arena_walls가 상자 뒤의 바깥 벽을 먼저 칠한다) */
    int pid = f->wid - 4, kind = (pid == 0 || pid == 3) ? 0 : 1;
    *alpha = 1.0f;
    if (h < 0.42f) {                                                       /* 돌 벤치: 흰 돌 둘레에 나무 앉음판 */
        c = cmul(rgbc(222, 220, 214), 0.9f + 0.1f * noise(u * 4.0f, h * 4.0f, 144));
        c = cmix(c, cmul(rgbc(170, 120, 80), 0.9f + 0.15f * (float)(fract(u * 10.0f) > 0.5f)), cover(fabsf(h - 0.38f) - 0.04f, ppu));
        return cmix(c, rgbc(150, 148, 144), cover(fabsf(h - 0.33f) - 0.008f, ppu));
    }
    float x = u - 1.0f;
    /* 잎 덩이: 둥근 덩이 일곱이 모여 둥근 머리를 이룬다. 덩이마다 왼쪽 위가 밝다 */
    float best = 9.0f, nx = 0.0f, ny = 0.0f;
    for (int k = 0; k < 7; k++) {
        float bx = (hash2(pid * 11 + k, 151) - 0.5f) * 1.0f, by = 2.55f + 2.0f * hash2(pid * 11 + k, 152) - (kind ? 0.25f : 0.0f);
        float br = 0.5f + 0.28f * hash2(pid * 11 + k, 153) - 0.18f * fabsf(bx);
        float dx = x - bx, dy = h - by, d = sqrtf(dx * dx + dy * dy) - br;
        if (d < best) { best = d; nx = dx / br; ny = dy / br; }
    }
    float crown = best + 0.07f * (noise(u * 7.0f, h * 7.0f, 154 + pid) - 0.5f);
    float strands = 9.0f;
    if (kind == 1) {                                                       /* 수양버들: 잎 덩이 밑으로 가는 가지가 늘어진다 */
        float sf = u * 17.0f + 0.8f * noise(u * 3.0f, h * 1.6f, 155), id = floorf(sf), fs = fabsf(fract(sf) - 0.5f) / 17.0f;
        float on = (float)(hash2((int)id + pid * 50, 156) > 0.3f);
        float end = 0.95f + 1.1f * hash2((int)id + pid * 50, 158), width = 0.9f - 0.2f * clamp01((2.4f - h) / 1.4f);
        strands = on > 0.0f ? maxf(fs - 0.012f - 0.006f * hash2((int)id, 159), maxf(end - h, maxf(fabsf(x) - width, h - 3.4f))) : 9.0f;
    }
    float tw = 0.12f + 0.06f * clamp01((1.1f - h) / 0.7f), bend = 0.06f * sinf(h * 1.4f + (float)pid);
    float trunk = maxf(fabsf(x - bend) - tw, h - 3.0f);
    trunk = minf(trunk, maxf(fabsf(x - bend - 0.18f * (h - 2.2f)) - 0.05f, maxf(2.2f - h, h - 3.0f)));   /* 갈라진 가지 */
    float sd = minf(minf(crown, strands), trunk);
    *alpha = cover(sd, ppu);
    if (*alpha <= 0.0f) return rgbc(0, 0, 0);
    if (trunk <= minf(crown, strands)) return cmul(rgbc(96, 74, 60), 0.8f + 0.35f * clamp01(0.5f - (x - bend) / (2.0f * tw)));
    c = leaves(kind, u, h, ppu);
    if (strands < crown) {
        float sf = u * 17.0f + 0.8f * noise(u * 3.0f, h * 1.6f, 155);
        return cmul(c, (0.72f + 0.3f * clamp01((h - 1.0f) / 2.0f)) * (0.85f + 0.3f * hash2((int)floorf(sf) + pid * 50, 160)));
    }
    return cmul(c, 0.72f + 0.38f * clamp01(0.5f + ny * 0.45f - nx * 0.3f));
}

/* ---- 밤의 실습실 ---- */
static col_t wall_lab(const face_t *f)
{
    float u = f->u, h = f->h, ppu = f->ppu;
    if (f->wid >= 4) {                                   /* 서버 랙 */
        if (u < 0.07f || u > 1.93f || h > 5.65f || h < 0.25f) return rgbc(126, 134, 156);
        float uv = (h - 0.25f) / 0.27f, row = floorf(uv), lv = uv - row;
        int id = (int)row * 7 + (f->wid - 4) * 131;
        col_t c = cmul(rgbc(72, 78, 98), 0.9f + 0.2f * hash2(id, 107));
        c = cmix(c, rgbc(36, 40, 54), cover(minf(lv, 1.0f - lv) * 0.27f - 0.012f, ppu));
        for (int k = 0; k < 4; k++) {
            if (hash2(id + k, 109) < 0.35f) continue;
            float lu = 0.2f + 0.1f * (float)k, lr = sqrtf((u - lu) * (u - lu) + (lv - 0.5f) * (lv - 0.5f) * 0.0729f);
            static const col_t led[3] = { { 90, 255, 160 }, { 90, 220, 255 }, { 255, 190, 70 } };
            c = cmix(c, led[(int)(hash2(id + k, 110) * 2.99f)], cover(lr - 0.022f, ppu));
        }
        return cmix(c, rgbc(110, 118, 140), cover(fabsf(u - 1.55f) - 0.18f, ppu) * cover(fabsf(lv - 0.5f) * 0.27f - 0.05f, ppu) * 0.6f);
    }
    col_t c = wall_plain(f, rgbc(124, 136, 164), rgbc(84, 92, 116), rgbc(70, 76, 96));
    c = cmix(c, rgbc(150, 240, 255), cover(fabsf(h - 5.1f) - 0.035f, ppu));     /* 하늘색 띠 등 */
    c = cmix(c, rgbc(150, 200, 230), 0.25f * smooth(0.5f, 0.0f, fabsf(h - 5.1f)));
    if (f->wid == 0) {                                   /* 앞: 모니터 벽(안은 arena_screen) */
        c = cmix(c, rgbc(22, 24, 34), cover(box_sd(u, h, 4.85f, 13.15f, 1.15f, 4.85f), ppu));
        c = cmix(c, rgbc(14, 20, 40), cover(box_sd(u, h, 5.0f, 13.0f, 1.3f, 4.7f), ppu));
    } else if (f->wid == 1) {                            /* 동: 창 밖의 밤 캠퍼스 */
        float g = east_glass(u, h, 1.0f / ppu);
        if (g > 0.0f) {
            float a, y = h - 2.05f;
            col_t out = night_sky(u, h, clamp01(y / 3.0f), ppu);
            float mr = sqrtf((u - 14.2f) * (u - 14.2f) + (h - 4.4f) * (h - 4.4f));
            out = cmix(out, rgbc(80, 96, 150), 0.5f * smooth(0.9f, 0.3f, mr));
            out = cmix(out, rgbc(255, 248, 220), cover(mr - 0.28f, ppu));
            col_t cp = campus(u, y + 0.3f, 1, ppu, &a);
            out = cmix(out, cp, a);
            c = cmix(c, cmix(out, rgbc(70, 90, 130), 0.1f), g);
        }
        c = cmix(c, rgbc(170, 178, 196), cover(box_sd(u, h, 2.0f, 16.0f, 1.38f, 1.5f), ppu));
    } else if (f->wid == 2) {                            /* 뒤: 화이트보드(실습 판서), 문과 팻말 */
        float ws = box_sd(u, h, 4.0f, 12.0f, 1.4f, 3.8f);
        if (ws < 0.1f) {
            col_t w = cmix(rgbc(240, 242, 246), rgbc(30, 70, 200), clamp01(tx_at(TX_LAB, u, h, 4.4f, 3.6f, 0.52f)));
            w = cmix(w, rgbc(200, 40, 50), clamp01(tx_at(TX_MAKE, u, h, 4.45f, 2.8f, 0.42f)));
            w = cmix(w, rgbc(30, 120, 70), clamp01(tx_at(TX_CODE1, u, h, 4.45f, 2.2f, 0.36f)));
            c = cmix(c, cmix(rgbc(186, 190, 198), w, cover(ws + 0.06f, ppu)), cover(ws, ppu));
        }
        door(&c, u, h, 13.2f, 15.2f, 3.2f, rgbc(176, 182, 196), ppu);
        white_board(&c, u, h, 12.9f, 15.5f, 3.35f, 3.8f, ppu);
        c = cmix(c, KNU_INK, clamp01(tx_mid(TX_DOOR, u, h, 14.2f, 3.73f, 0.32f)));
    } else {                                             /* 서: 벽을 따라 놓인 책상과 모니터, 교표 포스터 */
        float mc = 2.0f + 2.0f * roundf((u - 2.0f) / 2.0f);
        float ms = box_sd(u, h, mc - 0.62f, mc + 0.62f, 1.05f, 1.85f);
        if (ms < 0.05f) {
            col_t s = rgbc(16, 24, 44);
            float lu = u - (mc - 0.52f), lv = (1.78f - h) / 0.09f;
            int line = (int)floorf(lv);
            float len = 0.2f + 0.75f * hash2(line + (int)mc * 17, 112), ind = 0.1f * (float)(hash2(line, (int)mc) > 0.6f);
            static const col_t cc[3] = { { 120, 230, 255 }, { 140, 250, 160 }, { 230, 236, 250 } };
            if (lv > 0.0f && lv < 7.6f && lu > ind && lu < ind + len)
                s = cmix(s, cc[line % 3], cover(fabsf(fract(lv) - 0.5f) * 0.09f - 0.018f, ppu));
            c = cmix(c, cmix(rgbc(20, 20, 26), s, cover(ms + 0.04f, ppu)), cover(ms, ppu));
            c = cmix(c, rgbc(30, 30, 36), cover(box_sd(u, h, mc - 0.06f, mc + 0.06f, 0.95f, 1.05f), ppu));
        }
        c = cmix(c, rgbc(206, 210, 220), cover(box_sd(u, h, 1.0f, 17.0f, 0.86f, 0.95f), ppu));
        c = cmix(c, cmul(rgbc(206, 210, 220), 0.6f), cover(box_sd(u, h, 1.0f, 17.0f, 0.0f, 0.86f), ppu) * 0.5f);
        white_board(&c, u, h, 8.1f, 9.9f, 2.5f, 4.6f, ppu);
        if (box_sd(u, h, 8.1f, 9.9f, 2.5f, 4.6f) < 0.0f) {
            float hh = 0.4f, w = knu_sig_w(hh, 1);
            c = cmix(c, KNU_RED, knu_sig_wall(u, h, 9.0f - w * 0.5f, 4.4f, hh, 1, ppu));
            c = cmix(c, KNU_INK, clamp01(tx_mid(TX_UNIV, u, h, 9.0f, 2.95f, 0.22f)));
        }
    }
    return c;
}

/* 눈 (px, py)에서 (rx, ry) 쪽으로 그은 선이 처음 닿는 벽까지의 거리. 칸과 면(side), 걸음의 방향을 적는다 */
static float arena_cast(float px, float py, float rx, float ry, int *omx, int *omy, int *oside, int *osx, int *osy)
{
    int mx = (int)px, my = (int)py, sx, sy, side = 0;
    float ddx = fabsf(rx) < 1e-6f ? 1e6f : fabsf(1.0f / rx), ddy = fabsf(ry) < 1e-6f ? 1e6f : fabsf(1.0f / ry), sdx, sdy;
    if (rx < 0) { sx = -1; sdx = (px - (float)mx) * ddx; } else { sx = 1; sdx = ((float)mx + 1.0f - px) * ddx; }
    if (ry < 0) { sy = -1; sdy = (py - (float)my) * ddy; } else { sy = 1; sdy = ((float)my + 1.0f - py) * ddy; }
    for (int k = 0; k < 2 * BOSS_MAP; k++) {
        if (sdx < sdy) { sdx += ddx; mx += sx; side = 0; }
        else           { sdy += ddy; my += sy; side = 1; }
        if (solid(mx, my)) break;
    }
    float d = side == 0 ? sdx - ddx : sdy - ddy;
    *omx = mx; *omy = my; *oside = side; *osx = sx; *osy = sy;
    return d < 0.05f ? 0.05f : d;
}

/* 바깥 벽까지만 가는 선(상자를 지나친다). 일청담의 나무 사이로 보이는 뒤를 칠하는 데 쓴다 */
static float arena_cast_outer(float px, float py, float rx, float ry, int *omx, int *omy, int *oside, int *osx, int *osy)
{
    int mx = (int)px, my = (int)py, sx, sy, side = 0;
    float ddx = fabsf(rx) < 1e-6f ? 1e6f : fabsf(1.0f / rx), ddy = fabsf(ry) < 1e-6f ? 1e6f : fabsf(1.0f / ry), sdx, sdy;
    if (rx < 0) { sx = -1; sdx = (px - (float)mx) * ddx; } else { sx = 1; sdx = ((float)mx + 1.0f - px) * ddx; }
    if (ry < 0) { sy = -1; sdy = (py - (float)my) * ddy; } else { sy = 1; sdy = ((float)my + 1.0f - py) * ddy; }
    for (int k = 0; k < 2 * BOSS_MAP; k++) {
        if (sdx < sdy) { sdx += ddx; mx += sx; side = 0; }
        else           { sdy += ddy; my += sy; side = 1; }
        if (mx <= 0 || my <= 0 || mx >= BOSS_MAP - 1 || my >= BOSS_MAP - 1) break;
    }
    float d = side == 0 ? sdx - ddx : sdy - ddy;
    *omx = mx; *omy = my; *oside = side; *osx = sx; *osy = sy;
    return d < 0.05f ? 0.05f : d;
}

/* 선이 닿은 벽면의 번호와 가로 자리 */
static void face_of(float px, float py, float rx, float ry, float d, int mx, int my, int side, int sx, int sy, face_t *f)
{
    float hx = px + d * rx, hy = py + d * ry;
    float nx = side == 0 ? (float)-sx : 0.0f, ny = side == 1 ? (float)-sy : 0.0f, uq = ny * hx - nx * hy;
    f->ppu = UNIT / d;
    if (mx > 0 && my > 0 && mx < BOSS_MAP - 1 && my < BOSS_MAP - 1) {
        int x0 = mx < BOSS_MAP / 2 ? 5 : 11, y0 = my < BOSS_MAP / 2 ? 5 : 11;
        f->wid = 4 + (mx >= BOSS_MAP / 2) + 2 * (my >= BOSS_MAP / 2);
        float k = side == 0 ? -nx : ny, base = side == 0 ? (float)y0 : (float)x0;
        f->u = uq - (k > 0.0f ? k * base : k * (base + 2.0f));
    } else {
        f->wid = side == 1 ? (my == 0 ? 0 : 2) : (mx == BOSS_MAP - 1 ? 1 : 3);
        f->u = uq + (f->wid >= 2 ? (float)BOSS_MAP : 0.0f);
    }
}

/* 벽의 세로줄들. 벽까지의 거리를 zbuf에 적는다(모형이 벽 뒤에 숨는 데 쓴다) */
static void arena_walls(int from, int to, void *arg)
{
    const view_job_t *j = arg;
    image_t *im = j->im;
    float px = j->px, py = j->py, dx = j->dx, dy = j->dy, plx = -dy * PLANE, ply = dx * PLANE;
    for (int x = from; x < to; x++) {
        float cam = 2.0f * ((float)x + 0.5f) / (float)VW - 1.0f, rx = dx + plx * cam, ry = dy + ply * cam;
        int mx, my, side, sx, sy;
        float d = arena_cast(px, py, rx, ry, &mx, &my, &side, &sx, &sy);
        zbuf[x] = d;
        face_t f, fb;
        face_of(px, py, rx, ry, d, mx, my, side, sx, sy, &f);
        /* 일청담의 나무(상자) 뒤: 바깥 벽까지 한 번 더 그어 둔다. 모형은 여전히 나무에서 가린다(zbuf) */
        int back = arena == BOSS_ARENA_PLAZA && f.wid >= 4, sideb = 0;
        float db = 0.0f, ytb = 0.0f, ybb = 0.0f, visb = 1.0f, shadeb = 1.0f;
        if (back) {
            int mx2, my2, sx2, sy2;
            db = arena_cast_outer(px, py, rx, ry, &mx2, &my2, &sideb, &sx2, &sy2);
            face_of(px, py, rx, ry, db, mx2, my2, sideb, sx2, sy2, &fb);
            ytb = MID - (WALL_H - EZ) * UNIT / db; ybb = MID + EZ * UNIT / db;
            visb = expf(-db * FOG_K); shadeb = (sideb ? 0.86f : 1.0f) * lamp(x);
        }
        float yt = MID - (WALL_H - EZ) * UNIT / d, yb = MID + EZ * UNIT / d;
        int y0 = (int)floorf(yt), y1 = (int)ceilf(yb);
        if (y0 < VY) y0 = VY;
        if (y1 > VY + VH) y1 = VY + VH;
        float vis = expf(-d * FOG_K), shade = (side ? (arena == BOSS_ARENA_LAB ? 0.8f : 0.86f) : 1.0f) * lamp(x);
        for (int y = y0; y < y1; y++) {
            float v = clamp01(((float)y + 0.5f - yt) / (yb - yt)), a = 1.0f;
            float cov = minf(minf((float)(y + 1) - yt, yb - (float)y), 1.0f);
            f.h = (1.0f - v) * WALL_H;
            col_t c;
            if (arena == BOSS_ARENA_CLASS)
                c = f.wid < 4 ? wall_class(&f) : ((f.wid == 4 || f.wid == 7) ? bookshelf(f.u, f.h, f.ppu)
                                                  : lockers(f.u, f.h, f.ppu, f.wid == 5 ? rgbc(198, 204, 212) : rgbc(230, 218, 184)));
            else if (arena == BOSS_ARENA_PLAZA) c = wall_plaza(&f, &a);
            else c = wall_lab(&f);
            if (back && a < 1.0f && (float)y + 1.0f > ytb && (float)y < ybb) {
                float ab = 1.0f, covb = minf(minf((float)(y + 1) - ytb, ybb - (float)y), 1.0f);
                fb.h = (1.0f - clamp01(((float)y + 0.5f - ytb) / (ybb - ytb))) * WALL_H;
                col_t cb = wall_plaza(&fb, &ab);
                if (ab > 0.0f) px_mix(im, x, y, cmix(FOG, cmul(cb, shadeb), visb), covb * ab);
            }
            if (a > 0.0f) px_mix(im, x, y, cmix(FOG, cmul(c, shade), vis), cov * a);
        }
    }
}

/* ---- 큰 화면의 초파리 뇌(강의실의 빔 프로젝터 화면, 실습실의 모니터 벽) ---- */
/* 배경은 눈이 멈춰 있으면 적어 둔 것을 다시 쓰므로, 화면의 안은 매 장 그 위에 따로 칠한다. 뇌 표시(왼쪽 위)와 같은
 * 값(집단별 반응 brain_rate)을 쓴다: 왼쪽은 뇌의 꼴에 집단마다 점 하나(반응이 셀수록 크고 밝다), 오른쪽은 집단마다
 * 막대 하나와 뛰어오르는 기준의 점선. 제목 띠의 오른쪽 끝에 흰 판과 교표, KNU */
typedef struct {
    image_t *im;
    float px, py, dx, dy, u0, u1, h0, h1, takeoff;
    const float *rate;
    int dark, tick;
} scr_job_t;

static col_t brain_screen(const scr_job_t *s, float lu, float lh, float W, float H, float ppu)
{
    int dark = s->dark;
    col_t c = dark ? rgbc(12, 18, 40) : rgbc(250, 250, 246);
    col_t base = dark ? rgbc(34, 50, 92) : rgbc(226, 230, 238), hot = dark ? rgbc(120, 240, 255) : KNU_RED, hot2 = dark ? rgbc(255, 255, 255) : rgbc(250, 190, 40);
    if (lh < 0.5f) {                                                         /* 제목 띠 */
        float sw = knu_sig_w(0.2f, 0) + 0.16f, bx0 = W - 0.1f - sw;
        if (lu > bx0) {
            c = cmix(dark ? rgbc(24, 38, 76) : KNU_RED, rgbc(250, 250, 248), cover(box_sd(lu, lh, bx0, W - 0.1f, 0.06f, 0.44f), ppu));
            return cmix(c, KNU_RED, knu_sig(lu, lh, bx0 + 0.08f, 0.25f - sig_emblem(0.2f, 0) * 0.5f, 0.2f, 0, 1.0f / ppu));
        }
        c = dark ? rgbc(24, 38, 76) : KNU_RED;
        return cmix(c, dark ? rgbc(150, 240, 255) : rgbc(255, 255, 255), clamp01(tx_at(TX_BRAIN, lu, -lh, 0.25f, -0.1f, 0.32f)));
    }
    float bx0 = 0.25f, bx1 = W * 0.42f, by0 = 0.7f, by1 = H - 0.25f, bcx = (bx0 + bx1) * 0.5f, bcy = (by0 + by1) * 0.5f;
    float rx = (bx1 - bx0) * 0.5f, ry = (by1 - by0) * 0.5f;
    if (lu < bx1 + 0.1f) {                                                   /* 뇌: 가운데 덩이와 양옆으로 넓은 시각엽 */
        float e1 = sqrtf((lu - bcx) * (lu - bcx) / (rx * 0.42f * rx * 0.42f) + (lh - bcy) * (lh - bcy) / (ry * 0.85f * ry * 0.85f));
        float e2 = sqrtf((lu - bcx) * (lu - bcx) / (rx * rx) + (lh - bcy - ry * 0.1f) * (lh - bcy - ry * 0.1f) / (ry * 0.5f * ry * 0.5f));
        float in = (minf(e1, e2) - 1.0f) * minf(rx, ry) * 0.5f, ins = cover(in, ppu);
        c = cmix(c, base, ins);
        c = cmix(c, dark ? rgbc(80, 130, 200) : rgbc(150, 156, 170), cover(fabsf(in) - 0.02f, ppu));
        if (ins > 0.0f) {
            float gu = (lu - bx0) / (bx1 - bx0) * 7.0f, gv = (lh - by0) / (by1 - by0) * 5.0f;
            int gi = (int)floorf(gu), gj = (int)floorf(gv), g = gj * 7 + gi;
            if (gi >= 0 && gi < 7 && gj >= 0 && gj < 5 && g < BRAIN_GROUP_COUNT) {
                float r = s->rate ? clamp01(s->rate[g]) : 0.5f + 0.5f * sinf((float)s->tick * 0.2f + (float)g);
                float du = (fract(gu) - 0.5f) * (bx1 - bx0) / 7.0f, dv = (fract(gv) - 0.5f) * (by1 - by0) / 5.0f;
                float dd = sqrtf(du * du + dv * dv), rad = 0.035f + 0.075f * r;
                col_t dc = cmix(hot, hot2, r * r);
                c = cmix(c, dc, 0.35f * smooth(rad * 2.2f, rad, dd) * r * ins);
                c = cmix(c, dc, cover(dd - rad, ppu) * ins);
            }
        }
        return c;
    }
    float ax0 = W * 0.47f, ax1 = W - 0.25f, ay0 = 0.85f, ay1 = H - 0.35f;     /* 막대 */
    if (lu >= ax0 && lu <= ax1 && lh >= ay0 - 0.05f && lh <= ay1 + 0.05f) {
        float slot = (ax1 - ax0) / (float)BRAIN_GROUP_COUNT, gf = (lu - ax0) / slot;
        int g = (int)gf;
        if (g >= BRAIN_GROUP_COUNT) g = BRAIN_GROUP_COUNT - 1;
        float r = s->rate ? clamp01(s->rate[g]) : 0.5f + 0.5f * sinf((float)s->tick * 0.2f + (float)g);
        float top = ay1 - r * (ay1 - ay0), fu = fract(gf);
        float bar = cover(fabsf(fu - 0.5f) * slot - slot * 0.32f, ppu) * cover(top - lh, ppu) * (float)(lh <= ay1);
        c = cmix(c, cmix(hot, hot2, clamp01((ay1 - lh) / (ay1 - ay0))), bar);
        float th = ay1 - s->takeoff * (ay1 - ay0);
        c = cmix(c, dark ? rgbc(255, 200, 80) : rgbc(40, 44, 60), cover(fabsf(lh - th) - 0.015f, ppu) * (float)(fract(lu * 3.0f) < 0.6f) * 0.8f);
        c = cmix(c, dark ? rgbc(90, 110, 160) : rgbc(160, 164, 176), cover(fabsf(lh - ay1) - 0.012f, ppu));
    }
    return c;
}

static void screen_cols(int from, int to, void *arg)
{
    const scr_job_t *s = arg;
    image_t *im = s->im;
    float plx = -s->dy * PLANE, ply = s->dx * PLANE, W = s->u1 - s->u0, H = s->h1 - s->h0;
    for (int x = from; x < to; x++) {
        float cam = 2.0f * ((float)x + 0.5f) / (float)VW - 1.0f, rx = s->dx + plx * cam, ry = s->dy + ply * cam;
        int mx, my, side, sx, sy;
        float d = arena_cast(s->px, s->py, rx, ry, &mx, &my, &side, &sx, &sy);
        if (side != 1 || my != 0) continue;
        float u = s->px + d * rx, ppu = UNIT / d;
        float cu = cover(maxf(s->u0 - u, u - s->u1), ppu);
        if (cu <= 0.0f) continue;
        float yt = MID - (s->h1 - EZ) * UNIT / d, yb = MID - (s->h0 - EZ) * UNIT / d;
        int y0 = (int)floorf(yt), y1 = (int)ceilf(yb);
        if (y0 < VY) y0 = VY;
        if (y1 > VY + VH) y1 = VY + VH;
        float vis = 0.5f + 0.5f * expf(-d * FOG_K);
        for (int y = y0; y < y1; y++) {
            float h = EZ + (MID - ((float)y + 0.5f)) / ppu;
            float cov = minf(minf((float)(y + 1) - yt, yb - (float)y), 1.0f) * cu;
            col_t c = brain_screen(s, u - s->u0, s->h1 - h, W, H, ppu);
            if (s->dark) {                                                   /* 모니터 여섯 장의 틈 */
                float lu = u - s->u0, lh = s->h1 - h;
                c = cmix(c, rgbc(22, 24, 34), cover(minf(fabsf(lu - W / 3.0f), minf(fabsf(lu - 2.0f * W / 3.0f), fabsf(lh - H * 0.5f))) - 0.05f, ppu));
            }
            px_mix(im, x, y, cmix(FOG, c, vis), cov);
        }
    }
}

static void screen_job(scr_job_t *s)
{
    if (arena == BOSS_ARENA_LAB) { s->u0 = 5.0f; s->u1 = 13.0f; s->h0 = 1.3f; s->h1 = 4.7f; s->dark = 1; }
    else { s->u0 = 9.3f; s->u1 = 12.9f; s->h0 = 1.6f; s->h1 = 4.4f; s->dark = 0; }
    par_for(VW, 16, screen_cols, s);
}

static void arena_screen(image_t *im, const boss_snap_t *b, const boss_view_t *v, float px, float py, float dx, float dy)
{
    if (arena == BOSS_ARENA_PLAZA) return;
    scr_job_t s = { im, px, py, dx, dy, 0, 0, 0, 0, v->takeoff > 0.0f ? v->takeoff : 0.6f, v->brain_rate, 0, b->tick };
    screen_job(&s);
}

/* 맵을 고르고 그 맵의 안개와 빛을 맞춘다. 그리는 장마다 부른다 */
static void arena_set_look(int which)
{
    tx_make();
    which = ((which % BOSS_ARENAS) + BOSS_ARENAS) % BOSS_ARENAS;
    if (which != arena) bg_reset = 1;
    arena = which;
    if (arena == BOSS_ARENA_CLASS)      { FOG = rgbc(226, 222, 212); fog_k = 0.03f;  lamp_a = 1.04f; lamp_k = 0.1f; }
    else if (arena == BOSS_ARENA_PLAZA) { FOG = rgbc(198, 220, 238); fog_k = 0.028f; lamp_a = 1.02f; lamp_k = 0.06f; }
    else                                { FOG = rgbc(24, 30, 56);    fog_k = 0.035f; lamp_a = 1.08f; lamp_k = 0.18f; }
}

/* ---- 맵 뽑기(boss_view.h의 boss_view_slot) ---- */
/* 카드: 그 맵을 방 가운데쯤에서 앞 벽(북쪽)을 보고 작게 그린 한 장. 크기가 바뀔 때만 다시 그린다 */
static image_t *card_im[BOSS_ARENAS];

static void arena_preview(image_t *dst, int which)
{
    int vw = VW, vh = VH, vy = VY, keep = arena;
    float mid = MID, unit = UNIT, ez = EZ;
    arena_set_look(which);
    VW = dst->w; VH = dst->h; VY = 0; MID = (float)dst->h * 0.5f; UNIT = (float)dst->w * UNIT_PER_W; EZ = BOSS_VIEW_EYE_H;
    view_job_t job = { dst, 9.0f, 8.6f, 0.0f, -1.0f };
    par_for(VH, 8, arena_ground, &job);
    par_for(VW, 16, arena_walls, &job);
    if (which != BOSS_ARENA_PLAZA) {
        scr_job_t s = { dst, 9.0f, 8.6f, 0.0f, -1.0f, 0, 0, 0, 0, 0.6f, NULL, 0, 7 };
        screen_job(&s);
    }
    VW = vw; VH = vh; VY = vy; MID = mid; UNIT = unit; EZ = ez;
    arena_set_look(keep);
    bg_reset = 1;
}

/* 윤곽선 글자: 짙은 테를 여덟 방향으로 두르고 그 위에 글자. (cx, y)는 가운데 위 */
static void otext(image_t *im, float cx, float y, const char *s, rgb_t col, float cell, float a)
{
    float x = cx - hd_text_w(s, cell) * 0.5f, o = maxf(2.0f, cell * 0.07f);
    for (int k = 0; k < 8; k++) {
        float ang = (float)k * 0.785398f;
        hd_text(im, x + cosf(ang) * o, y + sinf(ang) * o, s, hd_rgb(14, 12, 24), cell, a);
    }
    hd_text(im, x, y, s, col, cell, a);
}

/* 흰 판 위의 시그니처(교표 왼쪽, KNU 오른쪽). (x, y)는 판의 왼쪽 위, hh는 글자 높이(픽셀) */
static void sig_plate(image_t *im, float x, float y, float hh)
{
    float w = knu_sig_w(hh, 0), h = knu_sig_h(hh, 0), m = hh * 0.35f;
    hd_rrect(im, x, y, w + 2.0f * m, h + 2.0f * m, m * 0.6f, hd_rgb(250, 250, 248), 1.0f);
    rgb_t red = hd_rgb((int)KNU_RED.r, (int)KNU_RED.g, (int)KNU_RED.b);
    for (int py = (int)(y + m) - 1; py < (int)(y + m + h) + 2; py++)
        for (int px = (int)(x + m) - 1; px < (int)(x + m + w) + 2; px++)
            hd_blend(im, px, py, red, knu_sig((float)px + 0.5f, (float)py + 0.5f, x + m, y + m, hh, 0, 1.0f));
}

void boss_view_slot_hd(image_t *im, int ms, int which)
{
    if (!im || im->w < 64 || im->h < 64) return;
    if (!have_map) load_map();                       /* 싸움을 그리기 전이라 방의 지도를 아직 읽지 않았을 수 있다 */
    tx_make();
    which = ((which % BOSS_ARENAS) + BOSS_ARENAS) % BOSS_ARENAS;
    float W = (float)im->w, H = (float)im->h, k = W / 1440.0f;
    int cw = ((int)(W * 0.40f)) & ~1, ch = ((int)((float)cw * 0.5625f)) & ~1;
    if (cw > SCREEN_W * HD_MAX_SCALE) return;
    for (int i = 0; i < BOSS_ARENAS; i++) {
        if (card_im[i] && (card_im[i]->w != cw || card_im[i]->h != ch)) { image_free(card_im[i]); card_im[i] = NULL; }
        if (!card_im[i] && (card_im[i] = image_new(cw, ch))) arena_preview(card_im[i], i);
    }
    /* 바탕: 짙은 남색에서 아래로 보랏빛, 양옆이 어둡다 */
    for (int y = 0; y < im->h; y++) {
        float t = (float)y / H;
        uint8_t *o = im->px + (size_t)y * (size_t)im->w * 3;
        for (int x = 0; x < im->w; x++, o += 3) {
            float e = ((float)x / W - 0.5f) * 2.0f, vg = 1.0f - 0.35f * e * e;
            o[0] = to8((16.0f + 22.0f * t) * vg); o[1] = to8((18.0f + 6.0f * t) * vg); o[2] = to8((36.0f + 18.0f * t) * vg);
        }
    }
    float pos = boss_view_slot(ms, which), speed = (pos - boss_view_slot(ms - 50, which)) * 20.0f;
    int stop = ms >= BOSS_VIEW_SLOT_STOP_MS, since = ms - BOSS_VIEW_SLOT_STOP_MS;
    float cx = W * 0.5f, cy = H * 0.5f, gap = 26.0f * k, step = (float)ch + gap;
    int wx0 = (int)(cx - (float)cw * 0.5f), wy0 = (int)(cy - (float)ch * 0.5f - step * 0.3f), wy1 = (int)(cy + (float)ch * 0.5f + step * 0.3f);
    float calm = stop ? clamp01((float)since / 200.0f) : 0.0f;                 /* 멈춘 뒤 이웃 카드가 어둠에 잠긴다 */
    if (wy0 < 0) wy0 = 0;
    if (wy1 > im->h) wy1 = im->h;
    /* 돌림판: 카드가 위에서 아래로 흐른다. 가운데에서 멀수록 어둡고, 빠를 때는 위로 번진 잔상 */
    for (int n = -2; n <= 2; n++) {
        int i = (int)floorf(pos) + n, card = ((i % BOSS_ARENAS) + BOSS_ARENAS) % BOSS_ARENAS;
        float top = cy - (float)ch * 0.5f - ((float)i - pos) * step;
        const image_t *src = card_im[card];
        if (!src || top + (float)ch < (float)wy0 || top > (float)wy1) continue;
        int ghosts = speed > 4.0f ? 2 : 0;
        for (int g = ghosts; g >= 0; g--) {
            float off = (float)g * minf(speed, 20.0f) * 2.2f * k, ga = g ? 0.28f : 1.0f;
            int ty = (int)lroundf(top - off);
            for (int y = 0; y < ch; y++) {
                int dy = ty + y;
                if (dy < wy0 || dy >= wy1) continue;
                float far = clamp01(fabsf((float)dy - cy) / (step * 0.9f) - 0.45f), dim = 1.0f - (0.55f + 0.4f * calm) * far;
                const uint8_t *s = src->px + (size_t)y * (size_t)cw * 3;
                uint8_t *o = im->px + ((size_t)dy * (size_t)im->w + (size_t)wx0) * 3;
                for (int x = 0; x < cw; x++, s += 3, o += 3) {
                    o[0] = to8((float)o[0] + ((float)s[0] * dim - (float)o[0]) * ga);
                    o[1] = to8((float)o[1] + ((float)s[1] * dim - (float)o[1]) * ga);
                    o[2] = to8((float)o[2] + ((float)s[2] * dim - (float)o[2]) * ga);
                }
            }
        }
        float ny = top + (float)ch - 64.0f * k;                              /* 카드 아래쪽의 맵 이름 */
        if (ny > (float)wy0 && ny + 44.0f * k < (float)wy1 && (!stop || fabsf(top + (float)ch * 0.5f - cy) < 2.0f)) otext(im, cx, ny, boss_view_arena_name(card), hd_rgb(255, 255, 255), 40.0f * k, 1.0f);
    }
    /* 창의 위아래 끝은 어둡게 사라진다 */
    for (int y = wy0; y < wy1; y++) {
        float e = minf((float)(y - wy0), (float)(wy1 - 1 - y)) / (step * 0.28f);
        if (e >= 1.0f) continue;
        float m = 1.0f - 0.8f * (1.0f - e);
        uint8_t *o = im->px + ((size_t)y * (size_t)im->w + (size_t)wx0) * 3;
        for (int x = 0; x < cw; x++, o += 3) { o[0] = to8((float)o[0] * m); o[1] = to8((float)o[1] * m); o[2] = to8((float)o[2] * m); }
    }
    /* 가운데 카드의 테. 멈추면 노랗게 바뀌고, 한 번 하얗게 빛나며 테가 바깥으로 퍼진다 */
    rgb_t frame = stop ? hd_rgb(255, 214, 80) : hd_rgb(236, 238, 244);
    float fx = cx - (float)cw * 0.5f - 10.0f * k, fy = cy - (float)ch * 0.5f - 10.0f * k, fw = (float)cw + 20.0f * k, fh = (float)ch + 20.0f * k;
    hd_rrect_stroke(im, fx, fy, fw, fh, 14.0f * k, 6.0f * k, frame, 1.0f);
    if (stop && since < 450) {
        float t = (float)since / 450.0f, grow = 50.0f * k * t;
        hd_rrect_stroke(im, fx - grow, fy - grow, fw + 2.0f * grow, fh + 2.0f * grow, 14.0f * k + grow, 8.0f * k * (1.0f - t), hd_rgb(255, 230, 140), 1.0f - t);
        if (since < 220) hd_rrect(im, cx - (float)cw * 0.5f, cy - (float)ch * 0.5f, (float)cw, (float)ch, 4.0f, hd_rgb(255, 255, 255), 0.6f * (1.0f - (float)since / 220.0f));
    }
    for (int s = -1; s <= 1; s += 2) {                                       /* 가운데 카드를 가리키는 세모 */
        float ax = cx + (float)s * ((float)cw * 0.5f + 52.0f * k);
        for (int i = 0; i < 6; i++) {
            float t = (float)i / 5.0f;
            hd_line(im, ax - (float)s * 18.0f * k * t, cy - 18.0f * k * (1.0f - t), ax - (float)s * 18.0f * k * t, cy + 18.0f * k * (1.0f - t), 5.0f * k, frame, 1.0f);
        }
    }
    sig_plate(im, 28.0f * k, 24.0f * k, 30.0f * k);
    otext(im, cx, 26.0f * k, "결전 장소는?", hd_rgb(255, 214, 80), 62.0f * k, 1.0f);
    if (stop) {                                                              /* 맵 이름이 크게: 처음엔 조금 크다가 제 크기로 */
        float t = clamp01((float)since / 160.0f), cell = 72.0f * k * (1.25f - 0.25f * t);
        otext(im, cx, (float)wy1 + 6.0f * k + 10.0f * k * (1.0f - t), boss_view_arena_name(which), hd_rgb(255, 255, 255), cell, t);
        otext(im, cx, H - 52.0f * k, "경북대학교에서 거대 초파리와 결전!", hd_rgb(236, 238, 244), 28.0f * k, t);
    }
}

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
