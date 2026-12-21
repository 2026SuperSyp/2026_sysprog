/* bluetoothctl 다루기. 쓰는 법과 까닭은 btctl.h.
 *
 * 읽어 내는 줄(bluetoothctl 5.72, Ubuntu 24.04에서 실제로 찍힌 것)
 *   Waiting to connect to bluetoothd...                 블루투스 데몬이 꺼져 있다. 켜질 때까지 다른 말은 없다
 *   No default controller available                     어댑터가 없다
 *   Controller 12:34:56:78:9A:BC (public)               어댑터가 있다. [NEW] Controller ..., [DEL] Controller ... 도 온다
 *   	Powered: yes                                     show의 답. 바뀌면 [CHG] Controller 주소 Powered: yes
 *   Discovery started                                   찾기가 켜졌다
 *   Device 00:11:22:33:44:55 AirPods Pro                devices의 답(전부터 알던 기기)
 *   [NEW] Device 주소 이름                              새로 보인 기기. 처음 뜰 때는 알던 기기도 이렇게 줄줄이 나온다
 *   [CHG] Device 주소 RSSI: 0xffffffc4 (-60)            알던 기기가 지금 보인다
 *   [CHG] Device 주소 Name: 이름                        이름이 나중에 왔다
 *   [DEL] Device 주소 이름                              기기가 지워졌다
 *   Pairing successful / Failed to pair: org.bluez.Error.까닭
 * 줄의 앞에는 "[bluetooth]# " 같은 프롬프트가 붙기도 한다. 그래서 줄의 처음이 아니라 줄 안에서 찾는다 */
#include "ui/btctl.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

void btctl_init(btctl_t *b)
{
    memset(b, 0, sizeof *b);
    b->pid = -1;
    b->in_fd = b->out_fd = -1;
    b->adapter = b->powered = -1;
}

/* ---- 출력 읽기 --------------------------------------------------------------------------- */
/* 색 코드(ESC [ ... 글자)와 제어 문자를 지운다. 탭은 빈칸으로 */
static void clean(char *s)
{
    char *w = s;
    for (const char *r = s; *r;) {
        if (*r == '\033' && r[1] == '[') {
            r += 2;
            while (*r && !(*r >= '@' && *r <= '~')) r++;
            if (*r) r++;
        } else if (*r == '\t') {
            *w++ = ' ';
            r++;
        } else if ((unsigned char)*r < 0x20) {
            r++;
        } else {
            *w++ = *r++;
        }
    }
    *w = '\0';
}

static int is_addr(const char *s)
{
    for (int i = 0; i < 17; i++) {
        if (i % 3 == 2 ? s[i] != ':' : !isxdigit((unsigned char)s[i])) return 0;
    }
    return s[17] == ' ' || s[17] == '\0';
}

static int has_airpods(const char *name)
{
    static const char want[] = "airpods";
    for (; *name; name++) {
        size_t i = 0;
        while (i < sizeof want - 1 && tolower((unsigned char)name[i]) == want[i]) i++;
        if (i == sizeof want - 1) return 1;
    }
    return 0;
}

static btctl_dev_t *find_dev(btctl_t *b, const char *addr)
{
    for (int i = 0; i < b->n_dev; i++)
        if (strncmp(b->dev[i].addr, addr, 17) == 0) return &b->dev[i];
    return NULL;
}

/* 이름에 AirPods가 들어 있으면 목록에 올리거나 이름을 고친다. 올라 있는 기기를 돌려준다 */
static btctl_dev_t *note_dev(btctl_t *b, const char *addr, const char *name)
{
    btctl_dev_t *d = find_dev(b, addr);
    if (!has_airpods(name)) return d;
    if (!d) {
        if (b->n_dev == BTCTL_DEVS) return NULL;
        d = &b->dev[b->n_dev++];
        memset(d, 0, sizeof *d);
        memcpy(d->addr, addr, 17);
    }
    snprintf(d->name, sizeof d->name, "%s", name);
    return d;
}

void btctl_forget(btctl_t *b, const char *addr)
{
    btctl_dev_t *d = find_dev(b, addr);
    if (!d) return;
    memmove(d, d + 1, (size_t)(&b->dev[b->n_dev] - (d + 1)) * sizeof *d);
    b->n_dev--;
}

