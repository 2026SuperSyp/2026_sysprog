/* art_room.c : 로비의 배경. 눈 오는 밤의 따뜻한 방 (파티가 곧 시작될 곳)
 *
 * 그리는 것: 널빤지 벽과 마룻바닥, 왼쪽에 꼬마전구를 감은 나무, 그 옆에 눈 내리는 밤이 보이는 창(묶어 둔 커튼)과
 * 간식 탁자, 가운데 천장에 매단 종이 등, 오른쪽에 불을 피운 벽돌 벽난로, 벽 위쪽에 꼬마전구 줄과 파티 깃발 줄, 풍선,
 * 바닥에 둥근 깔개. 시프봇은 깔개 위에 서고 초파리는 종이 등 밑, 창과 벽난로 사이의 빈 곳을 돈다.
 *
 * 그리는 법: 먼저 칸마다 벽과 바닥을 칠하면서 "그 자리가 받는 따뜻한 빛"(벽난로와 종이 등에서 멀수록 약하다)을
 * 곱한다. 그래서 불 가까이는 밝고 구석은 어둡다. 그 위에 물건들을 깊이 순서대로 올리고, 전구와 불빛은 art_glow로
 * 둘레를 물들인다. 움직이지 않는 작은 물건은 네모의 표로 적어 두고 한꺼번에 칠한다. 움직이는 것은 불꽃, 창밖의 눈,
 * 전구의 깜박임, 불 가까운 곳의 일렁임뿐이고 모두 t의 식이다. */
#include "ui/art_grid.h"

#include <math.h>

#define ZL(n)   (ART_BACK - 1.0e6f * (float)(40 - (n)))     /* 깊이의 단계. n이 클수록 가깝다(0~40) */
#define FLOOR_Y 348.0f               /* 벽과 바닥이 만나는 높이 */
#define WX0     148.0f               /* 창의 유리 */
#define WY0     96.0f
#define WX1     300.0f
#define WY1     252.0f
#define FIRE_X  478.0f               /* 벽난로의 가운데 */
#define LAMP_X  380.0f               /* 종이 등 */
#define LAMP_Y  106.0f
#define TREE_X  70.0f                /* 나무의 가운데 */
#define RUG_X   318.0f               /* 깔개의 가운데와 반지름. 아래 끝(494)이 맨 아래 글자 줄(502)에 닿지 않는다 */
#define RUG_Y   446.0f
#define RUG_RX  220.0f
#define RUG_RY  48.0f

/* 전구의 색: 따뜻한 흰색, 빨강, 초록, 파랑, 노랑, 분홍 */
static const float PAL[6][3] = { { 255, 214, 140 }, { 255, 92, 80 }, { 110, 226, 130 }, { 120, 170, 255 }, { 255, 180, 60 }, { 250, 130, 210 } };
/* 깃발과 풍선의 색: 산호색, 겨자색, 청록, 크림색 */
static const float FLAG[4][3] = { { 236, 96, 80 }, { 240, 190, 70 }, { 70, 180, 170 }, { 240, 226, 196 } };

static inline int col_of(float x) { return (int)floorf(x * (ART_COLS / ART_W)); }
static inline int row_of(float y) { return (int)floorf(y * (ART_ROWS / ART_H)); }
static inline float fract(float v) { return v - floorf(v); }

/* 단위 좌표의 네모에 걸친 칸을 모두 돈다. 안에서 칸은 (c, r)이다 */
#define EACH(x0, y0, x1, y1) \
    for (int r = row_of(y0); r <= row_of(y1); r++) \
        for (int c = col_of(x0); c <= col_of(x1); c++)

