/* 스테이지 하나를 화면 없이 여러 판 돌려서 검사한다(make bot STAGE=이름).
 *   build/dev/botcheck <스테이지 이름>
 * 같은 폴더의 스테이지 실행 파일(stage_이름)을 --bot으로 띄우고 표준 출력을 파이프로 읽는다(tools/spawn.h).
 * 스테이지의 표준 오류(경고)는 build/logs/bot_이름.log 에 모은다.
 * 통과 조건
 *   - 모든 판이 정상 종료한다(판마다 10초 제한)
 *   - 같은 씨앗으로 두 번 돌리면 결과가 같다
 *   - 경고가 없고, 초파리 칸의 그림이 참가자마다 같다
 *   - 그리기를 틱마다 0번, 2번 불러도 점수가 같다
 *   - 3명 판에서 각자의 점수가 혼자 돌린 판의 점수와 같다
 *     (협동 스테이지는 건너뛴다. 모두가 한 상태를 같이 움직이므로 다른 것이 맞다.
 *      stages/이름/config.ini에 "coop = 1"이 있으면 협동 스테이지다)
 * 종료 코드: 0 통과, 1 실패, 2 쓰는 법이 틀림 */
#include "spawn.h"

#include <ctype.h>
#include <sys/stat.h>

static char bin[4200], log_path[512];
static int log_fd = -1, fails;

static void say_fail(const char *what, const char *opt)
{
    printf("실패: %s (%s)\n", what, opt);
    fails++;
}

/* 스테이지를 한 판 돌린다. opt는 빈칸으로 나눈 옵션들. 표준 출력을 돌려준다(끝의 줄바꿈은 뗀다).
 * *ok에는 10초 안에 종료 코드 0으로 끝났는지 */
static char *run(const char *opt, int *ok)
{
    char copy[256], *argv[16];
    int argc = 0;
    snprintf(copy, sizeof copy, "%s", opt);
    argv[argc++] = bin;
    argv[argc++] = "--bot";
    char *save;
    for (char *t = strtok_r(copy, " ", &save); t && argc < 15; t = strtok_r(NULL, " ", &save)) argv[argc++] = t;
    argv[argc] = NULL;
    int status;
    char *out = spawn_capture(argv, NULL, log_fd, 10000, &status);
    if (!out) { out = strdup(""); status = 127; }
    if (!out) { fprintf(stderr, "메모리가 모자랍니다\n"); exit(1); }
    size_t n = strlen(out);
    while (n > 0 && out[n - 1] == '\n') out[--n] = '\0';
    *ok = status == 0;
    return out;
}

/* text에서 prefix로 시작하는 줄만 모은다(줄바꿈으로 잇는다). 다 쓰면 free */
static char *lines_with(const char *text, const char *prefix)
{
    size_t cap = strlen(text) + 1, n = 0, plen = strlen(prefix);
    char *out = malloc(cap);
    if (!out) { fprintf(stderr, "메모리가 모자랍니다\n"); exit(1); }
    for (const char *p = text; *p;) {
        const char *e = strchr(p, '\n');
        size_t len = e ? (size_t)(e - p) : strlen(p);
        if (len >= plen && strncmp(p, prefix, plen) == 0) {
            if (n) out[n++] = '\n';
            memcpy(out + n, p, len);
            n += len;
        }
        p += len + (e ? 1 : 0);
    }
    out[n] = '\0';
    return out;
}

/* "이름=값"들에서 값을 꺼낸다(빈칸이나 줄바꿈으로 나뉜 칸마다. 여럿이면 줄바꿈으로 잇는다). 다 쓰면 free */
static char *field(const char *text, const char *name)
{
    size_t cap = strlen(text) + 1, n = 0, nlen = strlen(name);
    char *out = malloc(cap);
    if (!out) { fprintf(stderr, "메모리가 모자랍니다\n"); exit(1); }
    for (const char *p = text; *p;) {
        size_t len = strcspn(p, " \n");
        if (len > nlen && strncmp(p, name, nlen) == 0 && p[nlen] == '=') {
            if (n) out[n++] = '\n';
            memcpy(out + n, p + nlen + 1, len - nlen - 1);
            n += len - nlen - 1;
        }
        p += len + (p[len] ? 1 : 0);
    }
    out[n] = '\0';
    return out;
}

static int field_is(const char *text, const char *name, const char *want)
{
    char *v = field(text, name);
    int same = strcmp(v, want) == 0;
    free(v);
    return same;
}

static int same_field(const char *a, const char *an, const char *b, const char *bn)
{
    char *x = field(a, an), *y = field(b, bn);
    int same = strcmp(x, y) == 0;
    free(x);
    free(y);
    return same;
}

/* config.ini에 "coop = 1"로 시작하는 줄이 있는가(앞뒤와 = 둘레의 빈칸은 괜찮다) */
static int is_coop(const char *stage)
{
    char path[512], line[512];
    snprintf(path, sizeof path, "stages/%s/config.ini", stage);
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    int coop = 0;
    while (!coop && fgets(line, sizeof line, f)) {
        const char *p = line;
        while (isspace((unsigned char)*p)) p++;
        if (strncmp(p, "coop", 4) != 0) continue;
        p += 4;
        while (isspace((unsigned char)*p)) p++;
        if (*p++ != '=') continue;
        while (isspace((unsigned char)*p)) p++;
        coop = *p == '1';
    }
    fclose(f);
    return coop;
}

