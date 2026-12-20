/* 미니게임 앞의 규칙 카드와 카운트다운(픽셀 그림). 글자 칸으로 보낼 때는 core/scenes.c의 scene_card와 scene_count가 그린다.
 *
 * 진행 화면(ui/play_hd.c)과 같은 288x160칸 격자의 하늘 무대에 그린다(ui/arcade.h). 판정 화면에서 카드로, 카드에서 진행
 * 화면으로 무대가 끊기지 않게 하려는 것이다(팀장 결정 12/18. 전의 카드는 어두운 남색 바탕이라 밝은 진행·판정 화면과 끊겨 보였다).
 *   왼쪽     진행 화면의 내 칸과 같은 자리, 같은 틀(내 색). 그 안에 그 게임의 미리보기: 실제 칸을 찍은 장면 2~4장을 0.5초쯤씩
 *            되풀이하고, 게임이 쓰는 키를 키보드에 놓인 모양대로 묶어 장면들이 덜 붐비는 한 자리에 겹쳐 둔다(쓰지 않는 W A S D는
 *            흐린 빈 키). 장면마다 그때 누르는 키만 노랗게 눌린 모양(ui/preview.h). 미리보기 자료가 없는 게임이면
 *            그 칸에 할 일 한마디와 키보드 모양의 큰 자판(쓰는 키만 밝고 차례로 눌린다)
 *   오른쪽   게임 이름(픽셀 글자, 가장 크게), 몇째 판과 할 일, 시프봇의 흰 말풍선(규칙 세 줄을 한 글자씩 말하고, 맨 밑 줄에
 *            누를 키와 하는 일), 그 밑 왼쪽에 시프봇, 오른쪽 땅 위에 참가자들(그 사람 색 옷)과 초파리가 서 있다.
 *            준비하면 깡충 뛰고 머리 위에 체크. 내가 아직이면 내 머리 위에 SPACE 자판이 깜빡인다. 빈 자리는 비우고,
 *            이번 판에 뛰지 않는 사람(보스전에서 기회가 없어 관전하는 사람)은 흐리게 "관전"
 *   아래     내 칸 밑에 준비 안내 한 줄(ui/guide.h). 누르기 전이면 SPACE 자판(천천히 눌렸다 떼졌다)과 "를 눌러 준비해요!"(밝기가
 *            천천히 오르내린다), 누른 뒤에는 "준비 완료! 다른 사람을 기다려요 1/3"(초록), 저절로 시작까지 20초 이하이면
 *            그 밑에 작게 남은 초. 화면 아래 가운데는 시프봇이 서 있어 내 칸 밑을 쓴다
 *   넘김     앞 화면(보통 판정 화면)이 아래로 떨어지고(art_card_drop), 내 칸이 왼쪽에서, 오른쪽이 오른쪽에서 들어온다
 *   카운트다운(art_count)  hd.h에 적은 차례. 시프봇은 진행 화면에서 서는 자리로 뛰어가 그대로 진행 화면의 진행자가 된다
 * 읽는 글은 매끈한 글자(tx, Freesentation), 큰 이름과 숫자와 한마디만 픽셀 글자(Galmuri11 Bold)다. 글자를 색 판에 얹는 것은
 * 조작 키의 하는 일뿐이다(진행 화면 위 띠와 같다). 한 점에서 사방으로 퍼지는 무늬와 특정 문화의 전통 문양은 쓰지 않는다.
 *
 * Sixel로 보내는 양: 바탕(하늘과 원)은 그림 크기가 바뀔 때만 그리고, 장마다 바뀌는 곳은 미리보기 칸, 말풍선의 한 줄, 시프봇의
 * 얼굴, 깜빡이는 자판, 내 칸 밑의 준비 안내 한 줄뿐이다(sixel.c는 바뀐 가로 구간만 보낸다). */
#include "ui/arcade.h"
#include "core/chance.h"
#include "ui/fx_big.h"
#include "ui/guide.h"
#include "ui/preview.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* 색: 진행 화면과 같다 */
static const rgb_t INK = { 0x1c, 0x16, 0x30 }, PAPER = { 0xff, 0xff, 0xff }, ACC = { 0xff, 0xd8, 0x2a }, ACC2 = { 0xff, 0x7c, 0x1c },
                   GOOD = { 0x2e, 0xc2, 0x4e }, BAD = { 0xf0, 0x2c, 0x44 }, FLY_DARK = { 0x4a, 0x16, 0x5c }, FLY_HI = { 0xff, 0xa6, 0xb8 },
                   BEZEL = { 0x3a, 0x40, 0x96 }, SKY = { 0x4c, 0xbe, 0xf8 }, SKY_B = { 0x74, 0xcf, 0xff }, SKY_C = { 0x9a, 0xdc, 0xff },
                   PANE_BG = { 0x12, 0x15, 0x26 };
static rgb_t lighten(rgb_t c, float k) { return hd_mix(c, PAPER, k); }
static rgb_t darken(rgb_t c, float k) { return hd_mix(c, (rgb_t){ 0, 0, 0 }, k); }
static double clamp01(double v) { return v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v); }
static double ease_out(double k) { k = clamp01(k); return 1.0 - (1.0 - k) * (1.0 - k); }
static double ease_in(double k) { k = clamp01(k); return k * k; }
static double ease_io(double k) { k = clamp01(k); return k < 0.5 ? 2.0 * k * k : 1.0 - (-2.0 * k + 2.0) * (-2.0 * k + 2.0) / 2.0; }
#define PI_D 3.14159265358979

/* 자리(격자 칸) */
#define T      5                     /* 내 칸 틀의 두께(진행 화면과 같다) */
#define MX     ART_PLAY_ME_X
#define PY     ART_PLAY_ME_Y
#define RX     116                   /* 오른쪽 영역의 왼쪽 */
#define BUB_Y  46                    /* 말풍선 위 */
#define GROUND 141                   /* 참가자가 서는 땅 */
#define LINE_X0 174                  /* 참가자 줄의 왼쪽과 너비 */
#define LINE_W  110
#define TS     7.0f                  /* 이름, 판 수 */
#define TS_R   7.5f                  /* 규칙 줄 */
#define TS_S   6.5f                  /* 참가자 이름, 하는 일 */

/* ---- 때(검사가 본다) ---- */
static int utf8_len1(unsigned char c) { return c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : 4; }

int card_rule_chars(const char *rule)
{
    int n = 0;
    if (!rule) return 0;
    for (const char *q = rule; *q;) {
        size_t len = strcspn(q, "\n");
        const char *s = q, *e = q + len;
        if (len >= 2 && (s[0] == '+' || s[0] == '-' || s[0] == '!') && s[1] == ' ') s += 2;
        while (s < e) {
            if (*s != '[' && *s != ']') n++;
            s += utf8_len1((unsigned char)*s);
        }
        q = *e ? e + 1 : e;
    }
    return n;
}

int card_reveal(double t, int total)
{
    if (total <= 0 || t <= CARD_TALK_AT) return 0;
    double n = (t - CARD_TALK_AT) * CARD_TALK_CPS;
    return n >= (double)total ? total : (int)n;
}

float card_drop_at(double t)
{
    if (t >= ART_CARD_DROP) return 1.0f;
    return (float)ease_in(t / ART_CARD_DROP);
}

