/* 방 만들기와 방 참가(ui/room.c): 윈도우 프로그램은 가짜 프로그램으로, 서버는 진짜(build/dev/server)로 본다.
 *   방 번호   room_code, room_resolve가 맞게 풀고 틀린 것을 거르는가
 *   이름      파일에서 읽고, 키로 고치고(한글은 UTF-8의 바이트가 하나씩 온다), 적어 두는가
 *   방 만들기 서버를 띄우는가(이미 떠 있으면 그것을 쓰는가, 실행 파일이 없으면 FAIL인가), 주소를 알아내는가, WSL이면 표시
 *             파일을 만들고 포트를 여는 관리자 스크립트를 맞게 싸서 띄우는가(허락함, 거절함, 답이 없음), 끝낼 때 다 거두는가
 *   방 참가   UDP로 물어 이 컴퓨터의 서버를 찾는가, 답이 끊긴 방을 지우는가, 친 방 번호로 들어가는가
 *   화면      안내 세 줄과 알림이 236픽셀(한글 12, 영문 6)을 넘지 않는가. 밟는 틱과 누르는 키마다 본다
 * 가짜 powershell, netsh(tests/fake_room_powershell.c, fake_room_netsh.c)는 받은 명령을 한 파일에 한 줄씩 적는다.
 * 뜨기만 하고 포트를 열지 않는 서버는 tests/fake_room_server.c다.
 * 서버의 포트는 4761이다(다른 검사는 4620, 4720~4730). 시간은 실제로 흐른다. 긴 한도(15초, 40초)는 시계를 앞으로 돌려 본다 */
#include "ui/room.h"
#include "ui/ui_internal.h"
#include "protocol.h"
#include "t.h"

#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <net/if.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

/* ui/room.c: 주소 후보 가운데 고르는 부분(room.h에는 없다. 검사가 직접 부른다) */
int room_pick_ip(const uint32_t *addr, const unsigned *flags, int n);

#define PORT       4761
#define PORT_ARG   "--port=4761"
#define SERVER     "build/dev/server"
#define FAKE_PS    FAKE_DIR "/fake_room_powershell"
#define FAKE_NETSH FAKE_DIR "/fake_room_netsh"
#define ADDR_CMD   "powershell -NoProfile -Command (Get-NetIPConfiguration | Where-Object { $_.IPv4DefaultGateway -and " \
                   "$_.NetAdapter.Status -eq 'Up' } | Select-Object -First 1).IPv4Address.IPAddress\n"
#define ASK_CMD    "powershell -NoProfile -Command Start-Process powershell -Verb RunAs -WindowStyle Hidden " \
                   "-ArgumentList '-NoProfile','-EncodedCommand','"
#define SHOW_CMD   "netsh interface portproxy show v4tov4\n"

static char log_path[64], proxy_path[64], name_path[64], mk_dir[64], srv_log[64], leak_path[64], marker_want[96];
static int64_t skew;                     /* 시계를 앞으로 돌린 만큼 */
static char trace[160];                  /* run_to가 밟은 걸음들(예: "SERVER ADDR READY") */
static long views;                       /* 너비를 잰 화면의 수 */

static const char *const step_name[] = { "IDLE", "SERVER", "ADDR", "PORT", "READY", "FAIL" };

static int64_t now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000 + skew;
}

/* ---- 화면의 너비 ------------------------------------------------------------------------- */
/* 글자 칸 화면에서의 너비(픽셀): 한글 음절 12, ASCII 6. 글꼴에 없을 수 있는 그 밖의 글자는 넘치는 것으로 친다 */
static int px(const char *s)
{
    const unsigned char *p = (const unsigned char *)s;
    int w = 0;
    while (*p) {
        if (*p < 0x80) { w += 6; p++; continue; }
        if ((p[0] & 0xF0) != 0xE0 || (p[1] & 0xC0) != 0x80 || (p[2] & 0xC0) != 0x80) return 1000;
        int c = ((p[0] & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F);
        if (c < 0xAC00 || c > 0xD7A3) return 1000;
        w += 12;
        p += 3;
    }
    return w;
}

/* 지금 상태의 화면을 만들어 안내와 알림의 너비를 잰다. 넘친 글자열은 처음 한 번만 찍는다 */
static void see(const room_t *r)
{
    static char last_bad[96];
    room_view_t v;
    room_view(r, now_ms(), &v);
    views++;
    for (int i = 0; i < 4; i++) {
        const char *s = i < 3 ? v.say[i] : v.note;
        if (px(s) <= 236) continue;
        t_fail++;
        if (strcmp(last_bad, s) != 0) printf("  236픽셀을 넘음(%d): %s\n", px(s), s);
        snprintf(last_bad, sizeof last_bad, "%s", s);
    }
}

/* 화면의 안내 세 줄 가운데 이 글자열이 든 줄이 있는가 */
static int says(const room_t *r, const char *want)
{
    room_view_t v;
    room_view(r, now_ms(), &v);
    for (int i = 0; i < 3; i++)
        if (strstr(v.say[i], want)) return 1;
    return 0;
}

/* ---- 밟기 -------------------------------------------------------------------------------- */
static void tick(room_t *r)
{
    room_tick(r, now_ms());
    see(r);
}

static int key(room_t *r, int code)
{
    int k = room_key(r, code, now_ms());
    see(r);
    return k;
}

/* 한 바이트씩 키로 친다(한글은 UTF-8의 바이트가 하나씩) */
static void type(room_t *r, const char *s)
{
    while (*s) key(r, (unsigned char)*s++);
}

static void erase(room_t *r, int n)
{
    while (n-- > 0) key(r, 0x7f);
}

/* 그 걸음이 될 때까지 밟는다(ms까지). 밟은 걸음을 trace에 적는다 */
static int run_to(room_t *r, room_host_step_t want, int ms)
{
    room_host_step_t last = r->step;
    snprintf(trace, sizeof trace, "%s", step_name[last]);
    for (int64_t end = now_ms() + ms;; usleep(2000)) {
        tick(r);
        if (r->step != last) {
            size_t n = strlen(trace);
            last = r->step;
            snprintf(trace + n, sizeof trace - n, " %s", step_name[last]);
        }
        if (last == want) return 1;
        if (now_ms() >= end) return 0;
    }
}

static void run_for(room_t *r, int ms)
{
    for (int64_t end = now_ms() + ms; now_ms() < end; usleep(2000)) tick(r);
}

static int traced(const char *want)
{
    if (strcmp(trace, want) == 0) return 1;
    printf("  걸음: %s (바란 것: %s)\n", trace, want);
    return 0;
}

/* ---- 둘레 -------------------------------------------------------------------------------- */
static const char *slurp(const char *path)
{
    static char buf[32768];
    buf[0] = '\0';
    FILE *f = fopen(path, "r");
    if (f) {
        size_t n = fread(buf, 1, sizeof buf - 1, f);
        buf[n] = '\0';
        fclose(f);
    }
    return buf;
}

static void spit(const char *path, const char *s)
{
    FILE *f = fopen(path, "w");
    if (f) { fputs(s, f); fclose(f); }
}

/* 명령 기록에 이 글자열이 몇 번 나오나 */
static int count(const char *want)
{
    int n = 0;
    for (const char *s = slurp(log_path); (s = strstr(s, want)) != NULL; s += strlen(want)) n++;
    return n;
}

/* 명령 기록에서 prefix로 시작하는 줄의 수 */
static int lines(const char *prefix)
{
    int n = 0;
    for (const char *s = slurp(log_path); *s;) {
        if (strncmp(s, prefix, strlen(prefix)) == 0) n++;
        const char *e = strchr(s, '\n');
        if (!e) break;
        s = e + 1;
    }
    return n;
}

/* 가짜 프로그램이 받은 것을 적는 일은 따로 도는 프로세스가 한다. 컴퓨터가 바쁘면 늦으므로, 그 줄이 적힐 때까지
 * (ms까지) 걸음을 옮기며 기다렸다가 센다 */
static int lines_within(room_t *r, const char *prefix, int ms)
{
    for (int64_t end = now_ms() + ms; lines(prefix) == 0 && now_ms() < end; usleep(2000)) tick(r);
    return lines(prefix);
}

/* 자식이 하나도 남지 않았다(좀비도 없다) */
static int no_children(void) { return waitpid(-1, NULL, WNOHANG) < 0 && errno == ECHILD; }

static int can_connect(void)
{
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(PORT), .sin_addr = { htonl(INADDR_LOOPBACK) } };
    int fd = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    int ok = fd >= 0 && connect(fd, (struct sockaddr *)&a, sizeof a) == 0;
    if (fd >= 0) close(fd);
    return ok;
}

/* 남이 띄운 서버(검사가 직접 띄운다). 접속이 될 때까지 기다린다 */
static pid_t foreign_server(void)
{
    pid_t pid = fork();
    if (pid == 0) {
        int nul = open("/dev/null", O_RDWR);
        dup2(nul, 0); dup2(nul, 1); dup2(nul, 2);
        execl(SERVER, SERVER, PORT_ARG, "--brain=fast", (char *)NULL);
        _exit(127);
    }
    for (int i = 0; i < 300 && !can_connect(); i++) usleep(10000);
    return pid;
}

static void end_server(pid_t pid)
{
    kill(pid, SIGTERM);
    while (waitpid(pid, NULL, 0) < 0 && errno == EINTR) {}
}

/* 이 포트로 뜬 프로세스의 수(/proc/<pid>/cmdline에 --port=4761이 있는 것) */
static int servers_on_port(void)
{
    DIR *d = opendir("/proc");
    struct dirent *e;
    int n = 0;
    if (!d) return -1;
    while ((e = readdir(d)) != NULL) {
        char path[300], buf[1024];
        if (e->d_name[0] < '0' || e->d_name[0] > '9') continue;
        snprintf(path, sizeof path, "/proc/%s/cmdline", e->d_name);
        int fd = open(path, O_RDONLY | O_CLOEXEC);
        if (fd < 0) continue;
        ssize_t k = read(fd, buf, sizeof buf - 1);
        close(fd);
        if (k <= 0) continue;
        buf[k] = '\0';
        for (ssize_t i = 0; i < k; i += (ssize_t)strlen(buf + i) + 1)
            if (strcmp(buf + i, PORT_ARG) == 0) n++;
    }
    closedir(d);
    return n;
}

/* /proc/<pid>/<what>이 가리키는 곳 */
static const char *link_of(pid_t pid, const char *what)
{
    static char buf[512];
    char path[96];
    snprintf(path, sizeof path, "/proc/%d/%s", (int)pid, what);
    ssize_t n = readlink(path, buf, sizeof buf - 1);
    buf[n > 0 ? n : 0] = '\0';
    return buf;
}

