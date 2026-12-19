/* ---- 방의 모습 시안(SSP_ARENA_LOOK) ---------------------------------------------------- */
/* boss_view_hd.c가 들여 쓴다. 시안 셋을 견주려고 잠시 넣은 것이고, 고른 것만 남기고 정리한다.
 * SSP_ARENA_LOOK=a|b|c, 없으면 지금 모습(arena_look 0: ground_rows, wall_columns)이다.
 *   a: 경북대 IT대학 강의실(낮). 앞 벽에 칠판(ELEC462 시스템프로그래밍 판서)과 빔 프로젝터 화면(초파리 뇌의 활동),
 *      동쪽 벽의 큰 창 밖으로 캠퍼스, 바닥에 든 햇빛, 뒤 벽에 "경북대학교 IT대학" 현수막. 상자는 책장과 사물함
 *   b: 일청담 광장(야외). 천장 대신 하늘과 구름, 바닥은 광장의 보도, 벽 자리는 연못의 안전 난간과 그 너머의 연못,
 *      분수, 돔 지붕 건물, 벚나무, 캠퍼스 건물. 상자는 화단을 두른 KNU 깃발 기둥
 *   c: 밤의 IT대학 실습실. 앞 벽의 모니터 벽에 초파리 뇌의 활동, 동쪽 창 밖의 밤 캠퍼스, 화이트보드의 실습 판서.
 *      상자는 서버 랙
 * 방의 구조(벽과 상자의 자리, 크기)는 그대로이고 칠하는 것만 다르다. 벽면의 가로 자리 u는 방 안에서 그 벽을 볼 때
 * 왼쪽에서 오른쪽으로 늘어난다(바깥 벽은 1~17칸, 상자의 면은 0~2칸). h는 바닥에서 잰 높이(칸)다 */
static int arena_look;

static const col_t KNU_RED = { 214, 32, 40 }, KNU_GRAY = { 128, 126, 122 };   /* 경북대 UI 지정색(KNU RED, KNU GRAY)에 가깝게 */

static inline col_t rgbc(float r, float g, float b) { return (col_t){ r, g, b }; }
static inline float cover(float sd, float ppu) { return clamp01(0.5f - sd * ppu); }      /* sd: 가장자리까지(안이 음수, 칸) */
static inline float box_sd(float u, float h, float u0, float u1, float h0, float h1)
{
    return maxf(maxf(u0 - u, u - u1), maxf(h0 - h, h - h1));
}
static inline float fract(float v) { return v - floorf(v); }

/* ---- 글자: 처음 한 번 글꼴로 작은 그림에 써 두고 벽에서 읽는다 ---- */
enum { TX_ELEC, TX_CODE1, TX_CODE2, TX_BANNER, TX_KNU, TX_BRAIN, TX_LAB, TX_MAKE, TX_DOOR, TX_UNIV, TX_ILCHEONG, TX_N };
static const char *const TX_STR[TX_N] = {
    "ELEC462 시스템프로그래밍", "fork()  exec()  pipe()", "signal()  mmap()  socket()", "경북대학교 IT대학", "KNU",
    "초파리 뇌 활동 (실시간)", "ELEC462 실습", "make && ./server", "IT대학 실습실", "경북대학교", "일청담",
};
static image_t *tx_im[TX_N];
static float tx_asp[TX_N];

