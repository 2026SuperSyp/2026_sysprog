/* 합성: 칸 그림들을 전체 화면(240x134)에 배치한다.
 *
 *   위 띠 14줄   : 조작 키(없으면 게임 이름), 남은 시간, 라운드
 *   가운데 108줄 : 초파리 칸 | 내 칸 | 오른쪽 위: 다른 참가자 한 명(절반 크기)
 *                                      오른쪽 아래: 초파리 뇌 표시
 *   아래 띠 12줄 : 내 점수, 초파리 점수, 남은 기회 */
#include "ui/ui_internal.h"
#include "brain.h"
#include "brain/brain_host.h"
#include "core/combo.h"

#include <stdio.h>
#include <string.h>

#define TOP_H    14
#define FLY_X    1
#define ME_X     97
#define OTHER_X  193
#define OTHER_W  (PANE_W / 2)
#define OTHER_H  (PANE_H / 2)

static void frame_rect(canvas_t *c, int x, int y, int w, int h, color_t col)
{
    ui_line(c, x, y, x + w - 1, y, col);
    ui_line(c, x, y + h - 1, x + w - 1, y + h - 1, col);
    ui_line(c, x, y, x, y + h - 1, col);
    ui_line(c, x + w - 1, y, x + w - 1, y + h - 1, col);
}

/* 초파리 뇌 표시(47x54): 점 격자. 점 하나는 2x2픽셀이고 가로 16개, 세로 18개다.
 * 앞에서 본 모습이고 화면의 왼쪽이 게임의 왼쪽이다.
 * 왼쪽 절반(8개)만 적는다. 오른쪽은 뒤집어 만들고, 그때 소문자는 대문자가 된다.
 * 글자 하나가 뇌의 한 부위다. 부위의 뜻은 아래 regions 표에 있다. */
#define DOT_COLS  16
#define DOT_ROWS  18
#define BAR_TOP   6           /* 가운데 막대가 시작하는 줄 */
#define BAR_ROWS  5
static const char *const brain_map[DOT_ROWS] = {
    "..o.....",
    ".oooo...",
    ".oooo.kk",
    "ooooohkk",
    "ooooo.kk",
    "oooooaaa",
    "oooootfg",
    "oooootfg",
    "oooootfg",
    "oooootfg",
    "oooootfg",
    "ooooo...",
    ".oooossb",
    ".oooossb",
    "..oo..pp",
    ".......n",
    ".......n",
    ".......n",
};

/* 부위마다 어느 값을 보여 주는지. is_rate가 0이면 들어가는 자극, 1이면 나오는 반응이다.
 * bar가 1이면 점이 아니라 막대이고, 값만큼 아래에서부터 차오른다. */
static const struct { char ch; uint8_t group, is_rate, bar; } regions[] = {
    { 'o', BR_LOOM_L,  0, 0 }, { 'O', BR_LOOM_R,  0, 0 },     /* 양옆의 큰 덩어리: 다가오는 것을 본다 */
    { 'h', BR_REPEL_L, 0, 0 }, { 'H', BR_REPEL_R, 0, 0 },     /* 싫은 냄새 */
    { 'a', BR_ODOR_L,  0, 0 }, { 'A', BR_ODOR_R,  0, 0 },     /* 끌리는 냄새 */
    { 's', BR_SUGAR,   0, 0 }, { 'S', BR_SALT,    0, 0 },     /* 맛: 왼쪽이 단맛과 쓴맛, 오른쪽이 짠맛과 물 */
    { 'b', BR_BITTER,  0, 0 }, { 'B', BR_WATER,   0, 0 },
    { 'k', BR_AROUSAL, 1, 0 }, { 'K', BR_AROUSAL, 1, 0 },     /* 위 가운데: 각성 */
    { 't', BR_TURN_L,  1, 1 }, { 'T', BR_TURN_R,  1, 1 },     /* 막대: 방향 전환 */
    { 'f', BR_FORWARD, 1, 1 }, { 'F', BR_BACKWARD, 1, 1 },    /* 막대: 왼쪽이 전진, 오른쪽이 후진 */
    { 'g', BR_ESCAPE,  1, 1 }, { 'G', BR_ESCAPE,  1, 1 },     /* 막대: 도주 */
    { 'p', BR_FEED,    1, 0 }, { 'P', BR_FEED,    1, 0 },     /* 먹기 */
    { 'n', BR_ESCAPE,  1, 0 }, { 'N', BR_ESCAPE,  1, 0 },     /* 몸으로 내려가는 줄: 도주 */
};

/* 좌표와 프레임 번호를 고르게 섞은 수. 점마다 켜지는 순서와 반짝임을 정한다. */
static uint32_t mix(uint32_t x, uint32_t y, uint32_t f)
{
    uint32_t h = (x * 73856093u) ^ (y * 19349663u) ^ (f * 83492791u);
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    return h;
}

