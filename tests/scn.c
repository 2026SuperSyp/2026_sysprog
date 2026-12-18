/* 시나리오 검사의 도우미(tests/scn.h). 셸이 하던 일(띄우기, wait, timeout, kill, grep, tail, pgrep 등)을 C로 한다 */
#include "scn.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <ftw.h>
#include <regex.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

/* ---- 시작 ------------------------------------------------------------------------------- */
void scn_init(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
}

const char *scn_build(void)
{
    const char *b = getenv("SSP_BUILD");
    return b && *b ? b : "build/dev";
}

int scn_arg_int(int argc, char **argv, int i, int def)
{
    return i < argc && argv[i][0] ? atoi(argv[i]) : def;
}

void scn_mkdir_p(const char *path)
{
    char p[4096];
    snprintf(p, sizeof p, "%s", path);
    for (char *s = p + 1; *s; s++) {
        if (*s != '/') continue;
        *s = '\0';
        mkdir(p, 0777);
        *s = '/';
    }
    mkdir(p, 0777);
}

static void reap(void);

/* 자는 동안에도 띄운 것들의 한도는 지켜야 하므로 자기 전에 한 번 살핀다 */
void scn_sleep_ms(long ms)
{
    struct timespec ts = { ms / 1000, (ms % 1000) * 1000000L };
    reap();
    while (nanosleep(&ts, &ts) < 0 && errno == EINTR) {}
}

long scn_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

/* ---- 프로세스 ---------------------------------------------------------------------------- */
/* 띄운 자식들. 한도(deadline)가 있는 것은 어느 자식을 기다리든 함께 살핀다 */
typedef struct {
    pid_t pid;
    long deadline;              /* 0이면 한도 없음 */
    int done, code, timed_out, taken;
} kid_t;

static kid_t kids[256];
static int nkids;

static kid_t *find_kid(pid_t pid)
{
    for (int i = nkids - 1; i >= 0; i--)
        if (kids[i].pid == pid) return &kids[i];
    return NULL;
}

static int exit_code(int st)
{
    return WIFEXITED(st) ? WEXITSTATUS(st) : WIFSIGNALED(st) ? 128 + WTERMSIG(st) : 1;
}

/* 끝난 자식을 거두고, 한도가 지난 자식에게 SIGTERM을 보낸다 */
static void reap(void)
{
    long now = scn_ms();
    for (int i = 0; i < nkids; i++) {
        kid_t *k = &kids[i];
        if (k->done) continue;
        int st;
        pid_t r = waitpid(k->pid, &st, WNOHANG);
        if (r == k->pid) {
            k->done = 1;
            k->code = k->timed_out ? 124 : exit_code(st);
        } else if (r < 0 && errno == ECHILD) {
            k->done = 1;
            k->code = 127;
        } else if (k->deadline && !k->timed_out && now >= k->deadline) {
            kill(k->pid, SIGTERM);
            k->timed_out = 1;
        }
    }
}

static void add_kid(pid_t pid, int sec)
{
    if (nkids == (int)(sizeof kids / sizeof kids[0])) {       /* 가득 찼으면 거둬 간 것을 치운다 */
        int n = 0;
        for (int i = 0; i < nkids; i++)
            if (!kids[i].taken) kids[n++] = kids[i];
        nkids = n;
        if (nkids == (int)(sizeof kids / sizeof kids[0])) return;
    }
    kids[nkids++] = (kid_t){ .pid = pid, .deadline = sec > 0 ? scn_ms() + sec * 1000L : 0 };
}

/* 자식 쪽: 파일을 열어 fd 자리에 둔다 */
static void redirect(int fd, const char *path, int append)
{
    int f = open(path, O_WRONLY | O_CREAT | (append ? O_APPEND : O_TRUNC), 0666);
    if (f < 0) {
        fprintf(stderr, "%s: 열지 못했습니다: %s\n", path, strerror(errno));
        _exit(1);
    }
    dup2(f, fd);
    if (f != fd) close(f);
}