static void tx_make(void)
{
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
/* 가운데 맞춤 */
static float tx_mid(int i, float u, float h, float uc, float top, float hh) { return tx_at(i, u, h, uc - hh * tx_asp[i] * 0.5f, top, hh); }

/* ---- 밖의 풍경(창 밖, 난간 너머) ---- */
/* 낮 하늘. t: 0(지평선)~1(위). (cu, cv)는 구름의 자리 */
static col_t day_sky(float t, float cu, float cv)
{
    col_t c = cmix(rgbc(206, 230, 248), rgbc(84, 156, 232), clamp01(t));
    float n = noise(cu, cv, 61) * 0.65f + noise(cu * 2.3f, cv * 2.3f, 62) * 0.35f;
    float cl = smooth(0.54f, 0.74f, n) * (0.35f + 0.65f * clamp01(t * 1.6f));
    return cmix(c, cmix(rgbc(255, 255, 255), rgbc(214, 222, 236), smooth(0.74f, 0.54f, n)), cl);
}

/* 캠퍼스: 낮은 건물이 늘어서고 앞에 나무가 있다. u는 가로(칸), y는 지평선에서 잰 높이(칸). 빈 곳(하늘)은 *a = 0 */
static col_t campus(float u, float y, int night, float ppu, float *a)
{
    *a = 1.0f;
    float tree_top = 0.35f + 0.35f * noise(u * 1.4f, 3.0f, 64) + 0.12f * noise(u * 5.0f, 1.0f, 65);
    if (y < tree_top) {
        float n = noise(u * 5.0f, y * 5.0f, 66);
        *a = cover(y - tree_top, ppu);
        return night ? cmul(rgbc(22, 36, 34), 0.8f + 0.4f * n) : cmul(rgbc(86, 152, 82), 0.78f + 0.4f * n);
    }
    float seg = floorf(u / 2.6f);
    int id = (int)seg;
    float bh = 0.7f + 1.4f * hash2(id, 67), fu = u / 2.6f - seg;
    if (hash2(id, 68) < 0.2f || fu < 0.06f || fu > 0.94f) { *a = 0.0f; return rgbc(0, 0, 0); }
    if (y > bh) { *a = 0.0f; return rgbc(0, 0, 0); }
    *a = cover(y - bh, ppu);
    int brick = hash2(id, 69) > 0.45f;
    col_t wall = night ? rgbc(30, 34, 54) : (brick ? rgbc(184, 102, 82) : rgbc(214, 210, 200));
    float wu = fract(u * 3.2f), wy = fract(y * 4.0f);
    int win = wu > 0.25f && wu < 0.75f && wy > 0.3f && wy < 0.75f && y < bh - 0.12f;
    if (win) {
        if (night) return hash2((int)(u * 3.2f) * 7 + id, (int)(y * 4.0f)) > 0.45f ? rgbc(255, 214, 120) : rgbc(40, 46, 74);
        return rgbc(120, 150, 180);
    }
    return cmul(wall, y > bh - 0.08f ? 0.85f : 1.0f);
}

/* 동쪽 벽의 창 셋(강의실, 실습실): u 2.2~15.8, h 1.5~5.0. 가운데 세로살과 h 3.9의 가로살. 유리가 덮는 정도(0~1).
 * soft는 가장자리가 번지는 너비(칸) */
static float east_glass(float u, float h, float soft)
{
    float c = u < 6.6f ? 4.2f : (u < 11.4f ? 9.0f : 13.8f), du = fabsf(u - c);
    float g = cover(maxf(du - 2.0f, maxf(1.5f - h, h - 5.0f)), 1.0f / soft);
    float bar = cover(minf(du - 0.05f, fabsf(h - 3.9f) - 0.05f), 1.0f / soft);
    return g * (1.0f - bar);
}

/* ---- 바닥과 천장 ---- */
static col_t floor_a(float wx, float wy, float ppu, float gpx, float detail)
{
    /* 강의실: 밝은 나무 마루. 너비 반 칸, 길이 세 칸의 널이 줄마다 어긋난다 */
    float rf = wy * 2.0f + 0.5f, r = floorf(rf), fy = rf - r;
    float cf = (wx + hash2((int)r, 7) * 3.0f) / 3.0f, cl = floorf(cf), fx = cf - cl;
    int id = (int)cl * 31 + (int)r * 7;
    float g = grain(wx * 1.2f, wy * 16.0f, 71, gpx / 16.0f);
    col_t c = cmul(rgbc(226, 200, 160), (0.9f + 0.14f * hash2(id, 3)) * (0.93f + 0.14f * g));
    float e = minf(minf(fy, 1.0f - fy) * 0.5f, minf(fx, 1.0f - fx) * 3.0f);
    c = cmul(c, 1.0f - 0.32f * cover(e - 0.008f, ppu) * (0.3f + 0.7f * detail));
    /* 동쪽 창으로 든 햇빛: 바닥의 이 점에서 해 쪽으로 가면 동쪽 벽(x = 17)의 어디에 닿는가 */
    float tw = 17.0f - wx, sun = east_glass(wy + tw * 0.3f, tw * 0.66f, 0.03f + tw * 0.025f);
    c = cmul(c, 0.9f + 0.5f * sun);
    return cmix(c, rgbc(255, 236, 190), 0.12f * sun);
}

static col_t ceil_a(float wx, float wy, float ppu)
{
    /* 흰 천장 판, 여섯 칸마다 형광등 판 */
    float fx = fract(wx + 0.5f), fy = fract(wy + 0.5f);
    col_t c = cmix(rgbc(236, 234, 226), rgbc(188, 186, 180), cover(minf(minf(fx, 1 - fx), minf(fy, 1 - fy)) - 0.012f, ppu));
    float lx = 3.0f + 6.0f * roundf((wx - 3.0f) / 6.0f), ly = 3.0f + 6.0f * roundf((wy - 3.0f) / 6.0f);
    float sd = box_sd(wx, wy, lx - 1.2f, lx + 1.2f, ly - 0.35f, ly + 0.35f);
    c = cmix(c, rgbc(255, 253, 240), 0.25f * smooth(0.6f, 0.0f, sd));
    return cmix(c, rgbc(300, 296, 280), cover(sd, ppu));
}

static col_t floor_b(float wx, float wy, float ppu, float gpx, float detail)
{
    /* 광장의 보도: 한 칸짜리 돌판, 네 칸마다 짙은 돌의 띠, 가운데에 붉은 돌의 고리 */
    float tx = wx + 0.25f, ty = wy + 0.25f, gx = floorf(tx), gy = floorf(ty), fx = tx - gx, fy = ty - gy;
    int ix = (int)gx, iy = (int)gy;
    float t = hash2(ix * 7 + 3, iy * 13 + 1);
    col_t c = t < 0.33f ? rgbc(218, 204, 188) : (t < 0.66f ? rgbc(206, 186, 172) : rgbc(226, 216, 202));
    float g = grain(wx * 6.0f, wy * 6.0f, 73, gpx / 6.0f);
    c = cmul(c, 0.94f + 0.14f * g * detail + 0.04f);
    float bx = fabsf(wx - 3.0f - 4.0f * roundf((wx - 3.0f) / 4.0f)), by = fabsf(wy - 3.0f - 4.0f * roundf((wy - 3.0f) / 4.0f));
    c = cmix(c, cmul(rgbc(168, 162, 160), 0.94f + 0.1f * g), cover(minf(bx, by) - 0.09f, ppu));
    float rr = sqrtf((wx - 9.0f) * (wx - 9.0f) + (wy - 9.0f) * (wy - 9.0f));
    c = cmix(c, cmul(rgbc(178, 112, 96), 0.94f + 0.1f * g), cover(fabsf(rr - 3.0f) - 0.14f, ppu));
    c = cmix(c, rgbc(232, 228, 218), cover(rr - 1.0f, ppu));
    c = cmix(c, rgbc(178, 112, 96), cover(fabsf(rr - 0.75f) - 0.05f, ppu));
    float e = minf(minf(fx, 1.0f - fx), minf(fy, 1.0f - fy));
    return cmix(c, rgbc(150, 144, 138), cover(e - 0.012f, ppu) * (0.3f + 0.7f * detail));
}

static col_t floor_c(float wx, float wy, float ppu, float gpx, float detail)
{
    /* 실습실: 밝은 회청색 이중 바닥 판. 천장의 등 줄 밑이 밝다 */
    float tx = wx + 0.25f, ty = wy + 0.25f, gx = floorf(tx), gy = floorf(ty), fx = tx - gx, fy = ty - gy;
    float g = grain(wx * 5.0f, wy * 5.0f, 75, gpx / 5.0f);
    col_t c = cmul(rgbc(150, 160, 182), (0.92f + 0.1f * hash2((int)gx, (int)gy)) * (0.94f + 0.12f * g * detail));
    float e = minf(minf(fx, 1.0f - fx), minf(fy, 1.0f - fy));
    c = cmix(c, rgbc(84, 92, 112), cover(e - 0.014f, ppu) * (0.3f + 0.7f * detail));
    float lx = wx - 3.0f - 4.0f * roundf((wx - 3.0f) / 4.0f);
    return cmul(c, 0.72f + 0.42f * expf(-lx * lx / 2.0f));
}

static col_t ceil_c(float wx, float wy, float ppu)
{
    float fx = fract(wx), fy = fract(wy);
    col_t c = cmix(rgbc(64, 68, 86), rgbc(40, 44, 58), cover(minf(minf(fx, 1 - fx), minf(fy, 1 - fy)) - 0.015f, ppu));
    float lx = fabsf(wx - 3.0f - 4.0f * roundf((wx - 3.0f) / 4.0f));
    c = cmix(c, rgbc(120, 150, 190), 0.4f * smooth(0.8f, 0.0f, lx));
    return cmix(c, rgbc(290, 300, 310), cover(lx - 0.12f, ppu));
}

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
        float low = 1.0f - (arena_look == 3 ? 0.2f : 0.36f) * smooth(0.8f, 1.0f, (float)(y - VY) / (float)VH);
        uint8_t *o = im->px + (size_t)y * (size_t)im->w * 3;
        for (int x = 0; x < VW; x++, wx += sx, wy += sy, o += 3) {
            col_t c;
            if (floor_row) {
                c = arena_look == 1 ? floor_a(wx, wy, ppu, gpx, detail) : arena_look == 2 ? floor_b(wx, wy, ppu, gpx, detail) : floor_c(wx, wy, ppu, gpx, detail);
                c = cmul(cmix(FOG, cmul(c, lamp(x)), vis), low);
            } else if (arena_look == 2) {
                c = day_sky(sky_t * 1.3f, (wx - px) * 0.09f + 3.0f, (wy - py) * 0.09f);   /* 하늘은 안개 대신 지평선 쪽이 옅다 */
            } else {
                c = arena_look == 1 ? ceil_a(wx, wy, ppu) : ceil_c(wx, wy, ppu);
                c = cmix(FOG, c, vis);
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

/* 칠판: u 2.9~9.5, h 1.25~4.15. 초록 판에 분필 판서 */
static int chalkboard(float u, float h, float ppu, col_t *c)
{
    float sd = box_sd(u, h, 5.1f, 8.95f, 1.25f, 4.15f);
    if (sd > 0.2f) return 0;
    if (sd > 0.0f) {                                                         /* 분필 받침 */
        if (h < 1.25f && h > 1.12f && u > 5.1f && u < 8.95f) { *c = cmix(*c, rgbc(196, 200, 206), cover(fabsf(h - 1.19f) - 0.06f, ppu)); return 1; }
        return 0;
    }
    col_t b = cmul(rgbc(46, 96, 72), 0.9f + 0.16f * noise(u * 1.2f, h * 1.2f, 83));
    float t1 = minf(0.46f, 3.4f / tx_asp[TX_ELEC]), t2 = minf(0.34f, 3.3f / tx_asp[TX_CODE2]);
    float chalk = tx_at(TX_ELEC, u, h, 5.3f, 3.9f, t1) + tx_at(TX_CODE1, u, h, 5.35f, 3.25f, t2)
                + tx_at(TX_CODE2, u, h, 5.35f, 2.75f, t2);
    b = cmix(b, rgbc(236, 240, 228), clamp01(chalk) * 0.92f);
    b = cmix(b, rgbc(240, 220, 120), cover(fabsf(h - 3.9f + t1 * 1.08f) - 0.012f, ppu) * (u > 5.3f && u < 5.3f + t1 * tx_asp[TX_ELEC]) * 0.8f);   /* 노란 밑줄 */
    *c = cmix(rgbc(186, 190, 198), b, cover(sd + 0.08f, ppu));                /* 알루미늄 테 */
    return 1;
}

static col_t wall_a(const face_t *f)
{
    float u = f->u, h = f->h, ppu = f->ppu;
    col_t c = wall_plain(f, rgbc(240, 234, 220), rgbc(178, 126, 82), rgbc(216, 208, 192));
    if (f->wid == 0) {                                                       /* 앞: 칠판, 빔 프로젝터 화면, 시계 */
        chalkboard(u, h, ppu, &c);
        float sd = box_sd(u, h, 9.3f, 12.9f, 1.6f, 4.4f);
        c = cmix(c, rgbc(70, 74, 84), cover(box_sd(u, h, 9.1f, 13.1f, 4.4f, 4.56f), ppu));
        c = cmix(c, rgbc(248, 248, 244), cover(sd, ppu));                    /* 화면의 안은 arena_screen이 매 장 칠한다 */
        float cr = sqrtf((u - 7.0f) * (u - 7.0f) + (h - 4.8f) * (h - 4.8f));
        if (cr < 0.4f) {
            col_t k = cmix(rgbc(250, 250, 246), rgbc(40, 40, 46), cover(fabsf(cr - 0.31f) - 0.035f, ppu));
            float hu = u - 7.0f, hv = h - 4.8f;
            k = cmix(k, rgbc(30, 30, 36), cover(maxf(fabsf(hu) - 0.022f, maxf(-hv, hv - 0.2f)), ppu));
            k = cmix(k, rgbc(30, 30, 36), cover(maxf(fabsf(hv) - 0.022f, maxf(-hu, hu - 0.15f)), ppu));
            c = cmix(c, k, cover(cr - 0.35f, ppu));
        }
    } else if (f->wid == 1) {                                                /* 동: 큰 창 셋, 밖은 낮의 캠퍼스 */
        float g = east_glass(u, h, 1.0f / ppu);
        if (g > 0.0f) {
            float a, y = h - 2.0f;
            col_t out = day_sky(clamp01(y / 3.0f), u * 0.35f, h * 0.9f);
            col_t cp = campus(u, y + 0.3f, 0, ppu, &a);
            out = cmix(out, cp, a);
            c = cmix(c, cmix(out, rgbc(230, 240, 248), 0.1f), g);
        }
        c = cmix(c, rgbc(250, 250, 248), cover(box_sd(u, h, 2.0f, 16.0f, 1.38f, 1.5f), ppu));     /* 창턱 */
    } else if (f->wid == 2) {                                                /* 뒤: 현수막, 화이트보드, 문 */
        float bs = box_sd(u, h, 3.0f, 15.0f, 4.3f, 5.2f);
        if (bs < 0.02f) {
            col_t r = cmix(KNU_RED, rgbc(255, 255, 255), clamp01(tx_mid(TX_BANNER, u, h, 9.0f, 5.06f, 0.62f)));
            c = cmix(c, r, cover(bs, ppu));
        }
        float ws = box_sd(u, h, 5.0f, 13.0f, 1.4f, 3.8f);
        if (ws < 0.1f) {
            col_t w = cmix(rgbc(246, 248, 250), rgbc(40, 80, 200), clamp01(tx_at(TX_CODE2, u, h, 5.4f, 3.5f, 0.4f)));
            w = cmix(w, rgbc(200, 40, 50), clamp01(tx_at(TX_CODE1, u, h, 5.4f, 2.9f, 0.4f)));
            c = cmix(c, cmix(rgbc(186, 190, 198), w, cover(ws + 0.06f, ppu)), cover(ws, ppu));
        }
        float ds = box_sd(u, h, 1.5f, 3.3f, 0.0f, 3.4f);
        if (ds < 0.1f) {
            col_t d = cmul(rgbc(170, 120, 78), 0.92f + 0.1f * noise(u * 5.0f, h * 0.6f, 84));
            d = cmix(d, rgbc(220, 222, 226), cover(box_sd(u, h, 2.95f, 3.1f, 1.45f, 1.6f), ppu));
            c = cmix(c, cmix(rgbc(120, 84, 56), d, cover(ds + 0.06f, ppu)), cover(ds, ppu));
        }
    } else {                                                                 /* 서: 게시판(종이와 KNU 포스터), 문 */
        float bs = box_sd(u, h, 3.0f, 9.0f, 1.6f, 3.9f);
        if (bs < 0.1f) {
            col_t k = cmul(rgbc(196, 150, 100), 0.9f + 0.18f * noise(u * 9.0f, h * 9.0f, 85));
            float cu = (u - 3.0f) / 1.0f, cv = (h - 1.6f) / 0.77f;
            int ci = (int)floorf(cu), cj = (int)floorf(cv);
            float lu = cu - (float)ci, lv = cv - (float)cj, hs = hash2(ci + 40, cj + 9);
            if (hs > 0.15f) {
                static const col_t pal[5] = { { 250, 250, 244 }, { 252, 236, 140 }, { 250, 196, 206 }, { 182, 222, 246 }, { 250, 250, 244 } };
                col_t pc = ci == 3 && cj == 1 ? KNU_RED : pal[(int)(hs * 4.99f)];
                float ps = box_sd(lu, lv, 0.08f + 0.08f * hs, 0.9f, 0.08f, 0.92f - 0.1f * hs);
                if (!(ci == 3 && cj == 1)) pc = cmix(pc, rgbc(90, 90, 100), cover(fabsf(fract(lv * 6.0f) - 0.5f) - 0.08f, ppu * 0.17f) * (lu > 0.2f && lu < 0.8f && lv < 0.7f) * 0.6f);
                else pc = cmix(pc, rgbc(255, 255, 255), clamp01(tx_mid(TX_KNU, u, h, 6.5f, 2.95f, 0.34f)));
                k = cmix(k, pc, cover(ps, ppu));
            }
            c = cmix(c, cmix(rgbc(140, 100, 62), k, cover(bs + 0.07f, ppu)), cover(bs, ppu));
        }
        float ds = box_sd(u, h, 11.5f, 13.3f, 0.0f, 3.4f);
        if (ds < 0.1f) {
            col_t d = cmul(rgbc(170, 120, 78), 0.92f + 0.1f * noise(u * 5.0f, h * 0.6f, 86));
            d = cmix(d, rgbc(220, 222, 226), cover(box_sd(u, h, 11.65f, 11.8f, 1.45f, 1.6f), ppu));
            c = cmix(c, cmix(rgbc(120, 84, 56), d, cover(ds + 0.06f, ppu)), cover(ds, ppu));
        }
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
    col_t back = rgbc(72, 52, 38);
    if (lb > bh) return back;
    col_t c = cmul(pal[(int)(hash2(id, 89) * 6.99f)], 0.86f + 0.2f * hash2(id, 90));
    c = cmix(c, cmul(c, 1.35f), cover(fabsf(lb - bh * 0.78f) - 0.018f, ppu) * 0.7f);     /* 등의 띠 */
    c = cmul(c, 1.0f - 0.35f * cover(minf(fb, 1.0f - fb) / 7.5f - 0.006f, ppu));
    float far = smooth(3.0f, 1.2f, ppu * 0.13f);                                       /* 멀면 책들이 한 빛깔로 */
    return cmix(c, rgbc(140, 100, 84), far * 0.6f);
}

/* 사물함: 한 칸 너비, 1.15칸 높이의 문이 쌓여 있다 */
static col_t lockers(float u, float h, float ppu, col_t metal)
{
    if (h < 0.2f) return rgbc(60, 64, 72);
    if (h > 5.95f) return KNU_RED;
    if (h > 5.75f) return cmix(KNU_RED, cmul(metal, 0.8f), cover(5.77f - h, ppu));
    float dv = (h - 0.2f) / 1.11f, row = floorf(dv), lv = 1.0f - (dv - row), lu = fract(u);
    col_t c = cmul(metal, 0.95f + 0.07f * noise(u * 3.0f, h * 3.0f, 91));
    for (int k = 0; k < 4; k++) {                                                  /* 숨구멍 */
        float sv = 0.1f + 0.05f * (float)k;
        c = cmix(c, cmul(metal, 0.55f), cover(maxf(fabsf(lv - sv) * 1.11f - 0.012f, fabsf(lu - 0.5f) - 0.2f), ppu));
    }
    c = cmix(c, rgbc(60, 62, 70), cover(box_sd(lu, lv * 1.11f, 0.8f, 0.86f, 0.45f, 0.62f), ppu));
    c = cmix(c, rgbc(250, 250, 250), cover(box_sd(lu, lv * 1.11f, 0.42f, 0.58f, 0.22f, 0.3f), ppu));
    float e = minf(minf(lu, 1.0f - lu), minf(lv, 1.0f - lv) * 1.11f);
    c = cmul(c, 1.0f + 0.1f * cover(lu - 0.03f, ppu) - 0.2f * cover((1.0f - lu) - 0.03f, ppu));
    return cmix(c, rgbc(70, 74, 84), cover(e - 0.015f, ppu));
}

/* ---- 일청담 광장: 난간 너머의 풍경 ---- */
static col_t trees(float u, float y, float top, col_t leaf, float ppu, float *a)
{
    float t = top + 0.25f * noise(u * 1.3f, 7.0f, 92) + 0.08f * noise(u * 6.0f, y * 2.0f, 93);
    *a = cover(y - t, ppu);
    float n = noise(u * 4.0f, y * 4.0f, 94);
    return cmul(leaf, 0.75f + 0.45f * n + 0.15f * clamp01((y - t + 0.4f) * 2.0f));
}

static col_t plaza_far(int wid, float u, float h, float ppu, float *a)
{
    *a = 0.0f;
    col_t c = rgbc(0, 0, 0);
    float ta;
    if (h < 0.46f) {                                                         /* 연못의 물: 가로 물결이 반짝인다 */
        *a = 1.0f;
        float ripple = noise(u * 2.0f, h * 26.0f, 95);
        c = cmix(rgbc(64, 132, 150), rgbc(150, 200, 214), smooth(0.08f, 0.46f, h) * 0.6f);
        return cmix(c, rgbc(236, 246, 250), smooth(0.62f, 0.8f, ripple) * 0.6f);
    }
    if (h < 0.55f) { *a = 1.0f; return cmul(rgbc(108, 168, 88), 0.9f + 0.2f * noise(u * 6.0f, h * 9.0f, 96)); }   /* 건너편 둑 */
    if (wid == 0) {                                                          /* 북: 분수와 그 뒤의 돔 지붕 건물 */
        float du = u - 9.0f;
        for (int k = -3; k <= 3; k++) {
            float jh = 1.05f + 0.85f * (1.0f - fabsf((float)k) / 3.5f), ju = (float)k * 0.34f;
            float w = 0.045f;
            float jet = cover(fabsf(du - ju) - w, ppu) * smooth(jh + 0.1f, jh - 0.25f, h) * (h > 0.5f);
            if (jet > 0.0f) {
                float n = noise(u * 10.0f, h * 6.0f, 97);
                c = cmix(c, cmix(rgbc(208, 232, 246), rgbc(255, 255, 255), n), jet * (1.0f - *a) / maxf(1.0f - *a + jet * (1.0f - *a), 1e-3f));
                *a = *a + (1.0f - *a) * jet;
            }
        }
        float mist = smooth(0.62f, 0.4f, sqrtf(du * du * 0.6f + (h - 1.7f) * (h - 1.7f) * 2.0f) * (0.8f + 0.4f * noise(u * 4.0f, h * 4.0f, 98)));
        if (*a < 1.0f && mist > 0.0f) { c = cmix(c, rgbc(240, 248, 252), (1.0f - *a) * mist / maxf(*a + (1.0f - *a) * mist, 1e-3f)); *a += (1.0f - *a) * mist * 0.7f; }
        if (fabsf(du) < 1.5f && h < 0.68f) { float rim = cover(fabsf(h - 0.6f) - 0.06f, ppu); c = cmix(c, rgbc(214, 210, 202), rim * (1.0f - *a) / maxf(*a + (1.0f - *a) * rim, 1e-3f)); *a += (1.0f - *a) * rim; }
        if (*a > 0.98f) return c;
        col_t back = rgbc(0, 0, 0);
        float ba = 0.0f;
        col_t hedge = trees(u, h, 0.72f, rgbc(70, 136, 70), ppu, &ta);
        if (ta > 0.0f) { back = hedge; ba = ta; }
        if (ba < 1.0f) {
            float ab = fabsf(du), body = box_sd(u, h, 3.6f, 14.4f, 0.5f, 1.95f), mid = box_sd(u, h, 7.7f, 10.3f, 0.5f, 2.45f);
            float dome = sqrtf(du * du / (0.95f * 0.95f) + (h - 2.45f) * (h - 2.45f) / (0.8f * 0.8f)) - 1.0f;
            float bsd = minf(minf(body, mid), maxf(dome * 0.8f, 2.45f - h));
            float ba2 = cover(bsd, ppu);
            if (ba2 > 0.0f) {
                col_t bc = rgbc(230, 222, 204);
                if (h > 2.45f) bc = cmul(rgbc(150, 160, 166), 0.85f + 0.3f * clamp01((0.3f - du) * 0.6f));
                else if (h < 1.85f || ab < 1.2f) {
                    float wu = fract(u * 2.4f), wv = fract(h * 2.6f);
                    if (wu > 0.3f && wu < 0.7f && wv > 0.25f && wv < 0.7f && h < 2.3f) bc = rgbc(112, 132, 156);
                }
                if (fabsf(h - 1.95f) < 0.04f && ab > 1.3f) bc = rgbc(196, 188, 172);
                back = cmix(back, bc, ba2 * (1.0f - ba) / maxf(ba + (1.0f - ba) * ba2, 1e-3f));
                ba += (1.0f - ba) * ba2;
            }
            if (ba < 1.0f && (ab > 5.2f)) {
                col_t t2 = trees(u, h, 1.9f, rgbc(80, 150, 76), ppu, &ta);
                back = cmix(back, t2, ta * (1.0f - ba) / maxf(ba + (1.0f - ba) * ta, 1e-3f));
                ba += (1.0f - ba) * ta;
            }
        }
        c = cmix(back, c, *a / maxf(*a + (1.0f - *a) * ba, 1e-3f));
        *a += (1.0f - *a) * ba;
        return c;
    }
    if (wid == 1) {                                                          /* 동: 벚나무 */
        float trunk = fract(u / 2.3f) * 2.3f - 1.15f;
        col_t t = trees(u, h, 2.2f + 0.3f * noise(u * 0.5f, 1.0f, 99), rgbc(248, 184, 206), ppu, &ta);
        float blossom = noise(u * 12.0f, h * 12.0f, 100);
        t = cmix(t, rgbc(255, 240, 246), smooth(0.6f, 0.8f, blossom) * 0.7f);
        if (h < 1.25f && ta > 0.0f) { float tr = cover(fabsf(trunk) - 0.08f, ppu); t = cmix(cmul(rgbc(108, 160, 92), 0.9f + 0.2f * blossom), rgbc(96, 66, 52), tr); }
        *a = ta;
        return t;
    }
    if (wid == 2) {                                                          /* 남: 캠퍼스 건물과 나무 */
        float ba;
        col_t t = trees(u, h, 1.05f, rgbc(84, 150, 80), ppu, &ta);
        if (ta >= 0.99f) { *a = 1.0f; return t; }
        col_t b = campus(u, (h - 0.5f) * 0.9f + 0.05f, 0, ppu, &ba);
        if (h - 0.5f < 0.45f) ba = 1.0f, b = cmul(rgbc(184, 102, 82), 0.95f);
        *a = ta + (1.0f - ta) * ba;
        return cmix(b, t, ta / maxf(*a, 1e-3f));
    }
    col_t t = trees(u, h, 2.0f + 0.5f * noise(u * 0.4f, 2.0f, 101), rgbc(62, 128, 72), ppu, &ta);   /* 서: 짙은 숲 */
    *a = ta;
    return t;
}

static col_t wall_b(const face_t *f, float *alpha)
{
    float u = f->u, h = f->h, ppu = f->ppu, a = 1.0f;
    col_t c;
    if (f->wid < 4) {
        if (h < 0.14f) c = cmul(rgbc(206, 200, 192), 0.95f + 0.1f * noise(u * 4.0f, 1.0f, 102));   /* 연못가 돌 */
        else c = plaza_far(f->wid, u, h, ppu, &a);
        /* 안전 난간: 한 칸마다 기둥, 가로대 둘 */
        float post = fabsf(u - roundf(u)) - 0.045f, rail = minf(fabsf(h - 0.98f) - 0.04f, fabsf(h - 0.58f) - 0.022f);
        float r = cover(minf(maxf(post, h - 1.02f), maxf(rail, 0.14f - h)), ppu);
        if (r > 0.0f) {
            col_t m = cmul(rgbc(64, 80, 88), 1.0f + 0.5f * cover(fabsf(h - 1.0f) - 0.012f, ppu));
            c = cmix(c, m, r / maxf(a + (1.0f - a) * r, 1e-3f) * (a < 1.0f ? 1.0f : 1.0f));
            a += (1.0f - a) * r;
            if (a > 0.0f) c = cmix(c, m, r);
        }
        *alpha = a;
        return c;
    }
    /* 상자: 화단을 두른 깃발 기둥. 붉은 깃발에 KNU */
    int pid = f->wid - 4;
    *alpha = 1.0f;
    if (h < 0.95f) {
        c = cmul(rgbc(210, 204, 196), 0.92f + 0.12f * noise(u * 5.0f, h * 5.0f, 103));
        return cmix(c, rgbc(232, 228, 222), cover(fabsf(h - 0.9f) - 0.05f, ppu));
    }
    if (h < 1.3f) {
        float fl = hash2((int)(u * 9.0f), (int)(h * 9.0f) + pid * 31);
        float fu = fract(u * 9.0f) - 0.5f, fv = fract(h * 9.0f) - 0.5f, dot = sqrtf(fu * fu + fv * fv);
        static const col_t fc[4] = { { 250, 90, 110 }, { 255, 210, 70 }, { 250, 250, 250 }, { 170, 120, 230 } };
        col_t g = cmul(rgbc(70, 140, 66), 0.8f + 0.4f * noise(u * 8.0f, h * 8.0f, 104));
        return fl > 0.45f ? cmix(g, fc[(int)(fl * 7.0f) & 3], cover(dot - 0.32f, ppu / 9.0f)) : g;
    }
    c = cmul(rgbc(232, 232, 228), 0.95f + 0.05f * noise(u * 2.0f, h * 2.0f, 105));
    if (h > 5.7f) return cmix(c, KNU_GRAY, cover(5.72f - h, ppu));
    float bs = box_sd(u, h, 0.5f, 1.5f, 2.9f, 5.35f);
    if (bs < 0.05f) {
        col_t r = cmul(KNU_RED, 0.96f + 0.08f * noise(u * 2.0f, h * 2.0f, 106));
        float t = tx_mid(TX_KNU, u, h, 1.0f, 5.05f, 0.5f) + tx_mid(pid == 1 || pid == 2 ? TX_ILCHEONG : TX_UNIV, u, h, 1.0f, 4.35f, pid == 1 || pid == 2 ? 0.26f : 0.17f);
        r = cmix(r, rgbc(255, 255, 255), clamp01(t));
        c = cmix(c, r, cover(bs, ppu));
    }
    return cmix(c, KNU_GRAY, cover(fabsf(h - 1.3f) - 0.03f, ppu) * 0.6f);
}

/* ---- 밤의 실습실 ---- */
static col_t wall_c(const face_t *f)
{
    float u = f->u, h = f->h, ppu = f->ppu;
    if (f->wid >= 4) {                                                       /* 서버 랙 */
        if (u < 0.07f || u > 1.93f || h > 5.65f || h < 0.25f) return rgbc(126, 134, 156);
        float uv = (h - 0.25f) / 0.27f, row = floorf(uv), lv = uv - row;
        int id = (int)row * 7 + (f->wid - 4) * 131;
        col_t c = cmul(rgbc(72, 78, 98), 0.9f + 0.2f * hash2(id, 107));
        c = cmix(c, rgbc(36, 40, 54), cover(minf(lv, 1.0f - lv) * 0.27f - 0.012f, ppu));
        for (int k = 0; k < 4; k++) {
            float lu = 0.2f + 0.1f * (float)k;
            if (hash2(id + k, 109) < 0.35f) continue;
            float lr = sqrtf((u - lu) * (u - lu) + (lv - 0.5f) * (lv - 0.5f) * 0.0729f);
            static const col_t led[3] = { { 90, 255, 160 }, { 90, 220, 255 }, { 255, 190, 70 } };
            c = cmix(c, led[(int)(hash2(id + k, 110) * 2.99f)], cover(lr - 0.022f, ppu));
        }
        c = cmix(c, rgbc(110, 118, 140), cover(fabsf(u - 1.55f) - 0.18f, ppu) * cover(fabsf(lv - 0.5f) * 0.27f - 0.05f, ppu) * 0.6f);
        return c;
    }
    col_t c = wall_plain(f, rgbc(124, 136, 164), rgbc(84, 92, 116), rgbc(70, 76, 96));
    c = cmix(c, rgbc(150, 240, 255), cover(fabsf(h - 5.1f) - 0.035f, ppu));     /* 하늘색 띠 등 */
    c = cmix(c, rgbc(150, 200, 230), 0.25f * smooth(0.5f, 0.0f, fabsf(h - 5.1f)));
    if (f->wid == 0) {                                                       /* 앞: 모니터 벽(안은 arena_screen) */
        c = cmix(c, rgbc(22, 24, 34), cover(box_sd(u, h, 4.85f, 13.15f, 1.15f, 4.85f), ppu));
        c = cmix(c, rgbc(14, 20, 40), cover(box_sd(u, h, 5.0f, 13.0f, 1.3f, 4.7f), ppu));
    } else if (f->wid == 1) {                                                /* 동: 창 밖의 밤 캠퍼스 */
        float g = east_glass(u, h, 1.0f / ppu);
        if (g > 0.0f) {
            float a, y = h - 2.0f;
            col_t out = cmix(rgbc(30, 44, 92), rgbc(12, 18, 46), clamp01(y / 3.0f));
            float sx = fract(u * 6.0f), sy = fract(h * 6.0f);
            if (hash2((int)(u * 6.0f), (int)(h * 6.0f)) > 0.86f) out = cmix(out, rgbc(255, 255, 230), cover(sqrtf((sx - 0.5f) * (sx - 0.5f) + (sy - 0.5f) * (sy - 0.5f)) / 6.0f - 0.012f, ppu));
            float mr = sqrtf((u - 13.4f) * (u - 13.4f) + (h - 4.3f) * (h - 4.3f));
            out = cmix(out, rgbc(80, 96, 150), 0.5f * smooth(0.9f, 0.3f, mr));
            out = cmix(out, rgbc(255, 248, 220), cover(mr - 0.3f, ppu));
            col_t cp = campus(u, y + 0.3f, 1, ppu, &a);
            out = cmix(out, cp, a);
            c = cmix(c, cmix(out, rgbc(70, 90, 130), 0.1f), g);
        }
        c = cmix(c, rgbc(170, 178, 196), cover(box_sd(u, h, 2.0f, 16.0f, 1.38f, 1.5f), ppu));
    } else if (f->wid == 2) {                                                /* 뒤: 화이트보드(실습 판서), 문과 팻말 */
        float ws = box_sd(u, h, 4.0f, 12.0f, 1.4f, 3.8f);
        if (ws < 0.1f) {
            col_t w = cmix(rgbc(240, 242, 246), rgbc(30, 70, 200), clamp01(tx_at(TX_LAB, u, h, 4.4f, 3.6f, 0.52f)));
            w = cmix(w, rgbc(200, 40, 50), clamp01(tx_at(TX_MAKE, u, h, 4.45f, 2.8f, 0.42f)));
            w = cmix(w, rgbc(30, 120, 70), clamp01(tx_at(TX_CODE1, u, h, 4.45f, 2.2f, 0.36f)));
            c = cmix(c, cmix(rgbc(186, 190, 198), w, cover(ws + 0.06f, ppu)), cover(ws, ppu));
        }
        float ds = box_sd(u, h, 13.2f, 15.2f, 0.0f, 3.2f);
        if (ds < 0.1f) {
            col_t d = cmul(rgbc(176, 182, 196), 0.95f + 0.06f * noise(u * 4.0f, h * 1.0f, 111));
            d = cmix(d, rgbc(90, 96, 110), cover(box_sd(u, h, 13.4f, 13.55f, 1.4f, 1.55f), ppu));
            c = cmix(c, cmix(rgbc(90, 96, 110), d, cover(ds + 0.06f, ppu)), cover(ds, ppu));
        }
        float ps = box_sd(u, h, 12.9f, 15.5f, 3.35f, 3.8f);
        if (ps < 0.05f) c = cmix(c, cmix(KNU_RED, rgbc(255, 255, 255), clamp01(tx_mid(TX_DOOR, u, h, 14.2f, 3.73f, 0.32f))), cover(ps, ppu));
    } else {                                                                 /* 서: 벽을 따라 놓인 책상과 모니터, KNU 포스터 */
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
        float ps = box_sd(u, h, 8.2f, 9.8f, 2.6f, 4.5f);
        if (ps < 0.05f) {
            col_t p = cmix(KNU_RED, rgbc(255, 255, 255), clamp01(tx_mid(TX_KNU, u, h, 9.0f, 4.25f, 0.55f) + tx_mid(TX_UNIV, u, h, 9.0f, 3.5f, 0.22f)));
            c = cmix(c, p, cover(ps, ppu));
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
        float vis = expf(-d * FOG_K), shade = (side ? (arena_look == 3 ? 0.8f : 0.86f) : 1.0f) * lamp(x);
        for (int y = y0; y < y1; y++) {
            float v = clamp01(((float)y + 0.5f - yt) / (yb - yt)), a = 1.0f;
            float cov = minf(minf((float)(y + 1) - yt, yb - (float)y), 1.0f);
            f.h = (1.0f - v) * WALL_H;
            col_t c = arena_look == 1 ? (f.wid >= 4 ? ((f.wid == 4 || f.wid == 7) ? bookshelf(f.u, f.h, f.ppu) : lockers(f.u, f.h, f.ppu, f.wid == 5 ? rgbc(198, 204, 212) : rgbc(230, 218, 184))) : wall_a(&f))
                    : arena_look == 2 ? wall_b(&f, &a) : wall_c(&f);
            if (a > 0.0f) px_mix(im, x, y, cmix(FOG, cmul(c, shade), vis), cov * a);
        }
    }
}

/* ---- 큰 화면의 초파리 뇌(강의실의 빔 프로젝터 화면, 실습실의 모니터 벽) ---- */
/* 배경은 눈이 멈춰 있으면 적어 둔 것을 다시 쓰므로, 화면의 안은 매 장 그 위에 따로 칠한다. 뇌 표시(왼쪽 위)와 같은
 * 값(집단별 반응 brain_rate, 자극 brain_stim)을 쓴다: 왼쪽은 뇌의 꼴에 집단마다 점 하나(반응이 셀수록 크고 밝다),
 * 오른쪽은 집단마다 막대 하나와 뛰어오르는 기준의 점선 */
typedef struct {
    image_t *im;
    float px, py, dx, dy, u0, u1, h0, h1, takeoff;
    const float *rate, *stim;
    int dark, tick;
} scr_job_t;

static col_t brain_screen(const scr_job_t *s, float lu, float lh, float W, float H, float ppu)
{
    int dark = s->dark;
    col_t bg = dark ? rgbc(12, 18, 40) : rgbc(250, 250, 246), c = bg;
    col_t base = dark ? rgbc(34, 50, 92) : rgbc(226, 230, 238), hot = dark ? rgbc(120, 240, 255) : KNU_RED, hot2 = dark ? rgbc(255, 255, 255) : rgbc(250, 190, 40);
    if (lh < 0.5f) {                                                         /* 제목 띠 */
        c = dark ? rgbc(24, 38, 76) : KNU_RED;
        return cmix(c, dark ? rgbc(150, 240, 255) : rgbc(255, 255, 255), clamp01(tx_at(TX_BRAIN, lu, -lh, 0.25f, -0.1f, 0.32f)));
    }
    float bx0 = 0.25f, bx1 = W * 0.42f, by0 = 0.7f, by1 = H - 0.25f, bcx = (bx0 + bx1) * 0.5f, bcy = (by0 + by1) * 0.5f;
    float rx = (bx1 - bx0) * 0.5f, ry = (by1 - by0) * 0.5f;
    if (lu < bx1 + 0.1f) {                                                   /* 뇌: 가운데 덩이와 양옆의 시각엽 */
        float e1 = sqrtf((lu - bcx) * (lu - bcx) / (rx * 0.42f * rx * 0.42f) + (lh - bcy) * (lh - bcy) / (ry * 0.85f * ry * 0.85f));
        float e2 = sqrtf((lu - bcx) * (lu - bcx) / (rx * rx) + (lh - bcy - ry * 0.1f) * (lh - bcy - ry * 0.1f) / (ry * 0.5f * ry * 0.5f));
        float in = minf(e1, e2) - 1.0f;
        float ins = cover(in * minf(rx, ry) * 0.5f, ppu);
        c = cmix(c, base, ins);
        c = cmix(c, dark ? rgbc(80, 130, 200) : rgbc(150, 156, 170), cover(fabsf(in * minf(rx, ry) * 0.5f) - 0.02f, ppu));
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
        float bar = cover(fabsf(fu - 0.5f) * slot - slot * 0.32f, ppu) * cover(top - lh, ppu) * (lh <= ay1);
        c = cmix(c, cmix(hot, hot2, clamp01((ay1 - lh) / (ay1 - ay0))), bar);
        float th = ay1 - s->takeoff * (ay1 - ay0);
        c = cmix(c, dark ? rgbc(255, 200, 80) : rgbc(40, 44, 60), cover(fabsf(lh - th) - 0.015f, ppu) * (fract(lu * 3.0f) < 0.6f) * 0.8f);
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

static void arena_screen(image_t *im, const boss_snap_t *b, const boss_view_t *v, float px, float py, float dx, float dy)
{
    if (arena_look != 1 && arena_look != 3) return;
    scr_job_t s = { im, px, py, dx, dy, 9.3f, 12.9f, 1.6f, 4.4f, v->takeoff > 0.0f ? v->takeoff : 0.6f, v->brain_rate, v->brain_stim, 0, b->tick };
    if (arena_look == 3) { s.u0 = 5.0f; s.u1 = 13.0f; s.h0 = 1.3f; s.h1 = 4.7f; s.dark = 1; }
    par_for(VW, 16, screen_cols, &s);
}

static void arena_set_look(void)
{
    static int done;
    if (!done) {
        const char *e = getenv("SSP_ARENA_LOOK");
        arena_look = !e ? 0 : (e[0] == 'a' ? 1 : (e[0] == 'b' ? 2 : (e[0] == 'c' ? 3 : 0)));
        if (arena_look) tx_make();
        done = 1;
    }
    if (arena_look == 1)      { FOG = rgbc(226, 222, 212); fog_k = 0.03f;  lamp_a = 1.04f; lamp_k = 0.1f; }
    else if (arena_look == 2) { FOG = rgbc(198, 220, 238); fog_k = 0.028f; lamp_a = 1.02f; lamp_k = 0.06f; }
    else if (arena_look == 3) { FOG = rgbc(24, 30, 56);    fog_k = 0.035f; lamp_a = 1.08f; lamp_k = 0.18f; }
}