/* 초파리 뇌 표시. 값이 클수록 그 부위의 점이 더 많이, 더 밝게 켜진다. */
static void draw_brain(canvas_t *c, int x, int y, const float *stim, const float *rate, int frame)
{
    static const float zero[BRAIN_GROUP_COUNT];
    if (!stim) stim = zero;
    if (!rate) rate = zero;

    ui_rect(c, x, y, OTHER_W, OTHER_H, C_BG);
    frame_rect(c, x - 1, y - 1, OTHER_W + 1, OTHER_H + 1, C_GRAY2);

    for (int row = 0; row < DOT_ROWS; row++) {
        for (int col = 0; col < DOT_COLS; col++) {
            char ch = brain_map[row][col < DOT_COLS / 2 ? col : DOT_COLS - 1 - col];
            if (col >= DOT_COLS / 2 && ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
            for (size_t i = 0; i < sizeof regions / sizeof regions[0]; i++) {
                if (regions[i].ch != ch) continue;
                float v = (regions[i].is_rate ? rate : stim)[regions[i].group];
                int px = x + col * 3, py = y + row * 3;
                if (regions[i].bar) {
                    int from_bottom = BAR_TOP + BAR_ROWS - 1 - row;
                    int lit = v >= 0.05f && v * BAR_ROWS > (float)from_bottom;
                    ui_rect(c, px, py, 2, from_bottom == 0 ? 2 : 3, lit ? C_CYAN : CX_SLATE);
                } else {
                    uint32_t order = mix((uint32_t)col, (uint32_t)row, 0u) % 100u;
                    uint32_t bright = mix((uint32_t)col, (uint32_t)row, 7u) % 100u;
                    uint32_t now = mix((uint32_t)col, (uint32_t)row, (uint32_t)frame + 9u);
                    color_t dot = CX_SLATE;
                    if (v < 0.05f) {
                        if (now % 50u == 0u) dot = CX_TEAL;                  /* 조용할 때도 가끔 깜빡인다 */
                    } else if ((float)order < 30.0f + 70.0f * v) {
                        dot = ((float)bright < 100.0f * v || now % 5u == 0u) ? C_CYAN : CX_TEAL;
                    }
                    ui_rect(c, px, py, 2, 2, dot);
                }
                break;
            }
        }
    }
}

/* 뇌 표시 아래쪽(위에서 27줄부터)의 반응 막대 다섯: L, R 방향 전환, E 도주, B 후진, F 먹기 */
static void brain_bars(canvas_t *c, int x, int y, const float *rate)
{
    static const struct { int group; const char *label; } bars[] = {
        { BR_TURN_L, "L" }, { BR_ESCAPE, "E" }, { BR_BACKWARD, "B" }, { BR_FEED, "F" }, { BR_TURN_R, "R" },
    };
    for (int i = 0; i < 5; i++) {
        int bx = x + i * 10, lit = (int)(rate[bars[i].group] * 16.0f + 0.5f);
        ui_rect(c, bx, y + 27, 7, 16, CX_SLATE);
        ui_rect(c, bx, y + 27 + 16 - lit, 7, lit, rate[bars[i].group] >= 0.5f ? C_CYAN : CX_TEAL);
        ui_text(c, bx + 1, y + 45, bars[i].label, C_GRAY3);
    }
}

/* 진짜 뇌일 때의 뇌 표시(47x54).
 *   위: 뇌 지도. 뉴런을 실제 위치(앞에서 본 모습)에 놓았고, 발화가 많은 칸일수록 밝다.
 *       노란 칸은 게임이 읽는 출력 뉴런이 방금 발화한 자리다.
 *   아래: 게임이 읽는 반응 다섯 가지. L, R 방향 전환, E 도주, B 후진, F 먹기. */
static void draw_brain_map(canvas_t *c, int x, int y, const brain_map_t *m, const float *rate)
{
    static const float zero[BRAIN_GROUP_COUNT];
    if (!rate) rate = zero;
    ui_rect(c, x, y, OTHER_W, OTHER_H, C_BG);
    frame_rect(c, x - 1, y - 1, OTHER_W + 1, OTHER_H + 1, C_GRAY2);

    for (int my = 0; my < m->h; my++) {
        for (int mx = 0; mx < m->w && mx < OTHER_W; mx++) {
            int k = my * m->w + mx;
            if (m->density[k] < 3) continue;                 /* 뉴런이 거의 없는 칸은 비운다 */
            float h = m->heat[k];
            color_t col = h < 0.5f ? CX_SLATE : (h < 6.0f ? CX_TEAL : (h < 25.0f ? C_CYAN : C_WHITE));
            if (m->mark[k]) col = C_YELLOW;
            ui_px(c, x + mx, y + 1 + my, col);
        }
    }

    brain_bars(c, x, y, rate);
}

void compose_brain_frame(canvas_t *c, int x, int y, const float *rate)
{
    static const float zero[BRAIN_GROUP_COUNT];
    ui_rect(c, x, y, OTHER_W, OTHER_H, C_BG);
    frame_rect(c, x - 1, y - 1, OTHER_W + 1, OTHER_H + 1, C_GRAY2);
    brain_bars(c, x, y, rate ? rate : zero);
}

void compose_brain_panel(canvas_t *c, int x, int y, const float *stim, const float *rate,
                         const struct brain_map *map, int frame)
{
    if (map) draw_brain_map(c, x, y, map, rate);
    else draw_brain(c, x, y, stim, rate, frame);
}

/* ---- 크게 쓰는 글자 ---- */
int compose_big_w(const char *s, int scale) { return (ui_text_w(s) + 2) * scale; }
int compose_big_h(const char *s, int scale) { return (ui_text_h(s) + 2) * scale; }

void compose_big_text(canvas_t *c, int x, int y, const char *s, color_t col, int scale)
{
    if (!c || !s || !s[0] || scale < 1) return;
    canvas_t *small = canvas_new(ui_text_w(s) + 2, ui_text_h(s) + 2);
    if (!small) return;
    ui_clear(small, C_NONE);
    for (int k = 0; k < 9; k++)                      /* 여덟 방향으로 한 픽셀씩 밀어 검게 찍은 것이 테두리가 된다 */
        if (k != 4) ui_text(small, k % 3, k / 3, s, C_BLACK);
    ui_text(small, 1, 1, s, col);
    canvas_blit_scaled(c, x, y, small, scale);
    canvas_free(small);
}

/* c가 NULL이면 그리지 않고 높이만 잰다 */
int compose_shout(canvas_t *c, int cx, int y, int max_w, const char *s, color_t col)
{
    char line[2][64];
    int n = 1, h = 0;
    if (!s || !s[0]) return 0;
    snprintf(line[0], sizeof line[0], "%s", s);
    const char *sp = strchr(s, ' ');
    if (compose_big_w(s, 2) > max_w && sp) {         /* 한 줄로 들어가지 않으면 빈칸에서 나눈다 */
        snprintf(line[0], sizeof line[0], "%.*s", (int)(sp - s), s);
        snprintf(line[1], sizeof line[1], "%s", sp + 1);
        n = 2;
    }
    for (int i = 0; i < n; i++) {
        compose_big_text(c, cx - compose_big_w(line[i], 2) / 2, y + h, line[i], col, 2);
        h += compose_big_h(line[i], 2);
    }
    return h;
}

/* ---- 내 칸 위에 덧그리는 안내 ---- */
#define HINT_BLINK 8          /* 가만히 있는 사람에게 띄우는 안내가 깜빡이는 간격(틱) */
#define LAST_TICKS 60         /* 판이 끝나기 전 이만큼(3초)은 남은 초를 크게 세고 내 칸의 테두리를 깜빡인다 */
#define TUG_RANGE  40         /* 줄다리기 막대가 한쪽 끝까지 가는 점수 차이 */
#define OUT_NOTE_Y 15         /* 뛰는 중이 아닌 사람에게 띄우는 안내의 위치(내 칸의 위에서부터). 스테이지가 칸 맨 위에 그리는
                                 생명과 점수 아래, 가운데의 "탈락" 글자 위다. 맨 아래의 내 몸은 가리지 않는다 */

/* 내 칸의 가로 가운데, 위 y에 글자 한 줄을 작은 검은 상자에 담아 놓는다. 상자의 높이를 돌려준다 */
static int pane_note(canvas_t *c, int y, const char *s, color_t col)
{
    int w = ui_text_w(s) + 6, h = ui_text_h(s) > UI_FONT_H ? 14 : 10;
    int x = ME_X + (PANE_W - w) / 2;
    ui_rect(c, x, y, w, h, C_BLACK);
    ui_text(c, x + 3, y + 1, s, col);
    return h;
}

/* ---- 콤보와 손맛 (때는 juice.c가 정한다) ----
 * 내 칸 안에는 테두리와 그 안쪽 가장자리만 쓴다. 칸 안의 어느 자리든 어떤 스테이지는 캐릭터나 안내를 그리므로
 * (날기의 새는 천장까지 날고, 보트와 달리기는 맨 위 줄 아래에 안내를 쓴다) 글자는 코어의 아래 띠에 둔다.
 *   득점: 테두리가 잠깐 초록이 되고, 칸의 왼쪽과 오른쪽 가장자리를 따라 불꽃이 튀어 오른다(득점이 클수록, 콤보가
 *         높을수록 많다). 아래 띠의 "YOU n"이 몇 틱 튄다. 콤보 숫자가 오르는 득점에서만 그런다(점수가 매 틱 오르는
 *         스테이지에서도 COMBO_STEP_GAP틱에 한 번이다)
 *   콤보 2 이상: 아래 띠의 "FLY n" 뒤에 검은 딱지로 "XN"과, 그 밑에 끊기기까지 남은 시간을 줄어드는 선으로.
 *         숫자가 오른 순간에는 딱지가 위로 커지며 뒤집힌 색으로 번쩍인다. 줄다리기 막대는 그만큼 짧아진다
 *   피버(콤보 FEVER_AT 이상): 테두리에 무지개가 돌고 불꽃이 계속 오른다. 피버가 시작되고 1초 동안 딱지에 "FEVER!"
 *   실점: 테두리가 잠깐 빨강이 된다. 콤보 3 이상이 끊겼으면 딱지 자리에 잠깐 "끊김"
 *   초파리의 득점: 초파리 칸의 테두리가 잠깐 빨강이 된다
 *   판정 한 마디: 득점 때 "PERFECT", "좋아!", "아슬!"을 내 칸의 위쪽 가운데에 0.6초만 띄운다(칸 안에 쓰는 유일한 글자라
 *         짧게, 검은 테두리를 둘러서). 고르는 규칙은 juice.c에 있다
 * 앞뒤가 바뀐 순간("역전!", "추월당함!"이 막대 자리에 뜬다)에는 딱지를 그리지 않는다.
 * 불꽃의 자리는 틱 번호를 섞은 수로 정한다(그림을 그릴 때마다 같은 틱이면 같은 자리다). */
#define PULSE_TICKS 4         /* 득점, 실점 때 테두리의 색이 바뀌어 있는 틱(앞의 2틱은 안쪽 줄까지 두 줄) */
#define SPARK_LIFE  10        /* 불꽃 하나가 떠 있는 틱 */
#define JUMP_TICKS  3         /* 콤보 숫자가 오른 뒤 딱지가 커져 있는 틱 */
#define POP_TICKS   4         /* 아래 띠의 내 점수가 튀는 틱 */
#define BREAK_TICKS 16        /* "끊김"을 보여 주는 틱 */
#define FEVER_SHOUT 20        /* 피버가 시작된 뒤 딱지에 "FEVER!"를 쓰는 틱. 그 뒤에는 숫자만 쓴다(오래 깜빡이면 시끄럽다) */
#define SPARK_TOP   14        /* 불꽃은 내 칸의 위에서 이만큼 아래에서 사라진다(스테이지가 맨 위에 그리는 줄) */
#define SPARK_LOW   20        /* 불꽃은 내 칸의 아래에서 이만큼 위에서부터 떠오른다(스테이지가 맨 아래에 그리는 줄) */
#define JUDGE_TICKS 12        /* 판정 한 마디가 떠 있는 틱(0.6초) */
#define JUDGE_Y     34        /* 판정 한 마디가 처음 뜨는 높이(내 칸의 위에서부터). 위쪽의 안내 줄들 아래다 */

static color_t combo_color(int combo);

/* 검은 테두리를 두른 글 한 줄(가로 가운데 cx, 위 y) */
static void outlined(canvas_t *c, int cx, int y, const char *s, color_t ink)
{
    int x = cx - ui_text_w(s) / 2;
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++)
            if (dx || dy) ui_text(c, x + dx, y + dy, s, C_BLACK);
    ui_text(c, x, y, s, ink);
}

