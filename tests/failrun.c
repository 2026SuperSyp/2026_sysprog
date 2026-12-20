/* 고장 상황 검사(make test-fail). 서버와 클라이언트가 실패 상황을 견디는지 본다. 경우마다 한 줄(통과/실패)을 찍는다.
 *   build/dev/tests/failrun [첫 포트] [경우 번호 ...]
 * 첫 포트부터 12개를 쓴다(기본 4720~4731, 경우 c가 첫 포트 + c - 1). 번호를 주면 그 경우만 돌린다.
 * 경우들은 프로세스 하나씩으로 나뉘어 서로 다른 포트에서 동시에 돈다. FAIL_SERIAL=1이면 하나씩 돌린다.
 * 다른 빌드를 보려면 SSP_BUILD=build/release 처럼 준다(기본 build/dev).
 * 로그는 build/logs/fail/ 에 남는다. 스레드 검사용 실행 파일은 build/tsan/ 에 따로 만든다.
 * 먼저 make all 과 검사용 접속자(tests/fail_peer.c)를 빌드해 두어야 한다. make test-fail 이 둘 다 한다.
 * 셸을 거치지 않는다: 프로세스는 fork와 execv로 띄우고 출력은 dup2로 로그 파일에 받는다. 기다리기는 waitpid와 시계로,
 * 고장은 kill로 낸다. 프로세스 찾기, fd 수, 스레드 수, 메모리는 /proc에서 읽는다.
 *
 *   1  스테이지를 죽임(kill -9): 게임 중에 스테이지를 죽이면 그 라운드는 무효, 다음 라운드와 랭킹까지 간다. 봇과 관찰자가
 *      0으로 끝나는가, 판정이 2번인가, 스테이지가 물려받은 fd가 통로 2개뿐인가(소켓, eventfd가 없는가), 거두지 않은
 *      자식이 없는가, 판이 끝난 뒤 서버의 fd와 스레드 수가 아무도 없을 때로 돌아오는가
 *   2  스테이지가 멈춤: (가) SIGSTOP으로 멈추면 시간 초과로 처리하고 멈춘 스테이지를 없애는가
 *      (나) 메시지를 절반만 보내고 멈추는 스테이지(t_partial)에 게임 마스터가 막히지 않고 무효 처리하는가
 *   3  스테이지가 없거나 뜨자마자 죽음: (가) 실행 파일이 없으면 무효 4번 뒤 랭킹으로 가고 그 뒤에도 접속을 받는가
 *      (나) 뜨자마자 죽는 스테이지(t_crash)는 그 라운드만 무효이고 판정이 2번인가
 *      (다) 점수가 터무니없이 큰 스테이지(t_bigscore)의 누적 점수가 잘리고, 끝나지 않는 스테이지가 남지 않는가
 *   4  참가자 한 명이 도중에 나감(kill -9): 라운드는 이어지고(화면 45장 이상), 남은 사람은 이기고 나간 사람은 진다
 *   5  참가자가 모두 도중에 나감(kill -9): 관전자가 로비로 돌아오는 것을 보고, 스테이지가 남지 않고, 새 판이 2라운드로 돈다
 *   6  읽지 않는 접속자: 읽지 않는 참가자는 끊고, 쓰기가 막힌 채 잘못된 머리를 보낸 관전자의 자리는 바로 비며,
 *      다른 접속자는 제 속도로 화면을 받고(400장 이상, 간격 300ms 미만) 서버 메모리가 64MB 넘게 늘지 않는다
 *   7  잘못된 입력: 말 없는 접속, 틀린 버전, 큰 len, 쓰레기, 중간에 끊김 등 8가지가 모두 끊기고(말 없는 접속은
 *      2.5~5초에) 자리가 새지 않으며, 입력 폭주 중에도 판이 3라운드까지 가고 화면이 100장 이상, 폭주한 입력은
 *      6000개 이하로 막히고 다른 참가자의 입력은 거의 다 닿으며, 결과를 낸 라운드가 무효가 되지 않는다
 *   8  서버를 죽이고 다시 띄움(kill -9): 스테이지도 죽고, 같은 포트로 바로 다시 뜨고, 옛 접속자는 끊김을 알고,
 *      새 서버에서 한 판이 끝난다
 *   9  접속이 16개를 넘음: (가) 넘는 것만 거절하고 자리가 나면 다시 받는다 (나) fd 한도가 낮아 accept가 실패한 뒤에도
 *      받는다 (다) HELLO를 아주 느리게 보내는 접속 16개는 4초 안에 끊기고 그 뒤 접속이 들어온다
 *      (라) 접속 160개를 열고 닫은 뒤 서버의 fd, 스레드 수가 돌아오고 메모리가 16MB 넘게 늘지 않는다
 *  10  스레드 검사(ThreadSanitizer): 서버, 봇 2명, 가짜 터미널의 화면 클라이언트로 한 판. 경고가 0건이고 모두 0으로 끝나며
 *      화면 클라이언트가 게임 화면을 그린다(출력 100000바이트 이상)
 *  11  남은 시간 넘기기: (가) 모두 끝낸 판은 라운드마다 바로 빨리 감고 남은 초를 알리지 않는다 (나) 아무도 누르지 않으면
 *      3초 동안 남은 초(3, 2, 1)를 알린 뒤 빨리 감는다 (다) 두 사람 가운데 한 명만 누르면 3초 뒤에 (라) 둘 다 누르면
 *      바로 빨리 감는다 (마) 봇만 있으면 빨리 감지 않고 평소 길이로 끝난다. 게임 단계의 길이도 서로 견준다
 *  12  데몬으로 뜨기(server --daemon): (가) 로그 폴더가 없어도 만들어 뜨고, 부모는 데몬이 포트를 연 뒤에 0으로 끝난다
 *      (나) 포트가 쓰이는 중 (다) 같은 pid 파일로 이미 떠 있음 (라) 로그를 열 수 없음: 부모가 0이 아닌 값으로 끝나고
 *      까닭을 표준 오류에 찍고, 실패한 쪽의 pid 파일은 남지 않는다. SIGTERM으로 끝내면 pid 파일을 지운다
 *
 * 새는 것은 세 가지로 본다: 서버가 끝날 때 메모리 검사 도구가 남긴 것(서버, 봇, 클라이언트, 스테이지 로그),
 * 판이나 접속이 끝난 뒤 서버의 fd와 스레드 수(1번, 9번), 접속을 되풀이하는 동안 서버의 메모리(9번).
 * kill -9로 죽인 프로세스는 검사 도구가 아무것도 남기지 못한다(8번). */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <limits.h>
#include <poll.h>
#include <regex.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/personality.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#define L       "build/logs/fail"
#define T       "build/tsan"            /* 스레드 검사용 빌드(10번) */
#define NCASE   12
#define NONE    LONG_MIN                /* 로그에서 값을 찾지 못함(셸의 빈 값) */

static const char *B;                   /* 빌드 폴더. SSP_BUILD, 없으면 build/dev */
static char PEER[256];                  /* 검사용 접속자이자 가짜 스테이지(tests/fail_peer.c) */
static int BASE = 4720;

/* 가짜 스테이지: 서버가 B/stage_<이름>을 띄우므로 접속자를 그 이름으로 복사해 두고, 끝날 때 지운다 */
static const char *const FAKE_KINDS[] = { "crash", "partial", "win", "early", "bigscore", "count", "out", "down" };
#define NFAKE (int)(sizeof FAKE_KINDS / sizeof FAKE_KINDS[0])
static char FAKES[NFAKE][256];

/* ---- 경우 하나의 상태(경우마다 프로세스가 따로라서 전역에 둔다) ---------------------------- */
static int C, PORT;
static char PORTARG[32];                /* --port=N */
static pid_t SV;                        /* 서버 */
static pid_t B1, B2, W;                 /* join3이 넣은 봇 2명과 관찰자 */
static int BASE_FD, BASE_TH;
static char WHY[8192];                  /* 비어 있으면 통과 */
static int64_t T_CASE;
static const char *SERVER_BIN, *CLIENT_BIN;
static int NOASLR;                      /* 10번: 서버와 클라이언트를 주소 배치를 끄고 띄운다 */

/* ---- 시간 --------------------------------------------------------------------------- */
static int64_t now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static void nap(int ms)
{
    struct timespec t = { ms / 1000, (long)(ms % 1000) * 1000000L };
    while (nanosleep(&t, &t) != 0 && errno == EINTR) {}
}

/* ---- 문구 --------------------------------------------------------------------------- */
static void why(const char *fmt, ...)
{
    size_t n = strlen(WHY);
    if (n + 2 >= sizeof WHY) return;
    WHY[n++] = ' ';
    WHY[n] = 0;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(WHY + n, sizeof WHY - n, fmt, ap);
    va_end(ap);
}

/* 돌려 쓰는 작은 글자 칸. 한 문장 안에서 여러 번 불러도 겹치지 않게 16개를 돌린다 */
static char *slot(void)
{
    static char buf[16][1024];
    static int k;
    return buf[k++ & 15];
}

/* 이 경우의 로그 파일: build/logs/fail/c<경우>.<이름>.log */
static const char *lp(const char *name)
{
    char *s = slot();
    snprintf(s, 1024, L "/c%d.%s.log", C, name);
    return s;
}

/* 값을 글자로. 찾지 못한 값은 ? 로 */
static const char *q(long v)
{
    char *s = slot();
    if (v == NONE) snprintf(s, 1024, "?");
    else snprintf(s, 1024, "%ld", v);
    return s;
}

/* 값을 글자로. 찾지 못한 값은 빈 글자로(숫자 기록 파일용) */
static const char *e(long v)
{
    char *s = slot();
    if (v == NONE) s[0] = 0;
    else snprintf(s, 1024, "%ld", v);
    return s;
}

static long dflt(long v, long d) { return v == NONE ? d : v; }

/* ---- 로그 읽기(grep, sed 노릇) ------------------------------------------------------ */
/* 파일의 줄 가운데 확장 정규식 ere에 맞는 줄 수를 돌려준다. vals가 있으면 맞는 줄마다 group번째 묶음의 숫자를
 * 차례로 넣는다(묶음이 비었으면 넣지 않는다). 파일이 없으면 0 */
static int scan(const char *path, const char *ere, int group, long *vals, int max, int *nv)
{
    regex_t re;
    regmatch_t m[4];
    int n = 0;
    if (nv) *nv = 0;
    if (regcomp(&re, ere, REG_EXTENDED) != 0) {
        fprintf(stderr, "failrun: 정규식이 틀림: %s\n", ere);
        return 0;
    }
    FILE *f = fopen(path, "r");
    if (f) {
        char *line = NULL;
        size_t cap = 0;
        ssize_t len;
        while ((len = getline(&line, &cap, f)) >= 0) {
            if (len > 0 && line[len - 1] == '\n') line[len - 1] = 0;
            if (regexec(&re, line, 4, m, 0) != 0) continue;
            n++;
            if (vals && nv && *nv < max && group > 0 && m[group].rm_so >= 0 && m[group].rm_eo > m[group].rm_so) {
                char tmp[32];
                size_t k = (size_t)(m[group].rm_eo - m[group].rm_so);
                if (k > sizeof tmp - 1) k = sizeof tmp - 1;
                memcpy(tmp, line + m[group].rm_so, k);
                tmp[k] = 0;
                vals[(*nv)++] = strtol(tmp, NULL, 10);
            }
        }
        free(line);
        fclose(f);
    }
    regfree(&re);
    return n;
}

static int has(const char *path, const char *ere) { return scan(path, ere, 0, NULL, 0, NULL) > 0; }
static int count(const char *path, const char *ere) { return scan(path, ere, 0, NULL, 0, NULL); }

