/* 보스전의 고장 대비. 보스전의 3D 싸움(2페이즈) 도중에 참가자가 나가거나 뇌가 죽거나 멈춰도 판이 끝까지 가는지 본다.
 * 그 앞의 1페이즈(초파리 추격) 도중의 일은 tests/scn_phase2.c가 본다.
 *   build/dev/tests/scn_boss [포트]      포트부터 4개를 쓴다(기본 4660~4663). 네 경우가 동시에 돈다(프로세스를 나눠서)
 *   a. 참가자 한 명이 3D 싸움이 시작되자 나간다: 남은 사람으로 보스전이 끝나고 랭킹까지 간다
 *   b. 3D 싸움 도중에 모두 나간다: 서버는 로비로 돌아가고, 새로 온 사람들로 한 판이 끝까지 간다(보스전 시작 2번, 끝 1번)
 *   c. 3D 싸움 도중에 뇌를 죽인다(kill -9): 서버가 뇌를 다시 띄우고 보스전이 끝난다
 *   d. 3D 싸움 도중에 뇌를 멈춘다(SIGSTOP): 감시 스레드가 알아채 다시 띄우고 보스전이 끝난다. 멈춘 뇌가 남지 않는다
 *   모든 경우에 서버가 0으로 끝나고, 서버 로그에 메모리 검사 오류가 없고, 공유 메모리가 남지 않아야 한다
 * 미니게임 라운드와 추격은 짧게(100틱) 하고, 3D 싸움은 틱 사이를 10ms로 해서 몇 초 동안 이어지게 한다.
 * 나가는 사람은 검사용 접속자(tests/fail_peer.c)가 한다. 경우마다 결과를 build/logs/boss_<경우>.result에 적고 모아 찍는다 */
#include "scn.h"

#include <dirent.h>
#include <fnmatch.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define L SCN_LOGS

static const char *b;
static char server_bin[256], client_bin[256], peer[256];
static pid_t sv;
static char why[2048];

