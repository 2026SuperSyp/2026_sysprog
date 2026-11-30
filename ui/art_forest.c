/* 배경 장면: 안개 낀 숲에 비쳐 드는 햇살 (입장 화면). 격자(art_grid.h)만 채운다.
 *
 * 보이는 것: 어둡고 조용한 숲의 안쪽. 줄기들 뒤에 낮은 해가 떠 있고, 해에서 퍼지는 빛이 안개 속에서 빛줄기로 보인다.
 * 해와 보는 사람 사이의 줄기, 가지, 잎이 빛을 막아서 안개에 어두운 쐐기가 생긴다. 안개는 해 둘레에서 환하고 멀어질수록
 * 어둠에 묻힌다. 위에는 늘어진 잎 덩어리, 아래에는 풀잎, 가까운 줄기 몇 그루는 새카만 그림자다.
 *
 * 그리는 차례
 *   1. 빛을 가리는 것(잎, 줄기, 가지, 덤불, 풀잎)을 칸마다 "얼마나 가리는가(0~255)"로 적는다(occ)
 *   2. 해에서 바깥으로 여러 방향으로 걸어 나가며 빛이 얼마나 남는지 적는다(light). 가리는 것 속을 걷는 동안 빛을
 *      잃고, 빠져나오면 천천히 되살아난다. 그래서 가리는 것 뒤로 해에서 뻗는 방향의 어두운 쐐기가 생긴다
 *   3. 칸마다 안개의 밝기(해에서 멀수록 어둡다) x 남은 빛 x 안개 얼룩을 구하고, 가리는 것이 있으면 그만큼 어둡게 한다
 *   4. 빛 속을 떠다니는 먼지와 떨어지는 나뭇잎을 더한다
 * 움직임: 보는 자리가 옆으로 아주 천천히 흔들린다고 보고, 가까운 것일수록 많이 옆으로 민다. 그러면 가리는 것들이
 * 서로 어긋나며 빛줄기가 미끄러진다. 모두 t의 식이라 상태가 없다. */
#include <math.h>
#include "ui/art_grid.h"

#define SUN_X    344.0f              /* 해의 자리. 왼쪽 아래의 시프봇과 겹치지 않고 오른쪽 글자 자리보다 왼쪽이다 */
#define SUN_Y    196.0f
#define BOT_X    188.0f              /* 시프봇의 발밑 */
#define BOT_Y    448.0f
#define NA       288                 /* 빛을 따라가는 방향의 수. 화면 끝에서 이웃한 방향이 글자 네 줄쯤 떨어진다 */
#define NR       100                 /* 한 방향으로 걷는 걸음 수. NR * DR이 해에서 가장 먼 화면 구석(703)을 넘는다 */
#define DR       7.2f                /* 한 걸음의 길이 */
#define GROUND_Y 404.0f              /* 땅이 시작되는 높이 */
#define CW       (ART_W / ART_COLS)  /* 글자 칸의 크기 */
#define CH       (ART_H / ART_ROWS)
#define PI       3.14159265f

/* 가운데에서 1이고 거리 d가 half일 때 반이 되는 부드러운 언덕. 거리의 제곱끼리 넣으면 가장자리가 더 가파르다 */
static inline float bump(float d, float half) { return 1.0f / (1.0f + (d / half) * (d / half)); }

/* row번 줄의 xa~xb를 k만큼 가린다고 적는다. 끝의 칸은 걸친 만큼만 적어서 천천히 움직여도 튀지 않는다 */
static void span(uint8_t occ[ART_ROWS][ART_COLS], int row, float xa, float xb, float k)
{
    if (row < 0 || row >= ART_ROWS || xb <= 0.0f || xa >= ART_W) return;
    int ca = (int)floorf(xa / CW), cb = (int)floorf(xb / CW);
    if (ca < 0) ca = 0;
    if (cb >= ART_COLS) cb = ART_COLS - 1;
    for (int c = ca; c <= cb; c++) {
        float left = (float)c * CW, cover = (fminf(xb, left + CW) - fmaxf(xa, left)) / CW;
        uint8_t v = (uint8_t)(art_clamp01(cover) * k * 255.0f);
        if (v > occ[row][c]) occ[row][c] = v;
    }
}

