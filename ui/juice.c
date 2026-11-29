/* 콤보와 손맛: 내 칸의 점수가 오르고 내리는 것을 보고 효과의 때를 정한다. 그리는 것은 compose.c가 한다.
 * 콤보의 규칙은 core/combo.h에 있고 서버의 보너스도 같은 규칙을 쓴다. 여기서는 그 위에 초파리의 득점과
 * 피버가 시작된 때만 더 적어 둔다. 설명은 ui_internal.h에 있다. */
#include "ui/ui_internal.h"
#include "core/combo.h"

#define FLY_GAP COMBO_STEP_GAP   /* 초파리 칸의 테두리는 이만큼(틱)에 한 번까지만 깜빡인다(점수가 매 틱 오르는 스테이지) */

static struct {
    combo_t c;
    int fly_have, fly_last;      /* 초파리의 지난 점수 */
    int fly_tick;                /* 초파리 칸의 테두리를 마지막으로 깜빡인 틱 */
    int fever_tick;              /* 피버가 시작된 틱 */
} J;

void juice_reset(void)
{
    combo_reset(&J.c);
    J.fly_have = 0;
    J.fly_last = 0;
    J.fly_tick = J.fever_tick = COMBO_NEVER;
}

void juice_step(int tick, int my_score, int fly_score, int state)
{
    if (!J.c.have) juice_reset();
    else if (tick < J.c.tick) juice_reset();         /* 틱이 되돌아갔다: 새 판이다 */
    else if (tick == J.c.tick) return;

    int was_fever = combo_fever(&J.c);
    combo_step(&J.c, tick, my_score, fly_score, state);
    if (!was_fever && combo_fever(&J.c)) J.fever_tick = tick;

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
    return v;
}
