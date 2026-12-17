/* 판정 화면(픽셀 그림). 글자 칸으로 보낼 때는 screen_result(core/default_screens.c)가 그린다(그쪽은 그대로다).
 *
 * 그림을 288x160칸 격자로 본다(ui/arcade.h).
 *   위       결과 한 마디(이겼어요! / 아쉬워요... / 관전자는 결과)를 가장 크게, 그 밑에 스테이지와 라운드, 그 밑에
 *            부활!, 아슬아슬!, N연승! 딱지
 *   가운데   참가자마다 그 사람 색의 단상(높이 = 점수). 단상 위에 순위와 사람 그림, 1등은 왕관, 진 사람은 큰 X.
 *            단상에 점수, 이름, 통과(또는 부활!) 도장. 사람 그림 옆에 보너스 "+N". 단상 밑에 남은 기회(하트).
 *            초파리 점수 높이에 가로 점선과 악역 깃발 "초파리 N점", "이 선을 넘으면 통과"
 *   왼쪽 아래  시프봇(이기면 왕관, 지면 시무룩)과 말풍선: 점수 차이, 다음에 가는 곳(부활전, 보스전, 관전)
 *   왼쪽 위  내 보너스 영수증(항목마다 한 줄, 밑에 랭킹에 더하는 합계)
 * 움직임은 screen_result와 같은 때를 쓴다: 점수를 0부터 세며 단상이 자라고(0.6초), 0.65초에 결과와 X와 도장,
 * 0.95초에 딱지, 1.1초부터 보너스 줄이 하나씩. 2초부터는 움직이는 것이 없다(색종이와 전구도 멈춘다).
 *
 * 바탕 넷(팀장 결정 12/17): 하늘 무대와 색종이, 비스듬한 평행 줄무늬와 깃발 줄, 무대 커튼과 위에서 내려오는 조명,
 * 하늘과 전구 테두리. 한 판(미니게임 네 라운드)에 한 번씩, 판마다 다른 순서로 나온다(art_result_bg). 진 판은 색을
 * 가라앉히고 색종이, 깃발, 켜진 전구를 뺀다. 한 점에서 사방으로 퍼지는 무늬(햇살)는 쓰지 않는다. */
#include "ui/arcade.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define V_DESIGN 3.0
#define V_COUNT  0.6
#define V_SLAM   0.65
#define V_TAGS   0.95
#define V_LINES  1.1
#define V_GAP    0.18
#define V_STILL  2.0
#define CLOSE_WIN 3              /* 이만큼 이하의 점수 차로 이기면 "아슬아슬!"(screen_result와 같다) */

static const rgb_t INK = { 0x1c, 0x16, 0x30 }, PAPER = { 0xff, 0xff, 0xff }, ACC = { 0xff, 0xd8, 0x2a }, ACC2 = { 0xff, 0x7c, 0x1c },
                   GOOD = { 0x2e, 0xc2, 0x4e }, BAD = { 0xf0, 0x2c, 0x44 }, FLY_DARK = { 0x4a, 0x16, 0x5c }, FLY_HI = { 0xff, 0xa6, 0xb8 },
                   PANEL = { 0x26, 0x2a, 0x6a }, BEZEL = { 0x3a, 0x40, 0x96 };

/* 매끈한 글자의 크기(격자 칸). TS는 1440x804에서 35픽셀, TS_T는 32픽셀 */
#define TS   7.0f
#define TS_T 6.5f

static pf_ink_t ink_num(rgb_t top, rgb_t bot, rgb_t line) { return (pf_ink_t){ top, bot, line, INK, 1, 1 }; }
static tx_ink_t tink(rgb_t c) { return (tx_ink_t){ c, INK, 1, 0, 0 }; }
static rgb_t lighten(rgb_t c, float k) { return hd_mix(c, PAPER, k); }
static rgb_t darken(rgb_t c, float k) { return hd_mix(c, (rgb_t){ 0, 0, 0 }, k); }
static int round_i(double v) { return (int)(v < 0.0 ? v - 0.5 : v + 0.5); }
static double clamp01(double v) { return v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v); }
static double ease_out(double k) { k = clamp01(k); return 1.0 - (1.0 - k) * (1.0 - k); }