/* 움직이지 않는 작은 물건들. 네모 하나가 { 깊이의 단계, 왼쪽, 위, 오른쪽, 아래, 색 셋, 밝기 }다 */
#define WOOD 255, 206, 150           /* 창틀의 밝은 나무 */
#define GOLD 250, 200, 80            /* 우승컵 */
#define DESK 255, 190, 120           /* 탁자의 나무 */
#define PINK 250, 140, 156           /* 케이크의 빵과 크림 */
#define CREAM 255, 240, 226
static const float STILL[][9] = {
    /* 창틀(유리 148~300, 96~252의 둘레)과 창살, 창턱. 창턱 윗면에는 바깥의 푸른 빛이 내려앉는다 */
    { 7, 140, 88, 308, 96, WOOD, 0.64f }, { 7, 140, 96, 148, 252, WOOD, 0.52f }, { 7, 300, 96, 308, 252, WOOD, 0.64f },
    { 7, 221.6f, 96, 226.4f, 252, WOOD, 0.48f }, { 7, 148, 172, 300, 176, WOOD, 0.48f },
    { 7, 134, 252, 314, 256, 190, 210, 250, 0.50f }, { 7, 134, 256, 314, 264, WOOD, 0.40f },
    /* 벽난로 선반 위: 양 끝의 초 둘, 가운데의 금빛 우승컵(위에서부터 넓은 테, 양쪽 손잡이, 그릇, 대, 받침) */
    { 10, 411.2f, 180, 420.8f, 196, 240, 226, 200, 0.50f }, { 10, 535.2f, 180, 544.8f, 196, 240, 226, 200, 0.50f },
    { 10, 461, 160, 495, 164, GOLD, 0.84f }, { 10, 456.2f, 164, 461, 172, GOLD, 0.62f }, { 10, 495, 164, 499.8f, 172, GOLD, 0.62f },
    { 10, 466, 164, 490, 172, GOLD, 0.70f }, { 10, 470, 172, 486, 180, GOLD, 0.58f }, { 10, 475.6f, 180, 480.4f, 188, GOLD, 0.45f },
    { 10, 470, 188, 486, 192, GOLD, 0.52f }, { 10, 464, 192, 492, 196, GOLD, 0.64f },
    /* 나무의 밑동과 화분, 종이 등을 매단 줄 */
    { 11, 65, 380, 75, 396, 170, 110, 70, 0.22f }, { 11, 50, 396, 90, 416, 220, 110, 80, 0.34f }, { 11, 378.8f, 0, 381.2f, 82, 170, 130, 100, 0.26f },
    /* 간식 탁자(상판, 앞판, 다리 둘), 두 단 케이크(단마다 위에 크림)와 거기 꽂은 초, 컵 둘 */
    { 11, 126, 324, 224, 328, DESK, 0.80f }, { 11, 132, 328, 218, 336, DESK, 0.34f }, { 11, 134, 336, 141, 384, DESK, 0.44f },
    { 11, 209, 336, 216, 384, DESK, 0.44f }, { 11, 140, 312, 192, 324, PINK, 0.62f }, { 11, 140, 308, 192, 312, CREAM, 0.82f },
    { 11, 150, 296, 182, 308, PINK, 0.70f }, { 11, 150, 292, 182, 296, CREAM, 0.90f }, { 11, 164, 280, 169, 292, CREAM, 0.60f },
    { 11, 198, 312, 207, 324, 236, 96, 80, 0.60f }, { 11, 211, 312, 220, 324, 70, 180, 170, 0.60f },
};

/* 둥글게 번지는 빛. 가운데가 amt이고 반지름 rad에서 0이 된다 */
static void halo(float cx, float cy, float rad, const float *k, float amt)
{
    EACH(cx - rad, cy - rad, cx + rad, cy + rad) {
        float d = hypotf(ART_X(c) - cx, ART_Y(r) - cy) / rad;
        if (d < 1.0f) art_glow(c, r, k[0], k[1], k[2], amt * (1.0f - d) * (1.0f - d));
    }
}

/* 벽난로의 불빛이 닿는 정도(0~1). 불에서 멀수록 약하다 */
static float fire_at(float x, float y)
{
    float fx = (x - FIRE_X) / 210.0f, fy = (y - 330.0f) / 150.0f;
    return 1.0f / (1.0f + 3.0f * (fx * fx + fy * fy));
}

/* 방 안의 한 점이 받는 빛: 어디에나 있는 옅은 빛 + 벽난로의 불빛 + 종이 등의 빛.
 * fire는 지금 불의 세기(1 안팎)인데, 불에서 먼 곳은 일렁이지 않게 해서 장마다 바뀌는 칸을 불 둘레로 좁힌다 */
static float warm(float x, float y, float fire)
{
    float lx = (x - LAMP_X) / 120.0f, ly = (y - LAMP_Y) / 120.0f, f = fire_at(x, y);
    return 0.33f + 0.50f * f * (1.0f + (fire - 1.0f) * art_smooth(0.10f, 0.35f, f)) + 0.20f / (1.0f + 3.0f * (lx * lx + ly * ly));
}

/* 이어지는 번호 s의 전구 색. 번호가 정수를 넘어갈 때 다음 색으로 부드럽게 바뀐다 */
static void pal_at(float s, float *k)
{
    int i = (int)floorf(s);
    float f = art_smooth(0.75f, 1.0f, s - (float)i);
    for (int q = 0; q < 3; q++) k[q] = art_mix(PAL[i % 6][q], PAL[(i + 1) % 6][q], f);
}

