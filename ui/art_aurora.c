/* 배경 장면: 언 호수 위의 오로라 (지난 랭킹, 랭킹). 격자(art_grid.h)만 채운다.
 *
 * 보이는 것: 별이 박힌 짙은 남색 밤하늘에 오로라의 띠 둘이 굽이치며 걸려 있다. 띠마다 밝은 아랫단이 있고 거기서 빛줄기가
 * 위로 솟으며 옅어진다(초록에서 청록, 센 곳의 끝은 분홍과 보라). 수평선에는 먼 오로라의 빛이 낮게 떠 있고 그 앞에 먼
 * 기슭과 나무가 검게 서 있다. 그 아래 언 호수가 하늘을 흐리게 비춘다. 얼음 위에는 눈이 덮인 자리와 긴 금이 있다.
 *
 * 그리는 차례: 하늘과 수평선의 빛, 별을 칠한다 -> 띠 둘(높은 띠, 낮은 띠)을 따라가며 빛을 더한다 -> 기슭을 검게
 * 덮는다 -> 호수의 칸마다 수평선 위의 칸을 거꾸로 읽어 비친 빛을 만든다(그래서 비친 모습은 하늘을 저절로 따라간다)
 * -> 눈과 금을 얹는다.
 * 밝은 띠는 화면 높이의 위쪽 45% 안에 두어, 랭킹 표가 놓이는 한가운데가 늘 가장 밝지는 않게 한다.
 * 움직임은 모두 t의 식이고, 하나하나의 다름은 art_hash2로 정한다. */
#include "ui/art_grid.h"

#define HORIZON 80                   /* 수평선의 줄. 이 줄부터 아래가 호수다 */
#define HORIZON_Y (HORIZON * (ART_H / ART_ROWS))
#define CELL_W (ART_W / ART_COLS)
#define CELL_H (ART_H / ART_ROWS)
#define TURN 6.2831853f
#define UNDER 10                     /* 띠의 선 밑으로 빛이 번지는 줄 수 */
#define KINK 14.0f                /* 띠의 굽이가 좁은 정도. 클수록 굽이가 작고 그 사이의 곧은 구간이 길다 */
#define LIGHT_CAP 0.95f             /* 빛줄기가 겹쳐도 넘지 않는 밝기 */
#define Z_SKY ART_FAR
#define Z_SHORE (ART_FAR * 0.5f)
#define Z_LAKE (ART_FAR * 0.3f)

/* 띠 하나: 아랫단의 높이, 크게 오르내리는 폭, 한 걸음의 길이, 납작하게 누르는 정도, 굽이가 꺾이는 각(라디안),
 * 길 전체의 굽이 수, 빛줄기의 키, 세기, 아랫단 선의 세기, 굽이가 흘러가는 빠르기(라디안/초) */
typedef struct { float y, sway, step, flat, bend, turns, tall, power, edge, speed; int seed; } ribbon_t;

/* 가끔 밀려오는 밝은 물결. 15초 마디마다 한 번이고 마디 안에서 시작이 0~5초 늦어져서 간격이 10~20초가 된다.
 * 1.8초에 걸쳐 차오르고 6초째에 다 꺼진다. 물결의 가운데(가로 자리, 오른쪽으로 천천히 간다)를 *where에 적는다 */
static float surge_now(float t, float *where)
{
    float best = 0.0f;
    *where = 0.0f;
    for (int k = -1; k <= 0; k++) {
        int n = (int)floorf(t / 15.0f) + k;
        float tau = t - ((float)n * 15.0f + 5.0f * art_hash2(n, 77));
        if (tau < 0.0f || tau > 6.0f) continue;
        float b = art_smooth(0.0f, 1.8f, tau) * (1.0f - art_smooth(2.5f, 6.0f, tau));
        if (b > best) { best = b; *where = 90.0f + 380.0f * art_hash2(n, 78) + tau * 30.0f; }
    }
    return best;
}

