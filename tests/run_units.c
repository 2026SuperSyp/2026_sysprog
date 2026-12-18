/* 단위 검사 실행 파일들을 하나씩 돌리고 결과를 모은다.
 *   build/dev/tests/run_units build/dev/tests/test_a build/dev/tests/test_b ...
 * 검사마다 "통과 이름" 또는 "실패 이름" 한 줄, 끝에 "검사 N개 중 M개 통과". 하나라도 실패하면 1로 끝난다.
 * 검사는 표준 입출력을 그대로 물려받는다 */
#include <errno.h>
#include <libgen.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

/* 띄우고 기다린다. 0으로 끝났으면 1 */
static int passed(char *path)
{
    fflush(stdout);
    pid_t pid = fork();
    if (pid == 0) {
        char *argv[] = { path, NULL };
        execv(path, argv);
        fprintf(stderr, "%s: 실행하지 못했습니다: %s\n", path, strerror(errno));
        _exit(127);
    }
    int st;
    if (pid < 0) return 0;
    while (waitpid(pid, &st, 0) < 0)
        if (errno != EINTR) return 0;
    return WIFEXITED(st) && WEXITSTATUS(st) == 0;
}

int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    int pass = 0, fail = 0;
    for (int i = 1; i < argc; i++) {
        char name[4096];
        snprintf(name, sizeof name, "%s", argv[i]);
        int ok = passed(argv[i]);
        if (ok) pass++; else fail++;
        printf("%s %s\n", ok ? "통과" : "실패", basename(name));
    }
    printf("검사 %d개 중 %d개 통과\n", pass + fail, pass);
    return fail == 0 ? 0 : 1;
}