/* 맞는 줄들의 값 가운데 하나를 고른다. ONE은 값이 꼭 하나일 때만(셸에서 여러 줄이 나오면 숫자 비교가 깨지던 것과 같다) */
enum { ONE, FIRST, MAX, MIN };
static long pick(const char *path, const char *ere, int group, int how)
{
    long v[64];
    int nv;
    scan(path, ere, group, v, 64, &nv);
    if (nv == 0) return NONE;
    if (how == ONE) return nv == 1 ? v[0] : NONE;
    if (how == FIRST) return v[0];
    long r = v[0];
    for (int i = 1; i < nv; i++)
        if (how == MAX ? v[i] > r : v[i] < r) r = v[i];
    return r;
}

/* 글자 하나에 정규식이 맞는가. group이 있으면 그 묶음의 숫자를 돌려준다(없으면 NONE) */
static long field(const char *s, const char *ere, int group)
{
    regex_t re;
    regmatch_t m[4];
    long v = NONE;
    if (regcomp(&re, ere, REG_EXTENDED) != 0) return NONE;
    if (regexec(&re, s, 4, m, 0) == 0) {
        if (group == 0) v = 1;
        else if (m[group].rm_so >= 0 && m[group].rm_eo > m[group].rm_so) v = strtol(s + m[group].rm_so, NULL, 10);
    }
    regfree(&re);
    return v;
}

static int match(const char *s, const char *ere) { return field(s, ere, 0) != NONE; }

/* ere에 맞는 첫 줄을 buf에. 없으면 빈 글자 */
static void line_of(const char *path, const char *ere, char *buf, size_t n)
{
    buf[0] = 0;
    FILE *f = fopen(path, "r");
    if (!f) return;
    char *line = NULL;
    size_t cap = 0;
    ssize_t len;
    while ((len = getline(&line, &cap, f)) >= 0) {
        if (len > 0 && line[len - 1] == '\n') line[len - 1] = 0;
        if (match(line, ere)) { snprintf(buf, n, "%s", line); break; }
    }
    free(line);
    fclose(f);
}

/* 파일 내용 전부(끝의 줄바꿈은 뺀다), 첫 줄, 끝 줄. 메시지에 붙인다 */
static const char *text(const char *path)
{
    char *s = slot();
    s[0] = 0;
    int fd = open(path, O_RDONLY);
    if (fd < 0) return s;
    ssize_t r = read(fd, s, 1023);
    close(fd);
    if (r < 0) r = 0;
    s[r] = 0;
    while (r > 0 && s[r - 1] == '\n') s[--r] = 0;
    return s;
}

static const char *head1(const char *path)
{
    char *s = (char *)text(path), *nl = strchr(s, '\n');
    if (nl) *nl = 0;
    return s;
}

static const char *tail1(const char *path)
{
    char *s = slot();
    s[0] = 0;
    FILE *f = fopen(path, "r");
    if (!f) return s;
    char *line = NULL;
    size_t cap = 0;
    ssize_t len;
    while ((len = getline(&line, &cap, f)) >= 0) {
        if (len > 0 && line[len - 1] == '\n') line[len - 1] = 0;
        snprintf(s, 1024, "%s", line);
    }
    free(line);
    fclose(f);
    return s;
}

static long file_size(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 ? (long)st.st_size : 0;
}

/* 줄이 나올 때까지 기다린다. 0.05초마다 본다 */
static int wait_line(const char *path, const char *ere, int sec)
{
    for (int i = 0; i < sec * 20; i++) {
        if (has(path, ere)) return 1;
        nap(50);
    }
    return 0;
}

static void write_file(const char *path, const char *fmt, ...)
{
    FILE *f = fopen(path, "w");
    if (!f) return;
    va_list ap;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fclose(f);
}

/* ---- 프로세스 ----------------------------------------------------------------------- */
/* 띄운 프로세스를 build/logs/fail/pids에 적어 둔다. 끝날 때 여기 적힌 것만 정리한다(경우마다 프로세스가 달라 파일로 모은다) */
static void note_pid(pid_t p)
{
    char b[32];
    int n = snprintf(b, sizeof b, "%d\n", (int)p);
    int fd = open(L "/pids", O_WRONLY | O_APPEND | O_CREAT, 0644);
    if (fd < 0) return;
    if (write(fd, b, (size_t)n) < 0) {}
    close(fd);
}

static void no_aslr(void)
{
    /* 주소 배치가 무작위이면 스레드 검사 도구가 뜨지 못하는 커널이 있다. 되지 않으면 그냥 띄운다(setarch -R과 같다) */
    int cur = personality(0xffffffff);
    if (cur != -1) personality((unsigned long)cur | ADDR_NO_RANDOMIZE);
}

/* argv를 띄운다. 입력은 /dev/null, 출력과 오류는 out 파일로(append면 덧붙인다). nofile이 있으면 fd 한도를 그만큼으로 낮춘다 */
static pid_t spawn(const char *const argv[], const char *out, int append, int nofile, int noaslr)
{
    fflush(stdout);
    pid_t p = fork();
    if (p != 0) return p;
    int in = open("/dev/null", O_RDONLY);
    if (in >= 0 && in != 0) { dup2(in, 0); close(in); }
    int fd = open(out, O_WRONLY | O_CREAT | (append ? O_APPEND : O_TRUNC), 0644);
    if (fd >= 0) {
        dup2(fd, 1);
        dup2(fd, 2);
        if (fd > 2) close(fd);
    }
    if (nofile > 0) {
        struct rlimit r = { (rlim_t)nofile, (rlim_t)nofile };
        setrlimit(RLIMIT_NOFILE, &r);
    }
    if (noaslr) no_aslr();
    execvp(argv[0], (char *const *)argv);
    fprintf(stderr, "%s: %s\n", argv[0], strerror(errno));
    _exit(127);
}

/* 끝난 값: 정상 종료면 그 값, 신호로 죽었으면 128 + 신호(셸과 같다) */
static int code_of(int st)
{
    if (WIFEXITED(st)) return WEXITSTATUS(st);
    if (WIFSIGNALED(st)) return 128 + WTERMSIG(st);
    return 1;
}

/* 살아 있는가: /proc에 있고 좀비가 아니다. 내 자식이 아닌 프로세스(스테이지)에도 쓴다 */
static int alive(pid_t p)
{
    char path[64], line[256];
    struct stat st;
    snprintf(path, sizeof path, "/proc/%d", (int)p);
    if (p <= 0 || stat(path, &st) != 0) return 0;
    snprintf(path, sizeof path, "/proc/%d/status", (int)p);
    FILE *f = fopen(path, "r");
    if (!f) return 1;
    int z = 0;
    while (fgets(line, sizeof line, f))
        if (strncmp(line, "State:", 6) == 0) {
            const char *s = line + 6;
            while (*s == ' ' || *s == '\t') s++;
            z = *s == 'Z';
            break;
        }
    fclose(f);
    return !z;
}

/* 자식이 끝나기를 기다려 끝난 값을 돌려준다. 시간이 다 되면 죽이고 124 */
static int wait_exit(pid_t p, int sec)
{
    if (p <= 0) return 127;
    for (int i = 0;; i++) {
        int st;
        pid_t r = waitpid(p, &st, WNOHANG);
        if (r == p) return code_of(st);
        if (r < 0) {
            if (errno == EINTR) continue;
            return 127;
        }
        if (i >= sec * 20) {
            kill(p, SIGKILL);
            waitpid(p, &st, 0);
            return 124;
        }
        nap(50);
    }
}

/* 내 자식이 아닌 프로세스가 사라지기를 기다린다 */
static int wait_gone(pid_t p, int sec)
{
    for (int i = 0; alive(p); i++) {
        if (i >= sec * 20) return 0;
        nap(50);
    }
    return 1;
}

static void kill9(pid_t p) { if (p > 0) kill(p, SIGKILL); }
static void reap(pid_t p) { if (p > 0) waitpid(p, NULL, 0); }

/* /proc/<pid>/status의 한 칸(VmRSS:, Threads:). 없으면 -1 */
static long status_field(pid_t p, const char *key)
{
    char path[64], line[256];
    long v = -1;
    snprintf(path, sizeof path, "/proc/%d/status", (int)p);
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    size_t k = strlen(key);
    while (fgets(line, sizeof line, f))
        if (strncmp(line, key, k) == 0) { v = strtol(line + k, NULL, 10); break; }
    fclose(f);
    return v;
}

static long rss_kb(pid_t p)   { long v = status_field(p, "VmRSS:"); return v < 0 ? NONE : v; }
static int n_thread(pid_t p)  { return (int)status_field(p, "Threads:"); }

static int n_fd(pid_t p)
{
    char path[64];
    snprintf(path, sizeof path, "/proc/%d/fd", (int)p);
    DIR *d = opendir(path);
    if (!d) return 0;
    int n = 0;
    struct dirent *de;
    while ((de = readdir(d)))
        if (de->d_name[0] != '.') n++;
    closedir(d);
    return n;
}

/* /proc/<pid>/stat에서 상태 글자와 부모. 이름(괄호 안)에 빈칸이 있어도 되게 마지막 ')' 뒤를 읽는다 */
static int proc_stat(pid_t p, char *state, pid_t *ppid, char *comm, size_t ncomm)
{
    char path[64], buf[512];
    snprintf(path, sizeof path, "/proc/%d/stat", (int)p);
    int fd = open(path, O_RDONLY);
    if (fd < 0) return -1;
    ssize_t r = read(fd, buf, sizeof buf - 1);
    close(fd);
    if (r <= 0) return -1;
    buf[r] = 0;
    char *lp_ = strchr(buf, '('), *rp = strrchr(buf, ')');
    if (!lp_ || !rp) return -1;
    if (comm) snprintf(comm, ncomm, "%.*s", (int)(rp - lp_ - 1), lp_ + 1);
    int pp;
    if (sscanf(rp + 2, "%c %d", state, &pp) != 2) return -1;
    *ppid = pp;
    return 0;
}

/* 서버의 자식 가운데 스테이지만 고른다(뇌 프로세스도 서버의 자식이다). 명령줄에 stage_가 있는 것의 가장 작은 pid.
 * 명령줄이 비어 있으면(좀비) 이름으로 본다(pgrep -f와 같다) */
static pid_t stage_pid(void)
{
    DIR *d = opendir("/proc");
    if (!d) return 0;
    pid_t best = 0;
    struct dirent *de;
    while ((de = readdir(d))) {
        pid_t p = (pid_t)atoi(de->d_name);
        char state, comm[64], path[64], cmd[1024];
        pid_t pp;
        if (p <= 0 || proc_stat(p, &state, &pp, comm, sizeof comm) != 0 || pp != SV) continue;
        snprintf(path, sizeof path, "/proc/%d/cmdline", (int)p);
        int fd = open(path, O_RDONLY);
        ssize_t r = fd >= 0 ? read(fd, cmd, sizeof cmd - 1) : -1;
        if (fd >= 0) close(fd);
        if (r > 0) {
            for (ssize_t i = 0; i < r; i++) if (cmd[i] == 0) cmd[i] = ' ';
            cmd[r] = 0;
        } else {
            snprintf(cmd, sizeof cmd, "%s", comm);
        }
        if (strstr(cmd, "stage_") && (best == 0 || p < best)) best = p;
    }
    closedir(d);
    return best;
}

/* 서버의 자식 가운데 거두지 않은 것(좀비)의 수 */
static int zombies(void)
{
    DIR *d = opendir("/proc");
    if (!d) return 0;
    int n = 0;
    struct dirent *de;
    while ((de = readdir(d))) {
        pid_t p = (pid_t)atoi(de->d_name), pp;
        char state;
        if (p > 0 && proc_stat(p, &state, &pp, NULL, 0) == 0 && pp == SV && state == 'Z') n++;
    }
    closedir(d);
    return n;
}

