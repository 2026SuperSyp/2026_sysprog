/* ---- 3D 싸움의 맵 셋(boss.h의 BOSS_ARENA_*) --------------------------------------------- */
/* boss_view_hd.c가 들여 쓴다(그 파일의 작은 함수들과 전역 값을 같이 쓴다). 셋 모두 경북대이고 방의 구조(벽과 상자의 자리,
 * 크기)는 같다. 칠하는 것만 다르다.
 *   강의실(BOSS_ARENA_CLASS): IT대학 강의실(낮). 앞 벽에 칠판(ELEC462 시스템프로그래밍 판서)과 교표, 빔 프로젝터 화면(초파리
 *      뇌의 활동), 동쪽 벽의 큰 창 밖으로 캠퍼스(돔 지붕의 본관, 유리 건물), 바닥에 창 모양의 햇빛(상자가 가린 곳은 그늘),
 *      뒤 벽에 교표와 KNU가 든 흰 현수막. 상자는 책장과 사물함
 *   광장(BOSS_ARENA_PLAZA): 일청담 광장(야외). 천장 대신 하늘과 구름, 바닥은 붉은 벽돌 보도. 북쪽은 흰 돌난간 너머의 둥근
 *      연못과 분수(둘레에서 가운데로 활처럼 솟는 물줄기), 그 너머 잔디밭의 돌 글자 KNU와 본관(회색 화강암, 기둥 여섯의 현관과
 *      삼각 지붕, 넓은 계단, 좌우 날개의 짙은 창, 지붕 가운데의 청록 돔). 동쪽은 벚나무와 벤치, 남쪽은 유리로 된 높은 건물과
 *      캠퍼스, 서쪽은 숲. 상자는 벽돌 화단 위의 화강암 기둥에 교표와 KNU가 든 흰 깃발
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

static col_t floor_plaza(float wx, float wy, float ppu, float gpx, float detail)
{
    /* 붉은 벽돌 보도: 벽돌(1/3칸 x 1/6칸)이 줄마다 반 장씩 어긋난다. 가운데에 흰 돌의 고리와 둥근 판 */
    float rf = wy * 6.0f, r = floorf(rf), fy = rf - r;
    float cf = wx * 3.0f + (float)((int)r & 1) * 0.5f, cl = floorf(cf), fx = cf - cl;
    float t = hash2((int)cl * 3 + 1, (int)r * 5 + 2), g = grain(wx * 5.0f, wy * 5.0f, 73, gpx / 5.0f);
    col_t c = cmul(t < 0.4f ? rgbc(196, 112, 90) : (t < 0.8f ? rgbc(180, 100, 82) : rgbc(208, 132, 106)), 0.95f + 0.1f * g * detail);
    float e = minf(minf(fx, 1.0f - fx) / 3.0f, minf(fy, 1.0f - fy) / 6.0f);
    c = cmix(c, rgbc(206, 186, 170), cover(e - 0.006f, ppu) * 0.75f * detail);
    float rr = sqrtf((wx - 9.0f) * (wx - 9.0f) + (wy - 9.0f) * (wy - 9.0f));
    col_t stone = cmul(rgbc(226, 222, 212), 0.96f + 0.06f * g);
    c = cmix(c, stone, cover(fabsf(rr - 3.0f) - 0.16f, ppu));
    c = cmix(c, stone, cover(rr - 1.1f, ppu));
    return cmix(c, rgbc(150, 150, 154), cover(fabsf(rr - 0.8f) - 0.04f, ppu));
}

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
/* 분수: 둥근 돌 그릇의 둘레에서 물줄기가 가운데로 활처럼 솟아 떨어지고, 가운데에 조형물이 선다. cu는 가운데 */
static col_t fountain(float u, float h, float cu, float ppu, float *a)
{
    col_t c = rgbc(0, 0, 0);
    float x = u - cu, ax = fabsf(x);
    *a = 0.0f;
    if (ax > 1.7f || h > 1.6f || h < 0.4f) return c;
    float rim = cover(maxf(fabsf(h - 0.58f) - 0.06f, ax - 1.6f), ppu);         /* 둥근 그릇의 테(맨 앞) */
    layer(&c, a, rgbc(230, 228, 222), rim);
    for (int k = 0; k < 6; k++) {                                            /* 둘레의 물줄기: 바깥에서 가운데로 */
        float xs = 1.45f * cosf(0.25f + 0.45f * (float)k), xe = xs * 0.18f, t = (x - xs) / (xe - xs);
        if (t < 0.0f || t > 1.0f) continue;
        float hh = 0.6f + 0.62f * 4.0f * t * (1.0f - t) * (0.75f + 0.25f * fabsf(xs) / 1.45f);
        float j = cover(fabsf(h - hh) - 0.025f - 0.02f * t, ppu);
        if (j > 0.0f) layer(&c, a, cmix(rgbc(210, 234, 248), rgbc(255, 255, 255), noise(u * 12.0f, h * 8.0f, 97)), j * 0.9f);
    }
    float mist = smooth(0.45f, 0.1f, fabsf(h - 0.66f)) * smooth(1.6f, 0.6f, ax) * 0.45f;
    layer(&c, a, rgbc(236, 246, 252), mist * noise(u * 6.0f, h * 9.0f, 98));
    float sc = maxf(cover(box_sd(x, h, -0.12f, 0.12f, 0.45f, 1.2f), ppu), cover(sqrtf(x * x + (h - 1.22f) * (h - 1.22f)) - 0.16f, ppu));
    if (sc > 0.0f) {                                                         /* 가운데 조형물(물줄기 뒤) */
        float fa = *a;
        c = over2(c, fa, cmul(rgbc(176, 172, 164), 0.9f + 0.25f * clamp01(-x * 4.0f + 0.5f)), sc, a);
    }
    return c;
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

/* 낮은 벽돌 화단의 벽 */
static col_t brick_wall(float u, float h, float seed, float ppu)
{
    float rf = h * 8.0f, fx = fract(u * 4.0f + (float)((int)floorf(rf) & 1) * 0.5f);
    col_t c = cmul(rgbc(184, 98, 80), 0.9f + 0.15f * hash2((int)floorf(u * 4.0f) + (int)seed, (int)floorf(rf)));
    return cmix(c, rgbc(214, 196, 180), cover(minf(minf(fx, 1.0f - fx) * 0.25f, minf(fract(rf), 1.0f - fract(rf)) * 0.125f) - 0.006f, ppu));
}

static col_t plaza_far(int wid, float u, float h, float ppu, float *a)
{
    col_t c, t;
    float ta, sa;
    *a = 0.0f;
    if (wid == 0) {                                                          /* 북: 연못, 분수, 잔디의 KNU, 본관 */
        if (h < 0.46f) {
            *a = 1.0f;
            c = cmix(rgbc(64, 132, 150), rgbc(150, 200, 214), smooth(0.08f, 0.46f, h) * 0.6f);
            return cmix(c, rgbc(236, 246, 250), smooth(0.62f, 0.8f, noise(u * 2.0f, h * 26.0f, 95)) * 0.6f);
        }
        c = fountain(u, h, 9.0f, ppu, a);
        if (*a > 0.99f) return c;
        col_t back = rgbc(0, 0, 0);
        float ba = 0.0f, s = 0.42f / 57.0f;
        float knu = knu_word(8.5f + (u - 5.0f) / s, 22.0f + (0.98f - h) / s, 1.0f / (ppu * s));
        layer(&back, &ba, cmul(rgbc(224, 222, 214), 0.95f + 0.1f * noise(u * 9.0f, h * 9.0f, 122)), knu);   /* 잔디의 돌 글자 */
        if (h < 0.6f) back = over2(back, ba, cmul(rgbc(104, 168, 86), 0.9f + 0.2f * noise(u * 6.0f, h * 9.0f, 96)), 1.0f, &ba);
        if (ba < 1.0f) { t = bonkwan(u, h - 0.6f, 9.0f, 1.0f, 0, ppu, &sa); back = over2(back, ba, t, sa, &ba); }
        if (ba < 1.0f && fabsf(u - 9.0f) > 5.2f) { t = trees(u, h, 1.9f, rgbc(80, 150, 76), ppu, &ta); back = over2(back, ba, t, ta, &ba); }
        float fa = *a;
        return over2(c, fa, back, ba, a);
    }
    if (h < 0.5f) { *a = 1.0f; return brick_wall(u, h, (float)wid * 13.0f, ppu); }   /* 낮은 벽돌 화단 */
    col_t front = rgbc(0, 0, 0), back = rgbc(0, 0, 0);
    float fa = 0.0f, ba = 0.0f;
    t = trees(u, h, 0.66f, rgbc(70, 140, 70), ppu, &ta);                    /* 화단 위의 생울타리 */
    layer(&front, &fa, t, ta);
    if (wid == 1) {                                                          /* 동: 벤치와 벚나무 */
        col_t bc;
        float bca = bench(u, h - 0.5f, 3.0f + 3.2f * roundf((u - 3.0f) / 3.2f), ppu, &bc);
        if (fa < 1.0f) front = over2(front, fa, bc, bca, &fa);
        t = trees(u, h, 2.2f + 0.3f * noise(u * 0.5f, 1.0f, 99), rgbc(248, 184, 206), ppu, &ta);
        float blossom = noise(u * 12.0f, h * 12.0f, 100);
        t = cmix(t, rgbc(255, 240, 246), smooth(0.6f, 0.8f, blossom) * 0.7f);
        if (h < 1.25f && ta > 0.0f)
            t = cmix(cmul(rgbc(108, 160, 92), 0.9f + 0.2f * blossom), rgbc(96, 66, 52), cover(fabsf(fract(u / 2.3f) * 2.3f - 1.15f) - 0.08f, ppu));
        layer(&back, &ba, t, ta);
    } else if (wid == 2) {                                                   /* 남: 유리로 된 높은 건물과 캠퍼스 */
        t = trees(u, h, 1.05f, rgbc(84, 150, 80), ppu, &ta);
        layer(&back, &ba, t, ta);
        if (ba < 1.0f) { t = glass_tower(u, h - 0.6f, 11.6f, 1.0f, 0, ppu, &sa); back = over2(back, ba, t, sa, &ba); }
        if (ba < 1.0f) {
            float seg = floorf(u / 2.6f), fu = u / 2.6f - seg, bh = 1.3f + 0.9f * hash2((int)seg, 67);
            col_t w = hash2((int)seg, 69) > 0.45f ? rgbc(184, 102, 82) : rgbc(214, 210, 200);
            if (fract(u * 3.2f) > 0.3f && fract(u * 3.2f) < 0.7f && fract(h * 4.0f) > 0.3f) w = rgbc(120, 150, 180);
            back = over2(back, ba, w, cover(maxf(h - 0.6f - bh, fabsf(fu - 0.5f) - 0.44f), ppu), &ba);
        }
    } else {                                                                 /* 서: 짙은 숲 */
        t = trees(u, h, 2.0f + 0.5f * noise(u * 0.4f, 2.0f, 101), rgbc(62, 128, 72), ppu, &ta);
        layer(&back, &ba, t, ta);
    }
    return over2(front, fa, back, ba, a);
}

static col_t wall_plaza(const face_t *f, float *alpha)
{
    float u = f->u, h = f->h, ppu = f->ppu, a = 1.0f;
    col_t c;
    if (f->wid < 4) {
        c = plaza_far(f->wid, u, h, ppu, &a);
        if (f->wid == 0) {                                                   /* 연못가의 흰 돌난간: 기둥, 난간대, 동자 */
            if (h < 0.14f) { c = cmul(rgbc(226, 224, 218), 0.95f + 0.08f * noise(u * 4.0f, 1.0f, 102)); a = 1.0f; }
            float post = maxf(fabsf(u - roundf(u)) - 0.07f, h - 1.08f);
            float rail = fabsf(h - 1.0f) - 0.06f, low = fabsf(h - 0.2f) - 0.05f;
            float bal = maxf(fabsf(fract(u * 6.0f) - 0.5f) / 6.0f - 0.022f - 0.012f * sinf(clamp01((h - 0.25f) / 0.7f) * 3.14159f),
                             maxf(0.25f - h, h - 0.94f));
            float r = cover(minf(minf(post, rail), minf(low, bal)), ppu);
            if (r > 0.0f) {
                float ba = a;
                c = over2(cmul(rgbc(236, 234, 228), 0.88f + 0.16f * clamp01((h - 0.2f) * 1.2f)), r, c, ba, &a);
            }
        }
        *alpha = a;
        return c;
    }
    /* 상자: 벽돌 화단 위의 화강암 기둥에 흰 깃발(교표와 KNU, 그 밑에 경북대학교나 일청담) */
    int pid = f->wid - 4;
    *alpha = 1.0f;
    if (h < 0.55f) return brick_wall(u, h, (float)pid * 9.0f, ppu);
    if (h < 0.85f) {
        float fl = hash2((int)(u * 9.0f), (int)(h * 9.0f) + pid * 31);
        float fu = fract(u * 9.0f) - 0.5f, fv = fract(h * 9.0f) - 0.5f, dot = sqrtf(fu * fu + fv * fv);
        static const col_t fc[4] = { { 250, 90, 110 }, { 255, 210, 70 }, { 250, 250, 250 }, { 170, 120, 230 } };
        col_t g = cmul(rgbc(70, 140, 66), 0.8f + 0.4f * noise(u * 8.0f, h * 8.0f, 104));
        return fl > 0.45f ? cmix(g, fc[(int)(fl * 7.0f) & 3], cover(dot - 0.32f, ppu / 9.0f)) : g;
    }
    float course = fract((h - 0.85f) / 0.6f) * 0.6f;
    c = cmul(rgbc(176, 174, 170), 0.94f + 0.08f * noise(u * 3.0f, h * 3.0f, 105) + 0.04f * hash2((int)floorf((h - 0.85f) / 0.6f), pid));
    c = cmix(c, rgbc(132, 130, 128), cover(minf(course, 0.6f - course) - 0.008f, ppu));
    c = cmul(c, 1.0f + 0.12f * cover(u - 0.05f, ppu) - 0.15f * cover(2.0f - u - 0.05f, ppu));
    if (h > 5.6f) return cmix(c, rgbc(214, 212, 206), cover(5.62f - h, ppu));
    c = cmix(c, rgbc(60, 60, 66), cover(maxf(fabsf(h - 5.38f) - 0.03f, fabsf(u - 1.0f) - 0.75f), ppu));      /* 깃대 */
    white_board(&c, u, h, 0.38f, 1.62f, 2.3f, 5.32f, ppu);
    if (box_sd(u, h, 0.38f, 1.62f, 2.3f, 5.32f) < 0.0f) {
        float hh = 0.33f, w = knu_sig_w(hh, 1);
        c = cmix(c, KNU_RED, knu_sig_wall(u, h, 1.0f - w * 0.5f, 5.08f, hh, 1, ppu));
        int t = pid == 1 || pid == 2 ? TX_ILCHEONG : TX_UNIV;
        c = cmix(c, KNU_INK, clamp01(tx_mid(t, u, h, 1.0f, 3.5f, t == TX_ILCHEONG ? 0.26f : 0.19f)));
        c = cmix(c, KNU_RED, cover(fabsf(h - 2.42f) - 0.025f, ppu));
    }
    return c;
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
        float hx = px + d * rx, hy = py + d * ry;
        float nx = side == 0 ? (float)-sx : 0.0f, ny = side == 1 ? (float)-sy : 0.0f, uq = ny * hx - nx * hy;
        face_t f;
        f.ppu = UNIT / d;
        if (mx > 0 && my > 0 && mx < BOSS_MAP - 1 && my < BOSS_MAP - 1) {
            int x0 = mx < BOSS_MAP / 2 ? 5 : 11, y0 = my < BOSS_MAP / 2 ? 5 : 11;
            f.wid = 4 + (mx >= BOSS_MAP / 2) + 2 * (my >= BOSS_MAP / 2);
            float k = side == 0 ? -nx : ny, base = side == 0 ? (float)y0 : (float)x0;
            f.u = uq - (k > 0.0f ? k * base : k * (base + 2.0f));
        } else {
            f.wid = side == 1 ? (my == 0 ? 0 : 2) : (mx == BOSS_MAP - 1 ? 1 : 3);
            f.u = uq + (f.wid >= 2 ? (float)BOSS_MAP : 0.0f);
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