card_count_t card_count_at(double t)
{
    card_count_t c = { 0 };
    int hx, hy;
    art_play_host_xy(&hx, &hy);
    if (t < 0.0) t = 0.0;
    c.digit = t < 0.5 ? 3 : (t < 1.0 ? 2 : (t < 1.5 ? 1 : 0));
    c.go = t >= 1.5;
    c.say = t < 0.35;
    c.right_out = (float)(ease_in(t / 0.3) * 200.0);
    c.slide = c.go ? 1.0f : (float)ease_out((t - 0.45) / 0.3);
    c.landed = c.slide >= 1.0f;
    double f = clamp01((t - 0.30) / 0.25);
    if (f >= 1.0) { c.sx = (float)hx; c.sy = (float)hy; }
    else {
        double u = ease_io(f);
        c.sx = (float)(CARD_HOST_X + (hx - CARD_HOST_X) * u);
        c.sy = (float)(CARD_HOST_Y + (hy - CARD_HOST_Y) * u - 26.0 * sin(f * PI_D));
    }
    return c;
}

float card_exit_dy(int i, double t)
{
    double tau = t - 0.04 * i;
    if (tau <= 0.0) return 0.0f;
    if (tau < 0.18) return (float)(-6.0 * sin(PI_D * tau / 0.18));
    double f = tau - 0.18;
    return (float)(0.5 * 2000.0 * f * f);
}

/* ---- 다음 미니게임 돌림판(규칙 카드의 처음 CARD_REEL_END초) ----
 * 보스전의 맵 뽑기(boss/boss_view.c의 boss_view_slot)와 같은 꼴: 자리는 시간만의 순수 함수(카드 단위. 정수이면 그 카드가 창
 * 가운데에 섰다)이고, 가운데에 가장 가까운 카드는 floor(pos + 0.5), 카드가 위에서 아래로 흐른다. 다른 것은 느려지는 모양이다.
 * 맵 뽑기의 세제곱 감속은 끝에서 셋째 카드가 2.6틱만 보여 "느려졌는데 휙 지나가는" 카드가 생긴다. 그래서 빠른 몫(9틱 동안
 * 한 틱에 1.67칸에서 1칸으로 고르게 느려지며 12칸) 뒤에 마지막 세 칸을 4, 5, 6틱에 걸쳐 한 칸씩 톱니처럼 넘긴다(빨리 넘어가
 * 천천히 자리에 앉는다). 마지막 칸은 조금 지나쳤다가 돌아와 앉는다. 느려진 뒤의 카드는 모두 4틱 넘게 가운데에 선다 */
static const char *const REEL_GAMES[] = { "돌 피하기", "파리채 피하기", "거미줄 탈출", "음식 골라 먹기", "플래핑 플라이", "보트 탈출" };
#define REEL_N_GAMES   ((int)(sizeof REEL_GAMES / sizeof REEL_GAMES[0]))
#define REEL_FAST      12            /* 빠른 몫에 넘어가는 칸 */
#define REEL_FAST_TK   9.0           /* 빠른 몫의 틱 수 */
static const double REEL_NOTCH_TK[3] = { 4.0, 5.0, 6.0 };

double card_reel_pos(double t)
{
    double k = t * 20.0;                                 /* 틱 */
    if (k <= 0.0) return 0.0;
    if (k < REEL_FAST_TK) {
        double v0 = 2.0 * REEL_FAST / REEL_FAST_TK - 1.0;    /* 처음 빠르기(칸/틱). 끝은 1 */
        return v0 * k - (v0 - 1.0) * k * k / (2.0 * REEL_FAST_TK);
    }
    k -= REEL_FAST_TK;
    double pos = REEL_FAST;
    for (int i = 0; i < 3; i++, pos += 1.0) {
        if (k < REEL_NOTCH_TK[i]) {
            double u = k / REEL_NOTCH_TK[i], w = u - 1.0;
            return pos + (i < 2 ? 1.0 + w * w * w : 1.0 + 2.2 * w * w * w + 1.2 * w * w);   /* 마지막은 5%쯤 지나쳤다 앉는다 */
        }
        k -= REEL_NOTCH_TK[i];
    }
    return CARD_REEL_STEPS;
}

int card_reel_step(double t) { return (int)floor(card_reel_pos(t) + 0.5); }

/* 돌림판에 오르는 게임(미리보기 자료가 있는 것만, 차례는 위 표. 모든 클라이언트가 같다). 이번 게임의 자리를 *target에 */
static int reel_list(const char *title, const pv_t *out[REEL_N_GAMES], int *target)
{
    int n = 0;
    *target = -1;
    for (int i = 0; i < REEL_N_GAMES; i++) {
        const pv_t *p = pv_find(REEL_GAMES[i]);
        if (!p) continue;
        if (title && !strcmp(title, REEL_GAMES[i])) *target = n;
        out[n++] = p;
    }
    return n;
}

int card_reel_game(int step, int n, int target)
{
    if (n <= 0) return -1;
    int g = (target - CARD_REEL_STEPS + step) % n;
    return g < 0 ? g + n : g;
}

int art_card_reel(const char *title, int phase2)
{
    const pv_t *l[REEL_N_GAMES];
    int target;
    return !phase2 && reel_list(title, l, &target) >= 2 && target >= 0;
}

/* 내 칸(x, PY부터 PANE_W x PANE_H) 안에 돌림판: 카드(미리보기의 첫 장면) 사이에 3칸 검은 띠, 카드마다 아래에 게임 이름.
 * 창의 위아래 끝은 원통처럼 어둡게 */
#define REEL_GAP 3
static void reel_pane(px_t *p, const art_card_t *c, int x, double t)
{
    const pv_t *l[REEL_N_GAMES];
    int target, n = reel_list(c->title, l, &target);
    if (n < 2 || target < 0) return;
    static canvas_t *cv;
    if (!cv) cv = canvas_new(PANE_W, PANE_H);
    if (!cv) return;
    const int step = PANE_H + REEL_GAP;
    double pos = card_reel_pos(t);
    int shift = (int)lround(pos * step);                 /* 카드 i의 윗줄은 창에서 shift - i*step */
    for (int y = 0; y < PANE_H; y++) {
        int a = shift - y, i = a >= 0 ? (a + step - 1) / step : -((-a) / step);   /* ceil(a / step) */
        int r = i * step - a, g = card_reel_game(i, n, target);
        color_t *row = cv->px + y * PANE_W;
        if (r < 0 || r >= PANE_H || g < 0) { memset(row, C_BLACK, PANE_W); continue; }
        const uint8_t *src = l[g]->scene[0].px + r * PANE_W;
        for (int k = 0; k < PANE_W; k++) row[k] = (color_t)src[k];
    }
    px_canvas(p, x, PY, cv, 0);
    for (int i = (int)floor(pos) - 1; i <= (int)floor(pos) + 1; i++) {   /* 이름: 카드의 아래쪽, 창 안에 다 들어올 때만 */
        int g = card_reel_game(i, n, target), ly = PY + (shift - i * step) + PANE_H - 14;
        if (g < 0 || ly < PY + 1 || ly + 11 > PY + PANE_H) continue;
        tx_ink_t nk = { PAPER, INK, 1, 1, 1 };
        tx_c(p, (float)(x + PANE_W / 2), (float)ly, 8.0f, l[g]->title, &nk);
    }
    for (int r = 0; r < 8; r++) {                        /* 원통의 위아래 */
        float a = 0.55f * (1.0f - (float)r / 8.0f);
        px_blend(p, x, PY + r, PANE_W, 1, INK, a);
        px_blend(p, x, PY + PANE_H - 1 - r, PANE_W, 1, INK, a);
    }
}

