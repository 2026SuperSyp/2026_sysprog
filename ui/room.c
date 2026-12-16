/* 방 만들기와 방 참가. 쓰는 법과 까닭은 room.h.
 *
 * 기다리는 일은 전부 "걸어 두고 다음 틱에 본다"로 한다. 시간은 부르는 쪽이 준 now_ms로만 잰다
 *   RH_SERVER  127.0.0.1:포트에 논블로킹 connect를 건다. 그동안 그 소켓은 out_fd 자리에 둔다(이 걸음에는 도는 윈도우
 *              프로그램이 없다). 접속이 되면 서버가 이미 있다. 거절되면 서버를 띄우고 150ms마다 다시 걸어 본다(6초까지).
 *              시험 접속은 되는 대로 바로 닫는다(서버는 말 없이 끊는 접속을 견딘다)
 *   RH_ADDR    리눅스: 기본 경로가 나가는 인터페이스의 주소(local_ip). WSL: powershell.exe에 기본 게이트웨이가 있는
 *              어댑터의 IPv4 주소를 묻는다
 *   RH_PORT    표시 파일을 만들고 관리자 권한의 숨은 PowerShell을 띄운다. 사람이 창에 답하면 띄운 쪽(Start-Process)은 바로
 *              끝난다. 그 뒤 netsh.exe interface portproxy show v4tov4 를 0.7초마다(8초까지) 돌려 열렸는지 본다.
 *              이 걸음의 시간 둘: at은 도는 자식을 띄운 때(또는 다음 확인을 띄울 때), next_at은 창을 띄우기 전(NOT_YET),
 *              창의 답을 기다리는 중(ASKING), 아니면 확인을 그만둘 때다
 *
 * 관리자 PowerShell이 도는 스크립트는 -EncodedCommand로 준다(UTF-16LE를 base64로 싼 것. 따옴표를 풀 일이 없다).
 * 표시 파일이 윈도우에서 보이면(\\wsl.localhost\배포판\tmp\ssp_room_pid) portproxy와 방화벽 규칙을 더하고, 그 파일이
 * 있는 동안 2초마다 보다가, 없어지면(게임이 지웠거나 WSL이 꺼졌다) 더한 것을 거둔다. 그 포트에 전부터 있던 전달(사람이
 * 손으로 넣어 둔 것)은 기억해 두었다가 되돌린다. 보이지 않으면 아무것도 더하지 않는다: 열자마자 닫는 것보다 낫고,
 * 확인하는 쪽은 "못 열었다"를 그대로 알린다.
 *
 * 방 찾기는 UDP 소켓 하나로 한다(논블로킹, SO_BROADCAST). 1초마다 255.255.255.255와 127.0.0.1에 묻고, 틱마다 온 답을
 * 다 읽는다. 이 컴퓨터의 서버는 두 물음에 다 답하는데 브로드캐스트에 한 답은 이 컴퓨터의 다른 주소(eth0)에서 온다.
 * 이 컴퓨터의 주소에서 온 답은 127.0.0.1로 친다: 한 서버가 두 줄로 보이지 않게.
 *
 * 자식은 한 번에 하나다(pid, out_fd). 우리가 띄운 서버는 따로(server_pid) room_leave나 room_shutdown까지 둔다 */
#include "ui/room.h"
#include "ui/ui_internal.h"
#include "protocol.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <features.h>
#include <ifaddrs.h>
#include <limits.h>
#include <net/if.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

/* close_range는 glibc 2.34부터 있다. 그 전의 C 라이브러리(우분투 20.04, 데비안 11)에서는 부르면 링크가 되지 않으므로
 * 번호를 하나씩 닫는 것만 쓴다. 두 겹으로 묻는 것은 glibc가 아니면 __GLIBC_PREREQ가 없어 한 줄로 쓰면 #if가 깨지기 때문이다 */
#if defined(__GLIBC__)
#if __GLIBC_PREREQ(2, 34)
#define HAVE_CLOSE_RANGE 1
#endif
#endif

_Static_assert(ROOM_NAME_CAP == PROTO_NAME_LEN, "이름의 크기는 통신 규격의 것과 같아야 한다");

#define WAIT_MS         15000        /* 윈도우 프로그램 하나를 기다리는 한도 */
#define ASK_WAIT_MS     40000        /* 관리자 권한을 묻는 창: 사람이 눌러야 한다 */
#define START_MS        6000         /* 띄운 서버에 접속이 될 때까지 */
#define PROBE_EVERY_MS  150
#define PROBE_MS        1000         /* 서버를 띄우기 전의 첫 시험 접속이 이만큼 답이 없으면 없는 것으로 친다 */
#define CHECK_MS        8000         /* 포트가 열렸는지 보는 동안 */
#define CHECK_EVERY_MS  700
#define ASK_EVERY_MS    1000         /* 방 찾기 물음의 간격 */
#define FORGET_MS       3500         /* 이만큼 답이 없는 방은 지운다 */
#define TERM_MS         3000         /* 서버를 끝낼 때 SIGTERM 뒤 기다리는 한도 */
#define VISIT_MS        2500         /* 친 방 번호의 주소에 접속해 보는 한도 */
#define NOT_YET         INT64_MIN    /* RH_PORT의 next_at: 창을 아직 띄우지 않았다 */
#define ASKING          (INT64_MIN + 1)    /* RH_PORT의 next_at: 창을 띄우고 답을 기다린다 */

/* 방화벽 규칙의 이름. README의 손으로 하는 법이 넣는 규칙("Super Syp Party")과 다르게 지어서, 사람이 넣어 둔 규칙을
 * 게임이 지우지 않게 한다(실물에서 같은 이름을 썼더니 전에 넣어 둔 규칙이 게임이 끝날 때 같이 지워졌다) */
#define RULE    "Super Syp Party (room)"
#define ADDR_PS "(Get-NetIPConfiguration | Where-Object { $_.IPv4DefaultGateway -and $_.NetAdapter.Status -eq 'Up' } " \
                "| Select-Object -First 1).IPv4Address.IPAddress"

/* 알림. 한 줄이 글자 칸 화면(240픽셀: 한글 12, 영문 6)에 들어가게 236픽셀 이하로 쓴다 */
#define NOTE_NO_SERVER  "서버를 띄우지 못했어요"
#define NOTE_SLOW       "서버가 6초 안에 뜨지 않았어요"
#define NOTE_GONE       "서버가 꺼졌어요"
#define NOTE_CODE       "방 번호를 다시 봐 주세요"
#define NOTE_NO_SUCH    "그 번호의 방이 없어요. 번호를 다시 봐요"
#define NOTE_WAIT_IP    "내 주소를 찾는 중이에요. 잠깐 뒤에 다시"
#define NOTE_NO_IP      "내 주소를 몰라요. 전체 주소를 쳐 주세요"
#define NOTE_NO_ROOM    "고를 방이 없어요. 방 번호를 쳐 주세요"
#define NOTE_VERSION    "버전이 달라 들어갈 수 없어요"
#define NOTE_NAME_EMPTY "이름을 한 글자 이상 적어 주세요"
#define NOTE_NAME_BAD   "이름에 쓸 수 없는 글자가 있어요"

static int port_of(const room_t *r) { return r->hooks.port > 0 ? r->hooks.port : PROTO_PORT; }
static int find_port_of(const room_t *r) { return r->hooks.find_port > 0 ? r->hooks.find_port : port_of(r); }

static int64_t mono_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static void note(room_t *r, const char *s) { snprintf(r->note, sizeof r->note, "%s", s); }

/* ---- 주소와 방 번호 ---------------------------------------------------------------------- */
/* 점으로 나뉜 마디(숫자만, 마디마다 1~3자리, 0~255, 빈 마디 없음)를 읽는다. 마디 수(1~4), 틀리면 0 */
static int parts(const char *s, int part[4])
{
    int n = 0;
    if (!s || !*s) return 0;
    for (;;) {
        int v = 0, digits = 0;
        for (; *s >= '0' && *s <= '9'; s++) {
            if (++digits > 3) return 0;
            v = v * 10 + (*s - '0');
        }
        if (digits == 0 || v > 255 || n == 4) return 0;
        part[n++] = v;
        if (*s == '\0') return n;
        if (*s++ != '.') return 0;
    }
}