/* 벽난로의 아궁이 안인가. 위가 둥근 문 모양이다 */
static int in_hole(float x, float y)
{
    float dx = fabsf(x - FIRE_X);
    return y < 346.0f && dx < 37.0f && (y >= 300.0f || hypotf(dx, y - 300.0f) < 37.0f);
}

/* ---- 벽과 바닥 ---- */
static void paint_room(float fire)
{
    for (int r = 0; r < ART_ROWS; r++)
        for (int c = 0; c < ART_COLS; c++) {
            float x = ART_X(c), y = ART_Y(r), f = fire_at(x, y), k;
            /* 구석으로 갈수록 어둡다 */
            float L = warm(x, y, fire) * (1.0f - 0.38f * art_smooth(0.5f, 1.2f, hypotf((x - 400.0f) / 560.0f, (y - 300.0f) / 330.0f)));
            if (x >= WX0 && x < WX1 && y >= WY0 && y < WY1) continue;                /* 창의 유리 자리는 비워 둔다 */
            if (y < FLOOR_Y) {
                /* 벽: 너비 27의 세로 널. 널마다 밝기가 조금 다르고 결은 세로로 길다 */
                int p = (int)floorf(x / 27.0f);
                k = (0.8f + 0.4f * art_noise(x * 0.09f + (float)p * 13.7f, y * 0.011f + (float)p * 5.3f)) * (0.78f + 0.44f * art_hash2(p, 7));
                if (x - (float)p * 27.0f < 2.4f) k *= 0.12f;                       /* 널 사이의 틈 */
                if (y > 292.0f) k *= y < 298.0f ? 1.35f : (y > 338.0f ? 0.5f : 0.7f); /* 허리 몰딩, 아래 벽, 굽도리 */
                k *= 0.6f + 0.4f * art_smooth(0.0f, 70.0f, y);                      /* 천장 밑의 그늘 */
                art_put(c, r, ZL(5), art_mix(214, 255, f), art_mix(128, 150, f), art_mix(84, 62, f), L * k);
            } else {
                /* 바닥: 한 점(330, 150)에서 퍼지는 마루널. 널의 번호 b, 널을 따라 끊기는 이음매 j.
                 * 결의 얼룩은 옅게 둔다(짙으면 불 앞의 밝은 바닥이 널이 아니라 잡음으로 보인다) */
                float dy = y - 150.0f, bu = (x - 330.0f) / dy * 9.0f, v = 2600.0f / dy;
                int b = (int)floorf(bu), j = (int)floorf(v + 5.0f * art_hash2(b, 3));
                k = (0.85f + 0.3f * art_noise(bu * 6.0f, v * 0.9f + (float)b)) * (0.80f + 0.4f * art_hash2(b * 31 + j, 5));
                if ((bu - (float)b) * dy / 9.0f < 2.4f || fract(v + 5.0f * art_hash2(b, 3)) < 0.07f) k *= 0.4f;
                k *= 1.0f - 0.5f * art_smooth(455.0f, 520.0f, y);                  /* 맨 아래 글자 줄 뒤는 어둡게 */
                art_put(c, r, ZL(5), art_mix(200, 255, f), art_mix(112, 140, f), art_mix(66, 58, f), L * k);
            }
        }
}

/* ---- 깔개: 테두리의 술, 톱니 무늬의 겨자색 띠, 청록 바탕의 마름모 무늬, 가운데의 산호색.
 * 가운데는 시프봇이 가리므로 바깥 띠를 밝게 해서 둥근 테두리가 또렷이 남게 한다 ---- */
static void paint_rug(float fire)
{
    EACH(RUG_X - RUG_RX, RUG_Y - RUG_RY, RUG_X + RUG_RX, RUG_Y + RUG_RY) {
        float x = ART_X(c), y = ART_Y(r), dx = (x - RUG_X) / RUG_RX, dy = (y - RUG_Y) / RUG_RY, q = sqrtf(dx * dx + dy * dy);
        if (q >= 1.0f || (q > 0.94f && (c & 1))) continue;
        float a = atan2f(dy, dx), L = warm(x, y, fire) * (1.0f - 0.40f * art_smooth(474.0f, 500.0f, y)) * 1.25f;
        float zig = fabsf(fract(a * 18.0f / 6.2832f) - 0.5f) * 2.0f;                /* 둘레를 따라 18번 되풀이되는 톱니 */
        if (q > 0.94f)      art_put(c, r, ZL(6), 236, 220, 190, L * 1.1f);
        else if (q > 0.78f) art_put(c, r, ZL(6), 240, 184, 66, L * (zig > (q - 0.78f) / 0.16f ? 1.45f : 0.75f));
        else if (q > 0.72f) art_put(c, r, ZL(6), 240, 226, 196, L * 1.35f);
        else if (q > 0.34f) art_put(c, r, ZL(6), 52, 150, 150, L * (fabsf(zig - 0.5f) < 0.38f - fabsf(q - 0.53f) * 1.8f ? 1.5f : 0.75f));
        else if (q > 0.27f) art_put(c, r, ZL(6), 240, 184, 66, L * 1.1f);
        else                art_put(c, r, ZL(6), 226, 100, 84, L * (0.8f + 0.4f * zig));
    }
}

