/* 일시 정지: 접속한 사람이 한 명뿐일 때(봇은 세지 않는다) 그 사람이 P로 멈추고 계속한다(include/protocol.h의 PAUSE_*).
 *   build/dev/tests/scn_pause [포트]      포트부터 5개를 쓴다(기본 4790~4794)
 * 검사용 접속자(tests/fail_peer.c --mode=pause)가 사람 노릇을 한다.
 *   a. 혼자 미니게임 도중에 멈췄다가 계속한다: 멈출 수 있다고 받고, 멈춘 동안 화면이 오지 않고, 남은 시간이 그대로이고,
 *      계속한 뒤 첫 화면의 틱이 멈추기 전 마지막 틱의 바로 다음이다. 끝까지 간다
 *   b. 사람이 둘이면 멈출 수 없다: 멈출 수 있다는 표시를 받지 않고, P를 눌러도 멈추지 않는다
 *   c. 멈춘 동안 다른 사람이 들어오면(관전자) 저절로 계속한다
 *   d. 멈춘 사람이 그대로 나가면 저절로 계속하고, 남은 봇이 끝까지 간다
 *   e. 혼자 3D 싸움 도중에 멈췄다가 계속한다: 멈춘 동안 보스전 상태가 오지 않고 남은 시간이 그대로다
 * 서버와 접속자는 90초 한도 */
#include "scn.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define L SCN_LOGS

static const char *b;
static char server_bin[256], client_bin[256], peer_bin[256];
static int port, fail;

static pid_t server(const char *name, const char *const extra[])
{
    static char p[32], rank[256], rank_opt[300], log[256];
    snprintf(p, sizeof p, "--port=%d", port);
    snprintf(rank, sizeof rank, L "/pause_%s_ranking.txt", name);
    snprintf(rank_opt, sizeof rank_opt, "--ranking=%s", rank);
    unlink(rank);
    const char *cmd[24] = { server_bin, p, "--once", "--seed=1", "--order=example", rank_opt, "--tick-ms=20" };
    int n = 7;
    for (int i = 0; extra[i] && n < 23; i++) cmd[n++] = extra[i];
    cmd[n] = NULL;
    snprintf(log, sizeof log, L "/pause_%s_server.log", name);
    pid_t sv = scn_spawn(cmd, log, SCN_SAME, 90);
    scn_sleep_ms(500);
    return sv;
}

/* 검사용 접속자 하나. args는 --mode 뒤의 옵션들(NULL로 끝난다) */
static pid_t peer(const char *name, const char *who, const char *const args[])
{
    char p[32], nm[48], log[256];
    snprintf(p, sizeof p, "--port=%d", port);
    snprintf(nm, sizeof nm, "--name=%s", who);
    const char *cmd[24] = { peer_bin, p, nm, "--sec=90" };
    int n = 4;
    for (int i = 0; args[i] && n < 23; i++) cmd[n++] = args[i];
    cmd[n] = NULL;
    snprintf(log, sizeof log, L "/pause_%s_%s.log", name, who);
    return scn_spawn(cmd, log, SCN_SAME, 95);
}

/* PAUSE 줄에서 이름=값 */
static long val(const char *line, const char *key)
{
    char k[32];
    snprintf(k, sizeof k, " %s=", key);
    const char *at = line ? strstr(line, k) : NULL;
    return at ? strtol(at + strlen(k), NULL, 10) : -999;
}

static char *pause_line(const char *name, const char *who)
{
    char log[256];
    snprintf(log, sizeof log, L "/pause_%s_%s.log", name, who);
    return scn_lines(log, "^PAUSE ", 1);
}

static void result(const char *name, const char *why, const char *who)
{
    if (!why[0]) { printf("통과 pause %s\n", name); return; }
    char log[256], plog[256];
    printf("실패 pause %s:%s\n", name, why);
    snprintf(log, sizeof log, L "/pause_%s_server.log", name);
    snprintf(plog, sizeof plog, L "/pause_%s_%s.log", name, who);
    const char *logs[] = { log, plog, NULL };
    scn_tail(6, logs);
    fail = 1;
}

