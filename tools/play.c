/* 게임 창 열기 (make play)
 *
 * 게임은 240칸 x 67줄 이상의 터미널이 있어야 한다. 보통 크기의 창에서는 글자를 줄여야(Ctrl + -) 그 크기가 나온다.
 * WSL의 Windows Terminal에서는 이 프로그램이 그 일을 대신한다: 글자 크기를 맞춰 둔 프로필(tools/wt_profile.json의
 * "Super Syp Party HD")을 Windows Terminal에 넣고, 그 프로필로 전체 화면 창을 새로 열어 그 안에서 게임을 띄운다.
 *
 *   build/release/play [클라이언트에 줄 옵션...]     창을 열고 그 안에서 게임을 띄운다
 *   build/release/play --inside [옵션...]            (새 창 안에서 도는 쪽) 게임을 띄우고, 잘못 끝났으면 까닭이 보이게 기다린다
 *
 * 하는 일(셸을 거치지 않는다. 다른 프로그램은 fork와 execvp로 띄운다):
 *   1. WSL 안이고(환경 변수 WSL_DISTRO_NAME) PATH에 wt.exe가 있는지 본다. 아니면 지금 터미널에서 그냥 게임을 띄운다.
 *   2. wt.exe가 놓인 자리(...\AppData\Local\Microsoft\WindowsApps)에서 Windows Terminal의 조각 설정 폴더
 *      (...\AppData\Local\Microsoft\Windows Terminal\Fragments\SuperSypParty)를 알아내 프로필 파일을 넣는다.
 *      이미 같은 내용이면 쓰지 않는다. 임시 파일에 쓰고 rename으로 바꿔 끼워 반쯤 쓰인 파일이 남지 않게 한다.
 *   3. wt.exe -F -p "Super Syp Party HD" wsl.exe -d 배포판 --cd 지금폴더 -e 이프로그램 --inside ... 를 띄운다.
 *
 * 프로필을 방금 처음 넣었으면 이미 켜져 있던 Windows Terminal은 아직 그 프로필을 모를 수 있다. 그러면 기본 프로필로
 * 뜨고, 게임이 글자를 줄이라고 알려 준다. Windows Terminal을 한 번 껐다 켜면 그다음부터 맞는 크기로 뜬다. */
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "spawn.h"

#define PLAY_PROFILE "Super Syp Party HD"
#define PLAY_WT_TAIL "/Microsoft/WindowsApps/wt.exe"
#define PLAY_FRAG_DIR "/Microsoft/Windows Terminal/Fragments/SuperSypParty"

/* PATH(쌍점으로 나눈 폴더들)에서 실행할 수 있는 name을 찾아 그 경로를 out에 적는다. 찾았으면 1 */
static int play_find(const char *path_env, const char *name, char *out, size_t cap)
{
    if (!path_env) return 0;
    for (const char *p = path_env; *p;) {
        const char *e = strchr(p, ':');
        size_t n = e ? (size_t)(e - p) : strlen(p);
        if (n > 0 && n + strlen(name) + 2 <= cap) {
            snprintf(out, cap, "%.*s/%s", (int)n, p, name);
            if (access(out, X_OK) == 0) return 1;
        }
        if (!e) break;
        p = e + 1;
    }
    return 0;
}

/* wt.exe의 경로(.../AppData/Local/Microsoft/WindowsApps/wt.exe)에서 조각 설정 폴더를 알아낸다. 그 꼴이 아니면 0 */
static int play_fragment_dir(const char *wt, char *out, size_t cap)
{
    size_t n = strlen(wt), t = strlen(PLAY_WT_TAIL);
    if (n <= t || strcmp(wt + n - t, PLAY_WT_TAIL) != 0) return 0;
    if (n - t + strlen(PLAY_FRAG_DIR) + 1 > cap) return 0;
    snprintf(out, cap, "%.*s%s", (int)(n - t), wt, PLAY_FRAG_DIR);
    return 1;
}

