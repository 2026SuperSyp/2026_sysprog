/* 콤보와 보너스의 규칙(core/combo.h): 끊기는 시간, 숫자가 오르는 간격, 실점, 뛰는 중이 아닐 때, 탈락,
 * 뒤처졌었는지, 틱이 되돌아갈 때, 보너스 한 가지씩과 한도, 프레임을 못 봤을 때. 화면 쪽(ui/juice.c)도 조금 */
#include "core/combo.h"
#include "ui/ui_internal.h"
#include "t.h"

#define P STAGE_PLAYING

/* 틱 t에 점수 s(초파리 0)로 뛰는 중인 한 걸음 */
static int go(combo_t *c, int t, int s) { return combo_step(c, t, s, 0, P); }

static void test_basic(void)
{
    combo_t c;
    combo_reset(&c);
    T_EQ_INT(go(&c, 0, 0), 0);                       /* 처음 본 프레임은 기준만 잡는다 */
    T_EQ_INT(c.have, 1);
    T_EQ_INT(c.combo, 0);
    int ev = go(&c, 1, 3);
    T_CHECK(ev & COMBO_EV_GAIN);
    T_CHECK(ev & COMBO_EV_STEP);
    T_EQ_INT(c.combo, 1);
    T_EQ_INT(c.step_gain, 3);
    T_EQ_INT(go(&c, 1, 9), 0);                       /* 같은 틱은 다시 세지 않는다 */
    T_EQ_INT(c.last_score, 3);
    go(&c, 11, 4);
    T_EQ_INT(c.combo, 2);
    go(&c, 21, 5);
    T_EQ_INT(c.combo, 3);
    T_EQ_INT(c.max_combo, 3);
    T_EQ_INT(c.dropped, 0);

    /* 첫 프레임의 점수가 0이 아니어도 득점이 아니다 */
    combo_reset(&c);
    T_EQ_INT(go(&c, 7, 12), 0);
    T_EQ_INT(c.combo, 0);
    T_EQ_INT(c.last_score, 12);
}

static void test_window(void)
{
    combo_t c;
    combo_reset(&c);
    go(&c, 0, 0);
    go(&c, 10, 1);
    go(&c, 60, 2);                                   /* 앞의 득점에서 꼭 COMBO_WINDOW틱 뒤: 이어진다 */
    T_EQ_INT(c.combo, 2);
    T_EQ_INT(combo_window_left(&c), COMBO_WINDOW);
    go(&c, 80, 2);
    T_EQ_INT(combo_window_left(&c), COMBO_WINDOW - 20);
    T_CHECK(go(&c, 111, 2) & COMBO_EV_END);         /* 앞의 득점에서 51틱: 조용히 끝난다 */
    T_EQ_INT(c.combo, 0);
    T_EQ_INT(c.dropped, 0);
    T_EQ_INT(c.broken, 0);                           /* 시간이 다 된 것은 "끊김"이 아니다 */
    T_EQ_INT(combo_window_left(&c), 0);
    go(&c, 112, 3);                                  /* 다음 득점은 1부터 */
    T_EQ_INT(c.combo, 1);
    T_EQ_INT(c.max_combo, 2);

    /* 틱을 건너뛰어 받아도(화면 쪽은 프레임을 놓칠 수 있다) 틱 번호로 잰다 */
    combo_reset(&c);
    go(&c, 0, 0);
    go(&c, 5, 1);
    go(&c, 56, 2);
    T_EQ_INT(c.combo, 1);
}

static void test_step_gap(void)
{
    combo_t c;
    combo_reset(&c);
    go(&c, 0, 0);
    /* 매 틱 1점씩 400틱: 숫자는 COMBO_STEP_GAP틱에 한 번만 오른다 */
    for (int t = 1; t <= 400; t++) go(&c, t, t);
    T_EQ_INT(c.combo, 40);
    T_EQ_INT(c.max_combo, 40);

    /* 간격 안의 득점은 숫자를 올리지 않지만 끊기기까지의 시간은 새로 센다 */
    combo_reset(&c);
    go(&c, 0, 0);
    go(&c, 1, 1);
    int ev = go(&c, 5, 2);
    T_CHECK(ev & COMBO_EV_GAIN);
    T_CHECK(!(ev & COMBO_EV_STEP));
    T_EQ_INT(c.combo, 1);
    T_EQ_INT(c.last_gain_tick, 5);
    go(&c, 55, 3);                                   /* 1틱의 득점에서는 54틱이지만 5틱의 득점에서는 50틱 */
    T_EQ_INT(c.combo, 2);
    go(&c, 60, 4);                                   /* 숫자가 오른 지 5틱: 그대로 */
    T_EQ_INT(c.combo, 2);
    go(&c, 65, 5);
    T_EQ_INT(c.combo, 3);
}