/* ---- 바탕: 진행 화면의 하늘과 큰 원(ui/play_hd.c의 background와 같은 자리). 그림 크기가 바뀔 때만 그린다 ---- */
static void background(image_t *im)
{
    static uint8_t *bg;
    static int bg_w, bg_h;
    size_t n = (size_t)im->w * (size_t)im->h * 3;
    if (bg && bg_w == im->w && bg_h == im->h) { memcpy(im->px, bg, n); return; }
    px_t P = px_begin(im), *p = &P;
    int x0, y0, w, h;
    px_bounds(p, &x0, &y0, &w, &h);
    px_rect(p, x0, y0, w, h, SKY);
    static const int C[7][3] = { { 20, 20, 34 }, { 70, 150, 26 }, { 150, 40, 22 }, { 250, 30, 40 }, { 236, 130, 30 }, { 120, 100, 14 }, { 196, 150, 18 } };
    for (int k = 0; k < 7; k++) px_disc(p, C[k][0], C[k][1], C[k][2], k % 2 ? SKY_B : SKY_C, k % 2 ? SKY_B : SKY_C);
    uint8_t *q = realloc(bg, n);
    if (!q) return;
    memcpy(q, im->px, n);
    bg = q; bg_w = im->w; bg_h = im->h;
}

/* ---- 자판 ---- */
enum { K_W, K_A, K_S, K_D, K_F, K_SPACE, K_N };
static const char *const KNAME[K_N] = { "W", "A", "S", "D", "F", "SPACE" };
static int key_index(const char *k)
{
    if (!strcmp(k, "스페이스")) return K_SPACE;
    for (int i = 0; i < K_N; i++) if (!strcmp(k, KNAME[i])) return i;
    return -1;                                           /* 마우스, 클릭: 자판으로 그리지 않는다 */
}

/* 큰 자판 하나. mode 0: 쓰지 않는 키(어두운 칸에 비친 자국), 1: 쓰는 키, 2: 눌린 키(노랗게 3칸 내려앉는다) */
static void bigkey(px_t *p, int x, int y, int w, int h, const char *label, int mode)
{
    if (mode == 0) { px_plate(p, x, y + 2, w, h, (rgb_t){ 0x26, 0x2b, 0x46 }, (rgb_t){ 0x30, 0x36, 0x56 }, 0); return; }
    int dy = mode == 2 ? 3 : 0;
    px_rect(p, x + 1, y + 3, w - 2, h, darken(PAPER, 0.55f));            /* 옆면 */
    px_rect(p, x, y + 4, 1, h - 2, INK);
    px_rect(p, x + w - 1, y + 4, 1, h - 2, INK);
    px_rect(p, x + 1, y + h + 2, w - 2, 1, INK);
    px_plate(p, x, y + dy, w, h, mode == 2 ? ACC : PAPER, INK, 2);
    pf_ink_t lk = { INK, INK, INK, INK, 0, 0 };
    int lw = px_text(NULL, 0, 0, label, &lk);
    px_text(p, x + (w - lw) / 2, y + dy + (h - 2 - pf_cap()) / 2, label, &lk);
}

/* ---- 키 묶음의 배치(검사가 본다) ---- */
int card_key_layout(const char *controls, const char *verb, card_key_t out[CARD_KEYS_MAX])
{
    keycap_group_t g[KEYCAP_GROUPS];
    int ng = keycap_parse(controls, verb, g), used[K_N] = { 0 }, any = 0;
    for (int i = 0; i < ng; i++)
        for (int k = 0; k < g[i].n; k++) {
            int ki = key_index(g[i].key[k]);
            if (ki >= 0) { used[ki] = 1; any = 1; }
        }
    if (!any) return 0;
    static const int col[K_N] = { 1, 0, 1, 2, 3, 0 }, row[K_N] = { 0, 1, 1, 1, 1, 2 };
    int n = 0;
    for (int k = 0; k < K_N; k++) {
        if ((k == K_F || k == K_SPACE) && !used[k]) continue;       /* W A S D는 쓰지 않아도 자리를 둔다 */
        card_key_t *o = &out[n++];
        snprintf(o->label, sizeof o->label, "%s", KNAME[k]);
        o->col = col[k];
        o->row = row[k];
        o->w = k == K_SPACE ? 3 : 1;
        o->used = used[k];
    }
    return n;
}

int card_key_is(const card_key_t *k, const char *label)
{
    if (!k || !label || !label[0]) return 0;
    if (!strcmp(k->label, "SPACE")) return !strcmp(label, "SPACE") || !strcmp(label, "스페이스");
    return !strcmp(k->label, label);
}

/* 미리보기가 없을 때 내 칸 안의 큰 자판: 키보드의 생김새대로(card_key_layout). 쓰는 키만 밝고 0.6초마다 하나씩 눌린다
 * (사람이 누르고 있으면 그 키). 쓰지 않는 W A S D는 어두운 자국. 하는 일은 어두운 칸 위의 파란 판에.
 * (x0, y0)부터 너비 wbox 안에 */
static void key_cluster(px_t *p, const art_card_t *c, int x0, int y0, int wbox, double t)
{
    keycap_group_t g[KEYCAP_GROUPS];
    card_key_t lay[CARD_KEYS_MAX];
    int nk = card_key_layout(c->controls, c->verb, lay);
    if (nk == 0) return;
    int ng = keycap_parse(c->controls, c->verb, g), used[K_N] = { 0 }, group_of[K_N], order[KEYCAP_GROUPS * KEYCAP_GROUP_KEYS], nl = 0;
    for (int k = 0; k < K_N; k++) group_of[k] = -1;
    for (int i = 0; i < ng; i++)
        for (int k = 0; k < g[i].n; k++) {
            int ki = key_index(g[i].key[k]);
            if (ki < 0 || used[ki]) continue;
            used[ki] = 1; group_of[ki] = i; order[nl++] = ki;
        }
    const int KW = 18, KH = 17, GAP = 2;
    int cols = used[K_F] ? 4 : 3, cw = cols * KW + (cols - 1) * GAP;
    int kx = x0 + (wbox - cw) / 2, ky = y0;
    int bx[K_N] = { 0 }, by[K_N] = { 0 }, bw[K_N] = { 0 }, bh[K_N] = { 0 };
    for (int i = 0; i < nk; i++) {
        int k = key_index(lay[i].label);
        bx[k] = kx + lay[i].col * (KW + GAP);
        by[k] = ky + lay[i].row * (KH + GAP + 3);
        bw[k] = lay[i].w * KW + (lay[i].w - 1) * GAP;
        bh[k] = k == K_SPACE ? KH - 3 : KH;
    }
    int demo = -1, held = 0;
    for (int k = 0; k < K_N; k++) {
        int bit = keycap_bit(KNAME[k]);
        if (used[k] && bit >= 0 && ((c->keys_down >> bit) & 1u)) held = 1;
    }
    if (!held && nl > 0 && t >= 0.6 && fmod(t - 0.6, 0.6) < 0.18) demo = order[(int)floor((t - 0.6) / 0.6) % nl];
    for (int i = 0; i < nk; i++) {
        int k = key_index(lay[i].label), bit = keycap_bit(KNAME[k]);
        int down = held ? (bit >= 0 && ((c->keys_down >> bit) & 1u)) : k == demo;
        bigkey(p, bx[k], by[k], bw[k], bh[k], KNAME[k], used[k] ? (down ? 2 : 1) : 0);
    }
    for (int i = 0; i < ng; i++) {
        int lo = -1, hi = -1, k0 = -1, nb = 0;
        for (int k = 0; k < g[i].n; k++) {
            int ki = key_index(g[i].key[k]);
            if (ki < 0 || group_of[ki] != i) continue;
            if (k0 < 0) k0 = ki;
            if (ki == K_W || ki == K_SPACE) continue;
            nb++;
            if (lo < 0 || bx[ki] < bx[lo]) lo = ki;
            if (hi < 0 || bx[ki] > bx[hi]) hi = ki;
        }
        if (k0 < 0) continue;
        int tw = px_tag(NULL, 0, 0, 10, TS_S, g[i].what, BEZEL, PAPER, 1), tx0, ty0;
        int s_own = used[K_S] && group_of[K_S] >= 0 && group_of[K_S] != i;   /* 가운데 S가 따로 하는 일이 있다 */
        if (nb >= 2) {                                   /* 아래 줄의 두 키를 꺾쇠로 잇고 그 밑에(S가 따로면 한 줄 더 밑에) */
            int drop = s_own ? 11 : 2;
            tx0 = (bx[lo] + bx[hi] + bw[hi]) / 2 - tw / 2;
            ty0 = by[lo] + KH + 6 + drop;
            int ax = bx[lo] + bw[lo] / 2, bxx = bx[hi] + bw[hi] / 2, yb = by[lo] + KH + 4;
            px_rect(p, ax, yb, 1, drop + 1, PAPER);
            px_rect(p, bxx, yb, 1, drop + 1, PAPER);
            px_rect(p, ax, yb + drop, bxx - ax + 1, 1, PAPER);
        } else if (k0 == K_W) {
            tx0 = bx[K_W] + bw[K_W] + 3;
            ty0 = by[K_W] + (KH - 10) / 2;
            if (tx0 + tw > x0 + wbox) tx0 = bx[K_W] - 3 - tw;
        } else if (k0 == K_SPACE) {
            tx0 = bx[K_SPACE] + bw[K_SPACE] / 2 - tw / 2;
            ty0 = by[K_SPACE] + bh[K_SPACE] + 5;
        } else {
            tx0 = bx[k0] + bw[k0] / 2 - tw / 2;
            ty0 = by[k0] + KH + (s_own ? 4 : 7);
        }
        if (tx0 + tw > x0 + wbox) tx0 = x0 + wbox - tw;
        if (tx0 < x0) tx0 = x0;
        px_tag(p, tx0, ty0, 10, TS_S, g[i].what, BEZEL, PAPER, 1);
    }
}