/* 파일을 통째로 읽는다(끝에 0을 붙인다). 못 읽으면 NULL. 받은 쪽이 free한다 */
static char *play_read(const char *path, size_t *len)
{
    int fd = open(path, O_RDONLY);
    if (fd < 0) return NULL;
    struct stat sb;
    if (fstat(fd, &sb) != 0 || sb.st_size > (1 << 20)) { close(fd); return NULL; }
    char *buf = malloc((size_t)sb.st_size + 1);
    size_t got = 0;
    while (buf && got < (size_t)sb.st_size) {
        ssize_t r = read(fd, buf + got, (size_t)sb.st_size - got);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) break;
        got += (size_t)r;
    }
    close(fd);
    if (!buf || got != (size_t)sb.st_size) { free(buf); return NULL; }
    buf[got] = 0;
    *len = got;
    return buf;
}

/* 폴더를 위에서부터 차례로 만든다(이미 있으면 그대로). 다 됐으면 0 */
static int play_mkdirs(const char *dir)
{
    char buf[PATH_MAX];
    if (strlen(dir) >= sizeof buf) return -1;
    strcpy(buf, dir);
    for (char *p = buf + 1; ; p++) {
        if (*p != '/' && *p != 0) continue;
        char c = *p;
        *p = 0;
        if (mkdir(buf, 0755) != 0 && errno != EEXIST) return -1;
        if (c == 0) return 0;
        *p = c;
    }
}

/* 프로필 파일(src)을 조각 설정 폴더(dir)의 profile.json으로 넣는다.
 * 돌려주는 값: 0 이미 같은 내용이라 그대로 둠, 1 새로 썼음, -1 넣지 못함 */
static int play_install(const char *src, const char *dir)
{
    char dst[PATH_MAX], tmp[PATH_MAX];
    size_t n = 0, m = 0;
    char *want = play_read(src, &n);
    if (!want) return -1;
    if ((size_t)snprintf(dst, sizeof dst, "%s/profile.json", dir) >= sizeof dst ||
        (size_t)snprintf(tmp, sizeof tmp, "%s/profile.json.tmp", dir) >= sizeof tmp) { free(want); return -1; }
    char *have = play_read(dst, &m);
    int same = have && m == n && memcmp(have, want, n) == 0;
    free(have);
    if (same) { free(want); return 0; }
    int ok = play_mkdirs(dir) == 0;
    int fd = ok ? open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644) : -1;
    size_t put = 0;
    while (fd >= 0 && put < n) {
        ssize_t w = write(fd, want + put, n - put);
        if (w < 0 && errno == EINTR) continue;
        if (w <= 0) break;
        put += (size_t)w;
    }
    ok = fd >= 0 && put == n;
    if (fd >= 0 && close(fd) != 0) ok = 0;
    free(want);
    if (ok && rename(tmp, dst) != 0) ok = 0;
    if (!ok) unlink(tmp);
    return ok ? 1 : -1;
}

/* 새 창을 여는 명령을 만든다: wt.exe -F -p 프로필 wsl.exe -d 배포판 --cd 폴더 -e 이프로그램 --inside [옵션...] NULL.
 * 적은 칸 수를 돌려준다(끝의 NULL은 세지 않는다). 칸이 모자라면 -1 */
static int play_window_argv(char **out, int cap, const char *wt, const char *distro, const char *cwd, const char *self,
                            int argc, char **argv)
{
    const char *head[] = { wt, "-F", "-p", PLAY_PROFILE, "wsl.exe", "-d", distro, "--cd", cwd, "-e", self, "--inside" };
    int n = (int)(sizeof head / sizeof head[0]);
    if (n + argc + 1 > cap) return -1;
    for (int i = 0; i < n; i++) out[i] = (char *)head[i];
    for (int i = 0; i < argc; i++) out[n + i] = argv[i];
    out[n + argc] = NULL;
    return n + argc;
}