/* 멈췄다가 계속한 접속자의 PAUSE 줄을 본다. ticks: 미니게임이면 틱이 이어지는지도 본다 */
static void check_frozen(const char *line, int r, int ticks, char *why, size_t cap)
{
    size_t n = strlen(why);
    if (r != 0) n += (size_t)snprintf(why + n, cap - n, " 접속자가 끝까지 가지 못함(%d)", r);
    if (val(line, "can") != 1) n += (size_t)snprintf(why + n, cap - n, " 멈출 수 있다는 표시가 없음");
    if (val(line, "ack") != 1) n += (size_t)snprintf(why + n, cap - n, " 멈추지 않음");
    if (val(line, "auto") != 0) n += (size_t)snprintf(why + n, cap - n, " 누르지 않았는데 계속함");
    if (val(line, "paused_frames") != 0) n += (size_t)snprintf(why + n, cap - n, " 멈춘 동안 화면이 옴(%ld장)", val(line, "paused_frames"));
    if (val(line, "left_pause") <= 0 || val(line, "left_pause") != val(line, "left_resume"))
        n += (size_t)snprintf(why + n, cap - n, " 남은 시간이 달라짐(%ld -> %ld)", val(line, "left_pause"), val(line, "left_resume"));
    if (ticks && (val(line, "tick_before") < 0 || val(line, "tick_after") != val(line, "tick_before") + 1))
        n += (size_t)snprintf(why + n, cap - n, " 틱이 이어지지 않음(%ld -> %ld)", val(line, "tick_before"), val(line, "tick_after"));
    (void)n;
}

