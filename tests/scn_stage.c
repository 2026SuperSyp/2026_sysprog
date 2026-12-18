/* 스테이지 하나가 서버에서도 도는지 본다: 서버와 봇 접속자 2명이 그 스테이지로 2라운드를 하고 랭킹까지 간다.
 *   build/dev/tests/scn_stage <스테이지 이름> [포트] [뇌: fast|slow|real]      (make test-stage STAGE=이름 [BRAIN=real])
 * 보는 것: 봇과 서버가 정상 종료했는가(120초 한도), 무효가 된 라운드가 없는가, 이번에 스테이지 로그에 새로 붙은 줄에
 * 메모리 검사 오류와 경고가 없는가. 통과하면 그 판의 마지막 BRAIN 줄(wait_ms_sum 앞까지)도 찍는다.
 * make run / make bot 에서 도는 스테이지가 서버에서는 안 도는 경우(결과를 안 보냄, 너무 느림, 죽음)를 미리 잡는다 */
#include "scn.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define L SCN_LOGS

static char why[4096];

static void add(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void add(const char *fmt, ...)
{
    size_t n = strlen(why);
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(why + n, sizeof why - n, fmt, ap);
    va_end(ap);
}

/* 파일의 줄 수(줄바꿈의 수, wc -l). 없으면 0 */
static long count_lines(const char *path)
{
    FILE *f = fopen(path, "r");
    long n = 0;
    if (!f) return 0;
    for (int c; (c = fgetc(f)) != EOF;) n += c == '\n';
    fclose(f);
    return n;
}

/* 앞의 skip줄을 건너뛴 나머지(tail -n +skip+1). 끝의 줄바꿈은 뗀다. free 한다 */
static char *after_lines(const char *path, long skip)
{
    char *s = scn_read(path);
    char *p = s;
    for (long i = 0; i < skip && p && *p; i++) {
        char *nl = strchr(p, '\n');
        p = nl ? nl + 1 : p + strlen(p);
    }
    char *rest = strdup(p ? p : "");
    free(s);
    return rest;
}

int main(int argc, char **argv)
{
    scn_init();
    if (argc < 2 || !argv[1][0]) {
        printf("스테이지 이름을 주세요: make test-stage STAGE=<이름>\n");
        return 2;
    }
    const char *stage = argv[1];
    int port = scn_arg_int(argc, argv, 2, 4670);
    const char *brain = argc > 3 && argv[3][0] ? argv[3] : "fast";
    const char *b = scn_build();
    char server[256], client[256], stage_bin[512], p[32], order[300], brain_opt[64], log[512];
    snprintf(server, sizeof server, "%s/server", b);
    snprintf(client, sizeof client, "%s/client", b);
    snprintf(stage_bin, sizeof stage_bin, "%s/stage_%s", b, stage);
    if (access(stage_bin, X_OK) != 0) {
        printf("실패: %s 가 없습니다. 먼저 make all\n", stage_bin);
        return 1;
    }
    scn_mkdir_p(L);
    snprintf(log, sizeof log, L "/stage_%s.log", stage);
    long before = count_lines(log);                      /* 로그가 아직 없으면 0 */

    snprintf(p, sizeof p, "--port=%d", port);
    snprintf(order, sizeof order, "--order=%s", stage);
    snprintf(brain_opt, sizeof brain_opt, "--brain=%s", brain);
    const char *sv_cmd[] = { server, p, "--fast", "--once", "--seed=1", order, "--rounds=2", "--boss=0", brain_opt,
                             "--ranking=" L "/stage_test_ranking.txt", NULL };
    pid_t sv = scn_spawn(sv_cmd, L "/stage_test_server.log", SCN_SAME, 120);
    for (int i = 0; !scn_has(L "/stage_test_server.log", "기다립니다") && scn_alive(sv) && i < 300; i++) scn_sleep_ms(50);
    const char *b1_cmd[] = { client, "--bot", p, "--name=BOT1", "--wait=2", NULL };
    pid_t b1 = scn_spawn(b1_cmd, L "/stage_test_bot1.log", SCN_SAME, 120);
    scn_sleep_ms(200);
    const char *b2_cmd[] = { client, "--bot", p, "--name=BOT2", "--wait=2", NULL };
    pid_t b2 = scn_spawn(b2_cmd, L "/stage_test_bot2.log", SCN_SAME, 120);
    int r1 = scn_wait(b1), r2 = scn_wait(b2), rs = scn_wait(sv);

    char *added = after_lines(log, before);
    if (!(r1 == 0 && r2 == 0)) add(" 봇이 랭킹까지 가지 못함(%d,%d)", r1, r2);
    if (rs != 0) add(" 서버 종료값=%d", rs);
    if (scn_has(L "/stage_test_server.log", "무효")) {
        char *first = scn_lines(L "/stage_test_server.log", "무효", 1);
        add(" 무효가 된 라운드가 있음(%s)", first);
        free(first);
    }
    if (scn_text_count(added, "AddressSanitizer|LeakSanitizer|runtime error", 1) > 0) add(" 스테이지 로그에 메모리 검사 오류");
    int warn = scn_text_count(added, "^경고", 0);
    if (warn != 0) add(" 스테이지 경고 %d개", warn);

    int rc = 1;
    if (!why[0]) {
        char *bot = scn_read(L "/stage_test_bot1.log");
        printf("통과 %s (서버 + 봇 2명, 뇌 %s): %s\n", stage, brain, bot);
        free(bot);
        char *lines = scn_text_lines(added, "^BRAIN", 0, 0);
        char *last = strrchr(lines, '\n');
        last = last ? last + 1 : lines;
        if (*last) {
            char *cut = strstr(last, " wait_ms_sum");
            if (cut) *cut = '\0';
            printf("%s\n", last);
        }
        free(lines);
        rc = 0;
    } else {
        printf("실패 %s:%s\n", stage, why);
        printf("  로그: " L "/stage_test_server.log %s\n", log);
        const char *logs[] = { L "/stage_test_server.log", NULL };
        scn_tail(5, logs);
    }
    free(added);
    return rc;
}
