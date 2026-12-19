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