/* 가짜 netsh가 보여 줄 portproxy 목록에서 이 포트(listen 0.0.0.0:4761)의 줄을 "0.0.0.0 4761 주소 포트"로. 없으면 "" */
static const char *proxy_entry(void)
{
    static char found[160];
    found[0] = '\0';
    for (const char *s = slurp(proxy_path); *s;) {
        char a[32], b[32], c[64], d[32], more[8];
        char line[256];
        size_t n = strcspn(s, "\n");
        snprintf(line, sizeof line, "%.*s", (int)(n < sizeof line ? n : sizeof line - 1), s);
        if (sscanf(line, "%31s %31s %63s %31s %7s", a, b, c, d, more) == 4 && strcmp(a, "0.0.0.0") == 0 && strcmp(b, "4761") == 0)
            snprintf(found, sizeof found, "%s %s %s %s", a, b, c, d);
        s += n;
        if (*s) s++;
    }
    return found;
}

/* 표시 파일을 지운 뒤 (가짜) 관리자 스크립트가 따라올 때까지, 이 포트의 줄이 want가 될 때까지 기다린다 */
static int proxy_becomes(const char *want, int ms)
{
    for (int64_t end = now_ms() + ms;; usleep(5000)) {
        if (strcmp(proxy_entry(), want) == 0) return 1;
        if (now_ms() >= end) {
            printf("  portproxy 줄: \"%s\" (바란 것: \"%s\")\n", proxy_entry(), want);
            return 0;
        }
    }
}

static void scene(const char *ps, const char *ip, const char *hang)
{
    unlink(log_path);
    unlink(proxy_path);
    setenv("FAKE_ROOM_PS", ps, 1);
    setenv("FAKE_ROOM_IP", ip, 1);
    setenv("FAKE_HANG", hang, 1);
    skew = 0;
}

static room_hooks_t hooks(int wsl)
{
    return (room_hooks_t){ .server = SERVER, .name_path = name_path, .powershell = FAKE_PS, .netsh = FAKE_NETSH,
                           .marker_dir = mk_dir, .distro = "Test-Distro", .wsl = wsl, .port = PORT, .find_port = PORT };
}

/* ---- 관리자 스크립트 풀기 ------------------------------------------------------------------ */
static int b64val(int c)
{
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    return c == '+' ? 62 : c == '/' ? 63 : -1;
}

/* 명령 기록에서 마지막으로 띄운 관리자 스크립트(-EncodedCommand 뒤의 base64)를 풀어 out에 담는다.
 * base64가 바르지 않거나, UTF-16LE가 아니거나, ASCII가 아닌 글자가 있으면 0 */
static int elevated_script(char *out, size_t cap)
{
    static unsigned char raw[16384];
    const char *s = slurp(log_path), *p = NULL;
    for (const char *q = s; (q = strstr(q, "'-EncodedCommand','")) != NULL; q++) p = q + strlen("'-EncodedCommand','");
    if (!p) return 0;
    size_t n = strcspn(p, "'"), m = 0;
    unsigned acc = 0;
    int bits = 0, pad = 0;
    if (n == 0 || n % 4 != 0) return 0;
    for (size_t i = 0; i < n; i++) {
        if (p[i] == '=') { pad++; continue; }
        int v = b64val(p[i]);
        if (v < 0 || pad) return 0;
        acc = ((acc << 6) | (unsigned)v) & 0xffffff;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            if (m < sizeof raw) raw[m++] = (unsigned char)(acc >> bits);
        }
    }
    if (pad > 2 || m % 2 != 0) return 0;
    size_t k = 0;
    for (size_t i = 0; i < m; i += 2) {
        int c = raw[i] | raw[i + 1] << 8;
        if (c == 0 || c >= 0x80 || k + 1 >= cap) return 0;
        out[k++] = (char)c;
    }
    out[k] = '\0';
    return 1;
}

/* ---- 방 번호 ----------------------------------------------------------------------------- */
static int resolves(const char *typed, const char *my_ip, const char *want)
{
    char out[ROOM_IP_CAP];
    memset(out, 'z', sizeof out);
    int ok = room_resolve(typed, my_ip, out, sizeof out);
    if (want ? ok && strcmp(out, want) == 0 : !ok && out[0] == '\0') return 1;
    printf("  room_resolve(\"%s\", \"%s\") = %d \"%.*s\" (바란 것: %s)\n", typed ? typed : "(NULL)", my_ip ? my_ip : "(NULL)",
           ok, (int)sizeof out, out, want ? want : "0");
    return 0;
}

static int coded(const char *ip, const char *want)
{
    char out[ROOM_IP_CAP];
    memset(out, 'z', sizeof out);
    int ok = room_code(ip, out, sizeof out);
    if (want ? ok && strcmp(out, want) == 0 : !ok && out[0] == '\0') return 1;
    printf("  room_code(\"%s\") = %d \"%.*s\" (바란 것: %s)\n", ip ? ip : "(NULL)", ok, (int)sizeof out, out, want ? want : "0");
    return 0;
}

/* ---- 이 컴퓨터의 주소 ---------------------------------------------------------------------- */
/* 기본 경로가 나가는 인터페이스의 주소(검사가 따로 구한다: UDP 소켓을 바깥에 connect하고 getsockname). 길이 없으면 0 */
static int route_ip(char *out, size_t cap)
{
    struct sockaddr_in to = { .sin_family = AF_INET, .sin_port = htons(53) }, me;
    socklen_t len = sizeof me;
    int fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0), ok;
    inet_pton(AF_INET, "1.1.1.1", &to.sin_addr);
    ok = fd >= 0 && connect(fd, (struct sockaddr *)&to, sizeof to) == 0 && getsockname(fd, (struct sockaddr *)&me, &len) == 0;
    if (fd >= 0) close(fd);
    return ok && inet_ntop(AF_INET, &me.sin_addr, out, (socklen_t)cap) != NULL;
}

/* 방이 쓰는 이 컴퓨터의 주소: 네 마디의 바른 IPv4이고 127.x가 아니며, 기본 경로가 있으면 그 주소다(없으면 대신 고른 것) */
static int good_local(const char *ip)
{
    char want[ROOM_IP_CAP], code[ROOM_IP_CAP];
    if (!room_code(ip, code, sizeof code) || strncmp(ip, "127.", 4) == 0) {
        printf("  이 컴퓨터의 주소가 이상함: \"%s\"\n", ip);
        return 0;
    }
    if (route_ip(want, sizeof want) && strcmp(ip, want) != 0) {
        printf("  이 컴퓨터의 주소: %s (기본 경로의 주소: %s)\n", ip, want);
        return 0;
    }
    return 1;
}

#define IP4(a, b, c, d) ((uint32_t)(a) << 24 | (uint32_t)(b) << 16 | (uint32_t)(c) << 8 | (uint32_t)(d))

/* 기본 경로가 없을 때 후보 가운데 고르기: 선이 이어진 것만, 그 가운데 사설 주소 먼저, 같으면 먼저 온 것 */
static void test_pick(void)
{
    enum { DOWN = 0, UP = IFF_UP, RUN = IFF_UP | IFF_RUNNING, LO = IFF_UP | IFF_RUNNING | IFF_LOOPBACK };
    /* 선이 없는 사설 다리(docker0, virbr0)는 선이 이어진 공인 주소(학교 망)에 진다 */
    const uint32_t a1[] = { IP4(127, 0, 0, 1), IP4(172, 17, 0, 1), IP4(192, 168, 122, 1), IP4(155, 230, 25, 7) };
    const unsigned f1[] = { LO, UP, UP, RUN };
    T_EQ_INT(room_pick_ip(a1, f1, 4), 3);
    /* 둘 다 이어져 있으면 사설 주소가 앞선다 */
    const uint32_t a2[] = { IP4(155, 230, 25, 7), IP4(192, 168, 0, 7) };
    const unsigned f2[] = { RUN, RUN };
    T_EQ_INT(room_pick_ip(a2, f2, 2), 1);
    /* 사설끼리, 공인끼리는 먼저 온 것 */
    const uint32_t a3[] = { IP4(10, 0, 0, 5), IP4(192, 168, 0, 7), IP4(172, 20, 1, 1) };
    const unsigned f3[] = { RUN, RUN, RUN };
    T_EQ_INT(room_pick_ip(a3, f3, 3), 0);
    const uint32_t a4[] = { IP4(155, 230, 25, 7), IP4(8, 8, 4, 4) };
    T_EQ_INT(room_pick_ip(a4, f2, 2), 0);
    /* 꺼진 것, 선이 없는 것, 루프백(WSL은 lo에 10.255.255.254를 둔다), 127.x, 0.0.0.0은 고르지 않는다 */
    const uint32_t a5[] = { IP4(192, 168, 0, 7), IP4(10, 1, 1, 1), IP4(10, 255, 255, 254), IP4(127, 0, 0, 2), 0 };
    const unsigned f5[] = { DOWN, UP, LO, RUN, RUN };
    T_EQ_INT(room_pick_ip(a5, f5, 5), -1);
    T_EQ_INT(room_pick_ip(NULL, NULL, 0), -1);
}

