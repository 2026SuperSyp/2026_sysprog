/* 뇌 프로세스 검사. 서버가 뇌를 따로 띄우고, 죽거나 멈추면 다시 띄우고, 끝날 때 치우는지 본다.
 *   build/dev/tests/scn_brain [포트]      포트부터 4개를 쓴다(기본 4694~4697)
 * 검사
 *   0. 서버 없이: 뇌 프로세스로 돌린 판의 결과가 같은 프로세스 안의 뇌로 돌린 판과 같다(씨앗 1, 2). 뇌 프로세스는
 *      SIGTERM에 0으로 끝나고 공유 메모리를 지운다
 *   a. 서버 + 봇 2명이 랭킹까지 가고, 초파리가 실제로 반응한다(자극 틱과 반응 틱이 0이 아니고 늦은 틱이 없다)
 *   b. 판 도중에 뇌를 kill -9 해도 랭킹까지 가고, 서버가 뇌를 다시 띄운다(로그의 "뇌를 다시 띄웠습니다", 반응 틱, restarts)
 *   c. 판 도중에 뇌를 SIGSTOP으로 멈추면 감시 스레드가 알아채고 서버가 다시 띄운다(늦은 틱은 20개 미만)
 *   d. 서버가 끝난 뒤(정상 종료든 SIGTERM이든) 뇌와 스테이지 프로세스, /dev/shm 의 공유 메모리가 남지 않는다
 * 스테이지는 판이 끝날 때 로그에 "BRAIN shm=... stim_ticks=... fired_ticks=... late=..." 한 줄을 남긴다.
 * 다른 빌드를 보려면 SSP_BUILD=build/release 처럼 준다 */
#include "scn.h"

#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define L SCN_LOGS
#define STAGE_LOG L "/stage_example.log"

static const char *b;
static char server[256], client[256];
static int fail;
static pid_t sv, b1, b2;                 /* 지금 판의 서버와 봇 */
static int r1, r2, rs;                   /* 끝난 값 */
static int seen;                         /* 판이 시작됐을 때 떠 있던 뇌와 스테이지의 수 */

