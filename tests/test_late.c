/* 마지막 10초 배율과 연장전 판정(core/late.h)을 본다 */
#include "core/late.h"
#include "t.h"

#include <math.h>
#include <string.h>

static int r(float v) { return (int)lroundf(v); }      /* 스테이지 실행기가 보낼 때처럼 반올림한다(core/host_pipe.c) */

int main(void)
{
    /* 창: 그 틱을 돈 뒤 남은 틱이 LATE_TICKS(200, 10초)보다 적으면 마지막 10초다 */
    T_EQ_INT(LATE_TICKS, 200);
    T_CHECK(!late_window(199, 400));                 /* 200틱을 돌았다. 남은 것이 정확히 10초: 아직 아니다(이 틱의 점수가 기준) */
    T_CHECK(late_window(200, 400));                  /* 남은 199틱 */
    T_CHECK(late_window(399, 400));                  /* 마지막 틱 */
    T_CHECK(!late_window(0, 400));
    T_CHECK(late_window(0, 200));                    /* 10초짜리 판은 처음부터 마지막 10초다 */
    T_CHECK(late_window(0, 40));
    T_CHECK(!late_window(0, 201));

    /* 블라인드 막판: 남은 틱이 BLIND_TICKS(100, 5초)보다 적으면 가린다. 연장전 길이(OT_TICKS) 이하의 판은 가리지 않는다 */
    T_EQ_INT(BLIND_TICKS, 100);
    T_CHECK(!blind_window(100, 400));                /* 남은 것이 정확히 5초: 아직 보인다 */
    T_CHECK(blind_window(99, 400));
    T_CHECK(blind_window(0, 400));                   /* 마지막 틱(판정 앞의 멈춘 화면) */
    T_CHECK(!blind_window(-1, 400));                 /* 판이 끝난 뒤 */
    T_CHECK(!blind_window(399, 400));
    T_CHECK(!blind_window(50, OT_TICKS));            /* 연장전 */
    T_CHECK(blind_window(50, OT_TICKS + 1));
    T_CHECK(BLIND_TICKS < LATE_TICKS);               /* 마지막 10초 안의 끝 5초다 */

    /* 늘어난 만큼의 0.2배를 더한다. 반올림은 보낼 때 한다 */
    T_EQ_INT(r(late_score(60.0f, 50.0f)), 62);       /* 10 늘었다: +2 */
    T_EQ_INT(r(late_score(63.0f, 50.0f)), 66);       /* 13 늘었다: 65.6 */
    T_EQ_INT(r(late_score(52.0f, 50.0f)), 52);       /* 2 늘었다: 52.4 */
    T_EQ_INT(r(late_score(53.0f, 50.0f)), 54);       /* 3 늘었다: 53.6 */
    T_EQ_INT(r(late_score(25.0f, 0.0f)), 30);        /* 짧은 판: 처음(0점)이 기준 */
    T_EQ_INT(r(late_score(50.0f, 50.0f)), 50);       /* 그대로 */
    T_EQ_INT(r(late_score(40.0f, 50.0f)), 40);       /* 막판에 잃었다: 잃은 것을 키우지 않는다 */
    T_EQ_INT(r(late_score(0.0f, 0.0f)), 0);

    /* 점수가 1 늘면 보이는 점수도 늘 1 이상 는다. 그래서 앞뒤가 뒤집히지 않고, 같던 것은 같다(연장전이 같은 판정을 한다) */
    for (int base = 0; base <= 40; base += 20)
        for (int e = 0; e < 300; e++)
            T_CHECK(r(late_score((float)(e + 1), (float)base)) > r(late_score((float)e, (float)base)));

    /* 참가자와 초파리에 똑같이 붙는다. 기준은 마지막 10초 전의 마지막 틱의 점수다 */
    late_t l;
    late_reset(&l, 1);
    stage_result_t a, b;
    memset(&a, 0, sizeof a);
    a.score[0] = 30.0f; a.score[1] = 10.0f; a.fly_score = 35.0f;
    late_note(&l, 150, 400, &a);                     /* 아직 앞: 기준이 된다 */
    a.score[0] = 50.0f; a.score[1] = 30.0f; a.fly_score = 50.0f;
    late_note(&l, 199, 400, &a);                     /* 마지막 10초 바로 앞의 틱: 이것이 기준 */
    memset(&b, 0, sizeof b);
    b.score[0] = 99.0f; b.score[1] = 0.0f; b.fly_score = 99.0f;
    late_note(&l, 250, 400, &b);                     /* 창 안에서는 기준을 옮기지 않는다 */
    b.score[0] = 60.0f; b.score[1] = 20.0f; b.fly_score = 60.0f;
    late_apply(&l, 399, 400, &b);
    T_EQ_INT(r(b.score[0]), 62);
    T_EQ_INT(r(b.fly_score), 62);                    /* 초파리도 같은 규칙 */
    T_EQ_INT(r(b.score[1]), 20);                     /* 기준(30)보다 낮다: 그대로 */
    b.score[0] = 60.0f;
    late_apply(&l, 150, 400, &b);                    /* 창 밖의 틱에는 붙이지 않는다 */
    T_EQ_INT(r(b.score[0]), 60);

    /* 점수가 판 끝에만 정해지는 스테이지(score_at_end)에는 붙이지 않는다 */
    late_t off;
    late_reset(&off, 0);
    late_note(&off, 0, 400, &a);
    b.score[0] = 90.0f; b.fly_score = 70.0f;
    late_apply(&off, 399, 400, &b);
    T_EQ_INT(r(b.score[0]), 90);
    T_EQ_INT(r(b.fly_score), 70);

    /* 기준을 적지 않은 판(10초 이하)은 0점이 기준이다 */
    late_t s;
    late_reset(&s, 1);
    memset(&b, 0, sizeof b);
    b.score[0] = 10.0f; b.fly_score = 5.0f;
    late_apply(&s, 39, 40, &b);
    T_EQ_INT(r(b.score[0]), 12);
    T_EQ_INT(r(b.fly_score), 6);

    /* 참가자가 모두 뛰지 않게 되어 남은 시간을 빨리 감기 시작한 틱(late_watch) 뒤로 초파리가 얻은 점수에는 붙이지 않는다.
     * 파리채 피하기에서 190틱에 74점으로 탈락하고 바로 넘겼다: 초파리는 10초 전 33점, 끝 71점. 배율이 붙으면 79점으로 사람이 졌다 */
    late_t k;
    late_reset(&k, 1);
    memset(&a, 0, sizeof a);
    a.score[0] = 74.0f; a.fly_score = 30.0f;
    late_watch(&k, 190, 0, 0, a.fly_score);          /* 뛰는 사람 0, 넘길지 고르는 사람 0: 바로 빨리 감는다 */
    a.fly_score = 33.0f;
    late_note(&k, 199, 400, &a);
    memset(&b, 0, sizeof b);
    b.score[0] = 74.0f; b.fly_score = 71.0f;
    late_apply(&k, 399, 400, &b);
    T_EQ_INT(r(b.fly_score), 71);                    /* 74 대 71: 사람이 이긴다 */
    T_EQ_INT(r(b.score[0]), 74);

    /* 마지막 10초 안에서 빨리 감기 시작: 그 틱까지 는 몫(50 -> 60)에만 붙는다. 60 + 2 + 10 = 72 */
    late_reset(&k, 1);
    a.fly_score = 50.0f;
    late_note(&k, 199, 400, &a);
    late_watch(&k, 300, 0, 0, 60.0f);
    b.fly_score = 60.0f;
    late_apply(&k, 300, 400, &b);                    /* 빨리 감기를 정한 틱 자체는 아직 평소대로다 */
    T_EQ_INT(r(b.fly_score), 62);
    b.fly_score = 70.0f;
    late_apply(&k, 399, 400, &b);
    T_EQ_INT(r(b.fly_score), 72);
    b.fly_score = 55.0f;                             /* 그 뒤로 잃었다: 잃은 것을 키우지 않는 규칙 그대로 */
    late_apply(&k, 399, 400, &b);
    T_EQ_INT(r(b.fly_score), 56);

    /* 한 사람이라도 뛰고 있으면 지금 규칙 그대로다 */
    late_reset(&k, 1);
    late_note(&k, 199, 400, &a);
    late_watch(&k, 300, 1, 0, 60.0f);
    b.fly_score = 70.0f;
    late_apply(&k, 399, 400, &b);
    T_EQ_INT(r(b.fly_score), 74);

    /* 탈락한 채 넘길지 고르는 사람이 있으면 서버처럼 AUTO_SKIP_TICKS(3초)를 기다린다. 그 안에 되살아나면 처음부터 센다 */
    T_EQ_INT(AUTO_SKIP_TICKS, 60);
    late_reset(&k, 1);
    late_note(&k, 199, 400, &a);
    late_watch(&k, 210, 0, 1, 52.0f);
    late_watch(&k, 260, 1, 0, 55.0f);                /* 되살아났다 */
    late_watch(&k, 270, 0, 1, 56.0f);
    late_watch(&k, 329, 0, 1, 59.0f);                /* 아직 59틱 */
    b.fly_score = 70.0f;
    late_apply(&k, 399, 400, &b);
    T_EQ_INT(r(b.fly_score), 74);                    /* 아직 빨리 감지 않았다 */
    late_watch(&k, 330, 0, 1, 60.0f);                /* 60틱: 서버가 저절로 빨리 감는다 */
    b.fly_score = 70.0f;
    late_apply(&k, 399, 400, &b);
    T_EQ_INT(r(b.fly_score), 72);
    late_watch(&k, 340, 1, 0, 65.0f);                /* 빨리 감기는 되돌아가지 않는다 */
    b.fly_score = 70.0f;
    late_apply(&k, 399, 400, &b);
    T_EQ_INT(r(b.fly_score), 72);

    /* score_at_end인 스테이지(거미줄 탈출 등)는 빨리 감아도 그대로 붙이지 않는다 */
    late_reset(&off, 0);
    late_watch(&off, 300, 0, 0, 60.0f);
    b.fly_score = 70.0f;
    late_apply(&off, 399, 400, &b);
    T_EQ_INT(r(b.fly_score), 70);

    /* 연장전: 연장전에서 얻은 점수가 1점이라도 앞서는 순간 정해진다. 같은 틱에 같이 얻으면 계속한다 */
    T_EQ_INT(OT_TICKS, 200);
    T_EQ_INT(ot_decide(0, 0), OT_WAIT);
    T_EQ_INT(ot_decide(2, 2), OT_WAIT);
    T_EQ_INT(ot_decide(3, 2), OT_WON);
    T_EQ_INT(ot_decide(1, 0), OT_WON);
    T_EQ_INT(ot_decide(2, 3), OT_LOST);
    /* 시간이 다 되면 끝 점수로 정하고, 그래도 같으면 사람이 이긴다(본 판정의 규칙과 같다) */
    T_EQ_INT(ot_final(5, 5), OT_WON);
    T_EQ_INT(ot_final(0, 0), OT_WON);
    T_EQ_INT(ot_final(4, 5), OT_LOST);
    T_EQ_INT(ot_final(6, 5), OT_WON);
    T_DONE();
}