static void test_code(void)
{
    T_CHECK(coded("192.168.0.12", "0.12"));
    T_CHECK(coded("10.0.3.12", "3.12"));
    T_CHECK(coded("172.16.255.255", "255.255"));
    T_CHECK(coded("", NULL));
    T_CHECK(coded(NULL, NULL));
    T_CHECK(coded("192.168.0", NULL));
    T_CHECK(coded("192.168.0.256", NULL));
    T_CHECK(coded("192.168..12", NULL));
    T_CHECK(coded("192.168.0.12.", NULL));
    T_CHECK(coded("1.2.3.4.5", NULL));
    T_CHECK(coded("a.b.c.d", NULL));
    T_CHECK(coded(" 192.168.0.12", NULL));
    char small[8];
    memset(small, 'z', sizeof small);
    T_EQ_INT(room_code("192.168.100.200", small, 7), 0);           /* "100.200"과 끝의 0은 8바이트 */
    T_CHECK(small[0] == '\0' && small[7] == 'z');
    T_EQ_INT(room_code("192.168.100.200", small, 8), 1);
    T_CHECK(strcmp(small, "100.200") == 0);

    T_CHECK(resolves("12", "192.168.0.7", "192.168.0.12"));
    T_CHECK(resolves("0.12", "192.168.0.7", "192.168.0.12"));
    T_CHECK(resolves("3.12", "192.168.0.7", "192.168.3.12"));
    T_CHECK(resolves("1.3.12", "192.168.0.7", "192.1.3.12"));
    T_CHECK(resolves("192.168.0.12", "192.168.0.7", "192.168.0.12"));
    T_CHECK(resolves("10.0.3.12", "", "10.0.3.12"));               /* 네 마디면 내 주소는 필요 없다 */
    T_CHECK(resolves("10.0.3.12", NULL, "10.0.3.12"));
    T_CHECK(resolves("0", "192.168.0.7", "192.168.0.0"));
    T_CHECK(resolves("12", "", NULL));                             /* 앞부분이 필요한데 내 주소를 모른다 */
    T_CHECK(resolves("12", NULL, NULL));
    T_CHECK(resolves("12", "192.168.0", NULL));
    T_CHECK(resolves("", "192.168.0.7", NULL));
    T_CHECK(resolves(NULL, "192.168.0.7", NULL));
    T_CHECK(resolves("256", "192.168.0.7", NULL));
    T_CHECK(resolves("1234", "192.168.0.7", NULL));
    T_CHECK(resolves("1..2", "192.168.0.7", NULL));
    T_CHECK(resolves("a.b", "192.168.0.7", NULL));
    T_CHECK(resolves("1.2.3.4.5", "192.168.0.7", NULL));
    T_CHECK(resolves("12.", "192.168.0.7", NULL));
    T_CHECK(resolves(".12", "192.168.0.7", NULL));
    T_CHECK(resolves("+12", "192.168.0.7", NULL));
    T_CHECK(resolves("-1", "192.168.0.7", NULL));
    T_CHECK(resolves(" 12", "192.168.0.7", NULL));
    T_CHECK(resolves("12 ", "192.168.0.7", NULL));
    char out[16];
    memset(out, 'z', sizeof out);
    T_EQ_INT(room_resolve("12", "192.168.0.7", out, 12), 0);       /* "192.168.0.12"와 끝의 0은 13바이트 */
    T_CHECK(out[0] == '\0' && out[12] == 'z');
    T_EQ_INT(room_resolve("12", "192.168.0.7", out, 13), 1);
    T_CHECK(strcmp(out, "192.168.0.12") == 0);
    T_EQ_INT(room_resolve("12", "192.168.0.7", out, 0), 0);
}

/* ---- 이름 -------------------------------------------------------------------------------- */
static void test_name(void)
{
    scene("accept", "", "");
    unlink(name_path);
    room_hooks_t h = hooks(0);
    h.server = "tests/no_such_server";                   /* 뒤에서 도는 방 만들기는 실패해도 된다 */
    room_t r;
    room_init(&r, &h);
    T_CHECK(r.name[0] == '\0');
    T_EQ_INT(r.editing, 0);

    /* 이름이 없으면 이름부터 묻는다 */
    room_host_begin(&r, now_ms());
    T_EQ_INT(r.mode, ROOM_HOST);
    T_EQ_INT(r.editing, 1);
    T_CHECK(r.edit[0] == '\0');
    T_CHECK(says(&r, "ENTER"));
    type(&r, "Jin");
    T_CHECK(strcmp(r.edit, "Jin") == 0);
    type(&r, "진석");                                     /* UTF-8의 바이트가 하나씩 온다 */
    T_CHECK(strcmp(r.edit, "Jin진석") == 0);
    key(&r, 0x7f);                                       /* 백스페이스는 한 글자(3바이트)를 지운다 */
    T_CHECK(strcmp(r.edit, "Jin진") == 0);
    key(&r, 8);
    T_CHECK(strcmp(r.edit, "Jin") == 0);
    key(&r, IN_K_UP); key(&r, IN_K_LEFT); key(&r, '\t'); key(&r, 0x1b); key(&r, 0x1ff);    /* 글자가 아닌 키 */
    T_CHECK(strcmp(r.edit, "Jin") == 0);
    T_EQ_INT(key(&r, 'q'), ROOM_STAY);                   /* 이름을 고치는 중에는 q도 글자다 */
    T_EQ_INT(key(&r, 'Q'), ROOM_STAY);
    T_EQ_INT(key(&r, 'N'), ROOM_STAY);
    T_CHECK(strcmp(r.edit, "JinqQN") == 0);
    T_EQ_INT(r.mode, ROOM_HOST);
    T_EQ_INT(r.editing, 1);
    erase(&r, 10);                                       /* 빈 뒤에 더 지워도 된다 */
    T_CHECK(r.edit[0] == '\0');

    /* 빈 이름, 빈칸뿐인 이름은 정하지 못한다 */
    T_EQ_INT(key(&r, '\r'), ROOM_STAY);
    T_EQ_INT(r.editing, 1);
    T_CHECK(r.name[0] == '\0');
    T_CHECK(r.note[0] != '\0');
    type(&r, "   ");
    key(&r, '\n');
    T_EQ_INT(r.editing, 1);
    T_CHECK(r.name[0] == '\0');
    erase(&r, 3);

    /* 앞뒤 빈칸은 떼고 정해서 적어 둔다 */
    type(&r, " 진석 ");
    T_EQ_INT(key(&r, '\r'), ROOM_STAY);
    T_EQ_INT(r.editing, 0);
    T_CHECK(strcmp(r.name, "진석") == 0);
    T_CHECK(strcmp(slurp(name_path), "진석\n") == 0);
    T_CHECK(r.note[0] == '\0' || strstr(r.note, "서버") != NULL);    /* 이름의 알림은 지운다(뒤의 방 만들기 알림은 남는다) */
    room_shutdown(&r);
    T_CHECK(no_children());

    /* 다시 열면 적어 둔 이름을 읽는다. N으로 고치면 지금 이름이 채워져 있다 */
    room_init(&r, &h);
    T_CHECK(strcmp(r.name, "진석") == 0);
    room_join_begin(&r, now_ms());
    T_EQ_INT(r.editing, 0);
    T_EQ_INT(key(&r, 'n'), ROOM_STAY);
    T_EQ_INT(r.editing, 1);
    T_CHECK(strcmp(r.edit, "진석") == 0);
    type(&r, "X");
    key(&r, '\r');
    T_CHECK(strcmp(r.name, "진석X") == 0);
    T_CHECK(strcmp(slurp(name_path), "진석X\n") == 0);
    key(&r, 'N');
    T_CHECK(strcmp(r.edit, "진석X") == 0);
    key(&r, 0x7f);
    key(&r, '\r');
    T_CHECK(strcmp(r.name, "진석") == 0);
    T_EQ_INT(r.mode, ROOM_JOIN);

    /* 넘치는 이름은 글자 경계에서 자른다(15바이트까지) */
    room_set_name(&r, "가나다라마바사");
    T_CHECK(strcmp(r.name, "가나다라마") == 0);
    T_CHECK(strcmp(slurp(name_path), "가나다라마\n") == 0);
    spit(name_path, "  abcdefghij가나다  \r\nsecond line\n");
    room_t r2;
    room_init(&r2, &h);
    T_CHECK(strcmp(r2.name, "abcdefghij가") == 0);
    spit(name_path, "\xff\xfe" "bad\n");                 /* UTF-8이 아니면 없는 것으로 */
    room_init(&r2, &h);
    T_CHECK(r2.name[0] == '\0');

    /* 치다가 넘칠 때: 다 들어가지 않는 글자는 바이트 하나도 받지 않는다 */
    room_set_name(&r, "");
    T_CHECK(r.name[0] == '\0');
    key(&r, 'n');
    T_EQ_INT(r.editing, 1);
    type(&r, "abcdefghijklmn");
    type(&r, "가");
    T_CHECK(strcmp(r.edit, "abcdefghijklmn") == 0);
    type(&r, "zy");
    T_CHECK(strcmp(r.edit, "abcdefghijklmnz") == 0);
    key(&r, '\r');
    T_CHECK(strcmp(r.name, "abcdefghijklmnz") == 0);

    /* 덜 온 글자는 ENTER에서 버린다. 덜 온 글자 뒤에 다른 글자가 오면 덜 온 것을 버린다 */
    key(&r, 'n');
    erase(&r, 15);
    type(&r, "AB");
    key(&r, 0xEA);                                       /* "가"의 첫 바이트만 */
    key(&r, '\r');
    T_CHECK(strcmp(r.name, "AB") == 0);
    key(&r, 'n');
    erase(&r, 2);
    key(&r, 0xEA);
    key(&r, 'C');
    key(&r, 0xBA);                                       /* 앞 바이트 없이 온 뒷 바이트 */
    T_CHECK(strcmp(r.edit, "C") == 0);
    key(&r, '\r');
    T_CHECK(strcmp(r.name, "C") == 0);
    room_shutdown(&r);

    /* 파일 자리가 없으면 적지 않는다 */
    h.name_path = NULL;
    spit(name_path, "keep\n");
    room_init(&r, &h);
    T_CHECK(r.name[0] == '\0');
    room_set_name(&r, "Other");
    T_CHECK(strcmp(r.name, "Other") == 0);
    T_CHECK(strcmp(slurp(name_path), "keep\n") == 0);
    room_shutdown(&r);
    unlink(name_path);
    T_CHECK(no_children());
}