/* ---- 띄우기 ------------------------------------------------------------------------- */
/* 서버를 띄우고 SV에 둔다. "포트 N에서 기다립니다"가 5초 안에 나오면 1. nofile이 있으면 fd 한도를 그만큼으로 낮춘다 */
static int server(int nofile, ...)
{
    char bin[256], sbin[256];
    const char *argv[40];
    int n = 0;
    snprintf(sbin, sizeof sbin, "%s/server", B);
    snprintf(bin, sizeof bin, "%s", SERVER_BIN ? SERVER_BIN : sbin);
    argv[n++] = bin;
    argv[n++] = PORTARG;
    argv[n++] = "--ranking=" L "/ranking.txt";
    argv[n++] = "--boss=0";
    argv[n++] = "--rejoin-ms=0";
    va_list ap;
    va_start(ap, nofile);
    const char *a;
    while ((a = va_arg(ap, const char *)) && n < 39) argv[n++] = a;
    va_end(ap);
    argv[n] = NULL;
    const char *log = lp("server");
    SV = spawn(argv, log, 1, nofile, NOASLR);
    note_pid(SV);
    char pat[64];
    snprintf(pat, sizeof pat, "포트 %d에서 기다립니다", PORT);
    return wait_line(log, pat, 5);
}

/* 봇을 띄운다: client --bot --port --name --wait. 로그는 c<경우>.<이름>.log */
static pid_t bot(const char *name, int wait)
{
    char cbin[256], nm[64], wt[32];
    snprintf(cbin, sizeof cbin, "%s/client", B);
    snprintf(nm, sizeof nm, "--name=%s", name);
    snprintf(wt, sizeof wt, "--wait=%d", wait);
    const char *argv[] = { CLIENT_BIN ? CLIENT_BIN : cbin, "--bot", PORTARG, nm, wt, NULL };
    pid_t p = spawn(argv, lp(name), 0, 0, NOASLR);
    note_pid(p);
    return p;
}

static pid_t peer_v(const char *name, int append, va_list ap)
{
    const char *argv[40];
    int n = 0;
    argv[n++] = PEER;
    argv[n++] = PORTARG;
    const char *a;
    while ((a = va_arg(ap, const char *)) && n < 39) argv[n++] = a;
    argv[n] = NULL;
    return spawn(argv, lp(name), append, 0, 0);
}

/* 검사용 접속자를 뒤에서 띄운다. 옵션은 NULL로 끝낸다 */
static pid_t peer(const char *name, ...)
{
    va_list ap;
    va_start(ap, name);
    pid_t p = peer_v(name, 0, ap);
    va_end(ap);
    note_pid(p);
    return p;
}

/* 검사용 접속자를 앞에서 돌리고 끝나기를 기다린다(셸에서 & 없이 부르던 것) */
static int peer_fg(const char *name, int append, ...)
{
    va_list ap;
    va_start(ap, append);
    pid_t p = peer_v(name, append, ap);
    va_end(ap);
    int st;
    if (p < 0 || waitpid(p, &st, 0) != p) return 127;
    return code_of(st);
}

/* 봇 2명과 관찰자 1명을 참가자로 넣는다. pid는 B1, B2, W에 둔다 */
static void join3(void)
{
    B1 = bot("BOT1", 3);
    nap(150);
    B2 = bot("BOT2", 3);
    nap(150);
    W = peer("watch", "--mode=watch", "--name=WATCH", "--sec=30", NULL);
}

static int copy_file(const char *src, const char *dst)
{
    struct stat st;
    int in = open(src, O_RDONLY);
    if (in < 0 || fstat(in, &st) != 0) { if (in >= 0) close(in); return -1; }
    int out = open(dst, O_WRONLY | O_CREAT | O_TRUNC, st.st_mode & 0777);
    if (out < 0) { close(in); return -1; }
    char buf[65536];
    ssize_t r;
    int ok = 0;
    while ((r = read(in, buf, sizeof buf)) > 0)
        if (write(out, buf, (size_t)r) != r) { ok = -1; break; }
    if (r < 0) ok = -1;
    close(in);
    if (close(out) != 0) ok = -1;
    return ok;
}

/* ---- 경우마다 쓰는 것 --------------------------------------------------------------- */
/* 서버의 fd 수와 스레드 수가 기준(BASE_FD, BASE_TH)으로 돌아오기를 기다린다. 끝난 접속과 라운드가
 * 남긴 것(닫지 않은 소켓이나 통로, 끝나지 않은 스레드)이 있으면 돌아오지 않는다. 2초 안에 돌아오지 않으면 WHY에 */
static void back_to_base(const char *desc)
{
    for (int i = 0; i < 40; i++) {
        int th = n_thread(SV);
        if (n_fd(SV) <= BASE_FD && th >= 0 && th <= BASE_TH) return;
        nap(50);
    }
    why("%s: 서버의 fd %d -> %d개, 스레드 %d -> %d개", desc, BASE_FD, n_fd(SV), BASE_TH, n_thread(SV));
}

/* 서버를 SIGTERM으로 끝내고, 깨끗이 끝났는지와 로그에 검사 도구의 오류가 없는지 본다.
 * 서버는 정상 종료하므로 그때 메모리 검사 도구가 풀지 않은 메모리를 찾아 로그에 남긴다.
 * 그 경우에 띄운 봇과 클라이언트의 로그(c<경우>.*.log)도 같이 본다 */
static void stop_server(void)
{
    if (alive(SV)) {
        kill(SV, SIGTERM);
        int r = wait_exit(SV, 5);
        if (r != 0) why("서버 종료값=%d", r);
    } else {
        why("서버가 죽어 있음");
    }
    char pat[64], bad[2048] = "";
    glob_t g;
    snprintf(pat, sizeof pat, L "/c%d.*.log", C);
    if (glob(pat, 0, NULL, &g) == 0) {
        for (size_t i = 0; i < g.gl_pathc; i++)
            if (has(g.gl_pathv[i], "AddressSanitizer|runtime error|LeakSanitizer")) {
                size_t k = strlen(bad);
                snprintf(bad + k, sizeof bad - k, "%s ", g.gl_pathv[i]);
            }
        globfree(&g);
    }
    if (bad[0]) why("로그에 검사 오류(%s)", bad);
}

static void begin(void)
{
    WHY[0] = 0;
    T_CASE = now_ms();
}

/* WHY가 비어 있으면 통과. 걸린 시간을 같이 적는다 */
static void report(const char *desc)
{
    int64_t ms = now_ms() - T_CASE;
    char path[64];
    snprintf(path, sizeof path, L "/c%d.result", C);
    if (!WHY[0]) write_file(path, "통과 %d %s (%lld.%lld초)\n", C, desc, (long long)(ms / 1000), (long long)(ms % 1000 / 100));
    else write_file(path, "실패 %d %s (%lld.%lld초):%s\n", C, desc, (long long)(ms / 1000), (long long)(ms % 1000 / 100), WHY);
}

static int all0(int a, int b, int c) { return a == 0 && b == 0 && c == 0; }

/* ---- 1. 스테이지를 죽임 ---------------------------------------------------------------- */
static void case_1(void)
{
    begin();
    if (!server(0, "--fast", "--seed=1", "--order=example", "--rounds=2", "--tick-ms=10", "--ticks=150", NULL))
        why("서버가 뜨지 않음");
    BASE_FD = n_fd(SV);                 /* 아무도 없을 때. 판이 끝나고 모두 나가면 여기로 돌아와야 한다 */
    BASE_TH = n_thread(SV);
    join3();
    int npipe = 0, nleak = 1;
    if (wait_line(lp("watch"), "PHASE PLAY round=1", 10)) {
        nap(200);
        pid_t st = stage_pid();
        /* 스테이지가 서버에게서 물려받는 것은 통로 2개뿐이어야 한다(소켓이나 eventfd가 보이면 샌 것이다) */
        npipe = nleak = 0;
        FILE *f = fopen(lp("stage_fd"), "w");
        char dir[64];
        snprintf(dir, sizeof dir, "/proc/%d/fd", (int)st);
        DIR *d = st > 0 ? opendir(dir) : NULL;
        struct dirent *de;
        while (d && (de = readdir(d))) {
            char path[384], to[256];
            if (de->d_name[0] == '.') continue;
            snprintf(path, sizeof path, "%s/%s", dir, de->d_name);
            ssize_t r = readlink(path, to, sizeof to - 1);
            to[r > 0 ? r : 0] = 0;
            if (f) fprintf(f, "%s -> %s\n", de->d_name, to);
            if (strstr(to, "pipe:")) npipe++;
            if (strstr(to, "socket:") || strstr(to, "eventfd")) nleak++;
        }
        if (d) closedir(d);
        if (f) fclose(f);
        kill9(st);
    } else {
        why("PLAY에 가지 못함");
    }
    int r1 = wait_exit(B1, 20), r2 = wait_exit(B2, 20), rw = wait_exit(W, 20);
    if (!all0(r1, r2, rw)) why("봇=%d,%d 관찰자=%d", r1, r2, rw);
    if (!has(lp("server"), "무효")) why("무효 처리가 없음");
    if (count(lp("watch"), "PHASE VERDICT") != 2) why("판정이 2번이 아님");
    if (!(npipe == 2 && nleak == 0)) why("스테이지 fd: 통로 %d개, 샌 것 %d개", npipe, nleak);
    nap(300);
    if (zombies() != 0) why("거두지 않은 자식이 있음");
    back_to_base("2라운드와 접속 3개가 끝난 뒤");
    stop_server();
    report("스테이지를 죽임(kill -9): 무효 뒤 다음 라운드, 랭킹까지 감");
}

/* ---- 2. 스테이지가 멈춤 ---------------------------------------------------------------- */
static void case_2(void)
{
    begin();
    /* (가) 게임 중에 SIGSTOP */
    if (!server(0, "--fast", "--seed=1", "--order=example", "--rounds=1", "--tick-ms=10", "--ticks=150", NULL))
        why("서버가 뜨지 않음");
    join3();
    pid_t st = 0;
    int played = 0;
    if (wait_line(lp("watch"), "PHASE PLAY round=1", 10)) {
        played = 1;
        nap(200);
        st = stage_pid();
        if (st > 0) kill(st, SIGSTOP);
    } else {
        why("PLAY에 가지 못함");
    }
    int r1 = wait_exit(B1, 20), r2 = wait_exit(B2, 20), rw = wait_exit(W, 20);
    if (!all0(r1, r2, rw)) why("(가) 봇=%d,%d 관찰자=%d", r1, r2, rw);
    if (!has(lp("server"), "답하지 않습니다")) why("(가) 시간 초과 처리가 없음");
    /* PLAY까지 갔는데 스테이지를 찾지 못했으면 멈춘 것을 확인할 수 없으므로 실패로 본다 */
    if ((played && st == 0) || !wait_gone(st, 2)) why("(가) 멈춘 스테이지가 남아 있음");
    stop_server();

    /* (나) 메시지를 절반만 보내고 멈추는 스테이지. 게임 마스터가 읽다가 막히면 안 된다 */
    rename(lp("server"), lp("server_a"));
    rename(lp("watch"), lp("watch_a"));
    if (!server(0, "--fast", "--seed=1", "--order=t_partial,example", "--rounds=2", "--tick-ms=10", "--ticks=40", NULL))
        why("서버가 뜨지 않음");
    join3();
    r1 = wait_exit(B1, 25); r2 = wait_exit(B2, 25); rw = wait_exit(W, 25);
    if (!all0(r1, r2, rw)) why("(나) 봇=%d,%d 관찰자=%d", r1, r2, rw);
    if (!has(lp("server"), "무효")) why("(나) 무효 처리가 없음");
    nap(300);
    if (stage_pid() != 0) why("(나) 스테이지가 남아 있음");
    stop_server();
    report("스테이지가 멈춤(SIGSTOP, 메시지 중간): 시간이 지나면 죽이고 이어 감");
}

