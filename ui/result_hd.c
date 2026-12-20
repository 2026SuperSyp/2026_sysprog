/* 판정 화면(픽셀 그림). 글자 칸으로 보낼 때는 screen_result(core/default_screens.c)가 그린다(그쪽은 그대로다).
 *
 * 그림을 288x160칸 격자로 본다(ui/arcade.h).
 *   위       결과 한 마디(이겼어요! / 아쉬워요... / 관전자는 결과)를 가장 크게, 그 밑에 스테이지와 라운드, 그 밑에
 *            부활!, 아슬아슬!, N연승! 딱지
 *   가운데   참가자마다 그 사람 색의 단상(높이 = 점수). 단상 위에 순위와 사람 그림, 1등은 왕관, 진 사람은 큰 X.
 *            단상에 점수, 이름, 통과(또는 부활!) 도장. 사람 그림 옆에 보너스 "+N". 단상 밑에 남은 기회(하트).
 *            초파리 점수 높이에 가로 점선과 악역 깃발 "초파리 N점", "이 선을 넘으면 통과"
 *   왼쪽 아래  시프봇(이기면 왕관, 지면 시무룩)과 말풍선: 점수 차이, 다음에 가는 곳(부활전, 보스전, 관전).
 *            보스전 1페이즈(추격)의 판정이면 물렸는지와 3D 싸움(물렸으면 체력 -1). 하트는 3D 싸움에 들고 갈 체력이다
 *   왼쪽 위  내 보너스 영수증(항목마다 한 줄, 밑에 랭킹에 더하는 합계)
 *   위 가운데(공개 뒤)  왜 이겼는지/졌는지 숫자 한 줄(ui/fx_end.c의 fx_end_reason)
 * 순서(ui/fx_end.h의 시간표. 판정 3초를 설계 초로 본다): 앞의 0.6초는 멈춘 진행 화면과 "FINISH!", 원 넘김이 차지한다.
 * 0.6~1.6초에 점수를 0부터 세며 단상과 초파리 선이 자라고(원이 열리는 동안 시작한다), 보너스가 있으면 본 점수를 다 센 뒤
 * 하나씩 더한다(영수증 줄과 사람 옆 "+N"이 늘어난다). 1.6~1.9초는 뜸. 1.9초에 공개: 결과 한 마디, 순위, 왕관, X, 도장,
 * 하트, 시프봇의 표정과 말, 통과한 판(과 관전자)은 바탕의 불이 켜지고 진 사람의 단상은 어두워진다. 1.95초에 이유 한 줄과
 * 딱지. 그 뒤 1초 넘게 다 보인 채로 둔다. 색종이와 전구만 2.5초까지 움직인다. 같은 점수(통과)는 "비겼어요!"로 따로 보인다.
 * 같은 점수인데 진 것(비긴 뒤 연장전에서 짐)은 이유 한 줄과 "연장전 패" 딱지, 시프봇의 말로 보인다.
 * 글자 칸 화면(screen_result)은 전의 때를 그대로 쓴다.
 * 보스전 1페이즈(초파리 추격)의 판정(fx_end_chase)은 물렸는가와 3D 싸움에 들고 갈 체력만 정한다: 결과 한 마디는 "안 물렸어요!"
 * / "물렸어요...", 부제는 "보스전 1페이즈 · 초파리 추격", 이유 한 줄 자리에 다음 단계("이제 3D 싸움!"). 순위, 왕관, 통과 도장,
 * 딱지, 초파리 선과 깃발, 큰 X는 그리지 않고 사람 위에 "안 물림" / "물림", 단상 밑 하트는 3D 싸움 체력(이름 한 줄을 단상들의
 * 오른쪽에)이며 물린 사람은 공개 때 하트 하나가 비고 "-1"이 붙는다.
 *
 * 바탕 넷(팀장 결정 12/17): 하늘 무대와 색종이, 비스듬한 평행 줄무늬와 깃발 줄, 무대 커튼과 위에서 내려오는 조명,
 * 하늘과 전구 테두리. 한 판(미니게임 네 라운드)에 한 번씩, 판마다 다른 순서로 나온다(art_result_bg). 공개 전에는 모두
 * 불이 꺼진(가라앉은) 색이고, 공개 때 통과했으면 불이 켜진다. 진 판은 가라앉은 채로 두고 색종이, 깃발, 켜진 전구를 뺀다.
 * 한 점에서 사방으로 퍼지는 무늬(햇살)는 쓰지 않는다.
 * 내가 이긴 판은 공개 때 대당첨(ui/fx_big.h의 1)이 바탕 넷을 대신한다: 공개 앞의 뜸에 바탕의 조명이 낮아지고(이기든 지든
 * 같다), 공개 틱은 한 장 하얗고, 그 뒤 금빛 바탕, 무지개 고리, 빛 기둥, 쏟아짐, 두 배 크기로 한 글자씩 박히는 결과 한 마디. */
#include "ui/arcade.h"
#include "ui/fx_big.h"
#include "ui/fx_end.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CLOSE_WIN 3              /* 이만큼 이하의 점수 차로 이기면 "아슬아슬!"(screen_result와 같다) */