/* ---- 바탕의 차례 ---- */
uint32_t art_result_key(const char *title, const char *const *names, int n)
{
    uint32_t h = 2166136261u;                              /* FNV-1a */
    for (const char *s = title ? title : ""; *s; s++) { h ^= (uint8_t)*s; h *= 16777619u; }
    for (int i = 0; i < n; i++) {
        h ^= 0xffu; h *= 16777619u;                          /* 이름 사이의 구분 */
        for (const char *s = names[i] ? names[i] : ""; *s; s++) { h ^= (uint8_t)*s; h *= 16777619u; }
    }
    return h;
}

int art_result_bg(uint32_t key, int round)
{
    if (round < 1) round = 1;
    int block = (round - 1) / ART_RESULT_BGS, pos = (round - 1) % ART_RESULT_BGS;
    /* 네 라운드마다 차례 하나: 열쇠와 묶음 번호를 섞은 수로 24가지 가운데 하나를 고른다(레머 부호) */
    uint32_t h = key ^ (uint32_t)(block + 1) * 0x9e3779b9u;
    h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; h ^= h >> 16;
    int code = (int)(h % 24u), left[ART_RESULT_BGS] = { 0, 1, 2, 3 }, n = ART_RESULT_BGS, pick = 0;
    for (int i = 0, f = 6; i <= pos; i++) {                  /* f = (n - 1)! */
        int k = code / f;
        code %= f;
        pick = left[k];
        for (int j = k; j < n - 1; j++) left[j] = left[j + 1];
        n--;
        if (n > 1) f /= n;
    }
    return pick;
}

/* ---- 바탕 넷 ---- */
static void bg_sky(px_t *p, int won, int confetti, double at)
{
    static const rgb_t sky[3] = { { 0x4c, 0xbe, 0xf8 }, { 0x64, 0xc8, 0xfc }, { 0x7e, 0xd2, 0xff } };
    static const rgb_t dull[3] = { { 0x6a, 0x7c, 0xa0 }, { 0x76, 0x88, 0xab }, { 0x82, 0x94, 0xb6 } };
    int x0, y0, w, h;
    px_bounds(p, &x0, &y0, &w, &h);
    px_bands(p, x0, y0, w, h, won ? sky : dull, 3);
    if (!confetti) return;
    rgb_t white = won ? PAPER : (rgb_t){ 0xd8, 0xde, 0xe8 }, shade = won ? (rgb_t){ 0xc8, 0xe6, 0xfa } : (rgb_t){ 0xa8, 0xb4, 0xc8 };
    rgb_t line = won ? (rgb_t){ 0x9a, 0xcf, 0xef } : (rgb_t){ 0x9a, 0xa6, 0xbc };
    px_cloud(p, 6, 40, 40, white, shade, line);
    px_cloud(p, 236, 22, 46, white, shade, line);
    px_cloud(p, 196, 96, 30, white, shade, line);
    px_cloud(p, 16, 104, 28, white, shade, line);
    if (won) {
        const rgb_t cols[5] = { ACC, ARCADE_SEAT[0], ARCADE_SEAT[1], ARCADE_SEAT[2], PAPER };
        px_confetti(p, x0, y0, w, h, 140, cols, 5, 7u, at);
    }
}