/* ---- 방 만들기: 리눅스 -------------------------------------------------------------------- */
static void test_host_local(void)
{
    scene("accept", "", "");
    unlink(srv_log);
    int leak = open(leak_path, O_WRONLY | O_CREAT | O_TRUNC, 0600);     /* CLOEXEC가 아닌 번호: 서버에 새면 안 된다 */
    room_hooks_t h = hooks(0);
    h.server_log = srv_log;
    room_t r;
    room_init(&r, &h);
    T_EQ_INT(r.step, RH_IDLE);
    T_EQ_INT(r.mode, ROOM_NONE);
    T_EQ_INT(r.server_pid, -1);
    T_EQ_INT(r.pid, -1);
    T_EQ_INT(r.out_fd, -1);
    T_EQ_INT(r.find_fd, -1);
    T_EQ_INT(r.open, ROOM_PORT_NA);
    room_set_name(&r, "Host");

    room_host_begin(&r, now_ms());
    T_EQ_INT(r.step, RH_SERVER);
    T_EQ_INT(r.editing, 0);
    T_EQ_INT(run_to(&r, RH_READY, 3000), 1);
    T_CHECK(traced("SERVER ADDR READY"));
    T_CHECK(r.server_pid > 0);
    T_CHECK(r.server_pid > 0 && kill(r.server_pid, 0) == 0);
    T_CHECK(can_connect());
    T_EQ_INT(r.open, ROOM_PORT_NA);
    T_CHECK(r.marker[0] == '\0');
    T_CHECK(r.ip[0] != '\0');
    T_CHECK(good_local(r.ip));
    room_view_t v;
    char code[ROOM_IP_CAP];
    room_view(&r, now_ms(), &v);
    T_EQ_INT(room_code(r.ip, code, sizeof code), 1);
    T_CHECK(strcmp(v.code, code) == 0 && v.code[0] != '\0');
    T_CHECK(strcmp(v.ip, r.ip) == 0);
    T_EQ_INT(v.step, RH_READY);
    T_CHECK(says(&r, "방 번호"));
    T_CHECK(slurp(log_path)[0] == '\0');                 /* 윈도우 프로그램은 띄우지 않는다 */

    /* 띄운 서버: 인자, 표준 입력과 출력, 새지 않은 파일, 폴더 */
    pid_t sp = r.server_pid;
    char cmdline[128], cwd[512];
    snprintf(cmdline, sizeof cmdline, "/proc/%d/cmdline", (int)sp);
    int fd = open(cmdline, O_RDONLY | O_CLOEXEC);
    ssize_t k = fd >= 0 ? read(fd, cmdline, sizeof cmdline - 1) : -1;
    if (fd >= 0) close(fd);
#define ARGS SERVER "\0" PORT_ARG "\0--brain=real"                 /* /proc의 cmdline은 인자마다 끝에 0이 붙는다 */
    T_CHECK(k == (ssize_t)sizeof ARGS && memcmp(cmdline, ARGS, (size_t)k) == 0);
#undef ARGS
    T_CHECK(strcmp(link_of(sp, "fd/0"), "/dev/null") == 0);
    T_CHECK(strcmp(link_of(sp, "fd/1"), srv_log) == 0);
    T_CHECK(strcmp(link_of(sp, "fd/2"), srv_log) == 0);
    char fdname[16];
    snprintf(fdname, sizeof fdname, "fd/%d", leak);
    T_CHECK(strcmp(link_of(sp, fdname), leak_path) != 0);
    T_CHECK(getcwd(cwd, sizeof cwd) && strcmp(link_of(sp, "cwd"), cwd) == 0);

    /* 화면을 다시 열어도 아무것도 다시 하지 않는다 */
    room_host_begin(&r, now_ms());
    T_EQ_INT(r.step, RH_READY);
    T_EQ_INT(r.server_pid, sp);
    run_for(&r, 50);
    T_EQ_INT(r.step, RH_READY);

    /* N으로 이름을 고쳐도 방은 그대로 */
    T_EQ_INT(key(&r, 'n'), ROOM_STAY);
    T_CHECK(strcmp(r.edit, "Host") == 0);
    T_EQ_INT(key(&r, '\r'), ROOM_STAY);                  /* 이 ENTER는 이름을 정한다 */
    T_EQ_INT(r.editing, 0);
    T_EQ_INT(r.step, RH_READY);

    /* ENTER로 자기도 들어간다. 서버는 그대로 둔다 */
    T_EQ_INT(key(&r, '\r'), ROOM_GO);
    T_CHECK(strcmp(r.go_host, "127.0.0.1") == 0);
    T_EQ_INT(r.go_port, PORT);
    T_EQ_INT(r.server_pid, sp);
    T_EQ_INT(key(&r, 'Q'), ROOM_BACK);

    /* 끝: 서버를 끝내고 거둔다 */
    room_shutdown(&r);
    T_EQ_INT(r.server_pid, -1);
    T_EQ_INT(r.step, RH_IDLE);
    T_EQ_INT(r.mode, ROOM_NONE);
    T_CHECK(!can_connect());
    T_CHECK(waitpid(sp, NULL, WNOHANG) < 0 && errno == ECHILD);
    T_CHECK(kill(sp, 0) < 0);
    T_CHECK(no_children());
    T_CHECK(strstr(slurp(srv_log), "서버: 포트 4761에서 기다립니다") != NULL);
    T_CHECK(access("/tmp/ssp_ctl_4761", F_OK) != 0);    /* 서버가 SIGTERM으로 제대로 끝났다(자기 파일을 지웠다) */
    room_shutdown(&r);                                   /* 두 번 불러도 된다 */
    room_leave(&r);
    T_EQ_INT(r.server_pid, -1);
    T_CHECK(no_children());
    close(leak);
    unlink(leak_path);
    unlink(srv_log);

    /* 아무것도 시작하지 않은 채 끝내기 */
    room_t z;
    room_init(&z, &h);
    room_leave(&z);
    room_shutdown(&z);
    room_shutdown(&z);
    T_EQ_INT(z.find_fd, -1);
    T_CHECK(no_children());
}

/* 이 컴퓨터에 서버가 이미 떠 있다: 그것을 쓰고, 끝날 때 끄지 않는다 */
static void test_host_foreign(void)
{
    scene("accept", "", "");
    pid_t fp = foreign_server();
    T_CHECK(can_connect());
    room_hooks_t h = hooks(0);
    room_t r;
    room_init(&r, &h);
    room_set_name(&r, "Host");
    room_host_begin(&r, now_ms());
    T_EQ_INT(run_to(&r, RH_READY, 2000), 1);
    T_CHECK(traced("SERVER ADDR READY"));
    T_EQ_INT(r.server_pid, -1);
    T_EQ_INT(servers_on_port(), 1);                      /* 두 번째 서버를 띄우지 않았다 */
    T_EQ_INT(key(&r, '\r'), ROOM_GO);
    T_CHECK(strcmp(r.go_host, "127.0.0.1") == 0);
    room_leave(&r);
    room_shutdown(&r);
    T_CHECK(can_connect());
    T_CHECK(kill(fp, 0) == 0);
    end_server(fp);
    T_CHECK(!can_connect());
    T_CHECK(no_children());
}

/* 서버 실행 파일이 없다: FAIL. ENTER로 다시 해 본다 */
static void test_host_missing(void)
{
    scene("accept", "", "");
    room_hooks_t h = hooks(0);
    h.server = "tests/no_such_server";
    room_t r;
    room_init(&r, &h);
    room_set_name(&r, "Host");
    room_host_begin(&r, now_ms());
    T_EQ_INT(run_to(&r, RH_FAIL, 2000), 1);
    T_CHECK(traced("SERVER FAIL"));
    T_CHECK(r.note[0] != '\0');
    T_EQ_INT(r.server_pid, -1);
    T_CHECK(says(&r, "ENTER"));
    T_CHECK(no_children());
    T_EQ_INT(key(&r, '\r'), ROOM_STAY);
    T_EQ_INT(r.step, RH_SERVER);
    T_EQ_INT(run_to(&r, RH_FAIL, 2000), 1);
    T_CHECK(r.note[0] != '\0');
    T_CHECK(no_children());
    T_EQ_INT(key(&r, 'q'), ROOM_BACK);
    room_leave(&r);
    T_EQ_INT(r.step, RH_IDLE);
    T_EQ_INT(r.mode, ROOM_NONE);

    h.server = NULL;                                     /* 서버 자리를 받지 못했다 */
    room_init(&r, &h);
    room_set_name(&r, "Host");
    room_host_begin(&r, now_ms());
    T_EQ_INT(run_to(&r, RH_FAIL, 2000), 1);
    T_CHECK(r.note[0] != '\0');
    room_shutdown(&r);
    T_CHECK(!can_connect());
    T_CHECK(no_children());
}

/* 우리 서버가 혼자 끝났다: FAIL, ENTER로 다시 띄운다. 다시 연 화면에서 서버가 끝나 있으면 처음부터.
 * 뜨기는 했는데 6초 동안 포트를 열지 않는 서버는 죽이고 FAIL */
static void test_host_gone(void)
{
    scene("accept", "", "");
    room_hooks_t h = hooks(0);
    room_t r;
    room_init(&r, &h);
    room_set_name(&r, "Host");
    room_host_begin(&r, now_ms());
    T_EQ_INT(run_to(&r, RH_READY, 3000), 1);
    pid_t sp = r.server_pid;
    T_CHECK(sp > 0);
    kill(sp, SIGTERM);
    T_EQ_INT(run_to(&r, RH_FAIL, 2000), 1);
    T_CHECK(r.note[0] != '\0');
    T_EQ_INT(r.server_pid, -1);
    T_CHECK(no_children());
    T_EQ_INT(key(&r, '\r'), ROOM_STAY);
    T_EQ_INT(run_to(&r, RH_READY, 3000), 1);
    T_CHECK(r.server_pid > 0);
    T_CHECK(r.note[0] == '\0');
    T_EQ_INT(key(&r, '\r'), ROOM_GO);                    /* 게임에 들어간 동안 서버가 끝났다(틱이 오지 않는다) */
    kill(r.server_pid, SIGTERM);
    usleep(300000);
    room_host_begin(&r, now_ms());
    T_EQ_INT(r.step, RH_SERVER);
    T_EQ_INT(run_to(&r, RH_READY, 3000), 1);
    T_CHECK(r.server_pid > 0 && can_connect());
    room_shutdown(&r);
    T_CHECK(!can_connect());
    T_CHECK(no_children());

    h.server = FAKE_DIR "/fake_room_server";
    room_init(&r, &h);
    room_set_name(&r, "Host");
    room_host_begin(&r, now_ms());
    run_for(&r, 300);
    T_EQ_INT(r.step, RH_SERVER);
    T_CHECK(r.server_pid > 0);
    T_EQ_INT(lines_within(&r, "server " PORT_ARG " --brain=real\n", 3000), 1);
    skew += 6000;
    T_EQ_INT(run_to(&r, RH_FAIL, 1000), 1);
    T_CHECK(r.note[0] != '\0');
    T_EQ_INT(r.server_pid, -1);
    T_CHECK(no_children());
    room_shutdown(&r);
    skew = 0;
}