/* 판정 한 마디: 내 칸의 위쪽 가운데에 튀어나왔다가 떠오르며 사라진다. 처음 2틱은 두 배로 크게, 그 뒤는 보통 크기로
 * 검은 테두리를 둘러 쓴다(게임 그림 위에서도 읽힌다). 칸 안을 잠깐 가리므로 짧게만 띄운다.
 * 콤보가 2 이상이면 그 바로 밑에 "콤보 xN"을 같이 띄우고 같이 거둔다(픽셀 그림 화면의 도장 곁 콤보와 같은 뜻. 숫자는 아래 띠의
 * 딱지와 같은 그 틱의 콤보) */
static void draw_judge(canvas_t *c, const juice_view_t *j)
{
    static const char *const word[] = { "", "PERFECT", "좋아!", "아슬!" };     /* PERFECT는 두 배로 키워도 칸에 들어가게 느낌표를 뺀다 */
    static const color_t col[] = { C_TEXT, C_YELLOW, C_GOOD, C_ORANGE };
    if (j->judge <= JUDGE_NONE || j->judge > JUDGE_CLOSE || j->judge_age >= JUDGE_TICKS) return;
    const char *s = word[j->judge];
    int cx = ME_X + PANE_W / 2, a = j->judge_age, below;
    color_t ink = a >= JUDGE_TICKS - 3 ? C_GRAY3 : col[j->judge];          /* 사라지기 직전에는 흐리게 */
    if (a < 2 && compose_shout(NULL, 0, 0, PANE_W - 4, s, ink) <= 2 * UI_KFONT_H + 4) {
        compose_shout(c, cx, TOP_H + JUDGE_Y - 6, PANE_W - 4, s, ink);
        below = TOP_H + JUDGE_Y - 6 + 2 * UI_KFONT_H + 6;
    } else {
        int y = TOP_H + JUDGE_Y - (a - 2) / 2;
        outlined(c, cx, y, s, ink);
        below = y + UI_KFONT_H + 2;
    }
    if (j->combo >= 2) {
        char buf[24];
        snprintf(buf, sizeof buf, "콤보 x%d", j->combo);
        outlined(c, cx, below, buf, a >= JUDGE_TICKS - 3 ? C_GRAY3 : (a < 2 ? C_WHITE : combo_color(j->combo)));
    }
}

