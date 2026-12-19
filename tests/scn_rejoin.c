/* 재접속: 게임 도중에 접속이 끊긴 사람이 세션 토큰을 대고 다시 들어오면 앉아 있던 자리를 돌려받는지 본다.
 *   build/dev/tests/scn_rejoin [포트]      포트부터 4개를 쓴다(기본 4760~4763)
 * 봇에 --drop-at=N 을 주면 화면을 N장 받았을 때 스스로 접속을 끊는다. 그 뒤 클라이언트의 재접속 코드가 다시 붙는다.
 *   a. 미니게임 도중에 끊겼다가 다시 붙는다: 같은 자리(me=1)로 랭킹까지 간다. 서버가 자리를 돌려주었다고 알린다.
 *      끊겼던 사람은 봇이라 역대 랭킹 파일에는 적히지 않는다
 *   b. 보스전 1페이즈(초파리 추격) 도중에 끊겼다가 다시 붙는다(미니게임 60장 + 추격 20장째): 같은 자리로 3D 싸움을 거쳐
 *      끝까지 간다. 서버가 자리를 돌려주었다고 알린다
 *   c. 서버가 기다려 주지 않으면(--rejoin-ms=0) 다시 들어와도 관전자다(me=-1). 남은 사람은 끝까지 간다
 *   d. 보스전 2페이즈(3D 싸움) 도중에 끊겼다가 다시 붙는다(미니게임 60장 + 추격 60장 + 3D 싸움 40장째): 쓰러진 것으로 치지
 *      않고 같은 자리로 끝까지 간다. 다시 붙은 것은 3D 싸움이 시작된 뒤다(서버 로그의 차례). 다시 붙은 사람도 서버가
 *      정한 같은 맵을 받는다
 * 경우마다: 남은 봇이 0으로 끝나고 보스전까지 했는가(boss=1), 끊겼던 봇이 0으로 끝나고 "다시 접속했습니다"를 남겼는가,
 * 그 봇의 자리(me=)가 기대한 것인가, 서버가 0으로 끝났는가. 서버와 봇은 60초 한도 */
#include "scn.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define L SCN_LOGS

static const char *b;
static char server_bin[256], client_bin[256];
static int port, fail, r1, r2, rs;

/* 이름, 서버 옵션(NULL로 끝난다), 끊는 때 */
static void run_case(const char *name, const char *const sopt[], int drop)
{
    char p[32], rank[256], rank_opt[300], log[256], d[32];
    snprintf(p, sizeof p, "--port=%d", port);
    snprintf(rank, sizeof rank, L "/rejoin_%s_ranking.txt", name);
    snprintf(rank_opt, sizeof rank_opt, "--ranking=%s", rank);
    unlink(rank);
    const char *cmd[24] = { server_bin, p, "--once", "--seed=1", "--order=example", rank_opt };
    int n = 6;
    for (int i = 0; sopt[i] && n < 23; i++) cmd[n++] = sopt[i];
    cmd[n] = NULL;
    snprintf(log, sizeof log, L "/rejoin_%s_server.log", name);
    pid_t sv = scn_spawn(cmd, log, SCN_SAME, 60);
    scn_sleep_ms(500);
    const char *stay[] = { client_bin, "--bot", p, "--name=STAY", "--wait=2", NULL };
    snprintf(log, sizeof log, L "/rejoin_%s_STAY.log", name);
    pid_t b1 = scn_spawn(stay, log, SCN_SAME, 60);
    scn_sleep_ms(200);
    snprintf(d, sizeof d, "--drop-at=%d", drop);
    const char *drop_cmd[] = { client_bin, "--bot", p, "--name=DROP", "--wait=2", d, NULL };
    snprintf(log, sizeof log, L "/rejoin_%s_DROP.log", name);
    pid_t b2 = scn_spawn(drop_cmd, log, SCN_SAME, 60);
    r1 = scn_wait(b1);
    r2 = scn_wait(b2);
    rs = scn_wait(sv);
    port++;
}

/* 이름, 기대하는 내 자리 */
static void check(const char *name, const char *me)
{
    char stay[256], drop[256], want[32], why[2048] = "";
    size_t n = 0;
    snprintf(stay, sizeof stay, L "/rejoin_%s_STAY.log", name);
    snprintf(drop, sizeof drop, L "/rejoin_%s_DROP.log", name);
    if (!(r1 == 0 && scn_has(stay, " boss=1$"))) n += (size_t)snprintf(why + n, sizeof why - n, " 남은 사람이 끝까지 가지 못함(%d)", r1);
    if (r2 != 0) n += (size_t)snprintf(why + n, sizeof why - n, " 끊겼던 봇이 끝까지 가지 못함(%d)", r2);
    if (!scn_has(drop, "다시 접속했습니다")) n += (size_t)snprintf(why + n, sizeof why - n, " 봇이 다시 붙지 못함");
    snprintf(want, sizeof want, " me=%s ", me);
    if (!scn_has(drop, want)) {
        char *got = scn_lines(drop, "^BOT rounds", 0);
        n += (size_t)snprintf(why + n, sizeof why - n, " 자리가 다름(기대 me=%s: %s)", me, got);
        free(got);
    }
    if (n >= sizeof why) n = sizeof why - 1;
    if (rs != 0) snprintf(why + n, sizeof why - n, " 서버 종료 코드 %d", rs);
    if (!why[0]) {
        printf("통과 rejoin %s\n", name);
    } else {
        char log[256];
        printf("실패 rejoin %s:%s\n", name, why);
        snprintf(log, sizeof log, L "/rejoin_%s_server.log", name);
        const char *logs[] = { log, NULL };
        scn_tail(4, logs);
        fail = 1;
    }
}

