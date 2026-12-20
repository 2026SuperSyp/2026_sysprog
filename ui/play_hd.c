/* 미니게임 진행 화면(픽셀 그림). 글자 칸으로 보낼 때는 ui/compose.c가 240x134에 그린다(그쪽은 그대로다).
 *
 * 그림을 288x160칸 격자로 본다(ui/arcade.h). 자리는 격자 칸으로 적는다.
 *   바탕        하늘색 한 색 계열 무대에 큰 원 몇 개(무늬가 차분해서 어두운 게임 칸이 또렷하다)
 *   위 띠       왼쪽: 조작 키(자판과 하는 일), 그 밑 줄에 콤보 딱지. 가운데: 남은 시간(소수 한 자리)과 라운드.
 *               오른쪽: TAB 안내, 그 밑 줄에 초파리와의 점수 차이(앞뒤가 바뀐 순간에는 "역전!", "추월당함!")
 *   가운데      내 칸(그 사람 색의 굵은 틀) | 초파리 칸(짙은 보라 틀). 두 틀의 윗변을 남은 시간만큼의 도화선이 지난다
 *   아래        틀 밑의 큰 명찰: 내 것은 "나" 깃발, 남은 기회(하트), 점수. 초파리 것은 톱니 판에 점수
 *   오른쪽 열   진행자 시프봇(말풍선으로 응원하거나 놀란다)과 다른 사람의 명찰, 맨 밑에 초파리 뇌.
 *               TAB으로 시프봇 자리에 다른 사람의 칸(반 크기)이나 키보드 치는 초파리를 볼 수 있다
 *   뇌 연출     뇌 칸(진짜 뉴런 자리로 그린 뇌와 발화 띠)에서 초파리 칸과 오른쪽 열 사이의 빈 띠를 지나 초파리 몸까지 두 가닥
 *               광섬유가 이어지고, 감각과 명령이 빛 알갱이로 오간다(ui/brain_fx.c)
 *   보상 연출   득점의 "+N", 콤보 마디(3, 5, 10, 20), 역전, 마지막 10초의 시간 판과 도화선 눈금(ui/fx_hud.c).
 *               피버에는 하늘이 달아오르고(10콤보 속도선, 20콤보 밤하늘, 30콤보 네온 전광판) 큰 글자가 위 띠를 가로지른다
 * 덧그림은 글자 칸 화면(ui/compose.c)과 같은 때에 같은 것을 띄운다: 게임이 시작하고 1초의 할 일 한 마디, 마지막 3초의
 * 큰 초, 득점과 실점의 테두리 깜빡임과 불꽃, 피버의 무지개 테두리, 가만히 있는 사람에게 할 일과 조작 키, 뛰는 중이 아닌
 * 사람에게 부활과 넘기기 안내, 빨리 감기, 관전 띠.
 * 칸 안 손맛(ui/fx_pane.c): 판정 한 마디의 도장, 맞은 대상의 흰 실루엣과 멈춤과 흔들림, 알갱이, 의성어, 자국, 초파리의 기호.
 *
 * 바탕(하늘과 원)은 그림 크기가 바뀔 때만 그려 두고 장마다 옮긴다. 도화선의 불꽃은 2틱마다 바뀐다(보내는 양을 줄인다). */
#include "ui/arcade.h"
#include "ui/brain_fx.h"
#include "ui/fx_big.h"
#include "ui/fx_hud.h"
#include "ui/fx_pane.h"
#include "ui/snd_cue.h"
#include "core/combo.h"
#include "brain.h"
#include "brain/brain_host.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* 자리(격자 칸) */
#define T    5                   /* 게임 칸 틀의 두께 */
#define MX   ART_PLAY_ME_X       /* 내 칸의 왼쪽 */
#define FX   120                 /* 초파리 칸의 왼쪽 */
#define PY   ART_PLAY_ME_Y       /* 두 칸의 위 */
#define CX   225                 /* 오른쪽 열 */
#define CW   60
#define TIMER_CX (MX + PANE_W + T + 3)     /* 남은 시간 판의 가운데(두 칸 사이) */
#define PLATE_Y  (PY + PANE_H + T + 3)     /* 틀 밑 명찰의 위 */
#define BRAIN_Y  (PX_GH - 2 - BRAIN_PANEL_H)

/* 색 */
static const rgb_t INK = { 0x1c, 0x16, 0x30 }, PAPER = { 0xff, 0xff, 0xff }, ACC = { 0xff, 0xd8, 0x2a }, ACC2 = { 0xff, 0x7c, 0x1c },
                   GOOD = { 0x2e, 0xc2, 0x4e }, BAD = { 0xf0, 0x2c, 0x44 }, FLY_DARK = { 0x4a, 0x16, 0x5c }, FLY_HI = { 0xff, 0xa6, 0xb8 },
                   PANEL = { 0x26, 0x2a, 0x6a }, BEZEL = { 0x3a, 0x40, 0x96 }, SKY = { 0x4c, 0xbe, 0xf8 }, SKY_B = { 0x74, 0xcf, 0xff },
                   SKY_C = { 0x9a, 0xdc, 0xff }, FUSE_A = { 0xf4, 0xc0, 0x78 }, FUSE_B = { 0xc4, 0x84, 0x44 },
                   HOT = { 0xff, 0xf0, 0x40 }, HOT2 = { 0xff, 0x60, 0x20 }, PURPLE = { 0x9a, 0x5a, 0xe8 }, GRAY = { 0x9a, 0xa0, 0xb4 };
const rgb_t ARCADE_SEAT[3] = { { 0x16, 0x8c, 0xe8 }, { 0x3e, 0xc0, 0x34 }, { 0xff, 0x5a, 0xa2 } };

/* 어두운 판 위의 글자에 쓰는 밝은 빨강(BAD는 어두운 판에서 대비가 4.5:1에 못 미친다), 관전 띠의 판 */
static const rgb_t BAD_T = { 0xff, 0x5a, 0x6e }, PURPLE_D = { 0x5a, 0x2e, 0xa8 };

/* 매끈한 글자의 크기(격자 칸, 한글 한 글자 칸의 높이). 1440x804(칸 5픽셀)에서 TS는 35픽셀, 960x536(칸 3픽셀)에서 21픽셀 */
#define TS   7.0f                /* 쪽지, 이름, 말풍선 */
#define TS_T 6.5f                /* 높이 10칸 판 위의 글 */
#define TS_S 6.0f                /* 남은 시간 판의 라운드, "점" */

static pf_ink_t ink_num(rgb_t top, rgb_t bot) { return (pf_ink_t){ top, bot, INK, INK, 1, 1 }; }
static tx_ink_t tink(rgb_t c) { return (tx_ink_t){ c, INK, 1, 0, 0 }; }
static rgb_t lighten(rgb_t c, float k) { return hd_mix(c, PAPER, k); }
static rgb_t darken(rgb_t c, float k) { return hd_mix(c, (rgb_t){ 0, 0, 0 }, k); }

/* ---- 자리 계산(검사가 부른다) ---- */
int art_play_pane_xy(int img_w, int img_h, int px, int py, int *x, int *y)
{
    int s = px_scale(img_w), ox = (img_w - PX_GW * s) / 2, oy = (img_h - PX_GH * s) / 2;
    if (px < ox || py < oy) return 0;
    int gx = (px - ox) / s - MX, gy = (py - oy) / s - PY;
    if (gx < 0 || gy < 0 || gx >= PANE_W || gy >= PANE_H) return 0;
    *x = gx;
    *y = gy;
    return 1;
}