static const color_t rainbow[] = { C_RED, C_ORANGE, C_YELLOW, C_GREEN, C_CYAN, C_BLUE, C_PURPLE, C_PINK };
#define RAINBOW_N ((int)(sizeof rainbow / sizeof rainbow[0]))
static const color_t warm[] = { C_YELLOW, C_ORANGE, C_PINK, C_WHITE };     /* "FEVER!"의 색 */

/* 콤보의 색: 2는 흰색, 3~4는 노랑, 피버는 주황(딱지 밑의 선은 분홍) */
static color_t combo_color(int combo)
{
    if (combo >= FEVER_AT) return C_ORANGE;
    return combo >= 3 ? C_YELLOW : C_WHITE;
}

/* 네모의 테두리를 무지개로. 색 띠가 틱마다 시계 방향으로 돈다 */
static void rainbow_rect(canvas_t *c, int x, int y, int w, int h, int tick)
{
    #define RB(p) rainbow[((((p) - tick * 3) % (RAINBOW_N * 8) + RAINBOW_N * 8) % (RAINBOW_N * 8)) / 8]
    int p = 0;
    for (int i = 0; i < w; i++, p++) ui_px(c, x + i, y, RB(p));
    for (int i = 1; i < h; i++, p++) ui_px(c, x + w - 1, y + i, RB(p));
    for (int i = w - 2; i >= 0; i--, p++) ui_px(c, x + i, y + h - 1, RB(p));
    for (int i = h - 2; i >= 1; i--, p++) ui_px(c, x, y + i, RB(p));
    #undef RB
}

/* 불꽃 하나. side 0은 내 칸의 왼쪽 가장자리, 1은 오른쪽. h가 자리와 빠르기를 정하고, a는 떠오른 뒤 지난 틱이다 */
static color_t spark_color(int combo, uint32_t h)
{
    if (combo >= FEVER_AT) return rainbow[(h >> 20) % RAINBOW_N];
    if ((h >> 20) % 3 == 0) return C_WHITE;
    return combo >= 3 ? C_YELLOW : C_GOOD;
}

/* 불꽃의 꼬리 색: 머리보다 조금 어둡게 */
static color_t spark_tail(color_t col)
{
    switch (col) {
    case C_WHITE: return C_GRAY3;
    case C_GOOD: return C_GREEN;
    case C_YELLOW: return C_ORANGE;
    default: return col;
    }
}