/* 네 마디를 out에 적는다. 들어가지 않으면 ""과 0 */
static int put_ip(char *out, size_t cap, const int p[4])
{
    int n = snprintf(out, cap, "%d.%d.%d.%d", p[0], p[1], p[2], p[3]);
    if (n < 0 || (size_t)n >= cap) {
        out[0] = '\0';
        return 0;
    }
    return 1;
}

int room_code(const char *ip, char *out, size_t cap)
{
    int p[4];
    if (!out || cap == 0) return 0;
    out[0] = '\0';
    if (parts(ip, p) != 4) return 0;
    int n = snprintf(out, cap, "%d.%d", p[2], p[3]);
    if (n < 0 || (size_t)n >= cap) {
        out[0] = '\0';
        return 0;
    }
    return 1;
}

int room_resolve(const char *typed, const char *my_ip, char *out, size_t cap)
{
    int t[4], m[4] = { 0 }, a[4], n;
    if (!out || cap == 0) return 0;
    out[0] = '\0';
    if ((n = parts(typed, t)) == 0) return 0;
    if (n < 4 && parts(my_ip, m) != 4) return 0;
    for (int i = 0; i < 4; i++) a[i] = i < 4 - n ? m[i] : t[i - (4 - n)];
    return put_ip(out, cap, a);
}

/* 글자열에서 IPv4 주소로 읽히는 첫 덩어리(숫자와 점이 이어진 것)를 out에 적는다. 없으면 0.
 * powershell.exe의 출력은 줄 끝이 \r\n이고 주소가 여럿이면 줄마다 하나다 */
static int first_ip(const char *s, char *out, size_t cap)
{
    while (*s) {
        char tok[24];
        size_t n = 0;
        int p[4], over = 0;
        if (!(*s >= '0' && *s <= '9')) { s++; continue; }
        for (; (*s >= '0' && *s <= '9') || *s == '.'; s++) {
            if (n < sizeof tok - 1) tok[n++] = *s;
            else over = 1;
        }
        tok[n] = '\0';
        if (!over && parts(tok, p) == 4 && put_ip(out, cap, p)) return 1;
    }
    return 0;
}

static int private_ip(uint32_t a)
{
    return (a >> 24) == 10 || (a >> 20) == 0xAC1 || (a >> 16) == 0xC0A8;    /* 10/8, 172.16/12, 192.168/16 */
}

/* 주소 후보(addr는 호스트 바이트 순서, flags는 그 인터페이스의 IFF_*) 가운데 다른 컴퓨터가 닿을 만한 것을 고른다.
 * 켜져 있고(IFF_UP) 선이 이어져 있고(IFF_RUNNING) 루프백이 아닌 것만 본다: 선이 없는 다리(docker0, virbr0)는 켜져 있고
 * 사설 주소라도 밖에서 닿지 않는다. 그 가운데 사설 주소를 앞세우고, 같으면 먼저 온 것. 고른 차례, 없으면 -1.
 * 기본 경로를 알 수 없을 때 local_ip가 쓴다. 검사가 직접 부르므로 static이 아니다 */
int room_pick_ip(const uint32_t *addr, const unsigned *flags, int n)
{
    int best = -1;
    for (int i = 0; i < n; i++) {
        if ((flags[i] & (IFF_UP | IFF_RUNNING)) != (IFF_UP | IFF_RUNNING) || (flags[i] & IFF_LOOPBACK)) continue;
        if (addr[i] == 0 || (addr[i] >> 24) == 127) continue;
        if (best < 0 || (private_ip(addr[i]) && !private_ip(addr[best]))) best = i;
    }
    return best;
}

/* 이 컴퓨터의 주소: 기본 경로가 나가는 인터페이스의 IPv4. UDP 소켓을 바깥 주소에 connect하면(UDP의 connect는 아무것도
 * 보내지 않는다) 커널이 그리로 보낼 때 쓸 주소를 정해 두므로 getsockname으로 읽는다. 기본 경로가 없으면(바깥으로 가는
 * 길이 없는 망) 인터페이스 목록에서 고른다(room_pick_ip). 없으면 0.
 * WSL에서는 WSL 가상 머신 자신의 주소(윈도우 뒤에 숨은 것)가 나온다. portproxy가 넘겨줄 곳이 이것이다 */
static int local_ip(char *out, size_t cap)
{
    struct sockaddr_in to = { .sin_family = AF_INET, .sin_port = htons(53) }, me;
    socklen_t len = sizeof me;
    struct ifaddrs *list;
    uint32_t addr[32];
    unsigned flags[32];
    int n = 0, ok = 0, fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    inet_pton(AF_INET, "1.1.1.1", &to.sin_addr);
    if (fd >= 0) {
        ok = connect(fd, (struct sockaddr *)&to, sizeof to) == 0 && getsockname(fd, (struct sockaddr *)&me, &len) == 0 &&
             me.sin_family == AF_INET && me.sin_addr.s_addr != htonl(INADDR_ANY) && (ntohl(me.sin_addr.s_addr) >> 24) != 127;
        close(fd);
    }
    if (ok) return inet_ntop(AF_INET, &me.sin_addr, out, (socklen_t)cap) != NULL;
    if (getifaddrs(&list) != 0) return 0;
    for (struct ifaddrs *i = list; i && n < 32; i = i->ifa_next) {
        struct sockaddr_in sa;
        if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET) continue;
        memcpy(&sa, i->ifa_addr, sizeof sa);
        addr[n] = ntohl(sa.sin_addr.s_addr);
        flags[n++] = i->ifa_flags;
    }
    freeifaddrs(list);
    int k = room_pick_ip(addr, flags, n);
    if (k < 0) return 0;
    struct in_addr x = { htonl(addr[k]) };
    return inet_ntop(AF_INET, &x, out, (socklen_t)cap) != NULL;
}

/* a가 이 컴퓨터의 주소 가운데 하나인가(루프백 포함) */
static int is_local(struct in_addr a)
{
    struct ifaddrs *list;
    int yes = a.s_addr == htonl(INADDR_LOOPBACK);
    if (yes || getifaddrs(&list) != 0) return yes;
    for (struct ifaddrs *i = list; i && !yes; i = i->ifa_next) {
        struct sockaddr_in sa;
        if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET) continue;
        memcpy(&sa, i->ifa_addr, sizeof sa);
        yes = sa.sin_addr.s_addr == a.s_addr;
    }
    freeifaddrs(list);
    return yes;
}

/* ---- 이름 -------------------------------------------------------------------------------- */
static void trim_end(char *s)
{
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t')) s[--n] = '\0';
}

/* 바른 UTF-8이고 제어 글자가 없다 */
static int name_ok(const char *s)
{
    for (int c; (c = utf8_next(&s)) != 0;)
        if (c == 0xFFFD || c < 0x20 || c == 0x7f) return 0;
    return 1;
}

/* src의 첫 줄에서 앞뒤 빈칸을 떼고 글자 경계에서 잘라 dst(ROOM_NAME_CAP)에 담는다. 이름으로 쓸 수 없으면 "" */
static void clean_name(char *dst, const char *src)
{
    char line[256];
    size_t n = 0;
    if (!src) src = "";
    while (*src == ' ' || *src == '\t') src++;
    while (src[n] && src[n] != '\n' && src[n] != '\r' && n < sizeof line - 1) {
        line[n] = src[n];
        n++;
    }
    line[n] = '\0';
    utf8_copy(dst, ROOM_NAME_CAP, line);
    trim_end(dst);
    if (!name_ok(dst)) dst[0] = '\0';
}

