/* 보트 탈출(stages/boat)의 규칙을 스테이지 실행기(core/stage_host.c)로 한 판씩 돌려 본다.
 *   1. 아무도 젓지 않아도 처음 몇 초(규칙을 알아챌 시간)는 잡히지 않는다: 씨앗 1~3에서 90틱(4.5초) 전에는 잡히지 않는다.
 *      그 뒤에는 잡힌다(가만히 있으면 지는 판이다)
 *   초파리는 가짜 뇌(빠른 것)로 움직인다 */
#define stage_state host_weak_stage_state   /* 실행기의 약한 기본값과 boat.c의 것이 한 파일에서 겹치지 않게 한다 */
#include "core/stage_host.c"
#undef stage_state
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"   /* 스테이지는 이 경고 없이 빌드된다. 여기서만 끈다 */
#include "stages/boat/boat.c"
#pragma GCC diagnostic pop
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
} outcome_t;

static int no_inputs(host_frontend_t *fe, int tick, host_input_t *out, int max)
{
    (void)fe; (void)tick; (void)out; (void)max;
    return 0;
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

    T_DONE();
}