/* 줄기 하나. x는 화면 가운데 높이에서의 자리, w는 굵기, lean은 기운 정도, y_end는 밑동의 높이, k는 가리는 세기.
 * 아래로 갈수록 조금 굵어지고 밑동에서 퍼진다. 살짝 휘어서 자로 그은 선처럼 보이지 않는다 */
static void trunk(uint8_t occ[ART_ROWS][ART_COLS], float x, float w, float lean, float y_end, float k, int seed)
{
    for (int r = 0; r < ART_ROWS && ART_Y(r) < y_end; r++) {
        float y = ART_Y(r), flare = art_smooth(y_end - 34.0f, y_end, y);
        float cx = x + lean * (y - 268.0f) + w * 0.16f * sinf(y * 0.013f + (float)seed * 1.7f);
        float hw = 0.5f * w * (0.84f + 0.32f * y / ART_H) * (1.0f + 0.7f * flare * flare);
        span(occ, r, cx - hw, cx + hw, k);
    }
}

/* 가지 하나. (x, y)에서 (x + dx, y + dy)까지(dy는 음수: 위로 뻗는다). 끝으로 갈수록 가늘어지고 활처럼 휜다 */
static void branch(uint8_t occ[ART_ROWS][ART_COLS], float x, float y, float dx, float dy, float th, float k)
{
    float slant = sqrtf(dx * dx + dy * dy) / -dy;        /* 비스듬한 가지는 한 줄에서 더 넓게 걸린다 */
    for (int r = (int)((y + dy) / CH); r <= (int)(y / CH); r++) {
        float s = (ART_Y(r) - y) / dy;
        if (s < 0.0f || s > 1.0f) continue;
        float cx = x + dx * s + 0.45f * dx * s * (1.0f - s), hw = 0.5f * th * (1.0f - 0.8f * s) * slant + 0.6f;
        span(occ, r, cx - hw, cx + hw, k);
    }
}

/* 칸 사이를 매끄럽게 이어 읽은 가림(0~1). 화면 밖은 가리지 않는다 */
static float occ_at(uint8_t occ[ART_ROWS][ART_COLS], float x, float y)
{
    float fx = x / CW - 0.5f, fy = y / CH - 0.5f;
    int c = (int)floorf(fx), r = (int)floorf(fy);
    if (c < 0 || r < 0 || c >= ART_COLS - 1 || r >= ART_ROWS - 1) return 0.0f;
    float tx = fx - (float)c, ty = fy - (float)r;
    return art_mix(art_mix(occ[r][c], occ[r][c + 1], tx), art_mix(occ[r + 1][c], occ[r + 1][c + 1], tx), ty) / 255.0f;
}

/* 떠다니는 작은 점 하나: (x, y)에서 오른쪽으로 wd만큼. 걸친 칸들에 걸친 만큼 나눠 찍어서 천천히 움직여도 칸에서 칸으로
 * 튀지 않는다. k가 양수면 빛나는 먼지(안개가 어중간하게 밝은 곳에서만 보인다), 음수면 빛을 가리는 검은 조각이다 */
static void speck(float x, float y, float wd, float k)
{
    float fy = y / CH - 0.5f;
    int r0 = (int)floorf(fy), c0 = (int)floorf(x / CW), c1 = (int)floorf((x + wd) / CW);
    for (int r = r0; r <= r0 + 1; r++)
        for (int c = c0; c <= c1; c++) {
            if (r < 0 || c < 0 || r >= ART_ROWS || c >= ART_COLS) continue;
            float wy = r == r0 ? 1.0f - (fy - (float)r0) : fy - (float)r0;
            float wt = wy * (fminf(x + wd, (float)(c + 1) * CW) - fmaxf(x, (float)c * CW)) / CW;
            art_cell_t *g = &art_grid[r][c];
            if (k < 0.0f) g->lum *= 1.0f + k * wt;
            else art_glow(c, r, 255.0f, 232.0f, 186.0f, k * wt * art_smooth(0.22f, 0.42f, g->lum) * art_smooth(1.0f, 0.65f, g->lum));
        }
}

