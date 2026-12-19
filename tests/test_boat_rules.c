/* 보트 탈출(stages/boat)의 규칙을 스테이지 실행기(core/stage_host.c)로 한 판씩 돌려 본다.
 *   1. 아무도 젓지 않아도 처음 몇 초(규칙을 알아챌 시간)는 잡히지 않는다: 씨앗 1~3에서 90틱(4.5초) 전에는 잡히지 않는다.
 *      그 뒤에는 잡힌다(가만히 있으면 지는 판이다)
 *   2. 봇(client --bot)의 보트 규칙(core/bot_boat.h)은 실행기가 그린 내 칸 그림(흔들기와 번쩍임을 얹은 것)만 보고
 *      자기 차례에 맞는 노를 젓는다. 봇이 고른 키는 다음 틱에 들어간다(서버를 거치는 늦음). 봇은 한 번도 잘못 누르지
 *      않고(차례가 아님, 반대쪽 노, 엇박) 제 차례를 대체로 젓는다. 사람(차례가 오면 저을 수 있게 되자마자 맞는 노를
 *      젓는다) 1명과 봇 1~2명, 봇만 2명인 판이 끝까지 잡히지 않는다
 *   초파리는 가짜 뇌(빠른 것)로 움직인다 */
#define stage_state host_weak_stage_state   /* 실행기의 약한 기본값과 boat.c의 것이 한 파일에서 겹치지 않게 한다 */
#include "core/stage_host.c"
#undef stage_state
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"   /* 스테이지는 이 경고 없이 빌드된다. 여기서만 끈다 */
#include "stages/boat/boat.c"
#pragma GCC diagnostic pop
#include "core/bot_boat.h"
#include "t.h"

#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

/* 한 판의 결과. 스테이지의 상태는 전역 변수라서 판마다 자식 프로세스에서 돌리고 이것만 받아 온다 */
typedef struct {
    int ok;              /* host_play가 0으로 끝났다 */
    int caught_at;       /* 잡힌 틱. 끝까지 달아났으면 -1 */
    float gap;           /* 끝났을 때 초파리와의 거리 */
    int team;            /* 팀의 끝 점수(반올림) */
    int bot_keys;        /* 봇이 누른 키 수(모든 봇) */
    int bot_oops;        /* 그 가운데 잘못 누른 것(차례가 아님, 반대쪽 노, 엇박) */
} outcome_t;

enum { P_NONE, P_HUMAN, P_BOT };
static int who[STAGE_MAX_PLAYERS];             /* 참가자마다 누가 하는가 */
static boat_bot_t bot[STAGE_MAX_PLAYERS];
static int bot_next[STAGE_MAX_PLAYERS];        /* 봇이 지난 화면을 보고 고른 키(SK_*). 다음 틱에 들어간다 */
static int bot_frame, bot_keys, bot_oops, seen_oops[STAGE_MAX_PLAYERS];

static int no_inputs(host_frontend_t *fe, int tick, host_input_t *out, int max)
{
    (void)fe; (void)tick; (void)out; (void)max;
    return 0;
}

/* 사람: 내 차례이고 저을 수 있게 되면 바로 맞는 노를 젓는다(스테이지의 상태를 직접 본다) */
static int human_key(int p)
{
    if (caught || turn_no % n_players != p || tick_no - last_stroke < cooldown_ticks) return SK_NONE;
    return turn_no % 2 ? SK_RIGHT : SK_LEFT;
}

static int team_inputs(host_frontend_t *fe, int tick, host_input_t *out, int max)
{
    (void)fe; (void)tick;
    int n = 0;
    for (int p = 0; p < n_players && n < max; p++) {
        int key = who[p] == P_HUMAN ? human_key(p) : who[p] == P_BOT ? bot_next[p] : SK_NONE;
        if (who[p] == P_BOT) bot_next[p] = SK_NONE;
        if (key == SK_NONE) continue;
        if (who[p] == P_BOT) bot_keys++;
        out[n++] = (host_input_t){ .player = p, .key = key };
    }
    return n;
}