int main(int argc, char **argv)
{
    scn_init();
    port = scn_arg_int(argc, argv, 1, 4760);
    b = scn_build();
    snprintf(server_bin, sizeof server_bin, "%s/server", b);
    snprintf(client_bin, sizeof client_bin, "%s/client", b);
    scn_mkdir_p(L);

    const char *a_opt[] = { "--fast", "--rounds=2", "--boss=5", NULL };
    run_case("a", a_opt, 100);
    check("a", "1");
    if (!scn_has(L "/rejoin_a_server.log", "DROP 님이 다시 접속했습니다")) {
        printf("실패 rejoin a: 서버가 자리를 돌려주지 않음\n");
        fail = 1;
    }
    if (scn_count(L "/rejoin_a_ranking.txt", "^DROP ") > 0) {     /* 봇의 기록은 역대 랭킹 파일에 적지 않는다 */
        printf("실패 rejoin a: 랭킹 파일에 봇의 기록이 있음\n");
        fail = 1;
    }

    const char *b_opt[] = { "--tick-ms=10", "--ticks=60", "--rounds=1", "--boss=5", NULL };
    run_case("b", b_opt, 80);
    check("b", "1");
    if (!scn_has(L "/rejoin_b_server.log", "DROP 님이 다시 접속했습니다")) {
        printf("실패 rejoin b: 서버가 자리를 돌려주지 않음\n");
        fail = 1;
    }
    int chase_at = scn_line_no(L "/rejoin_b_server.log", "보스전 1페이즈(초파리 추격) 시작");
    int b_back = scn_line_no(L "/rejoin_b_server.log", "DROP 님이 다시 접속했습니다");
    int b_fight = scn_line_no(L "/rejoin_b_server.log", "보스전 2페이즈(3D 싸움) 시작");
    if (!(chase_at && b_back && b_fight && chase_at < b_back && b_back < b_fight)) {
        printf("실패 rejoin b: 추격 도중에 다시 붙지 않음(추격 %d번째 줄, 다시 붙음 %d번째 줄, 3D 싸움 %d번째 줄)\n",
               chase_at, b_back, b_fight);
        fail = 1;
    }

    const char *c_opt[] = { "--fast", "--rounds=2", "--boss=5", "--rejoin-ms=0", NULL };
    run_case("c", c_opt, 100);
    check("c", "-1");

    const char *d_opt[] = { "--tick-ms=10", "--ticks=60", "--rounds=1", "--boss=5", NULL };
    run_case("d", d_opt, 160);
    check("d", "1");
    int fight_at = scn_line_no(L "/rejoin_d_server.log", "보스전 2페이즈(3D 싸움) 시작");
    int back_at = scn_line_no(L "/rejoin_d_server.log", "DROP 님이 다시 접속했습니다");
    if (!(fight_at && back_at && fight_at < back_at)) {
        printf("실패 rejoin d: 3D 싸움 도중에 다시 붙지 않음(3D 싸움 %d번째 줄, 다시 붙음 %d번째 줄)\n", fight_at, back_at);
        fail = 1;
    }
    /* 다시 붙은 사람도 같은 맵: 서버가 정한 맵 번호를 두 봇이 받았고, 그 밖의 번호는 받지 않았다 */
    char *fl = scn_lines(L "/rejoin_d_server.log", "3D 싸움) 시작", 1), want_arena[48];
    const char *mp = fl ? strstr(fl, "맵 ") : NULL;
    snprintf(want_arena, sizeof want_arena, "^BOT arena=%d arenas=1$", mp ? atoi(mp + strlen("맵 ")) : -1);
    free(fl);
    if (!mp || !scn_has(L "/rejoin_d_DROP.log", want_arena) || !scn_has(L "/rejoin_d_STAY.log", want_arena)) {
        printf("실패 rejoin d: 다시 붙은 사람이 다른 맵을 받음(기대 %s)\n", want_arena);
        fail = 1;
    }

    if (fail == 0) printf("통과 rejoin 전부\n");
    return fail;
}