/* ---- 방 만들기: WSL ---------------------------------------------------------------------- */
/* 사람이 창에서 '예'를 눌렀다: 주소는 윈도우에서, 포트는 관리자 스크립트가 연다. 나가면 표시 파일을 지운다 */
static void test_host_wsl_accept(void)
{
    char script[8192], want[256];
    scene("accept", "192.168.0.77", "");
    room_hooks_t h = hooks(1);
    room_t r;
    room_init(&r, &h);
    room_set_name(&r, "Host");
    room_host_begin(&r, now_ms());
    T_EQ_INT(run_to(&r, RH_READY, 3000), 1);
    T_CHECK(traced("SERVER ADDR PORT READY"));
    T_CHECK(strcmp(r.ip, "192.168.0.77") == 0);
    T_EQ_INT(r.open, ROOM_PORT_OPEN);
    T_CHECK(strcmp(r.marker, marker_want) == 0);
    T_CHECK(access(marker_want, F_OK) == 0);             /* 방이 있는 동안 표시 파일이 있다 */
    room_view_t v;
    room_view(&r, now_ms(), &v);
    T_CHECK(strcmp(v.code, "0.77") == 0);
    T_EQ_INT(v.open, ROOM_PORT_OPEN);
    T_CHECK(says(&r, "방 번호"));
    T_CHECK(!says(&r, "이 컴퓨터에서만"));
    const char *ask = strstr(slurp(log_path), ADDR_CMD ASK_CMD);            /* 주소를 묻고 나서 창을 띄웠다 */
    T_CHECK(ask != NULL && strstr(ask, SHOW_CMD) != NULL);                  /* 확인은 창 뒤에 */
    T_EQ_INT(lines("powershell "), 2);
    T_EQ_INT(lines("netsh "), count(SHOW_CMD));

    /* 관리자 스크립트: portproxy를 더하고, 방화벽을 열고, 표시 파일이 있는 동안 기다렸다가 도로 닫는다 */
    T_EQ_INT(elevated_script(script, sizeof script), 1);
    T_CHECK(strstr(script, "netsh interface portproxy add v4tov4 listenport=4761 listenaddress=0.0.0.0 connectport=4761 "
                           "connectaddress=") != NULL);
    T_CHECK(strstr(script, "New-NetFirewallRule -DisplayName 'Super Syp Party (room)' -Direction Inbound -Protocol TCP "
                           "-LocalPort 4761 -Action Allow") != NULL);
    T_CHECK(strstr(script, "netsh interface portproxy delete v4tov4 listenport=4761 listenaddress=0.0.0.0") != NULL);
    T_CHECK(strstr(script, "Remove-NetFirewallRule -DisplayName 'Super Syp Party (room)'") != NULL);
    T_CHECK(strstr(script, "while (Test-Path") != NULL && strstr(script, "Start-Sleep -Seconds 2") != NULL);
    snprintf(want, sizeof want, "'\\\\wsl.localhost\\Test-Distro%s'", marker_want);
    for (char *p = want; *p; p++) if (*p == '/') *p = '\\';
    T_CHECK(strstr(script, want) != NULL);
    if (!strstr(script, want)) printf("  스크립트:\n%s\n  찾은 것: %s\n", script, want);
    /* 열린 것을 지우는 줄은 기다리는 줄 뒤에 있다 */
    const char *wait_at = strstr(script, "while (Test-Path"), *add_at = strstr(script, "portproxy add");
    T_CHECK(wait_at && add_at && add_at < wait_at && strstr(wait_at, "portproxy delete") != NULL);
    /* 전부터 있던 전달: 아무것도 바꾸기 전에 목록을 읽어 그 포트의 자료 줄을 꼴로(네 마디) 찾아 두고, 끝날 때 되돌린다 */
    const char *keep_at = strstr(script, "$old = $null"), *show_at = strstr(script, "netsh interface portproxy show v4tov4");
    const char *back_at = strstr(script, "if ($old) { netsh interface portproxy add v4tov4 listenport=4761 listenaddress=0.0.0.0 "
                                         "connectport=$($old[3]) connectaddress=$($old[2])");
    T_CHECK(keep_at && show_at && keep_at < show_at && show_at < strstr(script, "portproxy delete"));
    T_CHECK(strstr(script, "$f.Count -eq 4 -and $f[0] -eq '0.0.0.0' -and $f[1] -eq '4761'") != NULL);
    T_CHECK(back_at && wait_at && back_at > wait_at);
    T_CHECK(strncmp(script, "$m = ", 5) == 0);           /* 표시 파일을 보는 것이 먼저다 */

    char ours[64], wsl_ip[ROOM_IP_CAP] = "?";
    route_ip(wsl_ip, sizeof wsl_ip);
    snprintf(ours, sizeof ours, "0.0.0.0 4761 %s 4761", wsl_ip);
    T_CHECK(strcmp(proxy_entry(), ours) == 0);
    T_CHECK(r.server_pid > 0);
    T_CHECK(can_connect());
    T_EQ_INT(key(&r, '\r'), ROOM_GO);
    T_CHECK(strcmp(r.go_host, "127.0.0.1") == 0);
    T_EQ_INT(r.go_port, PORT);

    /* Q로 나갔다: 표시 파일을 지우고(관리자 스크립트가 포트를 닫는다) 서버를 끝낸다. 전에 없던 전달은 남지 않는다 */
    room_leave(&r);
    T_CHECK(access(marker_want, F_OK) != 0);
    T_CHECK(r.marker[0] == '\0');
    T_EQ_INT(r.server_pid, -1);
    T_EQ_INT(r.step, RH_IDLE);
    T_CHECK(!can_connect());
    T_CHECK(proxy_becomes("", 1500));
    T_CHECK(no_children());
}

/* 사람이 손으로 넣어 둔 전달(같은 열쇠: listenport=4761 listenaddress=0.0.0.0, 다른 주소와 포트)이 있다: 방이 있는 동안은
 * 우리 것으로 바뀌고, 방을 닫으면 그 줄이 그대로 돌아온다. 다른 포트의 줄은 건드리지 않는다 */
static void test_host_wsl_restore(void)
{
    char ours[64], wsl_ip[ROOM_IP_CAP] = "?";
    route_ip(wsl_ip, sizeof wsl_ip);
    snprintf(ours, sizeof ours, "0.0.0.0 4761 %s 4761", wsl_ip);
    scene("accept", "192.168.0.77", "");
    spit(proxy_path, "0.0.0.0         4800        10.0.0.9        4800\r\n0.0.0.0         4761        192.168.9.9     4999\r\n");
    room_hooks_t h = hooks(1);
    room_t r;
    room_init(&r, &h);
    room_set_name(&r, "Host");
    room_host_begin(&r, now_ms());
    T_EQ_INT(run_to(&r, RH_READY, 3000), 1);
    T_EQ_INT(r.open, ROOM_PORT_OPEN);
    T_CHECK(strcmp(proxy_entry(), ours) == 0);
    T_CHECK(strstr(slurp(proxy_path), "0.0.0.0         4800        10.0.0.9        4800\r\n") != NULL);
    room_leave(&r);
    T_CHECK(proxy_becomes("0.0.0.0 4761 192.168.9.9 4999", 1500));
    T_CHECK(strstr(slurp(proxy_path), "0.0.0.0         4800        10.0.0.9        4800\r\n") != NULL);
    T_CHECK(!can_connect());
    T_CHECK(no_children());
}

/* 사람이 '아니요'를 눌렀다. 이름부터 정하는 중에는 창을 띄우지 않는다 */
static void test_host_wsl_refuse(void)
{
    scene("refuse", "1.2.3 300.1.1.1 192.168.0.77 10.0.0.1", "");      /* 주소처럼 생긴 것 가운데 첫 바른 것 */
    /* 남아 있던 줄: 포트가 같지만 옛 주소, 숫자만 비슷한 포트. 어느 것도 이번에 연 것이 아니다 */
    spit(proxy_path, "0.0.0.0         4761        10.9.9.9        4761\r\n0.0.0.0         47610       10.9.9.9        47610\r\n");
    unlink(name_path);
    room_hooks_t h = hooks(1);
    room_t r;
    room_init(&r, &h);
    room_host_begin(&r, now_ms());
    T_EQ_INT(r.editing, 1);
    T_EQ_INT(run_to(&r, RH_PORT, 3000), 1);
    run_for(&r, 300);
    T_EQ_INT(r.step, RH_PORT);
    T_EQ_INT(count("Start-Process"), 0);
    T_CHECK(r.marker[0] == '\0');
    T_CHECK(says(&r, "ENTER"));
    type(&r, "Sun");
    key(&r, '\r');
    T_EQ_INT(r.editing, 0);
    T_EQ_INT(run_to(&r, RH_READY, 3000), 1);
    T_CHECK(traced("PORT READY"));
    T_EQ_INT(r.open, ROOM_PORT_SHUT);
    T_CHECK(strcmp(r.ip, "192.168.0.77") == 0);
    T_CHECK(r.marker[0] == '\0');
    T_CHECK(access(marker_want, F_OK) != 0);
    T_EQ_INT(count("Start-Process"), 1);
    T_EQ_INT(count(SHOW_CMD), 1);                         /* 거절했으면 한 번만 본다 */
    T_CHECK(says(&r, "이 컴퓨터에서만"));
    T_CHECK(r.server_pid > 0 && can_connect());
    T_EQ_INT(key(&r, '\r'), ROOM_GO);
    room_shutdown(&r);
    T_CHECK(!can_connect());
    T_CHECK(no_children());
    unlink(name_path);
}

/* 표시 파일 자리(/tmp처럼 누구나 쓰는 곳의 짐작할 수 있는 이름)에 남이 둔 링크가 있다: 링크를 따라가 쓰지 않고 지우지도
 * 않으며, 창을 띄우지 않고 포트를 열지 못한 것으로 친다(방은 READY). 같은 pid의 옛 프로세스가 남긴 우리 파일은 바꾼다 */
static void test_host_wsl_marker(void)
{
    char victim[64];
    struct stat st;
    snprintf(victim, sizeof victim, "/tmp/ssp_test_room_%d.victim", (int)getpid());
    scene("accept", "192.168.0.77", "");
    spit(victim, "victim\n");
    T_EQ_INT(symlink(victim, marker_want), 0);
    room_hooks_t h = hooks(1);
    room_t r;
    room_init(&r, &h);
    room_set_name(&r, "Host");
    room_host_begin(&r, now_ms());
    T_EQ_INT(run_to(&r, RH_READY, 3000), 1);
    T_EQ_INT(r.open, ROOM_PORT_SHUT);
    T_CHECK(r.marker[0] == '\0');
    T_EQ_INT(count("Start-Process"), 0);
    T_CHECK(says(&r, "이 컴퓨터에서만"));
    T_CHECK(strcmp(slurp(victim), "victim\n") == 0);
    T_CHECK(lstat(marker_want, &st) == 0 && S_ISLNK(st.st_mode));
    room_shutdown(&r);
    T_CHECK(strcmp(slurp(victim), "victim\n") == 0);
    T_CHECK(lstat(marker_want, &st) == 0 && S_ISLNK(st.st_mode));
    unlink(marker_want);
    unlink(victim);
    T_CHECK(no_children());

    scene("accept", "192.168.0.77", "");
    spit(marker_want, "stale\n");
    chmod(marker_want, 0644);
    room_init(&r, &h);
    room_set_name(&r, "Host");
    room_host_begin(&r, now_ms());
    T_EQ_INT(run_to(&r, RH_READY, 3000), 1);
    T_EQ_INT(r.open, ROOM_PORT_OPEN);
    T_CHECK(strcmp(r.marker, marker_want) == 0);
    T_CHECK(strcmp(slurp(marker_want), "4761\n") == 0);
    T_CHECK(stat(marker_want, &st) == 0 && (st.st_mode & 0777) == 0600);
    room_shutdown(&r);
    T_CHECK(access(marker_want, F_OK) != 0);
    T_CHECK(proxy_becomes("", 1500));
    T_CHECK(no_children());
}

