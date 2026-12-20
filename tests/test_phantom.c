/* 헛것 다가옴(stages/phantom.h)의 때 정하기와 움찔을 본다.
 *   - 기본(0)은 꺼짐: 언제나 0
 *   - 같은 씨앗이면 같은 때, 다른 씨앗이면 다른 때
 *   - 진짜 자극이 있는 틱에는 시작하지 않고, 하던 것도 멈춘다
 *   - 켜면 정한 빈도쯤으로 일어나고, 지속 동안 세기가 오르며 쪽은 왼쪽과 오른쪽이 다 나온다
 *   - 움찔의 그림 몫: 몇 칸 밀렸다가 PHANTOM_FLINCH_TICKS틱 안에 돌아오고, 거두면 바로 0
 *   - 파리채 피하기 한 판(가짜 뇌): 움찔은 자리와 쿨다운을 바꾸지 않고, 진짜로 뛰면 움찔을 거두며, 움찔이 걸려 있어도
 *     진짜 파리채를 피하는 일은 움찔이 없을 때와 한 틱도 다르지 않다. 꺼 두면(0) 움찔도 헛것도 없다 */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"     /* 스테이지 약속의 함수는 쓰지 않는 인자를 받는다 */
#include "stages/swat/swat.c"
#pragma GCC diagnostic pop
#include "core/cfg.h"
#include "brain/brain_host.h"
#include "t.h"

#include <stdio.h>
#include <string.h>

/* 파리채 피하기 한 판(참가자 1명은 가만히 있다). rate: phantom_rate(초당 번 수). inject: 0이 아니면 이 간격(틱)마다 움찔을
 * 억지로 걸어 둔다(헛것과 상관없이). 초파리의 자리, 쿨다운, 하트, 점수를 틱마다 trace에 적는다 */
typedef struct { int flinch, bad, hop, hop_kept, starts; float fly; } swat_run_t;
#define ROUND 400
static float tr_x[ROUND];
static int tr_move[ROUND], tr_lives[ROUND];

static swat_run_t swat_round(uint32_t seed, float rate, int inject)
{
    swat_run_t r = { 0 };
    cfg_load("stages/swat/config.ini");
    brain_host_reset(seed, BRAIN_FAKE_FAST);
    stage_ctx_t ctx = { .n_players = 1, .seed = seed, .duration = 20.0f, .speed = 1.0f, .n_ticks = ROUND };
    stage_start(&ctx);
    phantom.p_tick = rate > 0.0f ? rate * 0.05f : 0.0f;
    for (int t = 0; t < ROUND; t++) {
        if (inject && t % inject == 0) phantom_flinch(&phantom, tick_no + 1, t % 2 ? 1 : -1);
        float x0 = fly.x;
        int lm0 = fly.last_move, fa0 = phantom.flinch_at;
        brain_host_begin_tick();
        stage_tick(STAGE_TICK_DT);
        brain_host_end_tick();
        if (phantom.age == 0) r.starts++;
        if (phantom.flinch_at != fa0 && phantom.flinch_at != PHANTOM_NEVER) {
            r.flinch++;
            if (fly.x != x0 || fly.last_move != lm0) r.bad++;          /* 움찔한 틱에 자리나 쿨다운이 바뀌었다 */
        }
        if (fly.last_move != lm0) {
            r.hop++;
            if (phantom.flinch_at != PHANTOM_NEVER) r.hop_kept++;      /* 진짜로 뛰었는데 움찔이 남았다 */
        }
        tr_x[t] = fly.x;
        tr_move[t] = fly.last_move;
        tr_lives[t] = fly.lives;
    }
    stage_result_t res;
    memset(&res, 0, sizeof res);
    stage_result(&res);
    r.fly = res.fly_score;
    return r;
}

static void flinch_look(void)
{
    phantom_t ph;
    phantom_init(&ph, 2.0f, 0.6f, 8, 1);
    int dy = 9;
    T_EQ_INT(phantom_flinch_off(&ph, 0, &dy), 0);                     /* 걸지 않았으면 없다 */
    T_EQ_INT(dy, 0);
    phantom_flinch(&ph, 10, -1);
    T_EQ_INT(phantom_flinch_off(&ph, 9, &dy), 0);                     /* 그려지기 전 */
    int moved = 0, max_dx = 0;
    for (int t = 10; t < 10 + PHANTOM_FLINCH_TICKS; t++) {
        int dx = phantom_flinch_off(&ph, t, &dy);
        T_CHECK(dx <= 0);                                             /* 고른 쪽(왼쪽)으로만 */
        T_CHECK(dy >= 0 && dy <= 2);
        moved += dx != 0;
        if (-dx > max_dx) max_dx = -dx;
    }
    T_CHECK(moved >= 4 && max_dx >= 3 && max_dx <= 4);                /* 몇 칸 밀렸다가 */
    T_EQ_INT(phantom_flinch_off(&ph, 10 + PHANTOM_FLINCH_TICKS - 1, &dy), 0);   /* 끝 틱에는 제자리 */
    T_EQ_INT(phantom_flinch_off(&ph, 10 + PHANTOM_FLINCH_TICKS, &dy), 0);
    phantom_flinch(&ph, 20, 1);
    T_CHECK(phantom_flinch_off(&ph, 21, &dy) > 0);
    phantom_flinch_stop(&ph);                                         /* 진짜 반응이 오면 바로 거둔다 */
    T_EQ_INT(phantom_flinch_off(&ph, 21, &dy), 0);
    T_EQ_INT(dy, 0);
}