static void bg_stripes(px_t *p, int won)
{
    int x0, y0, w, h;
    px_bounds(p, &x0, &y0, &w, &h);
    /* 두 색의 밝기를 가깝게 두어 작은 글자 뒤가 어지럽지 않게 한다 */
    rgb_t a = won ? (rgb_t){ 0xff, 0xd6, 0x4a } : (rgb_t){ 0x7a, 0x8c, 0xae }, b = won ? (rgb_t){ 0xff, 0xe2, 0x70 } : (rgb_t){ 0x82, 0x94, 0xb6 };
    px_stripes(p, x0, y0, w, h, a, b, 8);
    if (!won) return;
    const rgb_t fc[5] = { ARCADE_SEAT[0], ACC2, ARCADE_SEAT[1], PAPER, ARCADE_SEAT[2] };
    for (int side = 0; side < 2; side++) {                 /* 위 양쪽에 늘어진 줄과 삼각 깃발 */
        int xa = side ? 186 : -4, xb = side ? 292 : 102;
        for (int x = xa; x <= xb; x++) {
            float t = (float)(x - xa) / (float)(xb - xa);
            int y = 2 + (int)(16.0f * 4.0f * t * (1.0f - t));
            px_dot(p, x, y, INK);
            if ((x - xa) % 9 == 4 && x > xa + 2 && x < xb - 2) {
                rgb_t c = fc[((x - xa) / 9 + side) % 5];
                for (int j = 0; j < 8; j++)
                    for (int i = -3 + j / 2; i <= 3 - j / 2; i++) px_dot(p, x + i, y + 1 + j, (i == -3 + j / 2 || i == 3 - j / 2) ? INK : c);
            }
        }
    }
}

static void bg_stage(px_t *p, int won)
{
    int x0, y0, w, h;
    px_bounds(p, &x0, &y0, &w, &h);
    rgb_t wall = won ? (rgb_t){ 0x2c, 0x1a, 0x4a } : (rgb_t){ 0x24, 0x22, 0x36 }, wall2 = won ? (rgb_t){ 0x34, 0x20, 0x56 } : (rgb_t){ 0x2a, 0x28, 0x3e };
    for (int x = x0; x < x0 + w; x++) px_rect(p, x, y0, 1, h, ((x + 400) / 12) % 2 ? wall : wall2);   /* 세로 판자벽 */
    rgb_t wood = won ? (rgb_t){ 0xa8, 0x62, 0x34 } : (rgb_t){ 0x6a, 0x58, 0x50 };
    px_rect(p, x0, 147, w, y0 + h - 147, wood);
    for (int x = x0; x < x0 + w; x += 11) px_rect(p, x, 147, 1, y0 + h - 147, darken(wood, 0.3f));
    px_rect(p, x0, 147, w, 1, lighten(wood, 0.3f));
    /* 조명: 위에서 곧게 내려오는 기둥(제 자리마다 따로, 한 점으로 모이지 않는다)과 바닥의 빛 웅덩이. 진 판은 가운데 하나만 흐리게 */
    rgb_t light = won ? (rgb_t){ 0xff, 0xe8, 0x8c } : (rgb_t){ 0x9c, 0xae, 0xd0 };
    static const int beams[3] = { 79, 129, 179 };
    for (int b = 0; b < (won ? 3 : 1); b++) {
        int bx = won ? beams[b] : 129;
        for (int y = 10; y < 147; y++) {
            int hw = 5 + (y - 10) * 14 / 137;
            px_blend(p, bx - hw + 1, y, 2 * hw - 1, 1, light, won ? 0.40f : 0.22f);
            px_blend(p, bx - hw, y, 1, 1, light, won ? 0.2f : 0.11f);
            px_blend(p, bx + hw, y, 1, 1, light, won ? 0.2f : 0.11f);
        }
        for (int j = -3; j <= 3; j++) px_blend(p, bx - 26 + abs(j) * 3, 150 + j, 53 - abs(j) * 6, 1, light, won ? 0.35f : 0.2f);
        px_disc(p, bx, 8, 4, darken(light, 0.2f), INK);
    }
    /* 커튼: 양옆(주름)과 위 휘장 */
    rgb_t cur = won ? (rgb_t){ 0xc8, 0x22, 0x3a } : (rgb_t){ 0x6a, 0x2c, 0x3a };
    for (int side = 0; side < 2; side++)
        for (int i = 0; i < 26; i++) {
            int x = side ? PX_GW - 26 + i : i - 4, k = i % 6;
            rgb_t c = k < 2 ? lighten(cur, 0.25f) : (k < 4 ? cur : darken(cur, 0.3f));
            int bottom = PX_GH - (side ? (25 - i) : i) / 3;
            px_rect(p, x, y0, 1, bottom - y0, c);
        }
    px_rect(p, x0, y0, w, 6 - y0, cur);
    for (int x = x0; x < x0 + w; x += 12) px_disc(p, x + 6, 6, 5, cur, darken(cur, 0.4f));
    px_rect(p, x0, 1, w, 1, (rgb_t){ 0xf0, 0xb4, 0x30 });
}

