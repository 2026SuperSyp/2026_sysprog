/* bot_boat.h : 봇(client --bot)이 보트 탈출에서 자기 차례에 맞는 노를 젓는 규칙
 *
 * 보트 탈출은 차례대로 노를 젓는 협동 판이다. 차례가 아닐 때 누르면 보트가 느려지고, 2명이면 0번은 늘 왼쪽 노,
 * 1번은 늘 오른쪽 노라서 한 사람이 젓지 않으면 보트가 제자리에서 돈다. 그래서 봇은 아무 키나 누르지 않고 자기 차례에만
 * 그 노를 한 번 젓는다. 사람만큼 잘하지는 않는다(물 튀기기, 쓴 열매, 차례 넘기기는 하지 않는다).
 *
 * 봇이 받는 것은 서버가 보낸 화면(칸 그림)뿐이다. 보트 탈출(stages/boat/boat.c의 stage_draw)은 내 칸의 위 띠에
 *   - 차례의 남은 시간 막대를 BOAT_BOT_BAR_Y 줄부터 4줄로 그린다. 내 차례면 노랑, 아니면 회색이다
 *   - 내 차례면 "내 차례" 뒤(BOAT_BOT_KEY_X, BOAT_BOT_KEY_Y)에 저을 노의 글자 "A" 또는 "D"를 쓴다. 저을 수 있으면
 *     노랑과 흰색으로 깜빡이고, 앞의 노질에서 너무 이르면 회색이다
 * 봇은 이 둘을 읽는다. 그림의 자리가 바뀌면 여기도 고친다(tests/test_boat_rules.c가 실제 그림으로 본다).
 * 칸 그림에는 실행기가 흔들기(좌우로 몇 픽셀)와 번쩍임(한 칸 건너 덮기)을 얹으므로 조금 어긋나도 읽고, 읽지 못하면
 * 누르지 않는다. 함수와 상수뿐이고 전역 변수는 없다(글자 본은 함수 안에 한 번만 만든다). */
#ifndef SSP_BOT_BOAT_H
#define SSP_BOT_BOAT_H

#include <string.h>
#include "ui.h"
#include "ui/ui_internal.h"

#define BOAT_BOT_TITLE   "보트 탈출"   /* 이 제목의 판에서만 쓴다(stage_info_t의 title) */
#define BOAT_BOT_BAR_Y   13            /* 남은 시간 막대의 첫 줄(boat.c: HUD_H - 4) */
#define BOAT_BOT_KEY_X   50            /* 노 글자의 왼쪽(boat.c: 2 + ui_text_w("내 차례") + 6) */
#define BOAT_BOT_KEY_Y   3
#define BOAT_BOT_SHAKE   4             /* 흔들기로 밀릴 수 있는 픽셀 수 */
#define BOAT_BOT_MISS    2             /* 글자 본과 다른 픽셀이 이만큼까지면 그 글자로 읽는다 */
#define BOAT_BOT_RETRY   8             /* 누른 뒤 이만큼(화면 수) 지나도 아직 내 차례면 다시 눌러 본다 */

enum { BOAT_BOT_NONE = 0, BOAT_BOT_LEFT, BOAT_BOT_RIGHT };

typedef struct {
    int sent_at;                       /* 이번 차례에 노를 저은 화면 번호. 차례가 아니게 되면 지운다 */
} boat_bot_t;

static inline void boat_bot_reset(boat_bot_t *b) { b->sent_at = -1000; }

/* 남은 시간 막대의 노란 칸 수(4줄 가운데 가장 많은 줄). 0이면 내 차례가 아니다 */
static inline int boat_bot_bar(const canvas_t *c)
{
    int best = 0;
    for (int y = BOAT_BOT_BAR_Y; y < BOAT_BOT_BAR_Y + 4 && y < c->h; y++) {
        int n = 0;
        for (int x = 0; x < c->w; x++) n += c->px[y * c->w + x] == C_YELLOW;
        if (n > best) best = n;
    }
    return best;
}