static void spark(canvas_t *c, int side, uint32_t h, int a, int combo)
{
    color_t col = a < 2 ? C_WHITE : spark_color(combo, h);                      /* 막 튄 불꽃은 희다 */
    int inset = 1 + (int)(h % 6);
    int x = side ? ME_X + PANE_W - 3 - inset : ME_X + inset;
    int y = TOP_H + PANE_H - SPARK_LOW - (int)((h >> 4) % 50) - a * (2 + (int)((h >> 10) % 3));
    if (((h >> 13) + (uint32_t)a) % 3 == 0) x += side ? -1 : 1;                  /* 조금씩 흔들린다 */
    if (y <= TOP_H + SPARK_TOP) return;
    int sz = a < SPARK_LIFE - 3 && (h >> 16) % 3 != 0 ? 2 : 1;                   /* 대개 2x2, 끝 무렵에는 한 점 */
    ui_rect(c, x, y, sz, sz, col);
    if (y + sz + 1 < TOP_H + PANE_H - 1) ui_rect(c, x + sz / 2, y + sz, 1, 2, spark_tail(col));
}

static void draw_sparks(canvas_t *c, const juice_view_t *j)
{
    if (j->gain_age < SPARK_LIFE) {                  /* 득점: 한 번에 튀는 불꽃 */
        int n = 4 + j->gain / 2 + j->combo / 2;
        if (n > 8) n = 8;
        uint32_t at = (uint32_t)(j->tick - j->gain_age);
        for (int side = 0; side < 2; side++)
            for (int k = 0; k < n; k++) {
                uint32_t h = mix(at, (uint32_t)(side * 16 + k), 41u);
                int a = j->gain_age - (int)((h >> 24) % 2);                     /* 한 틱 늦게 떠오르는 것도 있다 */
                if (a >= 0) spark(c, side, h, a, j->combo);
            }
    }
    if (j->fever)                                    /* 피버: 두 틱에 하나꼴로 양쪽에서 계속 오른다 */
        for (int a = 0; a < SPARK_LIFE && a <= j->fever_age; a++)
            for (int side = 0; side < 2; side++) {
                uint32_t h = mix((uint32_t)(j->tick - a), (uint32_t)side, 97u);
                if ((h >> 28) % 2 == 0) spark(c, side, h, a, j->combo);
            }
}

/* 내 칸의 테두리 위에 득점과 실점의 깜빡임, 피버의 무지개를 그린다. 앞뒤가 바뀐 순간(flip)에는 그리지 않는다.
 * 마지막 3초에는 바깥 줄의 깜빡임을 그대로 두고 안쪽 줄에만 그린다 */
static void draw_juice_edge(canvas_t *c, const juice_view_t *j, int last)
{
    color_t pulse = C_NONE;
    int age = 0;
    if (j->loss_age < PULSE_TICKS && j->loss_age <= j->gain_age) { pulse = C_RED; age = j->loss_age; }
    else if (j->gain_age < PULSE_TICKS) { pulse = C_GOOD; age = j->gain_age; }
    if (pulse != C_NONE) {
        if (!last) frame_rect(c, ME_X - 1, TOP_H - 1, PANE_W + 2, PANE_H + 2, pulse);
        if (age < 2 || last) frame_rect(c, ME_X, TOP_H, PANE_W, PANE_H, pulse);
    } else if (j->fever && !last) {
        rainbow_rect(c, ME_X - 1, TOP_H - 1, PANE_W + 2, PANE_H + 2, j->tick);
    }
}

/* 아래 띠(위 by)의 x에 콤보 딱지: "XN", 피버가 시작된 1초 동안 "FEVER!", 끊겼으면 "끊김".
 * 딱지의 폭을 돌려준다. 그릴 것이 없으면 0 */
static int draw_combo(canvas_t *c, const juice_view_t *j, int x, int by)
{
    static const char fever[] = "FEVER!", cut[] = "끊김";
    int w = ui_text_w(fever) + 6;                    /* 딱지의 폭은 늘 같다(줄다리기 막대가 숫자마다 움직이지 않게) */
    if (j->combo >= 2) {
        char num[16];
        snprintf(num, sizeof num, "X%d", j->combo);
        if (ui_text_w(num) + 6 > w) w = ui_text_w(num) + 6;
        color_t col = combo_color(j->combo);
        if (j->gain_age < JUMP_TICKS) {
            /* 숫자가 막 올랐다: 딱지가 위로 커지며(내 칸의 맨 아래를 몇 줄 덮는다) 흰색, 그다음 콤보의 색으로 뒤집혀 번쩍인다 */
            int up = JUMP_TICKS - j->gain_age;
            ui_rect(c, x - 1, by - up, w + 2, 11 + up, j->gain_age == 0 ? C_WHITE : col);
            ui_text(c, x + (w - ui_text_w(num)) / 2, by + 2 - up, num, C_BLACK);
        } else {
            int shout = j->fever && j->fever_age < FEVER_SHOUT;
            ui_rect(c, x, by, w, 11, C_BLACK);
            ui_text(c, x + (w - ui_text_w(shout ? fever : num)) / 2, by + 1, shout ? fever : num,
                    shout ? warm[(j->tick / 2) % 4] : col);
            /* 끊기기까지 남은 시간: 딱지 밑의 선이 줄어든다 */
            ui_rect(c, x + 2, by + 9, (w - 4) * j->window / COMBO_WINDOW, 1, j->fever ? C_PINK : col);
        }
        return w;
    }
    if (j->break_age < BREAK_TICKS && j->broken >= 3) {
        ui_rect(c, x, by - 2, w, 13, C_BLACK);       /* 한글은 12줄이라 딱지를 위로 두 줄 늘린다 */
        ui_text(c, x + (w - ui_text_w(cut)) / 2, by - 1, cut, j->break_age < 2 ? C_RED : C_GRAY3);
        return w;
    }
    return 0;
}

