/* 뇌가 뜨지 못할 때 규칙으로 움직이는 뇌(fast)로 바꿔 판을 이어 가는지 본다.
 *   build/dev/tests/scn_fallback [포트]      포트부터 5개를 쓴다(기본 4680~4684)
 * 검사
 *   e. 모르는 모델 이름이면 서버가 서지 않는다(0도 아니고 한도(124)도 아닌 값으로 끝나고 "모르는 뇌 모델"을 알린다)
 *   a. 진짜 뇌의 자료가 없는 폴더로 --brain=real: 서버가 fast로 바꿔 서고 한 판(2라운드)이 끝난다
 *   b. 같은 것을 --brain-strict로: 서버가 서지 않는다(바꾼다는 말도 없다)
 *   c. 진짜 뇌로 돌다가 자료를 지우고 뇌를 죽인다: 3번 실패한 뒤 fast로 바꾸고 판이 끝난다. 화면도 점 격자로 바뀐다
 *      (스테이지의 BRAIN 줄 map=이 처음 1, 끝 0)
 *   d. 자료는 그대로 두고 뇌를 한 번 죽인다: 같은 모델(real)로 다시 띄운다(fast로 바꾸지 않고 map=1)
 *   a, c, d는 서버가 끝난 뒤 뇌와 스테이지 프로세스, 공유 메모리가 남지 않았는지도 본다
 * c와 d는 data/brain.bin이 없으면 건너뛴다(make brain-data가 만든다).
 * 뇌의 자료 폴더는 환경 변수 SSP_BRAIN_DATA로 바꾼다(brain/brain_shm.h). 다른 빌드는 SSP_BUILD로 */
#include "scn.h"

#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define L SCN_LOGS
#define STAGE_LOG L "/stage_example.log"
#define SWITCH "규칙으로 움직이는 뇌(fast)로 바꿉니다"

static const char *b;
static char server[256], client[256], tmp[64] = "/tmp/tmp.XXXXXXXXXX";
static char *data_env;                   /* 처음의 SSP_BRAIN_DATA(되돌릴 때) */
static int fail;
static pid_t sv, b1, b2;
static int r1, r2, rs;

static void say(const char *word, const char *fmt, va_list ap)
{
    printf("%s fallback ", word);
    vprintf(fmt, ap);
    printf("\n");
}