static void test_loss(void)
{
    combo_t c;
    combo_reset(&c);
    go(&c, 0, 0);
    go(&c, 1, 5);
    go(&c, 11, 6);
    go(&c, 21, 7);
    T_EQ_INT(c.combo, 3);
    int ev = go(&c, 25, 4);
    T_CHECK(ev & COMBO_EV_LOSS);
    T_CHECK(ev & COMBO_EV_BREAK);
    T_EQ_INT(c.combo, 0);
    T_EQ_INT(c.broken, 3);
    T_EQ_INT(c.break_tick, 25);
    T_EQ_INT(c.loss_tick, 25);
    T_EQ_INT(c.dropped, 1);
    T_EQ_INT(c.max_combo, 3);
    ev = go(&c, 26, 3);                              /* 콤보가 없을 때의 실점은 끊김이 아니다 */
    T_CHECK(ev & COMBO_EV_LOSS);
    T_CHECK(!(ev & COMBO_EV_BREAK));
    T_EQ_INT(c.broken, 3);
    go(&c, 27, 4);                                   /* 끊긴 바로 뒤의 득점은 새 콤보 1 */
    T_EQ_INT(c.combo, 1);
}

static void test_not_playing(void)
{
    combo_t c;
    combo_reset(&c);
    go(&c, 0, 0);
    go(&c, 1, 1);
    go(&c, 11, 2);
    T_EQ_INT(c.combo, 2);
    T_CHECK(combo_step(&c, 12, 2, 0, STAGE_DONE) & COMBO_EV_END);
    T_EQ_INT(c.combo, 0);
    T_EQ_INT(c.down_seen, 0);
    T_EQ_INT(combo_step(&c, 13, 5, 0, STAGE_DONE), 0);    /* 뛰는 중이 아닐 때의 득점은 세지 않는다 */
    T_EQ_INT(c.combo, 0);
    T_EQ_INT(c.last_score, 5);                       /* 다만 기준은 옮긴다 */
    go(&c, 14, 5);
    T_EQ_INT(c.combo, 0);
    go(&c, 15, 6);
    T_EQ_INT(c.combo, 1);
    T_EQ_INT(c.max_combo, 2);
    T_EQ_INT(c.dropped, 0);
    /* 뛰는 중이 아닐 때의 실점도 실점이다 */
    T_CHECK(combo_step(&c, 16, 4, 0, STAGE_DONE) & COMBO_EV_LOSS);
    T_EQ_INT(c.dropped, 1);
}

static void test_down(void)
{
    combo_t c;
    combo_reset(&c);
    go(&c, 0, 0);
    go(&c, 1, 1);
    go(&c, 11, 2);
    T_EQ_INT(c.down_seen, 0);
    combo_step(&c, 12, 2, 0, STAGE_DOWN);
    T_EQ_INT(c.down_seen, 1);
    T_EQ_INT(c.combo, 0);
    combo_step(&c, 13, 3, 0, STAGE_DOWN);
    T_EQ_INT(c.combo, 0);
    go(&c, 14, 4);                                   /* 되살아나서 득점 */
    T_EQ_INT(c.combo, 1);
    T_EQ_INT(c.down_seen, 1);                        /* 되살아나도 남는다 */
    combo_t first;                                   /* 첫 프레임부터 탈락이어도 적는다 */
    combo_reset(&first);
    combo_step(&first, 0, 0, 0, STAGE_DOWN);
    T_EQ_INT(first.down_seen, 1);

    /* 점수를 잃은 바로 그 틱에 탈락해도(마지막 생명을 잃는 실점) 이어지던 콤보는 "끊김"이다 */
    combo_reset(&c);
    go(&c, 0, 0);
    for (int t = 1; t <= 41; t += 10) go(&c, t, t);
    T_EQ_INT(c.combo, 5);
    int ev = combo_step(&c, 45, 30, 0, STAGE_DOWN);
    T_CHECK(ev & COMBO_EV_LOSS);
    T_CHECK(ev & COMBO_EV_BREAK);
    T_EQ_INT(c.broken, 5);
    T_EQ_INT(c.break_tick, 45);
    T_EQ_INT(c.combo, 0);
    T_EQ_INT(c.dropped, 1);
    T_EQ_INT(c.down_seen, 1);
    /* 시간이 다 된 콤보는 그 뒤의 실점으로 끊기지 않는다(조용히 끝난 것이다) */
    combo_reset(&c);
    go(&c, 0, 0);
    go(&c, 1, 1);
    go(&c, 11, 2);
    ev = go(&c, 70, 1);
    T_CHECK(ev & COMBO_EV_END);
    T_CHECK(!(ev & COMBO_EV_BREAK));
    T_EQ_INT(c.broken, 0);
}