void compose_fit(char *s, int max_w)
{
    size_t n = strlen(s);
    while (n > 0 && ui_text_w(s) > max_w) {
        do n--; while (n > 0 && ((unsigned char)s[n] & 0xC0) == 0x80);   /* 글자 하나(UTF-8의 이어지는 바이트까지)를 뺀다 */
        s[n] = '\0';
    }
    while (n > 0 && s[n - 1] == ' ') s[--n] = '\0';
}

int compose_top_free_x(void) { return SCREEN_W - 3 - ui_text_w("R9  TIME 99") - 6; }

/* 위 띠의 조작 키: 묶음마다 낮은 자판들과 그 키로 하는 일. 지금 누른 키는 노랗게 내려앉는다. 차지한 너비를 돌려준다 */
static int top_keys(canvas_t *full, const hud_t *hud, int blink, int x_max)
{
    keycap_group_t g[KEYCAP_GROUPS];
    int n = keycap_parse(hud->controls, hud->verb, g), x = 2;
    for (int i = 0; i < n; i++) {
        /* x_max(오른쪽의 남은 시간 앞)를 넘는 묶음은 통째로 뺀다(오른쪽 글자와 겹치거나 글자가 잘리지 않게) */
        int gw = 1 + ui_text_w(g[i].what);
        for (int k = 0; k < g[i].n; k++) gw += ui_keycap_mini_w(g[i].key[k]) + 1;
        if (x + gw > x_max) break;
        for (int k = 0; k < g[i].n; k++) x += ui_keycap_mini(full, x, 0, g[i].key[k], hud->keys) + 1;
        x += 1;
        ui_text(full, x, 3 - UI_KFONT_LATIN_DY, g[i].what, blink ? C_YELLOW : C_CYAN);
        x += ui_text_w(g[i].what) + 6;
    }
    return x - 6 - 3;
}

/* 맞았을 때(실점) 내 칸이 흔들리는 양: 실점 뒤 틱마다 가로, 세로 픽셀. 점점 잦아든다 */
#define SHAKE_TICKS 5
static const int shake_dx[SHAKE_TICKS] = { 3, -3, 2, -1, 1 }, shake_dy[SHAKE_TICKS] = { -1, 1, 0, 1, 0 };

/* 칸 하나를 (x, y)의 w x h 자리에 dx, dy만큼 밀어서 놓는다. 자리 밖으로 나간 곳은 자르고 비는 곳은 검게 둔다 */
static void blit_shifted(canvas_t *full, int x, int y, const canvas_t *src, int dx, int dy)
{
    ui_rect(full, x, y, src->w, src->h, C_BLACK);
    for (int sy = 0; sy < src->h; sy++) {
        int ty = sy + dy;
        if (ty < 0 || ty >= src->h) continue;
        for (int sx = 0; sx < src->w; sx++) {
            int tx = sx + dx;
            color_t c = src->px[sy * src->w + sx];
            if (tx < 0 || tx >= src->w || c == C_NONE) continue;
            full->px[(y + ty) * full->w + x + tx] = c;
        }
    }
}

