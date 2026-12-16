/* art_grid.h : 글자로 찍는 그림의 격자 (art.c와 배경 장면들이 같이 쓴다)
 *
 * 화면을 작은 글자 칸(가로 400, 세로 134)으로 나누고, 칸마다 색과 밝기와 깊이를 적는다. 다 적은 뒤에 art.c가 칸마다
 * 밝기에 맞는 글자를 그 색으로 찍는다. 배경 장면(art_forest.c, art_room.c, art_aurora.c)은 격자만 채우고 그림에는
 * 손대지 않는다.
 *
 * 자리는 "화면을 가로 960, 세로 536으로 본 단위"로 센다. 글자 칸 하나가 가로 2.4, 세로 4.0이라서 이 단위로 그린 원은
 * 화면에서도 둥글다. 칸 (c, r)의 가운데는 (ART_X(c), ART_Y(r))다. */
#ifndef SSP_ART_GRID_H
#define SSP_ART_GRID_H

#include <math.h>
#include <stdint.h>

#define ART_COLS 400
#define ART_ROWS 134
#define ART_W    960.0f
#define ART_H    536.0f
#define ART_FAR  (-1e9f)             /* 가장 먼 깊이. 배경은 이 깊이와 ART_BACK 사이에 둔다 */
#define ART_BACK (-1e6f)             /* 배경의 가장 가까운 깊이. 시프봇과 초파리는 이보다 가깝다 */
#define ART_X(c) (((float)(c) + 0.5f) * (ART_W / ART_COLS))
#define ART_Y(r) (((float)(r) + 0.5f) * (ART_H / ART_ROWS))

typedef struct { float r, g, b, lum, z; } art_cell_t;   /* 색(0~255), 밝기(0~1), 깊이(클수록 가깝다) */
extern art_cell_t art_grid[ART_ROWS][ART_COLS];

static inline float art_clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
static inline float art_smooth(float a, float b, float v) { float t = art_clamp01((v - a) / (b - a)); return t * t * (3.0f - 2.0f * t); }
static inline float art_mix(float a, float b, float t) { return a + (b - a) * t; }

/* 수 둘을 고르게 섞은 0~1의 값 */
static inline float art_hash2(int a, int b)
{
    uint32_t h = (uint32_t)a * 374761393u + (uint32_t)b * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 0xffffu) / 65535.0f;
}

/* 부드럽게 이어지는 0~1의 무늬. 격자점마다 art_hash2의 값을 두고 그 사이를 매끄럽게 잇는다 */
float art_noise(float x, float y);
/* art_noise를 촘촘하게 바꿔 가며 oct번 겹친 것(0~1). 구름이나 안개 같은 얼룩 */
float art_cloud(float x, float y, int oct);

/* 칸 하나를 칠한다. z가 더 가깝거나 같은 것이 남는다 */
static inline void art_put(int col, int row, float z, float r, float g, float b, float lum)
{
    if (col < 0 || row < 0 || col >= ART_COLS || row >= ART_ROWS) return;
    art_cell_t *c = &art_grid[row][col];
    if (z < c->z) return;
    *c = (art_cell_t){ r, g, b, lum, z };
}

/* 단위 좌표의 점이 든 칸을 칠한다 */
static inline void art_put_at(float x, float y, float z, float r, float g, float b, float lum)
{
    art_put((int)floorf(x * (ART_COLS / ART_W)), (int)floorf(y * (ART_ROWS / ART_H)), z, r, g, b, lum);
}

/* 이미 칠한 칸에 빛을 더한다(색을 섞고 밝기를 올린다). 깊이는 그대로 둔다. 불빛, 햇살, 반짝임에 쓴다 */
static inline void art_glow(int col, int row, float r, float g, float b, float add)
{
    if (col < 0 || row < 0 || col >= ART_COLS || row >= ART_ROWS || add <= 0.0f) return;
    art_cell_t *c = &art_grid[row][col];
    float t = add / (c->lum + add);
    c->r += (r - c->r) * t;
    c->g += (g - c->g) * t;
    c->b += (b - c->b) * t;
    c->lum = art_clamp01(c->lum + add);
}

/* ---- 글자 찍기 (art.c). 보스전의 등장 컷(boss/boss_intro_hd.c)도 같은 글자와 같은 찍는 법을 쓴다 ---- */
/* 밝기의 단계마다 글자 하나. 0번(빈칸)이 가장 어둡고 뒤로 갈수록 획이 많다 */
#define ART_RAMP   " .':-~=+*xo%#8@"
#define ART_LEVELS 15
/* 단계마다 글자의 모양(픽셀마다 덮는 정도 0~255). 한글 한 글자의 칸 크기(cell)가 바뀔 때만 다시 만든다 */
typedef struct { float cell; int w, h; uint8_t *a[ART_LEVELS]; } art_glyphs_t;
int art_glyphs_build(art_glyphs_t *g, float cell);         /* 실패하면 0 */
/* 단계 i의 글자를 글자 칸의 가운데 (cx, cy)에 색 (r, g, b)로 찍는다. 그림의 픽셀 줄 y_lo부터 y_hi 앞까지만 건드린다
 * (여러 스레드가 줄을 나눠 그린다). 가장자리의 섞임은 세 단계로 묶는다(Sixel로 보내는 색이 적어진다) */
struct image;
void art_glyph_put(struct image *im, const art_glyphs_t *g, int i, float cx, float cy, int r, int gr, int b, int y_lo, int y_hi);
/* 색을 16단계마다 하나로 묶는다. 칸마다 색이 조금씩 다른 글자 그림을 그대로 보내면 Sixel의 색 번호가 띠마다 아주
 * 많아진다(보낼 양은 띠마다 쓰인 색의 수에 비례한다). 묶어도 눈으로는 차이가 거의 없다 */
static inline uint8_t art_q16(float v) { int i = (int)(v > 255.0f ? 255.0f : (v < 0.0f ? 0.0f : v)); return (uint8_t)((i & ~15) | 8); }

/* 배경 장면이 알려 주는 것: 시프봇이 설 자리(발밑 가운데)와 초파리가 도는 자리. 단위 좌표다 */
typedef struct {
    float bot_x, bot_y;              /* 시프봇의 발밑 가운데 */
    float fly_x, fly_y, fly_r;       /* 초파리가 도는 가운데와 반지름 */
    float fly_size;                  /* 초파리의 크기(몸길이쯤). 0이면 기본값 */
} art_stage_t;

/* 배경 장면들. 격자 전체를 채우고 st를 채운다. t는 그 화면이 뜬 뒤 흐른 초다. 움직임은 모두 t의 식이라 상태가 없다
 *   art_bg_forest  안개 낀 숲에 비쳐 드는 햇살 (입장 화면)
 *   art_bg_room    눈 오는 밤의 따뜻한 방 (로비)
 *   art_bg_aurora  언 호수 위의 오로라 (지난 랭킹, 랭킹) */
void art_bg_forest(double t, art_stage_t *st);
void art_bg_room(double t, art_stage_t *st);
void art_bg_aurora(double t, art_stage_t *st);

#endif
