/* PulseAudio 서버와 직접 말하기(ui/snd.h). libpulse에 링크하지 않고 UNIX 소켓에 그 통신 규약(native protocol)의 꾸러미를
 * 손으로 만들어 보낸다. 필드의 차례는 PulseAudio 원본(src/pulsecore/protocol-native.c의 command_auth,
 * command_set_client_name, command_create_playback_stream과 src/pulse/stream.c의 create_stream)이 읽고 쓰는 차례 그대로다.
 *
 *   1. AUTH                    우리 판(32)과 쿠키 256바이트. 답에 서버의 판(아래 16비트)이 온다.
 *                              공유 메모리는 청하지 않는다(판의 맨 위 비트를 세우지 않는다): 표본은 소켓으로 보낸다
 *   2. SET_CLIENT_NAME         속성 목록(application.name)
 *   3. CREATE_PLAYBACK_STREAM  16비트 스테레오 44100, 기본 장치, 목표 지연(tlength)과 한 번에 달라는 양(minreq),
 *                              ADJUST_LATENCY(지연을 tlength에 맞춰 달라). 답에 통로 번호와 처음 달라는 바이트가 온다
 *   4. 그 뒤로 서버가 REQUEST(통로, 바이트)로 달라고 할 때마다 그만큼 표본 꾸러미(머리에 통로 번호)를 보낸다
 * 서버의 자리: $PULSE_SERVER가 있으면 그것만(unix:경로 또는 /경로. 빈칸으로 여럿이면 차례로), 없으면
 * $XDG_RUNTIME_DIR/pulse/native, /mnt/wslg/PulseServer. 쿠키: ~/.config/pulse/cookie가 있으면 그것, 없으면 0(WSLg의
 * 서버는 같은 사용자의 접속을 쿠키 없이 받는다). */
#include "ui/snd.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

/* ---- 꾸러미 만들기 ---- */
static void put(pa_pkt_t *p, const void *d, size_t n)
{
    if (p->bad || p->n + n > sizeof p->b) { p->bad = 1; return; }
    memcpy(p->b + p->n, d, n);
    p->n += n;
}