/* 윈도우가 주소를 알려 주지 않는다, 주소 묻기가 끝나지 않는다, 창에 아무도 답하지 않는다 */
static void test_host_wsl_slow(void)
{
    char script[8192];
    room_hooks_t h = hooks(1);
    room_t r;

    scene("accept", "", "");
    room_init(&r, &h);
    room_set_name(&r, "Host");
    room_host_begin(&r, now_ms());
    T_EQ_INT(run_to(&r, RH_READY, 3000), 1);
    T_CHECK(traced("SERVER ADDR READY"));                /* 주소가 없으면 포트를 열어도 들어올 사람이 없다 */
    T_CHECK(r.ip[0] == '\0');
    T_EQ_INT(r.open, ROOM_PORT_SHUT);
    T_EQ_INT(count("Start-Process"), 0);
    room_view_t v;
    room_view(&r, now_ms(), &v);
    T_CHECK(v.code[0] == '\0');
    T_CHECK(says(&r, "이 컴퓨터에서만"));
    T_EQ_INT(key(&r, '\r'), ROOM_GO);
    room_shutdown(&r);
    T_CHECK(no_children());

    scene("accept", "192.168.0.77", "Get-NetIPConfiguration");
    room_init(&r, &h);
    room_set_name(&r, "Host");
    room_host_begin(&r, now_ms());
    T_EQ_INT(run_to(&r, RH_ADDR, 3000), 1);
    run_for(&r, 100);
    T_CHECK(r.pid > 0);
    room_tick(&r, r.at + 15000 - 1);
    T_EQ_INT(r.step, RH_ADDR);
    T_CHECK(r.pid > 0);
    skew += 15000;
    tick(&r);
    T_EQ_INT(r.step, RH_READY);
    T_EQ_INT(r.pid, -1);
    T_CHECK(r.ip[0] == '\0');
    T_EQ_INT(r.open, ROOM_PORT_SHUT);
    room_shutdown(&r);
    T_CHECK(no_children());

    /* 창이 40초 동안 답을 받지 못했다. 배포판 이름은 환경 변수에서 */
    scene("accept", "192.168.0.77", "Start-Process");
    setenv("WSL_DISTRO_NAME", "Env-Distro", 1);
    h.distro = NULL;
    room_init(&r, &h);
    room_set_name(&r, "Host");
    room_host_begin(&r, now_ms());
    T_EQ_INT(run_to(&r, RH_PORT, 3000), 1);
    for (int64_t end = now_ms() + 1000; count("Start-Process") == 0 && now_ms() < end; usleep(2000)) tick(&r);
    T_CHECK(r.pid > 0);
    T_CHECK(access(marker_want, F_OK) == 0);
    T_CHECK(says(&r, "'예'"));
    T_EQ_INT(elevated_script(script, sizeof script), 1);
    T_CHECK(strstr(script, "\\\\wsl.localhost\\Env-Distro\\") != NULL);
    room_tick(&r, r.at + 40000 - 1);
    T_EQ_INT(r.step, RH_PORT);
    T_CHECK(r.pid > 0);
    skew += 40000;
    T_EQ_INT(run_to(&r, RH_READY, 2000), 1);
    T_EQ_INT(r.open, ROOM_PORT_SHUT);
    T_CHECK(access(marker_want, F_OK) != 0);
    T_EQ_INT(count(SHOW_CMD), 1);
    unsetenv("WSL_DISTRO_NAME");
    room_shutdown(&r);
    T_CHECK(!can_connect());
    T_CHECK(no_children());
}

/* ---- 방 참가 ----------------------------------------------------------------------------- */
static int entry(const room_t *r, const char *ip)
{
    for (int i = 0; i < r->n_found; i++)
        if (strcmp(r->found[i].ip, ip) == 0) return i;
    return -1;
}

/* from(127.0.0.x)에서 방 찾기 소켓으로 서버의 답을 흉내 내 보낸다. size가 find_msg_t와 다르면 틀린 꾸러미 */
static void answer(const room_t *r, const char *from, int version, int port, int phase, int seats, const char *host, size_t size)
{
    unsigned char buf[sizeof(find_msg_t) + 8] = { 0 };
    find_msg_t a = { FIND_MAGIC, (uint16_t)version, (uint16_t)port, (uint8_t)phase, (uint8_t)seats, { 0 }, { 0 } };
    memcpy(a.host, host, strlen(host) < sizeof a.host ? strlen(host) : sizeof a.host);
    memcpy(buf, &a, sizeof a);
    struct sockaddr_in to, src = { .sin_family = AF_INET };
    socklen_t len = sizeof to;
    if (getsockname(r->find_fd, (struct sockaddr *)&to, &len) != 0) return;
    to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    inet_pton(AF_INET, from, &src.sin_addr);
    int fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return;
    if (bind(fd, (struct sockaddr *)&src, sizeof src) == 0) sendto(fd, buf, size, 0, (struct sockaddr *)&to, sizeof to);
    close(fd);
}