static const rgb_t INK = { 0x1c, 0x16, 0x30 }, PAPER = { 0xff, 0xff, 0xff }, ACC = { 0xff, 0xd8, 0x2a }, ACC2 = { 0xff, 0x7c, 0x1c },
                   GOOD = { 0x2e, 0xc2, 0x4e }, BAD = { 0xf0, 0x2c, 0x44 }, FLY_DARK = { 0x4a, 0x16, 0x5c }, FLY_HI = { 0xff, 0xa6, 0xb8 },
                   PANEL = { 0x26, 0x2a, 0x6a }, BEZEL = { 0x3a, 0x40, 0x96 }, DRAW_C = { 0x3c, 0xd8, 0xc8 };

/* 매끈한 글자의 크기(격자 칸). TS는 1440x804에서 35픽셀, TS_T는 32픽셀 */
#define TS   7.0f
#define TS_T 6.5f

static pf_ink_t ink_num(rgb_t top, rgb_t bot, rgb_t line) { return (pf_ink_t){ top, bot, line, INK, 1, 1 }; }
static tx_ink_t tink(rgb_t c) { return (tx_ink_t){ c, INK, 1, 0, 0 }; }
static rgb_t lighten(rgb_t c, float k) { return hd_mix(c, PAPER, k); }
static rgb_t darken(rgb_t c, float k) { return hd_mix(c, (rgb_t){ 0, 0, 0 }, k); }
static int round_i(double v) { return (int)(v < 0.0 ? v - 0.5 : v + 0.5); }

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

/* ---- 바탕 넷 ----
 * lit: 불이 켜진 밝은 색(공개 뒤, 통과했거나 관전). party: 색종이, 깃발, 켜진 전구(통과, 같은 점수는 빼고). at: 공개 뒤
 * 움직인 초(색종이가 떨어진 정도, 공개 전에는 음수) */
static void bg_sky(px_t *p, int lit, int party, double at)
{
    static const rgb_t sky[3] = { { 0x4c, 0xbe, 0xf8 }, { 0x64, 0xc8, 0xfc }, { 0x7e, 0xd2, 0xff } };
    static const rgb_t dull[3] = { { 0x6a, 0x7c, 0xa0 }, { 0x76, 0x88, 0xab }, { 0x82, 0x94, 0xb6 } };
    int x0, y0, w, h;
    px_bounds(p, &x0, &y0, &w, &h);
    px_bands(p, x0, y0, w, h, lit ? sky : dull, 3);
    rgb_t white = lit ? PAPER : (rgb_t){ 0xd8, 0xde, 0xe8 }, shade = lit ? (rgb_t){ 0xc8, 0xe6, 0xfa } : (rgb_t){ 0xa8, 0xb4, 0xc8 };
    rgb_t line = lit ? (rgb_t){ 0x9a, 0xcf, 0xef } : (rgb_t){ 0x9a, 0xa6, 0xbc };
    px_cloud(p, 6, 40, 40, white, shade, line);
    px_cloud(p, 236, 22, 46, white, shade, line);
    px_cloud(p, 196, 96, 30, white, shade, line);
    px_cloud(p, 16, 104, 28, white, shade, line);
    if (party && at >= 0.0) {
        const rgb_t cols[5] = { ACC, ARCADE_SEAT[0], ARCADE_SEAT[1], ARCADE_SEAT[2], PAPER };
        px_confetti(p, x0, y0, w, h, 140, cols, 5, 7u, at);
    }
}