/* 스테이지가 터무니없는 점수를 보내도 넘치지 않는다(UBSan이 잡는다). 서버와 같은 한도로 자른다 */
static void test_clamp(void)
{
    combo_t c;
    combo_reset(&c);
    combo_step(&c, 0, INT32_MAX, INT32_MIN, P);
    T_EQ_INT(c.last_score, COMBO_SCORE_CAP);
    T_EQ_INT(c.was_behind, 0);
    T_CHECK(combo_step(&c, 1, INT32_MIN, INT32_MAX, P) & COMBO_EV_LOSS);
    T_EQ_INT(c.last_score, -COMBO_SCORE_CAP);
    T_EQ_INT(c.was_behind, 1);
    T_CHECK(combo_step(&c, 2, INT32_MAX, 0, P) & COMBO_EV_GAIN);
    juice_reset();
    juice_step(1, INT32_MAX, INT32_MIN, P);
    juice_step(2, INT32_MIN, INT32_MAX, P);
    T_EQ_INT(juice_view().loss_age, 0);
}

static void test_behind(void)
{
    combo_t c;
    combo_reset(&c);
    combo_step(&c, 0, 0, 0, P);
    combo_step(&c, 1, 10, 14, P);                    /* 4점 뒤: 아직 아니다 */
    T_EQ_INT(c.was_behind, 0);
    combo_step(&c, 2, 10, 15, P);                    /* 5점 뒤 */
    T_EQ_INT(c.was_behind, 1);
    combo_step(&c, 3, 40, 15, P);                    /* 앞서도 남는다 */
    T_EQ_INT(c.was_behind, 1);
    combo_reset(&c);
    combo_step(&c, 0, 0, 9, STAGE_DONE);             /* 뛰는 중이 아니어도, 첫 프레임이어도 적는다 */
    T_EQ_INT(c.was_behind, 1);
}

static void test_backwards(void)
{
    combo_t c;
    combo_reset(&c);
    go(&c, 0, 0);
    go(&c, 100, 3);
    go(&c, 110, 1);
    combo_step(&c, 120, 1, 50, STAGE_DOWN);
    T_EQ_INT(c.dropped, 1);
    T_EQ_INT(c.was_behind, 1);
    T_EQ_INT(c.down_seen, 1);
    T_EQ_INT(c.max_combo, 1);
    T_EQ_INT(go(&c, 0, 0), 0);                       /* 틱이 되돌아갔다: 새 판. 이 프레임이 기준이다 */
    T_EQ_INT(c.dropped, 0);
    T_EQ_INT(c.was_behind, 0);
    T_EQ_INT(c.down_seen, 0);
    T_EQ_INT(c.max_combo, 0);
    T_EQ_INT(c.combo, 0);
    T_EQ_INT(c.last_score, 0);
    T_EQ_INT(c.broken, 0);
    go(&c, 1, 2);
    T_EQ_INT(c.combo, 1);
}

/* 판 하나를 꾸민다 */
static combo_t round_of(int max_combo, int dropped, int down, int behind)
{
    combo_t c;
    combo_reset(&c);
    combo_step(&c, 0, 0, 0, P);
    c.max_combo = max_combo;
    c.dropped = dropped;
    c.down_seen = down;
    c.was_behind = behind;
    return c;
}

