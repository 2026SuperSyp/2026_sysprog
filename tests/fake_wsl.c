/* 검사용 가짜 wsl.exe(tests/test_wslbt.c). 받은 명령을 적고 -e 뒤의 명령을 이 리눅스에서 돌린다(-d와 -u는 무시한다).
 * -e sh -c "명령" 으로 받은 셸 명령은 셸에 넘기지 않고 여기서 직접 푼다. ui/wslbt.c가 보내는 두 꼴만 안다:
 *   드라이버 올리기  "modprobe vhci_hcd; modprobe btusb; true"
 *   데몬 켜기        "n=0; while [ $n -lt 50 ] && ! ls '폴더' 2>/dev/null | grep -q ^hci; do sleep 0.1; n=$((n+1)); done;
 *                     systemctl start bluetooth 2>/dev/null || service bluetooth start"
 *                    (폴더에 hci로 시작하는 것이 생기기를 0.1초마다 50번까지 기다린다)
 * 명령은 ;로 나누고 ||는 앞의 것이 실패할 때만 뒤의 것을 돈다. 2>/dev/null 같은 출력 돌리기는 무시한다.
 * modprobe, systemctl, service는 진짜를 부르지 않고 "> 명령 인자..."로 적기만 한다(0으로 끝난 셈).
 * true는 0, 그 밖의 명령은 PATH에서 찾아 띄운다.
 *   FAKE_WSLBT_LOG  받은 명령을 한 줄씩 적을 파일(없으면 적지 않는다)
 *   FAKE_HANG       받은 명령에 이 글자열이 들어 있으면 답하지 않고 멈춰 있다(기다림의 한도를 볼 때) */
#include "fake.h"

#include <dirent.h>
#include <sys/wait.h>

/* 폴더에 hci로 시작하는 이름이 있는가(셸의 ls '폴더' | grep -q ^hci) */
static int has_hci(const char *dir)
{
    DIR *d = opendir(dir);
    if (!d) return 0;
    int found = 0;
    for (struct dirent *e; !found && (e = readdir(d));) found = strncmp(e->d_name, "hci", 3) == 0;
    closedir(d);
    return found;
}

/* 낱말들로 된 명령 하나를 돈다. 끝난 값 */
static int simple(char *s)
{
    char *av[64];
    int n = 0;
    for (char *w = strtok(s, " \t\n"); w && n < 63; w = strtok(NULL, " \t\n")) {
        if (strchr(w, '>')) continue;                    /* 2>/dev/null 같은 출력 돌리기 */
        av[n++] = w;
    }
    av[n] = NULL;
    if (n == 0 || strcmp(av[0], "true") == 0) return 0;
    if (strcmp(av[0], "false") == 0) return 1;
    if (strcmp(av[0], "modprobe") == 0 || strcmp(av[0], "systemctl") == 0 || strcmp(av[0], "service") == 0) {
        char line[4096];
        size_t k = (size_t)snprintf(line, sizeof line, ">");
        for (int i = 0; i < n && k + 1 < sizeof line; i++) k += (size_t)snprintf(line + k, sizeof line - k, " %s", av[i]);
        if (k + 1 < sizeof line) line[k++] = '\n';
        fake_append(fake_env("FAKE_WSLBT_LOG", NULL), line, k);
        return 0;
    }
    fflush(NULL);
    pid_t pid = fork();
    if (pid == 0) {
        execvp(av[0], av);
        fprintf(stderr, "sh: %s: not found\n", av[0]);
        _exit(127);
    }
    int st;
    if (pid < 0 || waitpid(pid, &st, 0) < 0) return 127;
    return WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
}

/* ;와 ||로 이은 명령들을 돈다. 마지막에 돈 명령의 끝난 값 */
static int list(char *s)
{
    int rc = 0;
    for (char *next; s; s = next) {
        next = strchr(s, ';');
        if (next) *next++ = '\0';
        for (char *alt = s, *or; alt; alt = or) {
            or = strstr(alt, "||");
            if (or) { *or = '\0'; or += 2; }
            rc = simple(alt);
            if (rc == 0) break;
        }
    }
    return rc;
}

/* 데몬 켜기의 기다림 꼴이면 기다리고 그 뒤의 명령 자리를 돌려준다. 아니면 NULL */
static char *wait_loop(char *s)
{
    static const char head[] = "n=0; while [ $n -lt ";
    static const char mid[] = " ] && ! ls '";
    static const char tail[] = "' 2>/dev/null | grep -q ^hci; do sleep 0.1; n=$((n+1)); done;";
    char dir[4096];
    if (strncmp(s, head, strlen(head)) != 0) return NULL;
    char *p = s + strlen(head);
    long tries = strtol(p, &p, 10);
    if (strncmp(p, mid, strlen(mid)) != 0) return NULL;
    p += strlen(mid);
    size_t k = 0;
    for (;;) {                                           /* 작은따옴표 안. 그 안의 작은따옴표는 '\'' */
        if (!*p) return NULL;
        if (strncmp(p, "'\\''", 4) == 0) { if (k + 1 < sizeof dir) dir[k++] = '\''; p += 4; continue; }
        if (*p == '\'') break;
        if (k + 1 < sizeof dir) dir[k++] = *p;
        p++;
    }
    dir[k] = '\0';
    if (strncmp(p, tail, strlen(tail)) != 0) return NULL;
    for (long n = 0; n < tries && !has_hci(dir); n++) fake_sleep_ms(100);
    return p + strlen(tail);
}

static int run_script(char *script)
{
    char *rest = strncmp(script, "n=0;", 4) == 0 ? wait_loop(script) : script;
    if (!rest) {
        fprintf(stderr, "fake_wsl: 모르는 셸 명령입니다: %s\n", script);
        return 2;
    }
    return list(rest);
}

int main(int argc, char **argv)
{
    static char args[16384], script[16384];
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
    if (i + 1 < argc && strcmp(argv[i], "sh") == 0 && strcmp(argv[i + 1], "-c") == 0) {
        snprintf(script, sizeof script, "%s", i + 2 < argc ? argv[i + 2] : "");
        return run_script(script);
    }
    execvp(argv[i], argv + i);
    fprintf(stderr, "exec: %s: not found\n", argv[i]);
    return 127;
}
