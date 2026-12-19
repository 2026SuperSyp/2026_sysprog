/* 콤보와 손맛: 내 칸의 점수가 오르고 내리는 것을 보고 효과의 때를 정한다. 그리는 것은 compose.c가 한다.
 * 콤보의 규칙은 core/combo.h에 있고 서버의 보너스도 같은 규칙을 쓴다. 여기서는 그 위에 초파리의 득점과
 * 피버가 시작된 때만 더 적어 둔다. 설명은 ui_internal.h에 있다. */
#include "ui/ui_internal.h"
#include "ui/snd_cue.h"
#include "core/combo.h"

#define FLY_GAP COMBO_STEP_GAP   /* 초파리 칸의 테두리는 이만큼(틱)에 한 번까지만 깜빡인다(점수가 매 틱 오르는 스테이지) */

/* 판정 한 마디: 콤보 숫자가 오르는 득점마다 하나를 고른다.
 *   PERFECT   피버 중이거나, 이번 판에서 그때까지의 득점 평균보다 1.6배 이상 크게 얻었다
 *   아슬!     얻은 뒤에도 초파리와 CLOSE_GAP점 안쪽으로 붙어 있다(엎치락뒤치락)
 *   좋아!     그 밖
 * 점수가 매 틱 오르는 스테이지에서 쉴 새 없이 뜨지 않게 JUDGE_GAP틱에 한 번까지만 고른다 */
#define JUDGE_GAP 24
#define CLOSE_GAP 2

static struct {
    combo_t c;
    int fly_have, fly_last;      /* 초파리의 지난 점수 */
    int my_have, my_last;        /* 보는 칸의 지난 점수(효과음이 점수가 바뀐 양으로 사건을 가린다) */
    int fly_tick;                /* 초파리 칸의 테두리를 마지막으로 깜빡인 틱 */
    int fever_tick;              /* 피버가 시작된 틱 */
    int judge, judge_tick;       /* 마지막 판정 한 마디와 그 틱 */
    long gain_sum;               /* 이번 판의 득점(콤보 숫자가 오른 때의 점수)을 더한 것과 그 수 */
    int gain_n;
} J;

void juice_reset(void)
{
    combo_reset(&J.c);
    J.fly_have = 0;
    J.fly_last = 0;
    J.my_have = 0;
    J.my_last = 0;
    J.fly_tick = J.fever_tick = J.judge_tick = COMBO_NEVER;
    J.judge = JUDGE_NONE;
    J.gain_sum = 0;
    J.gain_n = 0;
}

/* 콤보 숫자가 오른 득점의 판정 */
static void judge_gain(int tick, int gain, int my_score, int fly_score)
{
    int pick = tick - J.judge_tick >= JUDGE_GAP, d = my_score - fly_score;
    if (pick) {
        if (combo_fever(&J.c) || (J.gain_n >= 2 && (long)gain * 10 * J.gain_n >= J.gain_sum * 16)) J.judge = JUDGE_PERFECT;
        else if (d <= CLOSE_GAP && d >= -CLOSE_GAP) J.judge = JUDGE_CLOSE;
        else J.judge = JUDGE_GOOD;
        J.judge_tick = tick;
    }
    J.gain_sum += gain;
    J.gain_n++;
}

void juice_step(int tick, int my_score, int fly_score, int state)
{
    if (!J.c.have) juice_reset();
    else if (tick < J.c.tick) juice_reset();         /* 틱이 되돌아갔다: 새 판이다 */
    else if (tick == J.c.tick) return;

    int was_fever = combo_fever(&J.c);
    int ev = combo_step(&J.c, tick, my_score, fly_score, state);
    if (!was_fever && combo_fever(&J.c)) J.fever_tick = tick;
    if ((ev & COMBO_EV_STEP) && J.c.step_gain > 0) judge_gain(tick, J.c.step_gain, my_score, fly_score);
    long dl = J.my_have ? (long)my_score - J.my_last : 0, df = J.fly_have ? (long)fly_score - J.fly_last : 0;   /* 넘치지 않게 */
    snd_juice_t sj = { .tick = tick, .ev = ev, .combo = J.c.combo, .fever = !was_fever && combo_fever(&J.c), .state = state,
                       .score = my_score, .delta = (int)(dl > 100000 ? 100000 : dl < -100000 ? -100000 : dl),
                       .fly_delta = (int)(df > 100000 ? 100000 : df < -100000 ? -100000 : df), .judge = J.judge_tick == tick ? J.judge : JUDGE_NONE };
    snd_cue_juice(&sj);                              /* 효과음(ui/snd_cue.h) */
    J.my_have = 1;
    J.my_last = my_score;

    if (J.fly_have && fly_score > J.fly_last && tick - J.fly_tick >= FLY_GAP) J.fly_tick = tick;
    J.fly_have = 1;
    J.fly_last = fly_score;
}

static int age(int now, int at)
{
    int a = now - at;
    return at <= COMBO_NEVER || a < 0 || a > JUICE_NEVER ? JUICE_NEVER : a;
}

juice_view_t juice_view(void)
{
    const combo_t *c = &J.c;
    juice_view_t v = { 0 };
    if (!c->have) return v;
    v.on = 1;
    v.tick = c->tick;
    v.combo = c->combo;
    v.window = combo_window_left(c);
    v.fever = combo_fever(c);
    v.fever_age = v.fever ? age(c->tick, J.fever_tick) : JUICE_NEVER;
    v.gain_age = age(c->tick, c->last_step_tick);
    v.gain = c->step_gain;
    v.loss_age = age(c->tick, c->loss_tick);
    v.break_age = age(c->tick, c->break_tick);
    v.broken = c->broken;
    v.fly_age = age(c->tick, J.fly_tick);
    v.judge = J.judge;
    v.judge_age = age(c->tick, J.judge_tick);
    return v;
}