/* 미리보기 위의 작은 키 묶음: 큰 자판(key_cluster)과 같은 배치를 한 키 9칸으로 줄였다. 어두운 반투명 판 위에 쓰는 키는 흰
 * 자판, 이 장면에서 누르는 키(down)는 노랗게 한 칸 내려앉고, 쓰지 않는 W A S D는 자리만 흐리게 */
#define MK 9
static void mini_size(const card_key_t *lay, int n, int *w, int *h)
{
    int cols = 0, rows = 0;
    for (int i = 0; i < n; i++) {
        if (lay[i].col + lay[i].w > cols) cols = lay[i].col + lay[i].w;
        if (lay[i].row + 1 > rows) rows = lay[i].row + 1;
    }
    *w = cols * (MK + 1) - 1 + 4;
    *h = rows * (MK + 2) + 3;
}
static void mini_keys(px_t *p, const card_key_t *lay, int n, int x, int y, const char *down)
{
    int w, h;
    mini_size(lay, n, &w, &h);
    px_blend(p, x, y, w, h, INK, 0.62f);
    for (int i = 0; i < n; i++) {
        int kx = x + 2 + lay[i].col * (MK + 1), ky = y + 2 + lay[i].row * (MK + 2), kw = lay[i].w * MK + (lay[i].w - 1);
        float tw = tx_w(5.5f, lay[i].label);
        if (!lay[i].used) {
            px_blend(p, kx, ky, kw, MK, PAPER, 0.12f);
            px_blend(p, kx, ky, kw, 1, PAPER, 0.3f);
            px_blend(p, kx, ky + MK - 1, kw, 1, PAPER, 0.3f);
            px_blend(p, kx, ky + 1, 1, MK - 2, PAPER, 0.3f);
            px_blend(p, kx + kw - 1, ky + 1, 1, MK - 2, PAPER, 0.3f);
            tx_ink_t gk = { (rgb_t){ 0x8a, 0x90, 0xa6 }, INK, 0, 0, 0 };
            tx(p, (float)kx + ((float)kw - tw) * 0.5f, (float)ky + (MK - 5.5f) * 0.5f, 5.5f, lay[i].label, &gk);
            continue;
        }
        int on = card_key_is(&lay[i], down), dy = on ? 1 : 0;
        if (!on) px_rect(p, kx + 1, ky + MK, kw - 2, 1, darken(PAPER, 0.5f));          /* 자판의 옆면 */
        px_plate(p, kx, ky + dy, kw, MK, on ? ACC : PAPER, INK, 0);
        tx_ink_t lk = { INK, INK, 1, 0, 0 };
        tx(p, (float)kx + ((float)kw - tw) * 0.5f, (float)(ky + dy) + (MK - 5.5f) * 0.5f, 5.5f, lay[i].label, &lk);
    }
}

/* ---- 내 칸: 미리보기(장면 + 키 묶음) 또는 할 일 한마디와 큰 자판 ---- */
static void pane(px_t *p, const art_card_t *c, const pv_t *pv, double t, int dx, int still, int dim, double spin)
{
    int me = -1;
    for (int s = 0; s < 3; s++) if (c->seat[s].me && c->seat[s].state != ART_SEAT_EMPTY) me = s;
    rgb_t col = me >= 0 ? ARCADE_SEAT[c->seat[me].color % 3] : BEZEL;    /* 관전자는 중립 색 틀 */
    int x = MX + dx;
    card_key_t lay[CARD_KEYS_MAX];
    int nk = card_key_layout(c->controls, c->verb, lay);
    px_frame(p, x, PY, PANE_W, PANE_H, T, col, INK, PAPER);
    if (spin >= 0.0) { reel_pane(p, c, x, spin); return; }   /* 돌림판이 도는 중: 키 묶음은 멈춘 뒤에 */
    if (pv) {
        static canvas_t *cv;
        if (!cv) cv = canvas_new(PANE_W, PANE_H);
        double at = 0.0;
        int s = still ? 0 : pv_scene_at(pv, t, &at);
        if (cv && s >= 0) {
            for (int i = 0; i < PANE_W * PANE_H; i++) cv->px[i] = (color_t)pv->scene[s].px[i];
            px_canvas(p, x, PY, cv, 0);
            if (nk > 0 && !still) {                      /* 키 묶음: 장면들이 덜 붐비는 한 자리에 고정하고 이 장면의 키만 눌린 모양 */
                static const pv_t *spot_for;
                static int spot_w, spot_h, sx, sy, spot_ok;
                int w, h;
                mini_size(lay, nk, &w, &h);
                if (spot_for != pv || spot_w != w || spot_h != h) {
                    spot_for = pv; spot_w = w; spot_h = h;
                    spot_ok = pv_key_spot(pv, w, h, &sx, &sy) == 0;
                }
                if (spot_ok) mini_keys(p, lay, nk, x + sx, PY + sy, pv->scene[s].key);
            }
        }
    } else {
        px_rect(p, x, PY, PANE_W, PANE_H, PANE_BG);
        pf_ink_t vk = { ACC, ACC2, INK, INK, 1, 1 };
        const char *verb = c->verb ? c->verb : "";
        if (px_text_x2(NULL, 0, 0, verb, &vk) <= PANE_W - 8) px_text_x2(p, x + PANE_W / 2, PY + 9, verb, &vk);
        else px_text_c(p, x + PANE_W / 2, PY + 14, verb, &vk);
        int has_space = 0;
        for (int i = 0; i < nk; i++) has_space |= lay[i].row == 2;
        px_t Q = *p;
        Q.ox += dx * p->s;
        key_cluster(&Q, c, MX + 2, PY + (has_space ? 35 : 40), PANE_W - 4, still ? 0.0 : t);   /* 스페이스 줄이 있으면 조금 위로 */
    }
    if (dim) px_blend(p, x, PY, PANE_W, PANE_H, INK, 0.5f);
}