static void test_join(void)
{
    char host[32] = "", want[ROOM_IP_CAP];
    gethostname(host, sizeof host - 1);
    scene("accept", "", "");
    pid_t fp = foreign_server();
    T_CHECK(can_connect());
    room_hooks_t h = hooks(0);
    room_t r;
    room_init(&r, &h);
    room_set_name(&r, "Join");
    room_join_begin(&r, now_ms());
    T_EQ_INT(r.mode, ROOM_JOIN);
    T_EQ_INT(r.editing, 0);
    T_CHECK(r.find_fd >= 0);
    T_CHECK(r.my_ip[0] != '\0');                         /* 리눅스면 바로 안다 */
    T_CHECK(good_local(r.my_ip));

    /* 이 컴퓨터의 서버가 1.5초 안에 보인다. 브로드캐스트에 한 답도 127.0.0.1로 친다(한 서버가 두 줄이 되지 않는다) */
    int64_t t0 = now_ms();
    while (entry(&r, "127.0.0.1") < 0 && now_ms() - t0 < 1500) { tick(&r); usleep(2000); }
    T_EQ_INT(entry(&r, "127.0.0.1"), 0);
    run_for(&r, 1100);
    T_EQ_INT(r.n_found, 1);
    T_EQ_INT(r.found[0].port, PORT);
    T_EQ_INT(r.found[0].lobby, 1);
    T_EQ_INT(r.found[0].ok, 1);
    T_EQ_INT(r.found[0].n_seats, 0);
    T_CHECK(strcmp(r.found[0].host, host) == 0);
    T_EQ_INT(r.sel, 0);
    T_CHECK(says(&r, "고르거나"));
    T_EQ_INT(key(&r, '\r'), ROOM_GO);                    /* 친 번호가 없으면 고른 방 */
    T_CHECK(strcmp(r.go_host, "127.0.0.1") == 0);
    T_EQ_INT(r.go_port, PORT);

    /* 방 번호: 숫자와 점만 받는다 */
    type(&r, "ax-, /");
    key(&r, IN_K_LEFT);
    key(&r, IN_K_RIGHT);
    T_CHECK(r.typed[0] == '\0');
    type(&r, "999");
    T_CHECK(strcmp(r.typed, "999") == 0);
    T_EQ_INT(key(&r, '\r'), ROOM_STAY);
    T_CHECK(r.note[0] != '\0');
    erase(&r, 5);
    T_CHECK(r.typed[0] == '\0');
    /* 친 번호는 곧장 들어가지 않고 먼저 가 본다(없는 주소로 들어가면 화면이 2분쯤 멈췄다). 번호를 고치면 그만둔다 */
    type(&r, "12");
    T_EQ_INT(room_resolve("12", r.my_ip, want, sizeof want), 1);
    T_EQ_INT(key(&r, '\r'), ROOM_STAY);
    T_CHECK(r.probe_fd >= 0 || strstr(r.note, "그 번호의 방이 없어요") != NULL);    /* 망이 곧바로 거절해도 된다 */
    T_EQ_INT(r.go, 0);
    key(&r, 0x7f);
    T_EQ_INT(r.probe_fd, -1);
    T_CHECK(r.note[0] == '\0');
    T_CHECK(strcmp(r.typed, "1") == 0);
    key(&r, '2');
    /* 내 주소를 모르면 앞부분을 채울 수 없다. 네 마디는 된다 */
    char mine[ROOM_IP_CAP];
    snprintf(mine, sizeof mine, "%s", r.my_ip);
    r.my_ip[0] = '\0';
    T_EQ_INT(key(&r, '\r'), ROOM_STAY);
    T_CHECK(r.note[0] != '\0');
    T_EQ_INT(r.probe_fd, -1);
    erase(&r, 2);
    /* (a) 서버가 있는 주소: ENTER는 ROOM_STAY, 1초 안에 go가 1이 된다 */
    type(&r, "127.0.0.1");
    T_EQ_INT(key(&r, '\r'), ROOM_STAY);
    T_CHECK(r.probe_fd >= 0);
    T_CHECK(r.note[0] == '\0');
    T_CHECK(says(&r, "가 보고"));
    int64_t tv = now_ms();
    while (!r.go && now_ms() - tv < 1000) { tick(&r); usleep(2000); }
    T_EQ_INT(r.go, 1);
    T_CHECK(strcmp(r.go_host, "127.0.0.1") == 0);
    T_EQ_INT(r.go_port, PORT);
    T_EQ_INT(r.probe_fd, -1);
    T_CHECK(r.note[0] == '\0');
    T_CHECK(strcmp(r.typed, "127.0.0.1") == 0);
    r.go = 0;                                            /* 부른 쪽이 들어가며 되돌린다 */
    /* 짧은 번호는 내 주소에서 앞부분을 채운 주소로 가 본다 */
    snprintf(r.my_ip, sizeof r.my_ip, "127.0.0.5");
    erase(&r, 9);
    type(&r, "1");
    T_EQ_INT(key(&r, '\r'), ROOM_STAY);
    tv = now_ms();
    while (!r.go && now_ms() - tv < 1000) { tick(&r); usleep(2000); }
    T_EQ_INT(r.go, 1);
    T_CHECK(strcmp(r.go_host, "127.0.0.1") == 0);
    r.go = 0;
    snprintf(r.my_ip, sizeof r.my_ip, "%s", mine);
    erase(&r, 1);
    type(&r, "1111111111111111111111111");
    T_EQ_INT(strlen(r.typed), ROOM_TYPED - 1);
    erase(&r, ROOM_TYPED);
    T_CHECK(r.typed[0] == '\0');

    /* 다른 방들: 버전이 다르고 게임 중이고 이름이 끝의 0 없이 꽉 찬 것, 들어갈 수 있는 것, 틀린 꾸러미 둘 */
    answer(&r, "127.0.0.2", PROTO_VERSION + 1, 4999, PH_PLAY, 2, "XXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXX", sizeof(find_msg_t));
    answer(&r, "127.0.0.3", PROTO_VERSION, 4998, PH_LOBBY, 1, "other", sizeof(find_msg_t));
    answer(&r, "127.0.0.4", PROTO_VERSION, 4997, PH_LOBBY, 1, "short", sizeof(find_msg_t) - 1);
    answer(&r, "127.0.0.5", PROTO_VERSION, 4996, PH_LOBBY, 1, "long", sizeof(find_msg_t) + 4);
    run_for(&r, 60);
    T_EQ_INT(r.n_found, 3);
    T_EQ_INT(entry(&r, "127.0.0.4"), -1);
    T_EQ_INT(entry(&r, "127.0.0.5"), -1);
    int i2 = entry(&r, "127.0.0.2"), i3 = entry(&r, "127.0.0.3");
    T_CHECK(i2 == 1 && i3 == 2);
    if (i2 == 1 && i3 == 2) {
        T_EQ_INT(r.found[1].ok, 0);
        T_EQ_INT(r.found[1].lobby, 0);
        T_EQ_INT(r.found[1].n_seats, 2);
        T_EQ_INT(r.found[1].port, 4999);
        T_EQ_INT(strlen(r.found[1].host), sizeof r.found[1].host - 1);
        T_EQ_INT(r.found[2].ok, 1);
        T_EQ_INT(r.found[2].port, 4998);
        T_CHECK(strcmp(r.found[2].host, "other") == 0);
    }
    key(&r, IN_K_DOWN);
    T_EQ_INT(r.sel, 1);
    T_EQ_INT(key(&r, '\r'), ROOM_STAY);                  /* 버전이 다른 방 */
    T_CHECK(r.note[0] != '\0');
    key(&r, IN_K_DOWN);
    key(&r, IN_K_DOWN);
    T_EQ_INT(r.sel, 2);                                  /* 끝에서 멈춘다 */
    key(&r, IN_K_UP);
    T_EQ_INT(r.sel, 1);                                  /* 가운데 줄(127.0.0.2)을 고른 채로 */

    /* 서버를 끄면 그 줄은 3.5초 뒤 사라진다. 계속 답하는 방들은 남고, 고른 방은 줄이 당겨져도 고른 채로 남는다 */
    end_server(fp);
    int64_t t1 = now_ms(), said = 0;
    while (entry(&r, "127.0.0.1") >= 0 && now_ms() - t1 < 5000) {
        if (now_ms() - said >= 400) {
            answer(&r, "127.0.0.2", PROTO_VERSION + 1, 4999, PH_PLAY, 2, "XXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXX", sizeof(find_msg_t));
            answer(&r, "127.0.0.3", PROTO_VERSION, 4998, PH_LOBBY, 1, "other", sizeof(find_msg_t));
            said = now_ms();
        }
        tick(&r);
        usleep(2000);
    }
    T_EQ_INT(entry(&r, "127.0.0.1"), -1);
    T_CHECK(now_ms() - t1 >= 2400 && now_ms() - t1 < 5000);
    T_EQ_INT(r.n_found, 2);
    T_EQ_INT(entry(&r, "127.0.0.2"), 0);
    T_EQ_INT(r.sel, 0);
    /* 고른 줄이 사라지면 자리를 목록 안으로 당긴다: 127.0.0.3만 계속 답한다 */
    key(&r, IN_K_DOWN);
    T_EQ_INT(r.sel, 1);
    answer(&r, "127.0.0.2", PROTO_VERSION + 1, 4999, PH_PLAY, 2, "two", sizeof(find_msg_t));
    run_for(&r, 30);
    skew += 2000;
    answer(&r, "127.0.0.2", PROTO_VERSION + 1, 4999, PH_PLAY, 2, "two", sizeof(find_msg_t));
    run_for(&r, 30);
    skew += 2000;
    tick(&r);
    T_EQ_INT(r.n_found, 1);
    T_EQ_INT(entry(&r, "127.0.0.2"), 0);
    T_EQ_INT(r.sel, 0);
    /* 다 사라지면 고른 자리는 0 */
    skew += 3600;
    tick(&r);
    T_EQ_INT(r.n_found, 0);
    T_EQ_INT(r.sel, 0);
    key(&r, IN_K_UP);
    T_EQ_INT(r.sel, 0);
    T_EQ_INT(key(&r, '\r'), ROOM_STAY);
    T_CHECK(r.note[0] != '\0');
    T_EQ_INT(key(&r, 'q'), ROOM_BACK);
    room_leave(&r);
    T_EQ_INT(r.find_fd, -1);
    T_EQ_INT(r.mode, ROOM_NONE);
    T_CHECK(no_children());
    skew = 0;

    /* 옵션으로 받은 서버는 맨 위에 늘 있다 */
    h.preset_host = "10.1.2.3";
    room_init(&r, &h);
    room_set_name(&r, "Join");
    room_join_begin(&r, now_ms());
    T_EQ_INT(r.n_found, 1);
    T_CHECK(strcmp(r.found[0].ip, "10.1.2.3") == 0);
    T_EQ_INT(r.found[0].port, PORT);
    T_EQ_INT(r.found[0].ok, 1);
    T_CHECK(strcmp(r.found[0].host, "지정한 서버") == 0);
    answer(&r, "127.0.0.2", PROTO_VERSION, 4999, PH_LOBBY, 0, "two", sizeof(find_msg_t));
    run_for(&r, 60);
    T_EQ_INT(r.n_found, 2);
    T_EQ_INT(entry(&r, "127.0.0.2"), 1);
    key(&r, IN_K_DOWN);
    key(&r, IN_K_DOWN);
    T_EQ_INT(r.sel, 1);
    skew += 10000;
    tick(&r);
    T_EQ_INT(r.n_found, 1);
    T_EQ_INT(r.sel, 0);
    T_CHECK(strcmp(r.found[0].ip, "10.1.2.3") == 0);
    T_EQ_INT(key(&r, '\r'), ROOM_GO);
    T_CHECK(strcmp(r.go_host, "10.1.2.3") == 0);
    T_EQ_INT(r.go_port, PORT);
    room_shutdown(&r);
    T_EQ_INT(r.find_fd, -1);
    skew = 0;

    /* 주소 칸(16바이트)에 다 들어가지 않는 서버 이름: 들어갈 때는 이름 전체를 쓴다 */
    h.preset_host = "a-long-server-name.example.org";
    room_init(&r, &h);
    room_set_name(&r, "Join");
    room_join_begin(&r, now_ms());
    T_EQ_INT(r.n_found, 1);
    T_CHECK(strlen(r.found[0].ip) < ROOM_IP_CAP);
    T_EQ_INT(key(&r, '\r'), ROOM_GO);
    T_CHECK(strcmp(r.go_host, "a-long-server-name.example.org") == 0);
    room_shutdown(&r);
    T_CHECK(no_children());
}

/* WSL에서 방 참가: 내 주소는 윈도우에 묻는다. 답이 오기 전에 짧은 번호를 치면 기다리라고 한다.
 * 윈도우가 알려 주는 주소를 127.0.0.5로 해서 "1"이 이 컴퓨터의 서버(127.0.0.1)가 되게 한다 */
static void test_join_wsl(void)
{
    scene("accept", "127.0.0.5", "");
    room_hooks_t h = hooks(1);
    room_t r;
    room_init(&r, &h);
    room_set_name(&r, "Join");
    room_join_begin(&r, now_ms());
    T_CHECK(r.pid > 0);
    T_CHECK(r.my_ip[0] == '\0');
    T_EQ_INT(r.n_found, 0);                              /* 떠 있는 서버가 없다 */
    T_CHECK(says(&r, "찾고"));
    pid_t fp = foreign_server();
    type(&r, "1");
    T_EQ_INT(key(&r, '\r'), ROOM_STAY);
    T_CHECK(r.note[0] != '\0');
    T_EQ_INT(r.probe_fd, -1);
    char waiting[96];
    snprintf(waiting, sizeof waiting, "%s", r.note);
    for (int64_t end = now_ms() + 2000; r.my_ip[0] == '\0' && now_ms() < end; usleep(2000)) tick(&r);
    T_CHECK(strcmp(r.my_ip, "127.0.0.5") == 0);
    T_EQ_INT(r.pid, -1);
    T_EQ_INT(key(&r, '\r'), ROOM_STAY);
    for (int64_t end = now_ms() + 1000; !r.go && now_ms() < end; usleep(2000)) tick(&r);
    T_EQ_INT(r.go, 1);
    T_CHECK(strcmp(r.go_host, "127.0.0.1") == 0);
    T_EQ_INT(r.go_port, PORT);
    T_CHECK(strstr(slurp(log_path), ADDR_CMD) != NULL);
    room_leave(&r);
    T_EQ_INT(r.find_fd, -1);
    end_server(fp);
    T_CHECK(no_children());

    /* 윈도우가 답하지 않는다: 15초 뒤 그만 묻는다. 그 뒤의 알림은 기다리라는 말이 아니다 */
    scene("accept", "192.168.0.77", "Get-NetIPConfiguration");
    room_init(&r, &h);
    room_set_name(&r, "Join");
    room_join_begin(&r, now_ms());
    T_CHECK(r.pid > 0);
    room_tick(&r, r.at + 15000 - 1);
    T_CHECK(r.pid > 0);
    skew += 15000;
    tick(&r);
    T_EQ_INT(r.pid, -1);
    T_CHECK(r.my_ip[0] == '\0');
    type(&r, "12");
    T_EQ_INT(key(&r, '\r'), ROOM_STAY);
    T_CHECK(r.note[0] != '\0' && strcmp(r.note, waiting) != 0);
    room_shutdown(&r);
    T_CHECK(no_children());
    skew = 0;
}

