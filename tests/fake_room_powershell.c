/* 검사용 가짜 powershell.exe(tests/test_room.c). 받는 명령은 둘이다: 윈도우의 주소 묻기(Get-NetIPConfiguration),
 * 포트를 여는 관리자 스크립트 띄우기(Start-Process ... -Verb RunAs ... -EncodedCommand).
 *   FAKE_ROOM_IP     주소 물음에 찍을 글자열(줄 끝은 \r\n). 비어 있으면 아무것도 찍지 않는다
 *   FAKE_ROOM_PS     accept(기본): 사람이 '예'를 눌렀다. 스크립트(UTF-16LE를 base64로 싼 것)를 풀어 관리자 스크립트가
 *                    하는 일을 흉내 낸다(아래)
 *                    refuse: '아니요'를 눌렀다. 진짜가 찍는 오류를 찍고 1로 끝난다
 *   FAKE_ROOM_PROXY  가짜 netsh가 보여 줄 portproxy 목록(tests/fake_room_netsh.c). 한 줄이 "0.0.0.0 포트 주소 포트"
 *   FAKE_ROOM_LOG    받은 명령을 한 줄씩 적을 파일(없으면 적지 않는다)
 *   FAKE_HANG        받은 명령에 이 글자열이 들어 있으면 답하지 않고 멈춰 있다(기다림의 한도를 볼 때)
 *
 * 관리자 스크립트 흉내: 스크립트의 $m 줄에서 표시 파일의 자리를 읽어(\\wsl.localhost\배포판\... 를 리눅스 경로로)
 * 그 파일이 있을 때만, 그 포트의 줄을 스크립트의 portproxy add 줄의 것으로 바꾼다. 뒤에 남는 감시 프로세스가 표시 파일이
 * 사라지기를 기다렸다가 그 포트의 줄을 지우고, 스크립트가 전에 있던 줄을 기억하고 되돌리는 꼴이면($old) 그 줄을 되돌린다 */
#include "fake.h"

#include <regex.h>
#include <stdint.h>

static const char *proxy;               /* FAKE_ROOM_PROXY */

/* base64를 푼다. 푼 바이트 수 */
static size_t unbase64(const char *s, unsigned char *out, size_t cap)
{
    static const char abc[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    uint32_t v = 0;
    int bits = 0;
    size_t n = 0;
    for (; *s && *s != '=' && n < cap; s++) {
        const char *p = strchr(abc, *s);
        if (!p) break;
        v = v << 6 | (uint32_t)(p - abc);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out[n++] = (unsigned char)(v >> bits & 0xff);
        }
    }
    return n;
}

/* UTF-16LE를 UTF-8로 바꾼다 */
static void utf16le_to_utf8(const unsigned char *in, size_t n, char *out, size_t cap)
{
    size_t k = 0;
    for (size_t i = 0; i + 1 < n && k + 5 < cap; i += 2) {
        uint32_t c = (uint32_t)in[i] | (uint32_t)in[i + 1] << 8;
        if (c >= 0xd800 && c < 0xdc00 && i + 3 < n) {
            uint32_t lo = (uint32_t)in[i + 2] | (uint32_t)in[i + 3] << 8;
            if (lo >= 0xdc00 && lo < 0xe000) { c = 0x10000 + ((c - 0xd800) << 10) + (lo - 0xdc00); i += 2; }
        }
        if (c < 0x80) out[k++] = (char)c;
        else if (c < 0x800) { out[k++] = (char)(0xc0 | c >> 6); out[k++] = (char)(0x80 | (c & 0x3f)); }
        else if (c < 0x10000) {
            out[k++] = (char)(0xe0 | c >> 12); out[k++] = (char)(0x80 | (c >> 6 & 0x3f)); out[k++] = (char)(0x80 | (c & 0x3f));
        } else {
            out[k++] = (char)(0xf0 | c >> 18); out[k++] = (char)(0x80 | (c >> 12 & 0x3f));
            out[k++] = (char)(0x80 | (c >> 6 & 0x3f)); out[k++] = (char)(0x80 | (c & 0x3f));
        }
    }
    out[k] = '\0';
}