/* 문제를 why에 덧붙인다 */
static void add(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void add(const char *fmt, ...)
{
    size_t n = strlen(why);
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(why + n, sizeof why - n, fmt, ap);
    va_end(ap);
}

static void server_log(char *out, size_t cap, const char *name)
{
    snprintf(out, cap, L "/boss_%s_server.log", name);
}

/* 서버를 띄우고(sv) "기다립니다"가 나올 때까지 10초까지 기다린다. 나왔으면 1. opts는 NULL로 끝난다 */
static int server(const char *name, int port, const char *const opts[])
{
    char p[32], log[256];
    const char *cmd[24] = { server_bin, p, "--fast", "--seed=1", "--order=example", "--rounds=1", "--ticks=100", "--tick-ms=10",
                            "--ranking=" L "/boss_ranking.txt" };
    int n = 9;
    for (int i = 0; opts[i] && n < 23; i++) cmd[n++] = opts[i];
    cmd[n] = NULL;
    snprintf(p, sizeof p, "--port=%d", port);
    server_log(log, sizeof log, name);
    sv = scn_spawn(cmd, log, SCN_SAME, 0);
    return scn_wait_line(log, "기다립니다", 10);
}

/* 봇을 띄운다. 봇은 스스로 120초 뒤에 끝난다 */
static pid_t bot(const char *name, int port, const char *bot_name)
{
    char p[32], n[64], log[256];
    snprintf(p, sizeof p, "--port=%d", port);
    snprintf(n, sizeof n, "--name=%s", bot_name);
    snprintf(log, sizeof log, L "/boss_%s_%s.log", name, bot_name);
    const char *cmd[] = { client_bin, "--bot", p, n, "--wait=2", NULL };
    return scn_spawn(cmd, log, SCN_SAME, 0);
}

/* 서버가 끝나기를 10초까지 기다린다. 끝난 값(안 끝나면 죽이고 99) */
static int end_server(void) { return scn_end(sv, 10000); }

/* 공통: 서버 종료값, 메모리 검사 오류, 남은 공유 메모리 */
static void common(const char *name, int rs)
{
    char log[256];
    server_log(log, sizeof log, name);
    if (rs != 0) add(" 서버 종료값=%d", rs);
    if (scn_has_e(log, "AddressSanitizer|LeakSanitizer|runtime error")) add(" 서버 로그에 메모리 검사 오류");
    if (scn_shm_left(sv)) add(" 공유 메모리가 남음");
}

static void result(const char *name, const char *desc)
{
    char path[256], line[4096];
    snprintf(path, sizeof path, L "/boss_%s.result", name);
    if (!why[0]) snprintf(line, sizeof line, "통과 boss %s %s\n", name, desc);
    else snprintf(line, sizeof line, "실패 boss %s %s:%s (로그: " L "/boss_%s_server.log)\n", name, desc, why, name);
    FILE *f = fopen(path, "w");
    if (f) { fputs(line, f); fclose(f); }
}

static void case_a(int port)
{
    char p[32];
    why[0] = '\0';
    const char *opts[] = { "--once", "--boss=10", NULL };
    if (!server("a", port, opts)) add(" 서버가 뜨지 않음");
    pid_t b1 = bot("a", port, "STAY");
    scn_sleep_ms(200);
    snprintf(p, sizeof p, "--port=%d", port);
    const char *leaver[] = { peer, p, "--mode=watch", "--name=LEAVER", "--until=BOSS", "--sec=40", NULL };
    int rl = scn_run(leaver, L "/boss_a_leaver.log", SCN_SAME, 0);
    int r1 = scn_wait(b1);
    int rs = end_server();
    if (rl != 0) add(" 나갈 사람이 보스전까지 가지 못함(%d)", rl);
    if (!(r1 == 0 && scn_has(L "/boss_a_STAY.log", " boss=1$"))) {
        char *stay = scn_read(L "/boss_a_STAY.log");
        add(" 남은 사람이 랭킹까지 가지 못함(%d: %s)", r1, stay);
        free(stay);
    }
    if (!scn_has(L "/boss_a_server.log", "보스전 끝")) add(" 보스전이 끝나지 않음");
    common("a", rs);
    result("a", "참가자 한 명이 보스전에서 나가도 남은 사람으로 끝까지 간다");
}

static void case_b(int port)
{
    const char *log = L "/boss_b_server.log";
    why[0] = '\0';
    const char *opts[] = { "--once", "--boss=30", "--rejoin-ms=200", NULL };
    if (!server("b", port, opts)) add(" 서버가 뜨지 않음");
    pid_t b1 = bot("b", port, "GONE1");
    scn_sleep_ms(200);
    pid_t b2 = bot("b", port, "GONE2");
    if (!scn_wait_line(log, "보스전 2페이즈(3D 싸움) 시작", 40)) add(" 3D 싸움이 시작되지 않음");
    kill(b1, SIGKILL);
    kill(b2, SIGKILL);
    scn_wait(b1);
    scn_wait(b2);
    scn_sleep_ms(800);                                   /* 서버가 끊긴 사람을 기다리다(0.2초) 로비로 돌아갈 틈 */
    if (!scn_alive(sv)) add(" 모두 나가자 서버가 끝남");
    pid_t n1 = bot("b", port, "NEW1");
    scn_sleep_ms(200);
    pid_t n2 = bot("b", port, "NEW2");
    int r1 = scn_wait(n1), r2 = scn_wait(n2);
    int rs = end_server();
    if (!(r1 == 0 && r2 == 0 && scn_has(L "/boss_b_NEW1.log", " boss=1$"))) add(" 새 판이 끝까지 가지 못함(%d,%d)", r1, r2);
    int starts = scn_count(log, "보스전 시작"), ends = scn_count(log, "보스전 끝");
    if (!(starts == 2 && ends == 1)) add(" 보스전 시작 %d번, 끝 %d번(2번, 1번이어야 한다)", starts, ends);
    common("b", rs);
    result("b", "모두 나가면 로비로 돌아가고 새 판이 끝까지 간다");
}

/* 보스전 도중에 뇌에게 sig를 보낸다. must는 서버 로그에 있어야 할 말 */
static void brain_case(const char *name, int port, int sig, const char *must, const char *desc)
{
    char log[256];
    server_log(log, sizeof log, name);
    why[0] = '\0';
    const char *opts[] = { "--once", "--boss=20", NULL };
    if (!server(name, port, opts)) add(" 서버가 뜨지 않음");
    pid_t b1 = bot(name, port, "BOT1");
    scn_sleep_ms(200);
    pid_t b2 = bot(name, port, "BOT2");
    if (!scn_wait_line(log, "보스전 2페이즈(3D 싸움) 시작", 40)) add(" 3D 싸움이 시작되지 않음");
    scn_sleep_ms(300);
    pid_t bp = scn_child(sv, "brain_proc", NULL);
    if (!(bp && kill(bp, sig) == 0)) add(" 뇌 프로세스를 찾지 못함");
    int r1 = scn_wait(b1), r2 = scn_wait(b2);
    int rs = end_server();
    if (!(r1 == 0 && r2 == 0)) add(" 봇이 랭킹까지 가지 못함(%d,%d)", r1, r2);
    if (!scn_has(log, must)) add(" 뇌를 다시 띄우지 않음");
    if (!scn_has(log, "보스전 끝")) add(" 보스전이 끝나지 않음");
    if (scn_comm_is(bp, "brain_proc")) {
        kill(bp, SIGKILL);
        add(" 멈춘 뇌가 남아 있었음");
    }
    common(name, rs);
    result(name, desc);
}

/* 지난번의 결과 파일(boss_?.result)을 지운다 */
static void remove_results(void)
{
    DIR *d = opendir(L);
    if (!d) return;
    for (struct dirent *e; (e = readdir(d));) {
        if (fnmatch("boss_?.result", e->d_name, 0) != 0) continue;
        char path[512];
        snprintf(path, sizeof path, L "/%s", e->d_name);
        unlink(path);
    }
    closedir(d);
}

int main(int argc, char **argv)
{
    scn_init();
    int port = scn_arg_int(argc, argv, 1, 4660);
    b = scn_build();
    snprintf(server_bin, sizeof server_bin, "%s/server", b);
    snprintf(client_bin, sizeof client_bin, "%s/client", b);
    snprintf(peer, sizeof peer, "%s/tests/fail_peer", b);
    char tests_dir[256];
    snprintf(tests_dir, sizeof tests_dir, "%s/tests", b);
    scn_mkdir_p(L);
    scn_mkdir_p(tests_dir);
    if (scn_build_peer(peer) != 0) {
        printf("실패 boss: tests/fail_peer.c 를 빌드하지 못했습니다\n");
        return 1;
    }

    remove_results();
    for (int c = 0; c < 4; c++) {
        if (scn_fork() != 0) continue;
        switch (c) {
        case 0: case_a(port); break;
        case 1: case_b(port + 1); break;
        case 2: brain_case("c", port + 2, SIGKILL, "뇌를 다시 띄웠습니다", "보스전 도중에 뇌를 죽여도 다시 띄우고 끝까지 간다"); break;
        default:
            brain_case("d", port + 3, SIGSTOP, "뇌를 다시 띄웠습니다.*멈춤", "보스전 도중에 뇌가 멈춰도 알아채 다시 띄우고 끝까지 간다");
        }
        exit(0);
    }
    scn_wait_all();

    int fail = 0;
    for (const char *c = "abcd"; *c; c++) {
        char path[256];
        snprintf(path, sizeof path, L "/boss_%c.result", *c);
        if (scn_exists(path)) {
            char *s = scn_read(path);
            printf("%s\n", s);
            free(s);
        } else {
            printf("실패 boss %c 결과가 없음\n", *c);
        }
        if (!scn_has(path, "^통과")) fail++;
    }
    if (fail == 0) {
        printf("통과 boss 전부\n");
        return 0;
    }
    printf("실패 boss %d건\n", fail);
    return 1;
}