/* ---- 창: 밤하늘, 달, 눈 덮인 언덕과 전나무, 내리는 눈, 창틀, 커튼 ---- */
static void paint_window(float t, float fire)
{
    const float w = WX1 - WX0, h = WY1 - WY0, mx = WX0 + 0.25f * w, my = WY0 + 0.22f * h;
    EACH(WX0, WY0, WX1 - 0.1f, WY1 - 0.1f) {
        float x = ART_X(c), y = ART_Y(r), sy = (y - WY0) / h;
        float far = WY0 + 0.62f * h + 8.0f * sinf(x * 0.030f + 4.0f), near = WY0 + 0.80f * h + 6.0f * sinf(x * 0.041f + 1.0f);
        float moon = hypotf(x - mx, y - my);
        if (y > near)          art_put(c, r, ZL(1), 214, 228, 255, 0.74f - 0.9f * (y - near) / h);
        else if (y > far)      art_put(c, r, ZL(1), 120, 156, 244, 0.50f - 0.5f * (y - far) / h);
        else if (moon < 13.0f) art_put(c, r, ZL(1), 255, 246, 214, 0.82f + 0.18f * art_noise(x * 0.2f, y * 0.2f));
        else art_put(c, r, ZL(0), art_mix(44, 96, sy * 1.6f), art_mix(70, 140, sy * 1.6f), art_mix(214, 250, sy * 1.6f),
                     0.24f + 0.26f * sy + 0.10f * art_cloud(x * 0.018f, y * 0.035f, 2) + 0.35f * art_smooth(36.0f, 13.0f, moon));
    }
    /* 전나무: 언덕 위의 짙은 그림자. 층마다 왼쪽 윗부분에 눈이 얹혀 있다 */
    for (int i = 0; i < 4; i++) {
        float px = WX0 + w * (0.42f + 0.17f * (float)i + 0.05f * art_hash2(i, 11)), ph = 34.0f + 30.0f * art_hash2(i, 12);
        float base = WY0 + 0.84f * h + 6.0f * sinf(px * 0.041f + 1.0f);
        EACH(px - 16.0f, base - ph, px + 16.0f, base) {
            float x = ART_X(c), y = ART_Y(r), s = (y - (base - ph)) / ph, tier = fract(s * 3.0f);
            if (x < WX0 || x >= WX1 || s < 0.0f || fabsf(x - px) > 2.0f + 13.0f * s * (0.45f + 0.55f * tier)) continue;
            if (tier < 0.34f && x < px + 1.0f) art_put(c, r, ZL(2), 200, 218, 255, 0.55f);
            else art_put(c, r, ZL(2), 70, 170, 160, 0.22f);
        }
    }
    /* 눈송이: 가까운 것일수록 밝고 빨리 떨어지며 좌우로 조금 흔들린다 */
    for (int i = 0; i < 110; i++) {
        float d = art_hash2(i, 21), x = WX0 + fract(art_hash2(i, 22) + 0.03f * d * sinf(t * 0.9f + (float)i)) * w;
        float y = WY0 + fract(art_hash2(i, 23) + t * (12.0f + 30.0f * d) / h) * h;
        art_put_at(x, y, ZL(3), 230, 240, 255, 0.50f + 0.5f * d);
    }
    art_put_at(WX0 + 0.72f * w, WY0 + 0.66f * h, ZL(2), 255, 196, 100, 0.95f);      /* 먼 언덕의 불 켜진 집 */
    /* 커튼: 자줏빛 천. 위에는 물결 진 덮개가 걸려 있고, 양옆의 천은 높이 200에서 끈으로 묶여 잘록하다가 아래로 다시
     * 퍼진다. e는 바깥 끝에서 안쪽으로 잰 거리, wd는 그 높이에서 천의 너비다. 주름은 너비를 따라 세 번 진다 */
    EACH(WX0 - 40.0f, WY0 - 20.0f, WX1 + 40.0f, WY1 + 18.0f) {
        float x = ART_X(c), y = ART_Y(r), e = x < WX0 + 0.5f * w ? x - (WX0 - 38.0f) : WX1 + 38.0f - x, L = warm(x, y, fire) * 1.45f;
        float wd = y < 200.0f ? art_mix(38.0f, 15.0f, art_smooth(WY0 + 10.0f, 200.0f, y)) : art_mix(15.0f, 30.0f, art_smooth(200.0f, 262.0f, y));
        if (y < WY0 - 7.0f + 6.0f * fabsf(sinf((x - WX0 + 40.0f) * 0.0677f))) {
            art_put(c, r, ZL(8), 226, 84, 110, L * (y < WY0 - 16.0f ? 1.3f : 0.85f + 0.25f * sinf((x - WX0) * 0.27f)));
        } else if (e > 0.0f && e < wd) {
            if (fabsf(y - 200.0f) < 4.0f) art_put(c, r, ZL(8), 240, 190, 70, L * 1.3f);
            else art_put(c, r, ZL(8), 214, 72, 100, L * (0.72f + 0.42f * sinf(e / wd * 9.4f + 0.6f)));
        }
    }
}

