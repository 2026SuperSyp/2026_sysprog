/* 판정 화면이 정해진 시간(3초) 동안 떠 있는지 본다. 틱의 박자를 주기 타이머(SIGALRM)로 받는 보통 진행에서만
 * 드러나는 일이라, 다른 검사와 달리 --fast나 --tick-ms 없이 서버를 띄운다.
 *   build/dev/tests/scn_verdict [포트]      (기본 4694)
 * 미니게임은 2초(--ticks=40)만 하고, 봇이 적어 주는 "가장 짧았던 판정"(verdict=밀리초)이 2500 이상인지 본다.
 * 봇과 서버가 0으로 끝나야 한다(둘 다 60초 한도) */
#include "scn.h"

#include <regex.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define L SCN_LOGS

/* 봇 로그의 "BOT rounds=... verdict=N ..." 줄들에서 N을 꺼내 \n으로 잇는다(셸의 sed -n 's/...\(...\).../\1/p') */
static void verdict_ms(const char *path, char *out, size_t cap)
{
    regex_t re;
    regmatch_t m[2];
    size_t k = 0;
    out[0] = '\0';
    char *text = scn_read(path);
    if (!text) return;
    if (regcomp(&re, "^BOT rounds=.* verdict=\\([0-9-]*\\) .*", 0) == 0) {
        char *end = text + strlen(text);
        for (char *line = text, *next; line < end; line = next) {
            char *nl = strchr(line, '\n');
            if (nl) { *nl = '\0'; next = nl + 1; } else next = end;
            if (regexec(&re, line, 2, m, 0) != 0) continue;
            k += (size_t)snprintf(out + k, cap - k, "%s%.*s", k ? "\n" : "", (int)(m[1].rm_eo - m[1].rm_so), line + m[1].rm_so);
            if (k >= cap) break;
        }
        regfree(&re);
    }
    free(text);
}

/* 셸의 [ "$x" -ge n ] 처럼: x가 정수가 아니면 거짓 */
static int int_ge(const char *x, long n)
{
    char *end;
    if (!*x) return 0;
    long v = strtol(x, &end, 10);
    return *end == '\0' && v >= n;
}

int main(int argc, char **argv)
{
    scn_init();
    int port = scn_arg_int(argc, argv, 1, 4694);
    const char *b = scn_build();
    char server[256], client[256], p[32], rank[256], rank_opt[300], ms[256];
    snprintf(server, sizeof server, "%s/server", b);
    snprintf(client, sizeof client, "%s/client", b);
    snprintf(p, sizeof p, "--port=%d", port);
    scn_mkdir_p(L);
    snprintf(rank, sizeof rank, L "/verdict_ranking_%d.txt", port);
    snprintf(rank_opt, sizeof rank_opt, "--ranking=%s", rank);
    unlink(rank);

    const char *sv_cmd[] = { server, p, "--once", "--seed=1", "--order=example", "--rounds=1", "--ticks=40", "--boss=3", rank_opt, NULL };
    pid_t sv = scn_spawn(sv_cmd, L "/verdict_server.log", SCN_SAME, 60);
    scn_sleep_ms(500);
    const char *bot_cmd[] = { client, "--bot", p, "--name=BOT1", "--wait=1", NULL };
    int rb = scn_run(bot_cmd, L "/verdict_bot.log", SCN_SAME, 60);
    int rs = scn_wait(sv);

    verdict_ms(L "/verdict_bot.log", ms, sizeof ms);
    if (rb == 0 && rs == 0 && int_ge(*ms ? ms : "0", 2500)) {
        printf("통과 verdict (판정 화면 %sms)\n", ms);
        return 0;
    }
    printf("실패 verdict: 봇=%d 서버=%d 판정 화면=%sms (2500ms 이상이어야 한다)\n", rb, rs, *ms ? ms : "없음");
    const char *logs[] = { L "/verdict_server.log", L "/verdict_bot.log", NULL };
    scn_tail(5, logs);
    return 1;
}