static void team_frame(host_frontend_t *fe, int tick, const canvas_t *fly, canvas_t *const panes[],
                       const stage_result_t *res, const uint8_t *state)
{
    (void)fe; (void)tick; (void)fly; (void)res; (void)state;
    bot_frame++;
    for (int p = 0; p < n_players; p++) {
        if (who[p] != P_BOT) continue;
        if (oops_at[p] != seen_oops[p]) {            /* 이 틱에 봇이 잘못 눌렀다 */
            seen_oops[p] = oops_at[p];
            bot_oops++;
        }
        int k = boat_bot_key(&bot[p], bot_frame, panes[p]);
        bot_next[p] = k == BOAT_BOT_LEFT ? SK_LEFT : k == BOAT_BOT_RIGHT ? SK_RIGHT : SK_NONE;
    }
}

static outcome_t play(uint32_t seed, int n, host_frontend_t fe)
{
    outcome_t r = { 0 };
    int fd[2];
    if (pipe(fd) != 0) return r;
    pid_t pid = fork();
    if (pid == 0) {
        close(fd[0]);
        host_opts_t o = { .stage_dir = "stages/boat", .seed = seed, .n_players = n, .n_ticks = 400,
                          .brain = BRAIN_FAKE_FAST, .draws_per_tick = 1 };
        stage_result_t fin;
        r.ok = host_play(&o, &fe, &fin) == 0;
        r.caught_at = caught ? caught_tick : -1;
        r.gap = gap_now();
        r.team = (int)lroundf(fin.score[0]);
        r.bot_keys = bot_keys;
        r.bot_oops = bot_oops;
        ssize_t w = write(fd[1], &r, sizeof r);
        _exit(w == (ssize_t)sizeof r ? 0 : 1);
    }
    close(fd[1]);
    if (pid < 0 || read(fd[0], &r, sizeof r) != (ssize_t)sizeof r) memset(&r, 0, sizeof r);
    close(fd[0]);
    if (pid > 0) waitpid(pid, NULL, 0);
    return r;
}

int main(void)
{
    /* 1. 아무도 젓지 않는다 */
    for (uint32_t seed = 1; seed <= 3; seed++) {
        outcome_t r = play(seed, 1, (host_frontend_t){ no_inputs, NULL, NULL });
        printf("  아무도 안 저음(씨앗 %u): %d틱에 잡힘\n", seed, r.caught_at);
        T_CHECK(r.ok);
        T_CHECK(r.caught_at >= 90);
    }

    /* 2. 사람과 봇이 같이 젓는다 */
    static const struct { const char *name; int n; int who[3]; } teams[] = {
        { "사람 1 + 봇 1", 2, { P_HUMAN, P_BOT } },
        { "사람 1 + 봇 2", 3, { P_HUMAN, P_BOT, P_BOT } },
        { "봇 2", 2, { P_BOT, P_BOT } },
    };
    for (size_t t = 0; t < sizeof teams / sizeof teams[0]; t++)
        for (uint32_t seed = 1; seed <= 2; seed++) {
            memset(who, 0, sizeof who);
            for (int p = 0; p < teams[t].n; p++) {
                who[p] = teams[t].who[p];
                boat_bot_reset(&bot[p]);
                bot_next[p] = SK_NONE;
                seen_oops[p] = -1000;
            }
            bot_frame = bot_keys = bot_oops = 0;
            outcome_t r = play(seed, teams[t].n, (host_frontend_t){ team_inputs, team_frame, NULL });
            printf("  %s(씨앗 %u): %s, 초파리와 거리 %.0f, 팀 %d점, 봇이 누른 키 %d번(잘못 %d번)\n", teams[t].name, seed,
                   r.caught_at >= 0 ? "잡힘" : "달아남", (double)r.gap, r.team, r.bot_keys, r.bot_oops);
            T_CHECK(r.ok);
            T_CHECK(r.caught_at < 0);
            T_EQ_INT(r.bot_oops, 0);
            T_CHECK(r.bot_keys >= 20);
        }

    T_DONE();
}