/* ---- 바탕: 하늘과 큰 원. 그림 크기가 바뀔 때만 그린다 ----
 * 하늘은 다섯이다(ui/fx_hud.h의 피버): 보통의 파란 하늘, 피버의 달아오른 하늘(위는 분홍, 아래는 주황), 콤보 단계의 하늘 셋
 * (10 속도선, 20 밤하늘, 30 네온 전광판. 그림은 ui/fx_big.h의 4). 바뀔 때는 아래에서 위로 세 걸음에 바뀐다 */
static brain_fx_geo_t fx_geo(void);

/* 콤보 단계의 하늘(FXH_SKY_*)을 ui/fx_big.c의 하늘 번호로. 단계의 하늘이 아니면 0 */
static int tier_sky(int sky)
{
    return sky == FXH_SKY_SPEED ? FXB_SKY_SPEED : (sky == FXH_SKY_NIGHT ? FXB_SKY_NIGHT : (sky == FXH_SKY_NEON ? FXB_SKY_NEON : 0));
}

static void sky_draw(px_t *p, int sky)
{
    int x0, y0, w, h;
    px_bounds(p, &x0, &y0, &w, &h);
    static const int C[7][3] = { { 20, 20, 34 }, { 70, 150, 26 }, { 150, 40, 22 }, { 250, 30, 40 }, { 236, 130, 30 }, { 120, 100, 14 }, { 196, 150, 18 } };
    if (tier_sky(sky)) {                                   /* 어두운 하늘에서 밝은 테를 두를 틀: 두 칸과 뇌 칸 */
        brain_fx_geo_t g = fx_geo();
        const int fr[3][4] = { { MX - T, PY - T, PANE_W + 2 * T, PANE_H + 2 * T }, { FX - T, PY - T, PANE_W + 2 * T, PANE_H + 2 * T },
                               { g.bx - 2, BRAIN_Y - 2, BRAIN_PANEL_W + 4, BRAIN_PANEL_H + 4 } };
        if (fxb_combo_sky_base(p, tier_sky(sky), fr, 3)) return;
    }
    if (sky == FXH_SKY_FEVER) {
        static const rgb_t warm[6] = { { 0xff, 0x6e, 0xb4 }, { 0xff, 0x7c, 0xa4 }, { 0xff, 0x8c, 0x90 }, { 0xff, 0x9c, 0x7a },
                                       { 0xff, 0xac, 0x62 }, { 0xff, 0xbc, 0x4c } };
        px_bands(p, x0, y0, w, h, warm, 6);
        for (int k = 0; k < 7; k++) px_disc(p, C[k][0], C[k][1], C[k][2], lighten(warm[k % 6], k % 2 ? 0.18f : 0.3f), lighten(warm[k % 6], k % 2 ? 0.18f : 0.3f));
        return;
    }
    px_rect(p, x0, y0, w, h, SKY);
    for (int k = 0; k < 7; k++) px_disc(p, C[k][0], C[k][1], C[k][2], k % 2 ? SKY_B : SKY_C, k % 2 ? SKY_B : SKY_C);
}

static const uint8_t *sky_cached(image_t *im, int sky)
{
    static uint8_t *bg[FXH_SKY_N];
    static int bg_w[FXH_SKY_N], bg_h[FXH_SKY_N];
    size_t n = (size_t)im->w * (size_t)im->h * 3;
    if (sky < 0 || sky >= FXH_SKY_N) sky = 0;
    if (bg[sky] && bg_w[sky] == im->w && bg_h[sky] == im->h) return bg[sky];
    px_t P = px_begin(im);
    sky_draw(&P, sky);
    uint8_t *q = realloc(bg[sky], n);
    if (!q) return NULL;
    memcpy(q, im->px, n);
    bg[sky] = q; bg_w[sky] = im->w; bg_h[sky] = im->h;
    return q;
}

static void background(image_t *im)
{
    int from;
    float fill;
    int sky = fx_hud_sky(&from, &fill);
    const uint8_t *a = sky_cached(im, sky);
    if (!a) return;                                      /* 그려 둘 곳이 없다: im에 바로 그린 하늘이 그대로 있다 */
    if (fill >= 1.0f || from == sky) { memcpy(im->px, a, (size_t)im->w * (size_t)im->h * 3); return; }
    const uint8_t *b = sky_cached(im, from);
    a = sky_cached(im, sky);
    if (!a || !b) return;
    size_t row = (size_t)im->w * 3;
    int split = im->h - (int)((float)im->h * fill);      /* 이 줄부터 아래가 새 하늘 */
    memcpy(im->px, b, row * (size_t)split);
    memcpy(im->px + row * (size_t)split, a + row * (size_t)split, row * (size_t)(im->h - split));
}

/* ---- 위 띠 ---- */
/* 조작 키: 묶음마다 자판들과 하는 일. 왼쪽 위에서 시작해 [x0, x1) 안에서 다음 줄로 넘어간다. rows는 쓸 수 있는 줄 수 */
static void controls(px_t *p, const hud_t *h, int x0, int x1, int y0, int rows, int blink)
{
    keycap_group_t g[KEYCAP_GROUPS];
    int n = keycap_parse(h->controls, h->verb, g), x = x0, row = 0;
    uint64_t down = h->keys ? h->keys->down : 0;
    rgb_t col = blink ? ACC : PAPER;
    for (int i = 0; i < n && row < rows; i++) {
        int kw = 0;
        for (int k = 0; k < g[i].n; k++) kw += px_keycap(NULL, 0, 0, g[i].key[k], 0, PAPER, INK, ACC) + 1;
        int tw = px_tag(NULL, 0, 0, 9, TS_T, g[i].what, INK, col, 1);
        if (x > x0 && x + kw + tw > x1) { row++; x = x0; }          /* 묶음째 다음 줄로 */
        if (row >= rows) break;
        for (int k = 0; k < g[i].n; k++) {
            int bit = keycap_bit(g[i].key[k]);
            x += px_keycap(p, x, y0 + row * 10, g[i].key[k], bit >= 0 && ((down >> bit) & 1u), PAPER, INK, ACC) + 1;
        }
        char what[48];
        utf8_copy(what, sizeof what, g[i].what);
        if (x + tw > x1) {                                           /* 키만으로 줄이 찼다: 하는 일은 다음 줄에, 줄이 없으면 줄여서 */
            if (row + 1 < rows) { row++; x = x0; }
            else tx_fit(TS_T, g[i].what, (float)(x1 - x - 6), what, sizeof what);
        }
        x += px_tag(p, x, y0 + row * 10, 9, TS_T, what, INK, col, 1) + 4;   /* 하는 일은 자판 옆 어두운 판 위에(팀장 결정) */
    }
}