static void load_name(room_t *r)
{
    char buf[256];
    ssize_t n;
    r->name[0] = '\0';
    if (!r->hooks.name_path) return;
    int fd = open(r->hooks.name_path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return;
    while ((n = read(fd, buf, sizeof buf - 1)) < 0 && errno == EINTR) {}
    close(fd);
    if (n <= 0) return;
    buf[n] = '\0';
    clean_name(r->name, buf);
}

static void save_name(const room_t *r)
{
    char line[ROOM_NAME_CAP + 1];
    if (!r->hooks.name_path) return;
    int fd = open(r->hooks.name_path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0) return;
    size_t n = (size_t)snprintf(line, sizeof line, "%s\n", r->name), done = 0;
    while (done < n) {
        ssize_t k = write(fd, line + done, n - done);
        if (k < 0 && errno == EINTR) continue;
        if (k <= 0) break;
        done += (size_t)k;
    }
    close(fd);
}

/* UTF-8에서 앞 바이트가 c인 글자의 바이트 수. 앞 바이트가 될 수 없으면 0 */
static int seq_len(int c)
{
    return c < 0x80 ? 1 : c >= 0xC2 && c <= 0xDF ? 2 : c >= 0xE0 && c <= 0xEF ? 3 : c >= 0xF0 && c <= 0xF4 ? 4 : 0;
}

/* s의 끝 글자가 덜 왔으면(뒷 바이트가 아직 오는 중) 그 글자의 시작 자리를 *at에 넣고 더 와야 할 바이트 수를, 아니면 0 */
static int unfinished(const char *s, size_t *at)
{
    size_t len = strlen(s), i = len;
    while (i > 0 && ((unsigned char)s[i - 1] & 0xC0) == 0x80) i--;
    if (i == 0) return 0;
    int need = seq_len((unsigned char)s[i - 1]);
    size_t have = len - (i - 1);
    if (need <= 1 || (size_t)need <= have) return 0;
    *at = i - 1;
    return need - (int)have;
}

static void start_edit(room_t *r)
{
    r->editing = 1;
    snprintf(r->edit, sizeof r->edit, "%s", r->name);
}

/* 이름의 알림(빈 이름, 쓸 수 없는 글자)을 지운다. 다른 알림은 둔다 */
static void clear_name_note(room_t *r)
{
    if (strcmp(r->note, NOTE_NAME_BAD) == 0 || strcmp(r->note, NOTE_NAME_EMPTY) == 0) r->note[0] = '\0';
}

/* ENTER: 덜 온 글자를 버리고 앞뒤 빈칸을 뗀 것이 비어 있지 않고 바르면 이름으로 정한다 */
static void accept_edit(room_t *r)
{
    char raw[ROOM_NAME_CAP], name[ROOM_NAME_CAP];
    size_t at;
    snprintf(raw, sizeof raw, "%s", r->edit);
    if (unfinished(raw, &at)) raw[at] = '\0';
    clean_name(name, raw);
    if (!name[0]) {
        trim_end(raw);
        note(r, raw[strspn(raw, " ")] ? NOTE_NAME_BAD : NOTE_NAME_EMPTY);
        return;
    }
    memcpy(r->name, name, sizeof r->name);
    save_name(r);
    r->editing = 0;
    clear_name_note(r);
}

/* 이름을 고치는 중의 키. 글자는 다 들어갈 때만 붙인다: 한글 한 글자(3바이트)가 반만 들어가 깨지지 않게 앞 바이트에서
 * 글자 전체가 들어갈지 보고, 뒷 바이트는 덜 온 글자가 있을 때만 받는다 */
static void edit_key(room_t *r, int code)
{
    size_t len = strlen(r->edit), at = len;
    int more = unfinished(r->edit, &at);
    if (code == '\r' || code == '\n') { accept_edit(r); return; }
    if (code == 0x7f || code == 8) {                             /* 한 글자(덜 온 글자면 그 바이트들)를 지운다 */
        if (more) len = at;
        else {
            while (len > 0 && ((unsigned char)r->edit[len - 1] & 0xC0) == 0x80) len--;
            if (len > 0) len--;
        }
        r->edit[len] = '\0';
        return;
    }
    if (code < 0x20 || code == 0x7f || code > 0xff) return;      /* 글자가 아닌 키(방향키, ESC, TAB 따위) */
    if ((code & 0xC0) == 0x80) {                                 /* 뒷 바이트 */
        if (more) { r->edit[len] = (char)code; r->edit[len + 1] = '\0'; }
        return;
    }
    if (more) r->edit[len = at] = '\0';                          /* 덜 온 글자를 두고 새 글자가 왔다: 덜 온 것은 버린다 */
    int need = seq_len(code);
    if (need == 0 || len + (size_t)need > ROOM_NAME_CAP - 1) return;
    r->edit[len] = (char)code;
    r->edit[len + 1] = '\0';
}

/* ---- 자식(윈도우 프로그램) ------------------------------------------------------------------ */
/* argv[0]을 띄운다(이름에 /가 없으면 PATH에서 찾는다). 표준 입력은 /dev/null(윈도우 프로그램이 게임의 터미널에서 키를
 * 가져가지 않게), 표준 출력과 오류는 한 파이프로 받는다(부모 쪽은 논블로킹). 띄우지 못했으면 pid가 -1로 남는다 */
static void spawn(room_t *r, const char *const argv[])
{
    int fd[2];
    r->len = 0;
    r->out[0] = '\0';
    if (pipe2(fd, O_CLOEXEC) != 0) return;
    pid_t pid = fork();
    if (pid < 0) {
        close(fd[0]);
        close(fd[1]);
        return;
    }
    if (pid == 0) {
        signal(SIGPIPE, SIG_DFL);
        int in = open("/dev/null", O_RDONLY);
        if (in < 0 || dup2(in, STDIN_FILENO) < 0 || dup2(fd[1], STDOUT_FILENO) < 0 || dup2(fd[1], STDERR_FILENO) < 0) _exit(126);
        if (in > STDERR_FILENO) close(in);
        execvp(argv[0], (char *const *)argv);
        _exit(127);
    }
    close(fd[1]);
    int fl = fcntl(fd[0], F_GETFL);
    if (fl >= 0) fcntl(fd[0], F_SETFL, fl | O_NONBLOCK);
    r->pid = pid;
    r->out_fd = fd[0];
}

/* 와 있는 출력을 모두 읽어 r->out에 붙인다. 넘치는 것은 버린다(읽기는 계속한다: 자식이 쓰다가 막히지 않게) */
static void drain(room_t *r)
{
    char buf[1024];
    if (r->out_fd < 0) return;
    for (;;) {
        ssize_t n = read(r->out_fd, buf, sizeof buf);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return;
        size_t room = sizeof r->out - 1 - r->len, k = (size_t)n < room ? (size_t)n : room;
        memcpy(r->out + r->len, buf, k);
        r->len += k;
        r->out[r->len] = '\0';
    }
}

/* 도는 자식이 있으면 죽이고 거둔다. out_fd도 닫는다(RH_SERVER에서는 시험 접속의 소켓이다) */
static void stop_child(room_t *r)
{
    if (r->pid > 0) {
        kill(r->pid, SIGKILL);
        while (waitpid(r->pid, NULL, 0) < 0 && errno == EINTR) {}
    }
    if (r->out_fd >= 0) close(r->out_fd);
    r->pid = -1;
    r->out_fd = -1;
}

/* 출력을 모으고 자식이 끝났는지 본다. 기다리지 않는다.
 *   0 아직 돈다, 1 끝났고 거뒀다(*code: 끝난 값. 띄우지 못했으면 127, 신호로 끝났으면 -1),
 *   2 at에서 limit_ms가 지나 죽이고 거뒀다 */
static int wait_child(room_t *r, int64_t now, int limit_ms, int *code)
{
    int st = 0;
    *code = 127;
    if (r->pid < 0) {
        stop_child(r);
        return 1;
    }
    pid_t p = waitpid(r->pid, &st, WNOHANG);
    int running = p == 0 || (p < 0 && errno == EINTR);
    drain(r);
    if (running) {
        if (now - r->at < limit_ms) return 0;
        stop_child(r);
        return 2;
    }
    *code = p == r->pid && WIFEXITED(st) ? WEXITSTATUS(st) : -1;
    r->pid = -1;                                                 /* 이미 거뒀다. stop_child는 파이프만 닫는다 */
    stop_child(r);
    return 1;
}

/* av에 powershell.exe -NoProfile -Command 를 채운다. 채운 수 */
static int powershell(const room_t *r, const char **av)
{
    av[0] = r->hooks.powershell ? r->hooks.powershell : "powershell.exe";
    av[1] = "-NoProfile";
    av[2] = "-Command";
    return 3;
}

/* 윈도우에 이 컴퓨터의 주소를 묻는다(기본 게이트웨이가 있고 켜진 어댑터의 IPv4). 답은 r->out에 모인다 */
static void ask_windows_ip(room_t *r, int64_t now)
{
    const char *av[5];
    int n = powershell(r, av);
    av[n++] = ADDR_PS;
    av[n] = NULL;
    spawn(r, av);
    r->at = now;
}

/* ---- 서버 -------------------------------------------------------------------------------- */
/* fork한 자식에서 3번부터의 파일을 모두 닫는다(exec 앞. 그래서 malloc을 쓰는 /proc 읽기는 하지 않는다).
 * close_range가 없거나(옛 C 라이브러리) 커널이 모르면(ENOSYS) 열 수 있는 번호의 한도까지 하나씩 닫는다 */
static void close_from_3(void)
{
    struct rlimit rl;
#ifdef HAVE_CLOSE_RANGE
    if (close_range(3, ~0U, 0) == 0) return;
#endif
    int top = getrlimit(RLIMIT_NOFILE, &rl) == 0 && rl.rlim_cur != RLIM_INFINITY && rl.rlim_cur < 65536 ? (int)rl.rlim_cur : 65536;
    for (int fd = 3; fd < top; fd++) close(fd);
}

/* 서버를 띄운다: 서버 --port=N --brain=real(진짜 뇌의 자료가 없으면 서버가 스스로 규칙 뇌로 바꾼다). 표준 입력은
 * /dev/null, 출력은 server_log에 붙여 쓴다. 게임에서 물려받은 것은 끊는다: 막아 둔 시그널과 무시하는 시그널(서버는
 * SIGTERM, SIGCHLD를 자기 식으로 받는다), 열린 파일(CLOEXEC가 아닌 것이 오래 사는 서버에 새지 않게). 폴더는 그대로 */
static int start_server(room_t *r)
{
    char port[24];
    const char *log = r->hooks.server_log ? r->hooks.server_log : "/dev/null";
    if (!r->hooks.server) return -1;
    snprintf(port, sizeof port, "--port=%d", port_of(r));
    const char *av[] = { r->hooks.server, port, "--brain=real", NULL };
    pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid == 0) {
        sigset_t none;
        sigemptyset(&none);
        sigprocmask(SIG_SETMASK, &none, NULL);
        for (int s = 1; s < NSIG; s++) signal(s, SIG_DFL);
        int in = open("/dev/null", O_RDONLY), out = open(log, O_WRONLY | O_CREAT | O_APPEND, 0644);
        if (in < 0 || out < 0 || dup2(in, STDIN_FILENO) < 0 || dup2(out, STDOUT_FILENO) < 0 || dup2(out, STDERR_FILENO) < 0)
            _exit(126);
        close_from_3();
        execv(av[0], (char *const *)av);
        _exit(127);
    }
    r->server_pid = pid;
    return 0;
}