/* ---- 말풍선 ---- */
static void mark(px_t *p, char kind, int cx, int cy)
{
    if (kind == '+') {                                   /* 목표: 초록 동그라미에 흰 체크 */
        static const char *const CK[5] = { "....#", "...##", "#.##.", "###..", ".#..." };
        px_disc(p, cx, cy, 4, GOOD, INK);
        for (int r = 0; r < 5; r++) for (int i = 0; i < 5; i++) if (CK[r][i] == '#') px_dot(p, cx - 2 + i, cy - 2 + r, PAPER);
    } else if (kind == '-') {                            /* 피할 것: 빨간 X */
        px_xmark(p, cx, cy, 3, BAD, INK);
    } else {                                             /* 보너스: 노란 동그라미에 느낌표 */
        px_disc(p, cx, cy, 4, ACC, INK);
        px_rect(p, cx, cy - 2, 1, 3, INK);
        px_dot(p, cx, cy + 2, INK);
    }
}

/* 규칙 줄을 reveal 글자까지 쓴다. [ ]로 싼 낱말은 줄의 종류에 따른 색으로 굵게 */
static void rule_lines(px_t *p, float x, float y, const char *rule, int reveal)
{
    int used = 0;
    for (const char *q = rule ? rule : ""; *q && used < reveal;) {
        char line[160];
        size_t len = strcspn(q, "\n");
        snprintf(line, sizeof line, "%.*s", (int)(len < sizeof line - 1 ? len : sizeof line - 1), q);
        q += len;
        if (*q == '\n') q++;
        int marked = (line[0] == '+' || line[0] == '-' || line[0] == '!') && line[1] == ' ';
        char kind = marked ? line[0] : '!';
        const char *s = marked ? line + 2 : line;
        float sz = kind == '+' ? TS_R * 1.12f : (kind == '-' ? TS_R : TS_R * 0.92f), xx = x + 12.0f;
        mark(p, kind, (int)x + 4, (int)(y + sz * 0.5f + 0.5f));
        rgb_t hi = kind == '+' ? darken(GOOD, 0.3f) : (kind == '-' ? darken(BAD, 0.15f) : darken(ACC2, 0.3f));
        int on = 0;
        while (*s && used < reveal) {
            char seg[160];
            size_t n = 0;
            while (*s && *s != '[' && *s != ']' && used < reveal && n < sizeof seg - 5) {
                int l = utf8_len1((unsigned char)*s);
                for (int k = 0; k < l && *s; k++) seg[n++] = *s++;
                used++;
            }
            seg[n] = '\0';
            if (n) {
                tx_ink_t ink = { on ? hi : INK, INK, on, 0, 0 };
                xx += tx(p, xx, y, sz, seg, &ink);
            }
            if (*s == '[') { on = 1; s++; }
            else if (*s == ']') { on = 0; s++; }
        }
        y += sz + 4.0f;
    }
}

/* 말풍선 맨 밑 줄: 누를 키와 하는 일(진행 화면 위 띠와 같은 꼴). 사람이 누르고 있는 키는 눌린 모양, 아니면 0.5초마다
 * 하나씩 눌러 보인다. 자리가 모자라면 하는 일을 줄이고, 그래도 모자라면 그 묶음부터 뺀다 */
static void key_line(px_t *p, const art_card_t *c, int x0, int y, int x1, double t)
{
    keycap_group_t g[KEYCAP_GROUPS];
    int n = keycap_parse(c->controls, c->verb, g), x = x0, kidx = 0, nk = 0, held = 0, demo = -1;
    for (int i = 0; i < n; i++)
        for (int k = 0; k < g[i].n; k++) {
            nk++;
            int bit = keycap_bit(g[i].key[k]);
            if (bit >= 0 && ((c->keys_down >> bit) & 1u)) held = 1;
        }
    if (!held && nk > 0 && t >= 0.3 && fmod(t - 0.3, 0.5) < 0.16) demo = (int)((t - 0.3) / 0.5) % nk;
    for (int i = 0; i < n; i++) {
        int kw = 0;
        for (int k = 0; k < g[i].n; k++) kw += px_keycap(NULL, 0, 0, g[i].key[k], 0, PAPER, INK, ACC) + 1;
        char what[48];
        utf8_copy(what, sizeof what, g[i].what);
        int tw = px_tag(NULL, 0, 0, 9, TS_S, what, INK, PAPER, 1);
        if (x + kw + tw > x1) {
            if (x + kw + 12 > x1) break;
            tx_fit(TS_S, g[i].what, (float)(x1 - x - kw - 6), what, sizeof what);
        }
        for (int k = 0; k < g[i].n; k++, kidx++) {
            int bit = keycap_bit(g[i].key[k]);
            int down = held ? (bit >= 0 && ((c->keys_down >> bit) & 1u)) : kidx == demo;
            x += px_keycap(p, x, y, g[i].key[k], down, PAPER, INK, ACC) + 1;
        }
        x += px_tag(p, x, y, 9, TS_S, what, INK, PAPER, 1) + 5;
    }
}

/* 말풍선 꼬리: 밑변 가운데 (bx, by)에서 너비 w로 시작해 (tx, ty)로 가늘어진다 */
static void tail_to(px_t *p, int bx, int by, int w, int tx, int ty)
{
    int L = ty - by;
    for (int i = 0; i < L; i++) {
        float u = (float)i / (float)L;
        int cx = (int)lroundf((float)bx + (float)(tx - bx) * u), ww = (int)lroundf((float)w * (1.0f - u));
        if (ww < 1) ww = 1;
        px_rect(p, cx - ww / 2, by + i, ww, 1, PAPER);
        px_dot(p, cx - ww / 2 - 1, by + i, INK);
        px_dot(p, cx - ww / 2 + ww, by + i, INK);
    }
}

/* ---- 참가자와 초파리 ---- */
/* 사람 그림을 그 사람 색 옷으로(그림의 옷 색 19와 그늘 20을 바꾼다). faded면 하늘색으로 흐리게 */
static void person(px_t *p, int x, int y, rgb_t shirt, int faded)
{
    int w = 0, h = 0;
    px_sprite(p, "person", 0, x, y, PAPER, INK, &w, &h);
    const color_t *px = ui_sprite_pixels(ui_sprite_load("person"), 0, &w, &h);
    if (px)
        for (int j = 0; j < h; j++)
            for (int i = 0; i < w; i++) {
                color_t c = px[j * w + i];
                if (c == 19) px_dot(p, x + i, y + j, shirt);
                else if (c == 20) px_dot(p, x + i, y + j, darken(shirt, 0.3f));
            }
    if (faded) px_blend(p, x - 1, y - 1, w + 2, h + 2, SKY, 0.55f);
}