/* 하늘의 칸에 빛을 더하되 이미 밝은 칸에는 덜 더한다(LIGHT_CAP에서 멈춘다). 띠가 겹치는 곳이 한 덩어리로 타지 않고
 * 줄기의 결이 남으며, 밝은 별은 오로라 속에서도 보인다 */
static void soft_glow(int col, int row, float r, float g, float b, float add)
{
    if (col < 0 || row < 0 || col >= ART_COLS || row >= HORIZON) return;
    art_glow(col, row, r, g, b, add * art_clamp01(1.0f - art_grid[row][col].lum / LIGHT_CAP));
}

/* 띠를 따라 촘촘히 걸으며 걸음마다 그 자리의 칸에 아랫단의 선을 긋고, 위로 빛줄기를, 아래로 번진 빛을 더한다.
 * 띠의 모양은 강의 굽이와 같은 식이다: 나아가는 방향의 각이 bend * sin(θ)로 흔들린다. bend가 직각(1.57)을 넘으면
 * 길이 뒤로 물러났다가 돌아오는 굽이가 된다. sin을 그대로 쓰지 않고 sin이 ±1인 언저리에서만 솟는 좁은 봉우리
 * (exp(-cos² * KINK))를 곱해 쓴다. 그러면 각이 거의 내내 0이다가 짧은 동안에만 크게 꺾여서, 길게 뻗은 구간과 작게
 * 말린 굽이(S자)가 번갈아 나온다. 굽이마다 꺾이는 각을 얼룩으로 달리해서(0.55~1.05배) 깊이 말린 곳과 얕게 넘어가는
 * 곳이 섞인다. 이 굽잇길을 세로로 조금 눌러(flat) 낮은 데서 올려다본 것처럼 만든다.
 * 먼저 한 번 걸어서 길의 가운데를 알아낸 다음 그것을 화면 가운데에 맞춘다(화면 밖의 걸음은 건너뛴다) */
