/* 서버와 봇 접속자 2명이 화면 없이 로비부터 랭킹까지 가는지 본다.
 *   build/dev/tests/scn_e2e [포트]      (기본 4699)
 * 다른 빌드를 보려면 SSP_BUILD=build/release 처럼 폴더를 준다(기본 build/dev).
 * 서버는 --fast(기다리지 않고 진행)와 --once(한 판 뒤 종료)로 띄운다. 라운드 뒤에 보스전(1페이즈 추격, 2페이즈 짧은
 * 3D 싸움 --boss=5)도 한다.
 * 보는 것: 봇 둘과 서버가 0으로 끝났는가(셋 다 90초 한도), 랭킹 파일에 봇(BOT1, BOT2)의 줄이 없는가,
 *          봇마다 빈 역대 순위(top=0)를 받고, 추격 판정에서 3D 싸움의 체력(2나 3)을 받고 3D 싸움을 했는가
 *          (chase_hp=, boss=1), 서버 로그에 추격 시작, 3D 싸움 시작, "보스전 끝"이 이 차례로 있는가 */
#include "scn.h"

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    scn_init();
    int port = scn_arg_int(argc, argv, 1, 4699);
    const char *b = scn_build();
    char server[256], client[256], p[32], rank[256], rank_opt[300];
    snprintf(server, sizeof server, "%s/server", b);
    snprintf(client, sizeof client, "%s/client", b);
    snprintf(p, sizeof p, "--port=%d", port);
    scn_mkdir_p(SCN_LOGS);
    snprintf(rank, sizeof rank, SCN_LOGS "/e2e_ranking_%d.txt", port);   /* 검사용 랭킹 파일. data/ranking.txt는 건드리지 않는다 */
    snprintf(rank_opt, sizeof rank_opt, "--ranking=%s", rank);
    unlink(rank);

    const char *sv_cmd[] = { server, p, "--fast", "--once", "--seed=1", "--order=example", "--rounds=2", "--boss=5", rank_opt, NULL };
    pid_t sv = scn_spawn(sv_cmd, SCN_LOGS "/e2e_server.log", SCN_SAME, 90);
    scn_sleep_ms(500);
    const char *b1_cmd[] = { client, "--bot", p, "--name=BOT1", "--wait=2", NULL };
    pid_t b1 = scn_spawn(b1_cmd, SCN_LOGS "/e2e_bot1.log", SCN_SAME, 90);
    scn_sleep_ms(200);
    const char *b2_cmd[] = { client, "--bot", p, "--name=BOT2", "--wait=2", NULL };
    pid_t b2 = scn_spawn(b2_cmd, SCN_LOGS "/e2e_bot2.log", SCN_SAME, 90);

    int r1 = scn_wait(b1), r2 = scn_wait(b2), rs = scn_wait(sv);

    /* 봇의 기록은 역대 랭킹 파일에 적지 않는다: 파일에 봇의 줄이 없고, 봇이 받은 역대 순위는 비어 있다(top=0) */
    int rk = 1;
    if (scn_count(rank, "^BOT1 ") <= 0 && scn_count(rank, "^BOT2 ") <= 0 &&      /* 파일이 없으면 -1 */
        scn_has(SCN_LOGS "/e2e_bot1.log", " chase_hp=[23] top=0 boss=1$") &&
        scn_has(SCN_LOGS "/e2e_bot2.log", " chase_hp=[23] top=0 boss=1$"))
        rk = 0;
    /* 2라운드 뒤에 보스전을 했어야 한다: 1페이즈 추격, 2페이즈 3D 싸움(5초 길이), 끝의 차례로 */
    int l_chase = scn_line_no(SCN_LOGS "/e2e_server.log", "보스전 1페이즈(초파리 추격) 시작");
    int l_fight = scn_line_no(SCN_LOGS "/e2e_server.log", "보스전 2페이즈(3D 싸움) 시작");
    int l_end = scn_line_no(SCN_LOGS "/e2e_server.log", "보스전 끝");
    if (!(l_chase && l_fight && l_end && l_chase < l_fight && l_fight < l_end)) {
        printf("실패 e2e: 보스전의 차례가 다름(추격 %d번째 줄, 3D 싸움 %d번째 줄, 끝 %d번째 줄)\n", l_chase, l_fight, l_end);
        rk = 1;
    }

    if (r1 == 0 && r2 == 0 && rs == 0 && rk == 0) {
        char *bot = scn_read(SCN_LOGS "/e2e_bot1.log");
        printf("통과 e2e (서버 + 봇 2명): %s\n", bot);
        free(bot);
        return 0;
    }
    printf("실패 e2e: 봇1=%d 봇2=%d 서버=%d 랭킹=%d\n", r1, r2, rs, rk);
    const char *logs[] = { SCN_LOGS "/e2e_server.log", SCN_LOGS "/e2e_bot1.log", SCN_LOGS "/e2e_bot2.log", rank, NULL };
    scn_tail(5, logs);
    return 1;
}