static void child_stdin_null(void)
{
    int f = open("/dev/null", O_RDONLY);
    if (f >= 0 && f != 0) { dup2(f, 0); close(f); }
}

static void child_exec(const char *const argv[])
{
    execvp(argv[0], (char *const *)argv);
    fprintf(stderr, "%s: 실행하지 못했습니다: %s\n", argv[0], strerror(errno));
    _exit(127);
}

/* 출력 파일은 띄우기 전에 여기서 열어(비워) 둔다. 그래서 돌아온 뒤에 로그를 읽으면 지난번의 내용이 보이는 일이 없다 */
static int open_out(const char *path)
{
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
    if (fd < 0) fprintf(stderr, "%s: 열지 못했습니다: %s\n", path, strerror(errno));
    return fd;
}

pid_t scn_spawn(const char *const argv[], const char *out, const char *err, int sec)
{
    int out_fd = out && out != SCN_SAME ? open_out(out) : -2;
    int err_fd = err && err != SCN_SAME ? open_out(err) : -2;
    if (out_fd == -1 || err_fd == -1) {
        if (out_fd >= 0) close(out_fd);
        if (err_fd >= 0) close(err_fd);
        return -1;
    }
    fflush(NULL);
    pid_t pid = fork();
    if (pid == 0) {
        child_stdin_null();
        if (out_fd >= 0) dup2(out_fd, 1);
        if (err == SCN_SAME) dup2(1, 2);
        else if (err_fd >= 0) dup2(err_fd, 2);
        child_exec(argv);
    }
    if (out_fd >= 0) close(out_fd);
    if (err_fd >= 0) close(err_fd);
    if (pid < 0) {
        perror("fork");
        return -1;
    }
    add_kid(pid, sec);
    return pid;
}

int scn_wait(pid_t pid)
{
    kid_t *k = find_kid(pid);
    if (!k) {
        int st;
        while (waitpid(pid, &st, 0) < 0)
            if (errno != EINTR) return 127;
        return exit_code(st);
    }
    for (;;) {
        reap();
        if (k->done) {
            k->taken = 1;
            return k->code;
        }
        scn_sleep_ms(10);
    }
}

int scn_run(const char *const argv[], const char *out, const char *err, int sec)
{
    pid_t pid = scn_spawn(argv, out, err, sec);
    return pid < 0 ? 127 : scn_wait(pid);
}

int scn_alive(pid_t pid)
{
    if (pid <= 0) return 0;
    kid_t *k = find_kid(pid);
    if (!k) return kill(pid, 0) == 0;
    reap();
    return !k->done;
}

int scn_end(pid_t pid, int ms)
{
    for (int i = 0; scn_alive(pid) && i < ms / 50; i++) scn_sleep_ms(50);
    if (scn_alive(pid)) {
        kill(pid, SIGKILL);
        scn_wait(pid);
        return 99;
    }
    return scn_wait(pid);
}

pid_t scn_fork(void)
{
    fflush(NULL);
    pid_t pid = fork();
    if (pid == 0) nkids = 0;
    else if (pid > 0) add_kid(pid, 0);
    return pid;
}

void scn_wait_all(void)
{
    for (int i = 0; i < nkids; i++)
        if (!kids[i].taken) scn_wait(kids[i].pid);
}

static void strip_newlines(char *s)
{
    size_t n = strlen(s);
    while (n > 0 && s[n - 1] == '\n') s[--n] = '\0';
}

char *scn_capture(const char *const argv[], const char *err, int append)
{
    int fd[2];
    char *buf = malloc(4096);
    size_t len = 0, cap = 4096;
    if (!buf) return NULL;
    buf[0] = '\0';
    fflush(NULL);
    if (pipe(fd) < 0) return buf;
    pid_t pid = fork();
    if (pid == 0) {
        close(fd[0]);
        child_stdin_null();
        dup2(fd[1], 1);
        close(fd[1]);
        redirect(2, err ? err : "/dev/null", append);
        child_exec(argv);
    }
    close(fd[1]);
    for (ssize_t r; pid > 0;) {
        if (len + 1 >= cap) {
            char *more = realloc(buf, cap * 2);
            if (!more) break;
            buf = more;
            cap *= 2;
        }
        r = read(fd[0], buf + len, cap - 1 - len);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) break;
        len += (size_t)r;
    }
    close(fd[0]);
    buf[len] = '\0';
    if (pid > 0) scn_wait(pid);
    strip_newlines(buf);
    return buf;
}