/* 콤보 딱지(콤보 2 이상, 피버가 시작된 1초 동안 "피버!", 콤보 3 이상이 끊기면 "끊김"). 그린 줄 수(0 또는 1) */
static int combo_chip(px_t *p, const juice_view_t *j, int x, int y)
{
    char buf[24];
    if (j->combo >= 2) {
        int shout = j->fever && j->fever_age < 20;
        static const rgb_t warm[4] = { { 0xff, 0xd8, 0x2a }, { 0xff, 0x7c, 0x1c }, { 0xff, 0x8f, 0xc8 }, { 0xff, 0xff, 0xff } };
        if (shout) snprintf(buf, sizeof buf, "피버!");
        else snprintf(buf, sizeof buf, "콤보 X%d", j->combo);
        rgb_t bg = j->combo >= FEVER_AT ? ACC2 : (j->combo >= 3 ? ACC : PAPER);
        if (shout) bg = warm[(j->tick / 2) % 4];
        int jump = j->gain_age < 3;
        if (j->gain_age == 0) bg = PAPER;
        int w = px_tag(p, x, y - jump, 10, TS_T, buf, bg, INK, 1);
        /* 끊기기까지 남은 시간: 딱지 밑의 줄이 줄어든다 */
        px_rect(p, x + 1, y + 9 - jump, (w - 2) * j->window / COMBO_WINDOW, 1, j->fever ? (rgb_t){ 0xff, 0x8f, 0xc8 } : INK);
        return 1;
    }
    if (j->break_age < 16 && j->broken >= 3) {
        px_tag(p, x, y, 10, TS_T, "끊김", INK, j->break_age < 2 ? BAD_T : GRAY, 1);
        return 1;
    }
    return 0;
}

/* 남은 시간 판: 초시계, 남은 초(소수 한 자리), 라운드("2/4" 밑에 "판", 보스전 추격은 "보스전" 한 줄).
 * 너비는 숫자가 바뀌어도 그대로 둔다(옆의 것이 움직이지 않게): 숫자는 "88.8", 라운드는 "판 수/판 수"의 너비로 잰다 */
#define TIMER_NUM_X 14                                     /* 판의 왼쪽 끝에서 숫자까지 */
#define TIMER_CLOCK_W(nw) (TIMER_NUM_X + (nw) + 3)         /* 판의 초시계와 숫자 몫의 너비(가로지르는 큰 글자가 이 뒤로 지난다) */
#define LATE_TEXT "x1.2"                                   /* 마지막 10초의 배율(core/late.h의 LATE_EXTRA). 판 수 밑의 "판" 자리에 */
static int timer_w(int n_rounds, int phase2, int *num_w, int *round_w)
{
    char buf[16];
    pf_ink_t k = ink_num(PAPER, PAPER);
    snprintf(buf, sizeof buf, "%d/%d", n_rounds, n_rounds);
    int nw = px_num(NULL, 0, 0, "88.8", &k), rw = (int)ceilf(tx_w(TS_S, phase2 ? "보스전" : buf));   /* 보스전은 한 줄로 */
    if (rw < (int)ceilf(tx_w(TS_S, "보스"))) rw = (int)ceilf(tx_w(TS_S, "보스"));
    if (!phase2 && rw < (int)ceilf(tx_w(TS_S, LATE_TEXT))) rw = (int)ceilf(tx_w(TS_S, LATE_TEXT));   /* 마지막 10초의 "x1.2" */
    if (num_w) *num_w = nw;
    if (round_w) *round_w = rw;
    return TIMER_NUM_X + nw + 3 + rw + 3;
}

void art_play_time_text(const hud_t *h, char *buf, size_t n)
{
    if (h->time_hidden) { snprintf(buf, n, "--"); return; }
    int left = h->ticks_left > 0 ? h->ticks_left : 0, tenths = (left + 1) / 2;   /* 20틱이 1초: 0.1초 단위 */
    snprintf(buf, n, "%d.%d", tenths / 10, tenths % 10);
}

/* part: TIMER_ALL 다, TIMER_PLAIN 판 수 없이(가로지르는 큰 글자가 그 위를 지나거나 머무는 동안),
 * TIMER_CLOCK 초시계와 숫자 몫만 판으로(가로지르는 큰 글자 위에 얹는다) */
enum { TIMER_ALL, TIMER_PLAIN, TIMER_CLOCK };
static rgb_t gold_frame(const hud_t *h);                   /* 골든 타임의 금빛(아래) */
static void timer(px_t *p, const hud_t *h, int n_rounds, int phase2, int part)
{
    char buf[16];
    int left = h->ticks_left > 0 ? h->ticks_left : 0;
    float frac = h->n_ticks > 0 ? (float)left / (float)h->n_ticks : 0.0f;
    art_play_time_text(h, buf, sizeof buf);
    if (h->time_hidden) { left = 1 << 20; frac = 1.0f; }  /* 길이를 모를 때는 가득 남은 모습(빨갛게 하지 않는다) */
    int last = left < 60;
    fxh_timer_t L = fx_hud_timer();                        /* 마지막 10초: 따뜻한 테로 키우고 숫자를 주황으로(ui/fx_hud.c) */
    rgb_t top = last ? BAD : PAPER, bot = last ? BAD : (L.last10 ? ACC2 : (frac < 0.34f ? ACC : lighten(ACC, 0.5f)));
    if (L.flash) top = bot = INK;                          /* 10초에 막 들어섰다: 판을 한 번 밝게 뒤집는다 */
    pf_ink_t k = ink_num(top, bot);
    if (L.flash) { k.line = ACC; k.shadow = darken(ACC, 0.3f); }   /* 윤곽선이 숫자 사이를 메우지 않게 판의 색으로 */
    int nw, rw, pw = timer_w(n_rounds, phase2, &nw, &rw), x0 = TIMER_CX - pw / 2, dw = part == TIMER_CLOCK ? TIMER_CLOCK_W(nw) : pw;
    if (L.last10) px_plate(p, x0 - 2, 0, dw + 4, 21, L.pulse ? HOT2 : ACC2, INK, 0);
    px_plate(p, x0, 0, dw, 19, L.flash ? ACC : PANEL, INK, 2);
    px_watch(p, x0 + 3, 3, last || L.last10 ? BAD : lighten(PANEL, 0.75f), INK);
    px_num_c(p, x0 + TIMER_NUM_X + nw / 2, 2 - L.beat, buf, &k);
    if (part != TIMER_ALL) return;
    tx_ink_t lk = tink(L.flash ? INK : PAPER);
    float cx = (float)(x0 + pw - 3) - (float)rw * 0.5f;
    if (phase2) {                                          /* 보스전(추격): 판 수 대신 "보스전" 한 줄(두 줄로 끊지 않는다) */
        tx_c(p, cx, 6.0f, TS_S, "보스전", &lk);
        return;
    }
    snprintf(buf, sizeof buf, "%d/%d", h->round, n_rounds > 0 ? n_rounds : h->round);
    tx_c(p, cx, 2.0f, TS_S, buf, &lk);
    if (L.last10 && h->late_bonus) {                       /* 마지막 10초에 늘어난 점수는 1.2배(core/late.h): "판" 대신 */
        tx_ink_t xk = tink(L.flash ? INK : ACC);
        tx_c(p, cx, 10.0f, TS_S, LATE_TEXT, &xk);
    } else if (h->gold == 2) {                             /* 골든 타임: 늘어난 점수가 두 배(core/late.h) */
        tx_ink_t xk = tink(gold_frame(h));
        tx_c(p, cx, 10.0f, TS_S, "x2", &xk);
    } else {
        tx_c(p, cx, 10.0f, TS_S, "판", &lk);
    }
}