/* ---- 벽난로: 벽돌 기둥과 선반, 아궁이, 불꽃, 불똥, 선반 위의 초와 우승컵 ---- */
static void paint_fireplace(float t, float fire)
{
    EACH(398.0f, 0.0f, 558.0f, 362.0f) {
        float x = ART_X(c), y = ART_Y(r), dx = fabsf(x - FIRE_X), L = warm(x, y, fire);
        if (y >= 346.0f) {                                                          /* 바닥의 돌판 */
            art_put(c, r, ZL(8), 226, 160, 120, L * (0.7f + 0.4f * art_hash2((int)(x / 40.0f), 31)) * (y < 350.0f ? 1.4f : 1.0f));
        } else if (y >= 198.0f && y < 210.0f) {                                     /* 나무 선반. 윗줄이 밝다 */
            art_put(c, r, ZL(9), 236, 160, 90, L * (y < 202.0f ? 2.0f : 1.0f));
        } else if (dx < (y < 198.0f ? 60.0f : 74.0f) && !in_hole(x, y)) {
            /* 벽돌: 세 줄(12)이 한 켜, 길이 26, 켜마다 반씩 어긋난다. 켜의 첫 줄과 벽돌의 첫 칸이 줄눈이다 */
            int row = (int)floorf(y / 12.0f), bi = (int)floorf((x + (row & 1 ? 13.0f : 0.0f)) / 26.0f);
            float tone = 0.75f + 0.6f * art_hash2(bi, row);
            if (fract(y / 12.0f) < 0.33f || fract((x + (row & 1 ? 13.0f : 0.0f)) / 26.0f) < 0.09f) tone = 0.4f;
            tone *= 0.55f + 0.45f * art_smooth(0.0f, 70.0f, y);
            if (dx < 44.0f && y > 252.0f) tone *= 1.5f;                             /* 아궁이 둘레는 불을 바로 받는다 */
            art_put(c, r, ZL(8), 230, 100, 64, L * tone * 1.1f);
        }
    }
    /* 불꽃: 혀 넷이 나란히 선다(가운데 둘이 크다). 혀마다 키(top)가 따로 오르내리고, 위로 갈수록 가늘어지며 좌우로
     * 휜다. 밑에서는 서로 붙어 한 덩이고 위에서는 갈라진다. v가 클수록 뜨겁다(가운데와 밑이 희고 끝이 붉다) */
    float top[4];
    for (int i = 0; i < 4; i++) top[i] = (i == 1 || i == 2 ? 0.62f : 0.42f) + 0.38f * art_noise(t * 2.3f + 17.0f * (float)i, 3.0f * (float)i);
    EACH(FIRE_X - 37.0f, 262.0f, FIRE_X + 37.0f, 346.0f) {
        float x = ART_X(c), y = ART_Y(r), hh = (340.0f - y) / 76.0f, v = 0.5f - 6.0f * hh;       /* hh: 장작 위 0 ~ 아궁이 꼭대기 1 */
        if (!in_hole(x, y)) continue;
        for (int i = 0; i < 4; i++) {
            float s = hh / top[i], cx = FIRE_X + ((float)i - 1.5f) * 15.0f + 4.0f * sinf(t * 1.7f + 2.1f * (float)i)
                                      + (art_noise(t * 1.9f + 5.0f * (float)i, y * 0.04f + t * 1.5f) - 0.5f) * 24.0f * hh;
            float d = (x - cx) / (12.5f - 8.0f * s);
            if (s < 1.0f) v = fmaxf(v, 1.15f * (1.0f - s) - d * d);
        }
        v += (art_noise(x * 0.12f, y * 0.06f + t * 3.2f) - 0.5f) * (0.25f + 0.7f * hh);          /* 위로 흘러가는 얼룩이 가장자리를 뜯는다 */
        if (y > 334.0f && fabsf(x - FIRE_X) < 30.0f) {                              /* 장작: 밑이 벌겋게 달아 있다 */
            float ember = art_hash2(c, r) * (0.6f + 0.4f * sinf(t * 2.0f + (float)c));
            art_put(c, r, ZL(10), art_mix(110, 255, ember), art_mix(52, 120, ember), 26, y > 338.0f ? 0.2f + 0.6f * ember : 0.16f);
        } else if (v > 0.02f) {
            art_put(c, r, ZL(9), art_mix(206, 255, art_smooth(0.0f, 0.3f, v)), art_mix(56, 246, art_smooth(0.0f, 0.8f, v)),
                    art_mix(18, 190, art_smooth(0.55f, 1.1f, v)), 0.42f + 0.58f * art_smooth(0.0f, 0.5f, v));
        } else {                 /* 안쪽 벽: 그을린 벽돌이 불빛에 벌겋다. 불꽃 바로 둘레가 더 밝아서 불꽃의 윤곽이 또렷하다 */
            float glow = 0.15f + 0.20f * fire * (1.0f - hh) + 0.16f * art_smooth(-0.7f, 0.0f, v);
            art_put(c, r, ZL(9), 236, 96, 44, glow * (fract(y / 12.0f) < 0.33f ? 0.6f : 1.0f));
        }
    }
    for (int i = 0; i < 7; i++) {                                                   /* 불똥: 올라가며 꺼진다 */
        float life = fract(t * (0.35f + 0.3f * art_hash2(i, 41)) + art_hash2(i, 42));
        float x = FIRE_X + (art_hash2(i, 43) - 0.5f) * 44.0f + sinf(life * 9.0f + (float)i) * 5.0f, y = 322.0f - life * 56.0f;
        if (in_hole(x, y)) art_put_at(x, y, ZL(10), 255, 206, 100, 1.0f - 0.7f * life);
    }
    halo(FIRE_X, 352.0f, 70.0f, (float[3]){ 255, 150, 60 }, 0.22f * fire);          /* 아궁이 앞 바닥에 비친 불빛 */
    for (int i = 0; i < 2; i++) {                                                   /* 선반 위 초의 불꽃: 일렁이며 둘레의 벽돌을 밝힌다 */
        float x = i ? 540.0f : 416.0f, b = 0.75f + 0.25f * art_noise(t * 3.0f, 50.0f + (float)i);
        art_put_at(x, 178.0f, ZL(10), 255, 220, 130, b);
        art_put_at(x, 174.0f, ZL(10), 255, 190, 90, 0.8f * b);
        halo(x, 176.0f, 34.0f, (float[3]){ 255, 190, 100 }, 0.26f * b);
    }
}