/* 우리가 띄운 서버가 끝났으면 거둔다. 끝났으면 1 */
static int server_gone(room_t *r)
{
    if (r->server_pid <= 0) return 0;
    pid_t p = waitpid(r->server_pid, NULL, WNOHANG);
    if (p == r->server_pid || (p < 0 && errno == ECHILD)) {
        r->server_pid = -1;
        return 1;
    }
    return 0;
}

/* 우리가 띄운 서버를 끝낸다. gently면 SIGTERM을 보내고 3초까지 기다린다(서버가 공유 메모리와 관리 창구를 치운다).
 * 그래도 살아 있거나 gently가 아니면 SIGKILL. 늘 거둔다 */
static void stop_server(room_t *r, int gently)
{
    pid_t pid = r->server_pid;
    if (pid <= 0) return;
    r->server_pid = -1;
    if (gently) {
        kill(pid, SIGTERM);
        for (int64_t end = mono_ms() + TERM_MS;;) {
            pid_t p = waitpid(pid, NULL, WNOHANG);
            if (p == pid || (p < 0 && errno != EINTR)) return;
            if (mono_ms() >= end) break;
            struct timespec nap = { 0, 10 * 1000000L };
            nanosleep(&nap, NULL);
        }
    }
    kill(pid, SIGKILL);
    while (waitpid(pid, NULL, 0) < 0 && errno == EINTR) {}
}

/* 127.0.0.1:포트에 논블로킹 connect를 건다. 1 됐다, 0 안 된다, -1 아직 모른다(소켓은 r->out_fd에 둔다) */
static int probe_start(room_t *r)
{
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons((uint16_t)port_of(r)),
                             .sin_addr = { htonl(INADDR_LOOPBACK) } };
    int fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) return 0;
    if (connect(fd, (struct sockaddr *)&a, sizeof a) == 0) {
        close(fd);
        return 1;
    }
    if (errno == EINPROGRESS || errno == EINTR) {
        r->out_fd = fd;
        return -1;
    }
    close(fd);
    return 0;
}

/* 걸어 둔 connect의 결과. 1 됐다, 0 안 됐다(소켓은 닫는다), -1 아직 */
static int probe_done(room_t *r)
{
    struct pollfd pf = { r->out_fd, POLLOUT, 0 };
    int err = 0;
    socklen_t len = sizeof err;
    if (poll(&pf, 1, 0) <= 0) return -1;
    if (getsockopt(r->out_fd, SOL_SOCKET, SO_ERROR, &err, &len) != 0) err = errno;
    close(r->out_fd);
    r->out_fd = -1;
    return err == 0;
}

/* ---- 표시 파일과 관리자 스크립트 --------------------------------------------------------------- */
static void drop_marker(room_t *r)
{
    if (r->marker[0]) unlink(r->marker);
    r->marker[0] = '\0';
}

/* <marker_dir>/ssp_room_<pid>를 새로 만든다(내용은 보지 않는다. 사람이 보라고 포트를 적는다).
 * /tmp는 누구나 쓰는 곳이고 이름은 짐작할 수 있다: 남이 그 자리에 둔 링크를 따라가 다른 파일을 덮어쓰지 않게 O_EXCL과
 * O_NOFOLLOW로 만든다. 이미 있으면 같은 pid를 썼던 옛 프로세스가 남긴 우리 파일(보통 파일이고 주인이 우리)일 때만 지우고
 * 한 번 더 만든다. 그래도 안 되면 만들지 않는다(부르는 쪽은 포트를 열지 못한 것으로 친다) */
static int make_marker(room_t *r)
{
    char dir[PATH_MAX], line[16];
    struct stat st;
    const int how = O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC;
    if (!realpath(r->hooks.marker_dir ? r->hooks.marker_dir : "/tmp", dir)) return 0;
    int n = snprintf(r->marker, sizeof r->marker, "%s/ssp_room_%d", strcmp(dir, "/") == 0 ? "" : dir, (int)getpid());
    if (n < 0 || (size_t)n >= sizeof r->marker) { r->marker[0] = '\0'; return 0; }
    int fd = open(r->marker, how, 0600);
    if (fd < 0 && errno == EEXIST && lstat(r->marker, &st) == 0 && S_ISREG(st.st_mode) && st.st_uid == geteuid() &&
        unlink(r->marker) == 0)
        fd = open(r->marker, how, 0600);
    if (fd < 0) { r->marker[0] = '\0'; return 0; }
    n = snprintf(line, sizeof line, "%d\n", port_of(r));
    if (write(fd, line, (size_t)n) < 0) {}                       /* 내용은 보지 않는다 */
    close(fd);
    return 1;
}

typedef struct { char *s; size_t cap, n; int over; } text_t;

static void put(text_t *t, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int k = vsnprintf(t->s + t->n, t->cap - t->n, fmt, ap);
    va_end(ap);
    if (k < 0 || (size_t)k >= t->cap - t->n) t->over = 1;
    else t->n += (size_t)k;
}

/* PowerShell의 작은따옴표 글자열 안에 넣는다('는 ''로). slash면 /를 \로 바꾼다 */
static void put_quoted(text_t *t, const char *s, int slash)
{
    for (; *s; s++) {
        if (*s == '\'') put(t, "''");
        else put(t, "%c", slash && *s == '/' ? '\\' : *s);
    }
}

