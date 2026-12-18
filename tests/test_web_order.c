/* 거미줄 탈출(stages/web)에서 도착 순서가 초파리와의 승부를 정하는지 본다.
 *   - 초파리보다 먼저 도착한 사람은 그 틱부터 판이 끝날 때까지 점수가 초파리보다 높다(거미줄 감점이 있어도)
 *   - 초파리보다 늦게 도착했거나 도착하지 못한 사람은 초파리가 도착한 틱부터 점수가 초파리보다 낮다
 *   - 진행 화면이 받는 틱마다의 점수와 판정이 받는 끝 점수를 둘 다 본다. 스테이지 실행기(core/stage_host.c)를 그대로
 *     돌려서 마지막 10초 배율까지 거친 값이다. 점수는 보낼 때처럼 반올림해 견준다
 *   - 사람의 움직임은 지어 둔 각본이다: 정한 틱에 결승선 바로 아래로 옮기고 위로 한 번 누르게 하며, 그때 잃은
 *     생명과 부활 횟수를 적어 감점을 만든다. 초파리는 가짜 뇌로 스스로 오른다(씨앗 1에서 253틱에 도착)
 *   - 사람이 여럿이면 사람마다 초파리와 따로 견주고, 먼저 도착한 사람이 늦게 도착한 사람보다 높다 */
#define stage_state host_weak_stage_state   /* 실행기의 약한 기본값과 web.c의 것이 한 파일에서 겹치지 않게 한다 */
#include "core/stage_host.c"
#undef stage_state
#include "stages/web/web.c"
#include "t.h"

#include <math.h>
#include <string.h>

typedef struct {
    int arrive;          /* 결승선에 닿게 할 틱. -1이면 닿지 않는다 */
    int lost;            /* 그때까지 거미줄에 잃은 생명 */
    int revives;         /* 그때까지 R로 되살아난 횟수 */
} plan_t;

static plan_t plan[STAGE_MAX_PLAYERS];
static int fly_lost;     /* 초파리가 처음에 잃은 생명(초파리의 감점) */
static int bad_frames;   /* 순서를 어긴 화면 수 */
static int checked;      /* 순서가 정해진 뒤 견준 화면 수 */
static int n_play;

static int r(float v) { return (int)lroundf(v); }

static int plan_inputs(host_frontend_t *fe, int tick, host_input_t *out, int max)
{
    (void)fe;
    int n = 0;
    if (tick == 0) fly.lives = lives_max - fly_lost;
    for (int p = 0; p < n_play && n < max; p++) {
        if (plan[p].arrive != tick) continue;
        players[p].x = 47.0f;
        players[p].y = goal_y + 1.0f;
        players[p].lives = lives_max - plan[p].lost + plan[p].revives;
        players[p].revives = plan[p].revives;
        out[n++] = (host_input_t){ .player = p, .key = SK_UP };
    }
    return n;
}

/* 지금까지 누가 먼저 닿았는가: 1 사람, -1 초파리, 0 아직 모름(둘 다 아직이거나 같은 틱) */
static int first(int p)
{
    const actor_t *a = &players[p];
    if (a->finished && (!fly.finished || a->finish_tick < fly.finish_tick)) return 1;
    if (fly.finished && (!a->finished || fly.finish_tick < a->finish_tick)) return -1;
    return 0;
}

static int keeps_order(const stage_result_t *res)
{
    int ok = 1;
    for (int p = 0; p < n_play; p++) {
        int f = first(p);
        if (f == 0) continue;
        checked++;
        if (f > 0 && !(r(res->score[p]) > r(res->fly_score))) ok = 0;
        if (f < 0 && !(r(res->score[p]) < r(res->fly_score))) ok = 0;
    }
    return ok;
}

static void plan_frame(host_frontend_t *fe, int tick, const canvas_t *f, canvas_t *const panes[],
                       const stage_result_t *res, const uint8_t *state)
{
    (void)fe; (void)f; (void)panes; (void)state;
    if (!keeps_order(res)) {
        if (bad_frames == 0)
            printf("  틱 %d에 순서가 뒤집혔습니다: 사람 %d, 초파리 %d\n", tick, r(res->score[0]), r(res->fly_score));
        bad_frames++;
    }
}