void art_bg_forest(double t, art_stage_t *st)
{
    uint8_t occ[ART_ROWS][ART_COLS];
    uint8_t light[NA][NR];
    float tf = (float)t;
    /* 보는 자리의 옆 흔들림(-1.4~1.4). 주기가 다른 둘을 더해서 같은 움직임이 되풀이되는 것이 눈에 띄지 않는다 */
    float par = sinf(tf * 0.043f) + 0.4f * sinf(tf * 0.101f + 1.3f);

    /* ---- 1. 가리는 것 ---- */
    /* 잎: 얼룩 무늬가 문턱을 넘는 곳이 잎이다(잔 무늬를 조금 더해 가장자리가 잎처럼 들쭉날쭉하다). 세 겹이다.
     *   가까운 지붕(다 가린다): 세로로 길쭉한 굵은 얼룩이고 문턱이 아래로 높아져서, 군데군데 길게 늘어지고 사이로 하늘이 뚫린다.
     *     왼쪽 위 구석은 문턱을 낮춰서 잎이 한 덩어리 내려온다
     *   먼 지붕(안개에 묻혀 반만 가린다)
     *   중간 높이에 드문드문 뜬 잎 뭉치: 문턱이 높아서 드물다. 해에서 나온 빛을 군데군데 끊어 쐐기를 만든다
     * 어느 겹이나 해 둘레에서는 문턱을 올려서 해가 뚫린 틈으로 보인다 */
    for (int r = 0; r < ART_ROWS; r++)
        for (int c = 0; c < ART_COLS; c++) {
            float x = ART_X(c), y = ART_Y(r), dx = x - SUN_X, dy = y - SUN_Y, o = 0.0f;
            if (y < 400.0f) {
                float open = 0.28f * bump(dx * dx + dy * dy, 75.0f * 75.0f);
                float xf = x + 7.0f * par, xm = x + 15.0f * par, xn = x + 22.0f * par;
                if (y < 250.0f) {                                        /* 그 아래로는 문턱이 무늬의 가장 큰 값을 넘는다 */
                    float corner = 0.16f * bump((x - 60.0f) * (x - 60.0f) + y * y, 150.0f * 150.0f);
                    float roof = 1.7f * art_cloud(xn * 0.010f + 46.0f, y * 0.004f, 3) + 0.14f * art_noise(xn * 0.05f, y * 0.06f);
                    o = art_smooth(0.0f, 0.04f, roof - (0.66f + y / 380.0f + open - corner));
                }
                if (o < 0.8f) {
                    float low = 0.3f * art_smooth(320.0f, 400.0f, y);    /* 땅 가까이에는 잎 뭉치가 없다 */
                    float leaf = art_cloud(xm * 0.011f + 70.0f, y * 0.013f + 20.0f, 3) + 0.07f * art_noise(xm * 0.1f, y * 0.1f);
                    o = fmaxf(o, 0.8f * art_smooth(0.0f, 0.025f, leaf - (0.63f + open + low)));
                }
                if (o < 0.5f && y < 210.0f) {
                    float roof = art_cloud(xf * 0.010f, y * 0.015f + 3.0f, 3) + 0.07f * art_noise(xf * 0.11f, y * 0.11f);
                    o = fmaxf(o, 0.5f * art_smooth(0.0f, 0.03f, roof - (0.37f + y / 500.0f + open)));
                }
            }
            occ[r][c] = (uint8_t)(o * 255.0f);
        }

    /* 먼 줄기 18그루: 가늘고 옅다. 화면보다 조금 넓게 고르게 나눈 칸마다 하나씩 둔다 */
    for (int i = 0; i < 18; i++) {
        float x = -40.0f + ((float)i + 0.2f + 0.6f * art_hash2(i, 11)) * (1040.0f / 18.0f) + 5.0f * par;
        trunk(occ, x, 5.0f + 4.0f * art_hash2(i, 12), (art_hash2(i, 13) - 0.5f) * 0.12f, GROUND_Y + 4.0f, 0.42f, i);
    }
    /* 중간 줄기: 해의 양옆 것(232, 446)은 서로 반대로 기울여서 그 사이의 빛이 네모난 문처럼 보이지 않고, 가는 한 그루(332)는
     * 해의 원반을 비껴 지나가서 그 그림자가 위아래로 비스듬히 뻗는다 */
    static const float mid_tr[][3] = {               /* 자리, 굵기, 기운 정도 */
        { -18.0f, 16.0f, 0.05f }, { 96.0f, 14.0f, -0.08f }, { 232.0f, 17.0f, 0.16f }, { 332.0f, 8.0f, 0.09f },
        { 446.0f, 15.0f, -0.15f }, { 590.0f, 18.0f, 0.07f }, { 688.0f, 13.0f, -0.09f }, { 852.0f, 19.0f, 0.04f } };
    for (int i = 0; i < (int)(sizeof mid_tr / sizeof mid_tr[0]); i++)
        trunk(occ, mid_tr[i][0] + 13.0f * par, mid_tr[i][1], mid_tr[i][2], GROUND_Y + 22.0f + 14.0f * art_hash2(i, 23), 0.86f, i + 30);
    /* 가까운 줄기 네 그루와 굵은 가지: 새카맣다. 해와 시프봇을 가리지 않는 자리에 둔다 */
    static const float near_tr[][3] = {              /* 자리, 굵기, 기운 정도 */
        { 6.0f, 46.0f, 0.07f }, { 500.0f, 40.0f, -0.09f }, { 756.0f, 66.0f, 0.02f }, { 934.0f, 44.0f, -0.03f } };
    for (int i = 0; i < 4; i++) trunk(occ, near_tr[i][0] + 30.0f * par, near_tr[i][1], near_tr[i][2], ART_H + 1.0f, 1.0f, i + 60);
    branch(occ, 508.0f + 30.0f * par, 330.0f, -120.0f, -320.0f, 20.0f, 1.0f);    /* 해의 오른쪽 위를 비스듬히 지나간다 */
    branch(occ, 6.0f + 30.0f * par, 260.0f, 110.0f, -190.0f, 12.0f, 1.0f);
    branch(occ, 756.0f + 30.0f * par, 300.0f, -120.0f, -170.0f, 14.0f, 1.0f);

    /* 땅의 선, 그 위의 먼 덤불(6할쯤 가린다), 맨 아래의 가까운 풀더미(다 가린다). 칸의 세로줄마다 높이를 구해 그 아래를
     * 채운다. 풀더미의 윗선은 아무리 낮아도 493이라서 아래쪽 글자 줄(y 502쯤)의 뒤는 늘 어둡다 */
    float ground[ART_COLS];
    for (int c = 0; c < ART_COLS; c++) {
        float x = ART_X(c), xb = x + 9.0f * par, xn = x + 34.0f * par;
        ground[c] = GROUND_Y + 8.0f * art_noise(x * 0.012f, 2.5f);
        float bush = ground[c] - 34.0f * art_smooth(0.45f, 0.85f, art_noise(xb * 0.021f, 7.5f)) - 7.0f * art_noise(xb * 0.16f, 8.5f);
        float heap = 488.0f + 10.0f * (art_noise(xn * 0.014f, 11.5f) - 0.5f);
        for (int r = (int)(bush / CH); r <= (int)((ground[c] + 3.0f) / CH); r++)
            if (r >= 0 && r < ART_ROWS && occ[r][c] < 150) occ[r][c] = 150;
        for (int r = (int)(heap / CH); r < ART_ROWS; r++)
            if (r >= 0) occ[r][c] = 255;
    }
    /* 풀잎: 풀더미에서 솟은 가늘고 휜 잎들. 20마다 하나씩, 키(18~58)와 굵기와 휘는 쪽이 제각각이다. 끝으로 갈수록 가늘고
     * 옆으로 눕는다. 시프봇의 발 둘레에서는 키를 낮춰서 발밑의 땅이 보인다 */
    for (int k = -3; k < 54; k++) {
        float bx = ((float)k + art_hash2(k, 51)) * 20.0f - 34.0f * par, tall = art_hash2(k, 52), bend = (art_hash2(k, 54) - 0.5f) * 1.3f;
        float h = (18.0f + 40.0f * tall * tall) * (1.0f - 0.65f * art_smooth(70.0f, 110.0f, bx) * art_smooth(310.0f, 270.0f, bx));
        float w = 2.0f + 5.0f * art_hash2(k, 53);
        for (int r = (int)((492.0f - h) / CH); r <= (int)(492.0f / CH); r++) {
            float s = (492.0f - ART_Y(r)) / h;
            if (s < 0.0f || s > 1.0f) continue;
            float cx = bx + bend * h * s * s, hw = w * (1.0f - s) + 0.5f;
            span(occ, r, cx - hw, cx + hw, 1.0f);
        }
    }

    /* ---- 2. 해에서 걸어 나가며 남은 빛을 적는다 ---- */
    for (int a = 0; a < NA; a++) {
        float ang = ((float)a + 0.5f) * (2.0f * PI / NA) - PI, ca = cosf(ang), sa = sinf(ang), left = 1.0f;
        /* 빛줄기: 방향마다 밝고 어두운 줄이 있고 천천히 바뀐다(화면 밖의 잎이 만드는 줄이라고 본다). 굵은 줄 대여섯에
         * 중간 줄을 얹고 가는 줄은 조금만 더한다(가는 줄이 많으면 바퀴살처럼 보인다). 원 위에서 무늬를 읽으므로 한 바퀴
         * 돌아도 이어지고, 원이 무늬 위를 천천히 미끄러진다 */
        float ray = 0.25f * art_noise(50.0f + 1.5f * ca + tf * 0.016f, 50.0f + 1.5f * sa - tf * 0.012f)
                  + 0.50f * art_noise(90.0f + 3.6f * ca - tf * 0.022f, 90.0f + 3.6f * sa + tf * 0.026f)
                  + 0.25f * art_noise(130.0f + 7.0f * ca + tf * 0.030f, 130.0f + 7.0f * sa + tf * 0.024f);
        ray = 0.35f + 0.65f * art_smooth(0.36f, 0.64f, ray);
        for (int i = 0; i < NR; i++) {
            float rad = ((float)i + 0.5f) * DR, o = occ_at(occ, SUN_X + ca * rad, SUN_Y + sa * rad);
            /* 가리는 것 속에서는 걸음마다 빛의 26%까지 잃고, 밖에서는 잃은 것의 4.5%씩 되찾는다. 옅게 가리는 것(먼 줄기)은
             * 거의 막지 않게 가림을 네제곱한다. 굵은 줄기와 잎 덩어리는 많이 막고, 그림자는 200쯤 가면 옅어진다.
             * 빛줄기의 무늬는 해에서 70쯤 떨어진 데서 시작해 240에서 다 드러난다: 해 둘레는 고르게 환하다 */
            left = left * (1.0f - 0.26f * o * o * o * o * art_smooth(30.0f, 90.0f, rad)) + (1.0f - left) * 0.045f;
            light[a][i] = (uint8_t)(left * art_mix(1.0f, ray, art_smooth(70.0f, 240.0f, rad)) * 255.0f);
        }
    }

    /* ---- 3. 칸마다 밝기와 색 ---- */
    for (int r = 0; r < ART_ROWS; r++)
        for (int c = 0; c < ART_COLS; c++) {
            float x = ART_X(c), y = ART_Y(r), dx = x - SUN_X, dy = y - SUN_Y, d = sqrtf(dx * dx + dy * dy);
            float o = (float)occ[r][c] / 255.0f;
            /* 남은 빛: 방향과 거리로 표에서 읽는다(이웃한 넷을 섞는다) */
            float fa = (atan2f(dy, dx) + PI) * (NA / (2.0f * PI)) - 0.5f, fr = fminf(fmaxf(d / DR - 0.5f, 0.0f), (float)NR - 1.01f);
            int a0 = (int)floorf(fa), i0 = (int)fr;
            float ta = fa - (float)a0, tr = fr - (float)i0;
            a0 = (a0 + NA) % NA;
            int a1 = (a0 + 1) % NA;
            float lit = art_mix(art_mix(light[a0][i0], light[a0][i0 + 1], tr), art_mix(light[a1][i0], light[a1][i0 + 1], tr), ta);
            lit /= 255.0f;

            /* 안개: 해 둘레에서 환하고(0.75쯤) 멀어지면 어두워져서 화면 구석은 0.2쯤이다. 그늘은 빛줄기의 7분의 1만 빛난다
             * (남은 빛을 제곱해서 그늘이 더 깊다). 얼룩은 천천히 옆으로 흐른다 */
            float halo = 0.28f + 0.44f * bump(d, 260.0f);
            float fog = art_cloud((x + tf * 3.0f) * 0.0045f, y * 0.008f + tf * 0.008f, 2);
            float lum = halo * (0.20f + 0.80f * lit * (0.4f + 0.6f * lit)) * (0.70f + 0.60f * fog);
            lum += 0.26f * art_smooth(240.0f, 30.0f, y) * (0.50f + fog) * (1.0f - 0.6f * bump(d, 140.0f));   /* 잎 지붕의 틈으로 보이는 하늘빛 */
            if (lum > 0.62f) lum = 0.62f + 0.5f * (lum - 0.62f);         /* 안개는 해의 원반만큼 밝아지지 않는다 */

            /* 땅: 안개보다 어둡고 흙의 결이 가로로 누워 있다. 해 바로 아래로 빛의 길이 나고, 앞으로 올수록 어둡다.
             * 시프봇의 발밑에는 납작한 그늘을 두어 땅을 딛고 선 것처럼 보인다(새카만 칸에서는 결을 구하지 않는다) */
            float g = art_smooth(ground[c] - 3.0f, ground[c] + 3.0f, y), mist = 0.0f;
            if (g > 0.0f && o < 0.98f) {
                float deep = (y - ground[c]) / (ART_H - ground[c]);
                float tex = 0.55f + 0.9f * art_noise((x + par * deep * 30.0f) * (0.05f - 0.03f * deep), y * 0.22f);
                float soil = (0.30f + 0.45f * bump(dx, 140.0f)) * (0.45f + 0.55f * lit) * tex * (1.0f - 0.35f * deep);
                float ex = (x - BOT_X) / 84.0f, ey = (y - BOT_Y - 3.0f) / 9.0f;
                soil *= 1.0f - 0.75f * art_smooth(1.0f, 0.25f, ex * ex + ey * ey);
                soil = art_mix(soil, lum, 0.6f * art_smooth(ground[c] + 45.0f, ground[c], y));     /* 먼 땅은 안개에 묻힌다 */
                lum = art_mix(lum, soil, g);
            }
            /* 땅 안개: 땅의 선을 따라 얇게 깔린 밝은 띠. 해 아래에서 가장 밝고 시프봇 뒤에서도 0.3은 되어 뒤에서 비친다 */
            float my = (y - ground[c] + 9.0f) / 11.0f;
            if (my > -2.5f && my < 2.5f) mist = 0.30f * expf(-my * my) * (0.60f + 0.40f * bump(dx, 170.0f)) * (0.40f + 1.2f * fog);

            /* 해의 원반은 반지름 30까지 꽉 차고 40에서 끝난다. 가리는 것은 그만큼 어둡되 해 가까이에서는 빛이 번져 덜
             * 어둡다. 그 위에 해의 빛무리를 더해서(가지 위로도 번진다) 원반이 둘레의 안개보다 뚜렷이 밝다 */
            float bleed = art_clamp01(0.75f * bump(d, 42.0f) + 0.25f * bump(d, 120.0f));
            lum = art_clamp01(lum + art_smooth(40.0f, 30.0f, d)) * (1.0f - o * (1.0f - bleed));
            lum = art_clamp01(lum + 0.25f * bump(d, 50.0f) + mist * art_smooth(0.9f, 0.62f, o));

            /* 색: 차가운 청록빛 잿빛이고 밝을수록 희어진다. 해와 그 둘레(60까지)만 따뜻한 흰빛이고, 땅은 이끼 빛이 조금 돈다 */
            float w = art_smooth(0.45f, 0.98f, lum), warm = 0.9f * art_smooth(72.0f, 40.0f, d), moss = 0.5f * g * (1.0f - 2.0f * mist);
            float cr = art_mix(art_mix(art_mix(128.0f, 240.0f, w), 255.0f, warm), 150.0f, moss);
            float cg = art_mix(art_mix(art_mix(176.0f, 248.0f, w), 244.0f, warm), 184.0f, moss);
            float cb = art_mix(art_mix(art_mix(182.0f, 238.0f, w), 214.0f, warm), 136.0f, moss);
            art_put(c, r, ART_FAR + o * (ART_BACK - ART_FAR), cr, cg, cb, lum);      /* 많이 가리는 것일수록 가깝다 */
        }

    /* ---- 4. 빛 속의 먼지와 떨어지는 나뭇잎 ---- */
    /* 먼지: 하나하나가 제 주기로 나타났다가 떠오르며 사라지고, 다음 번에는 다른 자리에서 나타난다 */
    for (int i = 0; i < 44; i++) {
        double turn = t / (13.0 + 12.0 * art_hash2(i, 41)) + art_hash2(i, 42);
        int n = (int)floor(turn);
        float ph = (float)(turn - floor(turn)), fade = sinf(PI * ph);
        float x = SUN_X + (art_hash2(i, n * 7 + 43) - 0.5f) * 520.0f + 20.0f * ph + 5.0f * sinf(ph * 9.0f + (float)i);
        float y = 110.0f + art_hash2(i, n * 7 + 44) * 330.0f - 16.0f * ph + 4.0f * sinf(ph * 7.0f + (float)i * 2.1f);
        speck(x, y, 4.8f, 0.7f * fade * fade);
    }
    /* 나뭇잎 다섯: 잎 지붕에서 땅까지 24~36초에 걸쳐 흔들리며 떨어진다. 밝은 안개 앞을 지날 때 검은 조각으로 보인다 */
    for (int i = 0; i < 5; i++) {
        double turn = t / (24.0 + 12.0 * art_hash2(i, 61)) + art_hash2(i, 62);
        int n = (int)floor(turn);
        float ph = (float)(turn - floor(turn)), fade = art_smooth(0.0f, 0.08f, ph) * art_smooth(1.0f, 0.92f, ph);
        float x = 70.0f + art_hash2(i, n * 5 + 63) * 440.0f + 50.0f * ph * (art_hash2(i, 64) - 0.3f) + 14.0f * sinf(ph * 21.0f + (float)i * 1.9f);
        speck(x, 50.0f + 370.0f * ph + 5.0f * sinf(ph * 42.0f + (float)i), 5.6f, -0.9f * fade);
    }

    /* 시프봇은 왼쪽 아래의 땅 위에, 초파리는 해를 가운데 두고 돌아서 해의 앞을 지나간다 */
    *st = (art_stage_t){ BOT_X, BOT_Y, SUN_X, SUN_Y + 2.0f, 92.0f, 0.0f };
}