/* UTF-8을 UTF-16LE로. 바이트 수, 넘치면 0 */
static size_t utf16le(const char *s, unsigned char *out, size_t cap)
{
    size_t n = 0;
    for (int c; (c = utf8_next(&s)) != 0;) {
        unsigned u[2] = { (unsigned)c, 0 };
        int k = 1;
        if (c > 0xFFFF) {
            u[0] = 0xD800 + ((unsigned)(c - 0x10000) >> 10);
            u[1] = 0xDC00 + ((unsigned)(c - 0x10000) & 0x3FF);
            k = 2;
        }
        for (int i = 0; i < k; i++) {
            if (n + 2 > cap) return 0;
            out[n++] = (unsigned char)(u[i] & 0xFF);
            out[n++] = (unsigned char)(u[i] >> 8);
        }
    }
    return n;
}

/* base64. 끝의 0까지 넣을 자리가 없으면 0 */
static int base64(const unsigned char *in, size_t n, char *out, size_t cap)
{
    static const char abc[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t k = 0;
    if ((n + 2) / 3 * 4 + 1 > cap) return 0;
    for (size_t i = 0; i < n; i += 3) {
        unsigned v = (unsigned)in[i] << 16 | (i + 1 < n ? (unsigned)in[i + 1] << 8 : 0) | (i + 2 < n ? in[i + 2] : 0);
        out[k++] = abc[v >> 18 & 63];
        out[k++] = abc[v >> 12 & 63];
        out[k++] = i + 1 < n ? abc[v >> 6 & 63] : '=';
        out[k++] = i + 2 < n ? abc[v & 63] : '=';
    }
    out[k] = '\0';
    return 1;
}

/* 관리자 PowerShell이 돌 스크립트(맨 위의 설명). wsl_ip는 portproxy가 넘겨줄 이 WSL의 주소 */
static int watch_script(const room_t *r, const char *distro, const char *wsl_ip, char *s, size_t cap)
{
    text_t t = { s, cap, 0, 0 };
    int port = port_of(r);
    s[0] = '\0';
    put(&t, "$m = '\\\\wsl.localhost\\");
    put_quoted(&t, distro, 0);
    put_quoted(&t, r->marker, 1);
    put(&t, "'\n");
    put(&t, "if (-not (Test-Path $m)) { $m = '\\\\wsl$\\");     /* 옛 윈도우는 \\wsl$ 만 안다 */
    put_quoted(&t, distro, 0);
    put_quoted(&t, r->marker, 1);
    put(&t, "' }\n");
    put(&t, "if (Test-Path $m) {\n");
    /* 이 포트에 사람이 넣어 둔 전달(README의 손으로 하는 법은 같은 열쇠 listenport, listenaddress=0.0.0.0를 쓴다)이 있으면
     * 그 줄을 기억해 두었다가 끝날 때 되돌린다. 머리글은 윈도우의 언어마다 다르므로(코드 페이지가 달라 깨져 오기도 한다)
     * 자료 줄을 꼴로 찾는다: 빈칸으로 나뉜 네 마디 "0.0.0.0 포트 주소 포트" */
    put(&t, "  $old = $null\n");
    put(&t, "  foreach ($l in @(netsh interface portproxy show v4tov4)) {\n");
    put(&t, "    $f = @(\"$l\".Trim() -split '\\s+' | Where-Object { $_ })\n");
    put(&t, "    if ($f.Count -eq 4 -and $f[0] -eq '0.0.0.0' -and $f[1] -eq '%d' -and $f[3] -match '^[0-9]+$') "
            "{ $old = $f; break }\n", port);
    put(&t, "  }\n");
    /* add가 이미 있는 열쇠를 고쳐 쓰는지는 윈도우의 판마다 믿을 수 없어 늘 지우고 더한다 */
    put(&t, "  netsh interface portproxy delete v4tov4 listenport=%d listenaddress=0.0.0.0 | Out-Null\n", port);
    put(&t, "  netsh interface portproxy add v4tov4 listenport=%d listenaddress=0.0.0.0 connectport=%d connectaddress=%s"
            " | Out-Null\n", port, port, wsl_ip);
    put(&t, "  Remove-NetFirewallRule -DisplayName '" RULE "' -ErrorAction SilentlyContinue\n");
    put(&t, "  New-NetFirewallRule -DisplayName '" RULE "' -Direction Inbound -Protocol TCP -LocalPort %d -Action Allow"
            " | Out-Null\n", port);
    put(&t, "  while (Test-Path $m) { Start-Sleep -Seconds 2 }\n");
    put(&t, "  netsh interface portproxy delete v4tov4 listenport=%d listenaddress=0.0.0.0 | Out-Null\n", port);
    put(&t, "  if ($old) { netsh interface portproxy add v4tov4 listenport=%d listenaddress=0.0.0.0 "
            "connectport=$($old[3]) connectaddress=$($old[2]) | Out-Null }\n", port);
    put(&t, "  Remove-NetFirewallRule -DisplayName '" RULE "' -ErrorAction SilentlyContinue\n");
    put(&t, "}\n");
    return !t.over;
}

/* 표시 파일을 만들고 관리자 PowerShell을 띄운다(윈도우가 허락을 묻는 창을 띄운다). 띄웠으면 1 */
static int launch_watch(room_t *r, int64_t now)
{
    char wsl_ip[ROOM_IP_CAP], script[3072], b64[8200], cmd[8400];
    unsigned char u16[6144];
    const char *distro = r->hooks.distro ? r->hooks.distro : getenv("WSL_DISTRO_NAME");
    if (!distro || !*distro || !local_ip(wsl_ip, sizeof wsl_ip) || !make_marker(r)) return 0;
    size_t n;
    if (!watch_script(r, distro, wsl_ip, script, sizeof script) || (n = utf16le(script, u16, sizeof u16)) == 0 ||
        !base64(u16, n, b64, sizeof b64)) {
        drop_marker(r);
        return 0;
    }
    snprintf(cmd, sizeof cmd, "Start-Process powershell -Verb RunAs -WindowStyle Hidden "
                              "-ArgumentList '-NoProfile','-EncodedCommand','%s'", b64);
    const char *av[5];
    int k = powershell(r, av);
    av[k++] = cmd;
    av[k] = NULL;
    spawn(r, av);
    if (r->pid < 0) {
        drop_marker(r);
        return 0;
    }
    r->at = now;
    r->next_at = ASKING;
    return 1;
}

/* netsh interface portproxy show v4tov4 의 출력에 포트와 주소가 둘 다 낱말로 든 줄이 있는가.
 * 줄은 "0.0.0.0         4620        172.29.118.5    4620" 꼴이다. 주소도 보는 것은 지난번에 남은 옛 주소의 줄을 열린
 * 것으로 치지 않으려는 것이다(WSL의 주소는 켤 때마다 바뀐다) */
static int proxy_listed(const char *out, int port, const char *ip)
{
    char want[12];
    size_t wn = (size_t)snprintf(want, sizeof want, "%d", port), in = strlen(ip);
    for (const char *s = out; *s;) {
        const char *e = s + strcspn(s, "\n");
        int has_port = 0, has_ip = 0;
        for (const char *p = s; p < e;) {
            while (p < e && (*p == ' ' || *p == '\t' || *p == '\r')) p++;
            const char *w = p;
            while (p < e && *p != ' ' && *p != '\t' && *p != '\r') p++;
            if ((size_t)(p - w) == wn && memcmp(w, want, wn) == 0) has_port = 1;
            if (in > 0 && (size_t)(p - w) == in && memcmp(w, ip, in) == 0) has_ip = 1;
        }
        if (has_port && has_ip) return 1;
        s = *e ? e + 1 : e;
    }
    return 0;
}

/* ---- 방 만들기의 걸음 ---------------------------------------------------------------------- */
static void enter(room_t *r, room_host_step_t step, int64_t now)
{
    r->step = step;
    r->at = now;
    r->next_at = now;
}

static void fail(room_t *r, const char *why)
{
    stop_child(r);
    stop_server(r, 0);                                           /* 뜨지 못한 서버다. 기다리지 않는다 */
    drop_marker(r);
    r->step = RH_FAIL;
    note(r, why);
}

static void ready(room_t *r, int open, int64_t now)
{
    if (open != ROOM_PORT_OPEN) drop_marker(r);                  /* 관리자 스크립트가 돌고 있다면 끝나게 */
    r->open = open;
    enter(r, RH_READY, now);
}

static void server_step(room_t *r, int64_t now)
{
    int ok;
    if (server_gone(r)) { fail(r, NOTE_NO_SERVER); return; }    /* 실행 파일이 없거나 포트를 열지 못했다 */
    if (r->out_fd >= 0) {
        if ((ok = probe_done(r)) < 0) {
            if (r->server_pid > 0 ? now - r->at < START_MS : now - r->next_at < PROBE_MS) return;
            close(r->out_fd);
            r->out_fd = -1;
            ok = 0;
        }
    } else {
        if (now < r->next_at) return;
        if ((ok = probe_start(r)) < 0) {
            r->next_at = now;                                    /* 건 때 */
            return;
        }
    }
    if (ok) {                                                    /* 서버가 있다(이미 있었거나 우리 것이 떴다) */
        enter(r, RH_ADDR, now);
        if (r->hooks.wsl) ask_windows_ip(r, now);
        return;
    }
    if (r->server_pid < 0) {                                     /* 아무도 없다: 우리가 띄운다 */
        if (start_server(r) != 0) { fail(r, NOTE_NO_SERVER); return; }
        r->at = now;
    } else if (now - r->at >= START_MS) {
        fail(r, NOTE_SLOW);
        return;
    }
    r->next_at = now + PROBE_EVERY_MS;
}

static void addr_step(room_t *r, int64_t now)
{
    int code;
    if (!r->hooks.wsl) {
        if (!local_ip(r->ip, sizeof r->ip)) r->ip[0] = '\0';
        ready(r, ROOM_PORT_NA, now);
        return;
    }
    if (wait_child(r, now, WAIT_MS, &code) == 0) return;
    if (!first_ip(r->out, r->ip, sizeof r->ip)) r->ip[0] = '\0';
    if (!r->ip[0]) {                                             /* 다른 컴퓨터에 불러 줄 주소가 없다: 포트를 열 까닭도 없다 */
        ready(r, ROOM_PORT_SHUT, now);
        return;
    }
    enter(r, RH_PORT, now);
    r->next_at = NOT_YET;
}

/* 포트가 열렸는지 한 번 본 결과 */
static void checked(room_t *r, int found, int64_t now)
{
    if (found) ready(r, ROOM_PORT_OPEN, now);
    else if (now >= r->next_at) ready(r, ROOM_PORT_SHUT, now);
    else r->at = now + CHECK_EVERY_MS;
}

static void port_step(room_t *r, int64_t now)
{
    int code, w;
    char wsl_ip[ROOM_IP_CAP] = "";
    if (r->next_at == NOT_YET) {
        /* 이름을 치는 동안에는 창을 띄우지 않는다: 창이 키를 가져가고, 화면은 창의 안내 대신 이름을 묻고 있다 */
        if (r->editing) return;
        if (!launch_watch(r, now)) ready(r, ROOM_PORT_SHUT, now);
        return;
    }
    if (r->next_at == ASKING) {
        if ((w = wait_child(r, now, ASK_WAIT_MS, &code)) == 0) return;
        /* 사람이 답했다. 허락했으면(0으로 끝남) 관리자 스크립트가 열 때까지 8초 동안 본다. 거절했거나 답이 없었으면 한 번만
         * 본다(전에 열어 둔 것이 있을 수 있다) */
        r->next_at = w == 1 && code == 0 ? now + CHECK_MS : now;
        r->at = now;
    }
    if (r->pid < 0) {                                            /* 다음 확인을 띄울 때를 기다린다 */
        if (now < r->at) return;
        const char *av[] = { r->hooks.netsh ? r->hooks.netsh : "netsh.exe", "interface", "portproxy", "show", "v4tov4", NULL };
        spawn(r, av);
        r->at = now;
        if (r->pid < 0) checked(r, 0, now);
        return;
    }
    if ((w = wait_child(r, now, WAIT_MS, &code)) == 0) return;
    local_ip(wsl_ip, sizeof wsl_ip);
    checked(r, w == 1 && proxy_listed(r->out, port_of(r), wsl_ip), now);
}

static void host_tick(room_t *r, int64_t now)
{
    if ((r->step == RH_ADDR || r->step == RH_PORT || r->step == RH_READY) && server_gone(r)) {
        if (r->mode == ROOM_HOST) fail(r, NOTE_GONE);
        else {                                                   /* 방 참가 화면에 있다: 그 화면의 알림을 덮지 않고 접어 둔다 */
            drop_marker(r);
            r->step = RH_IDLE;
            r->ip[0] = '\0';
            r->open = ROOM_PORT_NA;
        }
        return;
    }
    switch (r->step) {
    case RH_SERVER: server_step(r, now); break;
    case RH_ADDR:   addr_step(r, now); break;
    case RH_PORT:   port_step(r, now); break;
    default:        break;
    }
}

static void host_start(room_t *r, int64_t now)
{
    stop_child(r);
    drop_marker(r);
    r->ip[0] = '\0';
    r->open = ROOM_PORT_NA;
    r->note[0] = '\0';
    enter(r, RH_SERVER, now);
    server_step(r, now);                                         /* 바로 접속을 걸어 본다 */
}

/* 방 만들기를 접는다: 자식, 시험 접속, 우리 서버, 표시 파일(관리자 스크립트가 포트를 닫는다) */
static void host_stop(room_t *r)
{
    stop_child(r);
    stop_server(r, 1);
    drop_marker(r);
    r->step = RH_IDLE;
    r->ip[0] = '\0';
    r->open = ROOM_PORT_NA;
    r->at = r->next_at = 0;
}

/* ---- 방 참가 ----------------------------------------------------------------------------- */
static int preset(const room_t *r) { return r->hooks.preset_host && r->hooks.preset_host[0]; }

static int find_entry(const room_t *r, const char *ip, int port)
{
    for (int i = 0; i < r->n_found; i++)
        if (r->found[i].port == port && strcmp(r->found[i].ip, ip) == 0) return i;
    return -1;
}

static void ask(room_t *r)
{
    static const char *const to[] = { "255.255.255.255", "127.0.0.1" };
    find_msg_t q = { .magic = FIND_MAGIC, .version = PROTO_VERSION };
    for (int k = 0; k < 2; k++) {
        struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons((uint16_t)find_port_of(r)) };
        inet_pton(AF_INET, to[k], &a.sin_addr);
        sendto(r->find_fd, &q, sizeof q, 0, (struct sockaddr *)&a, sizeof a);   /* 망이 없으면 실패한다. 다음에 또 묻는다 */
    }
}