/* ---- 나무: 다섯 층으로 벌어진 잎, 나선으로 감은 꼬마전구, 꼭대기의 별, 화분 ---- */
/* 높이 h(0 꼭대기 ~ 1 밑)에서 나무의 반 너비. 층마다 아래로 벌어졌다가 다음 층에서 다시 좁아진다 */
static inline float tree_half(float h) { return (12.0f + 52.0f * h) * (0.72f + 0.38f * fract(h * 5.0f)); }

static void paint_tree(float t, float fire)
{
    const float top = 102.0f, hgt = 286.0f, sy = top - 8.0f;
    EACH(TREE_X - 80.0f, top, TREE_X + 80.0f, top + hgt) {
        float x = ART_X(c), y = ART_Y(r), h = (y - top) / hgt, p = fract(h * 5.0f), dx = x - TREE_X, n = art_noise(x * 0.3f, y * 0.24f);
        if (h < 0.0f || h > 1.0f || fabsf(dx) > tree_half(h) + (art_noise(x * 0.11f, y * 0.09f) - 0.5f) * 8.0f) continue;
        /* 층의 아래쪽 끝(p가 1에 가까운 곳)과 불 쪽(오른쪽)이 밝다. 잎은 잘게 얼룩진다(n) */
        float lum = (0.22f + 0.30f * p * p + 0.4f * warm(x, y, fire) * art_smooth(-90.0f, 60.0f, dx)) * (0.65f + 0.7f * n);
        art_put(c, r, ZL(12), art_mix(40, 120, p * p), art_mix(160, 200, p), 90, lum);
    }
    /* 꼬마전구: 꼭대기에서 밑까지 나선으로 여섯 바퀴. 저마다 다른 빠르기로 깜박이고 몇 초마다 색이 바뀐다 */
    for (int i = 0; i < 84; i++) {
        float s = ((float)i + 0.5f) / 84.0f, h = 0.05f + 0.93f * sqrtf(s), a = h * 6.0f * 6.2832f + 0.8f;
        float x = TREE_X + sinf(a) * tree_half(h) * 0.86f, y = top + h * hgt + cosf(a) * 4.0f, k[3];
        float b = 0.62f + 0.38f * sinf(t * (1.5f + 4.0f * art_hash2(i, 61)) + 6.2832f * art_hash2(i, 62));
        pal_at(t / (5.0f + 4.0f * art_hash2(i, 63)) + 6.0f * art_hash2(i, 64), k);
        if (cosf(a) < 0.0f) b *= 0.7f;                                              /* 나무 뒤쪽으로 돌아간 전구는 어둡다 */
        art_put_at(x, y, ZL(13), k[0], k[1], k[2], 0.50f + 0.5f * b);
        art_put_at(x + 2.4f, y, ZL(13), k[0], k[1], k[2], 0.50f + 0.5f * b);
        halo(x + 1.2f, y, 18.0f, k, 0.50f * b);
    }
    /* 별: 다섯 갈래. 가장 가까운 갈래에서 잰 각도 f(0~36도)에서, 끝(반지름 19)과 골(반지름 8)을 잇는 곧은 변까지의 거리 */
    float sb = 0.85f + 0.15f * sinf(t * 1.3f);
    halo(TREE_X, sy, 40.0f, (float[3]){ 255, 210, 90 }, 0.28f * sb);
    EACH(TREE_X - 19.0f, sy - 19.0f, TREE_X + 19.0f, sy + 19.0f) {
        float dx = ART_X(c) - TREE_X, dy = ART_Y(r) - sy, f = fabsf(fract((atan2f(dy, dx) + 1.5708f) / 1.2566f + 0.5f) - 0.5f) * 1.2566f;
        if (hypotf(dx, dy) < 19.0f * 8.0f * 0.5878f / (19.0f * sinf(f) + 8.0f * sinf(0.6283f - f))) art_put(c, r, ZL(14), 255, 226, 110, sb);
    }
}