/* 판의 마지막 두 틱(남은 틱 1, 0)이다. 이 장이 판정 앞의 멈춘 화면(ui/fx_end.h의 TIME UP!, FINISH!)으로 잡히므로, 지나가는
 * 연출(칸 안 손맛의 도장, 알갱이, 의성어, 기호, 흰 실루엣과 멈춘 칸, 보상 연출의 "+N"과 큰 글자, 득점의 불꽃)은 그리지 않고
 * 칸과 점수만 남긴다. 판정 메시지가 마지막 화면보다 한 틱 먼저 닿을 수 있어 두 틱이다. 카운트다운(길이를 모름)은 아니다 */
static int settling(const hud_t *h) { return !h->time_hidden && h->n_ticks > 0 && h->ticks_left <= 1; }

/* ---- 칸과 덧그림 ---- */
static const rgb_t RAINBOW[8] = { { 0xf0, 0x2c, 0x44 }, { 0xff, 0x7c, 0x1c }, { 0xff, 0xd8, 0x2a }, { 0x3e, 0xc0, 0x34 },
                                  { 0x2e, 0xe0, 0xf0 }, { 0x16, 0x8c, 0xe8 }, { 0x9a, 0x5a, 0xe8 }, { 0xff, 0x5a, 0xa2 } };

/* 틀의 바깥 둘레(두께 t - 1)를 무지개로. 색 띠가 틱마다 돈다 */
static void rainbow_frame(px_t *p, int x, int y, int w, int h, int t, int tick)
{
    int X = x - t + 1, Y = y - t + 1, W = w + 2 * t - 2, H = h + 2 * t - 2, k = 0;
    #define RB(i) RAINBOW[(((i) / 6 - tick) % 8 + 8) % 8]
    for (int i = 0; i < W; i++, k++) { px_rect(p, X + i, Y, 1, t - 2, RB(k)); px_rect(p, X + W - 1 - i, Y + H - (t - 2), 1, t - 2, RB(k + W + H)); }
    for (int i = 0; i < H; i++, k++) { px_rect(p, X + W - (t - 2), Y + i, t - 2, 1, RB(k)); px_rect(p, X, Y + H - 1 - i, t - 2, 1, RB(k + W + H)); }
    #undef RB
}

/* 득점의 불꽃(글자 칸 화면과 같은 자리와 때: ui/compose.c) */
static uint32_t mix(uint32_t x, uint32_t y, uint32_t f)
{
    uint32_t h = (x * 73856093u) ^ (y * 19349663u) ^ (f * 83492791u);
    h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
    return h;
}

static void spark(px_t *p, int side, uint32_t h, int a, int combo)
{
    rgb_t col = PAPER;
    if (a >= 2) col = combo >= FEVER_AT ? RAINBOW[(h >> 20) % 8] : ((h >> 20) % 3 == 0 ? PAPER : (combo >= 3 ? ACC : GOOD));
    int inset = 1 + (int)(h % 6), x = side ? MX + PANE_W - 3 - inset : MX + inset;
    int y = PY + PANE_H - 20 - (int)((h >> 4) % 50) - a * (2 + (int)((h >> 10) % 3));
    if (((h >> 13) + (uint32_t)a) % 3 == 0) x += side ? -1 : 1;
    if (y <= PY + 14) return;
    int sz = a < 7 && (h >> 16) % 3 != 0 ? 2 : 1;
    px_rect(p, x, y, sz, sz, col);
    if (y + sz + 1 < PY + PANE_H - 1) px_rect(p, x + sz / 2, y + sz, 1, 2, darken(col, 0.3f));
}

static void sparks(px_t *p, const juice_view_t *j)
{
    if (j->gain_age < 10) {
        int n = 4 + j->gain / 2 + j->combo / 2;
        if (n > 8) n = 8;
        uint32_t at = (uint32_t)(j->tick - j->gain_age);
        for (int side = 0; side < 2; side++)
            for (int k = 0; k < n; k++) {
                uint32_t h = mix(at, (uint32_t)(side * 16 + k), 41u);
                int a = j->gain_age - (int)((h >> 24) % 2);
                if (a >= 0) spark(p, side, h, a, j->combo);
            }
    }
    if (j->fever)
        for (int a = 0; a < 10 && a <= j->fever_age; a++)
            for (int side = 0; side < 2; side++) {
                uint32_t h = mix((uint32_t)(j->tick - a), (uint32_t)side, 97u);
                if ((h >> 28) % 2 == 0) spark(p, side, h, a, j->combo);
            }
}

/* 내 칸 위의 쪽지: 어두운 작은 판에 글 한 줄. 가로 가운데, 위 y. 높이를 돌려준다 */
static int note(px_t *p, int y, const char *s, rgb_t col)
{
    char fit[64];
    tx_fit(TS, s, (float)(PANE_W - 10), fit, sizeof fit);
    int w = px_tag(NULL, 0, 0, 11, TS, fit, INK, col, 1);
    px_tag(p, MX + (PANE_W - w) / 2, y, 11, TS, fit, INK, col, 1);
    return 12;
}

/* 할 일 한 마디를 내 칸 가운데에 두 배로(게임이 시작하고 1초). 넓으면 빈칸에서 두 줄로 */
static void shout(px_t *p, const char *s)
{
    char line[2][48];
    int n = 1;
    snprintf(line[0], sizeof line[0], "%s", s);
    pf_ink_t k = { PAPER, ACC, INK, INK, 1, 2 };             /* 윤곽선 한 겹, 그림자는 아래로: 두 배여도 획이 붙지 않는다 */
    const char *sp = strchr(s, ' ');
    if (px_text_x2(NULL, 0, 0, s, &k) > PANE_W - 4 && sp) {
        snprintf(line[0], sizeof line[0], "%.*s", (int)(sp - s), s);
        snprintf(line[1], sizeof line[1], "%s", sp + 1);
        n = 2;
    }
    int lh = 2 * pf_cap() + 6, y = PY + (PANE_H - n * lh) / 2;
    for (int i = 0; i < n; i++) px_text_x2(p, MX + PANE_W / 2, y + i * lh, line[i], &k);
}

/* ---- 골든 타임(core/late.h, hud->gold) ----
 * 1초 전: 위 띠의 알림 자리(점수 차이 딱지 자리)에 금빛 "?"가 8틱에 한 번 숨 쉬듯 오르내린다.
 * 3초 동안: 두 칸의 틀이 금빛(밝은 금빛과 짙은 금빛이 4틱씩 오간다), 시간 판의 "판" 자리에 "x2", 시작한 틱에 "골든 타임!"이
 * 위 띠를 가로지른다(ui/fx_hud.c) */
static const rgb_t GOLD_A = { 0xff, 0xd0, 0x3a }, GOLD_B = { 0xe8, 0xa4, 0x16 };

static rgb_t gold_frame(const hud_t *h) { return ((h->n_ticks - h->ticks_left) / 4) % 2 ? GOLD_B : GOLD_A; }

static void gold_soon(px_t *p, const hud_t *h, int x0, int x1)
{
    int t = h->n_ticks - h->ticks_left, rise = (t / 4) % 2;
    fxb_word(p, (x0 + x1) / 2, 1 - rise, "?", 2, -1, (rgb_t){ 0xff, 0xf0, 0x9a }, GOLD_B);
}