/* 온 답을 모두 읽어 목록을 고친다. (주소, 포트)가 같은 줄은 고치고 없으면 더한다(자리가 차면 버린다) */
static void hear(room_t *r, int64_t now)
{
    for (;;) {
        find_msg_t a;
        struct sockaddr_in from;
        socklen_t flen = sizeof from;
        char ip[ROOM_IP_CAP];
        ssize_t n = recvfrom(r->find_fd, &a, sizeof a, MSG_TRUNC, (struct sockaddr *)&from, &flen);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) return;                                       /* 더 없다(EAGAIN) */
        if (n != (ssize_t)sizeof a || a.magic != FIND_MAGIC || a.port == 0 || from.sin_family != AF_INET) continue;
        if (is_local(from.sin_addr)) snprintf(ip, sizeof ip, "127.0.0.1");
        else if (!inet_ntop(AF_INET, &from.sin_addr, ip, sizeof ip)) continue;
        int i = find_entry(r, ip, a.port);
        if (i < 0) {
            if (r->n_found >= ROOM_FOUND) continue;
            i = r->n_found++;
            memset(&r->found[i], 0, sizeof r->found[i]);
            snprintf(r->found[i].ip, sizeof r->found[i].ip, "%s", ip);
            r->found[i].port = a.port;
        }
        room_found_t *f = &r->found[i];
        if (!(preset(r) && i == 0)) {                            /* 정한 서버는 "지정한 서버"로 둔다 */
            memcpy(f->host, a.host, sizeof f->host);
            f->host[sizeof f->host - 1] = '\0';
            for (char *p = f->host; *p; p++)
                if ((unsigned char)*p < 0x20 || *p == 0x7f) *p = '?';
        }
        f->n_seats = a.n_seats;
        f->lobby = a.phase == PH_LOBBY;
        f->ok = a.version == PROTO_VERSION;
        f->seen_at = now;
    }
}