/* 명령 줄에서 '-EncodedCommand','...' 의 ... 를 꺼낸다(맨 뒤의 것). 없으면 "" */
static void encoded_arg(const char *args, char *out, size_t cap)
{
    static const char key[] = "'-EncodedCommand','";
    out[0] = '\0';
    for (const char *p = strstr(args, key); p; p = strstr(p + 1, key)) {
        const char *s = p + strlen(key);
        size_t n = strspn(s, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/=");
        if (s[n] == '\'') snprintf(out, cap, "%.*s", (int)n, s);
    }
}

/* 빈칸으로 나눈 낱말이 넷이고 "0.0.0.0 port ..." 인 줄인가(awk의 NF == 4 && $1 == "0.0.0.0" && $2 == p) */
static int is_port_line(const char *line, const char *port)
{
    char w[4][256];
    int nf = 0;
    for (const char *s = line; *s;) {
        s += strspn(s, " \t");
        if (!*s) break;
        size_t n = strcspn(s, " \t");
        if (nf < 4) snprintf(w[nf], sizeof w[nf], "%.*s", (int)n, s);
        nf++;
        s += n;
    }
    return nf == 4 && strcmp(w[0], "0.0.0.0") == 0 && strcmp(w[1], port) == 0;
}

/* 목록 파일을 읽어 \r을 모두 지운 내용. 없으면 빈 파일을 만든다(touch) */
static void read_proxy(char *buf, size_t cap)
{
    int fd = open(proxy, O_RDWR | O_CREAT | O_CLOEXEC, 0666);
    size_t n = 0;
    for (ssize_t r; fd >= 0 && n + 1 < cap && (r = read(fd, buf + n, cap - 1 - n)) > 0;) n += (size_t)r;
    if (fd >= 0) close(fd);
    size_t k = 0;
    for (size_t i = 0; i < n; i++)
        if (buf[i] != '\r') buf[k++] = buf[i];
    buf[k] = '\0';
}

/* 글자열을 줄로 나눈다(줄바꿈을 0으로 바꾼다). 다음 줄의 자리. 끝이면 end */
static char *cut_line(char *line, char *end)
{
    char *nl = strchr(line, '\n');
    if (!nl) return end;
    *nl = '\0';
    return nl + 1;
}

/* 목록에서 그 포트의 첫 줄을 old에 둔다(없으면 "") */
static void find_old(const char *port, char *old, size_t cap)
{
    static char buf[65536];
    old[0] = '\0';
    read_proxy(buf, sizeof buf);
    for (char *line = buf, *end = buf + strlen(buf), *next; line < end; line = next) {
        next = cut_line(line, end);
        if (is_port_line(line, port)) {
            size_t n = strlen(line) < cap ? strlen(line) : cap - 1;
            memcpy(old, line, n);
            old[n] = '\0';
            return;
        }
    }
}

/* 목록에서 그 포트(listen 0.0.0.0)의 줄을 지운다. 줄 끝은 진짜처럼 \r\n */
static void drop(const char *port)
{
    static char buf[65536], out[70000];
    char tmp[4200];
    size_t k = 0;
    read_proxy(buf, sizeof buf);
    for (char *line = buf, *end = buf + strlen(buf), *next; line < end; line = next) {
        next = cut_line(line, end);
        if (!is_port_line(line, port) && k + strlen(line) + 3 < sizeof out)
            k += (size_t)snprintf(out + k, sizeof out - k, "%s\r\n", line);
    }
    snprintf(tmp, sizeof tmp, "%s.new", proxy);
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
    if (fd < 0) return;
    ssize_t w = write(fd, out, k);
    (void)w;
    close(fd);
    rename(tmp, proxy);
}

/* 관리자 스크립트가 하는 일을 흉내 낸다 */
static void admin_script(const char *args)
{
    static char b64[16384], script[16384];
    static unsigned char u16[12288];
    char lp[32] = "", cp[32] = "", ca[64] = "", win[4096] = "", marker[4200], old[1024];

    encoded_arg(args, b64, sizeof b64);
    utf16le_to_utf8(u16, unbase64(b64, u16, sizeof u16), script, sizeof script);

    /* portproxy add 줄의 listenport, connectport, connectaddress(맨 앞의 줄의 것) */
    regex_t re;
    regmatch_t m[4];
    if (regcomp(&re, ".*portproxy add v4tov4 listenport=\\([0-9]*\\) listenaddress=0\\.0\\.0\\.0 connectport=\\([0-9]*\\)"
                     " connectaddress=\\([0-9.]*\\).*", 0) == 0) {
        static char copy[16384];
        snprintf(copy, sizeof copy, "%s", script);
        for (char *line = copy, *end = copy + strlen(copy), *next; line < end; line = next) {
            next = cut_line(line, end);
            if (regexec(&re, line, 4, m, 0) != 0) continue;
            /* 셸이 "\1 \2 \3"을 빈칸으로 나눈 것과 같게: 빈 마디는 건너뛴다 */
            char *dst[3] = { lp, cp, ca };
            size_t cap[3] = { sizeof lp, sizeof cp, sizeof ca };
            int k = 0;
            for (int g = 1; g <= 3; g++) {
                int len = (int)(m[g].rm_eo - m[g].rm_so);
                if (len > 0) snprintf(dst[k], cap[k], "%.*s", len, line + m[g].rm_so), k++;
            }
            break;
        }
        regfree(&re);
    }

    /* $m = '...' 줄의 따옴표 안(\\wsl.localhost\배포판\tmp\...)에서 다섯째 마디부터를 리눅스 경로로 */
    for (const char *line = script; line;) {
        if (strncmp(line, "$m = ", 5) == 0) {
            const char *q = strchr(line, '\'');
            const char *e = strchr(line, '\n');
            if (q && (!e || q < e)) {
                q++;
                size_t n = strcspn(q, "'\n");
                snprintf(win, sizeof win, "%.*s", (int)n, q);
            }
            break;
        }
        line = strchr(line, '\n');
        if (line) line++;
    }
    const char *rest = win;
    if (strchr(win, '\\')) {
        for (int f = 1; f < 5 && rest; f++) {
            rest = strchr(rest, '\\');
            if (rest) rest++;
        }
        if (!rest) rest = "";
    }
    snprintf(marker, sizeof marker, "/%s", rest);
    for (char *s = marker; *s; s++)
        if (*s == '\\') *s = '/';

    /* 되돌리는 것은 스크립트가 이 차례로 할 때만: 기억, 목록 읽기, 우리 것 더하기, 기다리기, 기억한 줄 되돌리기 */
    static const char *const order[] = { "$old = $null", "portproxy show v4tov4", "portproxy add", "while (Test-Path $m)",
                                         "$($old[3]) connectaddress=$($old[2])" };
    int restores = 1;
    const char *at = script;
    for (size_t i = 0; i < sizeof order / sizeof order[0]; i++) {
        const char *p = strstr(at, order[i]);
        if (!p) { restores = 0; break; }
        at = p + strlen(order[i]);
    }

    if (!*lp || access(marker, F_OK) != 0) return;               /* 표시 파일이 보이지 않으면 아무것도 하지 않는다 */
    find_old(lp, old, sizeof old);
    drop(lp);
    char line[256];
    int n = snprintf(line, sizeof line, "0.0.0.0         %-12s%-16s%s\r\n", lp, ca, cp);
    fake_append(proxy, line, (size_t)n);

    /* 뒤에 남는 감시 프로세스. 출력은 모두 /dev/null 로 */
    fflush(NULL);
    if (fork() != 0) return;
    int nul = open("/dev/null", O_RDWR);
    if (nul >= 0) { dup2(nul, 0); dup2(nul, 1); dup2(nul, 2); if (nul > 2) close(nul); }
    for (int i = 0; access(marker, F_OK) == 0 && i < 600; i++) fake_sleep_ms(50);
    drop(lp);
    if (restores && *old) {
        n = snprintf(line, sizeof line, "%s\r\n", old);
        fake_append(proxy, line, (size_t)n);
    }
    exit(0);
}

int main(int argc, char **argv)
{
    static char args[16384];
    fake_join(argc, argv, args, sizeof args);
    fake_log("FAKE_ROOM_LOG", "powershell", args);
    fake_hang(args, 60);
    proxy = getenv("FAKE_ROOM_PROXY");
    if (!proxy) proxy = "";

    if (strstr(args, "Get-NetIPConfiguration")) {
        const char *ip = fake_env("FAKE_ROOM_IP", NULL);
        if (ip) printf("%s\r\n", ip);
    } else if (strstr(args, "Start-Process")) {
        if (strcmp(fake_env("FAKE_ROOM_PS", "accept"), "refuse") == 0) {
            fputs("Start-Process : This command cannot be run due to the error: The operation was canceled by the user.\r\n", stderr);
            return 1;
        }
        admin_script(args);
    }
    return 0;
}