/* 이 프로세스가 연 파일의 수(/proc/self/fd. 세는 동안 연 폴더 하나도 들어 있다: 앞뒤를 견줄 때만 쓴다) */
static int open_fds(void)
{
    DIR *d = opendir("/proc/self/fd");
    struct dirent *e;
    int n = 0;
    if (!d) return -1;
    while ((e = readdir(d)) != NULL)
        if (e->d_name[0] != '.') n++;
    closedir(d);
    return n;
}

/* 가 보기가 끝날 때까지(probe_fd가 -1이 될 때까지) 밟는다(ms까지) */
static void visit_end(room_t *r, int ms)
{
    for (int64_t end = now_ms() + ms; r->probe_fd >= 0 && now_ms() < end; usleep(2000)) tick(r);
}

/* 방 번호를 치고 ENTER: 지금 이 주소에 가 보기를 시작했다 */
static void visit(room_t *r, const char *typed)
{
    erase(r, ROOM_TYPED);
    type(r, typed);
    T_EQ_INT(key(r, '\r'), ROOM_STAY);
}

/* 친 번호에 방이 없다: 거절되면 곧바로, 아무 답이 없으면 2.5초 뒤 알린다. 고치는 키, N, Q, 나가기, 끝내기, 다른 화면을
 * 열기는 가 보기를 그만둔다(알림 없이, 파일을 남기지 않고) */
static void test_join_visit(void)
{
    scene("accept", "", "");
    room_hooks_t h = hooks(0);
    h.server = "tests/no_such_server";                   /* 방 만들기 화면으로 옮겨 갈 때 진짜 서버를 띄우지 않게 */
    room_t r;
    T_CHECK(!can_connect());
    int fds0 = open_fds();
    room_init(&r, &h);
    T_EQ_INT(r.probe_fd, -1);
    T_EQ_INT(r.go, 0);
    room_set_name(&r, "Join");
    room_join_begin(&r, now_ms());

    /* (b) 서버가 없는 주소: 1초 안에 알림. 친 번호는 그대로 두어 고칠 수 있게 */
    visit(&r, "127.0.0.1");
    visit_end(&r, 1000);
    T_EQ_INT(r.probe_fd, -1);
    T_EQ_INT(r.go, 0);
    T_CHECK(strstr(r.note, "그 번호의 방이 없어요") != NULL);
    T_CHECK(strcmp(r.typed, "127.0.0.1") == 0);
    T_EQ_INT(r.mode, ROOM_JOIN);

    /* (c) 아무 답이 없는 주소: 2.5초 바로 앞에는 아직 기다리고, 2.5초가 되면 알림. 망이 곧바로 거절하는 곳이면 그것도 된다 */
    int64_t t0 = now_ms();
    visit(&r, "10.255.255.1");
    run_for(&r, 100);
    if (r.probe_fd >= 0) {
        T_CHECK(r.note[0] == '\0');
        room_tick(&r, r.probe_at + 2500 - 1);
        T_CHECK(r.probe_fd >= 0);
        T_CHECK(r.note[0] == '\0');
        skew += 2500;
        tick(&r);
    }
    T_EQ_INT(r.probe_fd, -1);
    T_EQ_INT(r.go, 0);
    T_CHECK(strstr(r.note, "그 번호의 방이 없어요") != NULL);
    T_CHECK(now_ms() - t0 <= 2700);
    T_CHECK(strcmp(r.typed, "10.255.255.1") == 0);

    /* (d) 그만두기: 백스페이스, 숫자, N(이름 고치기), 다시 ENTER(처음부터) */
    visit(&r, "10.255.255.1");
    if (r.probe_fd >= 0) {
        key(&r, 0x7f);
        T_EQ_INT(r.probe_fd, -1);
        T_CHECK(r.note[0] == '\0');
        key(&r, '1');
        T_EQ_INT(key(&r, '\r'), ROOM_STAY);
        T_CHECK(r.probe_fd >= 0);
        key(&r, '9');
        T_EQ_INT(r.probe_fd, -1);
        key(&r, 0x7f);
        key(&r, '\r');
        T_CHECK(r.probe_fd >= 0);
        key(&r, IN_K_DOWN);                              /* 고르기는 번호를 고치지 않는다 */
        T_CHECK(r.probe_fd >= 0);
        int64_t first = r.probe_at;
        usleep(20000);
        T_EQ_INT(key(&r, '\r'), ROOM_STAY);              /* 다시 ENTER: 처음부터 다시 잰다 */
        T_CHECK(r.probe_fd >= 0 && r.probe_at > first);
        key(&r, 'n');
        T_EQ_INT(r.probe_fd, -1);
        T_CHECK(r.note[0] == '\0');
        key(&r, '\r');                                   /* 이름은 그대로 정한다 */
        T_EQ_INT(r.editing, 0);
        T_EQ_INT(key(&r, '\r'), ROOM_STAY);
        T_CHECK(r.probe_fd >= 0);
        T_EQ_INT(key(&r, 'q'), ROOM_BACK);               /* Q도 그만둔다 */
        T_EQ_INT(r.probe_fd, -1);
        T_CHECK(r.note[0] == '\0');
    } else {
        printf("  알림: 이 망은 10.255.255.1을 곧바로 거절해서 그만두기는 127.0.0.1로만 봅니다\n");
    }
    T_EQ_INT(r.go, 0);
    room_leave(&r);
    T_EQ_INT(open_fds(), fds0);

    /* 가 보는 중에 나가기, 끝내기, 방 만들기 화면 열기, 방 참가 화면 다시 열기: 파일이 하나도 남지 않는다 */
    for (int how = 0; how < 4; how++) {
        room_init(&r, &h);
        room_set_name(&r, "Join");
        room_join_begin(&r, now_ms());
        visit(&r, "10.255.255.1");
        if (how == 0) room_leave(&r);
        else if (how == 1) room_shutdown(&r);
        else if (how == 2) room_host_begin(&r, now_ms());
        else room_join_begin(&r, now_ms());
        T_EQ_INT(r.probe_fd, -1);
        T_CHECK(r.note[0] == '\0');
        T_EQ_INT(r.go, 0);
        room_shutdown(&r);
        T_EQ_INT(open_fds(), fds0);
    }
    T_CHECK(no_children());
    skew = 0;
}

/* ---- 화면: 있을 수 있는 상태를 모두 만들어 잰다 --------------------------------------------- */
static void test_view_all(void)
{
    static const int64_t times[] = { 0, 123, INT64_MIN, INT64_MIN + 1, INT64_MAX };
    room_hooks_t h = hooks(0);
    room_t r;
    room_init(&r, &h);
    for (int mode = ROOM_NONE; mode <= ROOM_JOIN; mode++)
        for (int step = RH_IDLE; step <= RH_FAIL; step++)
            for (int bits = 0; bits < 128; bits++)
                for (int open = ROOM_PORT_NA; open <= ROOM_PORT_OPEN; open++)
                    for (size_t t = 0; t < sizeof times / sizeof times[0]; t++) {
                        r.mode = mode;
                        r.step = (room_host_step_t)step;
                        r.open = open;
                        r.editing = bits & 1;
                        snprintf(r.name, sizeof r.name, "%s", bits & 2 ? "Jin" : "");
                        snprintf(r.ip, sizeof r.ip, "%s", bits & 4 ? "192.168.0.12" : "");
                        r.n_found = bits & 8 ? 2 : 0;
                        snprintf(r.typed, sizeof r.typed, "%s", bits & 16 ? "12" : "");
                        r.pid = bits & 32 ? 1 : -1;      /* 화면은 자식을 건드리지 않는다 */
                        r.probe_fd = bits & 64 ? 1000 : -1;    /* 소켓도 건드리지 않는다(가 보는 중의 안내) */
                        r.at = r.next_at = r.probe_at = times[t];
                        see(&r);
                    }
    r.pid = -1;
    r.probe_fd = -1;
    r.n_found = 0;
    r.mode = ROOM_NONE;
    r.step = RH_IDLE;
    room_shutdown(&r);
}

int main(void)
{
    signal(SIGPIPE, SIG_IGN);
    int pid = (int)getpid();
    int64_t t0 = now_ms();
    snprintf(log_path, sizeof log_path, "/tmp/ssp_test_room_%d.log", pid);
    snprintf(proxy_path, sizeof proxy_path, "/tmp/ssp_test_room_%d.proxy", pid);
    snprintf(name_path, sizeof name_path, "/tmp/ssp_test_room_%d.name", pid);
    snprintf(srv_log, sizeof srv_log, "/tmp/ssp_test_room_%d.srv", pid);
    snprintf(leak_path, sizeof leak_path, "/tmp/ssp_test_room_%d.leak", pid);
    snprintf(mk_dir, sizeof mk_dir, "/tmp/ssp_test_room_%d_mk", pid);
    snprintf(marker_want, sizeof marker_want, "%s/ssp_room_%d", mk_dir, pid);
    mkdir(mk_dir, 0700);
    setenv("FAKE_ROOM_LOG", log_path, 1);
    setenv("FAKE_ROOM_PROXY", proxy_path, 1);
    unsetenv("WSL_DISTRO_NAME");
    if (access(SERVER, X_OK) != 0) {
        printf("  %s 가 없습니다. make %s 로 먼저 빌드하세요\n", SERVER, SERVER);
        return 1;
    }
    if (can_connect()) {
        printf("  포트 %d을 이미 누가 쓰고 있습니다\n", PORT);
        return 1;
    }

    int fds = open_fds();
    test_code();
    test_pick();
    test_name();
    test_host_local();
    test_host_foreign();
    test_host_missing();
    test_host_gone();
    test_host_wsl_accept();
    test_host_wsl_restore();
    test_host_wsl_refuse();
    test_host_wsl_marker();
    test_host_wsl_slow();
    test_join();
    test_join_wsl();
    test_join_visit();
    test_view_all();

    /* 남은 것이 없다: 자식, 연 파일, 이 포트의 서버, /tmp의 파일 */
    T_CHECK(no_children());
    T_EQ_INT(open_fds(), fds);
    T_EQ_INT(servers_on_port(), 0);
    T_CHECK(!can_connect());
    T_CHECK(access("/tmp/ssp_ctl_4761", F_OK) != 0);
    unlink(log_path);
    unlink(proxy_path);
    unlink(name_path);
    T_EQ_INT(rmdir(mk_dir), 0);                          /* 표시 파일이 남아 있으면 지워지지 않는다 */
    if (now_ms() - skew - t0 > 15000) printf("  오래 걸림: %lld ms\n", (long long)(now_ms() - skew - t0));
    T_CHECK(views > 1000);
    T_DONE();
}