static void ribbon(const ribbon_t *rb, float t, float surge, float surge_x)
{
    enum { STEPS = 3000 };
    float xs[STEPS + 1], ys[STEPS + 1], under[UNDER + 1];
    float sd = (float)rb->seed, wx = 0.0f, wy = 0.0f, xsum = 0.0f, ysum = 0.0f;
    for (int k = 0; k <= UNDER; k++) under[k] = 0.50f * expf(-(float)k / 3.6f);
    for (int i = 0; i <= STEPS; i++) {
        float p = TURN * rb->turns * (float)i / STEPS + sd * 1.9f + t * rb->speed, co = cosf(p);
        float dir = rb->bend * (0.55f + 0.50f * art_noise(p * 0.45f + sd * 7.0f, sd)) * sinf(p) * expf(-co * co * KINK);
        xs[i] = wx; ys[i] = wy; xsum += wx; ysum += wy;
        wx += cosf(dir); wy += sinf(dir);
    }
    float xmid = xsum / (STEPS + 1), ymid = ysum / (STEPS + 1);
    for (int i = 1; i <= STEPS; i++) {
        float x = 480.0f + (xs[i] - xmid) * rb->step, len = (float)i * rb->step;
        /* 크게 오르내리는 굽이는 두 띠가 같이 타고(그래서 서로 엇갈리지 않는다) 작은 굽이만 띠마다 다르다 */
        float y = rb->y + (ys[i] - ymid) * rb->step * rb->flat
                + rb->sway * (sinf(x * 0.0046f + t * 0.07f + 1.7f) + 0.50f * sinf(x * 0.015f - t * 0.11f + sd)
                              + 0.22f * sinf(x * 0.034f + t * 0.16f + sd * 2.3f));
        float dx = fabsf(xs[i] - xs[i - 1]) * rb->step, dy = fabsf(ys[i] - ys[i - 1]) * rb->step * rb->flat;
        /* 선이 줄과 줄 사이에 걸치면 두 줄에 나누어 긋는다(part가 아랫줄의 몫). 기운 선이 계단으로 끊기지 않는다 */
        float fy = y / CELL_H - 0.5f, part = fy - floorf(fy);
        int col = (int)floorf(x / CELL_W), row = (int)floorf(fy);
        if (col < 0 || col >= ART_COLS) continue;

        /* 이 걸음의 몫: 가로로 한 칸을 가면 1. 세로로 선 곳은 걸음이 겹치므로 덜 친다 */
        float w = fminf((dx + 0.4f * dy) / CELL_W, 1.0f);
        /* 띠를 따라 흘러가는 밝기의 물결, 그리고 가끔의 큰 물결 */
        float wave = art_smooth(0.22f, 0.78f, art_noise(len * 0.006f - t * 0.10f + sd * 9.0f, sd * 3.0f + t * 0.03f));
        float push = surge * expf(-(x - surge_x) * (x - surge_x) / (230.0f * 230.0f));
        float power = rb->power * (0.32f + 0.68f * wave) * (1.0f + 0.9f * push);
        /* 빛줄기의 키(굵은 얼룩)와 밝기. 밝기는 여러 줄기가 함께 밝아지는 넓은 주름에 줄기마다의 가는 결을 곱한 것이고
         * 둘 다 시간에 따라 가만히 깜박인다 */
        float n1 = art_noise(len * 0.022f + sd * 5.0f, t * 0.08f + sd);
        float tall = rb->tall * (0.22f + 1.35f * n1 * n1) * (0.70f + 0.45f * wave) * (1.0f + 0.35f * push);
        float n2 = art_noise(len * 0.20f + sd * 11.0f, t * 0.45f), fold = art_noise(len * 0.035f + sd * 17.0f, t * 0.2f);
        float streak = (0.12f + 1.15f * n2 * n2) * (0.35f + 1.3f * fold * fold);
        /* 분홍과 보라가 도는 자리: 띠의 몇 군데, 그것도 밝을 때만. 큰 물결이 오면 더 번진다 */
        float pink = art_smooth(0.42f, 0.68f, art_noise(len * 0.004f + sd * 21.0f + t * 0.02f, 4.0f + t * 0.015f)) * wave;
        pink = art_clamp01(pink + 0.8f * push);

        /* 번진 빛과 줄기는 가로로 간 만큼만 친다(flow). 세로로 선 곳에서 걸음마다 쌓이면 밝은 기둥이 서기 때문이다.
         * 길이 뒤로 꺾여 돌아가는 동안(fwd가 0 아래)에는 줄기를 더 줄인다. 겹친 줄기가 덩어리지지 않고 말린 선이 보인다 */
        float a = w * power, fwd = xs[i] - xs[i - 1], flow = fminf(dx / CELL_W, 1.0f) * power;
        float aray = flow * (0.18f + 0.82f * art_smooth(-0.1f, 0.7f, fwd));
        /* 아랫단: 가장 밝은 선. 두 줄의 몫을 조금 넉넉히 쳐서(1.6배, 1에서 자른다) 줄 사이에 걸쳐도 선이 흐려지지 않는다 */
        float er = art_mix(215.0f, 245.0f, pink), eg = art_mix(255.0f, 150.0f, pink), eb = art_mix(235.0f, 255.0f, pink);
        art_glow(col, row, er, eg, eb, a * rb->edge * fminf(1.6f * (1.0f - part), 1.0f));
        art_glow(col, row + 1, er, eg, eb, a * rb->edge * fminf(1.6f * part, 1.0f));
        /* 선의 밑으로 번진 빛: 푸른 남색이고 열 줄 안에서 스러진다 */
        for (int k = 2; k <= UNDER; k++) soft_glow(col, row + k, 50.0f, 110.0f, 235.0f, flow * art_mix(under[k], under[k - 1], part));
        /* 위로 솟는 줄기: 초록 -> 청록 -> 끝은 푸른 보라(센 곳은 분홍) */
        for (int k = 1; row - k >= 0; k++) {
            float f = ((float)k + part) * CELL_H / tall;
            if (f >= 1.0f) break;
            float body = 0.60f * (1.0f - art_smooth(0.0f, 0.5f, f)) + 2.4f * (1.0f - f * f) * streak, r, g, b;
            if (f < 0.35f) {
                float m = f / 0.35f;
                r = art_mix(50.0f, 30.0f, m); g = art_mix(245.0f, 205.0f, m); b = art_mix(170.0f, 215.0f, m);
            } else {
                float m = sqrtf((f - 0.35f) / 0.65f);
                r = art_mix(30.0f, art_mix(100.0f, 255.0f, pink), m);
                g = art_mix(205.0f, art_mix(110.0f, 70.0f, pink), m);
                b = art_mix(215.0f, art_mix(245.0f, 170.0f, pink), m);
                body *= 1.0f + 0.6f * pink * m;
            }
            soft_glow(col, row - k, r, g, b, aray * body);
        }
    }
}