static void ready_badge(px_t *p, int cx, int cy)
{
    static const char *const CK[6] = { "......#", ".....##", "#...##.", "##.##..", ".###...", "..#...." };
    px_disc(p, cx, cy, 5, GOOD, INK);
    for (int r = 0; r < 6; r++) for (int i = 0; i < 7; i++) if (CK[r][i] == '#') px_dot(p, cx - 3 + i, cy - 3 + r, PAPER);
}

/* 꼴찌 역전 찬스(core/chance.h): 그 사람 이름 밑에 "역전 찬스!"가 천천히(1.2초에 한 번) 한 칸 오르내린다. 판 없이 윤곽선 글자 */
static void chance_tag(px_t *p, int cx, double t)
{
    const char *s = "역전 찬스!";
    float w = tx_w(6.5f, s), x = (float)cx - w * 0.5f;
    if (x < (float)LINE_X0 - 2.0f) x = (float)LINE_X0 - 2.0f;
    if (x + w > (float)(PX_GW - 2)) x = (float)(PX_GW - 2) - w;
    int bob = (int)lround(sin(t * 2.0 * PI_D / 1.2) * 0.8);
    tx_ink_t k = { ACC, INK, 1, 1, 1 };
    tx(p, x, (float)(GROUND + 10 + bob), 6.5f, s, &k);
}

/* 카운트다운의 내 칸 아래쪽: 누가 찬스를 받았는지와 이기면 몇 점인지 두 줄 */
static void chance_count(px_t *p, const art_card_t *c)
{
    int s = c->chance - 1;
    if (s < 0 || s >= 3 || c->seat[s].state == ART_SEAT_EMPTY) return;
    char nm[48], line[96];
    tx_fit(TS_S, c->seat[s].name ? c->seat[s].name : "", 40.0f, nm, sizeof nm);
    snprintf(line, sizeof line, "%s · 이기면 +%d", nm, BONUS_CHANCE);
    tx_ink_t hk = { ACC, INK, 1, 1, 1 }, lk = { PAPER, INK, 1, 1, 1 };
    tx_c(p, (float)(MX + PANE_W / 2), (float)(PY + PANE_H - 24), 9.0f, "역전 찬스!", &hk);
    tx_c(p, (float)(MX + PANE_W / 2), (float)(PY + PANE_H - 13), TS_S, line, &lk);
}

/* 땅 위의 참가자들과 초파리. exit_t가 0 이상이면 카운트다운의 처음: 차례로 깡충 뛰어 아래로 빠진다 */
static void lineup(px_t *p, const art_card_t *c, double t, int dx, double exit_t)
{
    int who[4], n = 0;
    for (int s = 0; s < 3; s++) if (c->seat[s].state != ART_SEAT_EMPTY) who[n++] = s;
    who[n++] = -1;                                       /* 초파리 */
    int slot = LINE_W / n < 30 ? LINE_W / n : 30, x0 = LINE_X0 + dx + (LINE_W - slot * n) / 2;
    int pw, ph, fw, fh;
    px_sprite_size("person", &pw, &ph);
    px_sprite_size("fly_idle", &fw, &fh);
    if (exit_t < 0.0) {
        px_rect(p, LINE_X0 + dx - 2, GROUND, LINE_W + 4, 1, INK);
        px_rect(p, LINE_X0 + dx - 2, GROUND + 1, LINE_W + 4, 1, lighten(SKY, 0.5f));
    }
    for (int i = 0; i < n; i++) {
        int cx = x0 + slot * i + slot / 2, s = who[i];
        int ex = exit_t >= 0.0 ? (int)lroundf(card_exit_dy(s < 0 ? 3 : i, exit_t)) : 0;
        if (s < 0) {                                     /* 초파리: 늘 준비했다 */
            int fy = GROUND - 4 - fh + ex;
            if (exit_t < 0.0) px_rect(p, cx - 9, GROUND - 2, 18, 3, FLY_DARK);
            px_sprite(p, "fly_idle", 0, cx - fw / 2, fy, FLY_DARK, INK, NULL, NULL);
            if (exit_t >= 0.0) continue;
            ready_badge(p, cx, fy - 8);
            tx_ink_t nk = { FLY_HI, INK, 1, 1, 1 };
            tx_c(p, (float)cx, (float)GROUND + 3.0f, TS_S, "초파리", &nk);
            continue;
        }
        const art_card_seat_t *st = &c->seat[s];
        rgb_t col = ARCADE_SEAT[st->color % 3];
        int ready = st->state == ART_SEAT_READY, out = st->state == ART_SEAT_OUT;
        int jump = ready && st->fill < 1.0f ? (int)lround(8.0 * sin(st->fill * PI_D)) : 0;
        int top = GROUND - 2 - ph - jump + ex;
        if (exit_t < 0.0) px_rect(p, cx - 9, GROUND - 2, 18, 3, out ? lighten(col, 0.5f) : col);
        person(p, cx - pw / 2, top, col, out);
        if (exit_t >= 0.0) continue;
        char nm[64];
        tx_fit(TS_S, st->name ? st->name : "", (float)(slot - 2), nm, sizeof nm);
        tx_ink_t nk = { st->me ? ACC : (out ? lighten(SKY, 0.7f) : PAPER), INK, 1, 1, 1 };
        tx_c(p, (float)cx, (float)GROUND + 3.0f, TS_S, nm, &nk);
        if (c->chance == s + 1) chance_tag(p, cx, t);
        if (ready) { if (!jump) ready_badge(p, cx, GROUND - 2 - ph - 8); }    /* 깡충 뛰고 내려앉으면 체크(말풍선과 겹치지 않게 제자리에) */
        else if (out) { tx_ink_t ok = { lighten(SKY, 0.8f), INK, 1, 1, 1 }; tx_c(p, (float)cx, (float)top - 9.0f, TS_S, "관전", &ok); }
        else if (st->me) {                               /* 내가 아직: SPACE 자판이 깜빡인다 */
            int kw = px_keycap(NULL, 0, 0, "SPACE", 0, PAPER, INK, ACC);
            px_keycap(p, cx - kw / 2, top - 13, "SPACE", ((int)(t * 2.0)) % 2 == 0, PAPER, INK, ACC);
        } else {                                         /* 다른 사람이 아직: 머리 위에 점 셋 */
            for (int k = 0; k < 3; k++) px_rect(p, cx - 4 + k * 3, top - 6 - (((int)(t * 4.0)) % 3 == k), 2, 2, PAPER);
        }
    }
}

/* 내 칸 밑의 준비 안내(ui/guide.h). 키가 있으면 큰 자판(눌러야 하면 0.8초마다 눌렸다 떼졌다) 뒤에 말을 잇고, 둘을 합쳐
 * 내 칸의 가운데 아래에 둔다. 눌러야 할 때의 말은 흰색과 노란색 사이를 천천히 오간다(guide_pulse) */