static void bg_stripes(px_t *p, int lit, int party)
{
    int x0, y0, w, h;
    px_bounds(p, &x0, &y0, &w, &h);
    /* 두 색의 밝기를 가깝게 두어 작은 글자 뒤가 어지럽지 않게 한다 */
    rgb_t a = lit ? (rgb_t){ 0xff, 0xd6, 0x4a } : (rgb_t){ 0x7a, 0x8c, 0xae }, b = lit ? (rgb_t){ 0xff, 0xe2, 0x70 } : (rgb_t){ 0x82, 0x94, 0xb6 };
    px_stripes(p, x0, y0, w, h, a, b, 8);
    if (!party) return;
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

/* blink: 켜진 자리가 도는 상태(fx_end_blink, 한 상태를 4틱 이상) */
static void bg_bulbs(px_t *p, int lit, int party, int blink, double at)
{
    static const rgb_t sky[3] = { { 0x4c, 0xbe, 0xf8 }, { 0x64, 0xc8, 0xfc }, { 0x7e, 0xd2, 0xff } };
    static const rgb_t dull[3] = { { 0x6a, 0x7c, 0xa0 }, { 0x76, 0x88, 0xab }, { 0x82, 0x94, 0xb6 } };
    int x0, y0, w, h;
    px_bounds(p, &x0, &y0, &w, &h);
    px_bands(p, x0, y0, w, h, lit ? sky : dull, 3);
    rgb_t f1 = lit ? (rgb_t){ 0x1f, 0x7c, 0xd8 } : (rgb_t){ 0x5a, 0x66, 0x82 }, f2 = lit ? (rgb_t){ 0xe8, 0xf6, 0xff } : (rgb_t){ 0xb8, 0xc0, 0xd0 };
    px_checker(p, x0, 147, w, y0 + h - 147, f1, f2, 6);
    px_rect(p, x0, 146, w, 1, INK);
    if (party && at >= 0.0) {
        const rgb_t cols[5] = { ACC, ARCADE_SEAT[0], ARCADE_SEAT[1], ARCADE_SEAT[2], PAPER };
        px_confetti(p, x0, y0, w, 146 - y0, 90, cols, 5, 11u, at);
    }
    /* 둘레의 전구: 6칸마다. 통과한 판은 하나 걸러 켜지고, 공개 뒤 움직이는 동안 켜진 자리가 돈다 */
    rgb_t on = { 0xff, 0xf0, 0x7a }, off = lit ? (rgb_t){ 0xc8, 0x8c, 0x2c } : (rgb_t){ 0x6c, 0x70, 0x80 };
    px_rect(p, x0, y0, w, 6 - y0, PANEL);
    px_rect(p, x0, 154, w, y0 + h - 154, PANEL);
    px_rect(p, x0, y0, 6 - x0, h, PANEL);
    px_rect(p, PX_GW - 6, y0, x0 + w - (PX_GW - 6), h, PANEL);
    int phase = blink & 1, k = 0;
    for (int x = 3; x < PX_GW - 3; x += 6, k++) {
        px_disc(p, x, 2, 1, (party && (k + phase) % 2) ? on : off, INK);
        px_disc(p, x, 157, 1, (party && (k + phase) % 2 == 0) ? on : off, INK);
    }
    for (int y = 8; y < 154; y += 6, k++) {
        px_disc(p, 2, y, 1, (party && (k + phase) % 2) ? on : off, INK);
        px_disc(p, PX_GW - 3, y, 1, (party && (k + phase) % 2 == 0) ? on : off, INK);
    }
}

/* 대당첨의 바탕(ui/fx_big.h의 1). m은 공개 뒤 움직인 틱(멈추면 그대로): 금빛 바탕, 단상 뒤의 무지개 고리(4틱마다 색이 한 칸
 * 돈다), 위에서 차례로 내려오는 빛 기둥 여섯, 쏟아지는 별과 메달과 꽃가루, 점 불꽃 셋. 모두 단상과 글자 뒤에 그린다 */
static void jackpot_bg(px_t *p, int m)
{
    fxb_gold(p, 1.0f);
    fxb_arch(p, PX_GW / 2, 186, 158, 6, fxb_cycle(m, 20), 0.45f);
    static const int bx[6] = { 116, 172, 70, 218, 24, 264 };
    int x0, y0, w, h;
    px_bounds(p, &x0, &y0, &w, &h);
    for (int i = 0; i < 6; i++) {
        float d = fxb_pillar(i, m);
        if (d > 0.0f) fxb_beam(p, bx[i], 14, y0, y0 + (int)((float)h * d), PAPER, 0.42f);
    }
    fxb_burst(p, 46, 62, m - 3, ARCADE_SEAT[2]);
    fxb_burst(p, 246, 56, m - 8, ARCADE_SEAT[0]);
    fxb_burst(p, 206, 34, m - 13, ACC2);
    fxb_shower(p, x0, x0 + w, 130, 0x5eedu, m - 1);
}

/* 공개 앞의 뜸: 바탕만 두 단계 어둡게(가장자리를 더). 단상과 글자는 이 뒤에 그려서 그대로 밝다 */
static void dim_house(px_t *p, int level)
{
    if (level <= 0) return;
    int x0, y0, w, h;
    px_bounds(p, &x0, &y0, &w, &h);
    rgb_t night = { 0x08, 0x08, 0x18 };
    px_blend(p, x0, y0, w, h, night, 0.16f * (float)level);
    px_blend(p, x0, y0, w, 16 - y0, night, 0.14f * (float)level);
    px_blend(p, x0, y0, 34 - x0, h, night, 0.14f * (float)level);
    px_blend(p, PX_GW - 34, y0, x0 + w - (PX_GW - 34), h, night, 0.14f * (float)level);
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

/* 보너스 가지(역전승, 퍼펙트, 피버, 연승 순서)의 값. 받은 것만 앞에서부터 채우고 수를 돌려준다 */
static int bonus_items(const round_result_t *r, int i, int v[4])
{
    int n = 0;
    if (r->bonus_comeback[i] > 0) v[n++] = r->bonus_comeback[i];
    if (r->bonus_perfect[i] > 0) v[n++] = r->bonus_perfect[i];
    if (r->bonus_fever[i] > 0) v[n++] = r->bonus_fever[i];
    if (r->bonus_streak[i] > 0) v[n++] = r->bonus_streak[i];
    return n;
}

/* 지금 틱에 i번째 보너스가 더해진 지 몇 틱이 지났나(3까지. 아직이면 -1). 영수증 줄이 미끄러져 들어오는 데 쓴다 */
static int bonus_age(double te, int n_bonus, int i, int photo)
{
    if (fx_end_bonus_shown_p(te, n_bonus, photo) <= i) return -1;
    int age = 0;
    while (age < 3 && fx_end_bonus_shown_p(te - (age + 1) * 0.05, n_bonus, photo) > i) age++;
    return age;
}

/* 사진 판정의 돋보기(ui/fx_end.h): (cx, cy)를 가운데로 반지름 r칸의 둥근 테. 테 안은 그 자리의 그림을 zoom배로 키워 다시
 * 찍고(가장 가까운 픽셀), 테 오른쪽 아래에 손잡이. 판 없이 그림 위에 얹는다 */
static void lens(px_t *p, int cx, int cy, int r, double zoom)
{
    image_t *im = p->im;
    int s = p->s, pcx = p->ox + cx * s + s / 2, pcy = p->oy + cy * s + s / 2, R = r * s;
    if (R < 4 || !im || !im->px) return;
    int bw = 2 * R + 1;
    uint8_t *src = malloc((size_t)bw * (size_t)bw * 3);
    if (src) {
        for (int y = 0; y < bw; y++)                          /* 테 안을 먼저 떠 둔다(그림 밖은 검게) */
            for (int x = 0; x < bw; x++) {
                int ix = pcx - R + x, iy = pcy - R + y;
                uint8_t *d = src + ((size_t)y * bw + x) * 3;
                if (ix < 0 || iy < 0 || ix >= im->w || iy >= im->h) { d[0] = d[1] = d[2] = 0; continue; }
                memcpy(d, im->px + ((size_t)iy * im->w + ix) * 3, 3);
            }
        for (int y = -R; y <= R; y++)
            for (int x = -R; x <= R; x++) {
                if (x * x + y * y > R * R) continue;
                int ix = pcx + x, iy = pcy + y;
                if (ix < 0 || iy < 0 || ix >= im->w || iy >= im->h) continue;
                int sx = R + (int)floor((double)x / zoom + 0.5), sy = R + (int)floor((double)y / zoom + 0.5);
                memcpy(im->px + ((size_t)iy * im->w + ix) * 3, src + ((size_t)sy * bw + sx) * 3, 3);
            }
        free(src);
    }
    /* 손잡이(45도 아래 오른쪽), 테(어두운 테 둘 사이에 금빛), 유리의 흰 반사 한 줄 */
    float fs = (float)s, x0 = (float)pcx + (float)R * 0.74f, y0 = (float)pcy + (float)R * 0.74f, L = 11.0f * fs;
    hd_line(im, x0, y0, x0 + L * 0.7071f, y0 + L * 0.7071f, 4.6f * fs, INK, 1.0f);
    hd_line(im, x0, y0, x0 + L * 0.7071f, y0 + L * 0.7071f, 2.6f * fs, (rgb_t){ 0x8a, 0x4a, 0x22 }, 1.0f);
    hd_ring(im, (float)pcx, (float)pcy, (float)R + 1.6f * fs, 3.6f * fs, INK, 1.0f);
    hd_ring(im, (float)pcx, (float)pcy, (float)R + 1.6f * fs, 2.0f * fs, ACC, 1.0f);
    hd_ring(im, (float)pcx, (float)pcy, (float)R - 0.6f * fs, 0.6f * fs, PAPER, 0.35f);
}

void art_result(image_t *im, const round_result_t *r, int bg, int round, int n_rounds)
{
    if (!im || !r) return;
    char buf[96];
    int n = r->n < 8 ? r->n : 8, me = r->me >= 0 && r->me < n ? r->me : -1, won = me >= 0 && r->passed[me];
    int chase = fx_end_chase(r);                           /* 보스전 1페이즈(추격): 물렸는가와 3D 싸움 체력만 */
    int draw = !chase && fx_end_draw(r);                   /* 같은 점수(통과): "비겼어요!" */
    double te = fx_end_time(r->t, r->dur);
    int shown = fx_end_revealed(te), rk = fx_end_tick(te) - fx_end_tick(FX_END_REVEAL);   /* 공개 뒤 몇 틱 */
    /* 불은 공개 때 켜진다. 진 판은 가라앉은 채로. 추격 판정은 다음(3D 싸움)으로 가는 길이라 색종이와 대당첨 없이 */
    int lit = shown && (me < 0 || won), party = lit && !draw && !chase;
    double at = fx_end_motion(te);
    int nb = 0, items[8][4], n_items[8];
    for (int i = 0; i < n; i++) {
        n_items[i] = bonus_items(r, i, items[i]);
        if (n_items[i] > nb) nb = n_items[i];
    }
    int photo = !chase && fx_end_photo(r);                 /* 사진 판정: 초파리와 3점 이하로 붙은 사람이 있다(ui/fx_end.h) */
    int added = fx_end_bonus_shown_p(te, nb, photo), added_before = fx_end_bonus_shown_p(te - 0.05, nb, photo);
    px_t P = px_begin(im), *p = &P;
    /* 이긴 판의 대당첨(ui/fx_big.h의 1): 공개 틱은 한 장 하얗고, 그 뒤로 금빛 바탕과 무지개 고리, 빛 기둥, 쏟아짐 */
    int jack = !chase && fxb_win_on(r), jk = jack ? fxb_win_k(te) : -1, jm = jack ? fxb_win_motion(te) : -1;
    if (jk == 0) {
        int x0, y0, w, h;
        px_bounds(p, &x0, &y0, &w, &h);
        px_rect(p, x0, y0, w, h, PAPER);
        return;
    }

    if (jk > 0) jackpot_bg(p, jm);
    else if (chase) fxb_chase_backdrop(p, 0.0f, (int)(te * 20.0), NULL, 0);   /* 추격 판정: 추격과 같은 바탕 */
    else switch (bg & 3) {
    case 0: bg_sky(p, lit, party, at); break;
    case 1: bg_stripes(p, lit, party); break;
    case 2: bg_stage(p, lit); break;
    default: bg_bulbs(p, lit, party, fx_end_blink(te), at); break;
    }
    dim_house(p, fxb_dim_level(te));                       /* 공개 앞의 뜸: 바탕의 조명만 낮춘다(이기든 지든 같다) */

    /* 위: 결과 한 마디(픽셀 글자, 공개 때 뜨고 처음 두 장은 희고, 이겼으면 흔들린다)와 스테이지, 라운드. 판 없이 어두운 테와
     * 아래 그림자로 무늬 위에서도 읽히게 한다. 대당첨이면 두 배 글자가 두 틱에 한 글자씩 박히고 스테이지 줄은 그 자리를 비킨다 */
    const char *head = fx_end_head(r);
    if (chase) snprintf(buf, sizeof buf, "%s", FX_END_CHASE_SUB);
    else if (round > 0 && n_rounds > 0) snprintf(buf, sizeof buf, "%s · %d/%d판 끝", r->stage_name ? r->stage_name : "", round, n_rounds);
    else snprintf(buf, sizeof buf, "%s", r->stage_name ? r->stage_name : "");
    if (jk > 0) {
        fxb_word_rainbow(p, PX_GW / 2, 4, head, 2, jk, fxb_cycle(jm, 20));
    } else if (shown) {
        int k = rk, dx = k < 6 && won && !draw ? (k % 2 ? 2 : -2) * (6 - k) / 3 : 0;
        rgb_t c2 = draw ? DRAW_C : (won ? ACC : lighten(BEZEL, 0.5f));
        pf_ink_t hk = { PAPER, k < 2 ? PAPER : c2, INK, INK, 1, 2 };
        px_text_c(p, PX_GW / 2 + dx, 5, head, &hk);
    }
    tx_ink_t sk = { PAPER, INK, 1, 1, 1 };
    if (jk < 0) tx_c(p, (float)(PX_GW / 2), 22.5f, TS, buf, &sk);

    /* 이유 한 줄(공개 바로 뒤): 왜 이겼는지/졌는지를 숫자로. 판 없이 */
    if (fx_end_reason_on(te)) {
        char why[128];
        fx_end_reason(r, why, sizeof why);
        tx_ink_t wk = { draw ? lighten(DRAW_C, 0.55f) : (me >= 0 && !won ? PAPER : lighten(ACC, 0.45f)), INK, 1, 1, 1 };
        tx_c(p, (float)(PX_GW / 2), jk > 0 ? 33.5f : 32.0f, FX_END_REASON_TS, why, &wk);   /* 대당첨은 두 배 글자 밑으로 */
    }

    /* 딱지: 부활!, 아슬아슬!, N연승! (이유 한 줄과 같은 때). 추격 판정에는 없다 */
    if (me >= 0 && !chase && fx_end_reason_on(te)) {
        const char *tag[3];
        rgb_t tc[3];
        char streak[24];
        int nt = 0, w = 0, margin = round_i((double)r->score[me]) - round_i((double)r->fly_score);
        if (r->revived[me]) { tag[nt] = "부활!"; tc[nt++] = ACC2; }
        if (won && !draw && margin <= CLOSE_WIN) { tag[nt] = "아슬아슬!"; tc[nt++] = ACC; }
        if (fx_end_ot_lost(r) && nt < 3) { tag[nt] = "연장전 패"; tc[nt++] = lighten(BEZEL, 0.55f); }   /* 비긴 뒤 연장전에서 졌다 */
        if (r->streak[me] >= 2) { snprintf(streak, sizeof streak, "%d연승!", r->streak[me]); tag[nt] = streak; tc[nt++] = (rgb_t){ 0xff, 0x8f, 0xc8 }; }
        for (int i = 0; i < nt; i++) w += px_tag(NULL, 0, 0, 10, TS_T, tag[i], INK, INK, 1) + (i ? 3 : 0);
        int x = PX_GW / 2 - w / 2, jump = fx_end_tick(te) - fx_end_tick(FX_END_REASON) < 2;
        for (int i = 0; i < nt; i++) x += px_tag(p, x, 43 + (jk > 0) - jump, 10, TS_T, tag[i], jump ? PAPER : tc[i], INK, 1) + 3;
    }

    /* 단상: 높이 = 점수(0부터 세며 자란다) */
    double count = fx_end_count_p(te, nb, photo);
    /* 사진 판정: 붙은 사람과 초파리는 둘 가운데 낮은 점수까지 같은 높이로 오르다가 세기의 끝 10틱에 갈라진다 */
    double split = fx_end_split(te, photo), lo = r->fly_score, shown_v[8];
    for (int i = 0; i < n; i++) if (photo && fx_end_close_i(r, i) && r->score[i] < lo) lo = r->score[i];
    for (int i = 0; i < n; i++)
        shown_v[i] = photo && fx_end_close_i(r, i) ? fx_end_photo_value(r->score[i], lo, split) : (double)r->score[i];
    double fly_v = photo ? fx_end_photo_value(r->fly_score, lo, split) : (double)r->fly_score;
    int lens_x[8], lens_top[8];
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
    int fly_h = (int)((float)hmax * (float)fly_v / max * (float)count);
    if (fly_h < MIN_FLY) fly_h = MIN_FLY;
    int fly_y = base - fly_h;
    if (!chase)                                            /* 초파리 선(단상 뒤로). 추격 판정은 점수로 가르지 않는다 */
        for (int x = x0 - 10; x < x0 + total + 8; x += 4) px_rect(p, x, fly_y, 2, 1, BAD);
    int pw, ph;
    px_sprite_size("person", &pw, &ph);
    for (int i = 0; i < n; i++) {
        int x = x0 + i * (colw + gap), hgt = (int)((float)hmax * (float)shown_v[i] / max * (float)count);
        int floor_h = r->passed[i] ? MIN_WIN : MIN_LOSE;
        if (photo && fx_end_close_i(r, i)) floor_h = MIN_FLY + (int)lround((floor_h - MIN_FLY) * split);   /* 바닥도 갈라질 때까지 같게 */
        if (hgt < floor_h) hgt = floor_h;
        lens_x[i] = x + colw / 2;
        lens_top[i] = base - hgt;
        /* 공개 뒤 진 사람의 단상은 어둡게(승자 패널만 밝게) */
        int dim = shown && !r->passed[i];
        rgb_t c = dim ? hd_mix(darken(ARCADE_SEAT[i % 3], 0.35f), (rgb_t){ 0x80, 0x84, 0x96 }, 0.45f) : ARCADE_SEAT[i % 3];
        if (i == me) px_plate(p, x - 3, base - hgt - 3, colw + 6, hgt + 9, ACC, INK, 0);
        px_plate(p, x, base - hgt, colw, hgt + 6, c, INK, 3);
        if (!chase && hgt > base - fly_y) { px_rect(p, x + 1, fly_y, 4, 1, BAD); px_rect(p, x + colw - 5, fly_y, 4, 1, BAD); }
        snprintf(buf, sizeof buf, "%d", round_i(shown_v[i] * count));
        pf_ink_t nk = ink_num(PAPER, lighten(c, 0.6f), darken(c, 0.6f));
        char nm[64];
        tx_ink_t dk = tink(INK);
        px_num_c(p, x + colw / 2, base - hgt + 3, buf, &nk);   /* 숫자 밑에 이름 */
        tx_fit(TS, r->name[i], (float)(colw - 4), nm, sizeof nm);
        tx_c(p, (float)x + (float)colw * 0.5f, (float)(base - hgt + 18), TS, nm, &dk);
        if (shown && !chase && (r->passed[i] || r->revived[i]) && hgt >= 42) {      /* 통과(또는 부활!) 도장 */
            const char *st = r->revived[i] ? "부활!" : "통과";
            int stw = px_tag(NULL, 0, 0, 11, TS_T, st, INK, INK, 1);
            px_tag(p, x + (colw - stw) / 2, base - hgt + 28, 11, TS_T, st, r->revived[i] ? ACC2 : GOOD, INK, 1);
        }
        /* 단상 위: 그 사람, 순위(픽셀 숫자와 "등"), 1등은 왕관, 진 사람은 큰 X */
        static const int hop[8] = { 0, -1, -2, -3, -3, -2, -1, 0 };        /* 대당첨: 이긴 사람이 단상에서 뛴다 */
        int jump = jk > 0 && r->passed[i] ? hop[jm % 8] : 0;
        px_sprite(p, "person", 0, x + colw / 2 - pw / 2, base - hgt - ph - 1 + jump, dim ? (rgb_t){ 0xb4, 0xb8, 0xc4 } : PAPER, INK, NULL, NULL);
        if (shown && chase) {                              /* 추격: 순위 대신 물렸는가(판 없이 윤곽선 글자) */
            tx_ink_t bk = { r->passed[i] ? lighten(GOOD, 0.35f) : (rgb_t){ 0xff, 0x5a, 0x6e }, INK, 1, 1, 1 };
            tx_c(p, (float)x + (float)colw * 0.5f, (float)(base - hgt - ph - 11), TS, r->passed[i] ? "안 물림" : "물림", &bk);
        } else if (shown) {
            snprintf(buf, sizeof buf, "%d", rank[i]);
            pf_ink_t rk2 = ink_num(rank[i] == 1 ? ACC : PAPER, rank[i] == 1 ? ACC2 : lighten(BEZEL, 0.6f), INK);
            int nw = px_num(NULL, 0, 0, buf, &rk2), dw = (int)ceilf(tx_w(TS, "등")), rw = nw + 1 + dw;
            int ry = base - hgt - ph - 18, rx = x + colw / 2 - rw / 2;
            px_num(p, rx, ry, buf, &rk2);
            tx_ink_t ok = { PAPER, INK, 1, 1, 1 };
            tx(p, (float)(rx + nw + 1), (float)ry + (float)PX_NUM_H - TS, TS, "등", &ok);
            if (rank[i] == 1 && r->passed[i]) px_crown(p, rx + rw + 5, ry + 1, ACC, INK);   /* 순위의 오른쪽에(위는 딱지 자리) */
            if (!r->passed[i]) px_xmark(p, x + colw / 2, base - hgt - ph / 2 - 1, 9, BAD, INK);
        }
        /* 이번 판의 보너스: 본 점수를 다 센 뒤 하나씩 더해진다. 단상 위, 사람 그림의 오른쪽에 지금까지의 합 */
        int k_on = added < n_items[i] ? added : n_items[i], b = 0;
        for (int j = 0; j < k_on; j++) b += items[i][j];
        if (k_on > 0) {
            int fresh = (added_before < n_items[i] ? added_before : n_items[i]) < k_on;   /* 이 틱에 하나 더해졌다 */
            snprintf(buf, sizeof buf, "+%d", b);
            px_tag(p, x + colw / 2 + pw / 2 + 2, base - hgt - 11, 10, TS_T, buf, fresh ? PAPER : ACC, INK, 1);
        }
        if (chase) {
            /* 추격: 3D 싸움에 들고 갈 체력. 공개 전에는 추격 전의 체력(물린 사람은 하나 더)이 차 있고, 공개 때 물린 사람의
             * 하트 하나가 비며 그 오른쪽에 "-1" */
            int bit = !r->passed[i], hp = r->lives[i] < 0 ? 0 : r->lives[i], before = hp + bit, nh = before > 3 ? before : 3;
            if (nh > 5) nh = 5;
            int hx = x + colw / 2 - (nh * 9 - 1) / 2;
            for (int hh = 0; hh < nh; hh++)
                px_heart(p, hx + hh * 9, base + 6, hh < (shown ? hp : before), BAD, INK, darken(PAPER, 0.4f));
            if (shown && bit) {
                tx_ink_t mk = { (rgb_t){ 0xff, 0x5a, 0x6e }, INK, 1, 1, 1 };
                tx(p, (float)(hx + nh * 9 + 1), (float)base + 5.0f, TS_T, "-1", &mk);
            }
        } else {
            for (int hh = 0; hh < 3; hh++)                 /* 남은 기회 */
                px_heart(p, x + colw / 2 - 14 + hh * 9, base + 6, shown ? hh < r->lives[i] : 0, BAD, INK, darken(PAPER, 0.4f));
        }
    }
    if (chase) {                                           /* 하트 줄의 이름(단상들의 오른쪽, 하트와 같은 높이) */
        tx_ink_t lk = { PAPER, INK, 1, 1, 1 };
        tx(p, (float)(x0 + total + 14), (float)base + 5.0f, TS_T, FX_END_CHASE_HP, &lk);
    }
    /* 초파리 깃발과 안내(추격 판정에는 없다) */
    if (!chase) {
        snprintf(buf, sizeof buf, "초파리 %d점", round_i(fly_v * count));
        tx_ink_t fk = tink(FLY_HI);
        const char *hint = "이 선을 넘으면 통과";
        tx_ink_t hk = { PAPER, INK, 1, 1, 1 };             /* 판 없이 어두운 테와 아래 그림자 */
        int lw = (int)ceilf(tx_w(TS_T, buf)), hw2 = (int)ceilf(tx_w(TS_T, hint)) + 3, fxp = x0 + total + 8;
        int right = (bg & 3) == 3 ? PX_GW - 7 : PX_GW - 2, need = lw + 24 > hw2 + 1 ? lw + 24 : hw2 + 1;   /* 전구 테두리 안쪽까지 */
        if (fxp + need > right) fxp = right - need;
        px_spiky(p, fxp, fly_y - 7, lw + 22, 15, FLY_DARK, BAD, 2);
        px_sprite(p, "fly_idle", 0, fxp + 3, fly_y - 6, FLY_DARK, INK, NULL, NULL);
        tx(p, (float)(fxp + 19), (float)fly_y - TS_T * 0.5f, TS_T, buf, &fk);
        tx(p, (float)fxp + 1.0f, (float)fly_y + 11.0f, TS_T, hint, &hk);
    }

    /* 사진 판정의 돋보기: 공개 앞 8틱, 붙은 사람마다 단상 꼭대기와 초파리 선에. 처음 세 틱에 배율이 1.3 -> 2배로 오른다 */
    int lz = fx_end_lens(te, photo);
    if (lz >= 0) {
        int rr = (colw + gap) / 2 - 3;
        if (rr > 18) rr = 18;
        for (int i = 0; i < n; i++) {
            if (!fx_end_close_i(r, i)) continue;
            /* 단상 앞으로 초파리 선을 한 줄 긋고(테 안에서만), 선과 단상 꼭대기가 함께 들어오는 배율(2배까지)로 키운다 */
            int cy = (lens_top[i] + fly_y) / 2, half = abs(lens_top[i] - fly_y) / 2 + 3;
            double want = (double)(rr - 3) / (double)half, zoom = want < 2.0 ? want : 2.0;
            if (zoom < 1.2) zoom = 1.2;
            zoom = 1.0 + (zoom - 1.0) * (double)(lz < 2 ? lz + 1 : 3) / 3.0;   /* 처음 세 틱에 배율이 오른다 */
            px_rect(p, lens_x[i] - rr, fly_y, 2 * rr + 1, 1, BAD);
            lens(p, lens_x[i], cy, rr, zoom);
        }
        tx_ink_t lk = { ACC, INK, 1, 1, 1 };
        tx_c(p, (float)(x0 + total / 2), 38.0f, TS, "사진 판정!", &lk);
    }

    /* 왼쪽 아래: 시프봇과 말풍선(점수 차이, 다음에 가는 곳) */
    int sw2, sh2;
    px_sprite_size("sipbot_face", &sw2, &sh2);
    int frame = me < 0 || !shown ? 0 : (won ? 2 : 3);      /* 결과가 뜨기 전에는 표정을 짓지 않는다 */
    int cheer = jk > 0 && (jm / 4) % 2;                    /* 대당첨: 시프봇이 4틱마다 뛰고 머리 둘레가 반짝인다 */
    px_sprite(p, "sipbot_face", frame, 3, PX_GH - 3 - sh2 - 2 * cheer, INK, INK, NULL, NULL);
    if (jk > 0) {
        static const int tw[2][3][2] = { { { 58, 8 }, { 56, 30 }, { -1, 22 } }, { { 60, 20 }, { -1, 10 }, { 54, 40 } } };
        for (int i = 0; i < 3; i++) {
            int tx0 = 3 + tw[cheer][i][0], ty0 = PX_GH - 3 - sh2 + tw[cheer][i][1];
            px_rect(p, tx0 - 3, ty0 - 1, 7, 3, INK); px_rect(p, tx0 - 1, ty0 - 3, 3, 7, INK);
            px_rect(p, tx0 - 2, ty0, 5, 1, ACC); px_rect(p, tx0, ty0 - 2, 1, 5, ACC);
        }
    }
    if (me >= 0 && shown) {
        char l1[40], l2[40] = "";
        int diff = round_i((double)r->score[me]) - round_i((double)r->fly_score);
        if (draw) snprintf(l1, sizeof l1, "동점이에요!");
        else if (won) snprintf(l1, sizeof l1, "%d점 더!", diff);
        else if (diff == 0) snprintf(l1, sizeof l1, "연장전에서 졌어요");   /* 같은 점수인데 졌다(fx_end_ot_lost) */
        else snprintf(l1, sizeof l1, "%d점 모자라요", diff < 0 ? -diff : diff);
        if (r->next[me] == NEXT_FIGHT) {                   /* 보스전 1페이즈(추격): 점수 차이 대신 물렸는지와 다음 */
            snprintf(l1, sizeof l1, "%s", won ? "안 물렸어요!" : "물렸어요...");
            snprintf(l2, sizeof l2, "%s", won ? "3D 싸움 가요!" : "체력 -1로 3D 싸움");
        }
        else if (r->next[me] == NEXT_BOSS) snprintf(l2, sizeof l2, "보스전 가요!");
        else if (r->next[me] == NEXT_SPECTATE) snprintf(l2, sizeof l2, "보스전 관전");
        else if (r->next[me] == NEXT_ROUND && r->lives[me] == 0) snprintf(l2, sizeof l2, "부활전이에요");
        float w1 = tx_w(TS_T, l1), w2 = tx_w(TS_T, l2);
        int bw = (int)ceilf(w1 > w2 ? w1 : w2) + 8;
        if (bw < 46) bw = 46;
        rgb_t c1 = draw ? darken(DRAW_C, 0.5f) : (won ? darken(GOOD, 0.45f) : darken(BAD, 0.25f));
        bubble(p, 2, PX_GH - 3 - sh2 - (l2[0] ? 26 : 17), bw, l1, c1, l2, INK, 26);
    }

    /* 왼쪽 위: 내 보너스 영수증. 본 점수를 다 센 뒤 한 줄씩 미끄러져 들어오고, 밑의 합계가 그만큼 오른다 */
    if (me >= 0 && n_items[me] > 0 && added > 0) {
        static const char *const what[4] = { "역전승", "퍼펙트", "피버", "연승" };
        struct { char s[32]; int v; } it[4];
        int nl = 0, sum = 0;
        const int has[4] = { r->bonus_comeback[me], r->bonus_perfect[me], r->bonus_fever[me], r->bonus_streak[me] };
        for (int g = 0; g < 4; g++) {
            if (has[g] <= 0) continue;
            if (g == 2) snprintf(it[nl].s, sizeof it[nl].s, "피버 X%d", r->max_combo[me]);
            else if (g == 3) snprintf(it[nl].s, sizeof it[nl].s, "%d연승", r->streak[me]);
            else snprintf(it[nl].s, sizeof it[nl].s, "%s", what[g]);
            it[nl++].v = has[g];
        }
        int w = 62, x = (bg & 3) == 3 ? 8 : 3, h = 12 + nl * 11 + 22, y = (bg & 3) == 3 ? 8 : 3;   /* 전구 테두리 안쪽에 */
        px_plate(p, x, y, w, h, PAPER, INK, 2);
        tx_ink_t ik = tink(INK), vk = tink(darken(ACC2, 0.35f));   /* 흰 판 위의 주황 글자는 어둡게(대비 4.5:1 이상) */
        tx(p, (float)x + 4.0f, (float)y + 2.5f, TS_T, "보너스", &ik);
        int yy = y + 13;
        for (int i = 0; i < nl; i++, yy += 11) {
            int age = bonus_age(te, nb, i, photo);
            if (age < 0) continue;
            float dx = (float)(6 - 2 * age);                   /* 3틱 동안 오른쪽에서 미끄러져 들어온다 */
            sum += it[i].v;
            tx(p, (float)x + 4.0f + dx, (float)yy - 0.5f, TS_T, it[i].s, &ik);
            snprintf(buf, sizeof buf, "+%d", it[i].v);
            tx_r(p, (float)(x + w - 4) + dx, (float)yy - 0.5f, TS_T, buf, &vk);
        }
        px_rect(p, x + 3, yy, w - 6, 1, INK);                  /* 합계: 한 단계 크게, 더해질 때마다 오른다 */
        tx(p, (float)x + 4.0f, (float)yy + 3.0f, TS_T, "랭킹에", &ik);
        tx(p, (float)x + 4.0f, (float)yy + 11.0f, TS_T, "더해요", &ik);
        snprintf(buf, sizeof buf, "+%d", sum);
        pf_ink_t nk = ink_num(ACC, ACC2, INK);
        px_num_r(p, x + w - 4, yy + 4, buf, &nk);
    }
}
