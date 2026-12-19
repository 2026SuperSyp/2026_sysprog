/* 점수 규칙 가운데 서버가 하는 세 가지를 서버와 봇 2명으로 끝까지 돌려 본다(규칙 자체는 tests/test_late.c, test_awards.c).
 *   build/dev/tests/scn_rules [포트]      (기본 4697)
 *  1. 연장전(core/late.h): 가짜 스테이지 t_tie(tests/fail_peer.c)는 본 라운드에서 두 사람 모두 초파리와 50점으로 비긴다.
 *     연장전에서는 칸 0(먼저 들어온 BOT1)이 5틱째에 먼저 1점을 얻고, 초파리가 8틱째에 1점을 얻는다(칸 1은 0점).
 *     그래서 BOT1은 연장전을 이겨 51점 승, BOT2는 50점 패다
 *  2. 숨은 보너스(core/awards.h): BOT1은 판정 때 퍼펙트 보너스(+10, core/combo.h)를 받아 61점이다. BOT2는 0점 차로 진 판이
 *     하나라 아까워상(+20)을 받아 70점이 되고 BOT1을 앞선다.
 *     봇의 total=과 award=(상을 더한 누적 점수), 서버 로그의 연장전과 아까워상 줄을 본다. 봇의 기록은 랭킹 파일에 적지
 *     않으므로 파일에 봇의 줄이 없어야 한다.
 *     봇과 서버는 0으로 끝나야 한다(60초 한도)
 *  3. 판 도중의 점수가 시간에 따라 저절로 오르는 판(보트 탈출, stage_info_t의 score_by_time)은 콤보를 세지 않는다.
 *     같은 포트로 서버를 한 번 더 띄워 보트 탈출 한 판을 봇 2명과 돈다. 서버 로그에 콤보에 기대는 보너스(피버, 역전승,
 *     퍼펙트)의 줄과 숨은 보너스 콤보왕이 없어야 한다(한 판이라 연승도 없다)
 * 가짜 스테이지는 검사용 접속자를 build/<빌드>/stage_t_tie 로 복사해 쓰고 끝나면 지운다 */
#include "scn.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define L SCN_LOGS

static char tie[256];
static char why[8192];