static void swat_flinch(void)
{
    static float base_x[ROUND];
    static int base_move[ROUND], base_lives[ROUND];
    int flinches = 0, starts = 0;
    for (uint32_t seed = 3; seed <= 12; seed++) {
        /* 꺼 두면 헛것도 움찔도 없다 */
        swat_run_t off = swat_round(seed, 0.0f, 0);
        T_EQ_INT(off.flinch, 0);
        T_EQ_INT(off.starts, 0);
        memcpy(base_x, tr_x, sizeof base_x);
        memcpy(base_move, tr_move, sizeof base_move);
        memcpy(base_lives, tr_lives, sizeof base_lives);
        /* 움찔을 3틱마다 억지로 걸어 둬도(헛것은 꺼 둔 채) 초파리가 뛰고 맞고 피하는 일은 한 틱도 다르지 않다 */
        swat_run_t inj = swat_round(seed, 0.0f, 3);
        T_CHECK(memcmp(base_x, tr_x, sizeof base_x) == 0);
        T_CHECK(memcmp(base_move, tr_move, sizeof base_move) == 0);
        T_CHECK(memcmp(base_lives, tr_lives, sizeof base_lives) == 0);
        T_CHECK(inj.fly == off.fly);
        T_EQ_INT(inj.hop_kept, 0);                                    /* 진짜로 뛴 틱에는 움찔이 거둬져 있다 */
        /* 켜면: 움찔한 틱에 자리와 쿨다운이 바뀌지 않는다 */
        swat_run_t on = swat_round(seed, 2.0f, 0);
        T_EQ_INT(on.bad, 0);
        T_EQ_INT(on.hop_kept, 0);
        T_CHECK(on.flinch <= on.starts);                              /* 헛것 하나에 움찔은 한 번까지 */
        flinches += on.flinch;
        starts += on.starts;
    }
    printf("  파리채 피하기 10판(가짜 뇌, 초당 2번): 헛것 %d번(20초에 %.1f번), 움찔 %d번\n", starts, starts / 10.0, flinches);
    T_CHECK(flinches > 0);                                            /* 뇌가 헛것에 반응해 움찔한 적이 있다 */
}

#include <string.h>

#define N 4000                    /* 200초 */

static int run(phantom_t *ph, float *lv, int *sd, const int *real)
{
    int starts = 0, prev = 0;
    for (int t = 0; t < N; t++) {
        int s = 0;
        lv[t] = phantom_step(ph, real ? real[t] : 0, &s);
        sd[t] = lv[t] > 0.0f ? s : 0;
        if (lv[t] > 0.0f && !prev) starts++;
        prev = lv[t] > 0.0f;
    }
    return starts;
}

int main(void)
{
    static float a[N], b[N];
    static int sa[N], sb[N], real[N];
    phantom_t ph;

    phantom_init(&ph, 0.0f, 0.0f, 8, 1);
    T_EQ_INT(run(&ph, a, sa, NULL), 0);
    phantom_init(&ph, 0.5f, 0.0f, 8, 1);
    T_EQ_INT(run(&ph, a, sa, NULL), 0);

    phantom_init(&ph, 0.4f, 0.6f, 8, 7);
    int n1 = run(&ph, a, sa, NULL);
    phantom_init(&ph, 0.4f, 0.6f, 8, 7);
    run(&ph, b, sb, NULL);
    T_CHECK(memcmp(a, b, sizeof a) == 0 && memcmp(sa, sb, sizeof sa) == 0);
    phantom_init(&ph, 0.4f, 0.6f, 8, 8);
    run(&ph, b, sb, NULL);
    T_CHECK(memcmp(a, b, sizeof a) != 0);
    /* 200초에 초당 0.4번이면 80번쯤(지속 8틱 동안은 새로 시작하지 않으므로 조금 적다) */
    T_CHECK(n1 > 45 && n1 < 90);
    int left = 0, right = 0, rising = 1;
    for (int t = 0; t < N; t++) {
        left += sa[t] < 0; right += sa[t] > 0;
        if (t > 0 && a[t] > 0.0f && a[t - 1] > 0.0f && a[t] < a[t - 1] && a[t] > 0.6f * 0.4f + 1e-4f) rising = 0;   /* 새로 시작한 틱만 낮아진다 */
        T_CHECK(a[t] <= 0.6f + 1e-6f);
    }
    T_CHECK(left > 0 && right > 0 && rising);

    /* 진짜 자극이 있는 틱: 시작하지 않고 하던 것도 멈춘다 */
    for (int t = 0; t < N; t++) real[t] = (t / 20) % 2;            /* 1초씩 번갈아 */
    phantom_init(&ph, 0.4f, 0.6f, 8, 7);
    run(&ph, a, sa, real);
    int during = 0;
    for (int t = 0; t < N; t++) during += real[t] && a[t] > 0.0f;
    T_EQ_INT(during, 0);

    flinch_look();
    swat_flinch();
    T_DONE();
}