/* ---- 파일과 로그 -------------------------------------------------------------------------- */
/* 파일의 내용 그대로. 열지 못하면 NULL */
static char *slurp(const char *path)
{
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return NULL;
    size_t len = 0, cap = 65536;
    char *buf = malloc(cap);
    for (ssize_t r; buf;) {
        if (len + 1 >= cap) {
            char *more = realloc(buf, cap * 2);
            if (!more) break;
            buf = more;
            cap *= 2;
        }
        r = read(fd, buf + len, cap - 1 - len);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) break;
        len += (size_t)r;
    }
    close(fd);
    if (buf) buf[len] = '\0';
    return buf;
}

char *scn_read(const char *path)
{
    char *s = slurp(path);
    if (!s) return strdup("");
    strip_newlines(s);
    return s;
}

/* buf의 줄(\n으로 나눈 것. 맨 끝의 줄바꿈 뒤는 줄이 아니다) 가운데 정규식에 맞는 것을 센다. buf를 고친다.
 * joined가 있으면 맞는 줄들을 \n으로 이어 둔다(max > 0이면 max줄까지). first가 있으면 처음 맞는 줄의 번호 */
static int scan(char *buf, const char *re, int ere, int max, char **joined, int *first)
{
    regex_t rx;
    if (joined) *joined = NULL;
    if (first) *first = 0;
    int rc = regcomp(&rx, re, REG_NOSUB | (ere ? REG_EXTENDED : 0));
    if (rc != 0) {
        char msg[256];
        regerror(rc, &rx, msg, sizeof msg);
        fprintf(stderr, "정규식 '%s': %s\n", re, msg);
        return 0;
    }
    size_t jlen = 0;
    int count = 0, no = 0;
    char *end = buf + strlen(buf);
    for (char *line = buf, *next; line < end; line = next) {
        char *nl = strchr(line, '\n');
        if (nl) { *nl = '\0'; next = nl + 1; } else next = end;
        no++;
        if (regexec(&rx, line, 0, NULL, 0) != 0) continue;
        count++;
        if (first && !*first) *first = no;
        if (joined && (max <= 0 || count <= max)) {
            size_t n = strlen(line);
            char *more = realloc(*joined, jlen + n + 2);
            if (!more) continue;
            *joined = more;
            if (jlen) more[jlen++] = '\n';
            memcpy(more + jlen, line, n + 1);
            jlen += n;
        }
    }
    regfree(&rx);
    if (joined && !*joined) *joined = strdup("");
    return count;
}

int scn_count(const char *path, const char *re)
{
    char *s = slurp(path);
    if (!s) return -1;
    int n = scan(s, re, 0, 0, NULL, NULL);
    free(s);
    return n;
}

int scn_has(const char *path, const char *re)
{
    return scn_count(path, re) > 0;
}

int scn_has_e(const char *path, const char *ere)
{
    char *s = slurp(path);
    if (!s) return 0;
    int n = scan(s, ere, 1, 0, NULL, NULL);
    free(s);
    return n > 0;
}

int scn_line_no(const char *path, const char *re)
{
    int first = 0;
    char *s = slurp(path);
    if (!s) return 0;
    scan(s, re, 0, 0, NULL, &first);
    free(s);
    return first;
}

char *scn_lines(const char *path, const char *re, int max)
{
    char *joined, *s = slurp(path);
    if (!s) return strdup("");
    scan(s, re, 0, max, &joined, NULL);
    free(s);
    return joined;
}