/* ---- 3. 스테이지가 없거나 뜨자마자 죽음 ------------------------------------------------- */
static void case_3(void)
{
    begin();
    /* (가) 실행 파일이 없다: 무효가 4번 쌓이면 랭킹으로 가서 판을 끝낸다 */
    if (!server(0, "--fast", "--seed=1", "--order=nosuchstage", "--rounds=2", NULL)) why("서버가 뜨지 않음");
    join3();
    int rw = wait_exit(W, 15);
    wait_exit(B1, 15);
    wait_exit(B2, 15);
    if (rw != 0) why("(가) 랭킹에 가지 못함(%d)", rw);
    int n = count(lp("server"), "무효");
    if (n != 4) why("(가) 무효가 %d번(4번이어야 함)", n);
    nap(300);
    if (zombies() != 0) why("(가) 거두지 않은 자식이 있음");
    /* 랭킹 뒤에는 로비로 돌아와 접속을 계속 받는다 */
    peer_fg("fill", 0, "--mode=fill", "--n=1", "--sec=0.5", NULL);
    if (!has(lp("fill"), "welcomed=1")) why("(가) 그 뒤 접속을 받지 않음");
    stop_server();

    /* (나) 뜨자마자 죽는 스테이지가 섞여 있다: 그 라운드만 무효이고 판은 끝까지 간다 */
    rename(lp("server"), lp("server_a"));
    rename(lp("watch"), lp("watch_a"));
    if (!server(0, "--fast", "--seed=1", "--order=t_crash,example", "--rounds=2", NULL)) why("서버가 뜨지 않음");
    join3();
    int r1 = wait_exit(B1, 15), r2 = wait_exit(B2, 15);
    rw = wait_exit(W, 15);
    if (!all0(r1, r2, rw)) why("(나) 봇=%d,%d 관찰자=%d", r1, r2, rw);
    if (!has(lp("server"), "무효")) why("(나) 무효 처리가 없음");
    if (count(lp("watch"), "PHASE VERDICT") != 2) why("(나) 판정이 2번이 아님");
    stop_server();

    /* (다) 점수를 터무니없이 크게 보내고, 결과를 낸 뒤에도 끝나지 않는 스테이지:
     *      누적 점수가 넘쳐 서버가 죽으면 안 되고, 지난 라운드의 스테이지가 남아 있으면 안 된다 */
    rename(lp("server"), lp("server_b"));
    rename(lp("watch"), lp("watch_b"));
    if (!server(0, "--fast", "--seed=1", "--order=t_bigscore", "--rounds=3", NULL)) why("서버가 뜨지 않음");
    join3();
    r1 = wait_exit(B1, 15); r2 = wait_exit(B2, 15); rw = wait_exit(W, 15);
    if (!all0(r1, r2, rw)) why("(다) 봇=%d,%d 관찰자=%d", r1, r2, rw);
    if (!has(lp("BOT1"), "rounds=3 .*total=3000000")) why("(다) 점수가 잘리지 않음(%s)", text(lp("BOT1")));
    nap(300);
    if (stage_pid() != 0) why("(다) 끝나지 않은 스테이지가 남아 있음");
    stop_server();
    report("스테이지가 없거나, 뜨자마자 죽거나, 점수가 터무니없음: 무효 4번이면 랭킹으로 끝냄");
}

/* ---- 4. 참가자 한 명이 도중에 나감 ------------------------------------------------------ */
static void case_4(void)
{
    begin();
    /* 참가자가 늘 이기는 스테이지를 쓴다. 그래야 나간 사람의 패가 점수 때문이 아님을 알 수 있다 */
    if (!server(0, "--fast", "--seed=1", "--order=t_win", "--rounds=2", "--tick-ms=10", NULL)) why("서버가 뜨지 않음");
    join3();
    if (wait_line(lp("watch"), "PHASE PLAY round=1", 10)) {
        nap(200);
        kill9(B2);
    } else {
        why("PLAY에 가지 못함");
    }
    int r1 = wait_exit(B1, 20), rw = wait_exit(W, 20);
    reap(B2);
    if (!(r1 == 0 && rw == 0)) why("남은 봇=%d 관찰자=%d", r1, rw);
    char v1[4096];
    line_of(lp("watch"), "PHASE VERDICT round=1", v1, sizeof v1);
    if (!match(v1, "BOT1:seat=1:lives=3:pass=1")) why("남은 사람이 이긴 것으로 되지 않음");
    if (!match(v1, "BOT2:seat=0:lives=2:pass=0")) why("나간 사람이 진 것으로 되지 않음");
    long f = field(v1, ".* frames=([0-9]*).*", 1);
    if (dflt(f, 0) < 45) why("라운드가 이어지지 않음(화면 %ld장, 60장 중)", dflt(f, 0));
    if (!has(lp("watch"), "PHASE VERDICT round=2")) why("2라운드가 없음");
    if (!has(lp("watch"), "SEATS .*BOT2:seat=0")) why("게임 도중에 나간 것이 아님");
    stop_server();
    report("참가자 한 명이 도중에 나감: 라운드는 계속, 나간 사람은 패");
}

/* ---- 5. 참가자가 모두 도중에 나감 ------------------------------------------------------- */
static void case_5(void)
{
    begin();
    if (!server(0, "--fast", "--seed=1", "--order=example", "--rounds=2", "--tick-ms=10", "--ticks=80", NULL))
        why("서버가 뜨지 않음");
    join3();
    nap(150);
    /* 네 번째는 관전자다. 로비로 돌아오는 것을 보면 나간다 */
    pid_t sp = peer("spec", "--mode=watch", "--name=SPEC", "--until=LOBBY", "--sec=20", NULL);
    if (wait_line(lp("watch"), "PHASE PLAY round=1", 10)) {
        nap(200);
        kill9(B1);
        kill9(B2);
        kill9(W);
    } else {
        why("PLAY에 가지 못함");
    }
    int rs = wait_exit(sp, 10);
    reap(B1);
    reap(B2);
    reap(W);
    if (rs != 0) why("로비로 돌아오지 않음(%d)", rs);
    nap(300);
    if (stage_pid() != 0) why("스테이지가 남아 있음");
    /* 같은 서버에서 새 판 */
    rename(lp("watch"), lp("watch_a"));
    pid_t n1 = bot("NEW1", 2);
    nap(150);
    pid_t n2 = bot("NEW2", 2);
    int r1 = wait_exit(n1, 20), r2 = wait_exit(n2, 20);
    if (!(r1 == 0 && r2 == 0)) why("새 판의 봇=%d,%d", r1, r2);
    if (!has(lp("NEW1"), "rounds=2")) why("새 판이 2라운드가 아님");
    stop_server();
    report("참가자가 모두 도중에 나감: 로비로 돌아가고 새 판이 됨");
}

/* ---- 6. 읽지 않는 접속자 ---------------------------------------------------------------- */
static void case_6(void)
{
    begin();
    /* 메모리를 재려고, 검사 도구가 풀린 메모리를 붙들어 두는 양을 줄인다 */
    setenv("ASAN_OPTIONS", "quarantine_size_mb=4", 1);
    if (!server(0, "--fast", "--seed=1", "--order=example", "--rounds=1", "--tick-ms=10", "--ticks=1200", NULL))
        why("서버가 뜨지 않음");
    unsetenv("ASAN_OPTIONS");
    B1 = bot("BOT1", 3);
    nap(150);
    B2 = bot("BOT2", 3);
    nap(150);
    /* 읽지 않는 쪽은 서버가 끊어도 스스로는 알 수 없다. 그래서 끊었는지는 서버 쪽에서 본다:
     * 자리 표시(관찰자의 SEATS 줄)와, 16개를 더 열었을 때 받아 주는 수(빈 접속 자리 수)로 안다 */
    pid_t sl = peer("slow", "--mode=slow", "--name=SLOW", "--rcvbuf=4096", "--sec=14", NULL);
    nap(150);
    W = peer("watch", "--mode=watch", "--name=WATCH", "--sec=30", NULL);
    if (!wait_line(lp("watch"), "PHASE PLAY round=1", 10)) why("PLAY에 가지 못함");
    long rss0 = rss_kb(SV);
    /* 읽지 않다가 1.5초 뒤에 잘못된 머리를 보내는 관전자. 쓰기 스레드가 막혀 있어도 바로 자리가 비어야 한다 */
    pid_t sk = peer("stuck", "--mode=stuck", "--name=STUCK", "--rcvbuf=4096", "--after=1500", "--sec=12", NULL);
    nap(2100);
    /* 지금 남아 있어야 하는 접속은 봇 2, 읽지 않는 참가자, 관찰자로 4개다. 그러니 16개 중 12개가 받아져야 한다.
     * (읽지 않는 참가자가 그새 끊겼으면 13개다. 쓰기가 막힌 접속의 자리가 비지 않았으면 11개다.) */
    int want = has(lp("watch"), "SEATS .*SLOW:seat=0") ? 13 : 12;
    peer_fg("fill1", 0, "--mode=fill", "--n=16", "--sec=0.5", NULL);
    long w1 = pick(lp("fill1"), "^FILL welcomed=([0-9]*).*", 1, ONE);
    if (dflt(w1, 0) < want) why("쓰기가 막힌 접속의 자리가 비지 않음(%s, 기대 %d)", head1(lp("fill1")), want);
    /* 읽지 않는 참가자는 SEND_WAIT_MS(3초)쯤 뒤에 끊긴다 */
    if (!wait_line(lp("watch"), "SEATS .*SLOW:seat=0", 8)) why("읽지 않는 접속자를 끊지 않음");
    long rss1 = rss_kb(SV);
    peer_fg("fill2", 0, "--mode=fill", "--n=16", "--sec=0.5", NULL);
    if (!has(lp("fill2"), "welcomed=13 ")) why("끊은 뒤에도 자리가 비지 않음(%s)", head1(lp("fill2")));
    int r1 = wait_exit(B1, 20), r2 = wait_exit(B2, 20), rw = wait_exit(W, 20);
    kill9(sl);
    kill9(sk);
    reap(sl);
    reap(sk);
    if (!all0(r1, r2, rw)) why("봇=%d,%d 관찰자=%d", r1, r2, rw);
    char v[4096];
    line_of(lp("watch"), "PHASE VERDICT round=1", v, sizeof v);
    long f = field(v, ".* frames=([0-9]*).*", 1);
    long g = field(v, ".* gap=([0-9]*).*", 1);
    long t_play = pick(lp("watch"), "^PHASE PLAY round=1 ms=([0-9]*).*", 1, ONE);
    long t_drop = pick(lp("watch"), "^SEATS ms=([0-9]*).*SLOW:seat=0.*", 1, FIRST);
    /* 화면은 최신 것만 보내므로 받는 쪽이 바쁘면 몇 장은 건너뛴다. 그래서 장수는 넉넉하게 본다 */
    if (dflt(f, 0) < 400) why("다른 접속자가 받은 화면이 %ld장(500장 중)", dflt(f, 0));
    if (dflt(g, 9999) >= 300) why("화면 사이가 %sms까지 벌어짐", e(g));
    long grow = dflt(rss1, 0) - dflt(rss0, 0);
    if (grow >= 65536) why("서버 메모리가 %ldkB 늘어남", grow);
    write_file(L "/c6.numbers", "rss0=%skB rss1=%skB frames=%s gap=%sms drop_after_play_ms=%ld fill1=%s fill2=%s\n",
               e(rss0), e(rss1), e(f), e(g), dflt(t_drop, 0) - dflt(t_play, 0), head1(lp("fill1")), head1(lp("fill2")));
    stop_server();
    report("읽지 않는 접속자: 그 접속만 끊고 나머지는 제 속도로 받음");
}

