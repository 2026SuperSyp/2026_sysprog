/* 보스전의 두 단계. 1페이즈 초파리 추격(stages/run) 다음에 2페이즈 3D 싸움을 하고, 추격에서 물린 사람은 탈락하지 않고
 * 체력이 하나 깎인 채로 3D 싸움에 들어가는지 본다.
 *   build/dev/tests/scn_phase2 [포트]      포트부터 6개를 쓴다(기본 4680~4685)
 *   a. 기본: 서버 로그의 차례가 "보스전 시작" -> "1페이즈(초파리 추격) 시작" -> 자리마다 추격 판정(물림/안 물림과 3D 싸움
 *      체력) -> "2페이즈(3D 싸움) 시작" -> "보스전 끝"이다. 3D 싸움에 들어간 체력이 추격 판정과 같고(물림 2, 안 물림 3),
 *      봇이 판정에서 받은 체력(chase_hp=)도 같다
 *   b. --chase=0: 추격 없이 바로 3D 싸움을 모두 체력 3으로 한다("1페이즈"라는 줄이 없다)
 *   c. 추격 도중에 스테이지를 죽인다(kill -9): 판정 없이, 체력을 깎지 않고(3,3) 3D 싸움으로 간다
 *   d. 칸 0만 물리는 가짜 추격(tests/fail_peer.c의 t_bite): 먼저 들어온 P2A는 체력 2, P2B는 3으로 3D 싸움을 한다
 *   e. 모두 물리는 가짜 추격(t_biteall): 모두 체력 2로 3D 싸움을 한다(물려도 탈락하지 않는다)
 *   d, e 모두: 추격의 점수는 누적 점수에 들어가지 않는다(봇이 추격 판정에서 받은 누적이 마지막 미니게임 판정 때와 같다)
 *   f. 추격 도중에 한 명(P2B)이 나가 돌아오지 않는다: 남은 한 명으로 3D 싸움을 하고 끝까지 간다
 *   모든 경우에 서버가 0으로 끝나고 서버 로그에 메모리 검사 오류가 없고 "보스전 끝"이 있어야 한다
 * 가짜 추격은 검사용 접속자를 build/<빌드>/stage_t_bite, stage_t_biteall 로 복사해 쓰고 끝나면 지운다 */
#include "scn.h"

#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define L SCN_LOGS

static const char *b;
static char server_bin[256], client_bin[256], peer[256], fake_bite[256], fake_all[256];
static int fail, rs;
static pid_t sv, bot_a, bot_b;
static char why[2048];