#ifndef PLAY_NO_MAIN
/* 이 실행 파일 옆의 name의 경로 */
static int beside(const char *self, const char *name, char *out, size_t cap)
{
    const char *slash = strrchr(self, '/');
    if (!slash) return 0;
    return (size_t)snprintf(out, cap, "%.*s/%s", (int)(slash - self), self, name) < cap;
}

/* 게임을 띄우고 끝나기를 기다린다. 잘못 끝났으면(접속이 끊김, 서버에 닿지 않음) 까닭이 보이는 채로 ENTER를 기다린다:
 * 새로 연 창은 프로그램이 끝나면 바로 닫혀서 읽을 수 없다 */
static int run_inside(const char *self, int argc, char **argv, int wait_on_error)
{
    char client[PATH_MAX], *av[64];
    if (!beside(self, "client", client, sizeof client) || argc + 2 > 64) return 127;
    av[0] = client;
    for (int i = 0; i < argc; i++) av[1 + i] = argv[i];
    av[1 + argc] = NULL;
    int st = spawn_wait(av);
    if (st != 0) {
        /* 게임이 화면을 되돌리지 못하고 죽었을 때: 마우스 보고와 대체 화면을 끄고 커서를 다시 보인다 */
        fputs("\033[?1003l\033[?1006l\033[?1004l\033[?25h\033[?1049l\033[0m", stdout);
        printf("\n게임이 끝났습니다(코드 %d).", st);
        if (st == 127) printf(" 먼저 make release 로 빌드해 주세요.");
        if (wait_on_error) {
            printf(" ENTER를 누르면 닫힙니다.\n");
            fflush(stdout);
            int c;
            while ((c = getchar()) != EOF && c != '\n') { }
        } else {
            printf("\n");
        }
    }
    return st;
}

int main(int argc, char **argv)
{
    char self[PATH_MAX], cwd[PATH_MAX], wt[PATH_MAX], frag[PATH_MAX];
    ssize_t n = readlink("/proc/self/exe", self, sizeof self - 1);
    if (n <= 0) { fprintf(stderr, "play: 내 경로를 알 수 없습니다\n"); return 1; }
    self[n] = 0;

    if (argc > 1 && strcmp(argv[1], "--inside") == 0) return run_inside(self, argc - 2, argv + 2, 1);

    const char *distro = getenv("WSL_DISTRO_NAME");
    if (!distro || !*distro || !play_find(getenv("PATH"), "wt.exe", wt, sizeof wt) || !getcwd(cwd, sizeof cwd)) {
        /* WSL이 아니거나 Windows Terminal이 없다. 지금 터미널에서 띄운다(창이 작으면 게임이 글자를 줄이라고 알려 준다) */
        return run_inside(self, argc - 1, argv + 1, 0);
    }
    if (play_fragment_dir(wt, frag, sizeof frag)) {
        int r = play_install("tools/wt_profile.json", frag);
        if (r == 1)
            printf("게임 창의 프로필을 Windows Terminal에 넣었습니다. 글자가 크게 뜨면 Windows Terminal을 한 번 껐다 켠 뒤 다시 make play 를 실행해 주세요.\n");
        else if (r < 0)
            printf("게임 창의 프로필을 넣지 못했습니다. 기본 프로필로 엽니다(글자가 크면 Ctrl + - 로 줄입니다).\n");
    }
    char *av[80];
    if (play_window_argv(av, 80, wt, distro, cwd, self, argc - 1, argv + 1) < 0) return 1;
    printf("새 창에서 게임을 엽니다.\n");
    int st = spawn_wait(av);
    if (st != 0) {
        printf("새 창을 열지 못했습니다(코드 %d). 지금 터미널에서 띄웁니다.\n", st);
        return run_inside(self, argc - 1, argv + 1, 0);
    }
    return 0;
}
#endif