/* ---- 꾸밈: 깃발 줄, 전구 줄, 종이 등, 풍선, 간식 탁자 ---- */
static void paint_decor(float t, float fire)
{
    /* 깃발 줄: 못(120에서 290마다) 사이로 처진 줄에 세모 깃발이 29마다 달려 있다 */
    for (int c = col_of(120.0f); c < ART_COLS; c++) {
        float x = ART_X(c), f = fract((x - 120.0f) / 290.0f), cy = 36.0f + 64.0f * f * (1.0f - f), L = warm(x, cy + 14.0f, fire) * 1.3f;
        int n = (int)floorf((x - 120.0f) / 29.0f);
        float fx = fabsf(x - 120.0f - (float)n * 29.0f - 14.5f);
        art_put(c, row_of(cy), ZL(9), 200, 170, 140, 0.14f);
        for (int k = 1; k <= 7; k++)
            if (fx < 12.5f * (1.0f - (float)k / 7.5f)) art_put(c, row_of(cy) + k, ZL(9), FLAG[n & 3][0], FLAG[n & 3][1], FLAG[n & 3][2], L);
    }
    /* 전구 줄: 150마다 처진 줄에 전구가 15마다. 밝기의 물결이 줄을 따라 흘러가고 색은 9초마다 한 칸씩 옮겨 간다 */
    for (int i = 0; i < 64; i++) {
        float x = 7.0f + 15.0f * (float)i, f = fract(x / 150.0f), y = 12.0f + 44.0f * f * (1.0f - f), k[3];
        float b = 0.5f + 0.5f * sinf(t * (1.6f + 0.7f * (float)(i % 3)) - (float)i * 0.9f);
        pal_at((float)i + t / 9.0f, k);
        art_put_at(x, y, ZL(10), k[0], k[1], k[2], 0.40f + 0.6f * b);
        art_put_at(x + 2.4f, y, ZL(10), k[0], k[1], k[2], 0.40f + 0.6f * b);
        halo(x + 1.2f, y, 13.0f, k, 0.40f * b);
    }
    /* 종이 등: 줄에 매달린 둥근 등. 가운데가 밝고 가장자리는 붉다. 공의 겉을 따라 휘는 세로 살이 다섯 줄 비치고(m은
     * 그 높이에서 좌우 끝을 -1과 1로 본 자리), 위아래에 어두운 테가 있으며 밑에 술이 달려 있다 */
    halo(LAMP_X, LAMP_Y, 90.0f, (float[3]){ 255, 190, 110 }, 0.12f);
    EACH(LAMP_X - 26.0f, LAMP_Y - 30.0f, LAMP_X + 26.0f, LAMP_Y + 40.0f) {
        float dx = (ART_X(c) - LAMP_X) / 25.0f, dy = (ART_Y(r) - LAMP_Y) / 22.0f, q = dx * dx + dy * dy;
        float m = dx / sqrtf(fabsf(1.0f - dy * dy) + 0.001f);
        if (q < 1.0f && fabsf(dy) > 0.78f) art_put(c, r, ZL(15), 170, 80, 40, 0.30f);
        else if (q < 1.0f) art_put(c, r, ZL(15), 255, art_mix(206, 84, q), art_mix(116, 40, q),
                                   (0.95f - 0.45f * q * q) * (fabsf(fract(m * 2.5f + 0.5f) - 0.5f) < 0.13f ? 0.5f : 1.0f));
        else if (fabsf(dx) < 0.3f && dy > -1.3f && dy < 1.25f) art_put(c, r, ZL(15), 170, 80, 40, 0.30f);
        else if (fabsf(dx) < 0.1f && dy > 0.0f) art_put(c, r, ZL(15), 240, 90, 70, 0.45f);
    }
    /* 풍선 셋: 왼쪽 위에 반짝이는 점이 있고 실은 한데 모여 내려간다 */
    for (int i = 0; i < 3; i++) {
        float bx = 368.0f + 13.0f * (float)((i * 2) % 3), by = 266.0f - 18.0f * (float)i;
        for (int k = 0; k <= 12; k++)
            art_put_at(art_mix(bx, 382.0f, (float)k / 12.0f), art_mix(by + 17.0f, 322.0f, (float)k / 12.0f), ZL(10), 200, 190, 170, 0.12f);
        EACH(bx - 15.0f, by - 18.0f, bx + 15.0f, by + 18.0f) {
            float dx = (ART_X(c) - bx) / 14.0f, dy = (ART_Y(r) - by) / 17.0f, q = dx * dx + dy * dy;
            float shine = art_clamp01(1.0f - 5.0f * ((dx + 0.35f) * (dx + 0.35f) + (dy + 0.4f) * (dy + 0.4f)));
            if (q < 1.0f) art_put(c, r, ZL(11 + i), FLAG[i][0], FLAG[i][1], FLAG[i][2], warm(bx, by, fire) * (1.7f - 0.9f * q) + 0.5f * shine);
        }
    }
    /* 케이크의 촛불 */
    float cb = 0.75f + 0.25f * art_noise(t * 2.6f, 70.0f);
    art_put_at(166.0f, 278.0f, ZL(12), 255, 220, 130, cb);
    halo(166.0f, 278.0f, 32.0f, (float[3]){ 255, 190, 100 }, 0.26f * cb);
}