/* 오래 답이 없는 줄을 지운다. 고른 줄이 남아 있으면 그 줄을 계속 고르고, 지워졌으면 자리를 목록 안으로 당긴다 */
static void forget(room_t *r, int64_t now)
{
    char sel_ip[ROOM_IP_CAP] = "";
    int sel_port = -1, k = 0;
    if (r->sel >= 0 && r->sel < r->n_found) {
        memcpy(sel_ip, r->found[r->sel].ip, sizeof sel_ip);
        sel_port = r->found[r->sel].port;
    }
    for (int i = 0; i < r->n_found; i++)
        if ((i == 0 && preset(r)) || now - r->found[i].seen_at < FORGET_MS) r->found[k++] = r->found[i];
    if (k == r->n_found) return;
    r->n_found = k;
    int at = find_entry(r, sel_ip, sel_port);
    r->sel = at >= 0 ? at : r->sel >= k ? (k > 0 ? k - 1 : 0) : r->sel;
}

static void join_tick(room_t *r, int64_t now)
{
    int code;
    char ip[ROOM_IP_CAP];
    if (r->pid > 0 && wait_child(r, now, WAIT_MS, &code) != 0 && first_ip(r->out, ip, sizeof ip))
        memcpy(r->my_ip, ip, sizeof r->my_ip);                    /* 윈도우가 알려 준 내 주소 */
    if (r->find_fd < 0) return;
    if (now >= r->next_at) {
        ask(r);
        r->next_at = now + ASK_EVERY_MS;
    }
    hear(r, now);
    forget(r, now);
}

/* 방 찾기를 멈춘다. 내 주소를 묻는 자식이 있으면 끝낸다(방 참가 화면일 때만: 방 만들기의 자식은 건드리지 않는다) */
static void join_stop(room_t *r)
{
    if (r->mode == ROOM_JOIN) stop_child(r);
    if (r->find_fd >= 0) close(r->find_fd);
    r->find_fd = -1;
}

/* ---- 친 방 번호로 가 보기 ----------------------------------------------------------------------
 * 친 번호의 주소로 곧장 들어가게 하면, 그 주소에 아무도 없을 때 부른 쪽의 접속(기다리는 connect)이 실패할 때까지 2분쯤
 * 화면이 멈춘다(실제로 그랬다). 그래서 먼저 논블로킹 connect를 걸어 두고(probe_fd) room_tick이 지켜본다. 접속되면 바로
 * 닫고 go를 1로 한다(서버는 말 없이 끊는 접속을 견딘다). 거절되거나 2.5초 안에 답이 없으면 알림을 적는다 */
static void visit_stop(room_t *r)
{
    if (r->probe_fd >= 0) close(r->probe_fd);
    r->probe_fd = -1;
}

static void visit_start(room_t *r, const char *ip, int port, int64_t now)
{
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons((uint16_t)port) };
    visit_stop(r);
    r->go = 0;
    r->note[0] = '\0';
    int fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0 || inet_pton(AF_INET, ip, &a.sin_addr) != 1 ||
        (connect(fd, (struct sockaddr *)&a, sizeof a) != 0 && errno != EINPROGRESS && errno != EINTR)) {
        if (fd >= 0) close(fd);                                  /* 곧바로 안 된다(망이 없다 따위) */
        note(r, NOTE_NO_SUCH);
        return;
    }
    r->probe_fd = fd;                                            /* 곧바로 됐어도 여기 둔다: 결과는 늘 room_tick이 알린다 */
    r->probe_at = now;
}

static void visit_tick(room_t *r, int64_t now)
{
    struct pollfd pf = { r->probe_fd, POLLOUT, 0 };
    if (r->probe_fd < 0) return;
    if (poll(&pf, 1, 0) > 0) {                                   /* 끝났다: 됐는지는 SO_ERROR가 말한다 */
        struct sockaddr_in to;
        socklen_t len = sizeof to, elen = sizeof(int);
        int err = 0;
        if (getsockopt(r->probe_fd, SOL_SOCKET, SO_ERROR, &err, &elen) != 0) err = errno;
        if (err == 0 && getpeername(r->probe_fd, (struct sockaddr *)&to, &len) == 0 &&
            inet_ntop(AF_INET, &to.sin_addr, r->go_host, sizeof r->go_host)) {
            r->go_port = ntohs(to.sin_port);
            r->go = 1;
            visit_stop(r);
            return;
        }
    } else if (now - r->probe_at < VISIT_MS) {
        return;
    }
    visit_stop(r);
    note(r, NOTE_NO_SUCH);
}

/* 친 방 번호(가 보기를 시작한다)나 고른 방(방금 답했으니 바로 간다)으로 */
static int join_enter(room_t *r, int64_t now)
{
    char to[ROOM_IP_CAP];
    int t[4], m[4];
    if (r->typed[0]) {
        if (!room_resolve(r->typed, r->my_ip, to, sizeof to)) {
            int n = parts(r->typed, t);
            visit_stop(r);
            if (n > 0 && n < 4 && parts(r->my_ip, m) != 4) note(r, r->pid > 0 ? NOTE_WAIT_IP : NOTE_NO_IP);
            else note(r, NOTE_CODE);
            return ROOM_STAY;
        }
        visit_start(r, to, port_of(r), now);                     /* 두 번째 ENTER는 처음부터 다시 */
        return ROOM_STAY;
    } else {
        if (r->sel < 0 || r->sel >= r->n_found) { note(r, NOTE_NO_ROOM); return ROOM_STAY; }
        const room_found_t *f = &r->found[r->sel];
        if (!f->ok) { note(r, NOTE_VERSION); return ROOM_STAY; }
        /* 정한 서버는 주소 칸(16바이트)에 다 들어가지 않을 수 있는 이름이다. 받은 그대로 쓴다 */
        snprintf(r->go_host, sizeof r->go_host, "%s", r->sel == 0 && preset(r) ? r->hooks.preset_host : f->ip);
        r->go_port = f->port;
    }
    r->note[0] = '\0';
    return ROOM_GO;
}

static int join_key(room_t *r, int code, int64_t now)
{
    size_t n = strlen(r->typed);
    if ((code >= '0' && code <= '9') || code == '.') {           /* 번호를 고치면 가 보던 것은 그만둔다 */
        visit_stop(r);
        if (n + 1 < sizeof r->typed) { r->typed[n] = (char)code; r->typed[n + 1] = '\0'; }
        r->note[0] = '\0';
    } else if (code == 0x7f || code == 8) {
        visit_stop(r);
        if (n > 0) r->typed[n - 1] = '\0';
        r->note[0] = '\0';
    } else if (code == IN_K_UP) {
        if (r->sel > 0) r->sel--;
    } else if (code == IN_K_DOWN) {
        if (r->sel + 1 < r->n_found) r->sel++;
    } else if (code == '\r' || code == '\n') {
        return join_enter(r, now);
    }
    return ROOM_STAY;
}

/* ---- 순서 -------------------------------------------------------------------------------- */
void room_init(room_t *r, const room_hooks_t *hooks)
{
    memset(r, 0, sizeof *r);
    if (hooks) r->hooks = *hooks;
    r->mode = ROOM_NONE;
    r->step = RH_IDLE;
    r->server_pid = -1;
    r->open = ROOM_PORT_NA;
    r->find_fd = -1;
    r->probe_fd = -1;
    r->go = 0;
    r->pid = -1;
    r->out_fd = -1;
    load_name(r);
}

void room_set_name(room_t *r, const char *name)
{
    clean_name(r->name, name);
    save_name(r);
}

void room_name_edit(room_t *r)
{
    clear_name_note(r);
    start_edit(r);
}