static void my_pane(px_t *p, const art_play_t *v, rgb_t seat)
{
    const hud_t *h = v->hud;
    const juice_view_t *j = &h->juice;
    int last = h->ticks_left < 60;
    /* 틀의 색: 앞뒤가 바뀐 순간(초록, 빨강), 마지막 3초(빨강과 노랑이 번갈아), 득점(초록)과 실점(빨강)의 깜빡임 */
    rgb_t body = h->gold == 2 ? gold_frame(h) : seat;      /* 골든 타임: 금빛 틀 */
    if (h->flip > 0) body = GOOD;
    else if (h->flip < 0) body = BAD;
    else if (j->on && j->loss_age < 4 && j->loss_age <= j->gain_age) body = BAD;
    else if (j->on && j->gain_age < 4) body = GOOD;
    else if (last && h->ticks_left > 0) body = (h->ticks_left / 5) % 2 ? BAD : ACC;
    px_frame(p, MX, PY, PANE_W, PANE_H, T, body, INK, PAPER);
    if (j->on && j->fever && !h->flip && !(j->loss_age < 4 || j->gain_age < 4)) rainbow_frame(p, MX, PY, PANE_W, PANE_H, T, j->tick);
    if (settling(h)) px_canvas(p, MX, PY, v->panes[v->me], 0);
    else fx_pane_draw(p, FXP_ME, MX, PY, v->panes[v->me]);  /* 멈춤, 흔들림, 흰 실루엣, 자국(ui/fx_pane.c) */
    /* 마지막 3초: 남은 초를 크게 센다. 초마다 앞의 반 초만 보인다 */
    int count = last && h->ticks_left > 0 && h->hint == 0 && !h->out && !h->fast && h->ticks_left % 20 >= 10;
    if (j->on && !settling(h)) sparks(p, j);
    if (h->verb_big && h->verb && h->verb[0]) shout(p, h->verb);
    if (count) {
        char buf[16];
        snprintf(buf, sizeof buf, "%d", h->ticks_left / 20 + 1);
        pf_ink_t k = ink_num(BAD, darken(BAD, 0.2f));
        k.sdy = 2;
        px_num_x2(p, MX + PANE_W / 2, PY + 16, buf, &k);
    }
    /* 가만히 있는 사람에게: 할 일과 조작 키를 칸 위쪽에 작게, 깜빡이며 */
    int blink = h->hint > 0 && ((h->hint - 1) / 8) % 2 == 0;
    if (h->hint > 0) {
        int y = PY + 2;
        if (h->verb && h->verb[0]) y += note(p, y, h->verb, blink ? ACC : PAPER);
        if (h->controls && h->controls[0] && tx_w(TS, h->controls) + 10.0f <= (float)PANE_W) note(p, y, h->controls, blink ? ACC : PAPER);
    }
    /* 뛰는 중이 아닌 사람에게: 지금 할 수 있는 일(되살아나기, 넘기기, 기다리기). 빨리 감는 동안에는 그것만 */
    char buf[48];
    if (h->fast) {
        note(p, PY + 15, "빨리 감는 중이에요", ACC);
    } else if (h->out) {
        int down = h->out == 2 && !h->skip, y = PY + 15;
        if (h->auto_secs > 0) snprintf(buf, sizeof buf, "%s %d", down ? "SPACE 넘기기" : "곧 넘어가요", h->auto_secs);
        else snprintf(buf, sizeof buf, "%s", down ? "SPACE 넘기기" : "다른 사람을 기다려요");
        if (down) y += note(p, y, "R 부활", GOOD);
        note(p, y, buf, down ? PAPER : GRAY);
    }
}

static void fly_pane(px_t *p, const art_play_t *v)
{
    const juice_view_t *j = &v->hud->juice;
    rgb_t body = v->hud->gold == 2 ? gold_frame(v->hud) : FLY_DARK;   /* 골든 타임: 초파리 칸도 금빛 틀 */
    if (j->on && j->fly_age < 2) body = BAD;               /* 초파리가 득점했다 */
    else if (j->on && j->fly_age < 4) body = (rgb_t){ 0x8a, 0x1e, 0x3c };
    px_frame(p, FX, PY, PANE_W, PANE_H, T, body, INK, PAPER);
    if (settling(v->hud)) px_canvas(p, FX, PY, v->fly, 0);
    else fx_pane_draw(p, FXP_FLY, FX, PY, v->fly);
}

/* ---- 명찰 ---- */
static void score_num(px_t *p, int xr, int y, int v, rgb_t top, rgb_t bot, rgb_t line, int pop, int slot)
{
    char buf[16];
    snprintf(buf, sizeof buf, "%d", v);
    tx_ink_t u = { PAPER, line, 1, 1, 0 };
    float uw = tx_r(p, (float)xr, (float)y + 6.0f, TS_S, "점", &u);
    pf_ink_t k = ink_num(pop == 1 ? PAPER : top, pop == 1 ? PAPER : (pop == 2 ? ACC : bot));
    k.line = line;
    int nx = xr - (int)ceilf(uw) - 1, nw = px_num_r(p, nx, y - (pop == 1), buf, &k);
    fx_hud_anchor(slot, nx - nw + 1, nx, y, 0);            /* 득점의 "+N"이 이 숫자 옆에서 떠오른다(ui/fx_hud.c) */
}

/* 블라인드 막판(core/late.h의 blind_window, hud->blind): 마지막 5초에는 초파리의 점수 대신 "???". 판 없이 윤곽선 글자로,
 * 밝은 회색과 어두운 회색이 4틱씩(8틱에 한 번) 오가며 숨 쉬듯 바뀐다. 점수 차이 딱지와 진행자의 말도 같은 회색으로 쉰다 */
static const rgb_t MIST_A = { 0xd6, 0xda, 0xe6 }, MIST_B = { 0x8e, 0x94, 0xaa };

static rgb_t mist(const hud_t *h) { return ((h->n_ticks - h->ticks_left) / 4) % 2 ? MIST_B : MIST_A; }

static void fly_mystery(px_t *p, int xr, int y, const hud_t *h)
{
    tx_ink_t k = { mist(h), INK, 1, 1, 1 };
    tx_r(p, (float)xr, (float)y, 12.5f, "???", &k);
}

static void plates(px_t *p, const art_play_t *v, rgb_t seat)
{
    const hud_t *h = v->hud;
    const juice_view_t *j = &h->juice;
    int x = MX - T - 1, w = PANE_W + 2 * T + 2, y = PLATE_Y, ph = PX_GH - 2 - PLATE_Y;
    px_plate(p, x, y, w, ph, seat, INK, 2);
    int lx = x + 3;
    tx_ink_t dk = tink(INK);
    if (v->watching) {                                     /* 관전: 깃발 대신 보고 있는 사람의 이름 */
        char nm[64];
        tx_fit(TS, v->watching, 44.0f, nm, sizeof nm);
        lx += 3 + (int)ceilf(tx(p, (float)lx + 1.0f, (float)y + ((float)ph - 2.0f - TS) * 0.5f, TS, nm, &dk));
    } else {
        px_plate(p, x + 3, y + 2, 15, ph - 5, ACC, INK, 1);
        tx_c(p, (float)x + 10.5f, (float)y + 2.0f + ((float)ph - 6.0f - 9.0f) * 0.5f, 9.0f, "나", &dk);
        lx = x + 21;
    }
    if (h->lives == 0) {                                   /* 기회가 없다: 이번 라운드는 부활전 */
        px_tag(p, lx, y + (ph - 2 - 10) / 2, 10, TS_T, "부활전", INK, ACC2, 1);
    } else if (h->lives > 0) {
        for (int i = 0; i < 3 || i < h->lives; i++) {
            if (i >= 5) break;
            px_heart(p, lx + i * 9, y + (ph - 2 - 8) / 2, i < h->lives, BAD, INK, darken(PAPER, 0.3f));
        }
    }
    int pop = j->on ? (j->gain_age < 2 ? 1 : (j->gain_age < 4 ? 2 : 0)) : 0;
    score_num(p, x + w - 4, y + (ph - 15) / 2, h->my_score, PAPER, lighten(seat, 0.6f), darken(seat, 0.6f), pop, v->me);

    /* 초파리: 악역의 톱니 판 */
    x = FX - T - 1;
    px_spiky(p, x, y - 1, w, ph + 2, FLY_DARK, BAD, 2);
    tx_ink_t fk = tink(FLY_HI);
    tx(p, (float)x + 4.0f, (float)y + ((float)ph - 2.0f - 9.0f) * 0.5f, 9.0f, "초파리", &fk);
    if (h->blind) fly_mystery(p, x + w - 4, y + (ph - 15) / 2, h);   /* 마지막 5초: "???"(득점의 "+N"도 뜨지 않는다) */
    else score_num(p, x + w - 4, y + (ph - 15) / 2, h->fly_score, PAPER, FLY_HI, INK, 0, FXH_FLY);
}