/* 한 판을 돈다. 끝 점수를 fin에 채우고, 순서를 어긴 화면이 없고 끝 점수도 순서를 지키면 1 */
static int run(const char *name, int n, const plan_t *pl, int fly_lives_lost, stage_result_t *fin)
{
    memset(plan, 0, sizeof plan);
    for (int p = 0; p < n; p++) plan[p] = pl[p];
    for (int p = n; p < STAGE_MAX_PLAYERS; p++) plan[p].arrive = -1;
    fly_lost = fly_lives_lost;
    n_play = n;
    bad_frames = checked = 0;

    host_opts_t o = { .stage_dir = "stages/web", .seed = 1, .n_players = n, .n_ticks = 400,
                      .brain = BRAIN_FAKE_FAST, .draws_per_tick = 1 };
    host_frontend_t fe = { plan_inputs, plan_frame, NULL };
    T_EQ_INT(host_play(&o, &fe, fin), 0);
    int fin_ok = keeps_order(fin);
    printf("  %s: 초파리 %d틱 도착 %d점", name, fly.finished ? fly.finish_tick : -1, r(fin->fly_score));
    for (int p = 0; p < n; p++)
        printf(", 사람%d %d틱 도착 %d점", p + 1, players[p].finished ? players[p].finish_tick : -1, r(fin->score[p]));
    printf("\n");
    T_CHECK(checked > 0);                      /* 각본대로 누군가 먼저 닿았다 */
    return bad_frames == 0 && fin_ok;
}

int main(void)
{
    stage_result_t fin;

    /* 겪은 판: 마지막 10초 전에 먼저 닿았고(감점 1번) 그때 크게 앞섰다. 초파리는 마지막 10초 안(253틱)에 닿는다 */
    T_CHECK(run("먼저 도착, 감점 1번", 1, (plan_t[]){ { 150, 1, 0 } }, 0, &fin));
    T_CHECK(fly.finished && fly.finish_tick > 200 && players[0].finish_tick < fly.finish_tick);

    /* 감점 없이 마지막 10초 바로 앞에 먼저 닿았다 */
    T_CHECK(run("먼저 도착, 감점 없음", 1, (plan_t[]){ { 190, 0, 0 } }, 0, &fin));

    /* 거미줄에 세 번 걸려 탈락했다가 R로 되살아나 먼저 닿았다: 감점이 커도 먼저 닿은 쪽이 높다 */
    T_CHECK(run("먼저 도착, 감점 3번과 부활", 1, (plan_t[]){ { 150, 3, 1 } }, 0, &fin));

    /* 거꾸로: 초파리가 거미줄에 두 번 걸리고도 먼저 닿았다. 늦게 깨끗이 닿은 사람이 더 높으면 안 된다 */
    T_CHECK(run("늦게 도착, 초파리 감점 2번", 1, (plan_t[]){ { 300, 0, 0 } }, 2, &fin));

    /* 닿지 못했다: 초파리가 닿은 뒤로 사람이 낮다 */
    T_CHECK(run("도착 못 함", 1, (plan_t[]){ { -1, 0, 0 } }, 0, &fin));

    /* 세 명: 사람마다 초파리와 따로 견준다. 먼저 닿은 두 사람은 초파리보다 높고 늦게 닿은 사람은 낮다.
     * 먼저 닿은 두 사람 사이는 원래 점수의 순서를 지키고(깨끗한 사람1이 감점 많은 사람0보다 높다),
     * 먼저 닿은 사람은 늦게 닿은 사람보다 높다 */
    T_CHECK(run("세 명", 3, (plan_t[]){ { 150, 3, 1 }, { 180, 0, 0 }, { 320, 0, 0 } }, 0, &fin));
    T_CHECK(r(fin.score[1]) >= r(fin.score[0]));
    T_CHECK(r(fin.score[0]) > r(fin.score[2]));
    T_CHECK(r(fin.score[1]) > r(fin.score[2]));

    T_DONE();
}