void room_name_cancel(room_t *r)
{
    clear_name_note(r);
    r->editing = 0;
}

void room_host_begin(room_t *r, int64_t now_ms)
{
    if (r->mode == ROOM_JOIN) join_stop(r);
    visit_stop(r);
    r->go = 0;
    r->mode = ROOM_HOST;
    r->note[0] = '\0';
    if (!r->name[0] && !r->editing) start_edit(r);              /* 이미 치던 중이면 친 것을 둔다 */
    if (r->step == RH_READY && server_gone(r)) r->step = RH_IDLE;    /* 우리 서버가 그새 끝났다: 처음부터 */
    if (r->step == RH_SERVER || r->step == RH_ADDR || r->step == RH_PORT || r->step == RH_READY) return;
    host_start(r, now_ms);
}

void room_join_begin(room_t *r, int64_t now_ms)
{
    if (r->step == RH_SERVER || r->step == RH_ADDR || r->step == RH_PORT) host_stop(r);   /* 끝나지 않은 방 만들기는 접는다 */
    visit_stop(r);
    r->go = 0;
    r->mode = ROOM_JOIN;
    r->note[0] = '\0';
    r->typed[0] = '\0';
    if (!r->name[0] && !r->editing) start_edit(r);
    if (r->find_fd < 0) {
        int one = 1, fd = socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
        if (fd >= 0) setsockopt(fd, SOL_SOCKET, SO_BROADCAST, &one, sizeof one);    /* 이것 없이는 브로드캐스트를 못 보낸다 */
        r->find_fd = fd;
        r->n_found = r->sel = 0;
        if (preset(r)) {
            room_found_t *f = &r->found[r->n_found++];
            memset(f, 0, sizeof *f);
            snprintf(f->ip, sizeof f->ip, "%.*s", (int)sizeof f->ip - 1, r->hooks.preset_host);
            f->port = port_of(r);
            snprintf(f->host, sizeof f->host, "지정한 서버");
            f->lobby = f->ok = 1;
            f->seen_at = now_ms;
        }
    }
    r->next_at = now_ms;
    if (!r->hooks.wsl) {
        char ip[ROOM_IP_CAP];
        if (local_ip(ip, sizeof ip)) memcpy(r->my_ip, ip, sizeof r->my_ip);
    } else if (r->pid < 0) {
        ask_windows_ip(r, now_ms);                               /* 모르는 동안은 전에 알던 주소(없으면 "")를 쓴다 */
    }
    join_tick(r, now_ms);
}

void room_tick(room_t *r, int64_t now_ms)
{
    host_tick(r, now_ms);
    visit_tick(r, now_ms);
    if (r->mode == ROOM_JOIN) join_tick(r, now_ms);
}

int room_key(room_t *r, int code, int64_t now_ms)
{
    if (r->editing) {
        edit_key(r, code);
        return ROOM_STAY;
    }
    if (code == 'q' || code == 'Q') {
        visit_stop(r);
        return ROOM_BACK;
    }
    if (code == 'n' || code == 'N') {
        visit_stop(r);
        start_edit(r);
        return ROOM_STAY;
    }
    if (r->mode == ROOM_JOIN) return join_key(r, code, now_ms);
    if (r->mode != ROOM_HOST || (code != '\r' && code != '\n')) return ROOM_STAY;
    if (r->step == RH_FAIL) {                                    /* 다시 */
        host_start(r, now_ms);
        return ROOM_STAY;
    }
    if (r->step != RH_READY) return ROOM_STAY;
    snprintf(r->go_host, sizeof r->go_host, "127.0.0.1");
    r->go_port = port_of(r);
    r->note[0] = '\0';
    return ROOM_GO;
}

void room_leave(room_t *r)
{
    if (r->mode == ROOM_HOST) host_stop(r);
    else if (r->mode == ROOM_JOIN) join_stop(r);
    visit_stop(r);
    r->mode = ROOM_NONE;
    r->editing = 0;
    r->note[0] = '\0';
}

void room_shutdown(room_t *r)
{
    host_stop(r);
    join_stop(r);
    visit_stop(r);
    r->mode = ROOM_NONE;
    r->editing = 0;
}

/* ---- 화면에 보일 것 ------------------------------------------------------------------------ */
void room_view(const room_t *r, int64_t now_ms, room_view_t *v)
{
    /* 안내와 알림은 한 줄이 글자 칸 화면의 너비(240픽셀: 한글 12, 영문 6)에 들어가게 쓴다. 236픽셀이 한도다 */
    const char *l0 = "", *l1 = "", *l2 = "";
    (void)now_ms;
    memset(v, 0, sizeof *v);
    v->mode = r->mode;
    memcpy(v->name, r->name, sizeof v->name);
    v->editing = r->editing;
    memcpy(v->edit, r->edit, sizeof v->edit);
    v->step = r->step;
    memcpy(v->ip, r->ip, sizeof v->ip);
    v->ip[sizeof v->ip - 1] = '\0';
    room_code(v->ip, v->code, sizeof v->code);
    v->open = r->open;
    v->n_found = r->n_found < 0 ? 0 : r->n_found > ROOM_FOUND ? ROOM_FOUND : r->n_found;
    memcpy(v->found, r->found, sizeof v->found);
    v->sel = r->sel;
    memcpy(v->typed, r->typed, sizeof v->typed);
    memcpy(v->note, r->note, sizeof v->note);
    v->note[sizeof v->note - 1] = '\0';

    if (r->editing) {
        l0 = r->name[0] ? "새 이름을 치고 ENTER" : "처음이네요! 이름을 알려 주세요";
        if (!r->name[0]) {
            l1 = "이름을 치고 ENTER";
            l2 = "다음부터는 이 이름을 써요";
        }
    } else if (r->mode == ROOM_HOST) {
        switch (r->step) {
        case RH_SERVER:
        case RH_ADDR:
            l0 = "방을 만들고 있어요";
            l1 = "잠깐만 기다려 주세요";
            break;
        case RH_PORT:
            if (r->next_at == ASKING) {
                l0 = "윈도우에 뜬 창에서 '예'를 눌러 주세요";
                l1 = "다른 컴퓨터가 들어오게 문을 여는 거예요";
                l2 = "게임이 끝나면 다시 닫아요";
            } else if (r->next_at == NOT_YET) {
                l0 = "방을 만들고 있어요";
                l1 = "잠깐만 기다려 주세요";
            } else {
                l0 = "문이 열렸는지 보고 있어요";
            }
            break;
        case RH_READY:
            if (!v->code[0]) l0 = "주소를 몰라 이 컴퓨터에서만 들어와요";
            else if (r->open == ROOM_PORT_SHUT) l0 = "문을 못 열어 이 컴퓨터에서만 들어와요";
            else l0 = "친구에게 방 번호를 알려 주세요";
            l1 = v->code[0] && r->open != ROOM_PORT_SHUT ? "ENTER로 나도 들어가요" : "ENTER로 들어가요";
            l2 = v->code[0] && r->open == ROOM_PORT_SHUT ? "Q로 닫고 다시 하면 또 물어요" : "Q로 방을 닫아요";
            break;
        case RH_FAIL:
            l0 = "방을 만들지 못했어요";
            l1 = "ENTER로 다시";
            break;
        default:
            break;
        }
    } else if (r->mode == ROOM_JOIN && r->probe_fd >= 0) {
        l0 = "그 방에 가 보고 있어요";
        l1 = "잠깐만 기다려 주세요";
    } else if (r->mode == ROOM_JOIN) {
        l0 = v->n_found > 0 ? "방을 고르거나 방 번호를 쳐요" : "방을 찾고 있어요";
        l1 = r->typed[0] ? "ENTER로 그 방에 들어가요" : v->n_found > 0 ? "위아래로 고르고 ENTER" : "방 번호를 알면 쳐도 돼요";
        l2 = "목록에 없으면 방 번호를 쳐요";
    }
    snprintf(v->say[0], sizeof v->say[0], "%s", l0);
    snprintf(v->say[1], sizeof v->say[1], "%s", l1);
    snprintf(v->say[2], sizeof v->say[2], "%s", l2);
}