static void bg_bulbs(px_t *p, int won, double at)
{
    static const rgb_t sky[3] = { { 0x4c, 0xbe, 0xf8 }, { 0x64, 0xc8, 0xfc }, { 0x7e, 0xd2, 0xff } };
    static const rgb_t dull[3] = { { 0x6a, 0x7c, 0xa0 }, { 0x76, 0x88, 0xab }, { 0x82, 0x94, 0xb6 } };
    int x0, y0, w, h;
    px_bounds(p, &x0, &y0, &w, &h);
    px_bands(p, x0, y0, w, h, won ? sky : dull, 3);
    rgb_t f1 = won ? (rgb_t){ 0x1f, 0x7c, 0xd8 } : (rgb_t){ 0x5a, 0x66, 0x82 }, f2 = won ? (rgb_t){ 0xe8, 0xf6, 0xff } : (rgb_t){ 0xb8, 0xc0, 0xd0 };
    px_checker(p, x0, 147, w, y0 + h - 147, f1, f2, 6);
    px_rect(p, x0, 146, w, 1, INK);
    if (won) {
        const rgb_t cols[5] = { ACC, ARCADE_SEAT[0], ARCADE_SEAT[1], ARCADE_SEAT[2], PAPER };
        px_confetti(p, x0, y0, w, 146 - y0, 90, cols, 5, 11u, at);
    }
    /* 둘레의 전구: 6칸마다. 이긴 판은 하나 걸러 켜지고, 움직이는 동안에는 켜진 자리가 돈다 */
    rgb_t on = { 0xff, 0xf0, 0x7a }, off = won ? (rgb_t){ 0xc8, 0x8c, 0x2c } : (rgb_t){ 0x6c, 0x70, 0x80 };
    px_rect(p, x0, y0, w, 6 - y0, PANEL);
    px_rect(p, x0, 154, w, y0 + h - 154, PANEL);
    px_rect(p, x0, y0, 6 - x0, h, PANEL);
    px_rect(p, PX_GW - 6, y0, x0 + w - (PX_GW - 6), h, PANEL);
    int phase = at >= 0.0 ? (int)(at * 6.0) % 2 : 0, k = 0;
    for (int x = 3; x < PX_GW - 3; x += 6, k++) {
        px_disc(p, x, 2, 1, (won && (k + phase) % 2) ? on : off, INK);
        px_disc(p, x, 157, 1, (won && (k + phase) % 2 == 0) ? on : off, INK);
    }
    for (int y = 8; y < 154; y += 6, k++) {
        px_disc(p, 2, y, 1, (won && (k + phase) % 2) ? on : off, INK);
        px_disc(p, PX_GW - 3, y, 1, (won && (k + phase) % 2 == 0) ? on : off, INK);
    }
}

/* ---- 화면 ---- */
static void bubble(px_t *p, int x, int y, int w, const char *l1, rgb_t c1, const char *l2, rgb_t c2, int tail_x)
{
    int h = l2 && l2[0] ? 22 : 13;
    px_dialog(p, x, y, w, h, NULL, INK, PAPER, INK, tail_x);
    tx_ink_t k1 = tink(c1), k2 = tink(c2);
    tx_c(p, (float)x + (float)w * 0.5f, (float)y + 2.5f, TS_T, l1, &k1);
    if (h > 13) tx_c(p, (float)x + (float)w * 0.5f, (float)y + 11.5f, TS_T, l2, &k2);
}

