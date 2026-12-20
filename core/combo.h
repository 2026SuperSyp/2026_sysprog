/* combo.h : 콤보와 보너스의 규칙
 *
 * 화면(ui/juice.c, 콤보 글자와 피버)과 서버(판정 때의 보너스)가 같은 규칙을 쓰도록 여기 한 곳에만 적는다.
 * 함수와 상수뿐이고 전역 변수는 없다. 둘 다 받은 프레임의 점수(반올림한 정수)와 상태만 본다.
 *
 * 콤보: 점수가 연달아 오르는 것.
 *  - 점수가 오르면(득점) 콤보가 이어진다. 앞의 득점에서 COMBO_WINDOW틱 안에 다음 득점이 없으면 콤보는 조용히 끝나고,
 *    그다음 득점은 다시 1부터 센다.
 *  - 콤보 숫자는 COMBO_STEP_GAP틱에 한 번까지만 오른다. 매 틱 점수가 조금씩 오르는 스테이지(오르기, 달리기)에서
 *    숫자가 수백까지 가지 않게 하려는 것이다. 그 사이의 득점도 콤보가 끊기기까지의 시간은 새로 센다.
 *  - 점수가 내려가면(실점) 콤보는 0이 된다.
 *  - 뛰는 중(STAGE_PLAYING)이 아니면 콤보는 0이고 득점도 세지 않는다.
 *  - 콤보가 FEVER_AT 이상이면 "피버"다.
 *
 * 보너스: 미니게임 한 판의 판정 때 참가자의 누적 점수(순위 점수)에만 더한다. 초파리와 겨루는 그 판의 점수는
 * 바꾸지 않으므로 누가 이겼는지는 그대로다.
 *   역전승  BONUS_COMEBACK          이겼고, 어느 틱엔가 초파리에게 BEHIND_LEAD점 이상 뒤처졌었다
 *   퍼펙트  BONUS_PERFECT           이겼고, 점수가 한 번도 내려가지 않았고, 한 번도 탈락(STAGE_DOWN)하지 않았다
 *   피버    최고 콤보(BONUS_FEVER_CAP까지)   최고 콤보가 FEVER_AT에 닿았다(이기든 지든)
 *   연승    BONUS_STREAK_STEP x (연승 - 1)(BONUS_STREAK_CAP까지)   이번 판까지 2판 이상 연달아 이겼다
 * 그 판에 그 참가자의 프레임을 하나도 보지 못했으면(have가 0) 보너스는 없다.
 * 보스전의 2단계, 나간 참가자에게 주지 않는 것은 부르는 쪽(서버)이 정한다. */
#ifndef SSP_COMBO_H
#define SSP_COMBO_H

#include <stdint.h>
#include "stage.h"

#define COMBO_WINDOW    50       /* 앞의 득점에서 이만큼(틱) 안에 다음 득점이 있어야 콤보가 이어진다 */
#define COMBO_STEP_GAP  10       /* 콤보 숫자는 이만큼(틱)에 한 번까지만 오른다 */
#define FEVER_AT        5        /* 콤보가 이 이상이면 피버 */
#define BEHIND_LEAD     5        /* 초파리가 이만큼 이상 앞서면 "뒤처졌었다"로 친다 */
#define COMBO_SCORE_CAP 1000000  /* 점수를 이 범위로 잘라서 센다(서버의 SCORE_MAX와 같다) */

#define BONUS_COMEBACK    10     /* 역전승 */
#define BONUS_PERFECT     10     /* 퍼펙트 */
#define BONUS_FEVER_CAP   15     /* 피버: 최고 콤보만큼, 이 값까지 */
#define BONUS_STREAK_STEP 5      /* 연승: 첫 승 다음부터 한 판에 이만큼 */
#define BONUS_STREAK_CAP  15     /* 연승 보너스의 한도 */

enum { BONUS_F_COMEBACK = 1, BONUS_F_PERFECT = 2, BONUS_F_FEVER = 4, BONUS_F_STREAK = 8,
       BONUS_F_CHANCE = 16 };   /* 꼴찌 역전 찬스(core/chance.h): 마지막 라운드에 찬스를 받고 이겼다(+30). combo_bonus가 아니라 서버가 따로 더한다 */