const btctl_dev_t *btctl_seen(const btctl_t *b)
{
    for (int i = 0; i < b->n_dev; i++)
        if (b->dev[i].seen) return &b->dev[i];
    return NULL;
}

/* "Device 주소 ..."가 든 줄. tag는 그 앞의 꼬리표의 첫 글자(N, C, D)이고 꼬리표가 없으면 0이다 */
static void device_line(btctl_t *b, char tag, const char *addr, const char *rest)
{
    if (tag == 'D') { btctl_forget(b, addr); return; }
    if (tag == 'C') {
        btctl_dev_t *d = find_dev(b, addr);
        if (strncmp(rest, "RSSI: ", 6) == 0) {
            if (d && b->discovering) d->seen = 1;
        } else if (strncmp(rest, "Name: ", 6) == 0 || strncmp(rest, "Alias: ", 7) == 0) {
            int was = d != NULL;
            d = note_dev(b, addr, strchr(rest, ' ') + 1);
            if (d && !was && b->discovering) d->seen = 1;        /* 이름 없이 먼저 보였던 기기다 */
        }
        return;
    }
    if (strcmp(rest, "not available") == 0) {                    /* 모르는 주소에 pair를 보냈다 */
        b->pair = -1;
        snprintf(b->pair_why, sizeof b->pair_why, "NotAvailable");
        return;
    }
    if (rest[0] == '(' || rest[0] == '\0') return;               /* 기기 정보의 첫 줄: "Device 주소 (public)" */
    btctl_dev_t *d = note_dev(b, addr, rest);
    if (d && tag == 'N' && b->discovering) d->seen = 1;
}

static void parse_line(btctl_t *b, char *s)
{
    const char *p;
    clean(s);
    if (strstr(s, "(yes/no)")) b->ask = 1;
    if (strstr(s, "Invalid argument")) b->bad_arg = 1;
    if (strstr(s, "Waiting to connect to bluetoothd")) b->waiting = 1;
    if (strstr(s, "No default controller available")) { b->adapter = 0; b->powered = -1; b->waiting = 0; }
    if (strstr(s, "Discovery started")) b->discovering = 1;
    if (strstr(s, "Discovery stopped")) b->discovering = 0;
    if (strstr(s, "Pairing successful")) b->pair = 1;
    if ((p = strstr(s, "Failed to pair: ")) != NULL) {
        const char *why = strrchr(p, '.');                       /* org.bluez.Error.까닭 */
        why = why ? why + 1 : p + 16;
        b->pair = strcmp(why, "AlreadyExists") == 0 ? 1 : -1;
        snprintf(b->pair_why, sizeof b->pair_why, "%s", why);
    }
    if ((p = strstr(s, "Controller ")) != NULL && is_addr(p + 11)) {
        if (p - s >= 6 && strncmp(p - 6, "[DEL] ", 6) == 0) { b->adapter = 0; b->powered = -1; b->discovering = 0; return; }
        b->adapter = 1;
        b->waiting = 0;
    }
    if (strstr(s, "Powered: yes")) b->powered = 1;
    if (strstr(s, "Powered: no")) { b->powered = 0; b->discovering = 0; }
    if ((p = strstr(s, "Device ")) != NULL && is_addr(p + 7)) {
        char tag = 0;
        if (p - s >= 6 && p[-1] == ' ' && p[-2] == ']' && p[-6] == '[') tag = p[-5];
        device_line(b, tag, p + 7, p[24] == ' ' ? p + 25 : p + 24);
    }
}

void btctl_feed(btctl_t *b, const char *bytes, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        char c = bytes[i];
        if (c == '\n') {
            b->line[b->len] = '\0';
            if (!b->skip) parse_line(b, b->line);
            b->len = 0;
            b->skip = 0;
        } else if (b->len + 1 < sizeof b->line) {
            b->line[b->len++] = c;
        } else {
            b->skip = 1;                                         /* 한 줄이 너무 길다: 그 줄은 버린다 */
        }
    }
    /* 묻는 말은 줄을 끝내지 않고 답을 기다린다. 줄이 끝나기 전에도 알아본다 */
    if (b->len > 0 && !b->skip) {
        b->line[b->len] = '\0';
        if (strstr(b->line, "(yes/no)")) { b->ask = 1; b->len = 0; }
    }
}