void art_bg_room(double t, art_stage_t *st)
{
    float ft = (float)t;
    /* 지금 불의 세기. 천천히 일렁이는 값에 빠른 떨림을 조금 얹는다 */
    float fire = 0.84f + 0.32f * art_noise(ft * 2.6f, 5.0f) + 0.04f * sinf(ft * 17.0f);
    paint_room(fire);
    paint_rug(fire);
    for (int i = 0; i < (int)(sizeof STILL / sizeof STILL[0]); i++) {              /* 표에 적어 둔 네모들. 깊이가 있어서 순서는 상관없다 */
        const float *b = STILL[i];
        EACH(b[1], b[2], b[3] - 0.1f, b[4] - 0.1f) art_put(c, r, ZL(b[0]), b[5], b[6], b[7], b[8]);
    }
    paint_window(ft, fire);
    paint_fireplace(ft, fire);
    paint_tree(ft, fire);
    paint_decor(ft, fire);
    /* 시프봇은 깔개 위에 서고, 초파리는 종이 등의 술 밑과 풍선 위 사이, 창과 굴뚝 사이의 빈 벽 앞을 작게 돈다 */
    *st = (art_stage_t){ RUG_X, RUG_Y + 10.0f, 353.0f, 178.0f, 35.0f, 34.0f };
}