/* 다른 사람의 작은 명찰: 이름, 남은 기회(하트 하나와 수), 점수. 높이 15 */
static void other_plate(px_t *p, int y, const art_play_t *v, int q, int hot)
{
    char buf[16], nm[64];
    rgb_t c = ARCADE_SEAT[v->color[q] % 3];
    if (hot) px_rect(p, CX - 1, y - 1, CW + 2, 17, ACC);  /* 지금 크게 보고 있는 사람 */
    px_plate(p, CX, y, CW, 15, c, INK, 2);
    tx_ink_t dk = tink(INK);
    snprintf(buf, sizeof buf, "%d", v->score[q]);
    pf_ink_t k = ink_num(PAPER, lighten(c, 0.6f));
    k.line = darken(c, 0.6f); k.sdy = 0;
    int sw = px_text(NULL, 0, 0, buf, &k);
    px_text(p, CX + CW - 2 - sw, y + 1, buf, &k);          /* 점수는 픽셀 숫자 */
    fx_hud_anchor(q, CX + CW - 2 - sw, CX + CW - 2, y + 1, 1);
    float room = (float)(CW - 7 - sw - 14);
    if (v->lives[q] < 0) room += 14.0f;
    tx_fit(TS_T, v->name[q] ? v->name[q] : "", room, nm, sizeof nm);
    float ny = (float)y + (13.0f - TS_T) * 0.5f;
    int nw = (int)ceilf(tx(p, (float)CX + 3.0f, ny, TS_T, nm, &dk));
    if (v->lives[q] >= 0) {
        px_heart_small(p, CX + 4 + nw, y + 4, v->lives[q] > 0 ? BAD : GRAY);
        snprintf(buf, sizeof buf, "%d", v->lives[q]);
        tx(p, (float)(CX + 12 + nw), ny, TS_T, buf, &dk);
    }
}

/* 뇌 연출(ui/brain_fx.c)의 자리. 광섬유는 초파리 칸 틀의 오른쪽 끝과 오른쪽 열 사이의 빈 띠(여섯 칸) 가운데로 지나간다 */
static brain_fx_geo_t fx_geo(void)
{
    int gap0 = FX + PANE_W + T, gap1 = CX - 1;
    return (brain_fx_geo_t){ .fx = FX, .fy = PY, .fw = PANE_W, .fh = PANE_H, .t = T,
                             .bx = CX + (CW - BRAIN_PANEL_W) / 2, .by = BRAIN_Y, .bw = BRAIN_PANEL_W, .bh = BRAIN_PANEL_H,
                             .lane_x = (gap0 + gap1) / 2 };
}

/* 뇌 칸(47x54): 진짜 뇌 모양과 발화 띠(ui/brain_fx.c) */
static void brain(px_t *p, const hud_t *h)
{
    brain_fx_geo_t g = fx_geo();
    int bx = g.bx;
    px_frame(p, bx, BRAIN_Y, BRAIN_PANEL_W, BRAIN_PANEL_H, 2, BEZEL, INK, BEZEL);
    brain_fx_panel(p, &g, h);
    /* 이름표. 행동의 원인 한 줄("DNp01 발화 → 도약!")이 떠 있으면 그것, 초파리의 한 마디가 있으면 그 자리에 */
    if (!settling(h) && brain_fx_cause_line(p, &g, 5.6f)) return;   /* 이름표보다 조금 작게: 선이 지나는 빈 띠를 덜 덮는다 */
    const char *say = h->fly_say && h->fly_say[0] ? h->fly_say : NULL;
    px_tag(p, bx - 2, BRAIN_Y - 10, 10, TS_T, say ? say : "초파리 뇌", say ? INK : FLY_DARK, say ? ACC : PAPER, 1);
}

/* 오른쪽 열의 맨 위: 왼쪽에 지금 보이는 것의 이름표, 오른쪽에 그것을 바꾸는 TAB 자판 */
static void column_head(px_t *p, const char *label, rgb_t tab, const hud_t *h)
{
    char nm[64];
    int kw = px_keycap(NULL, 0, 0, "TAB", 0, PAPER, INK, ACC);
    tx_fit(TS_T, label, (float)(CW - kw - 10), nm, sizeof nm);
    px_tag(p, CX + 2, 1, 10, TS_T, nm, tab, PAPER, 1);
    int down = h->keys && ((h->keys->down >> KEY_BIT_TAB) & 1u);
    px_keycap(p, CX + CW - kw, 1, "TAB", down, PAPER, INK, ACC);
}