/* combo_step이 돌려주는 사건(여러 개가 함께 올 수 있다) */
enum {
    COMBO_EV_GAIN = 1,           /* 점수가 올랐다(뛰는 중일 때만) */
    COMBO_EV_STEP = 2,           /* 콤보 숫자가 올랐다 */
    COMBO_EV_LOSS = 4,           /* 점수가 내려갔다 */
    COMBO_EV_BREAK = 8,          /* 이어지던 콤보가 실점으로 끊겼다(broken에 끊긴 숫자) */
    COMBO_EV_END = 16            /* 이어지던 콤보가 시간이 다 되었거나 뛰는 중이 아니게 되어 끝났다 */
};

typedef struct {
    int have;                    /* 프레임을 하나라도 보았다 */
    int tick;                    /* 마지막으로 본 틱 */
    int last_score;              /* 마지막으로 본 점수 */
    int combo, max_combo;        /* 지금 콤보와 이번 판의 최고 콤보 */
    int last_gain_tick;          /* 마지막 득점의 틱 */
    int last_step_tick;          /* 콤보 숫자가 마지막으로 오른 틱 */
    int step_gain;               /* 그때 오른 점수 */
    int dropped;                 /* 점수가 한 번이라도 내려갔다 */
    int was_behind;              /* 초파리에게 BEHIND_LEAD점 이상 뒤진 적이 있다 */
    int down_seen;               /* 탈락(STAGE_DOWN)한 적이 있다 */
    int loss_tick;               /* 마지막 실점의 틱 */
    int break_tick, broken;      /* 콤보가 실점으로 마지막으로 끊긴 틱과 그때의 숫자 */
} combo_t;

#define COMBO_NEVER (-1000000)   /* 아직 없었던 사건의 틱 */

static inline void combo_reset(combo_t *c)
{
    *c = (combo_t){ .last_gain_tick = COMBO_NEVER, .last_step_tick = COMBO_NEVER, .loss_tick = COMBO_NEVER,
                    .break_tick = COMBO_NEVER };
}

/* 새 틱마다 한 번 부른다. score, fly는 그 틱의 내 점수와 초파리 점수(반올림한 정수), state는 내 STAGE_*다.
 * 같은 틱을 다시 주면 아무것도 하지 않는다. 틱이 되돌아가면 새 판으로 보고 처음부터 센다.
 * 처음 본 프레임은 기준만 잡는다(득점으로 치지 않는다). 돌려주는 값은 COMBO_EV_*를 합친 것이다. */
static inline int combo_step(combo_t *c, int tick, int score, int fly, int state)
{
    int ev = 0;
    if (c->have && tick < c->tick) combo_reset(c);
    if (c->have && tick == c->tick) return 0;
    if (!c->have) combo_reset(c);
    /* 스테이지가 터무니없는 점수를 보내도 뺄셈이 넘치지 않게 자른다(서버가 받아 주는 한도와 같다) */
    score = score > COMBO_SCORE_CAP ? COMBO_SCORE_CAP : (score < -COMBO_SCORE_CAP ? -COMBO_SCORE_CAP : score);
    fly = fly > COMBO_SCORE_CAP ? COMBO_SCORE_CAP : (fly < -COMBO_SCORE_CAP ? -COMBO_SCORE_CAP : fly);
    if (state == STAGE_DOWN) c->down_seen = 1;
    if (fly - score >= BEHIND_LEAD) c->was_behind = 1;
    if (!c->have) {
        c->have = 1;
        c->tick = tick;
        c->last_score = score;
        return 0;
    }
    int d = score - c->last_score;
    c->tick = tick;
    c->last_score = score;

    if (c->combo > 0 && tick - c->last_gain_tick > COMBO_WINDOW) {
        c->combo = 0;
        ev |= COMBO_EV_END;
    }
    /* 실점은 뛰는 중인지를 보기 전에 센다. 점수를 잃은 틱에 탈락해도(마지막 생명) 이어지던 콤보는 "끊김"이다 */
    if (d < 0) {
        c->dropped = 1;
        c->loss_tick = tick;
        ev |= COMBO_EV_LOSS;
        if (c->combo > 0) {
            c->broken = c->combo;
            c->break_tick = tick;
            c->combo = 0;
            ev |= COMBO_EV_BREAK;
        }
    }
    if (state != STAGE_PLAYING) {
        if (c->combo > 0) {
            c->combo = 0;
            ev |= COMBO_EV_END;
        }
    } else if (d > 0) {
        ev |= COMBO_EV_GAIN;
        c->last_gain_tick = tick;
        if (c->combo == 0 || tick - c->last_step_tick >= COMBO_STEP_GAP) {
            c->combo++;
            c->last_step_tick = tick;
            c->step_gain = d;
            if (c->combo > c->max_combo) c->max_combo = c->combo;
            ev |= COMBO_EV_STEP;
        }
    }
    return ev;
}