static void put_be32(pa_pkt_t *p, uint32_t v)
{
    uint8_t b[4] = { (uint8_t)(v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v };
    put(p, b, 4);
}

static void put_tag(pa_pkt_t *p, char t) { uint8_t c = (uint8_t)t; put(p, &c, 1); }

void pa_put_u32(pa_pkt_t *p, uint32_t v) { put_tag(p, 'L'); put_be32(p, v); }
void pa_put_u8(pa_pkt_t *p, uint8_t v) { put_tag(p, 'B'); put(p, &v, 1); }
void pa_put_bool(pa_pkt_t *p, int v) { put_tag(p, v ? '1' : '0'); }

void pa_put_str(pa_pkt_t *p, const char *s)
{
    if (!s) { put_tag(p, 'N'); return; }
    put_tag(p, 't');
    put(p, s, strlen(s) + 1);
}

void pa_put_arb(pa_pkt_t *p, const void *d, uint32_t n)
{
    put_tag(p, 'x');
    put_be32(p, n);
    put(p, d, n);
}

/* 속성 목록: 'P', (열쇠 글자열, 'L' 값의 길이, 'x' 값)..., 'N'. 글자열 값은 끝의 0까지 싣는다(pa_proplist_sets와 같다) */
void pa_put_props(pa_pkt_t *p, const char *const kv[], int n_pairs)
{
    put_tag(p, 'P');
    for (int i = 0; i < n_pairs; i++) {
        uint32_t len = (uint32_t)strlen(kv[i * 2 + 1]) + 1;
        pa_put_str(p, kv[i * 2]);
        pa_put_u32(p, len);
        pa_put_arb(p, kv[i * 2 + 1], len);
    }
    put_tag(p, 'N');
}

void pa_head(uint8_t out[PA_HDR], uint32_t len, uint32_t channel)
{
    uint32_t w[5] = { len, channel, 0, 0, 0 };
    for (int i = 0; i < 5; i++) {
        out[i * 4] = (uint8_t)(w[i] >> 24);
        out[i * 4 + 1] = (uint8_t)(w[i] >> 16);
        out[i * 4 + 2] = (uint8_t)(w[i] >> 8);
        out[i * 4 + 3] = (uint8_t)w[i];
    }
}

void pa_begin(pa_pkt_t *p, uint32_t cmd, uint32_t tag)
{
    p->n = PA_HDR;
    p->bad = 0;
    pa_put_u32(p, cmd);
    pa_put_u32(p, tag);
}

size_t pa_end(pa_pkt_t *p)
{
    if (p->bad) return 0;
    pa_head(p->b, (uint32_t)(p->n - PA_HDR), PA_CONTROL);
    return p->n;
}

size_t pa_build_auth(pa_pkt_t *p, uint32_t tag, uint32_t version, const uint8_t cookie[PA_COOKIE])
{
    pa_begin(p, PA_CMD_AUTH, tag);
    pa_put_u32(p, version);
    pa_put_arb(p, cookie, PA_COOKIE);
    return pa_end(p);
}

size_t pa_build_client_name(pa_pkt_t *p, uint32_t tag, const char *name)
{
    const char *kv[] = { "application.name", name };
    pa_begin(p, PA_CMD_SET_CLIENT_NAME, tag);
    pa_put_props(p, kv, 1);
    return pa_end(p);
}

size_t pa_build_create_playback(pa_pkt_t *p, uint32_t tag, uint32_t v, uint32_t rate, uint32_t tlength, uint32_t minreq)
{
    static const char *const kv[] = { "media.name", "효과음", "media.role", "game" };
    pa_begin(p, PA_CMD_CREATE_PLAYBACK_STREAM, tag);
    if (v < 13) pa_put_str(p, "효과음");                /* 판 13 앞에는 이름이 따로 왔다 */
    put_tag(p, 'a'); { uint8_t fc[2] = { 3, 2 }; put(p, fc, 2); } put_be32(p, rate);      /* S16LE, 2통로 */
    put_tag(p, 'm'); { uint8_t cm[3] = { 2, 1, 2 }; put(p, cm, 3); }                     /* 앞 왼쪽, 앞 오른쪽 */
    pa_put_u32(p, 0xffffffffu);                      /* 장치 번호: 없음(기본 장치) */
    pa_put_str(p, NULL);                             /* 장치 이름: 없음 */
    pa_put_u32(p, 0xffffffffu);                      /* maxlength: 서버가 정한다 */
    pa_put_bool(p, 0);                               /* corked: 바로 시작 */
    pa_put_u32(p, tlength);
    pa_put_u32(p, 0xffffffffu);                      /* prebuf: 서버가 정한다 */
    pa_put_u32(p, minreq);
    pa_put_u32(p, 0);                                /* syncid */
    put_tag(p, 'v'); { uint8_t n = 2; put(p, &n, 1); } put_be32(p, 0x10000); put_be32(p, 0x10000);   /* 음량 그대로 */
    if (v >= 12) for (int i = 0; i < 7; i++) pa_put_bool(p, 0);   /* no_remap, no_remix, fix_format, fix_rate, fix_channels, no_move, variable_rate */
    if (v >= 13) {
        pa_put_bool(p, 0);                           /* start_muted */
        pa_put_bool(p, 1);                           /* adjust_latency */
        pa_put_props(p, kv, 2);
    }
    if (v >= 14) { pa_put_bool(p, 0); pa_put_bool(p, 0); }          /* volume_set(서버가 기억한 음량을 쓴다), early_requests */
    if (v >= 15) { pa_put_bool(p, 0); pa_put_bool(p, 0); pa_put_bool(p, 0); }   /* muted_set, dont_inhibit_auto_suspend, fail_on_suspend */
    if (v >= 17) pa_put_bool(p, 0);                  /* relative_volume */
    if (v >= 18) pa_put_bool(p, 0);                  /* passthrough */
    if (v >= 21) pa_put_u8(p, 0);                    /* 형식 수 0: 위의 표본 꼴을 쓴다 */
    return pa_end(p);
}

/* ---- 읽기 ---- */
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

int pa_get_u32(pa_rd_t *r, uint32_t *v)
{
    if (r->i + 5 > r->n || r->b[r->i] != 'L') return -1;
    *v = be32(r->b + r->i + 1);
    r->i += 5;
    return 0;
}

int pa_get_usec(pa_rd_t *r, uint64_t *v)
{
    if (r->i + 9 > r->n || r->b[r->i] != 'U') return -1;
    *v = (uint64_t)be32(r->b + r->i + 1) << 32 | be32(r->b + r->i + 5);
    r->i += 9;
    return 0;
}

int pa_get_str(pa_rd_t *r, char *out, size_t cap)
{
    if (r->i >= r->n) return -1;
    if (r->b[r->i] == 'N') { r->i++; if (cap) out[0] = '\0'; return 0; }
    if (r->b[r->i] != 't') return -1;
    const uint8_t *s = r->b + r->i + 1, *z = memchr(s, 0, r->n - r->i - 1);
    if (!z) return -1;
    if (cap) snprintf(out, cap, "%s", (const char *)s);
    r->i += (size_t)(z - s) + 2;
    return 0;
}

int pa_skip(pa_rd_t *r)
{
    if (r->i >= r->n) return -1;
    size_t need;
    const uint8_t *b = r->b + r->i;
    size_t left = r->n - r->i;
    switch (b[0]) {
    case 'L': case 'V': need = 5; break;
    case 'B': need = 2; break;
    case 'R': case 'r': case 'U': case 'T': need = 9; break;
    case 'N': case '0': case '1': need = 1; break;
    case 'a': need = 7; break;
    case 't': { const uint8_t *z = memchr(b + 1, 0, left - 1); if (!z) return -1; need = (size_t)(z - b) + 1; break; }
    case 'x': if (left < 5) return -1; need = 5 + be32(b + 1); break;
    case 'm': if (left < 2) return -1; need = 2 + b[1]; break;
    case 'v': if (left < 2) return -1; need = 2 + 4u * b[1]; break;
    case 'P': {                                      /* 'N'이 나올 때까지 열쇠, 길이, 값 */
        r->i++;
        while (r->i < r->n && r->b[r->i] != 'N')
            if (pa_skip(r) || pa_skip(r) || pa_skip(r)) return -1;
        if (r->i >= r->n) return -1;
        r->i++;
        return 0;
    }
    case 'f':                                        /* 형식: 'B' 인코딩, 'P' 속성 */
        r->i++;
        return pa_skip(r) || pa_skip(r) ? -1 : 0;
    default: return -1;
    }
    if (need > left) return -1;
    r->i += need;
    return 0;
}

/* ---- 연결 ---- */
static const char *pa_err_name(uint32_t e)
{
    static const char *const names[] = { "OK", "ACCESS(접근 거부)", "COMMAND(모르는 명령)", "INVALID(잘못된 값)", "EXIST", "NOENTITY",
        "CONNECTIONREFUSED", "PROTOCOL(규약 오류)", "TIMEOUT", "AUTHKEY(쿠키 없음)", "INTERNAL", "CONNECTIONTERMINATED", "KILLED",
        "INVALIDSERVER", "MODINITFAILED", "BADSTATE", "NODATA", "VERSION(판이 맞지 않음)", "TOOLARGE", "NOTSUPPORTED" };
    return e < sizeof names / sizeof names[0] ? names[e] : "?";
}

static int64_t mono_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static int send_all(int fd, const void *d, size_t n)
{
    const uint8_t *p = d;
    while (n > 0) {
        ssize_t w = send(fd, p, n, MSG_NOSIGNAL);
        if (w < 0 && errno == EINTR) continue;
        if (w <= 0) return -1;
        p += w;
        n -= (size_t)w;
    }
    return 0;
}

/* 받은 바이트에 꾸러미 하나가 다 있으면 그 몸을 돌려준다(길이 *len, 통로 *ch). 없으면 NULL. 다 쓴 뒤 pa_drop */
static const uint8_t *packet(pa_conn_t *c, uint32_t *len, uint32_t *ch)
{
    if (c->rn < PA_HDR) return NULL;
    *len = be32(c->rb);
    *ch = be32(c->rb + 4);
    if (c->rn < PA_HDR + (size_t)*len) return NULL;
    return c->rb + PA_HDR;
}

static void drop(pa_conn_t *c, uint32_t len)
{
    size_t used = PA_HDR + (size_t)len;
    memmove(c->rb, c->rb + used, c->rn - used);
    c->rn -= used;
}

/* 소켓에서 읽을 수 있는 만큼 읽는다. timeout_ms까지 기다린다. -1이면 끊겼다, 0이면 읽은 것 없음, 1이면 읽었다 */
static int fill(pa_conn_t *c, int timeout_ms)
{
    struct pollfd pf = { c->fd, POLLIN, 0 };
    int r = poll(&pf, 1, timeout_ms);
    if (r < 0) return errno == EINTR ? 0 : -1;
    if (r == 0) return 0;
    if (pf.revents & (POLLERR | POLLNVAL)) return -1;
    ssize_t n = recv(c->fd, c->rb + c->rn, sizeof c->rb - c->rn, MSG_DONTWAIT);
    if (n < 0) return errno == EINTR || errno == EAGAIN ? 0 : -1;
    if (n == 0) return -1;
    c->rn += (size_t)n;
    if (c->rn >= PA_HDR && be32(c->rb) > PA_RBUF - PA_HDR) return -1;     /* 이렇게 큰 꾸러미는 오지 않는다 */
    return 1;
}

/* 명령 꾸러미 하나를 처리한다: REQUEST는 바이트를 더하고, UNDERFLOW는 세고, 흐름이 죽으면 -1 */
static int control(pa_conn_t *c, uint32_t cmd, pa_rd_t *rd, uint32_t *want, uint32_t *requests, uint32_t *underflows)
{
    uint32_t ch, n;
    if (cmd == PA_CMD_REQUEST && pa_get_u32(rd, &ch) == 0 && pa_get_u32(rd, &n) == 0 && ch == c->channel) {
        if (want) *want += n;
        if (requests) (*requests)++;
    } else if (cmd == PA_CMD_UNDERFLOW && pa_get_u32(rd, &ch) == 0 && ch == c->channel) {
        if (underflows) (*underflows)++;
    } else if (cmd == PA_CMD_PLAYBACK_STREAM_KILLED && pa_get_u32(rd, &ch) == 0 && ch == c->channel) {
        return -1;
    }
    return 0;
}

/* tag의 답을 기다린다. 그 사이에 온 다른 명령(REQUEST 등)은 처리한다. 답이면 0과 몸(rd), 오류면 서버의 오류 번호(>0),
 * 끊기거나 시간이 넘으면 -1 */
static int wait_reply(pa_conn_t *c, uint32_t tag, int timeout_ms, pa_rd_t *rd, uint8_t *body, size_t cap)
{
    int64_t until = mono_ms() + timeout_ms;
    for (;;) {
        uint32_t len, ch;
        const uint8_t *b;
        while ((b = packet(c, &len, &ch))) {
            pa_rd_t r = { b, len, 0 };
            uint32_t cmd, t;
            int ok = ch == PA_CONTROL && pa_get_u32(&r, &cmd) == 0 && pa_get_u32(&r, &t) == 0;
            if (ok && t == tag && (cmd == PA_CMD_REPLY || cmd == PA_CMD_ERROR)) {
                uint32_t err = 0;
                if (cmd == PA_CMD_ERROR && pa_get_u32(&r, &err) != 0) err = 0xffff;
                size_t k = len - r.i < cap ? len - r.i : cap;
                memcpy(body, b + r.i, k);
                *rd = (pa_rd_t){ body, k, 0 };
                drop(c, len);
                return cmd == PA_CMD_ERROR ? (int)(err ? err : 0xffff) : 0;
            }
            if (ok) control(c, cmd, &r, &c->initial, NULL, NULL);
            drop(c, len);
        }
        int64_t left = until - mono_ms();
        if (left <= 0) return -1;
        if (fill(c, (int)left) < 0) return -1;
    }
}

static int try_connect(const char *path)
{
    struct sockaddr_un a = { .sun_family = AF_UNIX };
    if (strlen(path) >= sizeof a.sun_path) return -1;
    memcpy(a.sun_path, path, strlen(path) + 1);
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return -1;
    if (connect(fd, (struct sockaddr *)&a, sizeof a) != 0) { close(fd); return -1; }
    struct timeval tv = { 0, 500000 };               /* 서버가 받지 않아 쓰기가 막혀도 0.5초 뒤에는 돌아온다 */
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    return fd;
}

/* 붙어 볼 자리들. PULSE_SERVER가 있으면 그 안의 UNIX 소켓만("{기계}unix:경로", "unix:경로", "/경로"). 없으면 기본 자리 둘 */
static int find_server(pa_conn_t *c, char *why, size_t cap)
{
    char list[512];
    const char *env = getenv("PULSE_SERVER");
    if (env && *env) {
        snprintf(list, sizeof list, "%s", env);
        for (char *save = NULL, *tok = strtok_r(list, " ", &save); tok; tok = strtok_r(NULL, " ", &save)) {
            if (tok[0] == '{') { char *e = strchr(tok, '}'); if (!e) continue; tok = e + 1; }
            if (strncmp(tok, "unix:", 5) == 0) tok += 5;
            if (tok[0] != '/') continue;
            int fd = try_connect(tok);
            if (fd >= 0) { c->fd = fd; snprintf(c->where, sizeof c->where, "%s", tok); return 0; }
            snprintf(why, cap, "PULSE_SERVER의 %s 에 붙지 못함(%s)", tok, strerror(errno));
        }
        if (!why[0]) snprintf(why, cap, "PULSE_SERVER(%s)에 UNIX 소켓 자리가 없음", env);
        return -1;
    }
    char p[sizeof c->where];
    const char *xdg = getenv("XDG_RUNTIME_DIR");
    if (xdg && *xdg) {
        snprintf(p, sizeof p, "%s/pulse/native", xdg);
        int fd = try_connect(p);
        if (fd >= 0) { c->fd = fd; snprintf(c->where, sizeof c->where, "%s", p); return 0; }
    }
    int fd = try_connect("/mnt/wslg/PulseServer");
    if (fd >= 0) { c->fd = fd; snprintf(c->where, sizeof c->where, "/mnt/wslg/PulseServer"); return 0; }
    snprintf(why, cap, "PulseAudio 서버 소켓이 없음($XDG_RUNTIME_DIR/pulse/native, /mnt/wslg/PulseServer)");
    return -1;
}

static void read_cookie(uint8_t cookie[PA_COOKIE])
{
    memset(cookie, 0, PA_COOKIE);
    const char *home = getenv("HOME");
    char p[400];
    if (!home || !*home) return;
    snprintf(p, sizeof p, "%s/.config/pulse/cookie", home);
    int fd = open(p, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return;
    size_t n = 0;
    for (ssize_t r; n < PA_COOKIE && (r = read(fd, cookie + n, PA_COOKIE - n)) > 0;) n += (size_t)r;
    close(fd);
}

int pa_open(pa_conn_t *c, uint32_t rate, uint32_t tlength, uint32_t minreq, char *why, size_t cap)
{
    memset(c, 0, sizeof *c);
    c->fd = -1;
    why[0] = '\0';
    if (find_server(c, why, cap) != 0) return -1;
    pa_pkt_t p;
    uint8_t cookie[PA_COOKIE], body[512];
    pa_rd_t rd;
    int r;
    read_cookie(cookie);
    size_t n = pa_build_auth(&p, c->tag, PA_VERSION, cookie);
    if (send_all(c->fd, p.b, n) != 0 || (r = wait_reply(c, c->tag++, 2000, &rd, body, sizeof body)) < 0) {
        snprintf(why, cap, "%s: 인증(AUTH)의 답이 없음", c->where);
        goto fail;
    }
    if (r > 0) { snprintf(why, cap, "%s: 인증(AUTH) 거절, 오류 %d %s", c->where, r, pa_err_name((uint32_t)r)); goto fail; }
    if (pa_get_u32(&rd, &c->version) != 0) { snprintf(why, cap, "%s: 인증의 답이 이상함", c->where); goto fail; }
    c->version &= 0xffffu;                           /* 위 16비트는 공유 메모리 표시 */
    uint32_t v = c->version < PA_VERSION ? c->version : PA_VERSION;
    if (v < 13) { snprintf(why, cap, "%s: 서버의 판 %u 은 너무 옛것", c->where, c->version); goto fail; }

    n = pa_build_client_name(&p, c->tag, "슈퍼 시프 파티");
    if (send_all(c->fd, p.b, n) != 0 || (r = wait_reply(c, c->tag++, 2000, &rd, body, sizeof body)) != 0) {
        snprintf(why, cap, "%s: 이름 알리기(SET_CLIENT_NAME) 실패, %s %d %s", c->where, r < 0 ? "답 없음" : "오류", r,
                 r > 0 ? pa_err_name((uint32_t)r) : "");
        goto fail;
    }

    n = pa_build_create_playback(&p, c->tag, v, rate, tlength, minreq);
    if (send_all(c->fd, p.b, n) != 0 || (r = wait_reply(c, c->tag++, 2000, &rd, body, sizeof body)) != 0) {
        snprintf(why, cap, "%s: 재생 흐름 만들기(CREATE_PLAYBACK_STREAM) 실패, %s %d %s", c->where, r < 0 ? "답 없음" : "오류", r,
                 r > 0 ? pa_err_name((uint32_t)r) : "");
        goto fail;
    }
    uint32_t missing = 0;
    if (pa_get_u32(&rd, &c->channel) || pa_get_u32(&rd, &c->stream) || pa_get_u32(&rd, &missing) ||
        pa_get_u32(&rd, &c->maxlength) || pa_get_u32(&rd, &c->tlength) || pa_get_u32(&rd, &c->prebuf) || pa_get_u32(&rd, &c->minreq)) {
        snprintf(why, cap, "%s: 재생 흐름의 답이 이상함", c->where);
        goto fail;
    }
    c->initial += missing;
    uint32_t sink_idx;                               /* 판 12부터: 표본 꼴, 통로 배치, 장치 번호, 장치 이름, 멈춤. 판 13부터 지연 */
    if (pa_skip(&rd) == 0 && pa_skip(&rd) == 0 && pa_get_u32(&rd, &sink_idx) == 0 && pa_get_str(&rd, c->sink, sizeof c->sink) == 0 &&
        pa_skip(&rd) == 0)
        pa_get_usec(&rd, &c->sink_usec);
    return 0;
fail:
    close(c->fd);
    c->fd = -1;
    return -1;
}

int pa_poll(pa_conn_t *c, int timeout_ms, uint32_t *want, uint32_t *requests, uint32_t *underflows, char *why, size_t cap)
{
    int r = fill(c, timeout_ms);
    if (r < 0) { snprintf(why, cap, "서버가 연결을 끊음"); return -1; }
    uint32_t len, ch;
    const uint8_t *b;
    while ((b = packet(c, &len, &ch))) {
        pa_rd_t rd = { b, len, 0 };
        uint32_t cmd, tag;
        if (ch == PA_CONTROL && pa_get_u32(&rd, &cmd) == 0 && pa_get_u32(&rd, &tag) == 0 &&
            control(c, cmd, &rd, want, requests, underflows) < 0) {
            snprintf(why, cap, "서버가 재생 흐름을 없앰(PLAYBACK_STREAM_KILLED)");
            drop(c, len);
            return -1;
        }
        drop(c, len);
    }
    return 0;
}

int pa_send_pcm(pa_conn_t *c, const void *pcm, uint32_t n)
{
    uint8_t buf[PA_HDR + 8192];
    const uint8_t *s = pcm;
    while (n > 0) {
        uint32_t k = n > 8192 ? 8192 : n;
        pa_head(buf, k, c->channel);                 /* 자리 0, 표시 0: 앞의 것에 이어 붙인다(PA_SEEK_RELATIVE) */
        memcpy(buf + PA_HDR, s, k);
        if (send_all(c->fd, buf, PA_HDR + k) != 0) return -1;
        s += k;
        n -= k;
    }
    return 0;
}

void pa_close(pa_conn_t *c)
{
    if (c->fd >= 0) close(c->fd);
    c->fd = -1;
}