/* 오른쪽 열. 진행자(시프봇)와 다른 사람의 명찰, 또는 TAB으로 고른 칸(반 크기)이나 키보드 치는 초파리. 맨 밑에 초파리 뇌 */
static void column(px_t *p, const art_play_t *v)
{
    const hud_t *h = v->hud;
    int d = h->my_score - h->fly_score, watch = h->watch;
    if (watch == WATCH_FLY || (watch >= 0 && watch < v->n && watch != v->me)) {
        /* 크게 보기: 이름표 밑에 고른 칸(반 크기). 그 사람의 명찰은 칸 밑에 */
        int vx = CX + (CW - PANE_W / 2) / 2, vy = 15;
        if (watch == WATCH_FLY) {
            column_head(p, "초파리", FLY_DARK, h);
            px_frame(p, vx, vy, PANE_W / 2, PANE_H / 2, 2, FLY_DARK, INK, PAPER);
            static canvas_t *cam;
            if (!cam) cam = canvas_new(PANE_W / 2, PANE_H / 2);
            if (cam) {
                ui_clear(cam, C_BG);
                flycam_draw(cam, 0, 0, h->brain_rate, h->ticks_left / 2, v->fly);
                px_canvas(p, vx, vy, cam, 0);
            }
        } else {
            column_head(p, v->name[watch] ? v->name[watch] : "", ARCADE_SEAT[v->color[watch] % 3], h);
            px_frame(p, vx, vy, PANE_W / 2, PANE_H / 2, 2, ARCADE_SEAT[v->color[watch] % 3], INK, PAPER);
            px_canvas(p, vx, vy, v->panes[watch], 1);
            other_plate(p, vy + PANE_H / 2 + 5, v, watch, 0);
        }
    } else {
        /* 진행자: 말풍선과 시프봇. 앞서면 응원, 뒤처지면 놀란다. 그 밑에 다른 사람의 명찰 */
        char buf[48], fit[64];
        rgb_t col = INK, good = darken(GOOD, 0.45f), bad = darken(BAD, 0.25f);   /* 흰 말풍선 위에서 대비 4.5:1 이상 */
        if (h->flip > 0) { snprintf(buf, sizeof buf, "역전!"); col = good; }
        else if (h->flip < 0) { snprintf(buf, sizeof buf, "추월당했어요!"); col = bad; }
        else if (d > 0) { snprintf(buf, sizeof buf, "%d점 앞서요!", d); col = good; }
        else if (d < 0) { snprintf(buf, sizeof buf, "%d점 뒤처졌어요", -d); col = bad; }   /* "뒤처지고 있어요"는 한 줄(56칸)을 넘는다 */
        else snprintf(buf, sizeof buf, "같아요!");
        if (h->host_say) { snprintf(buf, sizeof buf, "%s", h->host_say); col = INK; }   /* 카운트다운의 "둘!", GO의 "시작!" */
        if (h->blind) { snprintf(buf, sizeof buf, "두근두근..."); col = INK; d = 0; }    /* 블라인드 막판: 판세를 말하지 않는다 */
        int sw, sh;                                        /* 시프봇을 먼저 그린다: 귀가 말풍선 뒤로 숨는다 */
        px_sprite_size("sipbot_face", &sw, &sh);
        int frame = h->host_say ? 1 : (h->flip > 0 || (h->flip == 0 && d > 0)) ? 1 : ((h->flip < 0 || d < 0) ? 5 : 0);
        if (!h->host_hide) {                               /* 카운트다운에서 시프봇이 이 자리로 뛰어오는 동안은 비워 둔다 */
            px_sprite(p, "sipbot_face", frame, CX + (CW - sw) / 2, 17, INK, INK, NULL, NULL);
            px_dialog(p, CX, 8, CW, 15, NULL, BAD, PAPER, INK, CX + CW / 2);
            column_head(p, "시프봇", darken(BAD, 0.25f), h);
            tx_fit(TS_T, buf, (float)(CW - 4), fit, sizeof fit);
            tx_ink_t ck = tink(col);
            tx_c(p, (float)CX + (float)CW * 0.5f, 8.0f + (15.0f - TS_T) * 0.5f + 0.5f, TS_T, fit, &ck);
        }
        int y = 17 + sh + 1;
        for (int q = 0; q < v->n; q++) {
            if (q == v->me) continue;
            if (y + 15 > BRAIN_Y - 10) break;
            other_plate(p, y, v, q, 0);
            y += 16;
        }
    }
    brain(p, h);
}

/* 위 띠, 초파리 칸 위: 초파리와의 점수 차이. 앞뒤가 바뀐 순간에는 "역전!", "추월당함!" */
static void lead_badge(px_t *p, const hud_t *h, int x0, int y)
{
    char buf[24];
    rgb_t c;
    int d = h->my_score - h->fly_score;
    if (h->blind) { snprintf(buf, sizeof buf, "누가 앞설까?"); c = mist(h); }   /* 블라인드 막판: 점수 차이를 쓰지 않는다 */
    else if (h->flip) { snprintf(buf, sizeof buf, h->flip > 0 ? "역전!" : "추월당함!"); c = h->flip > 0 ? GOOD : BAD_T; }
    else if (d > 0) { snprintf(buf, sizeof buf, "%d점 앞섬", d); c = GOOD; }
    else if (d < 0) { snprintf(buf, sizeof buf, "%d점 뒤처짐", -d); c = BAD_T; }
    else { snprintf(buf, sizeof buf, "같은 점수"); c = PAPER; }
    px_tag(p, x0, y, 10, TS_T, buf, INK, c, 1);
}

/* ---- 연장전(hud->overtime): 바탕을 한 단계 어둡게, 위 띠에 두 점수를 크게 ----
 * 바탕(하늘과 원)만 어둡게 하고 칸과 띠는 그대로 그 위에 그린다 */
static void ot_dim(image_t *im)
{
    size_t n = (size_t)im->w * (size_t)im->h * 3;
    for (size_t i = 0; i < n; i++) im->px[i] = (uint8_t)((im->px[i] * 168u) >> 8);
}

/* 점수 차이 딱지와 콤보 딱지 자리([x0, x1))에 "나 3 : 3 초파리". 연장전은 한쪽이 1점 앞서는 순간 끝나므로 보이는 동안 두 점수는
 * 늘 같다. 숫자는 연장전의 두근 소리(ui/snd_cue.c의 SND_HEART_TICKS)와 같은 박자에 한 칸 뛴다 */
static void ot_board(px_t *p, const hud_t *h, int x0, int x1, rgb_t seat)
{
    char a[16], b[16];
    snprintf(a, sizeof a, "%d", h->my_score);
    snprintf(b, sizeof b, "%d", h->fly_score);
    int tick = h->n_ticks - h->ticks_left - 1, jump = tick >= 0 && tick % SND_HEART_TICKS < 2;
    pf_ink_t ka = ink_num(PAPER, lighten(seat, 0.45f)), kb = ink_num(PAPER, FLY_HI);
    int aw = px_num(NULL, 0, 0, a, &ka), bw = px_num(NULL, 0, 0, b, &kb);
    int la = (int)ceilf(tx_w(TS_S, "나")), lb = (int)ceilf(tx_w(TS_S, "초파리"));
    int core = aw + 8 + bw, all = la + 2 + core + 2 + lb, labels = all <= x1 - x0;   /* 넓지 않으면 이름은 빼고 색으로 */
    int left = x0 + ((x1 - x0) - (labels ? all : core)) / 2 + (labels ? la + 2 : 0);
    int cx = left + aw + 4, y = 2 - jump;
    px_num_r(p, cx - 4, y, a, &ka);
    px_num(p, cx + 4, y, b, &kb);
    px_rect(p, cx - 2, y + 3, 4, 4, INK); px_rect(p, cx - 1, y + 4, 2, 2, PAPER);       /* 가운데의 ":" */
    px_rect(p, cx - 2, y + 9, 4, 4, INK); px_rect(p, cx - 1, y + 10, 2, 2, PAPER);
    if (!labels) return;
    tx_ink_t lk = { lighten(seat, 0.45f), INK, 1, 1, 0 }, fk = { FLY_HI, INK, 1, 1, 0 };
    tx_r(p, (float)(cx - 4 - aw - 2), 6.0f, TS_S, "나", &lk);
    tx(p, (float)(cx + 4 + bw + 2), 6.0f, TS_S, "초파리", &fk);
}

void art_play_host_xy(int *x, int *y)
{
    int sw, sh;
    px_sprite_size("sipbot_face", &sw, &sh);
    *x = CX + (CW - sw) / 2;
    *y = 17;
}

