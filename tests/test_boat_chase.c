/* 보트 탈출(stages/boat)에서 초파리가 뇌의 걷기 반응으로 따라와 팀과 겨루는지 본다.
 *   초파리의 빠르기는 걷기 반응(BR_WALK_L/R) x fly_speed다. 보트가 보이면 물체 자극이 들어가 걷기 반응이 거의 끝까지
 *   오르는데, fly_speed가 작으면 보통 빠르기로 젓는 팀에게도 거리가 gap_far보다 벌어져 초파리 점수가 늘 0이었다.
 *   1. 보통 빠르기(9틱, 0.45초마다 한 번)로 젓고 가까우면 물을 튀기고 닿으면 쓴 열매를 쓰는 팀: 씨앗 1~3 가운데
 *      둘 이상에서 초파리 점수가 0보다 크고 셋의 합이 30 이상이다(끝까지 따라붙는다)
 *   2. 저을 수 있게 되자마자 젓는 팀: 씨앗 1~3에서 잡히지 않는다(잘 저으면 달아난다)
 *   가짜 뇌(빠른 것)로 늘 보고, 진짜 뇌는 data/brain.bin이 있을 때만 본다(없으면 건너뛴다) */
#define stage_state host_weak_stage_state   /* 실행기의 약한 기본값과 boat.c의 것이 한 파일에서 겹치지 않게 한다 */
#include "core/stage_host.c"
#undef stage_state
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"   /* 스테이지는 이 경고 없이 빌드된다. 여기서만 끈다 */
#include "stages/boat/boat.c"
#pragma GCC diagnostic pop
#include "t.h"

#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

typedef struct {
    int ok;              /* host_play가 0으로 끝났다 */
    int caught;          /* 잡혔다 */
    int fly;             /* 초파리의 끝 점수(반올림) */
    float gap;           /* 끝났을 때 초파리와의 거리 */
} outcome_t;

static int tempo;                               /* 노질 사이의 틱 수. cooldown_ticks보다 작으면 저을 수 있게 되자마자 */

static int team_inputs(host_frontend_t *fe, int tick, host_input_t *out, int max)
{
    (void)fe; (void)tick;
    if (caught || max < 1) return 0;
    int p = turn_no % n_players;
    int wait = tempo > cooldown_ticks ? tempo : cooldown_ticks;
    if (touching && bitter_left > 0 && tick_no > bitter_until) { out[0] = (host_input_t){ .player = p, .key = SK_SUB }; return 1; }
    if (gap_now() < 14.0f && tick_no >= splash_ready_at && !touching) { out[0] = (host_input_t){ .player = p, .key = SK_UP }; return 1; }
    if (tick_no - last_stroke < wait) return 0;
    out[0] = (host_input_t){ .player = p, .key = turn_no % 2 ? SK_RIGHT : SK_LEFT };
    return 1;
}

static outcome_t play(uint32_t seed, brain_mode_t brain)
{
    outcome_t r = { 0 };
    int fd[2];
    if (pipe(fd) != 0) return r;
    pid_t pid = fork();
    if (pid == 0) {
        close(fd[0]);
        if (brain == BRAIN_REAL && brain_host_open_real("data") != 0) _exit(1);
        host_opts_t o = { .stage_dir = "stages/boat", .seed = seed, .n_players = 2, .n_ticks = 400,
                          .brain = brain, .draws_per_tick = 1 };
        stage_result_t fin;
        r.ok = host_play(&o, &(host_frontend_t){ team_inputs, NULL, NULL }, &fin) == 0;
        r.caught = caught;
        r.fly = (int)lroundf(fin.fly_score);
        r.gap = gap_now();
        ssize_t w = write(fd[1], &r, sizeof r);
        _exit(w == (ssize_t)sizeof r ? 0 : 1);
    }
    close(fd[1]);
    if (pid < 0 || read(fd[0], &r, sizeof r) != (ssize_t)sizeof r) memset(&r, 0, sizeof r);
    close(fd[0]);
    if (pid > 0) waitpid(pid, NULL, 0);
    return r;
}

static void check(brain_mode_t brain, const char *name)
{
    int sum = 0, scored = 0;
    tempo = 9;
    for (uint32_t seed = 1; seed <= 3; seed++) {
        outcome_t r = play(seed, brain);
        printf("  %s, 9틱마다 저음(씨앗 %u): %s, 초파리와 거리 %.0f, 초파리 %d점\n", name, seed,
               r.caught ? "잡힘" : "달아남", (double)r.gap, r.fly);
        T_CHECK(r.ok);
        sum += r.fly;
        scored += r.fly > 0;
    }
    T_CHECK(scored >= 2);
    T_CHECK(sum >= 30);

    tempo = 0;
    for (uint32_t seed = 1; seed <= 3; seed++) {
        outcome_t r = play(seed, brain);
        printf("  %s, 되자마자 저음(씨앗 %u): %s, 초파리와 거리 %.0f, 초파리 %d점\n", name, seed,
               r.caught ? "잡힘" : "달아남", (double)r.gap, r.fly);
        T_CHECK(r.ok);
        T_CHECK(!r.caught);
    }
}

int main(void)
{
    check(BRAIN_FAKE_FAST, "가짜 뇌");
    struct stat st;
    if (stat("data/brain.bin", &st) != 0 || !S_ISREG(st.st_mode))
        printf("  건너뜀: 진짜 뇌(data/brain.bin 없음. make brain-data 뒤에 돈다)\n");
    else
        check(BRAIN_REAL, "진짜 뇌");
    T_DONE();
}