/* 하늘: 어디나 짙은 남색이 옅게 깔리고(글자로는 점이 찍힌다) 큰 얼룩으로 조금 흔들린다. 수평선 바로 위에는 먼 오로라의
 * 빛이 청록으로 낮게 떠 있다. 줄기 없이 번진 빛이고 가로로 세기가 천천히 바뀐다. 기슭의 나무가 이 빛을 등지고 선다 */
static void sky(float t)
{
    float haze[ART_COLS];
    for (int c = 0; c < ART_COLS; c++) {
        float x = ART_X(c);
        haze[c] = 0.70f * (0.35f + 0.65f * art_noise(x * 0.007f + t * 0.03f, 3.0f + t * 0.04f))
                        * (0.70f + 0.60f * art_noise(x * 0.11f, 9.0f + t * 0.1f));
    }
    for (int r = 0; r < HORIZON; r++) {
        float y = ART_Y(r), low = art_smooth(170.0f, HORIZON_Y, y), fall = expf(-(HORIZON_Y - y) / 34.0f);
        for (int c = 0; c < ART_COLS; c++) {
            float v = art_cloud(ART_X(c) * 0.004f + 1.3f, y * 0.006f + 7.7f, 3), far = haze[c] * fall;
            art_put(c, r, Z_SKY, art_mix(52.0f, 50.0f, far), art_mix(86.0f, 225.0f, far), art_mix(250.0f, 185.0f, far),
                    0.09f + 0.07f * v + 0.03f * low + far);
        }
    }
}

/* 별: 작은 별은 칸 하나, 열여섯에 하나는 십자로 번진 큰 별. 모두 천천히 숨 쉬고 일곱에 하나는 더 깊이 깜박인다 */
static void stars(float t)
{
    for (int i = 0; i < 320; i++) {
        int c = (int)(art_hash2(i, 11) * ART_COLS), r = (int)(art_hash2(i, 12) * (float)(HORIZON - 5));
        float depth = i % 7 == 0 ? 0.45f : 0.18f;
        float tw = 1.0f - depth * (0.5f + 0.5f * sinf(t * (0.4f + 1.1f * art_hash2(i, 14)) + TURN * art_hash2(i, 15)));
        float h = art_hash2(i, 13), lum = (0.34f + 0.62f * h * h) * tw;
        float cr = 200.0f + 55.0f * art_hash2(i, 16), cb = 255.0f - 40.0f * art_hash2(i, 17);
        art_put(c, r, Z_SKY, cr, 225.0f, cb, lum);
        if (i % 16 != 0) continue;
        art_put(c, r, Z_SKY, 235.0f, 240.0f, 255.0f, 0.95f * tw);
        art_glow(c - 1, r, 200.0f, 220.0f, 255.0f, 0.30f * tw);
        art_glow(c + 1, r, 200.0f, 220.0f, 255.0f, 0.30f * tw);
        art_glow(c, r - 1, 200.0f, 220.0f, 255.0f, 0.24f * tw);
        art_glow(c, r + 1, 200.0f, 220.0f, 255.0f, 0.24f * tw);
    }
}