int main(int argc, char **argv)
{
    scn_init();
    port = scn_arg_int(argc, argv, 1, 4790);
    b = scn_build();
    snprintf(server_bin, sizeof server_bin, "%s/server", b);
    snprintf(client_bin, sizeof client_bin, "%s/client", b);
    snprintf(peer_bin, sizeof peer_bin, "%s/tests/fail_peer", b);
    scn_mkdir_p(L);
    if (scn_build_peer(peer_bin) != 0) { printf("실패 pause: 검사용 접속자를 빌드하지 못함\n"); return 1; }

    /* a. 혼자, 미니게임 */
    {
        const char *so[] = { "--rounds=1", "--boss=0", "--ticks=300", NULL };
        pid_t sv = server("a", so);
        const char *pa[] = { "--mode=pause", "--n=1", "--after=30", "--hold=1500", NULL };
        int r = scn_wait(peer("a", "SOLO", pa));
        scn_end(sv, 5000);
        char why[1024] = "", *line = pause_line("a", "SOLO");
        check_frozen(line, r, 1, why, sizeof why);
        if (!scn_has(L "/pause_a_server.log", "일시 정지했습니다")) strncat(why, " 서버 로그에 정지가 없음", sizeof why - strlen(why) - 1);
        free(line);
        result("a", why, "SOLO");
        port++;
    }

    /* b. 사람 둘: 멈출 수 없다 */
    {
        const char *so[] = { "--rounds=1", "--boss=0", "--ticks=300", NULL };
        pid_t sv = server("b", so);
        const char *pa[] = { "--mode=pause", "--n=2", "--after=30", "--hold=1500", NULL };
        pid_t p1 = peer("b", "ONE", pa);
        scn_sleep_ms(200);
        const char *pb[] = { "--mode=skip", "--after=0", "--until=RANK", NULL };
        pid_t p2 = peer("b", "TWO", pb);
        int r1 = scn_wait(p1), r2 = scn_wait(p2);
        scn_end(sv, 5000);
        char why[1024] = "", *line = pause_line("b", "ONE");
        size_t n = 0;
        if (r1 != 0 || r2 != 0) n += (size_t)snprintf(why + n, sizeof why - n, " 끝까지 가지 못함(%d, %d)", r1, r2);
        if (val(line, "can") != 0) n += (size_t)snprintf(why + n, sizeof why - n, " 둘인데 멈출 수 있다고 함");
        if (val(line, "ack") != 0) n += (size_t)snprintf(why + n, sizeof why - n, " 둘인데 멈춤");
        free(line);
        result("b", why, "ONE");
        port++;
    }

    /* c. 멈춘 동안 다른 사람이 들어오면 저절로 계속한다 */
    {
        const char *so[] = { "--rounds=1", "--boss=0", "--ticks=300", NULL };
        pid_t sv = server("c", so);
        const char *pa[] = { "--mode=pause", "--n=1", "--after=30", "--hold=0", NULL };
        pid_t p1 = peer("c", "SOLO", pa);
        pid_t p2 = 0;
        if (scn_wait_line(L "/pause_c_SOLO.log", "^PAUSED ", 60)) {
            scn_sleep_ms(500);
            const char *pw[] = { "--mode=watch", "--until=RANK", NULL };
            p2 = peer("c", "LATE", pw);
        }
        int r1 = scn_wait(p1);
        if (p2) scn_wait(p2);
        scn_end(sv, 5000);
        char why[1024] = "", *line = pause_line("c", "SOLO");
        size_t n = 0;
        if (!p2) n += (size_t)snprintf(why + n, sizeof why - n, " 멈추지 않음");
        if (r1 != 0) n += (size_t)snprintf(why + n, sizeof why - n, " 끝까지 가지 못함(%d)", r1);
        if (val(line, "ack") != 1 || val(line, "auto") != 1) n += (size_t)snprintf(why + n, sizeof why - n, " 들어왔는데 저절로 계속하지 않음");
        free(line);
        result("c", why, "SOLO");
        port++;
    }

    /* d. 멈춘 사람이 나가면 저절로 계속하고 봇이 끝까지 간다 */
    {
        const char *so[] = { "--rounds=1", "--boss=0", "--ticks=300", "--rejoin-ms=1000", NULL };
        pid_t sv = server("d", so);
        const char *pa[] = { "--mode=pause", "--n=2", "--after=30", "--quit-paused", NULL };
        pid_t p1 = peer("d", "SOLO", pa);
        scn_sleep_ms(200);
        char p[32];
        snprintf(p, sizeof p, "--port=%d", port);
        const char *bot[] = { client_bin, "--bot", p, "--name=BOT", "--wait=2", NULL };
        pid_t pb = scn_spawn(bot, L "/pause_d_BOT.log", SCN_SAME, 90);
        int r1 = scn_wait(p1), rb = scn_wait(pb);
        scn_end(sv, 5000);
        char why[1024] = "";
        size_t n = 0;
        if (r1 != 0 || !scn_has(L "/pause_d_SOLO.log", "^PAUSED ")) n += (size_t)snprintf(why + n, sizeof why - n, " 멈추지 않음(%d)", r1);
        if (rb != 0 || !scn_has(L "/pause_d_BOT.log", "^BOT rounds=1 ")) n += (size_t)snprintf(why + n, sizeof why - n, " 봇이 끝까지 가지 못함(%d)", rb);
        if (!scn_has(L "/pause_d_server.log", "일시 정지를 풀었습니다")) n += (size_t)snprintf(why + n, sizeof why - n, " 서버가 정지를 풀지 않음");
        result("d", why, "SOLO");
        port++;
    }

    /* e. 혼자, 3D 싸움 */
    {
        const char *so[] = { "--rounds=1", "--boss=6", "--chase=0", "--ticks=60", NULL };
        pid_t sv = server("e", so);
        const char *pa[] = { "--mode=pause", "--n=1", "--pause-in=BOSS", "--after=20", "--hold=1500", NULL };
        int r = scn_wait(peer("e", "SOLO", pa));
        scn_end(sv, 5000);
        char why[1024] = "", *line = pause_line("e", "SOLO");
        check_frozen(line, r, 0, why, sizeof why);
        free(line);
        result("e", why, "SOLO");
        port++;
    }

    if (fail == 0) printf("통과 pause 전부\n");
    return fail;
}