/* ---- 7. 잘못된 입력 --------------------------------------------------------------------- */
static void case_7(void)
{
    begin();
    if (!server(0, "--fast", "--seed=1", "--order=example,t_early,t_count", "--rounds=3", "--tick-ms=10", "--ticks=150",
                "--idle-ms=3000", NULL))
        why("서버가 뜨지 않음");
    static const char *const modes[] = { "silent", "idle", "version", "hugelen", "garbage", "late", "half", "cut" };
    pid_t pids[8];
    for (int i = 0; i < 8; i++) {
        char m[32];
        snprintf(m, sizeof m, "--mode=%s", modes[i]);
        pids[i] = peer(modes[i], m, "--sec=8", NULL);
    }
    for (int i = 0; i < 8; i++) {
        int r = wait_exit(pids[i], 10);
        if (r != 0) why("%s=%d", modes[i], r);
    }
    /* 들어온 뒤 아무것도 보내지 않는 접속은 --idle-ms(여기서는 3초)쯤에 끊겨야 한다 */
    long im = pick(lp("idle"), "^BAD idle closed_ms=([0-9]*).*", 1, ONE);
    if (!(im != NONE && im >= 2500 && im <= 5000)) why("말 없는 접속을 %sms에 끊음(3000쯤이어야 한다)", q(im));
    /* 자리가 새지 않았는지: 16개가 모두 다시 받아져야 한다 */
    nap(200);
    peer_fg("fill", 0, "--mode=fill", "--n=16", "--sec=1", NULL);
    if (!has(lp("fill"), "welcomed=16 refused=0")) why("자리가 샘(%s)", head1(lp("fill")));

    /* 입력을 쉬지 않고 쏟아붓는 참가자, 20ms마다 키를 하나 누르는 참가자(probe), 봇이 한 판(3라운드)을 한다.
     * 판이 멈추면 안 된다. 2라운드는 결과를 내기 전에 읽는 쪽을 먼저 닫는 스테이지다. 그때 못 보낸 입력
     * 때문에 라운드가 무효가 되어서도 안 된다(결과가 이미 오고 있다).
     * 한 라운드는 참가자별로 받은 입력 수를 점수로 내는 스테이지(t_count, 제목 "FAKE count")다. 서버는 접속 하나의 입력을
     * 100ms에 256개까지만 넘긴다(core/server.c의 INPUT_WIN_*). 그래서
     *   - 폭주하는 참가자의 입력이 스테이지에 닿은 수는 1.5초 판에서 6000개를 넘지 않아야 하고
     *     (막는 것이 없으면 백만 개 가까이 닿는다)
     *   - 다른 참가자가 누른 키는 거의 다 닿아야 한다(판이 끝날 무렵의 몇 개만 빠질 수 있다) */
    nap(200);
    B1 = bot("BOT1", 3);
    nap(150);
    pid_t f1 = peer("flood1", "--mode=flood", "--name=FLOOD1", "--sec=20", NULL);
    nap(150);
    pid_t f2 = peer("probe", "--mode=probe", "--after=20", "--name=PROBE", "--sec=20", NULL);
    int r1 = wait_exit(B1, 21), rf1 = wait_exit(f1, 21), rf2 = wait_exit(f2, 21);
    if (!all0(r1, rf1, rf2)) why("입력 폭주: 봇=%d 폭주=%d probe=%d", r1, rf1, rf2);
    /* 화면 수는 example 라운드(150틱)에서 본다. 라운드 순서는 서버가 섞으므로 제목으로 찾는다. 접속자는 단계가 바뀔 때
     * 앞 단계에서 받은 화면 수를 찍는다. 초파리와 비겨 연장전(core/late.h)이 붙으면 본 라운드의 화면 수는 판정이 아니라
     * 연장전의 카운트다운(READY)으로 넘어갈 때 찍히므로, 그 라운드에서 진행을 끝낸 줄 가운데 가장 큰 값을 쓴다 */
    char re[160];
    long ex = pick(lp("probe"), "^PROBE round=([0-9]*) .* title=돌 피하기$", 1, ONE);
    snprintf(re, sizeof re, "^PHASE (READY|VERDICT) round=%ld .* frames=([0-9]*).*", dflt(ex, 0));
    long f = pick(lp("flood1"), re, 2, MAX);
    if (dflt(f, 0) < 100) why("입력 폭주 중 화면이 %ld장(150장 중)", dflt(f, 0));
    if (!has(lp("BOT1"), "rounds=3")) why("입력 폭주 판이 3라운드가 아님(%s)", text(lp("BOT1")));
    if (has(lp("server"), "무효")) why("결과를 낸 라운드가 무효가 됨");
    long cr = dflt(pick(lp("probe"), "^PROBE round=([0-9]*) .* title=FAKE count$", 1, ONE), 0);
    snprintf(re, sizeof re, "^PHASE VERDICT round=%ld .* FLOOD1:[^ ]*:score=([0-9]*).*", cr);
    long fl = pick(lp("probe"), re, 1, ONE);
    snprintf(re, sizeof re, "^PROBE round=%ld sent=([0-9]*) got=.*", cr);
    long ps = pick(lp("probe"), re, 1, ONE);
    snprintf(re, sizeof re, "^PROBE round=%ld sent=[0-9]* got=([0-9]*).*", cr);
    long pg = pick(lp("probe"), re, 1, ONE);
    if (!(dflt(fl, 999999) > 0 && dflt(fl, 999999) <= 6000)) why("폭주한 입력이 스테이지에 %s개 닿음(한도 6000)", q(fl));
    if (!(dflt(ps, 0) >= 50 && dflt(pg, 0) >= dflt(ps, 0) - 3)) why("다른 참가자의 입력이 빠짐(보낸 %s, 닿은 %s)", q(ps), q(pg));
    write_file(L "/c7.numbers", "flood_delivered=%s probe_sent=%s probe_got=%s / %s / %s\n",
               e(fl), e(ps), e(pg), tail1(lp("flood1")), text(lp("BOT1")));
    stop_server();
    report("잘못된 입력(버전, 큰 len, 쓰레기, 중간에 끊김, 말 없는 접속, 입력 폭주): 그 접속만 끊고 판은 이어 감");
}

/* ---- 8. 서버를 죽이고 다시 띄움 --------------------------------------------------------- */
static void case_8(void)
{
    begin();
    if (!server(0, "--fast", "--seed=1", "--order=example", "--rounds=2", "--tick-ms=10", "--ticks=300", NULL))
        why("서버가 뜨지 않음");
    join3();
    pid_t st = 0;
    if (wait_line(lp("watch"), "PHASE PLAY round=1", 10)) {
        nap(200);
        st = stage_pid();
        kill9(SV);
        reap(SV);
    } else {
        why("PLAY에 가지 못함");
    }
    /* 바로 같은 포트로 다시 띄운다 */
    rename(lp("server"), lp("server_a"));
    if (!server(0, "--fast", "--once", "--seed=1", "--order=example", "--rounds=1", NULL)) why("같은 포트로 다시 뜨지 않음");
    if (!(st > 0 && wait_gone(st, 2))) why("스테이지(%d)가 남아 있음", (int)st);
    int r1 = wait_exit(B1, 5), r2 = wait_exit(B2, 5), rw = wait_exit(W, 5);
    if (!(r1 != 0 && r2 != 0 && rw != 0)) why("옛 접속자가 끊김을 모름(%d,%d,%d)", r1, r2, rw);
    pid_t n1 = bot("NEW1", 2);
    nap(150);
    pid_t n2 = bot("NEW2", 2);
    r1 = wait_exit(n1, 20);
    r2 = wait_exit(n2, 20);
    int rs = wait_exit(SV, 10);
    if (!all0(r1, r2, rs)) why("새 서버의 판: 봇=%d,%d 서버=%d", r1, r2, rs);
    report("서버를 죽이고 다시 띄움: 스테이지도 죽고 같은 포트가 바로 열림");
}

/* ---- 9. 접속이 16개를 넘음 -------------------------------------------------------------- */
static void case_9(void)
{
    begin();
    if (!server(0, "--fast", "--seed=1", "--order=example", "--rounds=1", "--tick-ms=10", "--ticks=250", NULL))
        why("서버가 뜨지 않음");
    join3();
    if (!wait_line(lp("watch"), "PHASE PLAY round=1", 10)) why("PLAY에 가지 못함");
    /* 이미 3개가 있다. 20개를 더 열면 13개만 받아져야 한다 */
    peer_fg("fill", 0, "--mode=fill", "--n=20", "--sec=1.2", NULL);
    if (!has(lp("fill"), "welcomed=13 refused=7")) why("%s", head1(lp("fill")));
    if (!has(lp("fill"), "FILL_END alive=13 lost=0")) why("%s", tail1(lp("fill")));
    int r1 = wait_exit(B1, 20), r2 = wait_exit(B2, 20), rw = wait_exit(W, 20);
    if (!all0(r1, r2, rw)) why("봇=%d,%d 관찰자=%d", r1, r2, rw);
    char v[4096];
    line_of(lp("watch"), "PHASE VERDICT round=1", v, sizeof v);
    long f = field(v, ".* frames=([0-9]*).*", 1);
    if (dflt(f, 0) < 200) why("있던 접속자가 받은 화면이 %ld장(250장 중)", dflt(f, 0));
    /* 자리가 비면 다시 받는다 */
    nap(300);
    peer_fg("fill2", 0, "--mode=fill", "--n=16", "--sec=0.8", NULL);
    if (!has(lp("fill2"), "welcomed=16 refused=0")) why("뒤에 다시 받지 않음(%s)", head1(lp("fill2")));
    stop_server();

    /* (나) fd 한도가 낮아 accept가 실패해도, 자리가 나면 다시 받아야 한다 */
    rename(lp("server"), lp("server_a"));
    if (!server(16, "--fast", NULL)) why("서버가 뜨지 않음");
    peer_fg("fill3", 0, "--mode=fill", "--n=14", "--sec=1", NULL);
    nap(400);
    peer_fg("fill4", 0, "--mode=fill", "--n=1", "--sec=1", NULL);
    if (!has(lp("fill4"), "welcomed=1 ")) why("(나) fd가 모자랐던 뒤로 접속을 받지 않음");
    stop_server();

    /* (다) HELLO를 0.5초에 한 바이트씩 보내는 접속 16개가 자리를 다 채운다. HELLO 전체의 한도(3초) 뒤에는
     *      모두 끊겨야 하고, 그 뒤에 온 진짜 접속자는 들어와야 한다 */
    rename(lp("server"), lp("server_b"));
    setenv("ASAN_OPTIONS", "quarantine_size_mb=4", 1);  /* 메모리를 재려고 줄인다(6번과 같다) */
    if (!server(0, "--fast", NULL)) why("서버가 뜨지 않음");
    unsetenv("ASAN_OPTIONS");
    BASE_FD = n_fd(SV);
    BASE_TH = n_thread(SV);
    pid_t dr = peer("drip", "--mode=drip", "--n=16", "--after=500", "--sec=8", NULL);
    nap(500);
    peer_fg("fill5", 0, "--mode=fill", "--n=1", "--sec=0.3", NULL);
    if (!has(lp("fill5"), "refused=1")) why("(다) 느린 접속 16개가 자리를 채우지 못함(%s)", head1(lp("fill5")));
    int rd = wait_exit(dr, 9);
    long dm = pick(lp("drip"), "^DRIP n=16 closed=16 max_ms=([0-9]*).*", 1, ONE);
    if (!(rd == 0 && dm != NONE && dm <= 4000)) why("(다) 느린 HELLO가 자리를 오래 붙듦(%s)", head1(lp("drip")));
    peer_fg("fill6", 0, "--mode=fill", "--n=1", "--sec=0.3", NULL);
    if (!has(lp("fill6"), "welcomed=1 ")) why("(다) 느린 접속이 끊긴 뒤에 들어오지 못함(%s)", head1(lp("fill6")));

    /* (라) 접속을 열고 닫기를 되풀이해도 서버의 fd, 스레드, 메모리가 늘지 않는다 */
    static const char *const bad[] = { "--mode=version", "--mode=garbage", "--mode=half", "--mode=cut" };
    long rss_a = NONE;
    for (int k = 1; k <= 8; k++) {
        peer_fg("cycle", 0, "--mode=fill", "--n=16", "--sec=0.2", NULL);
        for (int i = 0; i < 4; i++) peer_fg("cycle", 1, bad[i], "--sec=2", NULL);
        if (k == 2) rss_a = rss_kb(SV);
    }
    back_to_base("(라) 접속 160개를 열고 닫은 뒤");
    long rss_b = rss_kb(SV);
    long grow = dflt(rss_b, 0) - dflt(rss_a, 0);
    if (grow >= 16384) why("(라) 접속을 되풀이하는 동안 서버 메모리가 %ldkB 늘어남", grow);
    write_file(L "/c9.numbers", "drip_max_ms=%s cycle_rss=%s->%skB fd=%d->%d threads=%d->%d\n",
               e(dm), e(rss_a), e(rss_b), BASE_FD, n_fd(SV), BASE_TH, n_thread(SV));
    stop_server();
    report("접속이 16개를 넘거나 fd가 모자라거나 HELLO가 느림: 넘는 것만 거절하고 느린 것은 3초 뒤 끊음");
}