void art_play(image_t *im, const art_play_t *v)
{
    if (!im || !v || !v->hud || v->n < 1 || v->me < 0 || v->me >= v->n) return;
    fx_hud_step(v);                                        /* 득점, 콤보 마디, 역전, 마지막 10초, 피버의 하늘(ui/fx_hud.c) */
    const hud_t *h = v->hud;
    if (v->phase2) {                                       /* 보스전 1페이즈(추격): 하늘 대신 긴장되는 바탕(ui/fx_big.c) */
        static float danger;
        float want = (float)((ui_beat_read(v->panes[v->me]) >> 3) & 7) / 7.0f;
        danger += (want - danger) * 0.12f;                  /* 거리가 바뀌어도 부드럽게 */
        brain_fx_geo_t g = fx_geo();
        const int fr[3][4] = { { MX - T, PY - T, PANE_W + 2 * T, PANE_H + 2 * T }, { FX - T, PY - T, PANE_W + 2 * T, PANE_H + 2 * T },
                               { g.bx - 2, BRAIN_Y - 2, BRAIN_PANEL_W + 4, BRAIN_PANEL_H + 4 } };
        px_t B = px_begin(im);
        fxb_chase_backdrop(&B, danger, h->n_ticks - h->ticks_left, fr, 3);
    } else {
        background(im);
        if (h->overtime) ot_dim(im);                       /* 연장전: 바탕을 한 단계 어둡게 */
    }
    px_t P = px_begin(im), *p = &P;
    {                                                      /* 콤보 단계 하늘의 움직이는 것(다 바뀐 뒤, 칸들 아래) */
        int from;
        float fill;
        int sky = fx_hud_sky(&from, &fill);
        if (!v->phase2 && tier_sky(sky) && fill >= 1.0f && !settling(h)) {   /* 판의 마지막 두 틱은 멈춘다 */
            static const int fr[2][4] = { { MX - T, PY - T, PANE_W + 2 * T, PANE_H + 2 * T }, { FX - T, PY - T, PANE_W + 2 * T, PANE_H + 2 * T } };
            fxb_combo_sky_fx(p, tier_sky(sky), fx_hud_sky_age() - 3 * FXH_SKY_STEP, fr);
        }
    }
    rgb_t seat = ARCADE_SEAT[v->color[v->me] % 3];
    fx_pane_step(h, v->panes[v->me], v->me, v->n, v->fly);
    brain_fx_step(h, settling(h) ? v->fly : fx_pane_canvas(FXP_FLY, v->fly));   /* 초파리 칸이 멈춰 있으면 선은 멈춘 그림의 초파리에 닿는다 */

    /* 위 띠. 왼쪽(내 칸 위): 조작 키 두 줄. 관전 중이면 첫 줄에 관전 띠. 가운데: 남은 시간. 오른쪽(초파리 칸 위): 점수 차이와
     * 콤보 딱지 */
    int nw, tw = timer_w(v->n_rounds, v->phase2, &nw, NULL), timer_x0 = TIMER_CX - tw / 2, mid = timer_x0 + tw + 3;
    int clock_x1 = timer_x0 + TIMER_CLOCK_W(nw) + 2;       /* 초시계와 숫자 몫의 오른쪽 끝 다음 칸(마지막 10초의 테까지) */
    int blink = h->hint > 0 && ((h->hint - 1) / 8) % 2 == 0, ctl_y = 1, ctl_rows = 2;
    if (v->watching) {
        if ((int)(v->t * 2.0) % 2 == 0) {
            char buf[96], nm[64];
            tx_fit(TS_T, v->watching, 36.0f, nm, sizeof nm);
            snprintf(buf, sizeof buf, "관전 중: %s", nm);
            px_tag(p, 3, 1, 10, TS_T, buf, PURPLE_D, PAPER, 1);
        }
        ctl_y = 11;
        ctl_rows = 1;
    }
    if (h->controls && h->controls[0]) controls(p, h, 3, timer_x0 - 2, ctl_y, ctl_rows, blink);
    /* 가로지르는 큰 글자가 시간 판의 판 수 위에 있으면 판 수는 쉰다(글자 사이로 비치지 않게) */
    int bx0, bx1, banner = !settling(h) && fx_hud_banner_span(clock_x1, CX - 1, &bx0, &bx1);
    int round_hid = banner && bx0 < timer_x0 + tw && bx1 > timer_x0 + TIMER_CLOCK_W(nw);
    timer(p, h, v->n_rounds, v->phase2, round_hid ? TIMER_PLAIN : TIMER_ALL);
    int busy = !settling(h) && fx_hud_busy();              /* 알림 자리에 큰 글자가 떠 있으면 두 딱지는 쉰다 */
    if (h->overtime && !v->phase2) {                       /* 연장전: 두 딱지 대신 두 점수를 크게 */
        if (!busy) ot_board(p, h, mid, CX - 2, seat);
    } else if (h->gold == 1 && !settling(h)) {             /* 골든 타임 1초 전: 두 딱지 대신 금빛 "?" */
        if (!busy) gold_soon(p, h, mid, CX - 2);
    } else {
        if (!busy) lead_badge(p, h, mid, 1);
        if (h->juice.on && !h->flip && !busy) combo_chip(p, &h->juice, mid, 12);
    }

    my_pane(p, v, seat);
    fly_pane(p, v);
    if (!settling(h) && !h->fast) fx_hud_notice(p, FX, PY);   /* "마지막 10초!"는 화면 가운데쯤인 초파리 칸 위에(ui/fx_hud.c) */
    /* 도화선: 두 틀의 윗변에 놓인다(탄 자리는 틀이 그대로 보인다). 불꽃의 자리는 2틱마다 바뀐다 */
    float frac = h->n_ticks > 0 ? (float)(h->ticks_left > 0 ? h->ticks_left : 0) / (float)h->n_ticks : 0.0f;
    if (h->time_hidden) frac = 1.0f;                       /* 카운트다운: 아직 타기 전 */
    int fuse_x = MX - T + 1, fuse_w = FX + PANE_W + T - 1 - fuse_x;
    px_fuse(p, fuse_x, PY - T, fuse_w, frac, FUSE_A, FUSE_B, HOT, HOT2, h->ticks_left / 2);
    fx_hud_fuse_mark(p, fuse_x, PY - T, fuse_w);           /* 마지막 10초가 시작되는 자리의 눈금 */
    plates(p, v, seat);
    /* 피버와 20, 30콤보의 큰 글자가 위 띠를 가로지른다. 남은 시간 숫자 오른쪽부터 시프봇 열 앞까지(판 수와 알림 자리)에서
     * 머물고, 지나갈 때는 시간 판의 초시계와 숫자, 시프봇 열의 뒤로 지난다(남은 시간과 말풍선은 언제나 보인다) */
    if (banner && fx_hud_banner(p, clock_x1, CX - 1) < clock_x1) timer(p, h, v->n_rounds, v->phase2, TIMER_CLOCK);
    column(p, v);
    brain_fx_geo_t g = fx_geo();
    brain_fx_wire(p, &g);                                  /* 광섬유는 맨 위에: 플러그와 소켓이 두 틀에 꽂힌다 */
    if (!settling(h)) {                                    /* 판의 마지막 두 틱은 칸과 점수만(멈춘 화면으로 잡힌다) */
        fx_pane_overlay(p, h, MX, FX, PY);                 /* 도장, 알갱이, 의성어, 초파리의 기호 */
        fx_hud_draw(p, mid, 0, CX - 2 - mid);              /* 득점의 "+N"과 알림 자리의 큰 글자는 그 위에 */
    }

    if (v->watching) {                                     /* 관전: 둘레에 보라 테 */
        px_rect(p, 0, 0, PX_GW, 1, PURPLE);
        px_rect(p, 0, PX_GH - 1, PX_GW, 1, PURPLE);
        px_rect(p, 0, 0, 1, PX_GH, PURPLE);
        px_rect(p, PX_GW - 1, 0, 1, PX_GH, PURPLE);
    }
}