#define GUIDE_Y   (PY + PANE_H + T + 3)                /* 내 칸 틀의 밑에서 3칸 아래 */
#define GUIDE_TS  8.5f
#define GUIDE_KTS 7.0f                                  /* 안내의 자판 글자 */
static void ready_line(px_t *p, const art_card_t *c, double t, int dx)
{
    int playing = 0, ready = 0, n_play = 0, n_done = 0;
    for (int s = 0; s < 3; s++) {
        const art_card_seat_t *st = &c->seat[s];
        int in = st->state == ART_SEAT_WAIT || st->state == ART_SEAT_READY;
        n_play += in;
        n_done += st->state == ART_SEAT_READY;
        if (st->me && in) { playing = 1; ready = st->state == ART_SEAT_READY; }
    }
    guide_t g = guide_card(playing, ready, n_done, n_play, c->auto_secs);
    if (g.tone == GUIDE_NONE) return;
    float k = guide_pulse(t), ts = GUIDE_TS, max_w = (float)(PANE_W + 2 * T + 6);
    int down = g.tone == GUIDE_PRESS && k > 0.5f;
    int kw = g.key ? (int)ceilf(tx_w(GUIDE_KTS, g.key)) + 8 : 0, gap = g.key ? 2 : 0;
    while (ts > 6.0f && (float)(kw + gap) + tx_w(ts, g.say) > max_w) ts -= 0.5f;
    float w = (float)(kw + gap) + tx_w(ts, g.say), x = (float)(MX + dx + PANE_W / 2) - w * 0.5f;
    int y = GUIDE_Y - (g.sub[0] ? 2 : 0);              /* 아래 작은 줄이 있으면 그림의 밑(격자 160칸)에 잘리지 않게 올린다 */
    if (g.key) {                                         /* 큰 자판: 밝은 윗면과 어두운 옆면, 누르면 노랗게 내려앉는다 */
        int kx = (int)lroundf(x), dy = down ? 1 : 0;
        if (!down) px_rect(p, kx + 1, y + 11, kw - 2, 1, darken(PAPER, 0.5f));
        px_plate(p, kx, y + dy, kw, 11, down ? ACC : PAPER, INK, 0);
        tx_ink_t kk = { INK, INK, 1, 0, 0 };
        tx_c(p, (float)kx + (float)kw * 0.5f, (float)(y + dy) + (11.0f - GUIDE_KTS) * 0.5f, GUIDE_KTS, g.key, &kk);
    }
    rgb_t fill = g.tone == GUIDE_PRESS ? hd_mix(PAPER, ACC, k) : g.tone == GUIDE_DONE ? lighten(GOOD, 0.25f) : lighten(SKY, 0.85f);
    tx_ink_t sk = { fill, INK, 1, 1, 1 };
    tx(p, x + (float)(kw + gap), (float)y + (11.0f - ts) * 0.5f, ts, g.say, &sk);
    if (g.sub[0]) {
        tx_ink_t uk = { lighten(SKY, 0.85f), INK, 1, 1, 1 };
        tx_c(p, (float)(MX + dx + PANE_W / 2), (float)y + 11.5f, TS_S - 0.5f, g.sub, &uk);
    }
}

/* ---- 카드 한 장 ---- */
typedef struct {
    double t;                        /* 미리보기와 말풍선의 때 */
    int pane_dx, right_dx;           /* 들어오는 중: 내 칸은 왼쪽에서, 오른쪽은 오른쪽에서(격자 칸) */
    int right_out;                   /* 빠지는 중: 이름과 판 수(격자 칸) */
    int say;                         /* 말풍선에 "다 준비됐죠? 셋 세면 시작!" */
    int bubble, host, people;        /* 그릴 것 */
    double exit_t;                   /* 0 이상이면 참가자들이 빠지는 중 */
    int still, dim;                  /* 내 칸: 첫 장면에 멈춤, 어둡게 */
    int guide;                       /* 내 칸 밑의 준비 안내 */
} card_opt_t;

static void draw_card(image_t *im, const art_card_t *c, const card_opt_t *o)
{
    if (c->phase2) { px_t B = px_begin(im); fxb_chase_backdrop(&B, 0.0f, (int)(o->t * 20.0), NULL, 0); }   /* 추격: 진행 화면과 같은 바탕 */
    else background(im);
    px_t P = px_begin(im), *p = &P;
    const pv_t *pv = pv_find(c->title);
    /* 돌림판(미니게임 카드의 처음 CARD_REEL_END초): 그동안 내 칸에서 게임들이 돌고, 이름 자리에 "다음 게임은?". 멈추면 이름이
     * 위에서 내려오고 미리보기가 첫 장면부터 돈다. 말풍선은 CARD_REEL_SHIFT초 늦게 말한다 */
    int reel = pv && !o->still && art_card_reel(c->title, c->phase2);
    double t = o->t, tp = reel ? t - CARD_REEL_END : t, spin = reel && t < CARD_REEL_END ? t : -1.0;
    pane(p, c, pv, tp, o->pane_dx, o->still, o->dim, spin);
    tx_ink_t lk = { PAPER, INK, 1, 1, 1 };
    float lw = tx(p, (float)(MX + o->pane_dx), 9.0f, TS, spin >= 0.0 ? "다음 게임" : pv ? "미리보기" : "내 칸", &lk);
    if (pv) for (int r = 0; r < 7; r++) px_rect(p, MX + o->pane_dx + (int)lw + 3, 10 + r, r < 4 ? r + 1 : 7 - r, 1, ACC);   /* 재생 표시 */
    else for (int r = 0; r < 4; r++) px_rect(p, MX + o->pane_dx + (int)lw + 3 + r, 11 + r, 7 - 2 * r, 1, ACC);           /* 아래를 가리킴 */
    if (reel) t -= CARD_REEL_SHIFT;                     /* 아래(말풍선, 시프봇의 말)는 늦춘 때로 */

    /* 오른쪽 위: 게임 이름, 몇째 판과 할 일 */
    int dx = o->right_dx, dxo = dx + o->right_out, x0 = RX + 4;
    pf_ink_t tk = { PAPER, ACC, INK, INK, 1, 2 };
    const char *title = c->title ? c->title : "";
    if (spin >= 0.0) {
        tx_ink_t qk = { PAPER, INK, 1, 1, 1 };
        tx(p, (float)(x0 + dxo), 8.0f, 13.0f, "다음 게임은?", &qk);
    } else {
        int ty = reel ? -(int)lround((1.0 - ease_out((o->t - CARD_REEL_END) / 0.2)) * 26.0) : 0;   /* 멈추면 위에서 내려온다 */
        int tw = px_text_x2(NULL, 0, 0, title, &tk);
        if (tw <= PX_GW - 6 - x0) px_text_x2(p, x0 + dxo + tw / 2, 5 + ty, title, &tk);
        else px_text(p, x0 + dxo, 10 + ty, title, &tk);
    }
    char rbuf[48];
    if (c->phase2) snprintf(rbuf, sizeof rbuf, "보스전 1페이즈");
    else snprintf(rbuf, sizeof rbuf, "%d/%d판", c->round, c->n_rounds);
    tx_ink_t rk = { lighten(SKY, 0.85f), INK, 1, 1, 1 };
    float rw = tx(p, (float)(x0 + dxo), 31.0f, TS, rbuf, &rk);
    if (pv && c->verb && spin < 0.0) {                   /* 미리보기가 없으면 할 일은 내 칸에 크게 있다 */
        pf_ink_t vk = { ACC, ACC2, INK, INK, 1, 1 };
        px_text(p, x0 + dxo + (int)ceilf(rw) + 6, 30, c->verb, &vk);
    }

    /* 말풍선과 시프봇 */
    int bx = RX + dx, bw = PX_GW - 4 - RX, bh = pv ? 56 : 44, by = BUB_Y;
    int total = card_rule_chars(c->rule), reveal = card_reveal(t, total);
    if (o->bubble) {
        px_plate(p, bx, by, bw, bh, PAPER, INK, 0);
        tail_to(p, bx + 34, by + bh - 1, 12, CARD_HOST_X + dx + 28, CARD_HOST_Y + 2);
        if (o->say) {
            tx_ink_t ik = { INK, INK, 1, 0, 0 };
            tx_c(p, (float)(bx + bw / 2), (float)(by + bh / 2) - 5.0f, 9.0f,
                 c->overtime ? "연장전이에요! 셋 세면 시작!" : "다 준비됐죠? 셋 세면 시작!", &ik);
        } else {
            rule_lines(p, (float)bx + 6.0f, (float)by + 5.0f, c->rule, reveal);
            if (reveal >= total && pv) {
                px_rect(p, bx + 4, by + bh - 16, bw - 8, 1, lighten(INK, 0.75f));
                key_line(p, c, bx + 6, by + bh - 13, bx + bw - 4, t - (CARD_TALK_AT + total / CARD_TALK_CPS));
            } else if (reveal < total && ((int)(t * 4.0)) % 2) {
                px_rect(p, bx + bw - 9, by + bh - 7, 4, 2, INK);       /* 말하는 중 */
            }
        }
    }
    if (o->host) {
        int talking = !o->say && reveal < total && t >= CARD_TALK_AT;
        int face = talking ? (((int)(t * 4.0)) % 2 ? 4 : 0) : 0;
        for (int s = 0; s < 3; s++)
            if (c->seat[s].state == ART_SEAT_READY && c->seat[s].fill < 1.0f) face = 1;   /* 누가 막 준비하면 신난 얼굴 */
        if (o->say) face = 1;
        px_sprite(p, "sipbot_face", face, CARD_HOST_X + dx, CARD_HOST_Y, INK, INK, NULL, NULL);
    }
    if (o->people) lineup(p, c, o->t, dx, o->exit_t);
    if (o->guide) ready_line(p, c, o->t, o->pane_dx);
}