static inline int combo_fever(const combo_t *c) { return c->combo >= FEVER_AT; }

/* 콤보가 끊기기까지 남은 틱. 콤보가 없으면 0 */
static inline int combo_window_left(const combo_t *c)
{
    if (c->combo <= 0) return 0;
    int left = COMBO_WINDOW - (c->tick - c->last_gain_tick);
    return left < 0 ? 0 : left;
}

/* 보너스 한 가지씩의 크기. 판정 화면이 flags, 최고 콤보, 연승만 받아서 줄마다의 값을 다시 셀 때도 쓴다 */
static inline int combo_fever_bonus(int max_combo)
{
    if (max_combo < FEVER_AT) return 0;
    return max_combo > BONUS_FEVER_CAP ? BONUS_FEVER_CAP : max_combo;
}

/* streak은 이번 판까지 연달아 이긴 판 수다(이번 판을 이겼으면 1 이상) */
static inline int combo_streak_bonus(int streak)
{
    if (streak < 2) return 0;
    int b = (streak - 1) * BONUS_STREAK_STEP;
    return b > BONUS_STREAK_CAP ? BONUS_STREAK_CAP : b;
}

typedef struct {
    int amount;                  /* 합 */
    int comeback, perfect, fever, streak;    /* 한 가지씩 */
    uint8_t flags;               /* BONUS_F_* */
} combo_bonus_t;

/* 한 판의 판정 때 한 참가자의 보너스. passed는 그 판을 이겼는지, streak은 이번 판까지의 연승(졌으면 0)이다.
 * 그 판의 프레임을 하나도 보지 못했으면(c->have가 0) 아무것도 주지 않는다 */
static inline combo_bonus_t combo_bonus(const combo_t *c, int passed, int streak)
{
    combo_bonus_t b = { 0 };
    if (!c->have) return b;
    if (passed && c->was_behind) { b.comeback = BONUS_COMEBACK; b.flags |= BONUS_F_COMEBACK; }
    if (passed && !c->dropped && !c->down_seen) { b.perfect = BONUS_PERFECT; b.flags |= BONUS_F_PERFECT; }
    if ((b.fever = combo_fever_bonus(c->max_combo)) > 0) b.flags |= BONUS_F_FEVER;
    if (passed && (b.streak = combo_streak_bonus(streak)) > 0) b.flags |= BONUS_F_STREAK;
    b.amount = b.comeback + b.perfect + b.fever + b.streak;
    return b;
}

/* 판 도중의 점수가 시간에 따라 저절로 오르는 판(stage_info_t의 score_by_time, 보트 탈출)의 보너스. 그 오름은 사람이 한
 * 일이 아니라서 콤보로 세지 않는다(피버 없음). 모두 같은 점수인 협동 판이고 화면의 초파리 점수는 거리라서 처음부터 팀보다
 * 높게 보이고(역전승이 늘 켜진다), 팀 점수는 시간만큼 오를 뿐이라 이기면 늘 퍼펙트다. 그래서 둘도 주지 않고 연승만 센다.
 * seen은 그 판에 그 참가자의 프레임을 하나라도 보았는가다(combo_bonus의 have와 같다) */
static inline combo_bonus_t combo_bonus_by_time(int seen, int passed, int streak)
{
    combo_bonus_t b = { 0 };
    if (seen && passed && (b.streak = combo_streak_bonus(streak)) > 0) b.flags |= BONUS_F_STREAK;
    b.amount = b.streak;
    return b;
}

#endif