static void ok(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void bad(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void ok(const char *fmt, ...)  { va_list ap; va_start(ap, fmt); say("통과", fmt, ap); va_end(ap); }
static void bad(const char *fmt, ...) { va_list ap; va_start(ap, fmt); say("실패", fmt, ap); va_end(ap); fail++; }

/* 뇌의 자료 폴더를 정한다(NULL이면 처음의 것으로 되돌린다). 그 뒤에 띄우는 프로세스가 물려받는다 */
static void brain_data(const char *dir)
{
    if (!dir) dir = data_env;
    if (dir) setenv("SSP_BRAIN_DATA", dir, 1);
    else unsetenv("SSP_BRAIN_DATA");
}

static void server_log(char *out, size_t cap, const char *name)
{
    snprintf(out, cap, L "/fallback_%s_server.log", name);
}

static void tail(int n, const char *name)
{
    char log[256];
    server_log(log, sizeof log, name);
    const char *logs[] = { log, NULL };
    scn_tail(n, logs);
}

/* 서버와 봇 2명을 띄운다. extra는 서버 옵션 하나(없으면 NULL) */
static void start_game(const char *name, int port, int rounds, const char *extra)
{
    char p[32], r[32], log[256];
    snprintf(p, sizeof p, "--port=%d", port);
    snprintf(r, sizeof r, "--rounds=%d", rounds);
    const char *sv_cmd[] = { server, "--ranking=" L "/fallback_ranking.txt", p, "--fast", "--once", "--seed=1", "--order=example",
                             r, "--boss=0", extra, NULL };
    server_log(log, sizeof log, name);
    sv = scn_spawn(sv_cmd, log, SCN_SAME, 0);
    /* 서버가 포트를 열 때까지 기다린다(뇌를 바꾸는 동안 늦어질 수 있다) */
    for (int i = 0; !scn_has(log, "기다립니다") && scn_alive(sv) && i < 300; i++) scn_sleep_ms(50);
    scn_sleep_ms(1200);                  /* 뜬 지 1초가 안 된 뇌를 죽이는 경우를 피한다 */
    const char *b1_cmd[] = { client, "--bot", p, "--name=BOT1", "--wait=2", NULL };
    snprintf(log, sizeof log, L "/fallback_%s_bot1.log", name);
    b1 = scn_spawn(b1_cmd, log, SCN_SAME, 60);
    scn_sleep_ms(200);
    const char *b2_cmd[] = { client, "--bot", p, "--name=BOT2", "--wait=2", NULL };
    snprintf(log, sizeof log, L "/fallback_%s_bot2.log", name);
    b2 = scn_spawn(b2_cmd, log, SCN_SAME, 60);
}

static void finish_game(void)
{
    r1 = scn_wait(b1);
    r2 = scn_wait(b2);
    rs = scn_end(sv, 5000);
}

static void wait_playing(void)
{
    for (int i = 0; i < 400; i++) {
        if (scn_child(sv, NULL, "stage_")) {
            scn_sleep_ms(250);
            return;
        }
        scn_sleep_ms(20);
    }
}

static pid_t brain_pid(void) { return scn_child(sv, "brain_proc", NULL); }

static const char *value(char *buf, const char *name, char which)
{
    scn_brain_value(STAGE_LOG, sv, name, which, buf, 32);
    return buf;
}

/* 서버가 끝난 뒤 이 서버의 공유 메모리 이름을 물려받은 프로세스(뇌, 스테이지)와 공유 메모리가 남지 않았는가 */
static int clean(void)
{
    for (int i = 0; scn_heirs(sv) != 0 && i < 40; i++) scn_sleep_ms(50);
    return scn_heirs(sv) == 0 && !scn_shm_left(sv);
}

static void remove_tmp(void)
{
    scn_rm_rf(tmp);
    free(data_env);
}

/* ---- e. 모르는 모델 -------------------------------------------------------------- */
static void case_e(int port)
{
    char p[32];
    snprintf(p, sizeof p, "--port=%d", port);
    const char *cmd[] = { server, "--ranking=" L "/fallback_ranking.txt", p, "--brain=bogus", NULL };
    int re = scn_run(cmd, L "/fallback_e_server.log", SCN_SAME, 20);
    if (re != 0 && re != 124 && scn_has(L "/fallback_e_server.log", "모르는 뇌 모델")) {
        ok("e 모르는 모델이면 서버가 서지 않는다 (종료 코드 %d)", re);
    } else {
        bad("e 종료 코드=%d", re);
        tail(3, "e");
    }
}

/* ---- a. 자료 없는 폴더로 real -> fast로 바꿔 판이 끝난다 ---------------------------- */
static void case_a(int port, const char *empty)
{
    char map[32];
    brain_data(empty);
    start_game("a", port, 2, "--brain=real");
    brain_data(NULL);
    finish_game();
    char *line = scn_lines(L "/fallback_a_server.log", SWITCH, 1);
    value(map, "map", 'l');
    if (r1 == 0 && r2 == 0 && rs == 0 && *line && strcmp(map, "0") == 0 && clean()) {
        ok("a 자료가 없어도 서버가 fast로 서고 판이 끝났다: %s", line);
    } else {
        bad("a 봇1=%d 봇2=%d 서버=%d 바꿈 줄=[%s] 마지막 뇌 지도=%s", r1, r2, rs, line, map);
        tail(5, "a");
    }
    free(line);
}

/* ---- b. 같은 것을 --brain-strict로 ------------------------------------------------ */
static void case_b(int port, const char *empty)
{
    char p[32];
    snprintf(p, sizeof p, "--port=%d", port);
    const char *cmd[] = { server, "--ranking=" L "/fallback_ranking.txt", p, "--brain=real", "--brain-strict", NULL };
    brain_data(empty);
    int rb = scn_run(cmd, L "/fallback_b_server.log", SCN_SAME, 30);
    brain_data(NULL);
    if (rb != 0 && rb != 124 && !scn_has(L "/fallback_b_server.log", SWITCH)) {
        ok("b --brain-strict이면 서버가 서지 않는다 (종료 코드 %d)", rb);
    } else {
        bad("b 종료 코드=%d", rb);
        tail(3, "b");
    }
}

/* ---- c. 진짜 뇌로 돌다가 자료를 지우고 죽인다 -------------------------------------- */
static void case_c(int port)
{
    static const char *const files[] = { "brain.bin", "brain_groups.txt", "brain_map.bin" };
    char real[128], cwd[4096], from[4400], to[256], map0[32], map[32];
    snprintf(real, sizeof real, "%s/real", tmp);
    mkdir(real, 0777);
    if (!getcwd(cwd, sizeof cwd)) cwd[0] = '\0';
    for (size_t i = 0; i < sizeof files / sizeof files[0]; i++) {
        snprintf(from, sizeof from, "data/%s", files[i]);
        if (!scn_exists(from)) continue;
        snprintf(from, sizeof from, "%s/data/%s", cwd, files[i]);
        snprintf(to, sizeof to, "%s/%s", real, files[i]);
        if (symlink(from, to) < 0) perror(to);
    }
    brain_data(real);
    start_game("c", port, 3, "--brain=real");
    brain_data(NULL);
    /* 첫 라운드는 진짜 뇌로 끝까지 돌게 두고(뇌 지도가 그려지는지 본다), 둘째 라운드 도중에 죽인다 */
    for (int i = 0; !*value(map0, "map", 'f') && i < 600; i++) scn_sleep_ms(50);
    wait_playing();
    pid_t old = brain_pid();
    for (size_t i = 0; i < sizeof files / sizeof files[0]; i++) {
        snprintf(to, sizeof to, "%s/%s", real, files[i]);
        unlink(to);
    }
    long t0 = scn_ms();
    if (old) kill(old, SIGKILL);
    for (int i = 0; !scn_has(L "/fallback_c_server.log", SWITCH) && i < 400; i++) scn_sleep_ms(50);
    long took = scn_ms() - t0;
    finish_game();
    char *line = scn_lines(L "/fallback_c_server.log", SWITCH, 1);
    value(map0, "map", 'f');
    value(map, "map", 'l');
    if (old && r1 == 0 && r2 == 0 && rs == 0 && *line && strcmp(map0, "1") == 0 && strcmp(map, "0") == 0 && clean()) {
        ok("c 자료를 지우고 죽이자 %ldms 뒤 fast로 바꿨고 판이 끝났다 (뇌 지도 처음 %s -> 끝 %s): %s", took, map0, map, line);
    } else {
        bad("c 봇1=%d 봇2=%d 서버=%d 바꿈 줄=[%s] 뇌 지도 처음=%s 끝=%s", r1, r2, rs, line, map0, map);
        tail(8, "c");
    }
    free(line);
}

/* ---- d. 자료는 그대로, 한 번 죽인다 ----------------------------------------------- */
static void case_d(int port)
{
    char map[32];
    start_game("d", port, 3, "--brain=real");
    wait_playing();
    pid_t old = brain_pid();
    if (old) kill(old, SIGKILL);
    finish_game();
    char *again = scn_lines(L "/fallback_d_server.log", "뇌를 다시 띄웠습니다.*모델 real", 1);
    value(map, "map", 'l');
    if (old && r1 == 0 && r2 == 0 && rs == 0 && *again && !scn_has(L "/fallback_d_server.log", SWITCH) &&
        strcmp(map, "1") == 0 && clean()) {
        ok("d 한 번 죽이면 같은 모델로 다시 띄운다: %s", again);
    } else {
        bad("d 봇1=%d 봇2=%d 서버=%d 다시 띄움=[%s] 마지막 뇌 지도=%s", r1, r2, rs, again, map);
        tail(5, "d");
    }
    free(again);
}

int main(int argc, char **argv)
{
    scn_init();
    int port = scn_arg_int(argc, argv, 1, 4680);
    b = scn_build();
    snprintf(server, sizeof server, "%s/server", b);
    snprintf(client, sizeof client, "%s/client", b);
    scn_mkdir_p(L);
    scn_truncate(STAGE_LOG);
    const char *d = getenv("SSP_BRAIN_DATA");
    data_env = d ? strdup(d) : NULL;
    if (!mkdtemp(tmp)) {
        perror("mkdtemp");
        return 1;
    }
    atexit(remove_tmp);

    char empty[128];
    snprintf(empty, sizeof empty, "%s/empty", tmp);
    case_e(port);
    mkdir(empty, 0777);
    case_a(port + 1, empty);
    case_b(port + 2, empty);
    struct stat st;
    if (stat("data/brain.bin", &st) != 0 || !S_ISREG(st.st_mode)) {
        printf("건너뜀 fallback c d (data/brain.bin 없음. make brain-data 뒤에 돈다)\n");
    } else {
        case_c(port + 3);
        case_d(port + 4);
    }

    if (fail == 0) {
        printf("통과 fallback 전부\n");
        return 0;
    }
    printf("실패 fallback %d건. 로그: " L "/fallback_*_server.log " L "/brain.log\n", fail);
    return 1;
}