static inline int boat_bot_lit(color_t c) { return c == C_YELLOW || c == C_WHITE || c == C_GRAY3; }

/* 노 글자를 읽는다. BOAT_BOT_LEFT(A), BOAT_BOT_RIGHT(D), 못 읽으면 BOAT_BOT_NONE. *ready는 저을 수 있는가(회색이 아니다) */
static inline int boat_bot_side(const canvas_t *c, int *ready)
{
    static uint8_t mask[2][UI_FONT_H][UI_FONT_W];
    static int made;
    if (!made) {                                     /* 글자 본: 같은 글꼴로 한 번 그려 둔다 */
        canvas_t *t = canvas_new(UI_FONT_W, UI_FONT_H);
        if (!t) return BOAT_BOT_NONE;
        for (int k = 0; k < 2; k++) {
            ui_clear(t, C_BLACK);
            ui_text(t, 0, 0, k == 0 ? "A" : "D", C_WHITE);
            for (int y = 0; y < UI_FONT_H; y++)
                for (int x = 0; x < UI_FONT_W; x++) mask[k][y][x] = t->px[y * t->w + x] != C_BLACK;
        }
        canvas_free(t);
        made = 1;
    }
    int side = BOAT_BOT_NONE, best_miss = BOAT_BOT_MISS + 1, best_dx = 0;
    for (int dx = -BOAT_BOT_SHAKE; dx <= BOAT_BOT_SHAKE; dx++)
        for (int k = 0; k < 2; k++) {
            int miss = 0;
            for (int y = 0; y < UI_FONT_H; y++)
                for (int x = 0; x < UI_FONT_W; x++) {
                    int px = BOAT_BOT_KEY_X + dx + x, py = BOAT_BOT_KEY_Y + y;
                    int lit = px >= 0 && px < c->w && py < c->h && boat_bot_lit(c->px[py * c->w + px]);
                    miss += lit != mask[k][y][x];
                }
            if (miss < best_miss) { best_miss = miss; side = k == 0 ? BOAT_BOT_LEFT : BOAT_BOT_RIGHT; best_dx = dx; }
        }
    *ready = 0;
    if (side == BOAT_BOT_NONE) return side;
    for (int y = 0; y < UI_FONT_H; y++)
        for (int x = 0; x < UI_FONT_W; x++) {
            int px = BOAT_BOT_KEY_X + best_dx + x;
            color_t col = c->px[(BOAT_BOT_KEY_Y + y) * c->w + px];
            if (mask[side - 1][y][x] && (col == C_YELLOW || col == C_WHITE)) *ready = 1;
        }
    return side;
}

/* 이번 화면(frame은 받은 화면마다 하나씩 느는 번호, mine은 내 칸 그림)을 보고 저을 노를 돌려준다. 누를 것이 없으면
 * BOAT_BOT_NONE. 한 번 저으면 차례가 넘어간 것을 볼 때까지(또는 BOAT_BOT_RETRY장 동안) 다시 젓지 않는다: 누른 것이
 * 서버에 닿기 전에 온 화면에는 아직 내 차례로 보이고, 그때 또 누르면 다음 차례에 닿아 보트가 느려진다.
 * 같은 까닭으로 남은 시간이 4분의 1보다 적으면 젓지 않는다(차례가 끝난 뒤에 닿을 수 있다) */
static inline int boat_bot_key(boat_bot_t *b, int frame, const canvas_t *mine)
{
    int bar = boat_bot_bar(mine);
    if (bar == 0) {
        boat_bot_reset(b);
        return BOAT_BOT_NONE;
    }
    if (frame - b->sent_at < BOAT_BOT_RETRY) return BOAT_BOT_NONE;
    if (bar * 4 < PANE_W - 4) return BOAT_BOT_NONE;
    int ready, side = boat_bot_side(mine, &ready);
    if (side == BOAT_BOT_NONE || !ready) return BOAT_BOT_NONE;
    b->sent_at = frame;
    return side;
}

#endif