int main(int argc, char **argv)
{
    if (argc != 2) { fprintf(stderr, "쓰는 법: %s <스테이지 이름>\n", argv[0]); return 2; }
    const char *stage = argv[1];
    ssize_t n = readlink("/proc/self/exe", bin, sizeof bin - 300);
    char *slash = n > 0 ? (bin[n] = '\0', strrchr(bin, '/')) : NULL;
    if (!slash) { fprintf(stderr, "이 실행 파일의 자리를 알 수 없습니다\n"); return 1; }
    snprintf(slash + 1, sizeof bin - (size_t)(slash + 1 - bin), "stage_%s", stage);

    mkdir("build", 0755);
    mkdir("build/logs", 0755);
    snprintf(log_path, sizeof log_path, "build/logs/bot_%s.log", stage);
    log_fd = open(log_path, O_WRONLY | O_CREAT | O_TRUNC | O_APPEND, 0644);
    if (log_fd < 0) { fprintf(stderr, "%s 를 열지 못했습니다: %s\n", log_path, strerror(errno)); return 1; }
    int coop = is_coop(stage);
    char last[1024] = "";

    static const char *const brains[] = { "fast", "slow" };
    for (int bi = 0; bi < 2; bi++) {
        for (int seed = 1; seed <= 6; seed++) {
            for (int np = 1; np <= 3; np++) {
                char opt[128], opt2[160], msg[1024];
                snprintf(opt, sizeof opt, "--seed=%d --players=%d --brain=%s", seed, np, brains[bi]);
                int ok;
                char *a = run(opt, &ok);
                if (!ok) { say_fail("비정상 종료", opt); free(a); continue; }
                char *b = run(opt, &ok);
                if (!ok) { say_fail("비정상 종료", opt); free(a); free(b); continue; }
                if (strcmp(a, b) != 0) say_fail("같은 씨앗인데 결과가 다릅니다", opt);

                char *res = lines_with(a, "RESULT"), *stats = lines_with(a, "STATS");
                if (!field_is(stats, "warnings", "0")) {
                    snprintf(msg, sizeof msg, "경고가 있습니다 (%s). %s 를 보세요", opt, log_path);
                    printf("실패: %s\n", msg);
                    fails++;
                }
                if (!field_is(stats, "fly_mismatch", "0")) say_fail("초파리 칸의 그림이 참가자마다 다릅니다", opt);

                for (int d = 0; d <= 2; d += 2) {
                    snprintf(opt2, sizeof opt2, "%s --draws=%d", opt, d);
                    char *out = run(opt2, &ok), *r = lines_with(out, "RESULT");
                    if (strcmp(r, res) != 0) {
                        snprintf(msg, sizeof msg, "그리기 횟수(%d)에 따라 점수가 달라집니다", d);
                        say_fail(msg, opt);
                    }
                    free(out);
                    free(r);
                }

                if (np == 3 && coop) {
                    snprintf(last, sizeof last, "%s / %s", res, stats);
                } else if (np == 3) {
                    for (int i = 0; i < 3; i++) {
                        snprintf(opt2, sizeof opt2, "--seed=%d --brain=%s --solo=%d", seed, brains[bi], i);
                        char *out = run(opt2, &ok), *solo = lines_with(out, "RESULT"),
                             *solo_stats = lines_with(out, "STATS"), pi[16];
                        snprintf(pi, sizeof pi, "p%d", i);
                        if (!same_field(solo, "p0", res, pi)) {
                            snprintf(msg, sizeof msg, "유저 %d의 점수가 혼자 돌린 판과 다릅니다. 유저별 상태가 섞였습니다", i);
                            say_fail(msg, opt);
                        }
                        /* 초파리 점수는 배율을 붙이기 전의 것으로 견준다. 모두 탈락해 빨리 감기를 시작한 뒤로는 초파리에
                         * 마지막 10초 배율을 붙이지 않으므로(core/late.h) 붙인 뒤의 점수는 인원에 따라 달라도 맞다 */
                        if (!same_field(solo_stats, "fly_raw", stats, "fly_raw"))
                            say_fail("초파리 점수가 인원에 따라 달라집니다", opt);
                        free(out);
                        free(solo);
                        free(solo_stats);
                    }
                    snprintf(last, sizeof last, "%s / %s", res, stats);
                }
                free(res);
                free(stats);
                free(a);
                free(b);
            }
        }
    }

    printf("마지막 3명 판: %s\n", last);
    if (coop) printf("협동 스테이지: 혼자 돌린 판과의 점수 비교는 건너뛰었습니다\n");
    if (fails == 0) {
        printf("통과: %s\n", stage);
        return 0;
    }
    printf("실패 %d건: %s. 로그: %s\n", fails, stage, log_path);
    return 1;
}
