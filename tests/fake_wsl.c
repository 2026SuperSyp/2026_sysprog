/* 검사용 가짜 wsl.exe(tests/test_wslbt.c). 받은 명령을 적고, -e 뒤의 프로그램을 실제로 띄우지 않고 정해 둔 답을 낸다
 * (-d와 -u는 무시한다). ui/wslbt.c는 셸 없이 프로그램 하나씩을 넘긴다: modprobe 이름, systemctl start bluetooth,
 * service bluetooth start. 이 셋은 "> 프로그램 인자..."로 한 줄 더 적고 0으로 끝난다(진짜를 부르지 않는다).
 * 그 밖의 프로그램(sh 같은 것)은 적기만 하고 진짜 wsl.exe처럼 찾지 못했다고 하고 끝난다.
 *   FAKE_WSLBT_LOG  받은 명령을 한 줄씩 적을 파일(없으면 적지 않는다)
 *   FAKE_WSL_FAIL   빈칸으로 나눈 프로그램 이름들. 여기 든 프로그램은 진짜가 실패할 때처럼 표준 오류에 한 줄 찍고 1로 끝난다
 *   FAKE_HANG       받은 명령에 이 글자열이 들어 있으면 답하지 않고 멈춰 있다(기다림의 한도를 볼 때) */
#include "fake.h"

/* name이 FAKE_WSL_FAIL의 낱말 가운데 하나인가 */
static int should_fail(const char *name)
{
    const char *s = fake_env("FAKE_WSL_FAIL", "");
    size_t n = strlen(name);
    for (const char *p = s; (p = strstr(p, name)) != NULL; p += n)
        if ((p == s || p[-1] == ' ') && (p[n] == '\0' || p[n] == ' ')) return 1;
    return 0;
}

int main(int argc, char **argv)
{
    static char args[16384], line[16384];
    fake_join(argc, argv, args, sizeof args);
    fake_log("FAKE_WSLBT_LOG", "wsl", args);
    fake_hang(args, 10);
    int i = 1;
    while (i < argc) {
        if (strcmp(argv[i], "-d") == 0 || strcmp(argv[i], "-u") == 0) { i += 2; continue; }
        if (strcmp(argv[i], "-e") == 0) { i++; break; }
        fprintf(stderr, "wsl: unknown option %s\r\n", argv[i]);
        return 1;
    }
    if (i >= argc) return 0;
    const char *prog = argv[i];
    if (strcmp(prog, "modprobe") != 0 && strcmp(prog, "systemctl") != 0 && strcmp(prog, "service") != 0) {
        fprintf(stderr, "execvpe(%s) failed: No such file or directory\n", prog);
        return 1;
    }
    size_t k = (size_t)snprintf(line, sizeof line, ">");
    for (int j = i; j < argc && k + 1 < sizeof line; j++) k += (size_t)snprintf(line + k, sizeof line - k, " %s", argv[j]);
    if (k + 1 < sizeof line) line[k++] = '\n';
    fake_append(fake_env("FAKE_WSLBT_LOG", NULL), line, k);
    if (should_fail(prog)) {
        fprintf(stderr, "%s: fake failure\n", prog);
        return 1;
    }
    return 0;
}