int scn_text_count(const char *text, const char *re, int ere)
{
    char *s = strdup(text);
    if (!s) return 0;
    int n = scan(s, re, ere, 0, NULL, NULL);
    free(s);
    return n;
}

char *scn_text_lines(const char *text, const char *re, int ere, int max)
{
    char *joined, *s = strdup(text);
    if (!s) return strdup("");
    scan(s, re, ere, max, &joined, NULL);
    free(s);
    return joined;
}

int scn_wait_line(const char *path, const char *re, int sec)
{
    for (int i = 0; i < sec * 20; i++) {
        if (scn_has(path, re)) return 1;
        scn_sleep_ms(50);
    }
    return 0;
}

void scn_tail(int n, const char *const paths[])
{
    int many = paths[0] && paths[1], shown = 0;
    for (int f = 0; paths[f]; f++) {
        char *s = slurp(paths[f]);
        if (!s) {
            fflush(stdout);
            fprintf(stderr, "tail: cannot open '%s' for reading: %s\n", paths[f], strerror(errno));
            continue;
        }
        if (many) printf("%s==> %s <==\n", shown++ ? "\n" : "", paths[f]);
        size_t len = strlen(s), at = len;
        if (at > 0 && s[at - 1] == '\n') at--;           /* 맨 끝의 줄바꿈은 마지막 줄의 것 */
        for (int lines = 0; at > 0; at--) {
            if (s[at - 1] == '\n' && ++lines == n) break;
        }
        if (n <= 0) at = len;
        fwrite(s + at, 1, len - at, stdout);
        free(s);
    }
    fflush(stdout);
}

void scn_truncate(const char *path)
{
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
    if (fd >= 0) close(fd);
}

int scn_copy(const char *from, const char *to)
{
    struct stat st;
    char buf[65536];
    int in = open(from, O_RDONLY | O_CLOEXEC);
    if (in < 0 || fstat(in, &st) < 0) {
        fprintf(stderr, "cp: cannot stat '%s': %s\n", from, strerror(errno));
        if (in >= 0) close(in);
        return -1;
    }
    int out = open(to, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, st.st_mode & 07777);
    if (out < 0) {
        fprintf(stderr, "cp: cannot create regular file '%s': %s\n", to, strerror(errno));
        close(in);
        return -1;
    }
    int ok = 1;
    ssize_t r;
    while ((r = read(in, buf, sizeof buf)) > 0)
        if (write(out, buf, (size_t)r) != r) { ok = 0; break; }
    if (r < 0) ok = 0;
    close(in);
    if (close(out) < 0) ok = 0;
    if (!ok) fprintf(stderr, "cp: '%s'에 쓰지 못했습니다\n", to);
    return ok ? 0 : -1;
}

static int rm_one(const char *path, const struct stat *st, int flag, struct FTW *ftw)
{
    (void)st; (void)flag; (void)ftw;
    remove(path);
    return 0;
}

void scn_rm_rf(const char *path)
{
    nftw(path, rm_one, 16, FTW_DEPTH | FTW_PHYS);
}

int scn_exists(const char *path)
{
    return access(path, F_OK) == 0;
}

int scn_newer(const char *a, const char *b)
{
    struct stat sa, sb;
    if (stat(a, &sa) < 0) return 0;
    if (stat(b, &sb) < 0) return 1;
    return sa.st_mtim.tv_sec > sb.st_mtim.tv_sec ||
           (sa.st_mtim.tv_sec == sb.st_mtim.tv_sec && sa.st_mtim.tv_nsec > sb.st_mtim.tv_nsec);
}

/* ---- /proc ------------------------------------------------------------------------------- */
/* /proc 의 프로세스 하나: 부모 pid, 이름(comm), 명령 줄(인자 사이는 빈칸. 비어 있으면 이름) */
typedef struct {
    pid_t pid, ppid;
    char comm[64];
    char cmd[4096];
} proc_t;

static int read_small(const char *path, char *buf, size_t cap)
{
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return -1;
    ssize_t n = read(fd, buf, cap - 1);
    close(fd);
    if (n < 0) return -1;
    buf[n] = '\0';
    return (int)n;
}