static void add(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void add(const char *fmt, ...)
{
    size_t n = strlen(why);
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(why + n, sizeof why - n, fmt, ap);
    va_end(ap);
}

static void remove_tie(void) { unlink(tie); }

int main(int argc, char **argv)
{
    scn_init();
    int port = scn_arg_int(argc, argv, 1, 4697);
    const char *b = scn_build();
    char server[256], client[256], peer[256], tests_dir[256], p[32], rank[256], rank_opt[300];
    snprintf(server, sizeof server, "%s/server", b);
    snprintf(client, sizeof client, "%s/client", b);
    snprintf(peer, sizeof peer, "%s/tests/fail_peer", b);
    snprintf(tests_dir, sizeof tests_dir, "%s/tests", b);
    snprintf(tie, sizeof tie, "%s/stage_t_tie", b);
    snprintf(p, sizeof p, "--port=%d", port);
    scn_mkdir_p(L);
    scn_mkdir_p(tests_dir);
    snprintf(rank, sizeof rank, L "/rules_ranking_%d.txt", port);
    snprintf(rank_opt, sizeof rank_opt, "--ranking=%s", rank);
    unlink(rank);

    /* 가짜 스테이지는 검사용 접속자가 한다 */
    if (scn_build_peer(peer) != 0) {
        printf("실패 rules: tests/fail_peer.c 를 빌드하지 못했습니다\n");
        return 1;
    }
    if (scn_copy(peer, tie) != 0) return 1;
    atexit(remove_tie);

    const char *sv_cmd[] = { server, p, "--fast", "--once", "--seed=1", "--order=t_tie", "--rounds=1", "--boss=0", rank_opt, NULL };
    pid_t sv = scn_spawn(sv_cmd, L "/rules_server.log", SCN_SAME, 60);
    for (int i = 0; !scn_has(L "/rules_server.log", "기다립니다") && scn_alive(sv) && i < 100; i++) scn_sleep_ms(50);
    const char *b1_cmd[] = { client, "--bot", p, "--name=BOT1", "--wait=2", NULL };
    pid_t b1 = scn_spawn(b1_cmd, L "/rules_bot1.log", SCN_SAME, 60);
    scn_sleep_ms(200);
    const char *b2_cmd[] = { client, "--bot", p, "--name=BOT2", "--wait=2", NULL };
    pid_t b2 = scn_spawn(b2_cmd, L "/rules_bot2.log", SCN_SAME, 60);
    int r1 = scn_wait(b1), r2 = scn_wait(b2), rs = scn_wait(sv);

    const char *log = L "/rules_server.log";
    if (!(r1 == 0 && r2 == 0 && rs == 0)) add(" 봇=%d,%d 서버=%d", r1, r2, rs);
    if (!scn_has(log, "50점으로 비긴 2명이 연장전을 합니다")) add(" 연장전이 열리지 않음");
    if (!scn_has(log, "연장전 BOT1 님 승 (5틱째)")) add(" BOT1이 5틱째에 이기지 않음");
    if (!scn_has(log, "연장전 BOT2 님 패 (8틱째)")) add(" BOT2가 8틱째에 지지 않음");
    if (!scn_has(L "/rules_bot1.log", " total=61 bonus=10 award=0 ")) {
        char *s = scn_read(L "/rules_bot1.log");
        add(" BOT1의 누적이 61(퍼펙트 +10 포함)이 아님(%s)", s);
        free(s);
    }
    if (!scn_has(L "/rules_bot2.log", " total=70 bonus=0 award=20 ")) {
        char *s = scn_read(L "/rules_bot2.log");
        add(" BOT2의 누적이 70(아까워상 포함)이 아님(%s)", s);
        free(s);
    }
    if (!scn_has(log, "숨은 보너스 아까워상(1) BOT2 +20")) add(" 서버가 아까워상을 BOT2에게 주지 않음");
    if (scn_count(rank, "^BOT") > 0) {                  /* 봇의 기록은 역대 랭킹 파일에 적지 않는다 */
        char *s = scn_read(rank);
        add(" 랭킹 파일에 봇의 기록이 있음(%s)", s);
        free(s);
    }

    /* 3. 보트 탈출: 화면용 점수의 오름을 콤보로 세지 않는다 */
    unlink(rank);
    const char *bt_cmd[] = { server, p, "--fast", "--once", "--seed=1", "--order=boat", "--rounds=1", "--boss=0", rank_opt, NULL };
    pid_t bs = scn_spawn(bt_cmd, L "/rules_boat_server.log", SCN_SAME, 60);
    for (int i = 0; !scn_has(L "/rules_boat_server.log", "기다립니다") && scn_alive(bs) && i < 100; i++) scn_sleep_ms(50);
    const char *c1_cmd[] = { client, "--bot", p, "--name=BOT1", "--wait=2", NULL };
    pid_t c1 = scn_spawn(c1_cmd, L "/rules_boat_bot1.log", SCN_SAME, 60);
    scn_sleep_ms(200);
    const char *c2_cmd[] = { client, "--bot", p, "--name=BOT2", "--wait=2", NULL };
    pid_t c2 = scn_spawn(c2_cmd, L "/rules_boat_bot2.log", SCN_SAME, 60);
    int q1 = scn_wait(c1), q2 = scn_wait(c2), qs = scn_wait(bs);
    const char *blog = L "/rules_boat_server.log";
    if (!(q1 == 0 && q2 == 0 && qs == 0)) add(" 보트: 봇=%d,%d 서버=%d", q1, q2, qs);
    if (!scn_has(L "/rules_boat_bot1.log", "BOT rounds=1 frames=")) add(" 보트: 한 판을 끝까지 돌지 않음");
    if (!scn_has(L "/rules_boat_bot1.log", " bonus=0 award=0 ")) {
        char *s = scn_read(L "/rules_boat_bot1.log");
        add(" 보트: BOT1이 보너스나 숨은 보너스를 받음(%s)", s);
        free(s);
    }
    if (scn_count(blog, "님 보너스 +") > 0) add(" 보트: 화면용 점수로 센 보너스가 붙음");
    if (scn_has(blog, "콤보왕")) add(" 보트: 화면용 점수로 센 콤보왕이 붙음");

    if (!why[0]) {
        printf("통과 rules (연장전: BOT1 51 승, BOT2 50 패. 숨은 보너스: BOT2 아까워상 +20으로 70, 퍼펙트 보너스를 받은 BOT1의 61을 앞섬. 보트 탈출: 콤보 보너스와 콤보왕 없음)\n");
        return 0;
    }
    printf("실패 rules:%s\n", why);
    const char *logs[] = { log, L "/rules_boat_server.log", NULL };
    scn_tail(12, logs);
    return 1;
}