int art_card(image_t *im, const art_card_t *c, double t)
{
    if (!im || !c || im->w < SCREEN_W * 4) return 0;     /* 진행 화면과 같은 한도. 작으면 캔버스로 그린 것을 쓴다 */
    card_opt_t o = { .t = t, .bubble = 1, .host = 1, .people = 1, .exit_t = -1.0, .guide = 1 };
    o.pane_dx = (int)lround(-(1.0 - ease_out(t / ART_CARD_DROP)) * 120.0);
    o.right_dx = (int)lround((1.0 - ease_out((t - 0.15) / 0.3)) * 170.0);
    draw_card(im, c, &o);
    return 1;
}

void art_card_drop(image_t *im, const image_t *from, double t)
{
    if (!im || !from || from->w != im->w || from->h != im->h || t >= ART_CARD_DROP) return;
    int W = im->w, H = im->h, off = (int)((float)H * card_drop_at(t));
    for (int y = H - 1; y >= off; y--) memcpy(im->px + (size_t)y * W * 3, from->px + (size_t)(y - off) * W * 3, (size_t)W * 3);
    if (off > 0 && off < H) {                            /* 떨어지는 화면의 윗변 */
        int s = px_scale(W);
        hd_rect(im, 0.0f, (float)(off - s), (float)W, (float)s, INK, 1.0f);
    }
}

void art_count(image_t *im, const art_card_t *c, const art_play_t *play, double t)
{
    if (!im || !c || !play || !play->hud || im->w < SCREEN_W * 4) return;
    card_count_t m = card_count_at(t);
    hud_t hud = *play->hud;
    art_play_t v = *play;
    v.hud = &hud;
    if (m.go) {                                          /* GO: 진행 화면 그대로. 할 일 한마디를 크게, 시프봇은 "시작!" */
        hud.verb_big = 1;
        hud.host_say = "시작!";
        art_play(im, &v);
        return;
    }
    px_t P = px_begin(im), *p = &P;
    char d[2] = { (char)('0' + m.digit), 0 };
    pf_ink_t dk = { PAPER, ACC, INK, INK, 2, 3 };
    int scale = fmod(t, 0.5) < 0.06 ? 5 : 4;             /* 숫자가 바뀐 처음 한 장은 크게 */
    if (m.say) {                                         /* 시프봇이 말하고, 이름과 규칙은 빠지고, 참가자는 아래로 */
        card_opt_t o = { .t = 99.0, .right_out = (int)lroundf(m.right_out), .say = 1, .bubble = 1, .host = 1, .people = 1,
                         .exit_t = t, .still = 1, .dim = 1 };
        draw_card(im, c, &o);
        px_num_big(p, MX + PANE_W / 2, PY + PANE_H / 2 - 13 * scale / 2 - 2, d, scale, &dk);
        chance_count(p, c);
        return;
    }
    /* 진행 화면의 나머지가 들어온다. 다 들어오기 전에는 진행 화면의 시프봇 자리를 비워 두고 뛰어오는 시프봇을 그린다 */
    static image_t *pl;
    if (!pl || pl->w != im->w || pl->h != im->h) {
        image_free(pl);
        pl = image_new(im->w, im->h);
        if (!pl) return;
    }
    hud.host_hide = !m.landed;
    /* 연장전은 규칙 카드 없이 오므로 게임 이름("연장전")이 금세 빠진다. 시프봇이 셋을 세는 대신 연장전과 할 일을 알린다 */
    if (c->overtime) hud.host_say = m.landed ? (m.digit == 2 ? "연장전!" : "먼저 1점!") : NULL;
    else hud.host_say = m.landed ? (m.digit == 2 ? "둘!" : "하나!") : NULL;
    art_play(pl, &v);
    card_opt_t o = { .t = 99.0, .right_out = 400, .exit_t = t, .still = 1, .dim = 1, .people = 1 };   /* 이름과 판 수는 이미 빠졌다 */
    draw_card(im, c, &o);
    int s = p->s, W = im->w, H = im->h;
    int cut = p->ox + (MX + PANE_W + T + 1) * s, top = p->oy + (PY - T - 1) * s, bot = p->oy + (PY + PANE_H + T + 1) * s;
    int colx = p->ox + 222 * s;                          /* 오른쪽 열(진행자, 명찰, 뇌)의 왼쪽 */
    int sdx = (int)((1.0f - m.slide) * (float)(W - colx)), sdy = (int)((1.0f - m.slide) * (float)top);
    int sdb = (int)((1.0f - m.slide) * (float)(H - bot)), sdf = (int)((1.0f - m.slide) * (float)(H - top));
    for (int y = 0; y < H; y++) {
        uint8_t *row = im->px + (size_t)y * W * 3;
        for (int x = 0; x < W; x++) {
            int xs = -1, ys = -1;
            if (y < top) { if (y + sdy < top) { xs = x; ys = y + sdy; } }                       /* 위 띠: 위에서 */
            else if (x >= colx) { if (x - sdx >= colx) { xs = x - sdx; ys = y; } }              /* 오른쪽 열: 오른쪽에서 */
            else if (x >= cut) { if (y - sdf >= top) { xs = x; ys = y - sdf; } }                /* 초파리 칸: 아래에서 */
            else if (y >= bot) { if (y - sdb >= bot) { xs = x; ys = y - sdb; } }                /* 내 명찰: 아래에서 */
            if (xs < 0) continue;
            memcpy(row + (size_t)x * 3, pl->px + ((size_t)ys * W + (size_t)xs) * 3, 3);
        }
    }
    if (!m.landed) px_sprite(p, "sipbot_face", 1, (int)lroundf(m.sx), (int)lroundf(m.sy), INK, INK, NULL, NULL);
    /* 내 칸은 카드의 것(어둡게 한 첫 장면)을 그대로 두고 숫자 */
    px_num_big(p, MX + PANE_W / 2, PY + PANE_H / 2 - 13 * scale / 2 - 2, d, scale, &dk);
    chance_count(p, c);
}