static void test_bonus(void)
{
    combo_bonus_t b;
    combo_t c;

    /* 아무것도 없는 승리: 점수가 안 내려갔으니 퍼펙트만 */
    c = round_of(2, 0, 0, 0);
    b = combo_bonus(&c, 1, 1);
    T_EQ_INT(b.flags, BONUS_F_PERFECT);
    T_EQ_INT(b.amount, BONUS_PERFECT);
    T_EQ_INT(b.amount, 10);

    /* 지면 역전승, 퍼펙트, 연승은 없다 */
    c = round_of(2, 0, 0, 1);
    b = combo_bonus(&c, 0, 0);
    T_EQ_INT(b.flags, 0);
    T_EQ_INT(b.amount, 0);

    /* 역전승: 이겼고 뒤처졌었다. 실점이 있으면 퍼펙트는 없다 */
    c = round_of(0, 1, 0, 1);
    b = combo_bonus(&c, 1, 1);
    T_EQ_INT(b.flags, BONUS_F_COMEBACK);
    T_EQ_INT(b.comeback, 10);
    T_EQ_INT(b.amount, 10);

    /* 탈락한 적이 있으면 퍼펙트가 아니다 */
    c = round_of(0, 0, 1, 0);
    b = combo_bonus(&c, 1, 1);
    T_EQ_INT(b.flags, 0);
    T_EQ_INT(b.amount, 0);

    /* 피버: 최고 콤보가 FEVER_AT에 닿아야, 이기든 지든, 15까지 */
    c = round_of(FEVER_AT - 1, 1, 0, 0);
    T_EQ_INT(combo_bonus(&c, 0, 0).amount, 0);
    c = round_of(FEVER_AT, 1, 0, 0);
    b = combo_bonus(&c, 0, 0);
    T_EQ_INT(b.flags, BONUS_F_FEVER);
    T_EQ_INT(b.fever, 5);
    T_EQ_INT(b.amount, 5);
    c = round_of(7, 1, 0, 0);
    T_EQ_INT(combo_bonus(&c, 1, 1).amount, 7);
    c = round_of(15, 1, 0, 0);
    T_EQ_INT(combo_bonus(&c, 1, 1).amount, 15);
    c = round_of(40, 1, 0, 0);
    T_EQ_INT(combo_bonus(&c, 0, 0).fever, BONUS_FEVER_CAP);
    T_EQ_INT(combo_fever_bonus(4), 0);
    T_EQ_INT(combo_fever_bonus(5), 5);
    T_EQ_INT(combo_fever_bonus(16), 15);

    /* 연승: 2연승 +5, 3연승 +10, 4연승부터 +15 */
    c = round_of(0, 1, 0, 0);
    T_EQ_INT(combo_bonus(&c, 1, 1).amount, 0);
    b = combo_bonus(&c, 1, 2);
    T_EQ_INT(b.flags, BONUS_F_STREAK);
    T_EQ_INT(b.streak, 5);
    T_EQ_INT(combo_bonus(&c, 1, 3).amount, 10);
    T_EQ_INT(combo_bonus(&c, 1, 4).amount, 15);
    T_EQ_INT(combo_bonus(&c, 1, 9).amount, 15);
    T_EQ_INT(combo_bonus(&c, 0, 3).amount, 0);      /* 진 판에는 없다 */
    T_EQ_INT(combo_streak_bonus(0), 0);
    T_EQ_INT(combo_streak_bonus(1), 0);
    T_EQ_INT(combo_streak_bonus(2), 5);
    T_EQ_INT(combo_streak_bonus(5), 15);

    /* 전부: 역전승 10 + 퍼펙트 10 + 피버 7 + 3연승 10 */
    c = round_of(7, 0, 0, 1);
    b = combo_bonus(&c, 1, 3);
    T_EQ_INT(b.flags, BONUS_F_COMEBACK | BONUS_F_PERFECT | BONUS_F_FEVER | BONUS_F_STREAK);
    T_EQ_INT(b.amount, 37);
    T_EQ_INT(b.comeback + b.perfect + b.fever + b.streak, b.amount);
    /* 한도까지: 10 + 10 + 15 + 15 */
    c = round_of(99, 0, 0, 1);
    T_EQ_INT(combo_bonus(&c, 1, 99).amount, 50);

    /* 프레임을 하나도 못 봤으면 아무것도 없다(이겼고 연승 중이어도) */
    combo_reset(&c);
    b = combo_bonus(&c, 1, 5);
    T_EQ_INT(b.amount, 0);
    T_EQ_INT(b.flags, 0);
    combo_t zero = { 0 };
    T_EQ_INT(combo_bonus(&zero, 1, 3).amount, 0);

    /* 실제로 센 판: 첫 프레임부터 이긴 판은 퍼펙트 */
    combo_reset(&c);
    for (int t = 0; t <= 60; t++) combo_step(&c, t, t / 10, 0, P);
    b = combo_bonus(&c, 1, 1);
    T_EQ_INT(c.max_combo, 6);
    T_EQ_INT(b.flags, BONUS_F_PERFECT | BONUS_F_FEVER);
    T_EQ_INT(b.amount, 16);
}