void compose_stage_frame(canvas_t *full, const canvas_t *fly, canvas_t *const panes[],
                         int n_players, int me, const hud_t *hud)
{
    char buf[64];
    ui_clear(full, C_BLACK);

    /* 위 띠 */
    ui_rect(full, 0, 0, SCREEN_W, TOP_H - 1, C_GRAY1);
    /* 왼쪽에는 조작 키를 판 내내 보여 준다(게임 이름은 규칙 설명에서 이미 봤다). 조작 키가 없으면 게임 이름을 쓴다.
     * 한글은 한 줄이 12픽셀이라 위로 올려 놓는다. 그러면 글자열 안의 영문이 오른쪽 글자와 같은 높이가 된다 */
    int keys = hud->controls && hud->controls[0];
    int blink = hud->hint > 0 && ((hud->hint - 1) / HINT_BLINK) % 2 == 0;     /* 가만히 있는 사람에게 깜빡여 알린다 */
    /* 오른쪽의 남은 시간("R2  TIME 15", 좁으면 "TIME 15")과 겹치지 않게 왼쪽 글자는 짧은 쪽 앞에서 멈춘다. 관전 중(lives < 0)에는
     * 왼쪽을 비워 둔다: 관전 안내("WATCHING 이름", screen_spectate)가 그 자리에 온다 */
    char tshort[24];
    snprintf(tshort, sizeof tshort, "TIME %d", (hud->ticks_left + 19) / 20);
    int x_max = SCREEN_W - 3 - ui_text_w(tshort) - 6;
    char left[64];
    utf8_copy(left, sizeof left, keys ? hud->controls : (hud->title ? hud->title : ""));
    int left_w = 0;
    if (hud->lives < 0) {
        left_w = 0;
    } else if (keys && hud->keys) {
        left_w = top_keys(full, hud, blink, x_max);
    } else {
        compose_fit(left, x_max - 3);
        left_w = ui_text_w(left);
        ui_text(full, 3, ui_text_h(left) > UI_FONT_H ? 3 - UI_KFONT_LATIN_DY : 3, left, keys ? (blink ? C_YELLOW : C_CYAN) : C_YELLOW);
    }
    /* 심지: 띠의 맨 아래 두 줄이 남은 시간만큼 왼쪽부터 차 있다. 줄어들수록 초록, 노랑, 빨강이 된다 */
    int last = hud->ticks_left < LAST_TICKS;
    if (hud->n_ticks > 0 && hud->ticks_left > 0) {
        int w = SCREEN_W * hud->ticks_left / hud->n_ticks;
        ui_rect(full, 0, TOP_H - 3, w > SCREEN_W ? SCREEN_W : w, 2,
                last ? C_RED : (hud->ticks_left * 3 < hud->n_ticks ? C_WARN : C_GOOD));
    }
    snprintf(buf, sizeof buf, "R%d  TIME %d", hud->round, (hud->ticks_left + 19) / 20);
    if (3 + left_w + 6 > SCREEN_W - 3 - ui_text_w(buf))                 /* 조작 키가 길면 라운드 번호를 뺀다 */
        snprintf(buf, sizeof buf, "TIME %d", (hud->ticks_left + 19) / 20);
    ui_text(full, SCREEN_W - 3 - ui_text_w(buf), 3, buf, C_TEXT);

    /* 초파리 칸. 초파리가 득점하면 테두리가 잠깐 빨강이 된다 */
    const juice_view_t *j = &hud->juice;
    canvas_blit(full, FLY_X, TOP_H, fly);
    frame_rect(full, FLY_X - 1, TOP_H - 1, PANE_W + 2, PANE_H + 2,
               !j->on || j->fly_age >= 4 ? C_GRAY2 : (j->fly_age < 2 ? C_RED : CX_MAROON));

    /* 내 칸(테두리 강조). 방금 점수를 잃었으면 몇 틱 흔들린다 */
    if (me >= 0 && me < n_players) {
        int a = j->on && !hud->fast ? j->loss_age : JUICE_NEVER;
        if (a >= 0 && a < SHAKE_TICKS) blit_shifted(full, ME_X, TOP_H, panes[me], shake_dx[a], shake_dy[a]);
        else canvas_blit(full, ME_X, TOP_H, panes[me]);
    }
    /* 테두리: 앞뒤가 바뀐 순간에는 초록(역전)이나 빨강(추월당함), 마지막 3초에는 빨강과 노랑이 번갈아 깜빡인다 */
    color_t edge = hud->flip > 0 ? C_GOOD : (hud->flip < 0 ? C_RED : (last && (hud->ticks_left / 5) % 2 ? C_RED : C_YELLOW));
    frame_rect(full, ME_X - 1, TOP_H - 1, PANE_W + 2, PANE_H + 2, edge);
    if (hud->flip) frame_rect(full, ME_X, TOP_H, PANE_W, PANE_H, edge);
    else if (j->on) draw_juice_edge(full, j, last);
    if (j->on) draw_sparks(full, j);
    if (j->on && !hud->out && !hud->fast && !hud->verb_big) draw_judge(full, j);

    /* 오른쪽 위: 다른 참가자 한 명을 절반 크기로, 또는 키보드 치는 초파리. hud->watch가 정한다 */
    frame_rect(full, OTHER_X - 1, TOP_H - 1, OTHER_W + 1, OTHER_H + 1, C_GRAY2);
    if (hud->watch == WATCH_FLY) {
        flycam_draw(full, OTHER_X, TOP_H, hud->brain_rate, hud->ticks_left / 2, fly);
    } else if (hud->watch >= 0 && hud->watch < n_players && hud->watch != me) {
        canvas_blit_half(full, OTHER_X, TOP_H, panes[hud->watch]);
        snprintf(buf, sizeof buf, "P%d", hud->watch + 1);
        ui_text(full, OTHER_X + 2, TOP_H + 2, buf, C_WHITE);
    }
    ui_text(full, OTHER_X + OTHER_W - 20, TOP_H + OTHER_H - 10, "TAB", C_GRAY3);    /* 이 칸에 볼 사람을 바꾸는 키 */

    /* 오른쪽 아래: 초파리 뇌 표시 */
    compose_brain_panel(full, OTHER_X, TOP_H + OTHER_H, hud->brain_stim, hud->brain_rate, hud->brain_map,
                        hud->ticks_left / 2);
    if (hud->fly_say && hud->fly_say[0]) {           /* 초파리의 한 마디: 뇌의 반응이 막 켜졌다 */
        int w = ui_text_w(hud->fly_say) + 4;
        int x = OTHER_X + (OTHER_W - w) / 2;
        ui_rect(full, x, TOP_H + OTHER_H + 1, w, 14, C_BLACK);
        ui_text(full, x + 2, TOP_H + OTHER_H + 2, hud->fly_say, C_WARN);
    }

    /* 아래 띠 */
    int by = TOP_H + PANE_H + 1;
    ui_rect(full, 0, by, SCREEN_W, SCREEN_H - by, C_GRAY1);
    snprintf(buf, sizeof buf, "YOU %d   FLY %d", hud->my_score, hud->fly_score);
    {
        /* 득점하면 "YOU n"이 몇 틱 튄다: 초록 바탕에 흰 글자로 한 픽셀 올라갔다가, 노랑으로 */
        char you[24];
        int pop = j->on ? j->gain_age : JUICE_NEVER;
        color_t col = hud->my_score >= hud->fly_score ? C_GOOD : C_BAD;
        snprintf(you, sizeof you, "YOU %d", hud->my_score);
        if (pop < 2) ui_rect(full, 1, by, ui_text_w(you) + 3, 11, C_GREEN);
        ui_text(full, 3, by + 2 - (pop < 2), you, pop < 2 ? C_WHITE : (pop < POP_TICKS ? C_YELLOW : col));
        ui_text(full, 3 + ui_text_w(you), by + 2, buf + strlen(you), col);
    }
    /* 초파리와의 줄다리기: 막대의 초록이 내 몫이고 빨강이 초파리의 몫이다. 점수가 같으면 반반이고, 앞설수록 초록이
     * 넓어진다. 앞뒤가 바뀐 순간에는 막대 자리에 "역전!"이나 "추월당함!"을 쓴다 */
    int tx0 = 3 + ui_text_w(buf) + 8, tx1 = SCREEN_W - 3 - 44 - 6;
    /* 콤보 딱지는 막대의 왼쪽 끝에 놓고 막대를 그만큼 줄인다. 앞뒤가 바뀐 순간에는 그 글자에 자리를 내준다 */
    int chip = j->on && !hud->flip ? draw_combo(full, j, tx0 - 4, by) : 0;
    if (chip > 0) tx0 += chip + 1;
    if (hud->flip) {
        const char *say = hud->flip > 0 ? "역전!" : "추월당함!";
        ui_text(full, (tx0 + tx1 - ui_text_w(say)) / 2, by - 1, say, hud->flip > 0 ? C_GOOD : C_BAD);
    } else if (tx1 - tx0 >= 30) {
        int d = hud->my_score - hud->fly_score, w = tx1 - tx0;
        d = d > TUG_RANGE ? TUG_RANGE : (d < -TUG_RANGE ? -TUG_RANGE : d);
        int mid = tx0 + w / 2 + d * (w / 2 - 2) / TUG_RANGE;             /* 두 몫이 만나는 곳 */
        ui_rect(full, tx0, by + 3, mid - tx0, 5, C_GOOD);
        ui_rect(full, mid, by + 3, tx1 - mid, 5, C_RED);
        ui_rect(full, mid - 1, by + 2, 2, 7, C_WHITE);                   /* 매듭 */
        ui_rect(full, tx0 + w / 2, by + 9, 1, 2, C_TEXT);                /* 가운데 눈금 */
    }
    /* 남은 기회. 0이면 이번 라운드는 부활전이다(이기면 기회 1개로 돌아온다). 음수이면 내 것이 아니라(관전) 쓰지 않는다 */
    if (hud->lives == 0) {
        ui_text(full, SCREEN_W - 3 - ui_text_w("부활전"), by - 1, "부활전", C_ORANGE);    /* 한글은 12줄이라 한 줄 올려 쓴다 */
    } else if (hud->lives > 0) {
        snprintf(buf, sizeof buf, "LIVES %d", hud->lives);
        ui_text(full, SCREEN_W - 3 - ui_text_w(buf), by + 2, buf, C_TEXT);
    }

    /* 게임이 시작하고 1초: 할 일을 내 칸 가운데에 크게 */
    if (hud->verb_big && hud->verb && hud->verb[0]) {
        int h = compose_shout(NULL, 0, 0, PANE_W - 4, hud->verb, C_YELLOW);
        compose_shout(full, ME_X + PANE_W / 2, TOP_H + (PANE_H - h) / 2, PANE_W - 4, hud->verb, C_YELLOW);
    }
    /* 마지막 3초: 남은 초를 내 칸 위쪽에 크게 센다. 초마다 앞의 반 초만 보여서 게임 그림을 오래 가리지 않는다 */
    if (last && hud->ticks_left > 0 && hud->hint == 0 && !hud->out && !hud->fast && hud->ticks_left % 20 >= 10) {
        snprintf(buf, sizeof buf, "%d", hud->ticks_left / 20 + 1);
        compose_shout(full, ME_X + PANE_W / 2, TOP_H + 18, PANE_W - 4, buf, C_RED);
    }
    /* 가만히 있는 사람에게: 내 칸 위쪽에 할 일과 조작 키를 작게. 조작 키가 칸보다 길면 위 띠의 조작 키만 깜빡인다 */
    if (hud->hint > 0) {
        int y = TOP_H + 2;
        if (hud->verb && hud->verb[0]) y += pane_note(full, y, hud->verb, blink ? C_YELLOW : C_WHITE);
        if (keys && ui_text_w(hud->controls) + 6 <= PANE_W) pane_note(full, y, hud->controls, blink ? C_CYAN : C_WHITE);
    }
    /* 뛰는 중이 아닌 사람에게: 내 칸 아래쪽에 지금 할 수 있는 일을 알린다. 탈락했으면 되살아나는 키와 남은 시간을
     * 넘기는 키, 더 할 일이 없으면(완주 등) 다른 사람을 기다리는 중임을. 사람 참가자가 모두 뛰지 않게 되면 저절로
     * 빨리 감는데, 되살아날 수 있는 사람이 있으면 몇 초를 기다리므로 남은 초를 같이 쓴다. 빨리 감는 동안에는 그것만 알린다 */
    if (hud->fast) {
        pane_note(full, TOP_H + OUT_NOTE_Y, "빨리 감기", C_YELLOW);
    } else if (hud->out) {
        int down = hud->out == 2 && !hud->skip;
        if (hud->auto_secs > 0) snprintf(buf, sizeof buf, "%s %d", down ? "SPACE 넘기기" : "곧 넘어감", hud->auto_secs);
        else snprintf(buf, sizeof buf, "%s", down ? "SPACE 넘기기" : "다른 사람 대기");
        int y = TOP_H + OUT_NOTE_Y;
        if (down) y += pane_note(full, y, "R 부활", C_GOOD);
        pane_note(full, y, buf, down ? C_WHITE : C_GRAY3);
    }
}

int compose_my_pane_xy(int screen_x, int screen_y, int *pane_x, int *pane_y)
{
    int x = screen_x - ME_X, y = screen_y - TOP_H;
    if (x < 0 || y < 0 || x >= PANE_W || y >= PANE_H) return 0;
    *pane_x = x;
    *pane_y = y;
    return 1;
}

int compose_pane_to_screen(int pane_x, int pane_y, int *screen_x, int *screen_y)
{
    if (pane_x < 0 || pane_y < 0 || pane_x >= PANE_W || pane_y >= PANE_H) return 0;
    *screen_x = ME_X + pane_x;
    *screen_y = TOP_H + pane_y;
    return 1;
}
