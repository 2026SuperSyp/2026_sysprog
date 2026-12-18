/* 스테이지 코드가 쓰면 안 되는 함수를 부르는지 본다. 스테이지를 빌드할 때 Makefile이 부른다.
 *   build/dev/stagecheck <스테이지 이름> <목적 파일 ...>
 * 스테이지는 같은 씨앗이면 같은 판이 되어야 하고(include/stage.h의 규칙 9), 시간은 틱으로만 센다.
 * 그래서 난수, 시계, 잠자기, 프로세스나 스레드나 소켓을 만드는 함수를 쓰지 못한다.
 * 목적 파일마다 nm -u(밖에서 가져다 쓰는 이름)를 띄워 그 출력을 파이프로 읽는다(tools/spawn.h).
 * 종료 코드: 0 괜찮음, 1 쓰면 안 되는 함수를 부름, 2 쓰는 법이 틀림 */
#include "spawn.h"

#include <libgen.h>
#include <sys/stat.h>

static const char *const BANNED[] = {
    "rand", "srand", "random", "srandom", "time", "clock_gettime", "gettimeofday",
    "sleep", "usleep", "nanosleep", "fork", "socket", "pthread_create",
};

static int banned(const char *name)
{
    for (size_t i = 0; i < sizeof BANNED / sizeof BANNED[0]; i++)
        if (strcmp(name, BANNED[i]) == 0) return 1;
    return 0;
}

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "쓰는 법: %s <스테이지 이름> <목적 파일 ...>\n", argv[0]); return 2; }
    int null = open("/dev/null", O_WRONLY);
    char bad[4096] = "";
    size_t used = 0;
    for (int i = 2; i < argc; i++) {
        struct stat st;
        if (stat(argv[i], &st) != 0 || !S_ISREG(st.st_mode)) continue;
        char *nm[] = { "nm", "-u", argv[i], NULL };
        int status;
        char *out = spawn_capture(nm, NULL, null, 0, &status);
        if (!out) continue;
        char path[1024];
        snprintf(path, sizeof path, "%s", argv[i]);
        char *base = basename(path);
        size_t blen = strlen(base);
        if (blen > 2 && strcmp(base + blen - 2, ".o") == 0) base[blen - 2] = '\0';
        char *save_line;
        for (char *line = strtok_r(out, "\n", &save_line); line; line = strtok_r(NULL, "\n", &save_line)) {
            char *last = NULL, *save;       /* 줄의 마지막 칸이 이름이다 */
            for (char *t = strtok_r(line, " \t", &save); t; t = strtok_r(NULL, " \t", &save)) last = t;
            if (last && banned(last) && used < sizeof bad)
                used += (size_t)snprintf(bad + used, sizeof bad - used, " %s.c:%s", base, last);
        }
        free(out);
    }
    if (!bad[0]) return 0;
    printf("stages/%s: 스테이지에서 쓰면 안 되는 함수를 부릅니다:%s\n", argv[1], bad);
    printf("  난수는 stage_rng_*(ctx->seed에서 씨앗을 만든다), 시간은 틱 수로 셉니다. 자세한 것은 include/stage.h의 규칙을 보세요.\n");
    return 1;
}