/* 화면 쪽: 같은 틱은 한 번만, 피버가 시작된 때, 초파리의 득점, 틱이 되돌아가면 처음부터 */
static void test_juice(void)
{
    juice_reset();
    juice_view_t v = juice_view();
    T_EQ_INT(v.on, 0);
    juice_step(0, 0, 0, P);
    v = juice_view();
    T_EQ_INT(v.on, 1);
    T_EQ_INT(v.gain_age, JUICE_NEVER);
    T_EQ_INT(v.fly_age, JUICE_NEVER);
    for (int t = 1; t <= 50; t++) juice_step(t, t / 10, 0, P);
    v = juice_view();
    T_EQ_INT(v.combo, 5);
    T_EQ_INT(v.fever, 1);
    T_EQ_INT(v.fever_age, 0);
    T_EQ_INT(v.gain_age, 0);
    T_EQ_INT(v.gain, 1);
    T_EQ_INT(v.window, COMBO_WINDOW);
    juice_step(53, 5, 2, P);                         /* 초파리가 득점 */
    juice_step(53, 9, 9, P);                         /* 같은 틱: 무시 */
    v = juice_view();
    T_EQ_INT(v.fever_age, 3);
    T_EQ_INT(v.gain_age, 3);
    T_EQ_INT(v.fly_age, 0);
    T_EQ_INT(v.window, COMBO_WINDOW - 3);
    juice_step(55, 5, 3, P);                         /* 초파리의 득점이 잦아도 FLY_GAP에 한 번만 깜빡인다 */
    v = juice_view();
    T_EQ_INT(v.fly_age, 2);
    juice_step(56, 2, 3, P);                         /* 실점: 피버가 끊긴다 */
    v = juice_view();
    T_EQ_INT(v.combo, 0);
    T_EQ_INT(v.fever, 0);
    T_EQ_INT(v.loss_age, 0);
    T_EQ_INT(v.break_age, 0);
    T_EQ_INT(v.broken, 5);
    juice_step(3, 0, 0, P);                          /* 새 판 */
    v = juice_view();
    T_EQ_INT(v.on, 1);
    T_EQ_INT(v.combo, 0);
    T_EQ_INT(v.broken, 0);
    T_EQ_INT(v.loss_age, JUICE_NEVER);
    T_EQ_INT(v.fly_age, JUICE_NEVER);
}

/* 판정 한 마디(ui/juice.c): 처음 득점은 좋아, 1.2초 안의 다음 득점은 새로 고르지 않음, 초파리와 붙어 있으면 아슬,
 * 평균보다 훨씬 크면 PERFECT, 피버 중이면 PERFECT */
static void test_judge(void)
{
    juice_reset();
    juice_step(0, 0, 0, P);
    T_EQ_INT(juice_view().judge, JUDGE_NONE);
    juice_step(1, 1, 10, P);                          /* 첫 득점, 초파리와 9점 차 */
    juice_view_t v = juice_view();
    T_EQ_INT(v.judge, JUDGE_GOOD);
    T_EQ_INT(v.judge_age, 0);
    juice_step(11, 2, 10, P);                         /* 콤보 숫자는 오르지만 판정은 쉬는 중 */
    v = juice_view();
    T_EQ_INT(v.judge, JUDGE_GOOD);
    T_EQ_INT(v.judge_age, 10);
    juice_step(35, 3, 3, P);                          /* 초파리와 같은 점수 */
    T_EQ_INT(juice_view().judge, JUDGE_CLOSE);
    juice_step(60, 13, 0, P);                         /* 평균 1점일 때 10점 */
    T_EQ_INT(juice_view().judge, JUDGE_PERFECT);
    juice_step(85, 14, 0, P);                         /* 작은 득점이라도 콤보 5(피버)면 PERFECT */
    v = juice_view();
    T_EQ_INT(v.combo, 5);
    T_EQ_INT(v.judge, JUDGE_PERFECT);
    T_EQ_INT(v.judge_age, 0);
    juice_step(90, 10, 0, P);                         /* 실점은 판정하지 않는다 */
    T_EQ_INT(juice_view().judge_age, 5);
}

int main(void)
{
    test_basic();
    test_window();
    test_step_gap();
    test_loss();
    test_not_playing();
    test_down();
    test_clamp();
    test_behind();
    test_backwards();
    test_bonus();
    test_juice();
    test_judge();
    T_DONE();
}