/* 먼 기슭: 낮은 언덕과 그 위의 가문비나무. 둘 다 글자가 찍히지 않는 검정이라 수평선의 빛을 등진 윤곽만 드러난다.
 * 나무는 일곱 칸마다 한 자리씩 끝이 뾰족한 세모로 서고(밑동의 너비 다섯에서 아홉 칸, 키 여섯에서 열한 줄), 얼룩이 짙은
 * 데에 모여 숲과 빈 데가 생긴다. 이웃 자리의 나무가 넘어올 수 있어서 칸마다 양옆 자리까지 보고 가장 높은 것을 쓴다 */
static void shore(void)
{
    for (int c = 0; c < ART_COLS; c++) {
        float hill = 3.0f + 6.0f * art_cloud(ART_X(c) * 0.006f + 3.0f, 0.5f, 3), tree = 0.0f;
        for (int k = c / 7 - 1; k <= c / 7 + 1; k++) {
            float axis = ((float)k + art_hash2(k, 31)) * 7.0f, half = 2.6f + 2.0f * art_hash2(k, 34);
            float grove = art_smooth(0.36f, 0.50f, art_noise(axis * 0.03f + 40.0f, 7.0f)) * (art_hash2(k, 33) < 0.2f ? 0.0f : 1.0f);
            float h = (24.0f + 22.0f * art_hash2(k, 32)) * art_clamp01(1.0f - fabsf((float)c + 0.5f - axis) / half) * grove;
            if (h > tree) tree = h;
        }
        int top = HORIZON - (int)((hill + tree) / CELL_H + 0.5f);
        for (int r = top; r < HORIZON; r++) art_put(c, r, Z_SHORE, 0.0f, 0.0f, 0.0f, 0.0f);
    }
}

/* 호수: 얼음은 어둡고 매끈해서 수평선 위를 거꾸로 비춘다. 호수가 하늘보다 낮으므로 하늘 1.5줄을 호수 한 줄에 눌러
 * 담고, 위쪽으로 일곱 줄 안의 다섯 줄을 섞어 세로로 번지게 한다. 비치는 세기(shine)는 멀수록 세고 발밑으로 올수록
 * 약하다. 눈 덮인 자리는 넓적한 얼룩이다. 바닥을 비스듬히 내려다보는 것이라 멀수록 작고 납작해지게 far로 나누고,
 * 수평선 가까이에서는 옅어진다. 눈은 빛을 비추지 않고 조금 받기만 해서 밝기가 고른 푸르스름한 흰색이다.
 * 맨 아래(글자 한 줄이 놓이는 높이)는 눈을 줄여(calm) 어둡고 잔잔하게 둔다 */