/* ---- 프로세스 ----------------------------------------------------------------------------- */
int btctl_spawn(btctl_t *b, const char *prog)
{
    int to[2], from[2];
    btctl_init(b);
    if (!prog) prog = "bluetoothctl";
    if (pipe2(to, O_CLOEXEC) != 0) return -1;
    if (pipe2(from, O_CLOEXEC) != 0) { close(to[0]); close(to[1]); return -1; }
    pid_t pid = fork();
    if (pid < 0) {
        close(to[0]); close(to[1]); close(from[0]); close(from[1]);
        return -1;
    }
    if (pid == 0) {
        /* 자식: 파이프를 표준 입출력으로 삼고 프로그램으로 바뀐다. dup2로 만든 번호는 exec 뒤에도 열려 있고
         * 원래의 파이프 번호와 부모의 다른 파일들은 O_CLOEXEC라 닫힌다. 부모가 무시하던 SIGPIPE는 되돌린다 */
        signal(SIGPIPE, SIG_DFL);
        if (dup2(to[0], STDIN_FILENO) < 0 || dup2(from[1], STDOUT_FILENO) < 0 || dup2(from[1], STDERR_FILENO) < 0) _exit(126);
        execlp(prog, prog, (char *)NULL);
        _exit(127);                                              /* 셸이 "명령을 찾지 못함"에 쓰는 값 */
    }
    close(to[0]);
    close(from[1]);
    int fl = fcntl(from[0], F_GETFL);
    if (fl >= 0) fcntl(from[0], F_SETFL, fl | O_NONBLOCK);
    b->pid = pid;
    b->in_fd = to[1];
    b->out_fd = from[0];
    return 0;
}

int btctl_send(btctl_t *b, const char *cmd)
{
    char line[160];
    if (b->in_fd < 0) return -1;
    int n = snprintf(line, sizeof line, "%s\n", cmd);
    if (n < 0 || n >= (int)sizeof line) return -1;
    for (int off = 0; off < n;) {
        ssize_t w = write(b->in_fd, line + off, (size_t)(n - off));
        if (w < 0 && errno == EINTR) continue;
        if (w <= 0) return -1;
        off += (int)w;
    }
    return 0;
}

int btctl_read(btctl_t *b)
{
    char buf[1024];
    if (b->out_fd < 0) return -1;
    for (;;) {
        ssize_t n = read(b->out_fd, buf, sizeof buf);
        if (n > 0) { btctl_feed(b, buf, (size_t)n); continue; }
        if (n < 0 && errno == EINTR) continue;
        if (n < 0 && errno == EAGAIN) return 0;
        return -1;                                               /* 파이프가 닫혔다: 자식이 끝났다 */
    }
}

int btctl_close(btctl_t *b)
{
    int st = 0, code = -1;
    if (b->in_fd >= 0) close(b->in_fd);                          /* 입력이 끝나면 bluetoothctl은 스스로 끝난다 */
    if (b->out_fd >= 0) close(b->out_fd);
    b->in_fd = b->out_fd = -1;
    if (b->pid <= 0) return -1;
    /* 0.3초 기다려 보고, 그래도 안 끝나면 끝내라고 하고, 0.3초 더 지나면 죽인다. 좀비를 남기지 않게 꼭 거둔다 */
    for (int i = 0; i < 60; i++) {
        pid_t r = waitpid(b->pid, &st, WNOHANG);
        if (r == b->pid) { code = WIFEXITED(st) ? WEXITSTATUS(st) : -1; break; }
        if (r < 0 && errno != EINTR) break;
        if (i == 30) kill(b->pid, SIGTERM);
        if (i == 59) { kill(b->pid, SIGKILL); waitpid(b->pid, &st, 0); break; }
        struct timespec ts = { 0, 10 * 1000000L };
        nanosleep(&ts, NULL);
    }
    b->pid = -1;
    return code;
}