void art_result(image_t *im, const round_result_t *r, int bg, int round, int n_rounds)
{
    if (!im || !r) return;
    char buf[96];
    int n = r->n < 8 ? r->n : 8, me = r->me >= 0 && r->me < n ? r->me : -1, won = me >= 0 && r->passed[me];
    double te = r->dur > 0.0 && r->dur < V_DESIGN ? r->t * V_DESIGN / r->dur : r->t;
    double at = te < V_STILL ? te : V_STILL;               /* 2초부터는 멈춘다 */
    int calm = me >= 0 && !won;                            /* 진 판의 차분한 색. 관전자에게는 밝은 판 */
    px_t P = px_begin(im), *p = &P;

    switch (bg & 3) {
    case 0: bg_sky(p, !calm, 1, at); break;
    case 1: bg_stripes(p, !calm); break;
    case 2: bg_stage(p, !calm); break;
    default: bg_bulbs(p, !calm, at); break;
    }

    /* 위: 결과 한 마디(픽셀 글자, 0.65초에 뜨고 처음 두 장은 희고 흔들린다)와 스테이지, 라운드. 판 없이 어두운 테와
     * 아래 그림자로 무늬 위에서도 읽히게 한다 */
    const char *head = me < 0 ? "결과" : (won ? "이겼어요!" : "아쉬워요...");
    if (round > 0 && n_rounds > 0) snprintf(buf, sizeof buf, "%s · %d/%d판 끝", r->stage_name ? r->stage_name : "", round, n_rounds);
    else snprintf(buf, sizeof buf, "%s", r->stage_name ? r->stage_name : "");
    if (te >= V_SLAM) {
        int k = (int)((te - V_SLAM) * 20.0), dx = k < 6 && won ? (k % 2 ? 2 : -2) * (6 - k) / 3 : 0;
        pf_ink_t hk = { PAPER, k < 2 ? PAPER : (won ? ACC : lighten(BEZEL, 0.5f)), INK, INK, 1, 2 };
        px_text_c(p, PX_GW / 2 + dx, 5, head, &hk);
    }
    tx_ink_t sk = { PAPER, INK, 1, 1, 1 };
    tx_c(p, (float)(PX_GW / 2), 22.5f, TS, buf, &sk);

    /* 딱지: 부활!, 아슬아슬!, N연승! */
    if (me >= 0 && te >= V_TAGS) {
        const char *tag[3];
        rgb_t tc[3];
        char streak[24];
        int nt = 0, w = 0, margin = round_i((double)r->score[me]) - round_i((double)r->fly_score);
        if (r->revived[me]) { tag[nt] = "부활!"; tc[nt++] = ACC2; }
        if (won && margin <= CLOSE_WIN) { tag[nt] = "아슬아슬!"; tc[nt++] = ACC; }
        if (r->streak[me] >= 2) { snprintf(streak, sizeof streak, "%d연승!", r->streak[me]); tag[nt] = streak; tc[nt++] = (rgb_t){ 0xff, 0x8f, 0xc8 }; }
        for (int i = 0; i < nt; i++) w += px_tag(NULL, 0, 0, 10, TS_T, tag[i], INK, INK, 1) + (i ? 3 : 0);
        int x = PX_GW / 2 - w / 2, jump = (int)((te - V_TAGS) * 20.0) < 2;
        for (int i = 0; i < nt; i++) x += px_tag(p, x, 36 - jump, 10, TS_T, tag[i], jump ? PAPER : tc[i], INK, 1) + 3;
    }

    /* 단상: 높이 = 점수(0부터 세며 자란다) */
    double count = ease_out(V_COUNT > 0.0 ? te / V_COUNT : 1.0);
    float max = r->fly_score;
    for (int i = 0; i < n; i++) if (r->score[i] > max) max = r->score[i];
    if (max <= 0.0f) max = 1.0f;
    int order[8], rank[8];
    for (int i = 0; i < n; i++) order[i] = i;
    for (int i = 1; i < n; i++)
        for (int j = i; j > 0 && r->score[order[j]] > r->score[order[j - 1]]; j--) { int t = order[j]; order[j] = order[j - 1]; order[j - 1] = t; }
    for (int k = 0; k < n; k++) rank[order[k]] = k > 0 && round_i(r->score[order[k]]) == round_i(r->score[order[k - 1]]) ? rank[order[k - 1]] : k + 1;
    /* 높이가 낮으면 숫자와 이름이 들어가지 않는다. 그래서 낮은 쪽에 바닥을 두되, 진 사람(MIN_LOSE) < 초파리 선(MIN_FLY)
     * < 이긴 사람(MIN_WIN)으로 두어 바닥에 걸려도 초파리 선과의 위아래가 승패와 맞게 한다 */
    enum { MIN_LOSE = 28, MIN_FLY = 29, MIN_WIN = 30 };
    const int base = 146, hmax = 50;
    int gap = n <= 3 ? 8 : 4, colw = n <= 3 ? 42 : (168 - (n - 1) * gap) / n;
    int total = n * colw + (n - 1) * gap, x0 = 136 - total / 2;   /* 왼쪽의 시프봇과 말풍선 자리를 비운다 */
    int fly_h = (int)((float)hmax * r->fly_score / max * (float)count);
    if (fly_h < MIN_FLY) fly_h = MIN_FLY;
    int fly_y = base - fly_h;
    for (int x = x0 - 10; x < x0 + total + 8; x += 4) px_rect(p, x, fly_y, 2, 1, BAD);    /* 초파리 선(단상 뒤로) */
    int pw, ph;
    px_sprite_size("person", &pw, &ph);
    double row_bonus_at = V_LINES;
    for (int i = 0; i < n; i++) {
        int x = x0 + i * (colw + gap), hgt = (int)((float)hmax * r->score[i] / max * (float)count);
        int floor_h = r->passed[i] ? MIN_WIN : MIN_LOSE;
        if (hgt < floor_h) hgt = floor_h;
        rgb_t c = ARCADE_SEAT[i % 3];
        if (i == me) px_plate(p, x - 3, base - hgt - 3, colw + 6, hgt + 9, ACC, INK, 0);
        px_plate(p, x, base - hgt, colw, hgt + 6, c, INK, 3);
        if (hgt > base - fly_y) { px_rect(p, x + 1, fly_y, 4, 1, BAD); px_rect(p, x + colw - 5, fly_y, 4, 1, BAD); }
        snprintf(buf, sizeof buf, "%d", round_i((double)r->score[i] * count));
        pf_ink_t nk = ink_num(PAPER, lighten(c, 0.6f), darken(c, 0.6f));
        char nm[64];
        tx_ink_t dk = tink(INK);
        px_num_c(p, x + colw / 2, base - hgt + 3, buf, &nk);   /* 숫자 밑에 이름 */
        tx_fit(TS, r->name[i], (float)(colw - 4), nm, sizeof nm);
        tx_c(p, (float)x + (float)colw * 0.5f, (float)(base - hgt + 18), TS, nm, &dk);
        if (te >= V_SLAM && (r->passed[i] || r->revived[i]) && hgt >= 42) {      /* 통과(또는 부활!) 도장 */
            const char *st = r->revived[i] ? "부활!" : "통과";
            int stw = px_tag(NULL, 0, 0, 11, TS_T, st, INK, INK, 1);
            px_tag(p, x + (colw - stw) / 2, base - hgt + 28, 11, TS_T, st, r->revived[i] ? ACC2 : GOOD, INK, 1);
        }
        /* 단상 위: 그 사람, 순위(픽셀 숫자와 "등"), 1등은 왕관, 진 사람은 큰 X */
        px_sprite(p, "person", 0, x + colw / 2 - pw / 2, base - hgt - ph - 1, PAPER, INK, NULL, NULL);
        if (te >= V_SLAM) {
            snprintf(buf, sizeof buf, "%d", rank[i]);
            pf_ink_t rk = ink_num(rank[i] == 1 ? ACC : PAPER, rank[i] == 1 ? ACC2 : lighten(BEZEL, 0.6f), INK);
            int nw = px_num(NULL, 0, 0, buf, &rk), dw = (int)ceilf(tx_w(TS, "등")), rw = nw + 1 + dw;
            int ry = base - hgt - ph - 18, rx = x + colw / 2 - rw / 2;
            px_num(p, rx, ry, buf, &rk);
            tx_ink_t ok = { PAPER, INK, 1, 1, 1 };
            tx(p, (float)(rx + nw + 1), (float)ry + (float)PX_NUM_H - TS, TS, "등", &ok);
            if (rank[i] == 1 && r->passed[i]) px_crown(p, rx + rw + 5, ry + 1, ACC, INK);   /* 순위의 오른쪽에(위는 딱지 자리) */
            if (!r->passed[i]) px_xmark(p, x + colw / 2, base - hgt - ph / 2 - 1, 9, BAD, INK);
        }
        /* 이번 판의 보너스 합: 단상 위, 사람 그림의 오른쪽에 */
        int b = r->bonus_comeback[i] + r->bonus_perfect[i] + r->bonus_fever[i] + r->bonus_streak[i];
        if (b > 0 && te >= row_bonus_at) {
            snprintf(buf, sizeof buf, "+%d", b);
            px_tag(p, x + colw / 2 + pw / 2 + 2, base - hgt - 11, 10, TS_T, buf, te < row_bonus_at + 0.05 ? PAPER : ACC, INK, 1);
        }
        for (int hh = 0; hh < 3; hh++)                     /* 남은 기회 */
            px_heart(p, x + colw / 2 - 14 + hh * 9, base + 6, te >= V_SLAM ? hh < r->lives[i] : 0, BAD, INK, darken(PAPER, 0.4f));
    }
    /* 초파리 깃발과 안내 */
    snprintf(buf, sizeof buf, "초파리 %d점", round_i((double)r->fly_score * count));
    tx_ink_t fk = tink(FLY_HI);
    const char *hint = "이 선을 넘으면 통과";
    tx_ink_t hk = { PAPER, INK, 1, 1, 1 };                 /* 판 없이 어두운 테와 아래 그림자 */
    int lw = (int)ceilf(tx_w(TS_T, buf)), hw2 = (int)ceilf(tx_w(TS_T, hint)) + 3, fxp = x0 + total + 8;
    int right = (bg & 3) == 3 ? PX_GW - 7 : PX_GW - 2, need = lw + 24 > hw2 + 1 ? lw + 24 : hw2 + 1;   /* 전구 테두리 안쪽까지 */
    if (fxp + need > right) fxp = right - need;
    px_spiky(p, fxp, fly_y - 7, lw + 22, 15, FLY_DARK, BAD, 2);
    px_sprite(p, "fly_idle", 0, fxp + 3, fly_y - 6, FLY_DARK, INK, NULL, NULL);
    tx(p, (float)(fxp + 19), (float)fly_y - TS_T * 0.5f, TS_T, buf, &fk);
    tx(p, (float)fxp + 1.0f, (float)fly_y + 11.0f, TS_T, hint, &hk);

    /* 왼쪽 아래: 시프봇과 말풍선(점수 차이, 다음에 가는 곳) */
    int sw2, sh2;
    px_sprite_size("sipbot_face", &sw2, &sh2);
    int frame = me < 0 || te < V_SLAM ? 0 : (won ? 2 : 3);   /* 결과가 뜨기 전에는 표정을 짓지 않는다 */
    px_sprite(p, "sipbot_face", frame, 3, PX_GH - 3 - sh2, INK, INK, NULL, NULL);
    if (me >= 0 && te >= V_SLAM) {
        char l1[40], l2[40] = "";
        int diff = round_i((double)r->score[me]) - round_i((double)r->fly_score);
        if (won) snprintf(l1, sizeof l1, "%d점 더!", diff);
        else snprintf(l1, sizeof l1, "%d점 모자라요", diff < 0 ? -diff : diff);
        if (r->next[me] == NEXT_BOSS) snprintf(l2, sizeof l2, "보스전 가요!");
        else if (r->next[me] == NEXT_SPECTATE) snprintf(l2, sizeof l2, "보스전 관전");
        else if (r->lives[me] == 0) snprintf(l2, sizeof l2, "부활전이에요");
        float w1 = tx_w(TS_T, l1), w2 = tx_w(TS_T, l2);
        int bw = (int)ceilf(w1 > w2 ? w1 : w2) + 8;
        if (bw < 46) bw = 46;
        bubble(p, 2, PX_GH - 3 - sh2 - (l2[0] ? 26 : 17), bw, l1, won ? darken(GOOD, 0.45f) : darken(BAD, 0.25f), l2, INK, 26);
    }

    /* 왼쪽 위: 내 보너스 영수증. 한 줄씩 미끄러져 들어온다 */
    if (me >= 0) {
        struct { char s[32]; int v; } it[4];
        int nl = 0, sum = 0;
        if (r->bonus_comeback[me] > 0) { snprintf(it[nl].s, sizeof it[nl].s, "역전승"); sum += it[nl++].v = r->bonus_comeback[me]; }
        if (r->bonus_perfect[me] > 0) { snprintf(it[nl].s, sizeof it[nl].s, "퍼펙트"); sum += it[nl++].v = r->bonus_perfect[me]; }
        if (r->bonus_fever[me] > 0) { snprintf(it[nl].s, sizeof it[nl].s, "피버 X%d", r->max_combo[me]); sum += it[nl++].v = r->bonus_fever[me]; }
        if (r->bonus_streak[me] > 0) { snprintf(it[nl].s, sizeof it[nl].s, "%d연승", r->streak[me]); sum += it[nl++].v = r->bonus_streak[me]; }
        if (nl > 0 && te >= V_LINES) {
            int w = 62, x = (bg & 3) == 3 ? 8 : 3, h = 12 + nl * 11 + 22, y = (bg & 3) == 3 ? 8 : 3;   /* 전구 테두리 안쪽에 */
            px_plate(p, x, y, w, h, PAPER, INK, 2);
            tx_ink_t ik = tink(INK), vk = tink(darken(ACC2, 0.35f));   /* 흰 판 위의 주황 글자는 어둡게(대비 4.5:1 이상) */
            tx(p, (float)x + 4.0f, (float)y + 2.5f, TS_T, "보너스", &ik);
            int yy = y + 13;
            for (int i = 0; i <= nl; i++) {
                double t0 = V_LINES + i * V_GAP;
                if (te < t0) break;
                float dx = (float)(6.0 * (1.0 - ease_out((te - t0) / 0.15)));
                if (i == nl) {                             /* 합계: 한 단계 크게 */
                    px_rect(p, x + 3, yy, w - 6, 1, INK);
                    tx(p, (float)x + 4.0f + dx, (float)yy + 3.0f, TS_T, "랭킹에", &ik);
                    tx(p, (float)x + 4.0f + dx, (float)yy + 11.0f, TS_T, "더해요", &ik);
                    snprintf(buf, sizeof buf, "+%d", sum);
                    pf_ink_t nk = ink_num(ACC, ACC2, INK);
                    px_num_r(p, x + w - 4 + (int)dx, yy + 4, buf, &nk);
                } else {
                    tx(p, (float)x + 4.0f + dx, (float)yy - 0.5f, TS_T, it[i].s, &ik);
                    snprintf(buf, sizeof buf, "+%d", it[i].v);
                    tx_r(p, (float)(x + w - 4) + dx, (float)yy - 0.5f, TS_T, buf, &vk);
                    yy += 11;
                }
            }
        }
    }
}