static int read_proc(pid_t pid, proc_t *p)
{
    char path[64], stat[1024];
    p->pid = pid;
    snprintf(path, sizeof path, "/proc/%d/stat", (int)pid);
    if (read_small(path, stat, sizeof stat) <= 0) return -1;
    char *rp = strrchr(stat, ')');
    if (!rp || sscanf(rp + 1, " %*c %d", &p->ppid) != 1) return -1;
    snprintf(path, sizeof path, "/proc/%d/comm", (int)pid);
    if (read_small(path, p->comm, sizeof p->comm) < 0) p->comm[0] = '\0';
    p->comm[strcspn(p->comm, "\n")] = '\0';
    snprintf(path, sizeof path, "/proc/%d/cmdline", (int)pid);
    int n = read_small(path, p->cmd, sizeof p->cmd);
    if (n <= 0) {
        snprintf(p->cmd, sizeof p->cmd, "%s", p->comm);
    } else {
        while (n > 0 && p->cmd[n - 1] == '\0') n--;
        for (int i = 0; i < n; i++)
            if (p->cmd[i] == '\0') p->cmd[i] = ' ';
        p->cmd[n] = '\0';
    }
    return 0;
}

/* parent의 자식 가운데 이름이 comm이거나(comm이 있을 때) 명령 줄에 cmd가 든(cmd가 있을 때) 것마다 fn을 부른다.
 * fn이 0이 아닌 값을 돌려주면 멈추고 그 pid를 돌려준다 */
static pid_t each_child(pid_t parent, const char *comm, const char *cmd, int (*fn)(pid_t, void *), void *ctx)
{
    DIR *d = opendir("/proc");
    if (!d) return 0;
    pid_t hit = 0;
    for (struct dirent *e; !hit && (e = readdir(d));) {
        if (!isdigit((unsigned char)e->d_name[0])) continue;
        proc_t p;
        if (read_proc((pid_t)atoi(e->d_name), &p) < 0 || p.ppid != parent) continue;
        if (comm && strcmp(p.comm, comm) != 0) continue;
        if (cmd && !strstr(p.cmd, cmd)) continue;
        if (fn(p.pid, ctx)) hit = p.pid;
    }
    closedir(d);
    return hit;
}

static int first_one(pid_t pid, void *ctx)
{
    (void)pid; (void)ctx;
    return 1;
}

pid_t scn_child(pid_t parent, const char *comm, const char *cmd)
{
    return parent > 0 ? each_child(parent, comm, cmd, first_one, NULL) : 0;
}

static int send_sig(pid_t pid, void *ctx)
{
    int *s = ctx;
    if (kill(pid, s[0]) == 0) s[1]++;
    return 0;
}

int scn_kill_children(pid_t parent, const char *cmd, int sig)
{
    int s[2] = { sig, 0 };
    if (parent > 0) each_child(parent, NULL, cmd, send_sig, s);
    return s[1];
}

int scn_comm_is(pid_t pid, const char *comm)
{
    char path[64], buf[64];
    if (pid <= 0) return 0;
    snprintf(path, sizeof path, "/proc/%d/comm", (int)pid);
    if (read_small(path, buf, sizeof buf) < 0) return 0;
    buf[strcspn(buf, "\n")] = '\0';
    return strcmp(buf, comm) == 0;
}

int scn_heirs(pid_t server)
{
    char want[64], path[300];
    static char env[1 << 17];
    snprintf(want, sizeof want, "SSP_BRAIN_SHM=/ssp_brain_%d", (int)server);
    DIR *d = opendir("/proc");
    if (!d) return 0;
    int n = 0;
    for (struct dirent *e; (e = readdir(d));) {
        if (!isdigit((unsigned char)e->d_name[0])) continue;
        snprintf(path, sizeof path, "/proc/%s/environ", e->d_name);
        int fd = open(path, O_RDONLY | O_CLOEXEC);
        if (fd < 0) continue;
        size_t len = 0;
        for (ssize_t r; len < sizeof env - 1 && (r = read(fd, env + len, sizeof env - 1 - len)) > 0;) len += (size_t)r;
        close(fd);
        env[len] = '\0';
        for (size_t i = 0; i < len; i += strlen(env + i) + 1)
            if (strcmp(env + i, want) == 0) { n++; break; }
    }
    closedir(d);
    return n;
}