static void ok(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void bad(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

static void ok(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    printf("통과 brain ");
    vprintf(fmt, ap);
    printf("\n");
    va_end(ap);
}

static void bad(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    printf("실패 brain ");
    vprintf(fmt, ap);
    printf("\n");
    va_end(ap);
    fail++;
}

static void log_path(char *out, size_t cap, const char *name, const char *what)
{
    snprintf(out, cap, L "/brain_%s_%s.log", name, what);
}

/* 서버와 봇 2명을 띄운다 */
static void start_game(const char *name, int port, int rounds)
{
    char p[32], r[32], log[256];
    snprintf(p, sizeof p, "--port=%d", port);
    snprintf(r, sizeof r, "--rounds=%d", rounds);
    const char *sv_cmd[] = { server, "--ranking=" L "/brain_ranking.txt", p, "--fast", "--once", "--seed=1", "--order=example",
                             r, "--boss=0", NULL };
    log_path(log, sizeof log, name, "server");
    sv = scn_spawn(sv_cmd, log, SCN_SAME, 0);
    scn_sleep_ms(1200);                  /* 뜬 지 1초가 안 된 뇌가 죽으면 서버가 간격을 두고 다시 띄운다. 그 경우를 피한다 */
    const char *b1_cmd[] = { client, "--bot", p, "--name=BOT1", "--wait=2", NULL };
    log_path(log, sizeof log, name, "bot1");
    b1 = scn_spawn(b1_cmd, log, SCN_SAME, 40);
    scn_sleep_ms(200);
    const char *b2_cmd[] = { client, "--bot", p, "--name=BOT2", "--wait=2", NULL };
    log_path(log, sizeof log, name, "bot2");
    b2 = scn_spawn(b2_cmd, log, SCN_SAME, 40);
}

/* 봇과 서버가 끝나기를 기다린다. 서버가 5초 안에 안 끝나면 죽이고 99로 한다 */
static void finish_game(void)
{
    r1 = scn_wait(b1);
    r2 = scn_wait(b2);
    rs = scn_end(sv, 5000);
}

/* 첫 스테이지 프로세스가 뜨고(판이 시작되고) 조금 지날 때까지 기다린다(8초까지).
 * 그때 떠 있는 뇌와 스테이지의 수를 seen에 둔다 */
static void wait_playing(void)
{
    seen = 0;
    for (int i = 0; i < 400; i++) {
        if (scn_child(sv, NULL, "stage_")) {
            seen = scn_heirs(sv);
            scn_sleep_ms(250);
            return;
        }
        scn_sleep_ms(20);
    }
}

static pid_t brain_pid(void) { return scn_child(sv, "brain_proc", NULL); }

/* d: 서버가 끝난 뒤 남은 것이 없는지 본다(2초까지 기다린다) */
static void check_clean(const char *name)
{
    for (int i = 0; scn_heirs(sv) != 0 && i < 40; i++) scn_sleep_ms(50);
    int n = scn_heirs(sv);
    if (n == 0 && !scn_shm_left(sv)) {
        ok("d(%s) 서버가 끝난 뒤 남은 프로세스와 공유 메모리가 없다", name);
    } else {
        char *shm = scn_shm_names(sv);
        bad("d(%s) 남은 프로세스 %d개, 공유 메모리: %s", name, n, shm ? shm : "");
        free(shm);
    }
}

/* 이 서버가 띄운 스테이지들이 남긴 BRAIN 줄의 값. which: 'f' 처음, 'l' 마지막, '<' 가장 작은 것, '>' 가장 큰 것 */
static const char *value(char *buf, const char *name, char which)
{
    scn_brain_value(STAGE_LOG, sv, name, which, buf, 32);
    return buf;
}

static void tail_server(const char *name)
{
    char log[256];
    log_path(log, sizeof log, name, "server");
    const char *logs[] = { log, NULL };
    scn_tail(5, logs);
}

/* ---- 0. 서버 없이 결과 비교 ----------------------------------------------------- */
static void case_0(void)
{
    char brain[256], stage[256], shm_opt[96], name[64], shm_path[96];
    snprintf(brain, sizeof brain, "%s/brain_proc", b);
    snprintf(stage, sizeof stage, "%s/stage_example", b);
    snprintf(name, sizeof name, "/ssp_test_brain_%d", (int)getpid());
    snprintf(shm_opt, sizeof shm_opt, "--shm=%s", name);
    snprintf(shm_path, sizeof shm_path, "/dev/shm%s", name);
    const char *bp_cmd[] = { brain, shm_opt, "--model=fast", "--own", NULL };
    pid_t bp = scn_spawn(bp_cmd, NULL, L "/brain_0_brain.log", 0);
    for (int i = 0; !scn_exists(shm_path) && i < 100; i++) scn_sleep_ms(50);
    int same = 1;
    for (int seed = 1; seed <= 2; seed++) {
        char s[32];
        snprintf(s, sizeof s, "--seed=%d", seed);
        const char *st_cmd[] = { stage, "--bot", s, "--brain=fast", NULL };
        char *a = scn_capture(st_cmd, NULL, 0);
        setenv("SSP_BRAIN_SHM", name, 1);
        setenv("SSP_BRAIN_WAIT", "1", 1);
        char *c = scn_capture(st_cmd, L "/brain_0_stage.log", 1);
        unsetenv("SSP_BRAIN_SHM");
        unsetenv("SSP_BRAIN_WAIT");
        if (!a || !c || !*a || strcmp(a, c) != 0) same = 0;
        free(a);
        free(c);
    }
    kill(bp, SIGTERM);
    int rb = scn_wait(bp);
    if (same == 1 && rb == 0 && !scn_exists(shm_path))
        ok("0 뇌 프로세스로 돌린 결과가 같은 프로세스 안의 뇌와 같다");
    else
        bad("0 결과 같음=%d 뇌 종료 코드=%d", same, rb);
}

/* ---- a. 끝까지 가고 초파리가 반응한다 -------------------------------------------- */
static void case_a(int port)
{
    char stim[32], fired[32], late[32];
    start_game("a", port, 2);
    finish_game();
    value(stim, "stim_ticks", '<');
    value(fired, "fired_ticks", '<');
    value(late, "late", '>');
    if (r1 == 0 && r2 == 0 && rs == 0 && atol(stim) > 0 && atol(fired) > 0 && strcmp(late, "0") == 0) {
        char *bot = scn_read(L "/brain_a_bot1.log");
        ok("a 랭킹까지 갔고 초파리가 반응했다 (판마다 자극 틱 %s 이상, 반응 틱 %s 이상, 늦은 틱 0): %s", stim, fired, bot);
        free(bot);
    } else {
        bad("a 봇1=%d 봇2=%d 서버=%d 자극 틱=%s 반응 틱=%s 늦은 틱=%s", r1, r2, rs, stim, fired, late);
        tail_server("a");
    }
    check_clean("a");
}

/* grep -c 의 결과를 글자로(파일이 없으면 빈칸) */
static const char *count_text(char *buf, const char *log, const char *re)
{
    int n = scn_count(log, re);
    if (n < 0) buf[0] = '\0';
    else snprintf(buf, 16, "%d", n);
    return buf;
}

/* ---- b. 판 도중에 뇌를 죽인다 ---------------------------------------------------- */
static void case_b(int port)
{
    char fired[32], count[32], late[32], again[16];
    const char *log = L "/brain_b_server.log";
    start_game("b", port, 3);
    wait_playing();
    pid_t old = brain_pid();
    if (old) kill(old, SIGKILL);
    finish_game();
    int n = scn_count(log, "뇌를 다시 띄웠습니다");
    value(fired, "fired_ticks", 'l');
    value(count, "restarts", 'l');
    if (old && r1 == 0 && r2 == 0 && rs == 0 && n >= 1 && atol(fired) > 0 && atol(count) >= 1) {
        char *line = scn_lines(log, "뇌를 다시 띄웠습니다", 1);
        ok("b kill -9 뒤에도 랭킹까지 갔고 뇌를 다시 띄웠다 (늦은 틱 최대 %s): %s", value(late, "late", '>'), line);
        free(line);
    } else {
        bad("b 봇1=%d 봇2=%d 서버=%d 다시 띄운 횟수=%s 마지막 판 반응 틱=%s", r1, r2, rs, count_text(again, log, "뇌를 다시 띄웠습니다"),
            fired);
        tail_server("b");
    }
    check_clean("b");
}

/* ---- c. 판 도중에 뇌를 멈춘다 ---------------------------------------------------- */
static void case_c(int port)
{
    char fired[32], count[32], late[32], again[16];
    const char *log = L "/brain_c_server.log";
    start_game("c", port, 3);
    wait_playing();
    pid_t old = brain_pid();
    if (old) kill(old, SIGSTOP);
    finish_game();
    int n = scn_count(log, "뇌를 다시 띄웠습니다.*멈춤");
    value(fired, "fired_ticks", 'l');
    value(count, "restarts", 'l');
    value(late, "late", '>');
    /* 멈춘 동안 스테이지는 틱마다 뇌를 기다려 준다. 늦은 틱은 몇 개에 그쳐야 한다(한 판이 통째로 지나가면 안 된다) */
    if (old && r1 == 0 && r2 == 0 && rs == 0 && n >= 1 && atol(fired) > 0 && atol(count) >= 1 && (*late ? atol(late) : 999) < 20) {
        char *line = scn_lines(log, "뇌를 다시 띄웠습니다", 1);
        ok("c SIGSTOP 뒤에 감시 스레드가 알아채고 다시 띄웠다 (늦은 틱 최대 %s): %s", late, line);
        free(line);
    } else {
        bad("c 봇1=%d 봇2=%d 서버=%d 멈춤으로 다시 띄운 횟수=%s 마지막 판 반응 틱=%s 늦은 틱 최대=%s", r1, r2, rs,
            count_text(again, log, "뇌를 다시 띄웠습니다.*멈춤"), fired, late);
        tail_server("c");
    }
    /* 서버가 못 죽였을 때 멈춘 뇌가 남지 않게 한다 */
    if (scn_comm_is(old, "brain_proc")) kill(old, SIGKILL);
    check_clean("c");
}

/* ---- d. 판 도중에 서버를 SIGTERM으로 끝낸다 -------------------------------------- */
static void case_d(int port)
{
    start_game("d", port, 3);
    wait_playing();
    kill(sv, SIGTERM);
    finish_game();
    if (seen >= 2 && rs == 0)
        ok("d SIGTERM으로 서버가 정상 종료했다 (그 전에 떠 있던 뇌와 스테이지 %d개)", seen);
    else
        bad("d 서버 종료 코드=%d 그 전에 떠 있던 프로세스=%d", rs, seen);
    check_clean("term");
}

int main(int argc, char **argv)
{
    scn_init();
    int port = scn_arg_int(argc, argv, 1, 4694);
    b = scn_build();
    snprintf(server, sizeof server, "%s/server", b);
    snprintf(client, sizeof client, "%s/client", b);
    scn_mkdir_p(L);
    scn_truncate(STAGE_LOG);

    case_0();
    case_a(port);
    case_b(port + 1);
    case_c(port + 2);
    case_d(port + 3);

    if (fail == 0) {
        printf("통과 brain 전부\n");
        return 0;
    }
    printf("실패 brain %d건. 로그: " L "/brain_*_server.log " L "/brain.log " STAGE_LOG "\n", fail);
    return 1;
}