/* ---- 10. 스레드 검사 -------------------------------------------------------------------- */
/* 화면을 그리는 클라이언트는 터미널이 있어야 하므로 가짜 터미널(pty)을 열어 그 안에서 띄운다(관전자로 들어간다).
 * 240x70 크기로 하고, 키와 마우스 입력을 조금 흘려 넣고, 판이 끝난 것을 보면 q를 눌러 나가게 한다.
 * 이 일을 하는 프로세스를 하나 따로 띄우고 그 pid를 돌려준다. 끝나는 값은 화면 클라이언트가 끝난 값이다.
 * 화면 클라이언트가 터미널에 쓴 것은 c10.human.log에 모은다 */
static pid_t human(void)
{
    fflush(stdout);
    pid_t h = fork();
    if (h != 0) {
        if (h > 0) note_pid(h);
        return h;
    }
    int out = open(lp("human"), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    int m = posix_openpt(O_RDWR | O_NOCTTY);
    if (out < 0 || m < 0 || grantpt(m) != 0 || unlockpt(m) != 0) _exit(1);
    char sname[128];
    if (ptsname_r(m, sname, sizeof sname) != 0) _exit(1);
    struct winsize ws = { .ws_row = 70, .ws_col = 240 };
    ioctl(m, TIOCSWINSZ, &ws);
    pid_t c = fork();
    if (c < 0) _exit(1);
    if (c == 0) {
        setsid();
        int s = open(sname, O_RDWR);   /* 세션의 첫 터미널이므로 제어 터미널이 된다 */
        if (s < 0) _exit(127);
        ioctl(s, TIOCSCTTY, 0);
        dup2(s, 0);
        dup2(s, 1);
        dup2(s, 2);
        if (s > 2) close(s);
        close(m);
        close(out);
        if (NOASLR) no_aslr();
        const char *argv[] = { T "/client", "--no-title", PORTARG, "--name=HUMAN", NULL };
        execv(argv[0], (char *const *)argv);
        _exit(127);
    }
    note_pid(c);
    /* 흘려 넣을 것: 0.7초 뒤 Tab, 0.5초 뒤 a와 위 화살표와 마우스 움직임, 0.5초 뒤 Tab,
     * 관찰자의 로그에 END가 보이면(60초까지 기다린다) 0.3초 뒤 q */
    int64_t t0 = now_ms(), next = t0 + 700, end_wait = 0;
    int step = 0, st = 0, done = 0;
    char buf[65536];
    for (;;) {
        int64_t now = now_ms();
        if (step == 0 && now >= next) { if (write(m, "\t", 1) < 0) {} step = 1; next = now + 500; }
        else if (step == 1 && now >= next) {
            static const char keys[] = "a\033[A\033[<35;120;30M";
            if (write(m, keys, sizeof keys - 1) < 0) {}
            step = 2;
            next = now + 500;
        } else if (step == 2 && now >= next) { if (write(m, "\t", 1) < 0) {} step = 3; end_wait = now + 60000; next = now; }
        else if (step == 3 && now >= next) {
            if (has(lp("watch"), "^END") || now >= end_wait) { step = 4; next = now + 300; }
            else next = now + 50;
        } else if (step == 4 && now >= next) { if (write(m, "q", 1) < 0) {} step = 5; }
        struct pollfd pf = { m, POLLIN, 0 };
        int r = poll(&pf, 1, 20);
        if (r > 0) {
            ssize_t n = read(m, buf, sizeof buf);
            if (n > 0) { if (write(out, buf, (size_t)n) < 0) {} continue; }
            if (n < 0 && errno == EINTR) continue;
            break;                      /* EIO: 터미널 쪽이 모두 닫혔다(클라이언트가 끝났다) */
        }
        if (!done && waitpid(c, &st, WNOHANG) == c) done = 1;
        if (done) {
            /* 남은 출력을 마저 읽고 끝낸다 */
            while (poll(&pf, 1, 0) > 0) {
                ssize_t n = read(m, buf, sizeof buf);
                if (n <= 0) break;
                if (write(out, buf, (size_t)n) < 0) {}
            }
            break;
        }
    }
    if (!done && waitpid(c, &st, 0) != c) _exit(1);
    close(out);
    close(m);
    _exit(code_of(st));
}

static void case_10(void)
{
    begin();
    const char *const mk[] = { "make", "B=" T, "LDFLAGS=-fsanitize=thread -pthread",
        "CFLAGS=-std=gnu11 -w -g -O1 -fno-omit-frame-pointer -fsanitize=thread -D_GNU_SOURCE -Iinclude -I. -MMD -MP -pthread",
        T "/server", T "/client", NULL };
    pid_t mp = spawn(mk, lp("build"), 0, 0, 0);
    int st;
    if (mp < 0 || waitpid(mp, &st, 0) != mp || code_of(st) != 0) {
        snprintf(WHY, sizeof WHY, " 빌드 실패(build/logs/fail/c10.build.log)");
        report("스레드 검사");
        return;
    }
    /* 서버는 자기 옆의 스테이지와 뇌를 띄운다. 여기서는 서버와 클라이언트의 스레드만 보므로 그 둘은 보통 빌드를 옆에 복사해 둔다 */
    char s1[256], s2[256];
    snprintf(s1, sizeof s1, "%s/stage_example", B);
    snprintf(s2, sizeof s2, "%s/brain_proc", B);
    if (copy_file(s1, T "/stage_example") != 0 || copy_file(s2, T "/brain_proc") != 0) {
        snprintf(WHY, sizeof WHY, " %s 에 스테이지와 뇌를 두지 못함", T);
        report("스레드 검사");
        return;
    }
    setenv("TSAN_OPTIONS", "exitcode=66 log_path=" L "/tsan", 1);
    /* 주소 배치가 무작위이면 이 검사 도구가 뜨지 못하는 커널이 있다. 그래서 끄고 띄운다(서버, 봇, 화면 클라이언트) */
    NOASLR = 1;
    SERVER_BIN = T "/server";
    if (!server(0, "--fast", "--seed=1", "--order=example", "--rounds=2", "--tick-ms=10", "--ticks=150", NULL))
        why("서버가 뜨지 않음");
    CLIENT_BIN = T "/client";
    join3();
    if (!wait_line(lp("watch"), "PHASE CARD round=1", 15)) why("판이 시작되지 않음");
    pid_t h = human();
    /* 화면 클라이언트가 들어와 그리기 시작할 때까지 기다린다(아래에서 접속 자리를 다 채우기 전에) */
    for (int i = 0; i < 300 && file_size(lp("human")) < 20000; i++) nap(50);
    /* 게임 중에 들어왔다 나가는 접속, 거절되는 접속, 잘못된 접속도 같이 겪게 한다 */
    pid_t sp = peer("spec", "--mode=watch", "--name=SPEC", "--sec=30", NULL);
    peer_fg("fill", 0, "--mode=fill", "--n=20", "--sec=0.5", NULL);
    peer_fg("version", 0, "--mode=version", NULL);
    peer_fg("cut", 0, "--mode=cut", NULL);
    kill9(sp);
    reap(sp);
    int r1 = wait_exit(B1, 60), r2 = wait_exit(B2, 60), rw = wait_exit(W, 60);
    int rc = wait_exit(h, 30);
    long hb = file_size(lp("human"));
    if (rc != 0) why("화면 클라이언트=%d", rc);
    if (hb < 100000) why("화면 클라이언트가 게임 화면을 그리지 못함(출력 %ld바이트)", hb);
    /* 서버는 SIGTERM으로 끝낸다. 경고가 있었으면 끝나는 값이 66이다 */
    if (SV > 0) kill(SV, SIGTERM);
    int rs = wait_exit(SV, 30);
    unsetenv("TSAN_OPTIONS");
    CLIENT_BIN = SERVER_BIN = NULL;
    NOASLR = 0;
    if (!(all0(r1, r2, rw) && rs == 0)) why("봇=%d,%d 관찰자=%d 서버=%d", r1, r2, rw, rs);
    int n = 0;
    glob_t g;
    if (glob(L "/tsan.*", 0, NULL, &g) == 0) {
        for (size_t i = 0; i < g.gl_pathc; i++) n += count(g.gl_pathv[i], "WARNING: ThreadSanitizer");
        globfree(&g);
    }
    if (n != 0) why("경고 %d건(build/logs/fail/tsan.*)", n);
    write_file(L "/c10.numbers", "tsan 경고=%d 화면 클라이언트 종료값=%d 출력=%ld바이트\n", n, rc, hb);
    report("스레드 검사(ThreadSanitizer): 서버, 봇 2명, 화면 클라이언트로 한 판");
}

/* ---- 11. 남은 시간 넘기기 ------------------------------------------------------------- */
/* 가짜 스테이지 t_out은 참가자가 모두 처음부터 더 할 일이 없는 판(STAGE_DONE)이고, t_down은 모두 탈락했지만 R로 되살아날
 * 수 있는 판(STAGE_DOWN)이다(아무도 되살아나지 않는다). 접속해 있는 사람 참가자가 모두 뛰지 않으면 서버가 남은 틱을
 * 10ms(FAST_TICK_MS)마다 보낸다. 평소에는 50ms마다다. 되살아날 수 있는데 스페이스(넘기기)를 누르지 않은 사람이 있으면
 * 60틱(AUTO_SKIP_TICKS, 3초)을 기다린 뒤에 그렇게 한다. --fast로 띄우면 서버가 틱 간격을 바꾸지 않으므로 여기서는
 * --fast 없이 평소 박자로 띄운다. 그래서 준비(2초)와 판정(3초)도 평소 길이다. 규칙 설명은 모두 스페이스를 눌러 건너뛴다.
 * 사람 쪽(fail_peer --mode=skip)이 판정 때 찍는 SKIP 줄로 본다: play_ms는 게임 단계의 길이, fast_ms는 게임 단계가 시작되고
 * 첫 FRAME_FAST 화면이 오기까지, auto와 auto_max는 남은 초(FRAME_AUTO_MASK)가 붙은 화면 수와 그 가장 큰 값이다. */
static long skip_v(const char *log, const char *key, int how)    /* c11.<log>.log의 SKIP 줄에서 그 값 */
{
    char re[96];
    snprintf(re, sizeof re, "^SKIP .* %s=([-0-9]*).*", key);
    return pick(lp(log), re, 1, how);
}

static void case_11(void)
{
    begin();
    const int n = 200;
    const long slow = n * 50 * 9 / 10;  /* 평소 박자로 n틱이면 10초다. 이보다 짧게 끝났으면 빨리 감은 것이다 */
    const long soon = 1000;             /* 첫 FRAME_FAST가 게임 단계가 시작되고 이 안에 왔으면 "바로" 빨리 감은 것이다 */
    const long late = 2500;             /* 3초(60틱)를 기다렸으면 첫 FRAME_FAST는 3000ms쯤에 온다. 이보다 일찍 왔으면 기다리지 않은 것이다 */
    char tk[32];
    snprintf(tk, sizeof tk, "--ticks=%d", n);
    int r1, r2, rh, rh1, rh2, nf;
    pid_t h, h1, h2;

    /* (가) t_out, 사람 1명(게임 중에 아무것도 누르지 않음)과 봇 2명이 2라운드: 누를 것 없이 라운드마다 바로 빨리 감고,
     *      남은 초는 알리지 않으며, 판은 랭킹까지 간다 */
    if (!server(0, "--seed=1", "--order=t_out", "--rounds=2", tk, NULL)) why("(가) 서버가 뜨지 않음");
    B1 = bot("ABOT1", 3);
    nap(150);
    B2 = bot("ABOT2", 3);
    nap(150);
    h = peer("a_human", "--mode=skip", "--name=HUMAN", "--after=0", "--sec=50", NULL);
    r1 = wait_exit(B1, 50); r2 = wait_exit(B2, 50); rh = wait_exit(h, 50);
    if (!all0(r1, r2, rh)) why("(가) 봇=%d,%d 사람=%d", r1, r2, rh);
    nf = count(lp("server"), "빨리 감습니다");
    if (nf != 2) why("(가) 빨리 감기가 %d번(라운드마다 한 번이어야 함)", nf);
    if (has(lp("server"), "무효")) why("(가) 라운드가 무효가 됨");
    if (count(lp("a_human"), "^SKIP ") != 2) why("(가) 판정이 2번이 아님");
    if (!has(lp("ABOT1"), "rounds=2")) why("(가) 봇의 판이 2라운드가 아님(%s)", text(lp("ABOT1")));
    long a_ms = skip_v("a_human", "play_ms", MAX), a_fast = skip_v("a_human", "fast", MIN);
    long a_fms = skip_v("a_human", "fast_ms", MAX), a_auto = skip_v("a_human", "auto", MAX);
    if (dflt(a_fast, 0) <= 0) why("(가) 빨리 감는 화면(FRAME_FAST)을 받지 못함");
    if (!(dflt(a_fms, -1) >= 0 && dflt(a_fms, -1) <= soon)) why("(가) 첫 빨리 감는 화면이 %sms에 옴(%ldms 안이어야 함)", q(a_fms), soon);
    if (dflt(a_auto, 1) != 0) why("(가) 되살아날 사람이 없는데 남은 초를 알린 화면이 %s장", q(a_auto));
    nap(300);
    if (stage_pid() != 0) why("(가) 스테이지가 남아 있음");
    if (zombies() != 0) why("(가) 거두지 않은 자식이 있음");
    stop_server();

    /* (나) t_down, 사람 1명과 봇 1명, 아무도 누르지 않는다: 3초 동안은 평소대로 가며 남은 초(3, 2, 1)를 알리고,
     *      그 뒤 저절로 빨리 감는다. 게임 단계는 (가)보다 3초쯤 길고 평소보다는 훨씬 짧다 */
    rename(lp("server"), lp("server_a"));
    if (!server(0, "--seed=1", "--order=t_down", "--rounds=1", tk, NULL)) why("(나) 서버가 뜨지 않음");
    B1 = bot("BBOT1", 2);
    nap(150);
    h = peer("b_human", "--mode=skip", "--name=HUMAN", "--after=0", "--sec=50", NULL);
    r1 = wait_exit(B1, 50); rh = wait_exit(h, 50);
    if (!(r1 == 0 && rh == 0)) why("(나) 봇=%d 사람=%d", r1, rh);
    nf = count(lp("server"), "빨리 감습니다");
    if (nf != 1) why("(나) 빨리 감기가 %d번(한 번이어야 함)", nf);
    if (has(lp("server"), "무효")) why("(나) 라운드가 무효가 됨");
    long b_ms = skip_v("b_human", "play_ms", ONE), b_fms = skip_v("b_human", "fast_ms", ONE);
    long b_auto = skip_v("b_human", "auto", ONE), b_amax = skip_v("b_human", "auto_max", ONE);
    if (dflt(b_fms, -1) < late) why("(나) 첫 빨리 감는 화면이 %sms에 옴(%ldms 뒤여야 함)", q(b_fms), late);
    if (!(dflt(b_auto, 0) >= 40 && dflt(b_amax, 0) == 3))
        why("(나) 남은 초를 알린 화면이 %s장, 가장 큰 값 %s(60장쯤, 3이어야 함)", q(b_auto), q(b_amax));
    stop_server();

    /* (다) t_down, 사람 2명과 봇 1명. 한 사람만 스페이스를 누른다: 다른 사람이 아직 고르는 중이므로 바로 빨리 감지 않고,
     *      3초 뒤에 저절로 빨리 감는다 */
    rename(lp("server"), lp("server_b"));
    if (!server(0, "--seed=1", "--order=t_down", "--rounds=1", tk, NULL)) why("(다) 서버가 뜨지 않음");
    B1 = bot("CBOT1", 3);
    nap(150);
    h1 = peer("c_human1", "--mode=skip", "--name=HUMAN1", "--after=100", "--sec=50", NULL);
    nap(150);
    h2 = peer("c_human2", "--mode=skip", "--name=HUMAN2", "--after=0", "--sec=50", NULL);
    r1 = wait_exit(B1, 50); rh1 = wait_exit(h1, 50); rh2 = wait_exit(h2, 50);
    if (!all0(r1, rh1, rh2)) why("(다) 봇=%d 사람=%d,%d", r1, rh1, rh2);
    nf = count(lp("server"), "빨리 감습니다");
    if (nf != 1) why("(다) 빨리 감기가 %d번(한 번이어야 함)", nf);
    if (has(lp("server"), "무효")) why("(다) 라운드가 무효가 됨");
    long c_ms = skip_v("c_human1", "play_ms", ONE), c_sent = skip_v("c_human1", "sent", ONE);
    long c_fms = skip_v("c_human1", "fast_ms", ONE);
    if (dflt(c_sent, 0) < 10) why("(다) 누른 사람이 스페이스를 %ld번만 누름", dflt(c_sent, 0));
    if (dflt(c_fms, -1) < late) why("(다) 한 사람만 눌렀는데 첫 빨리 감는 화면이 %sms에 옴(%ldms 뒤여야 함)", q(c_fms), late);
    stop_server();

    /* (라) t_down, 사람 2명과 봇 1명. 두 사람이 모두 스페이스를 누른다: 3초를 기다리지 않고 바로 빨리 감는다 */
    rename(lp("server"), lp("server_c"));
    if (!server(0, "--seed=1", "--order=t_down", "--rounds=1", tk, NULL)) why("(라) 서버가 뜨지 않음");
    B1 = bot("DBOT1", 3);
    nap(150);
    h1 = peer("d_human1", "--mode=skip", "--name=HUMAN1", "--after=100", "--sec=50", NULL);
    nap(150);
    h2 = peer("d_human2", "--mode=skip", "--name=HUMAN2", "--after=100", "--sec=50", NULL);
    r1 = wait_exit(B1, 50); rh1 = wait_exit(h1, 50); rh2 = wait_exit(h2, 50);
    if (!all0(r1, rh1, rh2)) why("(라) 봇=%d 사람=%d,%d", r1, rh1, rh2);
    nf = count(lp("server"), "빨리 감습니다");
    if (nf != 1) why("(라) 빨리 감기가 %d번(한 번이어야 함)", nf);
    if (has(lp("server"), "무효")) why("(라) 라운드가 무효가 됨");
    /* 두 사람의 값 가운데 큰 것 */
    long d1 = skip_v("d_human1", "play_ms", MAX), d2 = skip_v("d_human2", "play_ms", MAX);
    long d_ms = d1 == NONE ? d2 : d2 == NONE ? d1 : (d1 > d2 ? d1 : d2);
    d1 = skip_v("d_human1", "fast_ms", MAX);
    d2 = skip_v("d_human2", "fast_ms", MAX);
    long d_fms = d1 == NONE ? d2 : d2 == NONE ? d1 : (d1 > d2 ? d1 : d2);
    if (!(dflt(d_fms, -1) >= 0 && dflt(d_fms, -1) <= soon))
        why("(라) 둘 다 눌렀는데 첫 빨리 감는 화면이 %sms에 옴(%ldms 안이어야 함)", q(d_fms), soon);
    stop_server();

    /* (마) t_out, 사람 없이 봇만: 봇이라고 밝힌 접속자가 스페이스를 눌러도 빨리 감지 않고 평소 길이로 끝난다 */
    rename(lp("server"), lp("server_d"));
    if (!server(0, "--seed=1", "--order=t_out", "--rounds=1", tk, NULL)) why("(마) 서버가 뜨지 않음");
    B1 = bot("EBOT1", 3);
    nap(150);
    B2 = bot("EBOT2", 3);
    nap(150);
    h = peer("e_bot", "--mode=skip", "--bot", "--name=FAKEBOT", "--after=100", "--sec=50", NULL);
    r1 = wait_exit(B1, 50); r2 = wait_exit(B2, 50); rh = wait_exit(h, 50);
    if (!all0(r1, r2, rh)) why("(마) 봇=%d,%d,%d", r1, r2, rh);
    if (has(lp("server"), "빨리 감습니다")) why("(마) 봇만 있는데 빨리 감음");
    if (has(lp("server"), "무효")) why("(마) 라운드가 무효가 됨");
    long e_ms = skip_v("e_bot", "play_ms", ONE), e_sent = skip_v("e_bot", "sent", ONE);
    long e_fast = skip_v("e_bot", "fast", ONE), e_auto = skip_v("e_bot", "auto", ONE);
    if (dflt(e_sent, 0) < 10) why("(마) 봇 접속자가 스페이스를 %ld번만 누름", dflt(e_sent, 0));
    if (dflt(e_ms, 0) < slow) why("(마) 게임 단계가 %sms에 끝남(%ldms 이상이어야 함)", q(e_ms), slow);
    if (!(dflt(e_fast, 1) == 0 && dflt(e_auto, 1) == 0))
        why("(마) 빨리 감는 화면 %s장, 남은 초를 알린 화면 %s장을 받음", q(e_fast), q(e_auto));
    stop_server();

    /* 게임 단계의 길이를 평소 길이(마)와 견준다. 바로 빨리 감은 (가)는 절반보다 짧고(5배속이면 5분의 1쯤),
     * 3초를 기다린 (나)와 (다)는 4분의 3보다 짧되 (나)는 (가)보다 1.5초 넘게 길어야 한다(3초에서 빨리 감은 몫을 뺀 만큼) */
    long ref = dflt(e_ms, (long)n * 50);
    if (!(a_ms != NONE && a_ms * 2 <= ref)) why("(가) 빨리 감은 게임 단계가 %sms(평소 %ldms의 절반 이하여야 함)", q(a_ms), ref);
    if (!(b_ms != NONE && b_ms * 4 <= ref * 3)) why("(나) 게임 단계가 %sms(평소 %ldms의 4분의 3 이하여야 함)", q(b_ms), ref);
    if (!(c_ms != NONE && c_ms * 4 <= ref * 3)) why("(다) 게임 단계가 %sms(평소 %ldms의 4분의 3 이하여야 함)", q(c_ms), ref);
    if (!(a_ms != NONE && b_ms != NONE && b_ms >= a_ms + 1500))
        why("(나) 게임 단계가 %sms(바로 빨리 감은 %sms보다 1500ms 넘게 길어야 함)", q(b_ms), q(a_ms));
    write_file(L "/c11.numbers", "n_ticks=%d play_ms: 모두 끝냄=%s 아무도 안 누름=%s 한 명만 누름=%s 둘 다 누름=%s 봇만=%s"
               " / fast_ms: 모두 끝냄=%s 아무도 안 누름=%s 한 명만 누름=%s 둘 다 누름=%s"
               " / 남은 초를 알린 화면: 아무도 안 누름=%s장(가장 큰 값 %s)\n",
               n, e(a_ms), e(b_ms), e(c_ms), e(d_ms), e(e_ms), e(a_fms), e(b_fms), e(c_fms), e(d_fms), e(b_auto), e(b_amax));
    report("남은 시간 넘기기: 모두 끝내면 바로, 되살아날 수 있으면 3초 뒤나 모두 누르면 바로 빨리 감고, 봇만 있으면 평소대로");
}

/* ---- 12. 데몬으로 뜨기 ------------------------------------------------------------------- */
/* server --daemon을 띄우고 처음 부모가 끝난 값을 돌려준다. 부모의 출력(표준 출력과 오류)은 c12.<name>.log */
static int daemon_run(const char *name, const char *log, const char *pid)
{
    char bin[256], la[300], pa[300];
    snprintf(bin, sizeof bin, "%s/server", B);
    snprintf(la, sizeof la, "--log=%s", log);
    snprintf(pa, sizeof pa, "--pid=%s", pid);
    const char *argv[] = { SERVER_BIN ? SERVER_BIN : bin, "--daemon", PORTARG, la, pa, "--brain=fast",
                           "--ranking=" L "/ranking.txt", NULL };
    pid_t p = spawn(argv, lp(name), 0, 0, NOASLR);
    note_pid(p);
    return wait_exit(p, 15);
}

/* pid 파일에 적힌 pid. 파일이 없거나 비었으면 0 */
static pid_t pid_in(const char *path)
{
    char buf[32] = "";
    int fd = open(path, O_RDONLY);
    if (fd < 0) return 0;
    ssize_t n = read(fd, buf, sizeof buf - 1);
    close(fd);
    buf[n > 0 ? n : 0] = 0;
    return (pid_t)atoi(buf);
}

/* 처음 부모는 자식이 로그, pid 파일, 포트를 다 열 때까지 기다렸다가 그 결과로 끝난다. 실패하면 0이 아닌 값과 까닭을
 * 표준 오류에 남기고 pid 파일을 남기지 않는다. 로그 폴더가 없으면 만든다(make만 한 새 사본에는 build/logs가 없다) */
static void case_12(void)
{
    begin();
    const char *dir = L "/c12_new", *sub = L "/c12_new/logs", *log = L "/c12_new/logs/server.log";
    const char *pid = L "/c12.pid", *pid_b = L "/c12_b.pid", *pid_d = L "/c12_d.pid";
    unlink(log);
    rmdir(sub);
    rmdir(dir);
    unlink(pid);
    unlink(pid_b);
    unlink(pid_d);

    /* (가) 로그 폴더가 없는 채로 띄운다: 0으로 끝나고, 데몬이 포트에서 기다리고, pid 파일에 그 pid가 있다 */
    int ra = daemon_run("a", log, pid);
    pid_t d = pid_in(pid);
    if (d > 0) note_pid(d);
    char pat[64];
    snprintf(pat, sizeof pat, "포트 %d에서 기다립니다", PORT);
    if (ra != 0) why("(가) 부모가 %d로 끝남(0이어야 함)", ra);
    if (!(d > 0 && alive(d))) why("(가) pid 파일(%s)의 데몬(%d)이 살아 있지 않음", pid, (int)d);
    if (!wait_line(log, pat, 5)) why("(가) 새 로그 폴더의 로그에 '%s'가 없음", pat);

    /* (나) 같은 포트로 하나 더: 포트를 열 수 없다. 0이 아닌 값, 까닭을 표준 오류에, pid 파일은 남지 않는다 */
    int rb = daemon_run("b", L "/c12_b.server.log", pid_b);
    if (rb == 0) why("(나) 포트가 쓰이는 중인데 부모가 0으로 끝남");
    if (!has(lp("b"), "이미 다른 프로그램")) why("(나) 부모의 표준 오류에 까닭(포트를 이미 쓰는 중)이 없음");
    if (access(pid_b, F_OK) == 0) {
        why("(나) 실패했는데 pid 파일(%s)이 남음", pid_b);
        pid_t x = pid_in(pid_b);
        if (x > 0 && x != d) kill9(x);           /* 잘못 떠 있으면 다음 검사의 포트를 막지 않게 없앤다 */
    }

    /* (다) 같은 pid 파일로 하나 더: 이미 떠 있다. 0이 아닌 값, 까닭, 떠 있는 데몬의 pid 파일은 그대로 */
    int rc = daemon_run("c", L "/c12_c.server.log", pid);
    if (rc == 0) why("(다) 이미 떠 있는데 부모가 0으로 끝남");
    if (!has(lp("c"), "이미 떠 있습니다")) why("(다) 부모의 표준 오류에 까닭이 없음");
    if (d > 0 && pid_in(pid) != d) why("(다) 떠 있는 데몬의 pid 파일이 바뀜(%d)", (int)pid_in(pid));

    /* (라) 로그를 열 수 없다(/proc 밑에는 폴더를 만들 수 없다): 0이 아닌 값, 까닭, pid 파일 없음 */
    int rd = daemon_run("d", "/proc/ssp_no_dir/server.log", pid_d);
    if (rd == 0) why("(라) 로그를 열 수 없는데 부모가 0으로 끝남");
    if (!has(lp("d"), "로그")) why("(라) 부모의 표준 오류에 까닭이 없음");
    if (access(pid_d, F_OK) == 0) why("(라) 실패했는데 pid 파일(%s)이 남음", pid_d);

    /* 끝내기(SIGTERM): 데몬이 사라지고 pid 파일도 지운다 */
    if (d > 0) {
        kill(d, SIGTERM);
        if (!wait_gone(d, 5)) { why("SIGTERM 뒤에도 데몬(%d)이 남음", (int)d); kill9(d); }
        else if (access(pid, F_OK) == 0) why("데몬이 끝났는데 pid 파일이 남음");
    }
    unlink(log);
    rmdir(sub);
    rmdir(dir);
    report("데몬으로 뜨기: 준비를 마친 뒤에 0으로 끝나고, 실패하면 0이 아닌 값과 까닭을 알리고 pid 파일을 남기지 않음");
}

/* ---- 실행 ------------------------------------------------------------------------------- */
static void (*const CASES[NCASE + 1])(void) = {
    NULL, case_1, case_2, case_3, case_4, case_5, case_6, case_7, case_8, case_9, case_10, case_11, case_12
};

/* 끝날 때(신호로 끊겨도) 이 검사가 띄운 프로세스만(적어 둔 pid만) 정리하고 가짜 스테이지를 지운다.
 * 신호 처리기에서도 부르므로 open, read, kill, unlink만 쓴다 */
static void cleanup(void)
{
    static char buf[65536];
    int fd = open(L "/pids", O_RDONLY);
    if (fd >= 0) {
        ssize_t n = read(fd, buf, sizeof buf - 1);
        close(fd);
        long v = 0;
        for (ssize_t i = 0; i < n; i++) {
            if (buf[i] >= '0' && buf[i] <= '9') v = v * 10 + (buf[i] - '0');
            else { if (v > 0) kill((pid_t)v, SIGKILL); v = 0; }
        }
        if (v > 0) kill((pid_t)v, SIGKILL);
    }
    for (int i = 0; i < NFAKE; i++)
        if (FAKES[i][0]) unlink(FAKES[i]);
}

static void on_signal(int sig)
{
    (void)sig;
    cleanup();
    _exit(1);
}

/* 스테이지는 라운드가 끝나면 정상 종료하므로 그때 메모리 검사 도구가 스테이지 로그에 남긴다. 돌리기 전과 뒤를 센다 */
static int stage_errs(void)
{
    glob_t g;
    int n = 0;
    if (glob("build/logs/stage_*.log", 0, NULL, &g) == 0) {
        for (size_t i = 0; i < g.gl_pathc; i++) n += count(g.gl_pathv[i], "AddressSanitizer|LeakSanitizer|runtime error");
        globfree(&g);
    }
    return n;
}

static int usage(void)
{
    fprintf(stderr, "사용법: failrun [첫 포트] [경우 번호 1~%d ...]\n", NCASE);
    return 2;
}

int main(int argc, char **argv)
{
    int cases[64], nc = 0;
    B = getenv("SSP_BUILD");
    if (!B || !*B) B = "build/dev";
    if (argc > 1 && argv[1][0]) {
        char *end;
        long p = strtol(argv[1], &end, 10);
        if (*end || p <= 0 || p > 65535 - NCASE) return usage();
        BASE = (int)p;
    }
    for (int i = 2; i < argc && nc < 64; i++) {
        char *end;
        long c = strtol(argv[i], &end, 10);
        if (*end || c < 1 || c > NCASE) return usage();
        cases[nc++] = (int)c;
    }
    if (nc == 0)
        for (int c = 1; c <= NCASE; c++) cases[nc++] = c;
    time_t t0 = time(NULL);
    int se0 = stage_errs();

    static const char *const need[] = { "server", "client", "stage_example" };
    for (int i = 0; i < 3; i++) {
        char f[256];
        snprintf(f, sizeof f, "%s/%s", B, need[i]);
        if (access(f, X_OK) != 0) { printf("실패: %s 가 없습니다. 먼저 make all 을 실행하세요\n", f); return 1; }
    }
    snprintf(PEER, sizeof PEER, "%s/tests/fail_peer", B);
    if (access(PEER, X_OK) != 0) { printf("실패: %s 가 없습니다. make test-fail 로 빌드하세요\n", PEER); return 1; }
    mkdir("build", 0755);
    mkdir("build/logs", 0755);
    mkdir(L, 0755);
    DIR *d = opendir(L);              /* 지난번 로그를 지운다 */
    struct dirent *de;
    while (d && (de = readdir(d))) {
        char p[512];
        if (de->d_name[0] == '.' && (!de->d_name[1] || (de->d_name[1] == '.' && !de->d_name[2]))) continue;
        snprintf(p, sizeof p, L "/%s", de->d_name);
        unlink(p);
    }
    if (d) closedir(d);
    write_file(L "/pids", "%s", "");

    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    for (int i = 0; i < NFAKE; i++) {
        snprintf(FAKES[i], sizeof FAKES[i], "%s/stage_t_%s", B, FAKE_KINDS[i]);
        if (copy_file(PEER, FAKES[i]) != 0) {
            printf("실패: %s 를 만들지 못했습니다\n", FAKES[i]);
            cleanup();
            return 1;
        }
    }

    /* 경우마다 프로세스 하나. 결과는 build/logs/fail/c<경우>.result에 남는다 */
    int serial = getenv("FAIL_SERIAL") && getenv("FAIL_SERIAL")[0];
    SERVER_BIN = getenv("SERVER_BIN");
    CLIENT_BIN = getenv("CLIENT_BIN");
    for (int i = 0; i < nc; i++) {
        fflush(stdout);
        pid_t p = fork();
        if (p == 0) {
            signal(SIGINT, SIG_DFL);
            signal(SIGTERM, SIG_DFL);
            C = cases[i];
            PORT = BASE + C - 1;
            snprintf(PORTARG, sizeof PORTARG, "--port=%d", PORT);
            CASES[C]();
            _exit(0);
        }
        if (serial && p > 0) waitpid(p, NULL, 0);
    }
    while (wait(NULL) > 0 || errno == EINTR) {}

    int bad = 0;
    for (int i = 0; i < nc; i++) {
        static char r[16384];
        char path[64];
        snprintf(path, sizeof path, L "/c%d.result", cases[i]);
        int fd = open(path, O_RDONLY);
        ssize_t n = fd >= 0 ? read(fd, r, sizeof r - 1) : -1;
        if (fd >= 0) close(fd);
        r[n > 0 ? n : 0] = 0;
        if (r[0]) fputs(r, stdout);
        else printf("실패 %d 결과가 없음\n", cases[i]);
        if (strncmp(r, "통과", strlen("통과")) != 0) bad++;
    }
    int se = stage_errs() - se0;
    if (se > 0) printf("실패 스테이지 로그에 검사 오류 %d줄 (build/logs/stage_*.log)\n", se);
    else printf("통과 스테이지 로그에 검사 오류 없음\n");
    printf("검사(실패 상황) %d개 중 %d개 통과 (%lld초)\n", nc, nc - bad, (long long)(time(NULL) - t0));
    fflush(stdout);
    cleanup();
    return bad == 0 && se <= 0 ? 0 : 1;
}