int scn_shm_left(pid_t server)
{
    char path[64];
    snprintf(path, sizeof path, "/dev/shm/ssp_brain_%d", (int)server);
    return scn_exists(path);
}

static char shm_suffix[64];

static int ends_with_suffix(const struct dirent *e)
{
    size_t n = strlen(e->d_name), k = strlen(shm_suffix);
    return e->d_name[0] != '.' && n >= k && strcmp(e->d_name + n - k, shm_suffix) == 0;
}

char *scn_shm_names(pid_t server)
{
    struct dirent **list;
    snprintf(shm_suffix, sizeof shm_suffix, "ssp_brain_%d", (int)server);
    int n = scandir("/dev/shm", &list, ends_with_suffix, alphasort);
    size_t len = 0;
    char *out = calloc(1, 1);
    for (int i = 0; i < n; i++) {
        size_t k = strlen(list[i]->d_name);
        char *more = out ? realloc(out, len + k + 2) : NULL;
        if (more) {
            out = more;
            if (len) out[len++] = '\n';
            memcpy(out + len, list[i]->d_name, k + 1);
            len += k;
        }
        free(list[i]);
    }
    if (n >= 0) free(list);
    return out;
}

int scn_brain_value(const char *log, pid_t server, const char *name, char which, char *out, size_t cap)
{
    char head[64], key[64];
    snprintf(head, sizeof head, "BRAIN shm=/ssp_brain_%d ", (int)server);
    snprintf(key, sizeof key, "%s=", name);
    out[0] = '\0';
    char *s = slurp(log);
    if (!s) return 0;
    int found = 0;
    long best = 0;
    char *end = s + strlen(s);
    for (char *line = s, *next; line < end; line = next) {
        char *nl = strchr(line, '\n');
        if (nl) { *nl = '\0'; next = nl + 1; } else next = end;
        if (strncmp(line, head, strlen(head)) != 0) continue;
        for (char *tok = strtok(line, " "); tok; tok = strtok(NULL, " ")) {
            if (strncmp(tok, key, strlen(key)) != 0) continue;
            const char *v = tok + strlen(key);
            long x = strtol(v, NULL, 10);
            int take = !found || which == 'l' || (which == '<' && x < best) || (which == '>' && x > best);
            if (take) {
                snprintf(out, cap, "%s", v);
                best = x;
            }
            found = 1;
        }
    }
    free(s);
    return found;
}

int scn_build_peer(const char *peer)
{
    if (access(peer, X_OK) == 0 && !scn_newer("tests/fail_peer.c", peer) && !scn_newer("include/protocol.h", peer))
        return 0;
    /* 컴파일러는 CC(빈칸으로 나눈 낱말들), 없으면 gcc. 옵션은 메모리 검사 없이 */
    char cc[512];
    const char *env = getenv("CC");
    snprintf(cc, sizeof cc, "%s", env && *env ? env : "gcc");
    const char *argv[64];
    int n = 0;
    for (char *w = strtok(cc, " \t"); w && n < 48; w = strtok(NULL, " \t")) argv[n++] = w;
    const char *opts[] = { "-std=gnu11", "-Wall", "-Wextra", "-g", "-O1", "-D_GNU_SOURCE", "-Iinclude", "-I.", "-o", peer,
                           "tests/fail_peer.c" };
    for (size_t i = 0; i < sizeof opts / sizeof opts[0]; i++) argv[n++] = opts[i];
    argv[n] = NULL;
    return scn_run(argv, NULL, NULL, 0) == 0 ? 0 : -1;
}
