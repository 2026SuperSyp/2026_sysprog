/* 보스전 2페이즈. 초파리의 체력이 기준 이하가 되면 스테이지 stages/run(초파리 추격)으로 넘어가고, 그 판정으로
 * 보스전이 끝나 랭킹까지 가는지 본다.
 *   build/dev/tests/scn_phase2 [포트]      포트부터 3개를 쓴다(기본 4680~4682)
 *   a. --phase2=1: 보스전이 시작되자마자 2페이즈로 넘어가고, 판정 뒤에 보스전이 끝난다
 *   a2. 넘어가기 전에 잠깐 멈춘다(서버 로그에서 "틱 멈춘 뒤 2페이즈로 갑니다"가 "보스전 2페이즈 시작"보다 앞 줄)
 *   b. --phase2=0: 2페이즈 없이 전처럼 끝난다("2페이즈"라는 줄이 없다)
 *   c. 2페이즈 도중에 스테이지를 죽인다(kill -9): 1페이즈로 돌아가 보스전이 끝난다("보스전을 이어 갑니다")
 *   a, b, c 모두 서버가 0으로 끝나고 서버 로그에 메모리 검사 오류가 없고 "보스전 끝"이 있어야 한다 */
#include "scn.h"

#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define L SCN_LOGS

static const char *b;
static char server_bin[256], client_bin[256];
static int fail, rs;
static pid_t sv;

static void server_log(char *out, size_t cap, const char *name)
{
    snprintf(out, cap, L "/phase2_%s_server.log", name);
}

/* 서버와 봇 2명으로 한 판을 띄운다. extra는 서버 옵션(NULL로 끝난다). 서버가 뜨지 않으면 0 */
static int run_case(const char *name, int port, const char *const extra[])
{
    char p[32], log[256], a_log[256], b_log[256];
    snprintf(p, sizeof p, "--port=%d", port);
    server_log(log, sizeof log, name);
    /* 지난번의 서버 로그를 먼저 지운다. 남아 있으면 새 서버가 로그를 비우기 전에 아래의 기다림이 지난번의
     * "기다립니다"를 보고 지나가서, 서버가 뜨기도 전에 봇이 접속하려다 실패한다 */
    unlink(log);
    const char *cmd[24] = { server_bin, p, "--fast", "--once", "--seed=1", "--order=example", "--rounds=1", "--ticks=60",
                            "--tick-ms=5", "--boss=6", "--ranking=" L "/phase2_ranking.txt" };
    int n = 11;
    for (int i = 0; extra[i] && n < 23; i++) cmd[n++] = extra[i];
    cmd[n] = NULL;
    sv = scn_spawn(cmd, log, SCN_SAME, 0);
    if (!scn_wait_line(log, "기다립니다", 10)) {
        printf("실패 phase2 %s: 서버가 뜨지 않음\n", name);
        fail++;
        return 0;
    }
    snprintf(a_log, sizeof a_log, L "/phase2_%s_a.log", name);
    snprintf(b_log, sizeof b_log, L "/phase2_%s_b.log", name);
    const char *a_cmd[] = { client_bin, "--bot", p, "--name=P2A", "--wait=2", NULL };
    const char *b_cmd[] = { client_bin, "--bot", p, "--name=P2B", "--wait=2", NULL };
    scn_spawn(a_cmd, a_log, SCN_SAME, 0);
    scn_spawn(b_cmd, b_log, SCN_SAME, 0);
    return 1;
}

/* 서버가 끝나기를 40초까지 기다린다. 안 끝나면 죽이고 99 */
static void end_server(void) { rs = scn_end(sv, 40000); }

/* must는 있어야 하는 줄, must_not은 없어야 하는 줄(NULL이면 보지 않는다) */
static void check(const char *name, const char *desc, const char *must, const char *must_not)
{
    char log[256], why[1024] = "";
    size_t n = 0;
    server_log(log, sizeof log, name);
    if (rs != 0) n += (size_t)snprintf(why + n, sizeof why - n, " 서버 종료값=%d", rs);
    if (scn_has_e(log, "AddressSanitizer|LeakSanitizer|runtime error"))
        n += (size_t)snprintf(why + n, sizeof why - n, " 서버 로그에 메모리 검사 오류");
    if (!scn_has(log, must)) n += (size_t)snprintf(why + n, sizeof why - n, " '%s' 줄이 없음", must);
    if (must_not && scn_has(log, must_not)) n += (size_t)snprintf(why + n, sizeof why - n, " '%s' 줄이 있음", must_not);
    if (!scn_has(log, "보스전 끝")) snprintf(why + n, sizeof why - n, " 보스전이 끝나지 않음");
    if (!why[0]) {
        printf("통과 phase2 %s %s\n", name, desc);
    } else {
        printf("실패 phase2 %s %s:%s (로그: %s)\n", name, desc, why, log);
        fail++;
    }
}

int main(int argc, char **argv)
{
    scn_init();
    int port = scn_arg_int(argc, argv, 1, 4680);
    b = scn_build();
    snprintf(server_bin, sizeof server_bin, "%s/server", b);
    snprintf(client_bin, sizeof client_bin, "%s/client", b);
    scn_mkdir_p(L);

    const char *a_opts[] = { "--phase2=1", NULL };
    if (run_case("a", port, a_opts)) {
        end_server();
        check("a", "(체력 기준 1: 바로 2페이즈)", "보스전 2페이즈 시작", NULL);
    }
    /* 2페이즈 앞의 멈춤: 체력이 기준 이하가 된 틱에 서버가 싸움을 멈추고(로그 한 줄), 그 뒤에 2페이즈가 시작된다 */
    int hold_at = scn_line_no(L "/phase2_a_server.log", "틱 멈춘 뒤 2페이즈로 갑니다");
    int start_at = scn_line_no(L "/phase2_a_server.log", "보스전 2페이즈 시작");
    if (hold_at && start_at && hold_at < start_at) {
        printf("통과 phase2 a2 (2페이즈 앞에서 멈춘 뒤 넘어간다)\n");
    } else {
        char h[16] = "없음", s[16] = "없음";
        if (hold_at) snprintf(h, sizeof h, "%d", hold_at);
        if (start_at) snprintf(s, sizeof s, "%d", start_at);
        printf("실패 phase2 a2 (2페이즈 앞에서 멈춘 뒤 넘어간다): 멈춤 줄 %s, 시작 줄 %s (로그: " L "/phase2_a_server.log)\n", h, s);
        fail++;
    }
    const char *b_opts[] = { "--phase2=0", NULL };
    if (run_case("b", port + 1, b_opts)) {
        end_server();
        check("b", "(2페이즈 없음)", "보스전 시작", "2페이즈");
    }
    const char *c_opts[] = { "--phase2=1", "--tick-ms=30", NULL };
    if (run_case("c", port + 2, c_opts)) {
        if (scn_wait_line(L "/phase2_c_server.log", "보스전 2페이즈 시작", 20)) {
            scn_sleep_ms(500);
            scn_kill_children(sv, "stage_run", SIGKILL);
        }
        end_server();
        check("c", "(2페이즈의 스테이지를 죽임)", "보스전을 이어 갑니다", NULL);
    }
    return fail == 0 ? 0 : 1;
}