static void lake(void)
{
    static const float mixw[5] = { 0.30f, 0.25f, 0.20f, 0.15f, 0.10f };
    static const int tap[5] = { 0, 1, 2, 4, 6 };
    for (int r = HORIZON; r < ART_ROWS; r++) {
        float y = ART_Y(r), dy = y - HORIZON_Y, far = dy + 150.0f;
        float calm = (1.0f - 0.85f * art_smooth(440.0f, 492.0f, y)) * (0.35f + 0.65f * art_smooth(0.0f, 50.0f, dy));
        float shine = art_mix(1.25f, 0.35f, art_smooth(390.0f, 500.0f, y));
        int src = HORIZON - 1 - (int)((float)(r - HORIZON) * 1.5f);
        for (int c = 0; c < ART_COLS; c++) {
            float x = ART_X(c), rr = 0.0f, rg = 0.0f, rb = 0.0f, rl = 0.0f;
            for (int k = 0; k < 5; k++) {
                const art_cell_t *g = &art_grid[src - tap[k] < 0 ? 0 : src - tap[k]][c];
                float wl = mixw[k] * g->lum;
                rr += g->r * wl; rg += g->g * wl; rb += g->b * wl; rl += wl;
            }
            if (rl > 0.001f) { rr /= rl; rg /= rl; rb /= rl; }
            float u = (x - 480.0f) / far * 2.2f, v = 366.0f / far * 5.0f;
            float cover = art_cloud(u + 20.0f, v, 2);
            float snow = art_smooth(0.50f, 0.57f, cover) * calm;
            float ice_l = 0.03f + 0.04f * art_noise(u * 4.0f, v * 4.0f) + shine * rl;
            float snow_l = fminf(0.36f + 0.9f * (cover - 0.53f) + 0.10f * art_hash2(c, r) + 0.20f * rl, 0.60f);
            float t0 = rl / (rl + 0.06f);
            float ir = art_mix(34.0f, rr, t0), ig = art_mix(62.0f, rg, t0), ib = art_mix(120.0f, rb, t0);
            float sr = art_mix(165.0f, rr, 0.3f * t0), sg = art_mix(208.0f, rg, 0.3f * t0), sb = art_mix(255.0f, rb, 0.3f * t0);
            art_put(c, r, Z_LAKE, art_mix(ir, sr, snow), art_mix(ig, sg, snow), art_mix(ib, sb, snow), art_mix(ice_l, snow_l, snow));
        }
    }
}

/* 얼음의 금: 길고 얕게 기운 선 몇 줄. 낮은 데서 보면 바닥의 선은 거의 누워 보인다. 가까울수록 또렷하고 양 끝은 스러진다.
 * 글자 한 줄이 놓이는 맨 아래(486 밑)로는 내려가지 않는다 */
static void cracks(void)
{
    for (int i = 0; i < 7; i++) {
        float x0 = 960.0f * art_hash2(i, 51) - 120.0f, y0 = HORIZON_Y + 24.0f + 120.0f * art_hash2(i, 52);
        float lenx = 180.0f + 300.0f * art_hash2(i, 53), slope = (art_hash2(i, 54) - 0.5f) * 0.7f;
        for (float x = x0; x < x0 + lenx; x += CELL_W) {
            float y = y0 + slope * (x - x0) + 9.0f * (art_noise(x * 0.03f + (float)i * 9.0f, (float)i) - 0.5f);
            float near = art_clamp01((y - HORIZON_Y) / 170.0f);
            float ends = art_smooth(0.0f, 30.0f, x - x0) * art_smooth(0.0f, 30.0f, x0 + lenx - x);
            if (y < HORIZON_Y + 8.0f || y > 486.0f) continue;
            art_glow((int)(x / CELL_W), (int)(y / CELL_H), 170.0f, 225.0f, 245.0f, (0.16f + 0.30f * near) * ends);
        }
    }
}

void art_bg_aurora(double t, art_stage_t *st)
{
    static const ribbon_t high_band = { 104.0f, 24.0f, 0.60f, 0.85f, 2.70f, 2.0f, 140.0f, 1.00f, 0.95f, 0.030f, 1 };
    static const ribbon_t low_band = { 186.0f, 22.0f, 0.60f, 0.85f, 2.70f, 2.3f, 120.0f, 1.15f, 0.95f, -0.036f, 2 };
    float tt = (float)t, surge_x, surge = surge_now(tt, &surge_x);

    sky(tt);
    stars(tt);
    ribbon(&high_band, tt, surge, surge_x);
    ribbon(&low_band, tt, surge, surge_x);
    shore();
    lake();
    cracks();

    /* 시프봇은 왼쪽 아래의 가까운 얼음 위에 서고(머리끝이 수평선쯤), 초파리는 그 위 하늘에서 돈다 */
    *st = (art_stage_t){ 200.0f, 474.0f, 208.0f, 272.0f, 96.0f, 0.0f };
}