static void add(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void add(const char *fmt, ...)
{
    size_t n = strlen(why);
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(why + n, sizeof why - n, fmt, ap);
    va_end(ap);
}

static void path_of(char *out, size_t cap, const char *name, const char *who)
{
    snprintf(out, cap, L "/phase2_%s_%s.log", name, who);
}

/* 서버와 봇 2명(P2A가 먼저 들어와 칸 0, P2B가 칸 1)으로 한 판을 띄운다. extra는 서버 옵션(NULL로 끝난다).
 * 서버가 뜨지 않으면 0 */
static int run_case(const char *name, int port, const char *const extra[])
{
    char p[32], log[256], a_log[256], b_log[256];
    snprintf(p, sizeof p, "--port=%d", port);
    path_of(log, sizeof log, name, "server");
    /* 지난번의 서버 로그를 먼저 지운다. 남아 있으면 새 서버가 로그를 비우기 전에 아래의 기다림이 지난번의
     * "기다립니다"를 보고 지나가서, 서버가 뜨기도 전에 봇이 접속하려다 실패한다 */
    unlink(log);
    const char *cmd[24] = { server_bin, p, "--fast", "--once", "--seed=1", "--order=example", "--rounds=1", "--ticks=60",
                            "--tick-ms=5", "--boss=6", "--ranking=" L "/phase2_ranking.txt" };
    int n = 11;
    for (int i = 0; extra[i] && n < 23; i++) cmd[n++] = extra[i];
    cmd[n] = NULL;
    sv = scn_spawn(cmd, log, SCN_SAME, 0);
    bot_a = bot_b = 0;
    if (!scn_wait_line(log, "기다립니다", 10)) {
        printf("실패 phase2 %s: 서버가 뜨지 않음\n", name);
        scn_end(sv, 1000);
        fail++;
        return 0;
    }
    path_of(a_log, sizeof a_log, name, "a");
    path_of(b_log, sizeof b_log, name, "b");
    const char *a_cmd[] = { client_bin, "--bot", p, "--name=P2A", "--wait=2", NULL };
    const char *b_cmd[] = { client_bin, "--bot", p, "--name=P2B", "--wait=2", NULL };
    bot_a = scn_spawn(a_cmd, a_log, SCN_SAME, 0);
    scn_sleep_ms(200);                                   /* P2A가 먼저 앉는다(칸 0) */
    bot_b = scn_spawn(b_cmd, b_log, SCN_SAME, 0);
    return 1;
}

/* 서버가 끝나기를 40초까지 기다린다. 안 끝나면 죽이고 99 */
static void end_server(void) { rs = scn_end(sv, 40000); }

static void wait_bots(void)
{
    if (bot_a) scn_wait(bot_a);
    if (bot_b) scn_wait(bot_b);
}

/* 공통으로 보는 것(서버 종료값, 메모리 검사 오류, 보스전 끝)과 must(있어야 하는 줄들, NULL로 끝난다), must_not(없어야
 * 하는 줄, NULL이면 보지 않는다) */
static void common(const char *name, const char *const must[], const char *must_not)
{
    char log[256];
    path_of(log, sizeof log, name, "server");
    if (rs != 0) add(" 서버 종료값=%d", rs);
    if (scn_has_e(log, "AddressSanitizer|LeakSanitizer|runtime error")) add(" 서버 로그에 메모리 검사 오류");
    for (int i = 0; must && must[i]; i++)
        if (!scn_has(log, must[i])) add(" '%s' 줄이 없음", must[i]);
    if (must_not && scn_has(log, must_not)) add(" '%s' 줄이 있음", must_not);
    if (!scn_has(log, "보스전 끝")) add(" 보스전이 끝나지 않음");
}

/* 줄 first가 줄 then보다 앞에 있어야 한다 */
static void before(const char *name, const char *first, const char *then)
{
    char log[256];
    path_of(log, sizeof log, name, "server");
    int la = scn_line_no(log, first), lb = scn_line_no(log, then);
    if (!(la && lb && la < lb)) add(" '%s'(%d번째 줄)가 '%s'(%d번째 줄)보다 앞이 아님", first, la, then, lb);
}

/* 봇이 추격 판정에서 받은 3D 싸움의 체력(chase_hp=, 추격이 없었으면 0)이 want인지 본다 */
static void bot_hp(const char *name, const char *who, int want)
{
    char log[256], re[64];
    path_of(log, sizeof log, name, who);
    snprintf(re, sizeof re, " chase_hp=%d top=", want);
    if (!scn_has(log, re)) {
        char *s = scn_lines(log, "^BOT rounds", 0);
        add(" 봇 %s의 chase_hp가 %d가 아님(%s)", who, want, s);
        free(s);
    }
}

/* 추격 판정에서 봇의 누적 점수가 마지막 미니게임 판정 때와 같아야 한다(chase_gain=0) */
static void bot_gain0(const char *name, const char *who)
{
    char log[256];
    path_of(log, sizeof log, name, who);
    if (!scn_has(log, " chase_gain=0 ")) {
        char *s = scn_lines(log, "^BOT rounds", 0);
        add(" 봇 %s의 누적 점수에 추격 점수가 들어감(%s)", who, s);
        free(s);
    }
}

static void result(const char *name, const char *desc)
{
    if (!why[0]) {
        printf("통과 phase2 %s %s\n", name, desc);
        return;
    }
    char log[256];
    path_of(log, sizeof log, name, "server");
    printf("실패 phase2 %s %s:%s (로그: %s)\n", name, desc, why, log);
    const char *logs[] = { log, NULL };
    scn_tail(12, logs);
    fail++;
}

/* a. 기본 흐름. 봇이 실제 추격에서 물릴지는 판마다 다르므로, 서버의 판정 줄에서 자리마다의 체력을 읽어 3D 싸움과 봇이 받은
 * 체력이 그것과 같은지 본다 */
static void case_a(int port)
{
    const char *log = L "/phase2_a_server.log";
    why[0] = '\0';
    const char *opts[] = { NULL };
    if (!run_case("a", port, opts)) return;
    end_server();
    wait_bots();
    const char *must[] = { "보스전 시작 (참가자 2명, 1페이즈 초파리 추격부터)", "보스전 1페이즈(초파리 추격) 시작 (참가자 2명",
                           "보스전 2페이즈(3D 싸움) 시작 (참가자 2명", NULL };
    common("a", must, NULL);
    before("a", "보스전 시작", "보스전 1페이즈(초파리 추격) 시작");
    before("a", "보스전 1페이즈(초파리 추격) 시작", "보스전 1페이즈 P2A 님");
    before("a", "보스전 1페이즈(초파리 추격) 시작", "보스전 1페이즈 P2B 님");
    before("a", "보스전 1페이즈 P2A 님", "보스전 2페이즈(3D 싸움) 시작");
    before("a", "보스전 1페이즈 P2B 님", "보스전 2페이즈(3D 싸움) 시작");
    before("a", "보스전 2페이즈(3D 싸움) 시작", "보스전 끝");
    int hp[2] = { 0, 0 };
    const char *who[2] = { "P2A", "P2B" }, *bot[2] = { "a", "b" };
    for (int i = 0; i < 2; i++) {
        char bitten[96], safe[96];
        snprintf(bitten, sizeof bitten, "보스전 1페이즈 %s 님 물림 (3D 싸움 체력 2)", who[i]);
        snprintf(safe, sizeof safe, "보스전 1페이즈 %s 님 안 물림 (3D 싸움 체력 3)", who[i]);
        hp[i] = scn_has(log, bitten) ? 2 : (scn_has(log, safe) ? 3 : 0);
        if (!hp[i]) add(" %s의 추격 판정 줄이 없음", who[i]);
        else bot_hp("a", bot[i], hp[i]);
    }
    char line[96];
    snprintf(line, sizeof line, "참가자 체력 %d,%d)", hp[0], hp[1]);
    if (hp[0] && hp[1] && !scn_has(log, line)) add(" 3D 싸움의 체력이 추격 판정과 다름('%s' 없음)", line);
    result("a", "(추격 -> 판정 -> 3D 싸움 -> 끝, 3D 싸움의 체력이 추격 판정을 따른다)");
}

static void case_b(int port)
{
    why[0] = '\0';
    const char *opts[] = { "--chase=0", NULL };
    if (!run_case("b", port, opts)) return;
    end_server();
    wait_bots();
    const char *must[] = { "보스전 시작 (참가자 2명, 추격 없이 3D 싸움)", "보스전 2페이즈(3D 싸움) 시작 .*참가자 체력 3,3)", NULL };
    common("b", must, "1페이즈");
    bot_hp("b", "a", 0);
    bot_hp("b", "b", 0);
    result("b", "(--chase=0: 추격 없이 바로 3D 싸움, 모두 체력 3)");
}

static void case_c(int port)
{
    why[0] = '\0';
    const char *opts[] = { "--tick-ms=30", NULL };
    if (!run_case("c", port, opts)) return;
    if (scn_wait_line(L "/phase2_c_server.log", "보스전 1페이즈(초파리 추격) 시작", 20)) {
        scn_sleep_ms(500);
        if (scn_kill_children(sv, "stage_run", SIGKILL) < 1) add(" stage_run을 찾지 못함");
    } else {
        add(" 추격이 시작되지 않음");
    }
    end_server();
    wait_bots();
    const char *must[] = { "보스전 1페이즈 스테이지가 .*체력을 깎지 않고 3D 싸움으로 갑니다",
                           "보스전 2페이즈(3D 싸움) 시작 .*참가자 체력 3,3)", NULL };
    common("c", must, "보스전 1페이즈 P2. 님");
    before("c", "보스전 1페이즈 스테이지가", "보스전 2페이즈(3D 싸움) 시작");
    result("c", "(추격의 스테이지를 죽임: 판정 없이, 체력을 깎지 않고 3D 싸움)");
}

/* d, e. 가짜 추격으로 물리는 사람을 정해 둔다 */
static void case_bite(const char *name, int port, const char *stage_opt, int all)
{
    why[0] = '\0';
    const char *opts[] = { stage_opt, NULL };
    if (!run_case(name, port, opts)) return;
    end_server();
    wait_bots();
    const char *must_one[] = { "보스전 1페이즈 P2A 님 물림 (3D 싸움 체력 2)", "보스전 1페이즈 P2B 님 안 물림 (3D 싸움 체력 3)",
                               "보스전 2페이즈(3D 싸움) 시작 (참가자 2명.*참가자 체력 2,3)", NULL };
    const char *must_all[] = { "보스전 1페이즈 P2A 님 물림 (3D 싸움 체력 2)", "보스전 1페이즈 P2B 님 물림 (3D 싸움 체력 2)",
                               "보스전 2페이즈(3D 싸움) 시작 (참가자 2명.*참가자 체력 2,2)", NULL };
    common(name, all ? must_all : must_one, NULL);
    before(name, "보스전 1페이즈 P2B 님", "보스전 2페이즈(3D 싸움) 시작");
    bot_hp(name, "a", 2);
    bot_hp(name, "b", all ? 2 : 3);
    /* 추격의 점수(가짜 추격: 물리면 50, 안 물리면 100)는 누적 점수에 들어가지 않는다. 결과는 3D 싸움의 체력에만 쓴다 */
    bot_gain0(name, "a");
    bot_gain0(name, "b");
    result(name, all ? "(모두 물려도 탈락 없이 체력 2로 3D 싸움, 추격 점수는 누적에 안 들어감)"
                     : "(물린 사람만 체력 -1로 3D 싸움, 추격 점수는 누적에 안 들어감)");
}

/* f. 추격이 시작되자 P2B가 나간다(기다려 주는 시간 0.2초). 판정에서 물린 것으로 치고, 3D 싸움에는 P2A만 들어간다 */
static void case_f(int port)
{
    why[0] = '\0';
    const char *opts[] = { "--tick-ms=30", "--rejoin-ms=200", NULL };
    if (!run_case("f", port, opts)) return;
    if (scn_wait_line(L "/phase2_f_server.log", "보스전 1페이즈(초파리 추격) 시작", 20)) {
        kill(bot_b, SIGKILL);
        scn_wait(bot_b);
        bot_b = 0;
    } else {
        add(" 추격이 시작되지 않음");
    }
    end_server();
    int ra = scn_wait(bot_a);
    const char *must[] = { "보스전 1페이즈 P2B 님 물림", "보스전 2페이즈(3D 싸움) 시작 (참가자 1명", NULL };
    common("f", must, NULL);
    if (ra != 0 || !scn_has(L "/phase2_f_a.log", " boss=1$")) add(" 남은 봇이 3D 싸움을 거쳐 끝까지 가지 못함(%d)", ra);
    result("f", "(추격 도중에 나간 사람 없이 남은 사람으로 3D 싸움)");
}

static void remove_fakes(void)
{
    unlink(fake_bite);
    unlink(fake_all);
}

int main(int argc, char **argv)
{
    scn_init();
    int port = scn_arg_int(argc, argv, 1, 4680);
    b = scn_build();
    snprintf(server_bin, sizeof server_bin, "%s/server", b);
    snprintf(client_bin, sizeof client_bin, "%s/client", b);
    snprintf(peer, sizeof peer, "%s/tests/fail_peer", b);
    snprintf(fake_bite, sizeof fake_bite, "%s/stage_t_bite", b);
    snprintf(fake_all, sizeof fake_all, "%s/stage_t_biteall", b);
    char tests_dir[256];
    snprintf(tests_dir, sizeof tests_dir, "%s/tests", b);
    scn_mkdir_p(L);
    scn_mkdir_p(tests_dir);
    if (scn_build_peer(peer) != 0) {
        printf("실패 phase2: tests/fail_peer.c 를 빌드하지 못했습니다\n");
        return 1;
    }
    if (scn_copy(peer, fake_bite) != 0 || scn_copy(peer, fake_all) != 0) {
        printf("실패 phase2: 가짜 추격 스테이지를 만들지 못했습니다\n");
        remove_fakes();
        return 1;
    }
    atexit(remove_fakes);

    case_a(port);
    case_b(port + 1);
    case_c(port + 2);
    case_bite("d", port + 3, "--chase-stage=t_bite", 0);
    case_bite("e", port + 4, "--chase-stage=t_biteall", 1);
    case_f(port + 5);
    return fail == 0 ? 0 : 1;
}
