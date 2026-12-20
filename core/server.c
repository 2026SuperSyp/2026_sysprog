/* 서버. 접속을 받고, 게임의 단계를 진행하고, 라운드마다 스테이지 프로세스를 띄운다.
 *
 *   build/dev/server [--port=N] [--order=이름,이름,...] [--rounds=N] [--seed=N]
 *                    [--brain=fast|slow|real] [--fast] [--once] [--brain-inproc] [--brain-strict] [--boss=초] [--chase=초]
 *                    [--lives=N]   처음 기회 수(기본 3). 시연 녹화처럼 끝까지 보여 줘야 할 때 늘린다
 *   검사용: [--tick-ms=N] 틱 사이를 N ms로 한다(--fast여도 지킨다), [--ticks=N] 한 판을 N틱으로 한다,
 *           [--idle-ms=N] 말이 없는 접속을 N ms 뒤에 끊는다(기본 10초),
 *           [--chase-stage=이름] 보스전 1페이즈(추격)에 stages/run 대신 띄울 스테이지(가짜 스테이지 t_bite 등)
 *
 * 스레드
 *   시그널 스레드        시그널을 기다렸다가 사건으로 넘긴다
 *   accept 스레드        접속을 받는다
 *   접속자 읽기 스레드   메시지를 읽어 사건으로 넘긴다 (접속마다)
 *   접속자 쓰기 스레드   보낼 것을 꺼내 쓴다 (접속마다). 소켓 하나에 쓰는 스레드는 이것 하나다
 *   게임 마스터(main)    사건을 하나씩 처리한다. 게임 상태, 자식 프로세스, 파이프는 이 스레드만 만진다
 *   감시 스레드          뇌 프로세스의 심장 박동을 보고, 멈추면 사건으로 넘긴다 (core/brain_sup.c)
 *   서버 찾기 스레드     같은 망의 클라이언트가 UDP로 묻는 "서버 있나요"에 답한다 (find_main)
 *   관리 창구 스레드     이름 있는 파이프에 온 명령을 읽어 사건으로 넘긴다 (ctl_main)
 *
 * 게임 마스터가 기다리는 곳은 poll 하나다. 사건 큐를 깨우는 eventfd와 스테이지 파이프를 함께 보고,
 * 다음 마감 시각까지만 기다린다.
 *
 * 지키는 규칙
 *   1. 시그널: 첫 스레드를 만들기 전에 SIGCHLD, SIGALRM, SIGINT, SIGTERM을 막고, 시그널 스레드가
 *      sigwaitinfo로 받는다. 시그널 처리기는 없다. SIGPIPE는 무시한다.
 *   2. 자식의 주인: fork, exec, waitpid는 게임 마스터만 한다.
 *   3. fd: 모든 fd는 exec 때 닫히게 만든다. 스테이지에 넘길 두 개만 fork 뒤에 풀어 준다.
 *
 * 뇌는 따로 뜬 프로세스(build/dev/brain_proc)가 계산하고 스테이지와는 공유 메모리로 주고받는다.
 * --brain-inproc을 주면 전처럼 스테이지 안에서 계산한다.
 * 뇌가 뜨지 못하면 규칙으로 움직이는 뇌(fast)로 바꿔 이어 간다. --brain-strict를 주면 바꾸지 않는다(core/brain_sup.h).
 *
 * 마지막 라운드 뒤에 살아남은 사람이 있으면 보스전을 한다(아래 "보스전"). 1페이즈는 초파리 추격(stages/run)이고
 * 2페이즈는 3D 싸움이다. 추격에서 물린 사람은 체력이 하나 깎인 채로 3D 싸움에 들어간다.
 * --boss=초 로 3D 싸움의 길이를 바꾸고, 0이면 보스전을 건너뛴다. --chase=초 로 추격의 길이를 바꾸고(boss/config.ini의
 * chase_ticks), 0이면 추격 없이 바로 3D 싸움을 한다.
 *
 * 미니게임 라운드에서 초파리와 비긴 사람은 판정 전에 연장전("먼저 1점", 아래 "연장전", 규칙은 core/late.h)을 한다.
 * 판이 끝나면 랭킹 앞에서 숨은 보너스(core/awards.h)를 정해 누적 점수에 더하고 공개한다(give_awards).
 *
 * 접속한 사람이 한 명뿐이면(봇은 세지 않는다) 그 사람이 P로 진행 중인 판을 멈추고 계속할 수 있다(아래 "일시 정지"). */
#include "boss/boss.h"
#include "brain/brain_host.h"
#include "core/awards.h"
#include "core/brain_sup.h"
#include "core/chance.h"
#include "core/combo.h"
#include "core/late.h"
#include "core/frame.h"
#include "core/msg.h"
#include "core/selfdir.h"
#include "core/toplist.h"
#include "card_time.h"
#include "protocol.h"
#include "stage.h"
#include "ui/fx_big.h"               /* FXB_RANK_MS: 1등 발표 뒤에도 랭킹 표가 3초 넘게 남는 랭킹 단계 길이 */
#include "ui/ui_internal.h"

#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/eventfd.h>
#include <sys/prctl.h>
#include <stdatomic.h>
#include <sys/file.h>
#include <sys/random.h>
#include <sys/resource.h>
#include <syslog.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define MAX_CONN     16
#define MAX_QUEUED   256         /* 접속자 한 명에게 밀린 메시지가 이보다 많으면 그 접속만 끊는다 */
#define MAX_ORDER    8
#define TICK_MS      50
#define STAGE_WAIT_MS 2000       /* 스테이지가 이만큼 답하지 않으면 죽인다 */
#define FAST_TICK_MS 10          /* 남은 시간을 빨리 감을 때의 틱 간격(5배속). 진짜 뇌의 한 틱 계산(평균 5ms쯤)보다는 길게 둔다 */
#define HELLO_WAIT_MS 3000       /* 접속하고 이만큼 HELLO가 오지 않으면 끊는다 */
#define SEND_WAIT_MS  3000       /* 접속자가 이만큼 하나도 받아 가지 않으면 끊는다 */
#define REJOIN_WAIT_MS 10000     /* 게임 도중에 접속이 끊긴 사람의 자리를 이만큼 남겨 둔다. 그 안에 다시 들어오면 이어서 한다 */
#define IDLE_WAIT_MS  10000      /* 들어온 접속자가 이만큼 아무것도 보내지 않으면 끊는다. 클라이언트는 2초마다 PING을 보낸다 */
#define SEND_BUF      65536      /* 접속자마다 커널에 쌓아 두는 보낼 것의 한도(바이트) */
#define INPUT_WIN_MS  100        /* 접속자 한 명의 입력은 이 시간 동안 */
#define INPUT_WIN_MAX 256        /* 이만큼만 받고 넘치는 것은 버린다 */
#define EVQ_KEEP      64         /* 사건 큐에서 입력이 쓰지 못하게 남겨 두는 칸 */
#define SCORE_MAX     1000000    /* 한 라운드 점수로 받아 주는 한도 */
#define BOSS_WIN_BONUS 100       /* 보스전에서 이기고 살아남은 사람에게 더하는 점수 */
#define BOSS_END_MS    3000      /* 보스전이 끝난 뒤 결과(이겼다, 졌다)를 보여 주는 시간. 그 뒤에 랭킹으로 간다.
                                    결정타 정지(boss.h의 BOSS_FINISH_MS)는 따로 더한다 */
#define BOSS_INTRO_MS  (BOSS_SLOT_MS + 7000)   /* 보스전을 시작하기 전에 맵 뽑기(boss.h의 BOSS_SLOT_MS), 등장 컷(2초,
                                    boss_view.h의 BOSS_VIEW_WARN_MS), 키 안내(5초)를 보여 주는 시간. 그동안 초파리는 움직이지 않는다 */
#define BOSS_START_HP  3         /* 보스전에 들어간 사람의 체력. 미니게임에서 남은 기회와 무관하게 모두 같다 */

/* ---- 옵션 ------------------------------------------------------------------ */
static struct {
    int port, n_rounds, fast, once;
    uint32_t seed;
    const char *brain;
    char order[MAX_ORDER][32];
    int n_order;
    int card_ms, ready_ms, verdict_ms, rank_ms;
    int tick_ms, ticks;              /* 검사용. 0이면 쓰지 않는다 */
    int boss_sec;                    /* 보스전 3D 싸움의 길이(초). 음수이면 boss/config.ini의 값, 0이면 보스전을 건너뛴다 */
    int chase_sec;                   /* 보스전 1페이즈(초파리 추격)의 길이(초). 음수이면 boss/config.ini의 값(chase_ticks),
                                        0이면 추격 없이 바로 3D 싸움을 한다 */
    int idle_ms;                     /* 말이 없는 접속을 끊는 시간. 검사에서 --idle-ms=N 으로 줄인다 */
    int rejoin_ms;                   /* 끊긴 사람의 자리를 남겨 두는 시간. 0이면 끊기는 즉시 나간 것으로 한다(--rejoin-ms=N) */
    int lives;                       /* 처음 기회 수(--lives=N). 기본 3 */
} opt = { PROTO_PORT, 4, 0, 0, 0, "fast", {{0}}, 0, 3000, 2000, 3000, FXB_RANK_MS, 0, 0, -1, -1, IDLE_WAIT_MS, REJOIN_WAIT_MS, 3 };
/* 판정은 3초다. 판정 화면이 점수를 세고, 승패를 띄우고, 보너스를 한 줄씩 보여 준 뒤 마지막 1초는 가만히 둔다 */

static int64_t now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/* ---- 사건 큐: 다른 스레드가 넣고 게임 마스터가 꺼낸다 ------------------------- */
enum { EV_JOIN, EV_LEAVE, EV_INPUT, EV_SIGNAL, EV_BRAIN, EV_CTL };
typedef struct {
    int type, slot, gen, signo;
    uint64_t token, claim;           /* EV_JOIN: 이 접속에 준 세션 토큰, 접속자가 댄 옛 토큰(없으면 0) */
    int bot;                         /* EV_JOIN: 사람이 아니다(client --bot) */
    char name[PROTO_NAME_LEN];
    input_msg_t in;
} event_t;

#define EVQ_CAP 1024
static event_t evq[EVQ_CAP];
static int evq_head, evq_tail;
static pthread_mutex_t evq_mu = PTHREAD_MUTEX_INITIALIZER;
static int evfd = -1;

static void ev_push(const event_t *e)
{
    pthread_mutex_lock(&evq_mu);
    int next = (evq_tail + 1) % EVQ_CAP;
    int room = (evq_head - next + EVQ_CAP) % EVQ_CAP;    /* 이것을 넣고도 남는 칸 */
    /* 꽉 차면 버린다. 입력은 먼저 버려서 접속, 끊김, 시그널이 들어갈 자리를 남긴다 */
    if (next != evq_head && (e->type != EV_INPUT || room >= EVQ_KEEP)) {
        evq[evq_tail] = *e;
        evq_tail = next;
    }
    pthread_mutex_unlock(&evq_mu);
    uint64_t one = 1;
    if (write(evfd, &one, sizeof one) < 0) { /* 이미 깨어 있다 */ }
}

static int ev_pop(event_t *e)
{
    int got = 0;
    pthread_mutex_lock(&evq_mu);
    if (evq_head != evq_tail) {
        *e = evq[evq_head];
        evq_head = (evq_head + 1) % EVQ_CAP;
        got = 1;
    }
    pthread_mutex_unlock(&evq_mu);
    return got;
}

/* ---- 접속 ------------------------------------------------------------------ */
typedef struct out_msg { struct out_msg *next; uint32_t len; uint8_t data[]; } out_msg_t;

typedef struct {
    pthread_mutex_t mu;
    pthread_cond_t cv;
    int used, fd, gen, closing;
    out_msg_t *head, *tail;          /* 순서대로 다 가야 하는 메시지 */
    int queued;
    out_msg_t *latest;               /* 최신 것만 있으면 되는 메시지(화면). 한 칸만 두고 덮어쓴다 */
} conn_t;

static conn_t conns[MAX_CONN];
static pthread_mutex_t conns_mu = PTHREAD_MUTEX_INITIALIZER;     /* 자리의 used를 지킨다 */

/* 접속자에게 보낼 메시지를 맡긴다. 실제로 쓰는 것은 쓰기 스레드다. */
static void conn_post(int slot, int gen, uint8_t type, uint8_t flags, const void *body, uint32_t len, int latest)
{
    conn_t *c = &conns[slot];
    out_msg_t *m = malloc(sizeof *m + sizeof(msg_hdr_t) + len);
    msg_hdr_t h = { len, type, flags, (uint16_t)slot };
    if (!m) return;
    m->next = NULL;
    m->len = (uint32_t)sizeof h + len;
    memcpy(m->data, &h, sizeof h);
    if (len > 0) memcpy(m->data + sizeof h, body, len);

    pthread_mutex_lock(&c->mu);
    if (!c->used || c->gen != gen || c->closing) {
        free(m);
    } else if (latest) {
        free(c->latest);
        c->latest = m;
    } else {
        if (c->tail) c->tail->next = m; else c->head = m;
        c->tail = m;
        if (++c->queued > MAX_QUEUED) {              /* 너무 느린 접속자는 끊는다 */
            c->closing = 1;
            shutdown(c->fd, SHUT_RDWR);
        }
    }
    pthread_cond_signal(&c->cv);
    pthread_mutex_unlock(&c->mu);
}

static int send_bytes(int fd, const uint8_t *p, size_t n)
{
    while (n > 0) {
        ssize_t w = send(fd, p, n, MSG_NOSIGNAL);
        if (w < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        /* 일부만 보내고 돌아왔으면 나머지를 이어서 보낸다. 느려도 받아 가는 접속자는 끊지 않는다.
         * SEND_WAIT_MS 동안 한 바이트도 못 보냈을 때만 send가 실패로 돌아온다 */
        p += w;
        n -= (size_t)w;
    }
    return 0;
}

static void *writer_main(void *arg)
{
    conn_t *c = arg;
    for (;;) {
        pthread_mutex_lock(&c->mu);
        while (!c->head && !c->latest && !c->closing) pthread_cond_wait(&c->cv, &c->mu);
        if (c->closing) { pthread_mutex_unlock(&c->mu); break; }
        out_msg_t *list = c->head, *latest = c->latest;
        c->head = c->tail = NULL;
        c->queued = 0;
        c->latest = NULL;
        pthread_mutex_unlock(&c->mu);

        int bad = 0;
        while (list) {
            out_msg_t *next = list->next;
            if (!bad && send_bytes(c->fd, list->data, list->len) != 0) bad = 1;
            free(list);
            list = next;
        }
        if (latest) {
            if (!bad && send_bytes(c->fd, latest->data, latest->len) != 0) bad = 1;
            free(latest);
        }
        if (bad) shutdown(c->fd, SHUT_RDWR);         /* 읽기 스레드가 알아채고 정리한다 */
    }
    return NULL;
}

/* 접속 하나가 서버를 붙들지 못하게 한다. 보낼 것은 조금만 쌓아 두고, 상대가 SEND_WAIT_MS 동안 하나도
 * 받아 가지 않으면 send가 실패하게 한다. recv_ms는 읽기를 기다리는 한도다(0이면 끝없이 기다린다). */
static void conn_limits(int fd, int recv_ms)
{
    int sndbuf = SEND_BUF;
    struct timeval snd = { SEND_WAIT_MS / 1000, (SEND_WAIT_MS % 1000) * 1000 };
    struct timeval rcv = { recv_ms / 1000, (recv_ms % 1000) * 1000 };
    setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &sndbuf, sizeof sndbuf);
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &snd, sizeof snd);
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &rcv, sizeof rcv);
}

static const char *ranking_path;             /* 랭킹 파일. 값은 아래 게임 마스터 쪽에서 정한다 */

/* 첫 메시지(HELLO)를 deadline(ms)까지 다 받는다. 한 바이트씩 아주 느리게 보내는 접속이 자리를
 * 붙들지 못하게, 읽을 때마다가 아니라 전체에 시간 한도를 둔다. 1이면 다 받았다. */
static int recv_hello(int fd, msg_hdr_t *h, uint8_t *body, uint32_t cap, int64_t deadline)
{
    uint32_t got = 0, need = sizeof *h;
    for (;;) {
        if (got == sizeof *h) {
            if (h->len > cap) return -1;
            need = (uint32_t)sizeof *h + h->len;
        }
        if (got == need) return 1;
        int64_t left = deadline - now_ms();
        if (left <= 0) return 0;
        struct pollfd pf = { fd, POLLIN, 0 };
        int r = poll(&pf, 1, (int)left);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) return r;
        ssize_t n = got < sizeof *h ? recv(fd, (uint8_t *)h + got, sizeof *h - got, MSG_DONTWAIT)
                                    : recv(fd, body + (got - sizeof *h), need - got, MSG_DONTWAIT);
        if (n < 0 && (errno == EINTR || errno == EAGAIN)) continue;
        if (n <= 0) return -1;
        got += (uint32_t)n;
    }
}

/* 세션 토큰: 커널의 난수(getrandom)로 만든 64비트 수. 추측해서 남의 자리에 앉을 수 없어야 하므로 rand를 쓰지 않는다.
 * 0은 "토큰 없음"이라 쓰지 않는다 */
static uint64_t new_token(void)
{
    uint64_t t = 0;
    for (int tries = 0; tries < 16 && t == 0; tries++) {
        ssize_t n = getrandom(&t, sizeof t, 0);
        if (n != (ssize_t)sizeof t) t = 0;           /* 시그널에 끊겼거나 다 받지 못했다. 다시 받는다 */
    }
    if (t == 0) t = ((uint64_t)now_ms() << 20) ^ (uint64_t)getpid() ^ 0x9E3779B97F4A7C15ULL;
    return t;
}

/* 접속을 끊는다. 읽기 스레드가 알아채고 정리한다 */
static void conn_kick(int slot, int gen)
{
    conn_t *c = &conns[slot];
    pthread_mutex_lock(&c->mu);
    if (c->used && c->gen == gen && !c->closing) {
        c->closing = 1;
        shutdown(c->fd, SHUT_RDWR);
    }
    pthread_mutex_unlock(&c->mu);
}

static void *reader_main(void *arg)
{
    conn_t *c = arg;
    int slot = (int)(c - conns), gen = c->gen, one = 1, writer_up = 0, win_n = 0;
    int64_t win_at = 0;
    pthread_t writer;
    msg_hdr_t h;
    static __thread uint8_t body[4096];
    int64_t hello_by = now_ms() + HELLO_WAIT_MS;
    setsockopt(c->fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    conn_limits(c->fd, HELLO_WAIT_MS);

    /* 첫 메시지는 HELLO여야 하고, 접속하고 HELLO_WAIT_MS 안에 다 와야 한다 */
    hello_msg_t hello;
    if (recv_hello(c->fd, &h, body, sizeof body, hello_by) != 1 || h.type != MSG_HELLO || h.len != sizeof hello) goto out;
    memcpy(&hello, body, sizeof hello);
    if (hello.version != PROTO_VERSION) {
        const char *why = "version mismatch";
        msg_send(c->fd, MSG_REJECT, 0, 0, why, (uint32_t)strlen(why));
        goto out;
    }
    hello.name[PROTO_NAME_LEN - 1] = '\0';
    if (hello.peek) {
        /* 순위만 보러 온 접속(입장 화면의 "지난 랭킹 보기"). 게임 마스터를 거치지 않고 여기서 답하고 끊는다 */
        static __thread top_msg_t top;
        memset(&top, 0, sizeof top);
        toplist_load(&top, ranking_path, NULL, 0);
        msg_send(c->fd, MSG_TOP, 0, 0, &top, sizeof top);
        goto out;
    }
    /* 들어온 뒤에도 오래 말이 없으면 끊는다. 아무것도 하지 않는 접속이 자리를 다 차지하지 못하게 한다.
     * 로비에서 가만히 있는 사람은 클라이언트가 보내는 PING 덕분에 끊기지 않는다 */
    conn_limits(c->fd, opt.idle_ms);
    if (pthread_create(&writer, NULL, writer_main, c) != 0) goto out;
    writer_up = 1;

    welcome_msg_t wm = { PROTO_VERSION, (uint16_t)slot, { 0 }, new_token() };
    conn_post(slot, gen, MSG_WELCOME, 0, &wm, sizeof wm, 0);
    event_t join = { .type = EV_JOIN, .slot = slot, .gen = gen, .token = wm.token, .claim = hello.token,
                     .bot = hello.bot != 0 };
    snprintf(join.name, sizeof join.name, "%s", hello.name[0] ? hello.name : "PLAYER");
    ev_push(&join);

    for (;;) {
        errno = 0;
        if (msg_recv(c->fd, &h, body, sizeof body) != 1) {
            if (errno == EAGAIN || errno == EWOULDBLOCK)
                fprintf(stderr, "서버: %d초 동안 말이 없는 접속(%d번)을 끊었습니다\n", opt.idle_ms / 1000, slot);
            break;
        }
        if (h.type == MSG_INPUT && h.len == sizeof(input_msg_t)) {
            /* 너무 빠른 입력은 버린다. 한 접속이 사건 큐와 스테이지 통로를 채우지 못하게 한다 */
            int64_t now = now_ms();
            if (now - win_at >= INPUT_WIN_MS) { win_at = now; win_n = 0; }
            if (++win_n > INPUT_WIN_MAX) continue;
            event_t e = { .type = EV_INPUT, .slot = slot, .gen = gen };
            memcpy(&e.in, body, sizeof e.in);
            ev_push(&e);
        } else if (h.type == MSG_PING) {
            conn_post(slot, gen, MSG_PONG, 0, NULL, 0, 0);
        }
    }

out:
    /* 정리: 쓰기 스레드를 끝내고, 소켓을 닫고, 게임 마스터에 알린 뒤 자리를 비운다 */
    pthread_mutex_lock(&c->mu);
    c->closing = 1;
    pthread_cond_signal(&c->cv);
    pthread_mutex_unlock(&c->mu);
    shutdown(c->fd, SHUT_RDWR);                      /* 쓰기 스레드가 send에서 막혀 있으면 깨운다 */
    if (writer_up) pthread_join(writer, NULL);
    close(c->fd);
    pthread_mutex_lock(&c->mu);
    while (c->head) { out_msg_t *n = c->head->next; free(c->head); c->head = n; }
    c->tail = NULL;
    c->queued = 0;
    free(c->latest);
    c->latest = NULL;
    pthread_mutex_unlock(&c->mu);
    if (writer_up) {
        event_t leave = { .type = EV_LEAVE, .slot = slot, .gen = gen };
        ev_push(&leave);
    }
    pthread_mutex_lock(&conns_mu);
    pthread_mutex_lock(&c->mu);                      /* conn_post가 c->mu만 잡고 used를 읽는다 */
    c->used = 0;
    pthread_mutex_unlock(&c->mu);
    pthread_mutex_unlock(&conns_mu);
    return NULL;
}

static void *accept_main(void *arg)
{
    int lfd = *(int *)arg;
    for (;;) {
        int fd = accept4(lfd, NULL, NULL, SOCK_CLOEXEC);
        if (fd < 0) {
            if (errno == EINTR || errno == ECONNABORTED) continue;
            /* fd나 메모리가 잠깐 모자란 것이면 쉬었다가 다시 받는다. 여기서 끝내면 다시는 접속을 받지 못한다 */
            if (errno == EMFILE || errno == ENFILE || errno == ENOBUFS || errno == ENOMEM) {
                usleep(100 * 1000);
                continue;
            }
            perror("accept");
            return NULL;
        }
        conn_t *c = NULL;
        pthread_mutex_lock(&conns_mu);
        for (int i = 0; i < MAX_CONN && !c; i++) {
            if (!conns[i].used) {
                c = &conns[i];
                pthread_mutex_lock(&c->mu);
                c->used = 1;
                c->gen++;
                c->fd = fd;
                c->closing = 0;
                pthread_mutex_unlock(&c->mu);
            }
        }
        pthread_mutex_unlock(&conns_mu);
        pthread_t t;
        if (!c) { close(fd); continue; }             /* 자리가 없다 */
        if (pthread_create(&t, NULL, reader_main, c) != 0) {
            close(fd);
            pthread_mutex_lock(&conns_mu);
            pthread_mutex_lock(&c->mu);
            c->used = 0;
            pthread_mutex_unlock(&c->mu);
            pthread_mutex_unlock(&conns_mu);
            continue;
        }
        pthread_detach(t);
    }
}

/* ---- 서버 찾기에 답하는 스레드(UDP) --------------------------------------------------- */
static atomic_int pub_phase, pub_seats;      /* 게임 마스터가 적어 두는 지금 단계와 인원(send_phase) */

static void *find_main(void *arg)
{
    int fd = *(int *)arg;
    char host[32] = "";
    gethostname(host, sizeof host - 1);
    for (;;) {
        find_msg_t q;
        struct sockaddr_in from;
        socklen_t flen = sizeof from;
        ssize_t n = recvfrom(fd, &q, sizeof q, 0, (struct sockaddr *)&from, &flen);
        if (n < 0 && errno == EINTR) continue;
        if (n != (ssize_t)sizeof q || q.magic != FIND_MAGIC) continue;      /* 우리 물음이 아니다 */
        find_msg_t a = { FIND_MAGIC, PROTO_VERSION, (uint16_t)opt.port, (uint8_t)atomic_load(&pub_phase),
                         (uint8_t)atomic_load(&pub_seats), { 0 }, { 0 } };
        memcpy(a.host, host, sizeof a.host - 1);
        sendto(fd, &a, sizeof a, 0, (struct sockaddr *)&from, flen);
    }
    return NULL;
}

/* ---- 관리 창구(이름 있는 파이프) -------------------------------------------------------
 * 서버가 뜨면 파일 시스템에 파이프를 하나 만든다(mkfifo). 다른 터미널에서 그 파일에 글자를 쓰면 서버가 명령으로 읽는다.
 *     echo status > /tmp/ssp_ctl_4620      지금 단계와 자리를 로그에 찍는다
 *     echo boss   > /tmp/ssp_ctl_4620      남은 미니게임을 건너뛰고 보스전으로 간다
 *     echo lobby  > /tmp/ssp_ctl_4620      판을 접고 로비로 돌아간다
 *     echo quit   > /tmp/ssp_ctl_4620      서버를 끝낸다
 * 읽는 스레드는 명령을 사건 큐에 넣기만 하고, 실제로 하는 것은 게임 마스터다 */
static char ctl_path[108];

static void ctl_remove(void) { if (ctl_path[0]) unlink(ctl_path); }

static void *ctl_main(void *arg)
{
    (void)arg;
    /* 읽기와 쓰기로 같이 연다. 읽기로만 열면 쓰는 쪽이 닫을 때마다 "끝"이 와서 다시 열어야 한다 */
    int fd = open(ctl_path, O_RDWR | O_CLOEXEC);
    if (fd < 0) return NULL;
    char line[64];
    size_t len = 0;
    for (;;) {
        char ch;
        ssize_t n = read(fd, &ch, 1);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        if (ch != '\n') { if (len < sizeof line - 1) line[len++] = ch; continue; }
        line[len] = '\0';
        len = 0;
        event_t e = { .type = EV_CTL };
        snprintf(e.name, sizeof e.name, "%.*s", (int)sizeof e.name - 1, line);
        ev_push(&e);
    }
    close(fd);
    return NULL;
}

/* ---- 데몬 --------------------------------------------------------------------------
 * 터미널을 닫아도 서버가 계속 돌게 터미널에서 떼어 낸다(--daemon).
 *   1. fork하고 부모는 끝낸다: 셸이 명령이 끝난 줄 알고, 자식은 프로세스 그룹의 대표가 아니게 된다
 *   2. setsid로 새 세션을 만든다: 터미널과의 연결이 끊긴다(터미널을 닫을 때 오는 SIGHUP을 받지 않는다)
 *   3. 한 번 더 fork한다: 세션의 대표가 아니므로 실수로 터미널을 다시 얻을 수 없다
 *   4. 표준 입력은 /dev/null로, 표준 출력과 오류는 로그 파일로 돌린다(dup2). 새 파일의 권한은 umask로 정한다
 *   5. pid를 파일에 적고 잠근다(flock): 같은 포트로 둘이 뜨지 않게 하고, 끝낼 때 누구를 kill할지 알 수 있다
 * 일하는 폴더는 바꾸지 않는다(스테이지 실행 파일과 자료를 상대 경로로 찾는다)
 * 처음 부모는 바로 끝나지 않고 파이프로 데몬의 준비 결과를 기다린다. 데몬은 포트까지 연 뒤에 DAEMON_OK 한 바이트를,
 * 실패하면 까닭을 적고 끝난다. 부모는 그것을 보고 0으로 끝나거나, 까닭을 표준 오류에 찍고 1로 끝난다. 그래서 셸과
 * make가 실패를 안다. 로그와 pid 파일의 폴더가 없으면 만든다(make만 한 새 사본에는 build/logs가 없다).
 * pid 파일은 잠금을 쥔 데몬이 끝날 때(실패해서 끝날 때도) 지운다 */
#define DAEMON_OK 0x06
static int ready_fd = -1;                    /* 데몬: 준비 결과를 기다리는 처음 부모에게 가는 파이프. 다 알렸으면 -1 */
static int stderr_is_log;                    /* 데몬: 표준 오류를 이미 로그 파일로 돌렸다 */
static const char *pid_owned;                /* 데몬: 잠금을 쥔 pid 파일. 끝날 때 지운다 */

static void pid_remove(void)
{
    if (pid_owned) unlink(pid_owned);
}

/* 뜨지 못한 까닭(what, err가 0이 아니면 그 설명을 붙인다)을 표준 오류에 찍는다. 데몬이면 처음 부모에게도 보낸다 */
static void start_fail(const char *what, int err)
{
    char buf[512];
    int n = err ? snprintf(buf, sizeof buf, "%s: %s\n", what, strerror(err)) : snprintf(buf, sizeof buf, "%s\n", what);
    if (n < 0) return;
    if (n >= (int)sizeof buf) n = (int)sizeof buf - 1;
    if (ready_fd < 0 || stderr_is_log) fputs(buf, stderr);
    if (ready_fd >= 0) {
        ssize_t w = write(ready_fd, buf, (size_t)n);
        (void)w;
        close(ready_fd);
        ready_fd = -1;
    }
}

/* 데몬이 손님을 받을 준비를 마쳤다. 처음 부모를 0으로 끝나게 한다 */
static void ready_ok(void)
{
    if (ready_fd < 0) return;
    const char ok = DAEMON_OK;
    ssize_t w = write(ready_fd, &ok, 1);
    (void)w;
    close(ready_fd);
    ready_fd = -1;
}

/* path가 든 폴더들을 만든다(있으면 그대로) */
static void mkdir_parents(const char *path)
{
    char d[512];
    snprintf(d, sizeof d, "%s", path);
    for (char *p = d + 1; *p; p++)
        if (*p == '/') {
            *p = '\0';
            mkdir(d, 0755);
            *p = '/';
        }
}

static int daemonize(const char *log_path, const char *pid_path)
{
    int rp[2];
    mkdir_parents(log_path);
    mkdir_parents(pid_path);
    if (pipe2(rp, O_CLOEXEC) != 0) { perror("데몬으로 뜰 수 없습니다"); return -1; }
    pid_t pid = fork();
    if (pid < 0) { perror("데몬으로 뜰 수 없습니다"); return -1; }
    if (pid > 0) {                               /* 처음 부모: 데몬의 준비 결과를 기다린다(쓰는 쪽이 모두 닫히면 끝) */
        char buf[600];
        size_t n = 0;
        close(rp[1]);
        while (n < sizeof buf - 1) {
            ssize_t r = read(rp[0], buf + n, sizeof buf - 1 - n);
            if (r < 0 && errno == EINTR) continue;
            if (r <= 0) break;
            n += (size_t)r;
        }
        if (n == 1 && buf[0] == DAEMON_OK) _exit(0);
        buf[n] = '\0';
        if (n == 0) snprintf(buf, sizeof buf, "준비를 마치기 전에 끝났습니다(로그: %s)\n", log_path);
        fprintf(stderr, "데몬으로 뜰 수 없습니다: %s", buf);
        _exit(1);
    }
    close(rp[0]);
    ready_fd = rp[1];
    if (setsid() < 0) { start_fail("데몬으로 뜰 수 없습니다(setsid)", errno); return -1; }
    pid = fork();
    if (pid < 0) { start_fail("데몬으로 뜰 수 없습니다(fork)", errno); return -1; }
    if (pid > 0) _exit(0);
    umask(022);
    int nul = open("/dev/null", O_RDONLY | O_CLOEXEC), log = open(log_path, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
    if (nul < 0 || log < 0) {
        char what[300];
        snprintf(what, sizeof what, "로그 파일 %s 을 열 수 없습니다", log_path);
        start_fail(what, errno);
        return -1;
    }
    dup2(nul, STDIN_FILENO);
    dup2(log, STDOUT_FILENO);
    dup2(log, STDERR_FILENO);
    close(nul);
    close(log);
    stderr_is_log = 1;
    int pf = open(pid_path, O_WRONLY | O_CREAT | O_CLOEXEC, 0644);
    if (pf < 0 || flock(pf, LOCK_EX | LOCK_NB) != 0) {
        char what[300];
        snprintf(what, sizeof what, "서버: 이미 떠 있습니다(%s)", pid_path);
        start_fail(what, pf < 0 ? errno : 0);
        return -1;
    }
    pid_owned = pid_path;                        /* 이제부터 끝날 때(실패해서 끝날 때도) pid 파일을 지운다 */
    atexit(pid_remove);
    char buf[32];
    int len = snprintf(buf, sizeof buf, "%d\n", (int)getpid());
    if (ftruncate(pf, 0) != 0 || write(pf, buf, (size_t)len) != len) {        /* pf는 닫지 않는다: 잠금을 쥐고 있다 */
        start_fail("pid 파일에 쓸 수 없습니다", errno);
        return -1;
    }
    openlog("ssp_server", LOG_PID, LOG_DAEMON);
    syslog(LOG_INFO, "started on port %d, log %s", opt.port, log_path);
    return 0;
}

/* ---- 자원 사용량 ----------------------------------------------------------------------
 * 한 판이 끝날 때 서버와 자식들(스테이지, 뇌)이 쓴 CPU 시간과 가장 많이 쓴 메모리를 커널에 물어 로그에 찍는다 */
static void log_rusage(void)
{
    struct rusage me, kids;
    if (getrusage(RUSAGE_SELF, &me) != 0 || getrusage(RUSAGE_CHILDREN, &kids) != 0) return;
    fprintf(stderr, "서버: 자원 사용량 - 서버 CPU %.2f초(사용자 %.2f, 커널 %.2f) 최대 메모리 %ldMB, 끝난 자식들 CPU %.2f초 최대 메모리 %ldMB\n",
            (double)(me.ru_utime.tv_sec + me.ru_stime.tv_sec) + (double)(me.ru_utime.tv_usec + me.ru_stime.tv_usec) / 1e6,
            (double)me.ru_utime.tv_sec + (double)me.ru_utime.tv_usec / 1e6, (double)me.ru_stime.tv_sec + (double)me.ru_stime.tv_usec / 1e6,
            me.ru_maxrss / 1024,
            (double)(kids.ru_utime.tv_sec + kids.ru_stime.tv_sec) + (double)(kids.ru_utime.tv_usec + kids.ru_stime.tv_usec) / 1e6,
            kids.ru_maxrss / 1024);
}

/* ---- 시그널 스레드 ----------------------------------------------------------- */
static void *signal_main(void *arg)
{
    sigset_t *set = arg;
    for (;;) {
        siginfo_t si;
        int sig = sigwaitinfo(set, &si);
        if (sig < 0) continue;
        event_t e = { .type = EV_SIGNAL, .signo = sig };
        ev_push(&e);
    }
    return NULL;
}

/* 감시 스레드가 부른다. 뇌가 멈췄다는 사건만 넣는다. gen 자리에 그때의 재시작 횟수를 싣는다. */
static void brain_stall_event(uint32_t epoch)
{
    event_t e = { .type = EV_BRAIN, .gen = (int)epoch };
    ev_push(&e);
}

/* ---- 스테이지 프로세스 (게임 마스터만 다룬다) ---------------------------------- */
static struct {
    pid_t pid;
    int to, from;                    /* 스테이지로 쓰는 쪽, 스테이지에서 읽는 쪽 */
    int open;                        /* 통로가 열려 있는가 */
    int got_info, got_result;
    info_msg_t info;
    result_msg_t result;
    int ticks_sent, awaiting;        /* awaiting: 틱을 보내고 화면을 기다리는 중 */
    int fast;                        /* 남은 시간을 빨리 감는 중이다(아래 "남은 시간 넘기기") */
    int out_since;                   /* 사람 참가자가 모두 뛰지 않게 된 틱 + 1. 누가 뛰고 있으면 0 */
    int auto_secs;                   /* 저절로 빨리 감기까지 남은 초(1~3). 세고 있지 않으면 0 */
    int64_t wait_since;
    msg_part_t part;                 /* 스테이지에서 받는 중인 메시지 */
} st = { .to = -1, .from = -1 };

static void stage_close(void)
{
    if (st.to >= 0) close(st.to);
    if (st.from >= 0) close(st.from);
    st.to = st.from = -1;
    st.open = 0;
}

static void stage_kill(void)
{
    if (st.pid > 0) kill(st.pid, SIGKILL);       /* 거두는 것은 SIGCHLD 사건에서 한다 */
    stage_close();
}

static void reap_children(void)
{
    int status;
    pid_t pid;
    /* SIGCHLD는 여러 개가 하나로 합쳐질 수 있다. 더 없을 때까지 거둔다 */
    while ((pid = waitpid(-1, &status, WNOHANG)) > 0) {
        if (pid == st.pid) st.pid = 0;
        else brain_sup_reaped(pid, status);          /* 뇌였으면 다시 띄운다 */
    }
}

static int spawn_ticks;                  /* 0보다 크면 다음에 띄우는 스테이지의 틱 수(검사용 --ticks가 있으면 그쪽이 먼저다) */

static int stage_spawn(const char *name, uint32_t seed, int n_players)
{
    char path[SELFDIR_MAX + 64], a_pipe[48], a_seed[32], a_players[32], a_brain[32], a_ticks[32], log_path[128];
    int to_child[2], from_child[2];
    pid_t me = getpid();

    if (st.pid > 0) kill(st.pid, SIGKILL);           /* 결과를 내고도 끝나지 않은 앞 스테이지를 남기지 않는다 */
    memset(&st, 0, sizeof st);
    st.to = st.from = -1;
    if (pipe2(to_child, O_CLOEXEC) != 0) return -1;
    if (pipe2(from_child, O_CLOEXEC) != 0) { close(to_child[0]); close(to_child[1]); return -1; }

    /* fork와 exec 사이에는 안전한 함수만 부를 수 있으므로 글자열은 미리 만든다 */
    snprintf(path, sizeof path, "%s/stage_%s", selfdir(), name);     /* 서버 실행 파일 옆의 것을 띄운다 */
    snprintf(a_pipe, sizeof a_pipe, "--pipe=%d,%d", to_child[0], from_child[1]);
    snprintf(a_seed, sizeof a_seed, "--seed=%u", seed);
    snprintf(a_players, sizeof a_players, "--players=%d", n_players);
    snprintf(a_brain, sizeof a_brain, "--brain=%s", brain_sup_model() ? brain_sup_model() : opt.brain);
    snprintf(log_path, sizeof log_path, "build/logs/stage_%s.log", name);
    int ticks = opt.ticks > 0 ? opt.ticks : spawn_ticks;
    spawn_ticks = 0;
    snprintf(a_ticks, sizeof a_ticks, "--ticks=%d", ticks);
    /* 골든 타임(core/late.h): 틱 수를 정하지 않고 띄우는 보통 라운드에만 이 라운드의 씨앗에서 뽑은 수를 넘긴다.
     * 연장전, 보스전 1페이즈(추격), 검사의 --ticks 판에는 없다 */
    char a_gold[32];
    snprintf(a_gold, sizeof a_gold, "--gold=%u", (seed ^ 0x60D1u) * 2654435761u);
    char *argv[] = { path, a_pipe, a_seed, a_players, a_brain, ticks > 0 ? a_ticks : a_gold, NULL };
    mkdir("build/logs", 0755);
    int log_fd = open(log_path, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);

    pid_t pid = fork();
    if (pid < 0) {
        close(to_child[0]); close(to_child[1]); close(from_child[0]); close(from_child[1]);
        if (log_fd >= 0) close(log_fd);
        return -1;
    }
    if (pid == 0) {
        sigset_t none;
        sigemptyset(&none);
        sigprocmask(SIG_SETMASK, &none, NULL);       /* 부모가 막아 둔 시그널을 푼다 */
        signal(SIGPIPE, SIG_DFL);
        prctl(PR_SET_PDEATHSIG, SIGKILL);            /* 서버가 죽으면 같이 죽는다 */
        if (getppid() != me) _exit(0);               /* 위 설정보다 먼저 서버가 죽었다 */
        fcntl(to_child[0], F_SETFD, 0);              /* 넘겨줄 두 fd만 exec 뒤에도 남긴다 */
        fcntl(from_child[1], F_SETFD, 0);
        if (log_fd >= 0) { dup2(log_fd, 1); dup2(log_fd, 2); }
        execv(path, argv);
        _exit(127);
    }
    close(to_child[0]);                              /* 자식 쪽 끝은 바로 닫는다 */
    close(from_child[1]);
    if (log_fd >= 0) close(log_fd);
    st.pid = pid;
    st.to = to_child[1];
    st.from = from_child[0];
    /* 스테이지가 멈추거나 메시지를 절반만 보내도 게임 마스터는 막히지 않아야 한다 */
    fcntl(st.to, F_SETFL, O_NONBLOCK);
    fcntl(st.from, F_SETFL, O_NONBLOCK);
    st.open = 1;
    return 0;
}

/* ---- 게임 마스터 -------------------------------------------------------------- */
typedef struct {
    int used, conn, gen, connected, ready, lives, total, pane, passed, score;
    int skip;                        /* 규칙 설명에서 스페이스를 눌렀다(다 읽었다) */
    int bot;                         /* 사람이 아니다(client --bot). "남은 시간 넘기기"에서 세지 않는다 */
    int revived;                     /* 기회 0으로 이번 라운드를 뛰어(부활전) 이겼다. 기회 1개로 돌아왔다(판정 단계) */
    combo_t combo;                   /* 이번 라운드의 콤보(스테이지가 보낸 화면마다 센다, core/combo.h) */
    int streak;                      /* 연달아 이긴 미니게임 라운드 수. 지면 0, 판을 시작할 때 0 */
    int bonus, bonus_flags;          /* 이번 판정에서 누적 점수에 더한 보너스와 그 가지(BONUS_F_*) */
    award_stats_t aw;                /* 숨은 보너스의 기록(core/awards.h). 판을 시작할 때 0. 다시 들어온 사람은 이어서 쓴다 */
    long join_no;
    uint64_t token;                  /* 이 자리의 세션 토큰. 다시 들어오는 접속이 이것을 대면 자리를 돌려준다 */
    int64_t away_until;              /* 접속이 끊겼다: 이 시각(ms)까지 자리를 남겨 둔다. 0이면 기다리지 않는다 */
    char name[PROTO_NAME_LEN];
} seat_t;

static struct { int in, gen, seat, bot; long join_no; uint64_t token; char name[PROTO_NAME_LEN]; } members[MAX_CONN];
static seat_t seats[PROTO_SEATS];
static int phase = PH_LOBBY, round_no, void_count, fly_score;
static boss_state_t boss;                    /* 보스전의 상태(아래 "보스전") */
static int64_t deadline;                     /* 이 단계의 마감(ms). 0이면 마감이 없다 */
static uint32_t game_seed;
static long join_counter;
static int game_over;                        /* 한 판이 랭킹까지 갔다(--once에서 끝낼 때 쓴다) */
static uint8_t stage_buf[PROTO_MAX_LEN];

static void start_round(void);
/* 이번 라운드의 결과. 스테이지의 RESULT(마지막 10초 배율은 스테이지 실행기가 이미 붙였다, core/late.h)를 범위로 자른 것이다.
 * 초파리와 비긴 사람이 있으면 연장전(아래 "연장전")의 승패(ot)와 이긴 사람의 1점을 더한 뒤에 판정한다(enter_verdict) */
static struct { int score[PROTO_SEATS], fly, ot[PROTO_SEATS]; } rd;
static struct {
    int on;                                  /* 지금 도는 스테이지는 연장전이다 */
    int at_end;                              /* 그 스테이지의 점수는 판 끝에만 정해진다(INFO_SCORE_AT_END) */
    int pane[PROTO_SEATS];                   /* 본 라운드의 칸. 판정 때 되돌린다 */
    info_msg_t info;                         /* 본 라운드의 스테이지 정보. 판정 화면에는 이 제목을 쓴다 */
} ot;
static void ot_abort(void);
static awards_msg_t aw_msg;                  /* 이번 판의 숨은 보너스(판이 끝날 때 정한다, give_awards) */
static int chase_on;                         /* 지금의 규칙 설명, 스테이지, 판정은 보스전 1페이즈(초파리 추격)다(아래 "보스전") */
static int chase_hp[PROTO_SEATS];            /* 1페이즈에 든 자리마다 2페이즈(3D 싸움)에 들고 갈 체력. 안 든 자리는 0 */
static void chase_abort(void);
static int boss_over;                        /* 승패가 났다. 결과를 보여 주는 동안은 틱을 더 돌리지 않는다 */

/* ---- 일시 정지 ---------------------------------------------------------------------
 * 접속한 사람(봇이 아닌 접속, 관전자도 센다)이 한 명뿐이고 그 사람이 자리에 앉아 있으면 P로 멈추고 다시 P로 계속한다
 * (사람은 ESC를 누른다. 클라이언트가 ESC를 P로 바꿔 올린다. P를 직접 눌러도 된다)
 * (include/protocol.h의 PAUSE_*). 진행 중인 단계에서만 된다: 미니게임과 추격이 틱을 받는 동안(PH_PLAY), 3D 싸움이
 * 도는 동안(PH_BOSS, 첫 틱 뒤 승패가 나기 전).
 *  - 멈추면 마감을 없앤다(deadline = 0). 그래서 스테이지에 틱을 보내지 않고 3D 싸움도 돌리지 않는다. 스테이지와 뇌는
 *    틱이 와야 움직이므로 함께 멈춘다(뇌 프로세스의 심장 박동은 기다리는 동안에도 뛴다, core/brain_sup.c). 남은 시간은
 *    보낸 틱 수로 정하므로(send_phase) 그대로다. 멈출 때 이미 보낸 틱의 화면은 받아서 넘긴다.
 *  - 계속하면 PAUSE_RESUME_MS 뒤에 다음 틱을 진행한다. 스테이지가 답하지 않는지 재는 시각(st.wait_since)은 그때 새로 잡는다.
 *  - 멈춘 동안의 입력은 P(멈춘 사람이 계속)만 쓰고 나머지는 버린다.
 *  - 멈춘 동안 다른 사람이 들어오거나 멈춘 사람이 나가면 저절로 계속한다. 단계가 바뀌면(로비로, 관리 명령) 풀린다.
 *  - 접속은 그대로 살아 있다: 클라이언트는 멈춘 동안에도 PING을 보내고, 서버는 PONG으로 답한다. */
static struct { int state, seat, phase; } pz;   /* state: 0, PAUSE_ON, PAUSE_RESUME */

static int humans(void)
{
    int n = 0;
    for (int i = 0; i < MAX_CONN; i++) n += members[i].in && !members[i].bot;
    return n;
}

/* 자리 s의 사람이 지금 단계에서 멈출 수 있는 사람인가(혼자이고 앉아 있는 사람). 키 안내에 "ESC 일시 정지"를 띄우는 데도 쓴다 */
static int pause_allowed(int s)
{
    return s >= 0 && s < PROTO_SEATS && seats[s].used && seats[s].connected && !seats[s].bot && seats[s].pane >= 0 &&
           humans() == 1 && (phase == PH_PLAY || (phase == PH_BOSS && !boss_over));
}

/* 지금 틱이 돌고 있어서 멈출 것이 있는가 */
static int pause_running(void)
{
    if (phase == PH_PLAY) return st.open && st.got_info && !st.fast && st.ticks_sent < st.info.n_ticks;
    if (phase == PH_BOSS) return boss.tick > 0 && !boss_over && boss.outcome == BOSS_GOING;
    return 0;
}

/* 그 자리에 사람이 있는 것으로 치는가. 접속해 있거나, 끊겼지만 아직 기다려 주는 중이다 */
static int present(int s)
{
    return seats[s].used && (seats[s].connected || (seats[s].away_until && now_ms() < seats[s].away_until));
}

/* 라운드마다 새로 세는 것(점수, 승패, 부활, 콤보, 보너스)을 지운다 */
static void clear_round(seat_t *p)
{
    p->passed = p->score = p->revived = 0;
    p->bonus = p->bonus_flags = 0;
    combo_reset(&p->combo);
}

static int host_seat(void)
{
    int best = -1;
    for (int s = 0; s < PROTO_SEATS; s++)
        if (seats[s].used && seats[s].connected && (best < 0 || seats[s].join_no < seats[best].join_no)) best = s;
    return best;
}

static void send_phase(void)
{
    phase_msg_t m;
    memset(&m, 0, sizeof m);
    int64_t now = now_ms();
    m.phase = (uint8_t)phase;
    m.round = phase == PH_LOBBY ? 0 : (uint8_t)(chase_on ? opt.n_rounds : round_no + 1);
    m.n_rounds = (uint8_t)opt.n_rounds;
    m.ms_left = deadline > now ? (uint32_t)(deadline - now) : 0;
    if (phase == PH_PLAY) m.ms_left = (uint32_t)((st.info.n_ticks - st.ticks_sent) * TICK_MS);
    if (phase == PH_BOSS) m.ms_left = (uint32_t)((boss.cfg.ticks - boss.tick) * TICK_MS);
    m.host = (int8_t)host_seat();
    if (pz.state && phase != pz.phase) pz.state = 0;    /* 단계가 바뀌었다(로비로, 관리 명령): 정지는 풀린다 */
    atomic_store(&pub_phase, phase);
    m.fly_score = fly_score;
    for (int s = 0; s < PROTO_SEATS; s++) {
        m.seated[s] = (uint8_t)(seats[s].used && seats[s].connected);
        if (m.seated[s]) m.n_seats++;
        m.pane_of[s] = (int8_t)(seats[s].used ? seats[s].pane : -1);
        /* 규칙 설명에서는 "다 읽었다(스페이스, 봇은 처음부터)"를 싣는다. 로비에서는 준비 */
        m.ready[s] = (uint8_t)(phase == PH_CARD ? (seats[s].used && seats[s].pane >= 0 && (seats[s].skip || seats[s].bot))
                                                : seats[s].ready);
        m.lives[s] = (uint8_t)(seats[s].lives < 0 ? 0 : seats[s].lives);
        if (chase_on && chase_hp[s] > 0) m.lives[s] = (uint8_t)chase_hp[s];   /* 1페이즈에서는 3D 싸움에 들고 갈 체력 */
        m.passed[s] = (uint8_t)seats[s].passed;
        m.revived[s] = (uint8_t)seats[s].revived;
        m.score[s] = seats[s].score;
        m.total[s] = seats[s].total;
        m.bonus[s] = seats[s].bonus;
        m.bonus_flags[s] = (uint8_t)seats[s].bonus_flags;
        if (!chase_on) {                             /* 보스전 1페이즈의 판정에는 연승과 콤보를 싣지 않는다(보너스가 없다) */
            m.streak[s] = (uint8_t)(seats[s].streak > 255 ? 255 : seats[s].streak);
            m.max_combo[s] = (uint8_t)(seats[s].combo.max_combo > 255 ? 255 : seats[s].combo.max_combo);
        }
        if (seats[s].used) memcpy(m.name[s], seats[s].name, PROTO_NAME_LEN);
    }
    atomic_store(&pub_seats, m.n_seats);
    memcpy(m.title, st.info.title, sizeof m.title);
    memcpy(m.rule, st.info.rule, sizeof m.rule);
    memcpy(m.controls, st.info.controls, sizeof m.controls);
    memcpy(m.verb, st.info.verb, sizeof m.verb);
    m.flags = (uint8_t)(st.info.flags & 0x3fu);        /* INFO_SCORE_AT_END: 진행 화면이 마지막 10초의 1.2배를 알리지 않는다 */
    if (chase_on) m.flags |= PHASE_F_CHASE;            /* 보스전 1페이즈: 갈림길, 규칙 카드의 머리말, 판정의 다음 갈 곳 */
    if (opt.boss_sec == 0) m.flags |= PHASE_F_NO_BOSS; /* 보스전이 없는 판: 판정 화면이 보스전을 말하지 않는다 */
    for (int i = 0; i < MAX_CONN; i++) {
        if (!members[i].in) continue;
        m.me = (int8_t)members[i].seat;
        m.pause = (uint8_t)(pz.state | (pz.state == 0 && pause_allowed(members[i].seat) ? PAUSE_CAN : 0));
        conn_post(i, members[i].gen, MSG_PHASE, 0, &m, sizeof m, 0);
    }
}

/* ---- 역대 순위 ---------------------------------------------------------------- */
static const char *ranking_path = RANKING_PATH;
static top_msg_t top_now;                    /* 마지막으로 읽은 역대 순위 */
static int top_loaded;

/* 역대 순위를 보낸다. to가 음수이면 모두에게 보낸다.
 * 파일은 첫 접속 때와 판이 끝날 때만 읽는다. 게임 도중에 들어온 사람 때문에 파일을 읽지는 않는다. */
static void send_top(int to)
{
    if (!top_loaded && toplist_load(&top_now, ranking_path, NULL, 0) != 0)
        fprintf(stderr, "서버: 랭킹 파일 %s 을 읽지 못했습니다\n", ranking_path);
    top_loaded = 1;
    for (int i = 0; i < MAX_CONN; i++)
        if (members[i].in && (to < 0 || i == to)) conn_post(i, members[i].gen, MSG_TOP, 0, &top_now, sizeof top_now, 0);
}

/* 한 판이 끝났다. 자리에 앉았던 사람의 누적 점수를 파일에 붙이고 새 순위를 모두에게 보낸다.
 * 봇(client --bot)의 기록은 역대 랭킹에 적지 않는다. 데모를 여러 번 하면 역대 순위가 봇으로 찬다 */
static void save_ranking(void)
{
    rank_rec_t recs[PROTO_SEATS];
    int n = 0;
    int64_t when = (int64_t)time(NULL);
    for (int s = 0; s < PROTO_SEATS; s++) {
        if (!seats[s].used || seats[s].bot) continue;
        memcpy(recs[n].name, seats[s].name, PROTO_NAME_LEN);
        recs[n].score = seats[s].total;
        recs[n].when = when;
        n++;
    }
    if (ranking_append(ranking_path, recs, n) != 0)
        fprintf(stderr, "서버: 랭킹 파일 %s 에 쓰지 못했습니다\n", ranking_path);
    if (toplist_load(&top_now, ranking_path, recs, n) != 0)  /* 읽지 못하면 전에 읽은 순위를 그대로 보낸다 */
        fprintf(stderr, "서버: 랭킹 파일 %s 을 읽지 못했습니다\n", ranking_path);
    top_loaded = 1;
    send_top(-1);
    memset(top_now.fresh, 0, sizeof top_now.fresh);      /* 나중에 들어오는 사람에게는 새 기록 표시 없이 보낸다 */
}

/* 빈 자리를 접속한 순서대로 채운다. 로비에서만 부른다. */
static void fill_seats(void)
{
    for (int s = 0; s < PROTO_SEATS; s++) {
        if (seats[s].used) continue;
        int pick = -1;
        for (int i = 0; i < MAX_CONN; i++)
            if (members[i].in && members[i].seat < 0 && (pick < 0 || members[i].join_no < members[pick].join_no)) pick = i;
        if (pick < 0) return;
        memset(&seats[s], 0, sizeof seats[s]);
        seats[s].used = seats[s].connected = 1;
        seats[s].conn = pick;
        seats[s].gen = members[pick].gen;
        seats[s].join_no = members[pick].join_no;
        seats[s].token = members[pick].token;
        seats[s].bot = members[pick].bot;
        seats[s].pane = -1;
        memcpy(seats[s].name, members[pick].name, PROTO_NAME_LEN);
        members[pick].seat = s;
    }
}

static void to_lobby(void)
{
    stage_kill();
    if (opt.once && game_over) exit(0);
    memset(&st.info, 0, sizeof st.info);
    chase_on = ot.on = 0;
    pz.state = 0;
    phase = PH_LOBBY;
    deadline = 0;
    for (int s = 0; s < PROTO_SEATS; s++) {
        if (seats[s].used && !seats[s].connected) seats[s].used = 0;       /* 나간 사람의 자리를 비운다 */
        seats[s].away_until = 0;
        seats[s].ready = 0;
        seats[s].pane = -1;
        clear_round(&seats[s]);
    }
    fill_seats();
    send_phase();
}

/* 판이 끝났다. 랭킹으로 간다. */
static int rank_gate;            /* 1이면 이번 랭킹 앞에 "보스전 실패" 갈림길이 붙는다(GATE_MS만큼 랭킹을 늘린다) */

/* 숨은 보너스(core/awards.h): 판 내내 센 기록으로 상을 정해 누적 점수에 더한다. 랭킹 파일에 적기 전에 한다(적는 점수에
 * 상이 들어간다). 받을 수 있는 사람은 지금 앉아 있고 접속해 있는 참가자다 */
static void give_awards(void)
{
    award_stats_t stv[PROTO_SEATS];
    memset(&aw_msg, 0, sizeof aw_msg);
    for (int s = 0; s < PROTO_SEATS; s++) {
        stv[s] = seats[s].aw;
        stv[s].in = seats[s].used && seats[s].connected;
        aw_msg.before[s] = seats[s].total;
    }
    awards_t r = awards_decide(stv, PROTO_SEATS);
    aw_msg.n = (uint8_t)r.n;
    for (int k = 0; k < r.n; k++) {
        char who[PROTO_SEATS * (PROTO_NAME_LEN + 2) + 1] = "";
        aw_msg.award[k].kind = (uint8_t)r.a[k].kind;
        aw_msg.award[k].winners = (uint8_t)r.a[k].winners;
        aw_msg.award[k].points = (uint8_t)r.a[k].points;
        aw_msg.award[k].stat = (uint8_t)(r.a[k].stat > 255 ? 255 : r.a[k].stat);
        for (int s = 0; s < PROTO_SEATS; s++)
            if ((r.a[k].winners >> s) & 1)
                snprintf(who + strlen(who), sizeof who - strlen(who), "%s%.*s", who[0] ? ", " : "", PROTO_NAME_LEN, seats[s].name);
        fprintf(stderr, "서버: 숨은 보너스 %s(%d) %s +%d\n", award_name(r.a[k].kind), r.a[k].stat, who, r.a[k].points);
    }
    for (int s = 0; s < PROTO_SEATS; s++) seats[s].total += r.bonus[s];
}

static void finish_game(void)
{
    stage_kill();
    ot.on = 0;
    game_over = 1;
    give_awards();
    save_ranking();
    log_rusage();
    phase = PH_RANK;
    /* 랭킹 앞에 갈림길("보스전 실패")과 숨은 보너스의 공개가 붙으면 그만큼 늘린다 */
    deadline = now_ms() + opt.rank_ms + (rank_gate && !opt.fast ? GATE_MS : 0) + (opt.fast ? 0 : awards_reveal_ms(aw_msg.n));
    rank_gate = 0;
    for (int i = 0; i < MAX_CONN; i++)               /* 랭킹의 단계 메시지보다 먼저 간다(접속마다 보내는 차례가 지켜진다) */
        if (members[i].in) conn_post(i, members[i].gen, MSG_AWARDS, 0, &aw_msg, sizeof aw_msg, 0);
    send_phase();
}

/* 스테이지가 결과 없이 죽거나 멈췄다. 그 라운드는 무효로 하고 다른 스테이지로 다시 한다. */
static void stage_failed(const char *why)
{
    if (ot.on) {                                 /* 연장전의 스테이지가 고장 났다. 비긴 그대로(사람이 이긴다) 판정한다 */
        fprintf(stderr, "서버: 연장전 스테이지가 %s. 비긴 그대로 판정합니다\n", why);
        ot_abort();
        return;
    }
    if (chase_on) {                              /* 보스전 1페이즈(추격)의 스테이지가 고장 났다. 체력을 깎지 않고 3D 싸움으로 간다 */
        fprintf(stderr, "서버: 보스전 1페이즈 스테이지가 %s. 체력을 깎지 않고 3D 싸움으로 갑니다\n", why);
        stage_kill();
        chase_abort();
        return;
    }
    fprintf(stderr, "서버: 스테이지가 %s. 이 라운드는 무효입니다\n", why);
    stage_kill();
    if (++void_count > 3) finish_game();
    else start_round();
}

/* ---- 규칙 설명(PH_CARD) ----
 * 정해진 시간이 지나면 넘어가던 것을, 이번 판에 뛰는 사람이 모두 스페이스를 눌러야 넘어가게 했다(다 읽기 전에 시작해
 * 버리지 않게). 봇은 처음부터 누른 것으로 친다. 사람이 아무도 없거나 검사용 빠른 모드(--fast)면 전처럼 opt.card_ms가
 * 지나면 넘어간다. 자리를 비운 사람 때문에 멈추지 않게 CARD_WAIT_MS가 지나면 넘어간다. 앞 판에서 누르던 스페이스가
 * 그대로 들어오지 않게 처음 CARD_MIN_MS 동안 누른 것은 세지 않는다.
 * 보스전 1페이즈의 규칙 설명은 클라이언트가 그 앞에 갈림길("보스전 진출!", GATE_MS)을 먼저 띄운다. 그동안은 카드가 뜬 것으로
 * 치지 않는다(start_card의 lead_ms) */
#define CARD_WAIT_MS  60000
#define CARD_MIN_MS   800
static int64_t card_at;                      /* 규칙 설명이 뜬 때(앞에 갈림길이 있으면 그것이 끝난 때) */
static int card_hold;                        /* 모두 눌러도 CARD_HOLD_MS까지는 둔다(include/card_time.h: 돌림판이 멈추는 것을 본다) */

static int card_done(int s)                  /* 이 자리는 넘어가도 된다고 했다(눌렀거나, 봇이거나, 이번 판에 안 뛴다) */
{
    return !seats[s].used || !seats[s].connected || seats[s].pane < 0 || seats[s].bot || seats[s].skip;
}

/* lead_ms: 카드 앞에 클라이언트가 띄우는 것(갈림길)의 길이. 그만큼 늦게 뜬 것으로 친다 */
static void start_card(int lead_ms)
{
    int humans = 0;
    for (int s = 0; s < PROTO_SEATS; s++) {
        seats[s].skip = 0;
        humans += seats[s].used && seats[s].connected && seats[s].pane >= 0 && !seats[s].bot;
    }
    phase = PH_CARD;
    card_at = now_ms() + lead_ms;
    deadline = card_at + (humans > 0 && !opt.fast ? CARD_WAIT_MS : opt.card_ms);
    card_hold = humans > 0 && !opt.fast && !chase_on;
    send_phase();
}

/* 모두 눌렀으면 바로 넘어간다. 누가 누르거나 나갈 때 부른다. 카드가 아직 뜨지 않았으면(갈림길) 뜰 때까지는 둔다 */
static void card_check(void)
{
    if (phase != PH_CARD) return;
    for (int s = 0; s < PROTO_SEATS; s++) if (!card_done(s)) return;
    int64_t now = now_ms(), at = card_at + (card_hold ? CARD_HOLD_MS : 0);
    deadline = now > at ? now : at;
}

/* 이번 라운드의 스테이지 이름. 연장전도 같은 스테이지를 띄운다 */
static const char *round_stage(void)
{
    return opt.order[(round_no + void_count) % opt.n_order];
}

/* 꼴찌 역전 찬스(core/chance.h): 라운드를 시작할 때 누적 점수로 고른다. 클라이언트는 이 라운드의 규칙 카드가 뜰 때 받은
 * 단계 메시지(앉은 자리 = 자리에 있고 접속해 있다, 칸, 누적 점수)로 같은 사람을 고른다 */
static int chance_s = -1;
static void chance_choose(void)
{
    int in[PROTO_SEATS], tot[PROTO_SEATS];
    for (int s = 0; s < PROTO_SEATS; s++) {
        in[s] = seats[s].used && seats[s].connected && seats[s].pane >= 0;
        tot[s] = seats[s].total;
    }
    chance_s = chance_pick(PROTO_SEATS, in, tot, round_no + 1 == opt.n_rounds);
    if (chance_s >= 0) fprintf(stderr, "서버: 역전 찬스 %s 님 (누적 %d)\n", seats[chance_s].name, seats[chance_s].total);
}

/* 판정 때 찬스를 받은 사람이 이겼으면 누적 점수에 더한다. 그 판의 점수와 승패는 그대로다 */
static void chance_award(int s)
{
    int b = seats[s].connected ? chance_bonus(s, chance_s, seats[s].passed) : 0;
    if (b <= 0) return;
    seats[s].bonus += b;
    seats[s].bonus_flags |= BONUS_F_CHANCE;
    seats[s].total += b;
    fprintf(stderr, "서버: %s 님 역전 찬스 +%d, 누적 %d\n", seats[s].name, b, seats[s].total);
}

static void start_round(void)
{
    int n = 0;
    /* 자리에 있는 사람은 모두 뛴다. 기회를 다 잃은 사람도 뛴다(부활전: 이기면 기회 1개로 돌아온다, enter_verdict) */
    for (int s = 0; s < PROTO_SEATS; s++) {
        clear_round(&seats[s]);
        seats[s].pane = present(s) ? n++ : -1;
    }
    if (n == 0) { finish_game(); return; }
    chance_choose();
    ot.on = 0;
    if (stage_spawn(round_stage(), game_seed + (uint32_t)round_no * 7919u + (uint32_t)void_count, n) != 0) {
        stage_failed("뜨지 않았습니다");
        return;
    }
    fly_score = 0;
    start_card(0);
}

static int skip_to_boss;                     /* 이번 판은 미니게임 없이 바로 보스전으로 간다(방장의 B) */
static void start_boss(void);

/* 미니게임 도중에 남은 라운드를 건너뛰고 보스전으로 간다(방장의 B, 관리 명령 boss. 시험과 시연용).
 * 기회가 남은 사람이 없으면 보스전에 들어갈 사람이 없어 판이 랭킹으로 끝나 버리므로, 그때는 자리에 있는
 * 모두에게 기회를 하나씩 주고 들여보낸다 */
static void jump_to_boss(void)
{
    int alive = 0;
    for (int s = 0; s < PROTO_SEATS; s++)
        if (present(s) && seats[s].lives > 0) alive++;
    for (int s = 0; alive == 0 && s < PROTO_SEATS; s++)
        if (present(s)) seats[s].lives = 1;
    round_no = opt.n_rounds;
    start_boss();
}

static void start_game(void)
{
    game_seed = opt.seed ? opt.seed : (uint32_t)now_ms();
    round_no = void_count = 0;
    for (int s = 0; s < PROTO_SEATS; s++) {
        seats[s].lives = opt.lives;
        seats[s].total = seats[s].streak = 0;
        seats[s].aw = (award_stats_t){ 0 };
    }
    /* 스테이지 순서를 섞는다 */
    stage_rng_t r;
    stage_rng_seed(&r, game_seed);
    for (int i = opt.n_order - 1; i > 0; i--) {
        int j = stage_rng_range(&r, 0, i);
        char tmp[32];
        memcpy(tmp, opt.order[i], 32);
        memcpy(opt.order[i], opt.order[j], 32);
        memcpy(opt.order[j], tmp, 32);
    }
    if (skip_to_boss) {
        skip_to_boss = 0;
        round_no = opt.n_rounds;
        start_boss();
        return;
    }
    start_round();
}

/* 보너스: 판정 때 누적 점수에만 더한다(규칙과 값은 core/combo.h). 이번 라운드 점수와 승패는 그대로다.
 * 연승은 미니게임 라운드를 이긴 수를 센다. 지면 0이 된다. 보스전 1페이즈의 판정에서는 부르지 않는다(연승도 세지 않는다).
 * 나간 사람(접속이 끊긴 사람)과, 그 라운드의 화면을 하나도 받지 못한 자리(combo.have가 0)에는 주지 않는다 */
static void award_bonus(int s)
{
    seat_t *p = &seats[s];
    p->streak = p->passed ? p->streak + 1 : 0;
    if (!p->connected) return;
    combo_bonus_t b = (st.info.flags & INFO_SCORE_BY_TIME) ? combo_bonus_by_time(p->combo.have, p->passed, p->streak)
                                                          : combo_bonus(&p->combo, p->passed, p->streak);
    if (b.amount <= 0) return;
    p->bonus = b.amount;
    p->bonus_flags = b.flags;
    p->total += b.amount;
    char why[96];
    int n = 0;
    why[0] = '\0';
    if (b.comeback) n += snprintf(why + n, sizeof why - (size_t)n, "%s역전승 +%d", n ? ", " : "", b.comeback);
    if (b.perfect) n += snprintf(why + n, sizeof why - (size_t)n, "%s퍼펙트 +%d", n ? ", " : "", b.perfect);
    if (b.fever) n += snprintf(why + n, sizeof why - (size_t)n, "%s피버 x%d +%d", n ? ", " : "", p->combo.max_combo, b.fever);
    if (b.streak) snprintf(why + n, sizeof why - (size_t)n, "%s%d연승 +%d", n ? ", " : "", p->streak, b.streak);
    fprintf(stderr, "서버: %s 님 보너스 +%d (%s), 누적 %d\n", p->name, b.amount, why, p->total);
}

/* 판정. 라운드의 결과(rd)로 승패와 기회, 누적 점수, 보너스를 정한다. 미니게임 라운드이면 숨은 보너스의 기록도 남긴다.
 * 보스전 1페이즈(추격)의 판정이면 기회 대신 3D 싸움에 들고 갈 체력(chase_hp)을 정한다 */
static void enter_verdict(void)
{
    for (int s = 0; s < PROTO_SEATS; s++) {
        int before = seats[s].total;
        seats[s].bonus = seats[s].bonus_flags = 0;
        if (!seats[s].used || seats[s].pane < 0) {
            if (!chase_on) {
                seats[s].streak = 0;                         /* 이번 라운드를 뛰지 않았다. 연승이 끊긴다 */
                award_snap(&seats[s].aw, before, before);
            }
            continue;
        }
        seats[s].score = rd.score[s];
        /* 높으면 이긴 것이다. 같으면 연장전에서 지지 않은 것이 이긴 것이다(연장전을 하지 않았으면 사람이 이긴다).
         * 도중에 나간 사람은 진 것으로 한다 */
        seats[s].passed = seats[s].connected && (rd.score[s] > rd.fly || (rd.score[s] == rd.fly && rd.ot[s] != OT_LOST));
        if (chase_on) {
            /* 보스전 1페이즈: 진 사람은 초파리에게 물렸다. 탈락하지 않고 체력이 하나 깎인 채로(최소 1) 3D 싸움에 간다.
             * 미니게임의 기회와 부활은 건드리지 않는다 */
            seats[s].revived = 0;
            int bitten_hp = BOSS_START_HP - 1;
            chase_hp[s] = seats[s].passed ? BOSS_START_HP : (bitten_hp < 1 ? 1 : bitten_hp);
            fprintf(stderr, "서버: 보스전 1페이즈 %s 님 %s (3D 싸움 체력 %d)\n", seats[s].name,
                    seats[s].passed ? "안 물림" : "물림", chase_hp[s]);
        } else {
            /* 기회가 0인 사람(부활전)은 이기면 기회 1개로 돌아오고 지면 0 그대로다 */
            seats[s].revived = seats[s].lives <= 0 && seats[s].passed;
            if (seats[s].revived) seats[s].lives = 1;
            else if (!seats[s].passed && seats[s].lives > 0) seats[s].lives--;
        }
        /* 추격의 점수는 누적에 더하지 않는다. 추격의 결과는 3D 싸움의 체력(물렸는가)에만 쓴다. 판정 화면에는 그 판의 점수로
         * 그대로 보낸다. 도중에 나간 사람(판정 때 접속해 있지 않음)은 진 것이고, 나간 뒤에도 스테이지가 그 칸을 돌려 쌓인
         * 점수도 누적에 더하지 않는다 */
        if (!chase_on && seats[s].connected) seats[s].total += seats[s].score;
        if (!chase_on) {
            award_bonus(s);
            chance_award(s);
            award_snap(&seats[s].aw, before, seats[s].total);
            award_note_round(&seats[s].aw, seats[s].connected, seats[s].combo.max_combo, seats[s].passed,
                             seats[s].score, rd.fly);
        }
    }
    fly_score = rd.fly;
    stage_close();                               /* 스테이지는 스스로 끝난다. 거두는 것은 SIGCHLD에서 */
    phase = PH_VERDICT;
    deadline = now_ms() + opt.verdict_ms;
    send_phase();
}

/* ---- 보스전 ------------------------------------------------------------------ */
/* 마지막 라운드 뒤(또는 방장의 B)에 기회가 남은 참가자들(3명까지)이 두 단계로 초파리와 싸운다.
 *   1페이즈 초파리 추격: 스테이지 stages/run을 한 판(boss/config.ini의 chase_ticks, 30초) 돌린다. 갈림길("보스전 진출!"),
 *     규칙 설명, READY GO, 판정까지 미니게임 한 라운드와 같은 길로 간다. 물린 사람(판정에서 진 사람)은 탈락하지 않고
 *     체력이 하나 깎인 채로(최소 1) 2페이즈에 들어간다. 모두 물려도 2페이즈는 한다.
 *   2페이즈 3D 싸움: 계산은 boss/boss.c가 하고, 여기서는 틱마다 자극을 뇌에 넣고 반응을 받아 한 틱을 진행한 뒤 상태를
 *     모두에게 보낸다. 초파리의 체력을 0으로 만들면 참가자가 이기고, 모두 쓰러지거나 시간이 다 되면 초파리가 이긴다.
 * 추격의 스테이지를 띄우지 못하거나 도중에 고장 나면 체력을 깎지 않고 바로 3D 싸움으로 간다(chase_abort).
 * 뇌는 스테이지와 같은 창구(brain/brain_api.c)로 쓴다. 뇌 프로세스가 떠 있으면 공유 메모리로, 없으면(--brain-inproc)
 * 서버 안에서 계산한다.
 * 참가자 번호는 자리의 pane에 둔다(미니게임의 칸 번호와 같은 자리다). 추격의 칸 번호도 같은 것을 쓴다. */
static brain_mode_t boss_brain = BRAIN_FAKE_FAST;        /* 뇌 프로세스가 없을 때 서버 안에서 쓸 모델 */
static boss_cfg_t boss_cfg;                              /* 이번 보스전의 수치(boss/config.ini에 옵션을 덧씌운 것) */
static int chase_shown;                                  /* 이번 보스전에서 1페이즈의 규칙 설명을 띄웠다. 클라이언트는 그 앞에
                                                            갈림길을 보였으므로 3D 싸움 앞에는 다시 두지 않는다 */
static const char *chase_stage = "run";                  /* 1페이즈의 스테이지. 검사용 --chase-stage=이름으로 바꾼다
                                                            (tests/fail_peer.c의 가짜 스테이지 t_bite, t_biteall) */

static void finish_game(void);

static void finish_boss(void)
{
    int win = boss.outcome == BOSS_PLAYERS_WIN;
    for (int s = 0; s < PROTO_SEATS; s++) {
        int p = seats[s].pane;
        if (!seats[s].used || p < 0) continue;
        /* 점수: 초파리에게 준 피해. 이겼고 끝까지 살아 있었으면 BOSS_WIN_BONUS를 더한다. 초파리를 쓰러뜨린 마지막 일격의
         * 주인은 막타 점수(boss.h의 BOSS_LAST_BONUS)를 더 받는다 */
        seats[s].passed = win && boss.p[p].alive && seats[s].connected;
        int last = p < BOSS_PLAYERS ? boss_last_bonus(&boss, p) : 0;
        seats[s].score = boss.dmg_dealt[p] + (seats[s].passed ? BOSS_WIN_BONUS : 0) + last;
        seats[s].total += seats[s].score;
        if (last) fprintf(stderr, "서버: %s 님 보스전 막타 +%d, 누적 %d\n", seats[s].name, last, seats[s].total);
    }
    fly_score = boss.fly.hp;
    fprintf(stderr, "서버: 보스전 끝 (%s, %d틱, 초파리 체력 %d/%d)\n", win ? "참가자 승" : "초파리 승",
            boss.tick, boss.fly.hp, boss.fly.hp_max);
    finish_game();
}

/* 지금의 보스전 상태를 접속한 모두에게 보낸다. 상태 뒤에 이번 틱의 뇌(넣은 자극 stim, 나온 반응 rate, 진짜 뇌이면
 * 뇌 지도)를 붙인다. 클라이언트는 그것으로 미니게임 때와 같은 뇌 표시를 보스전 화면에 그린다.
 * 아직 틱을 돌리지 않았으면 stim과 rate가 NULL이고 뇌 값은 0으로 간다.
 * 한 메시지에 같이 싣는 까닭: 이 메시지는 "최신 것만" 보내는 칸에 두는데(conn_post의 latest) 그 칸은 접속마다
 * 하나라서, 따로 보내면 뒤에 맡긴 것이 앞의 것을 밀어낸다 */
static void boss_send(const float *stim, const float *rate)
{
    /* 뇌 지도는 줄여 담아도 원래의 2배를 넘지 않는다 */
    static uint8_t buf[sizeof(boss_snap_t) + sizeof(boss_brain_msg_t) + 4 + 2 * FRAME_MAP_CELLS * 3];
    boss_snap_t snap;
    boss_brain_msg_t head;
    uint8_t flags = 0;
    boss_snapshot(&boss, &snap);
    memcpy(buf, &snap, sizeof snap);
    memset(&head, 0, sizeof head);
    for (int g = 0; stim && rate && g < BRAIN_GROUP_COUNT && g < PROTO_GROUPS; g++) {
        float s = stim[g] < 0.0f ? 0.0f : (stim[g] > 1.0f ? 1.0f : stim[g]);
        float r = rate[g] < 0.0f ? 0.0f : (rate[g] > 1.0f ? 1.0f : rate[g]);
        head.stim[g] = (uint8_t)(s * 255.0f);
        head.rate[g] = (uint8_t)(r * 255.0f);
    }
    float t = boss.cfg.takeoff_level < 0.0f ? 0.0f : (boss.cfg.takeoff_level > 1.0f ? 1.0f : boss.cfg.takeoff_level);
    head.takeoff = (uint8_t)(t * 255.0f);
    size_t len = boss_brain_pack(buf + sizeof snap, sizeof buf - sizeof snap, &head, stim ? brain_host_map() : NULL, &flags);
    if (len == 0) flags = 0;                         /* 뇌 부분을 만들지 못했으면 상태만 보낸다 */
    for (int i = 0; i < MAX_CONN; i++)
        if (members[i].in) conn_post(i, members[i].gen, MSG_BOSS, flags, buf, (uint32_t)(sizeof snap + len), 1);
}

/* 2페이즈(3D 싸움)를 시작한다. 보스전에 든 자리(pane이 있는 자리) 가운데 아직 자리에 있는 사람이 chase_hp의 체력으로
 * 들어간다(1페이즈를 하지 않았거나 고장 났으면 모두 BOSS_START_HP). 1페이즈 도중에 나가 돌아오지 않은 사람은 빠진다 */
static void start_fight(void)
{
    int n = 0, lives[BOSS_PLAYERS];
    char hp_txt[48] = "";
    stage_kill();
    chase_on = 0;
    for (int s = 0; s < PROTO_SEATS; s++) {
        int in = seats[s].used && seats[s].pane >= 0 && present(s) && n < BOSS_PLAYERS;
        clear_round(&seats[s]);
        seats[s].pane = -1;
        if (!in) continue;
        seats[s].pane = n;
        lives[n] = chase_hp[s] > 0 ? chase_hp[s] : BOSS_START_HP;
        snprintf(hp_txt + strlen(hp_txt), sizeof hp_txt - strlen(hp_txt), "%s%d", n ? "," : "", lives[n]);
        n++;
    }
    if (n == 0) { finish_game(); return; }
    boss_over = 0;
    boss_init(&boss, &boss_cfg, game_seed ^ 0xB055u, n, lives);
    brain_host_wander(boss_cfg.brain_wander);
    brain_host_reset(game_seed, boss_brain);
    memset(&st.info, 0, sizeof st.info);
    snprintf(st.info.title, sizeof st.info.title, "보스전");
    fly_score = boss.fly.hp;
    static const char *const arena_name[BOSS_ARENAS] = { "IT대학 강의실", "일청담 광장", "밤의 실습실" };
    fprintf(stderr, "서버: 보스전 2페이즈(3D 싸움) 시작 (참가자 %d명, %d틱, 초파리 체력 %d, 맵 %d %s, 참가자 체력 %s)\n",
            n, boss_cfg.ticks, boss.fly.hp, boss.arena, arena_name[boss.arena], hp_txt);
    phase = PH_BOSS;
    /* 첫 틱을 BOSS_INTRO_MS 뒤로 미룬다. 그 전에 처음 상태(tick 0, 맵 번호가 들었다)를 보내 두면 클라이언트가 맵 뽑기,
     * 등장 컷, 키 안내를 차례로 띄운다. 1페이즈의 규칙 설명을 띄우지 않았으면(추격이 없거나 띄우지 못했다) 갈림길("보스전 진출!", GATE_MS)이 그 앞에 온다 */
    deadline = now_ms() + (opt.fast ? 100 : (chase_shown ? 0 : GATE_MS) + BOSS_INTRO_MS);
    send_phase();
    boss_send(NULL, NULL);
}

/* 1페이즈(초파리 추격)를 시작한다. 보스전에 든 사람의 칸 번호(pane)를 그대로 스테이지의 칸으로 쓴다. 띄우지 못하면 바로 3D 싸움 */
static void start_chase(void)
{
    int n = 0;
    for (int s = 0; s < PROTO_SEATS; s++) n += seats[s].used && seats[s].pane >= 0;
    spawn_ticks = boss_cfg.chase_ticks;
    if (stage_spawn(chase_stage, game_seed ^ 0x2F1Eu, n) != 0) {
        fprintf(stderr, "서버: 보스전 1페이즈 스테이지(stage_%s)를 띄우지 못했습니다. 체력을 깎지 않고 3D 싸움으로 갑니다\n",
                chase_stage);
        spawn_ticks = 0;
        start_fight();
        return;
    }
    fprintf(stderr, "서버: 보스전 1페이즈(초파리 추격) 시작 (참가자 %d명, %d틱)\n", n,
            opt.ticks > 0 ? opt.ticks : boss_cfg.chase_ticks);
    chase_on = chase_shown = 1;
    fly_score = 0;
    for (int s = 0; s < PROTO_SEATS; s++)
        combo_reset(&seats[s].combo);                    /* 추격에는 보너스가 없다. 지난 라운드의 콤보만 지워 둔다 */
    start_card(opt.fast ? 0 : GATE_MS);                  /* 클라이언트가 카드 앞에 갈림길을 띄운다 */
}

/* 1페이즈의 스테이지가 고장 났다(stage_failed). 판정 없이, 체력을 깎지 않고 3D 싸움으로 간다 */
static void chase_abort(void)
{
    for (int s = 0; s < PROTO_SEATS; s++) if (chase_hp[s] > 0) chase_hp[s] = BOSS_START_HP;
    start_fight();
}

/* 보스전을 시작한다. 기회가 남은 사람(3명까지)에게 참가자 번호를 매기고 1페이즈로 간다. 추격이 없으면(chase_ticks가 0)
 * 바로 2페이즈로 간다 */
static void start_boss(void)
{
    int n = 0;
    stage_kill();
    ot.on = 0;                                       /* 연장전 도중에 방장이 B를 눌렀다 */
    chase_on = chase_shown = 0;
    boss_cfg_load(&boss_cfg, "boss/config.ini");
    if (opt.boss_sec > 0) boss_cfg.ticks = opt.boss_sec * 20;
    if (opt.chase_sec >= 0) boss_cfg.chase_ticks = opt.chase_sec * 20;
    for (int s = 0; s < PROTO_SEATS; s++) {
        clear_round(&seats[s]);
        seats[s].pane = -1;
        chase_hp[s] = 0;
        if (present(s) && seats[s].lives > 0 && n < BOSS_PLAYERS) {
            seats[s].pane = n++;
            /* 남은 기회를 그대로 체력으로 주면 한두 판 진 사람들로는 이길 수 없었다(봇으로 3명이 2개씩일 때 승률 2.5%,
             * 3개씩일 때 55%). 그래서 기회는 누가 보스전에 가는지만 정하고 체력은 모두 같게 준다. 추격에서 물리면 하나 준다 */
            chase_hp[s] = BOSS_START_HP;
        }
    }
    if (n == 0) { finish_game(); return; }
    fprintf(stderr, "서버: 보스전 시작 (참가자 %d명, %s)\n", n,
            boss_cfg.chase_ticks > 0 ? "1페이즈 초파리 추격부터" : "추격 없이 3D 싸움");
    if (boss_cfg.chase_ticks > 0) start_chase();
    else start_fight();
}

/* 3D 싸움의 한 틱 */
static void boss_step(void)
{
    float stim[BRAIN_GROUP_COUNT], rate[BRAIN_GROUP_COUNT];
    brain_host_begin_tick();
    boss_stimulus(&boss, stim);
    for (int g = 0; g < BRAIN_GROUP_COUNT; g++) if (stim[g] > 0.0f) brain_stimulate((brain_group_t)g, stim[g]);
    for (int g = 0; g < BRAIN_GROUP_COUNT; g++) rate[g] = brain_rate((brain_group_t)g);
    brain_host_end_tick();
    boss_tick(&boss, rate);
    boss_send(stim, rate);
    /* 승패가 났으면 여기서 멈춘다. 방금 보낸 상태에 결과가 들어 있어서 클라이언트가 그것을 그린다(결정타면 그 장면을
     * BOSS_FINISH_MS 동안 멈춰 보여 준 뒤에 결과를 띄운다). 점수를 매기고 랭킹으로 넘어가는 일(finish_boss)은 그 뒤에 한다 */
    if (boss.outcome != BOSS_GOING) boss_over = 1;
}

/* ---- 남은 시간 넘기기 -----------------------------------------------------------
 * 스테이지 안에서 탈락했거나 일찍 끝낸 사람은 판이 끝날 때까지 할 일이 없다. 스테이지 실행기가 참가자마다 뛰는 중인지와
 * 넘기기(스페이스)를 눌렀는지를 화면 메시지의 state에 적어 보낸다(core/stage_host.c). 여기서는 그것만 본다: 접속해 있는
 * 사람 참가자가 모두 뛰는 중이 아니면 남은 틱을 FAST_TICK_MS 간격으로 빠르게 보낸다.
 *  - 모두 더 할 일이 없으면(STAGE_DONE: 완주, 보트가 잡힘, 물림) 바로 빨리 감는다. 누를 것이 없다.
 *  - 되살아날 수 있는 사람(STAGE_DOWN)이 있으면 AUTO_SKIP_TICKS(3초)를 기다린다. 그 안에 누가 되살아나면 없던 일이
 *    되고, 그 사람들이 모두 넘기기를 누르면 기다리지 않고 바로 빨리 감는다.
 *  - 틱을 건너뛰지 않는다. 스테이지는 n_ticks번을 다 돌고 결과도 평소처럼 보낸다. 초파리는 끝까지 계산되므로
 *    점수는 기다렸을 때와 같다.
 *  - 봇(client --bot)과 접속이 끊긴 사람은 세지 않는다. 한 사람이라도 아직 뛰고 있으면 넘기지 않는다.
 *  - 한 번 빨리 감기 시작하면 그 판이 끝날 때까지다. 그동안의 입력은 버린다(되살아나 5배속으로 뛰게 되지 않게). */
static void skip_check(const frame_head_t *fh)
{
    int humans = 0, thinking = 0;
    st.auto_secs = 0;
    if (phase != PH_PLAY || st.fast) return;
    for (int s = 0; s < PROTO_SEATS; s++) {
        if (!seats[s].used || !seats[s].connected || seats[s].bot) continue;
        if (seats[s].pane < 0 || seats[s].pane >= fh->n_panes || seats[s].pane >= PROTO_PANES) continue;
        uint8_t v = fh->state[seats[s].pane];
        if ((v & FRAME_STATE_MASK) == STAGE_PLAYING) { st.out_since = 0; return; }    /* 아직 뛰는 사람이 있다 */
        if ((v & FRAME_STATE_MASK) == STAGE_DOWN && !(v & FRAME_SKIP)) thinking++;    /* 되살아날지 넘길지 아직 고르지 않았다 */
        humans++;
    }
    if (humans == 0) return;
    if (thinking > 0) {
        if (!st.out_since) st.out_since = fh->tick + 1;
        int left = AUTO_SKIP_TICKS - (fh->tick + 1 - st.out_since);
        if (left > 0) { st.auto_secs = (left + 19) / 20; return; }
    }
    st.fast = 1;
    deadline = now_ms();
    fprintf(stderr, "서버: 사람 참가자가 모두 탈락했거나 끝냈습니다. 남은 %d틱을 빨리 감습니다\n", st.info.n_ticks - st.ticks_sent);
}

/* 콤보: 스테이지가 보낸 화면마다 참가자의 점수, 초파리 점수, 상태를 센다. 보너스는 판정 때 준다(award_bonus).
 * 판 도중의 점수가 시간에 따라 저절로 오르는 스테이지(INFO_SCORE_BY_TIME, 보트 탈출)는 세지 않는다(보너스는 연승뿐).
 * 스테이지가 터무니없는 점수를 보내도 넘치지 않게 판정과 같은 한도로 자른다 */
static int clamp_score(int32_t v) { return v > SCORE_MAX ? SCORE_MAX : (v < -SCORE_MAX ? -SCORE_MAX : v); }

static void combo_track(const frame_head_t *fh)
{
    if (phase != PH_PLAY || ot.on) return;           /* 연장전의 화면은 세지 않는다(틱이 0부터 다시 시작한다) */
    for (int s = 0; s < PROTO_SEATS; s++) {
        int p = seats[s].pane;
        if (!seats[s].used || p < 0 || p >= fh->n_panes || p >= PROTO_PANES) continue;
        if (st.info.flags & INFO_SCORE_BY_TIME) {    /* 점수가 시간에 따라 저절로 오르는 판: 화면을 받았다는 것만 적는다 */
            seats[s].combo.have = 1;
            continue;
        }
        combo_step(&seats[s].combo, fh->tick, clamp_score(fh->score[p]), clamp_score(fh->fly_score),
                   fh->state[p] & FRAME_STATE_MASK);
    }
}

/* ---- 연장전 ------------------------------------------------------------------
 * 미니게임 라운드의 결과에서 초파리와 점수가 같은 참가자가 있으면 판정 전에 연장전을 한다(규칙은 core/late.h).
 * 같은 스테이지를 비긴 사람만 데리고 처음부터 OT_TICKS(10초) 동안 다시 띄운다(씨앗은 본 라운드와 다르다). 스테이지는
 * 고치지 않는다: 보통의 라운드와 같이 틱을 받고 화면을 보낸다. 규칙 설명은 건너뛰고 준비(3, 2, 1)부터 한다. 제목은
 * "연장전", 할 일 한 마디는 "먼저 1점!"이다. 비기지 않은 사람은 그동안 관전한다.
 *  - 틱마다 연장전에서 얻은 점수(새 판이라 0에서 시작한다)를 견주어 한쪽이 1점이라도 앞서는 순간 그 사람의 승패가 정해진다.
 *    모두 정해지면 남은 틱을 돌리지 않고 스테이지를 끝내고 판정으로 간다.
 *  - 10초가 다 되도록 정해지지 않으면 연장전의 끝 점수로 정하고, 그래도 같으면 사람이 이긴다.
 *  - 점수가 판 끝에만 정해지는 스테이지(INFO_SCORE_AT_END)는 도중의 점수로 정하지 않고 끝 점수로만 정한다.
 *  - 이긴 사람은 먼저 앞선 1점을 라운드 점수에 더한다(판정에 51 대 50으로 보인다). 진 사람의 라운드 점수는 그대로다.
 *    연장전의 점수는 그 밖에는 어디에도 더하지 않고, 콤보와 보너스로도 세지 않는다.
 *  - 보스전 1페이즈(추격), 접속이 끊긴 사람에게는 없다. 연장전 스테이지가 고장 나면 비긴 그대로(사람이 이긴다) 판정한다 */
static void ot_label(void)
{
    snprintf(st.info.title, sizeof st.info.title, "연장전");
    snprintf(st.info.rule, sizeof st.info.rule, "! 먼저 [1점] 앞서면 승리\n! 10초 동안 같으면 사람 승리");
    snprintf(st.info.verb, sizeof st.info.verb, "먼저 1점!");
}

/* 비긴 사람(rd.ot가 OT_WAIT)만 데리고 연장전 스테이지를 띄운다. 띄우지 못하면 -1 */
static int start_overtime(void)
{
    int n = 0, at_end = (st.info.flags & INFO_SCORE_AT_END) != 0;
    ot.info = st.info;
    for (int s = 0; s < PROTO_SEATS; s++) {
        ot.pane[s] = seats[s].pane;
        seats[s].pane = rd.ot[s] == OT_WAIT ? n++ : -1;
    }
    spawn_ticks = OT_TICKS;
    if (stage_spawn(round_stage(), game_seed + (uint32_t)round_no * 7919u + (uint32_t)void_count + 0x0E7Au, n) != 0) {
        spawn_ticks = 0;
        for (int s = 0; s < PROTO_SEATS; s++) seats[s].pane = ot.pane[s];
        st.info = ot.info;
        return -1;
    }
    ot.on = 1;
    ot.at_end = at_end;
    ot_label();
    fly_score = 0;
    phase = PH_READY;
    deadline = now_ms() + opt.ready_ms;
    fprintf(stderr, "서버: 초파리와 %d점으로 비긴 %d명이 연장전을 합니다(먼저 1점)\n", rd.fly, n);
    send_phase();
    return 0;
}

/* 연장전이 끝났다: 칸과 스테이지 정보를 본 라운드로 되돌리고, 이긴 사람에게 1점을 더해 판정한다 */
static void ot_finish(void)
{
    stage_kill();                                    /* 다 정해졌으면 남은 틱은 돌리지 않는다 */
    ot.on = 0;
    st.info = ot.info;
    for (int s = 0; s < PROTO_SEATS; s++) {
        seats[s].pane = ot.pane[s];
        if (rd.ot[s] == OT_WON && rd.score[s] < SCORE_MAX) rd.score[s]++;
    }
    enter_verdict();
}

static void ot_abort(void)
{
    for (int s = 0; s < PROTO_SEATS; s++) if (rd.ot[s] == OT_WAIT) rd.ot[s] = OT_NONE;
    ot_finish();
}

/* 연장전의 화면마다: 앞서는 쪽이 생긴 사람의 승패를 정한다 */
static void ot_frame(const frame_head_t *fh)
{
    int left = 0;
    if (ot.at_end) return;
    for (int s = 0; s < PROTO_SEATS; s++) {
        int p = seats[s].pane;
        if (rd.ot[s] != OT_WAIT) continue;
        if (p >= 0 && p < fh->n_panes && p < PROTO_PANES)
            rd.ot[s] = ot_decide(clamp_score(fh->score[p]), clamp_score(fh->fly_score));
        if (rd.ot[s] == OT_WAIT) left++;
        else fprintf(stderr, "서버: 연장전 %s 님 %s (%d틱째)\n", seats[s].name, rd.ot[s] == OT_WON ? "승" : "패", fh->tick + 1);
    }
    if (left == 0) ot_finish();
}

/* 연장전의 시간이 다 되었다(스테이지의 RESULT): 남은 사람은 끝 점수로 정한다 */
static void ot_result(void)
{
    for (int s = 0; s < PROTO_SEATS; s++) {
        int p = seats[s].pane;
        if (rd.ot[s] != OT_WAIT) continue;
        rd.ot[s] = (p >= 0 && p < PROTO_PANES) ? ot_final(clamp_score(st.result.score[p]), clamp_score(st.result.fly_score)) : OT_WON;
        fprintf(stderr, "서버: 연장전 %s 님 %s (시간이 다 됨)\n", seats[s].name, rd.ot[s] == OT_WON ? "승" : "패");
    }
    ot_finish();
}

/* 라운드의 스테이지가 결과를 보냈다. 점수를 범위로 잘라 rd에 적고, 초파리와 비긴 사람이 있으면 연장전, 없으면 판정으로 간다 */
static void round_over(void)
{
    int tied = 0;
    /* 스테이지가 터무니없는 점수를 보내도 누적 점수가 넘치지 않게 자른다. 초파리 점수도 같은 한도로 자른다(한쪽만 자르면
     * 비교가 뒤집힌다) */
    rd.fly = clamp_score(st.result.fly_score);
    for (int s = 0; s < PROTO_SEATS; s++) {
        int p = seats[s].pane;
        rd.ot[s] = OT_NONE;
        rd.score[s] = (seats[s].used && p >= 0 && p < PROTO_PANES) ? clamp_score(st.result.score[p]) : 0;
        if (!chase_on && seats[s].used && p >= 0 && seats[s].connected && rd.score[s] == rd.fly) {
            rd.ot[s] = OT_WAIT;
            tied++;
        }
    }
    stage_close();
    if (tied > 0 && start_overtime() == 0) return;
    for (int s = 0; s < PROTO_SEATS; s++) if (rd.ot[s] == OT_WAIT) rd.ot[s] = OT_NONE;    /* 연장전을 띄우지 못했다 */
    enter_verdict();
}

static void on_stage_readable(void)
{
    msg_hdr_t h;
    int r = msg_recv_some(st.from, &st.part, stage_buf, sizeof stage_buf);
    if (r == 0) return;                          /* 덜 왔다. 나머지는 다음에 이어 받는다 */
    h = st.part.h;
    if (r != 1) {
        if (!st.got_result) stage_failed("결과 없이 끝났습니다");
        return;
    }
    if (h.type == MSG_INFO && h.len == sizeof st.info) {
        memcpy(&st.info, stage_buf, sizeof st.info);
        st.info.title[sizeof st.info.title - 1] = st.info.rule[sizeof st.info.rule - 1] = '\0';
        st.info.controls[sizeof st.info.controls - 1] = st.info.verb[sizeof st.info.verb - 1] = '\0';
        if (ot.on) ot_label();                       /* 연장전: 제목과 할 일 한 마디를 바꿔 단다 */
        st.got_info = 1;
        send_phase();
    } else if (h.type == MSG_FRAME) {
        frame_head_t fh;
        int have = h.len >= sizeof fh;
        st.awaiting = 0;
        if (have) {
            memcpy(&fh, stage_buf, sizeof fh);
            skip_check(&fh);
            combo_track(&fh);
        }
        uint8_t flags = (uint8_t)(h.flags | (st.fast ? FRAME_FAST : 0) | ((st.auto_secs << FRAME_AUTO_SHIFT) & FRAME_AUTO_MASK));
        for (int i = 0; i < MAX_CONN; i++)
            if (members[i].in) conn_post(i, members[i].gen, MSG_FRAME, flags, stage_buf, h.len, 1);
        if (have && ot.on && phase == PH_PLAY) ot_frame(&fh);    /* 이 화면을 보낸 뒤에 정한다(판정이 화면보다 뒤에 가게) */
        if (opt.fast && !opt.tick_ms && phase == PH_PLAY && !pz.state) deadline = now_ms();   /* 검사용: 기다리지 않고 다음 틱 */
    } else if (h.type == MSG_RESULT && h.len == sizeof st.result) {
        memcpy(&st.result, stage_buf, sizeof st.result);
        st.got_result = 1;
        if (ot.on) ot_result();
        else round_over();
    }
}

/* 틱의 박자는 주기 타이머가 준다. 서버가 뜰 때 setitimer로 TICK_MS마다 SIGALRM이 오게 해 두었다. 시그널 스레드가
 * 그것을 받아 사건으로 넣으면 게임 마스터가 다음 틱을 진행한다(아래 game_master). 여기서는 "다음 SIGALRM에 틱을
 * 진행해 달라"고 적어 두고, 신호가 오지 않을 때를 대비해 마감을 두 틱 뒤로 잡아 둔다(안전망).
 * 부탁은 그 단계에서만 통한다(timer_phase). 틱 사이에 단계가 바뀌면(스테이지의 결과가 와서 판정으로, 스테이지가 죽어
 * 다음 규칙 카드로) 새 단계의 마감은 제 시간까지 가야 한다: 그러지 않으면 다음 SIGALRM이 판정 화면을 한 틱 만에 넘긴다 */
static int timer_wants, timer_phase;

static void tick_by_timer(int64_t now)
{
    timer_wants = 1;
    timer_phase = phase;
    deadline = now + 2 * TICK_MS;
}

static void pause_start(int s)
{
    pz.state = PAUSE_ON;
    pz.seat = s;
    pz.phase = phase;
    timer_wants = 0;
    deadline = 0;                                    /* 틱을 진행하지 않는다 */
    fprintf(stderr, "서버: %s 님이 일시 정지했습니다(단계 %d, %s %d틱)\n", seats[s].name, phase,
            phase == PH_BOSS ? "보스전" : "스테이지", phase == PH_BOSS ? boss.tick : st.ticks_sent);
    send_phase();
}

/* 계속한다: PAUSE_RESUME_MS 뒤에 다음 틱(on_deadline) */
static void pause_resume(const char *why)
{
    if (pz.state != PAUSE_ON) return;
    pz.state = PAUSE_RESUME;
    deadline = now_ms() + (opt.fast ? 0 : PAUSE_RESUME_MS);
    fprintf(stderr, "서버: %s\n", why);
    send_phase();
}

static void on_deadline(void)
{
    timer_wants = 0;
    int64_t now = now_ms();
    if (pz.state == PAUSE_ON) { deadline = 0; return; }
    if (pz.state == PAUSE_RESUME) {                  /* 계속할 때가 되었다. 멈춘 동안은 스테이지를 기다린 것으로 치지 않는다 */
        pz.state = 0;
        st.wait_since = now;
        send_phase();
    }
    switch (phase) {
    case PH_CARD:
        phase = PH_READY;
        deadline = now + opt.ready_ms;
        send_phase();
        break;
    case PH_READY:
        phase = PH_PLAY;
        deadline = now;
        st.wait_since = now;
        send_phase();
        break;
    case PH_PLAY:
        if (!st.got_info || st.awaiting) {
            /* 스테이지가 아직 답하지 않았다. 너무 오래 걸리면 죽인다 */
            if (now - st.wait_since > STAGE_WAIT_MS) { stage_failed("답하지 않습니다"); return; }
        } else if (st.ticks_sent < st.info.n_ticks) {
            /* 못 보냈으면(통로가 가득 찼거나 스테이지가 닫았다) 다음에 다시 보낸다. 스테이지가 끝난 것이면
             * 읽는 쪽에서 알게 되고, 못 보내는 상태가 오래가면 멈춘 것으로 본다 */
            int sent = msg_send_once(st.to, MSG_TICK, 0, 0, NULL, 0);
            if (sent <= 0 && now - st.wait_since > STAGE_WAIT_MS) { stage_failed("답하지 않습니다"); return; }
            if (sent > 0) {
                st.ticks_sent++;
                st.awaiting = 1;
                st.wait_since = now;
            }
        } else if (now - st.wait_since > STAGE_WAIT_MS) {
            stage_failed("결과를 보내지 않습니다");
            return;
        }
        /* 빨리 감는 중이면 FAST_TICK_MS 간격으로 보낸다. 검사용 옵션으로 이미 그보다 빠르게 돌고 있으면 그대로 둔다 */
        if (st.fast && (opt.tick_ms > 0 ? opt.tick_ms : (opt.fast ? 5 : TICK_MS)) > FAST_TICK_MS) deadline = now + FAST_TICK_MS;
        else if (opt.tick_ms > 0 || opt.fast) deadline = opt.tick_ms > 0 ? now + opt.tick_ms : now + 5;
        else tick_by_timer(now);
        break;
    case PH_VERDICT: {
        int alive = 0;
        if (chase_on) { start_fight(); break; }          /* 보스전 1페이즈의 판정이었다. 정한 체력으로 3D 싸움에 간다 */
        round_no++;
        /* 기회가 모두 0이어도 정해진 라운드는 끝까지 한다(부활전). 마지막 라운드 뒤에는 기회가 남은 사람만 보스전에 가고,
         * 아무도 없으면 랭킹으로 간다. 자리에 아무도 없으면 start_round가 판을 끝낸다 */
        for (int s = 0; s < PROTO_SEATS; s++)
            if (present(s) && seats[s].lives > 0) alive++;
        if (round_no < opt.n_rounds) start_round();
        else if (alive > 0 && opt.boss_sec != 0) start_boss();
        else { rank_gate = alive == 0 && opt.boss_sec != 0; finish_game(); }
        break;
    }
    case PH_BOSS:
        if (boss_over) { finish_boss(); break; }         /* 결과를 보여 준 시간이 지났다. 랭킹으로 간다 */
        boss_step();
        if (boss_over) { deadline = now + (opt.fast ? 100 : BOSS_END_MS + BOSS_FINISH_MS); break; }
        if (opt.tick_ms > 0 || opt.fast) deadline = opt.tick_ms > 0 ? now + opt.tick_ms : now;
        else tick_by_timer(now);
        break;
    case PH_RANK:
        to_lobby();
        break;
    default:
        deadline = 0;
        break;
    }
}

static void on_join(const event_t *e)
{
    members[e->slot].in = 1;
    members[e->slot].gen = e->gen;
    members[e->slot].seat = -1;
    members[e->slot].join_no = ++join_counter;
    members[e->slot].token = e->token;
    members[e->slot].bot = e->bot;
    memcpy(members[e->slot].name, e->name, PROTO_NAME_LEN);
    /* 재접속: 게임 도중에 끊긴 사람이 옛 토큰을 대고 들어왔다. 앉아 있던 자리를 돌려준다(점수, 남은 기회, 이번 라운드의
     * 칸이 그대로다). 서버가 옛 접속이 끊긴 것을 아직 모를 수도 있다(상대의 네트워크만 바뀐 경우). 그때는 옛 접속을 끊는다 */
    for (int s = 0; s < PROTO_SEATS && e->claim != 0 && phase != PH_LOBBY; s++) {
        if (!seats[s].used || seats[s].token != e->claim) continue;
        if (seats[s].connected) {
            /* 기다려 주지 않기로 했으면(--rejoin-ms=0) 자리를 돌려주지 않는다. 다시 붙는 쪽이 새 접속을 먼저 열고 옛 접속을
             * 닫으므로, 끊긴 것을 알기 전에 새 접속의 인사가 먼저 올 때가 있다. 그때 여기서 자리를 돌려주면 "끊기는 즉시
             * 나간 것으로 한다"가 어느 쪽이 먼저 왔느냐에 따라 달라진다 */
            if (opt.rejoin_ms <= 0) break;
            int old = seats[s].conn;
            members[old].in = 0;
            members[old].seat = -1;
            conn_kick(old, seats[s].gen);
        } else if (!present(s)) {
            break;                                   /* 너무 늦었다. 관전자로 들어온다 */
        }
        seats[s].conn = e->slot;
        seats[s].gen = e->gen;
        seats[s].connected = 1;
        seats[s].away_until = 0;
        seats[s].token = e->token;
        seats[s].bot = e->bot;
        members[e->slot].seat = s;
        memcpy(members[e->slot].name, seats[s].name, PROTO_NAME_LEN);
        fprintf(stderr, "서버: %s 님이 다시 접속했습니다(자리 %d)\n", seats[s].name, s);
        break;
    }
    /* 판이 진행 중일 때 들어온 사람은 관전자다. 로비에서는 빈 자리에 앉는다 */
    if (phase == PH_LOBBY) fill_seats();
    if (phase == PH_RANK) conn_post(e->slot, e->gen, MSG_AWARDS, 0, &aw_msg, sizeof aw_msg, 0);    /* 랭킹 단계의 숨은 보너스 */
    send_top(e->slot);
    if (pz.state == PAUSE_ON && humans() > 1) pause_resume("다른 사람이 들어와 일시 정지를 풀었습니다");
    send_phase();
}

static void on_leave(const event_t *e)
{
    if (!members[e->slot].in || members[e->slot].gen != e->gen) return;
    int s = members[e->slot].seat, left = 0;
    members[e->slot].in = 0;
    if (s >= 0) {
        if (phase == PH_LOBBY) {
            seats[s].used = 0;
        } else {
            /* 라운드는 계속한다. 자리는 rejoin_ms 동안 남겨 둔다. 그 안에 다시 들어오면 이어서 한다(on_join) */
            seats[s].connected = 0;
            /* 랭킹 화면에서 나간 것은 기다리지 않는다. 판이 이미 끝났다 */
            seats[s].away_until = (opt.rejoin_ms > 0 && phase != PH_RANK) ? now_ms() + opt.rejoin_ms : 0;
            fprintf(stderr, "서버: %s 님의 접속이 끊겼습니다(자리 %d). %d초 기다립니다\n", seats[s].name, s, opt.rejoin_ms / 1000);
            card_check();                                /* 규칙 설명 중이면 나간 사람을 기다리지 않는다 */
        }
        if (phase == PH_BOSS && seats[s].pane >= 0 && !present(s))   /* 보스전에서 나간 사람은 쓰러진 것으로 한다 */
            boss.p[seats[s].pane].alive = boss.p[seats[s].pane].hp = 0;
    }
    if (pz.state == PAUSE_ON && s == pz.seat) pause_resume("멈춘 사람이 나가 일시 정지를 풀었습니다");
    for (int k = 0; k < PROTO_SEATS; k++) left += present(k);
    if (phase != PH_LOBBY && left == 0) { to_lobby(); return; }      /* 참가자가 모두 나갔다 */
    if (phase == PH_LOBBY) fill_seats();
    send_phase();
}

/* 끊긴 사람을 기다리는 시간이 지났는지 본다. 지났으면 나간 것으로 한다: 보스전이면 쓰러진 것으로 하고, 남은 사람이
 * 없으면 로비로 돌아간다 */
static void away_check(void)
{
    int64_t now = now_ms();
    int gone = 0, left = 0;
    if (phase == PH_LOBBY) return;
    for (int s = 0; s < PROTO_SEATS; s++) {
        if (!seats[s].used || seats[s].connected || !seats[s].away_until || now < seats[s].away_until) continue;
        seats[s].away_until = 0;
        gone++;
        if (phase == PH_BOSS && seats[s].pane >= 0) boss.p[seats[s].pane].alive = boss.p[seats[s].pane].hp = 0;
        fprintf(stderr, "서버: %s 님이 돌아오지 않아 나간 것으로 합니다(자리 %d)\n", seats[s].name, s);
    }
    if (!gone) return;
    for (int k = 0; k < PROTO_SEATS; k++) left += present(k);
    if (left == 0) to_lobby();
    send_phase();
}

/* 기다리는 사람이 있으면 그 시간이 끝날 때까지 남은 ms. 없으면 -1 */
static int away_wait_ms(void)
{
    int64_t now = now_ms(), first = 0;
    for (int s = 0; s < PROTO_SEATS; s++)
        if (seats[s].used && !seats[s].connected && seats[s].away_until && (!first || seats[s].away_until < first))
            first = seats[s].away_until;
    if (!first || phase == PH_LOBBY) return -1;
    return first > now ? (int)(first - now) : 0;
}

static void on_input(const event_t *e)
{
    if (!members[e->slot].in || members[e->slot].gen != e->gen) return;
    int s = members[e->slot].seat;
    if (s < 0) return;                               /* 관전자의 입력은 쓰지 않는다 */
    in_event_t ie = { .kind = e->in.kind, .flags = e->in.flags, .code = e->in.code, .x = e->in.x, .y = e->in.y };

    /* 일시 정지(위 "일시 정지"). P는 멈추고 계속하는 데만 쓴다. 멈춘 동안의 다른 입력은 버린다 */
    if (ie.kind == IN_KEY && (ie.code == 'p' || ie.code == 'P')) {
        if (pz.state == PAUSE_ON && s == pz.seat) pause_resume("일시 정지를 풀었습니다");
        else if (pz.state == 0 && pause_allowed(s) && pause_running()) pause_start(s);
        else if (pz.state == 0) fprintf(stderr, "서버: 일시 정지 거절(사람 %d명, 단계 %d)\n", humans(), phase);
        return;
    }
    if (pz.state) return;

    /* 시험과 시연용: 방장이 B를 누르면 미니게임을 건너뛰고 바로 보스전으로 간다. 로비에서도(준비를 기다리지 않는다),
     * 미니게임 도중에도 된다. 건너뛴 라운드의 점수는 없다 */
    if (ie.kind == IN_KEY && (ie.code == 'b' || ie.code == 'B') && s == host_seat() && opt.boss_sec != 0) {
        if (phase == PH_LOBBY) { skip_to_boss = 1; start_game(); return; }
        if (chase_on) return;                            /* 이미 보스전(1페이즈 추격)이다 */
        if (phase == PH_CARD || phase == PH_READY || phase == PH_PLAY) { jump_to_boss(); return; }
    }

    if (phase == PH_LOBBY && ie.kind == IN_KEY) {
        int key = input_stage_key(&ie);
        if (key == SK_ACT) {
            seats[s].ready = !seats[s].ready;
            send_phase();
        } else if (key == SK_REVIVE && s == host_seat()) {
            /* 방장이 R을 누르면 시작한다. 앉아 있는 사람이 모두 준비해야 한다 */
            int all = 1;
            for (int k = 0; k < PROTO_SEATS; k++)
                if (seats[k].used && seats[k].connected && !seats[k].ready) all = 0;
            if (all) start_game();
        }
    } else if (phase == PH_CARD && ie.kind == IN_KEY && seats[s].pane >= 0 && input_stage_key(&ie) == SK_ACT) {
        /* 규칙 설명: 이번 판에 뛰는 사람(접속해 있는 사람)이 모두 스페이스를 누르면 준비로 넘어간다(start_card).
         * 누른 것을 모두에게 알려 "준비 완료 2/3"이 오르게 한다 */
        if (now_ms() - card_at < CARD_MIN_MS || seats[s].skip) return;
        seats[s].skip = 1;
        send_phase();
        card_check();
    } else if (phase == PH_PLAY && seats[s].pane >= 0 && st.open) {
        if (st.fast) return;                         /* 남은 시간을 빨리 감는 중이다. 누른 것을 쓰지 않는다 */
        input_msg_t out = { .kind = ie.kind, .flags = ie.flags, .player = (uint8_t)seats[s].pane };
        if (ie.kind == IN_KEY) {
            int key = input_stage_key(&ie);
            if (key == SK_NONE) return;
            out.code = (uint16_t)key;
        } else if (ie.kind == IN_POINTER) {
            int px, py;
            if (!compose_my_pane_xy(ie.x, ie.y, &px, &py)) return;
            out.x = (int16_t)px;
            out.y = (int16_t)py;
        } else {
            return;
        }
        /* 못 보낸 입력은 버린다. 통로가 가득 찼거나 스테이지가 이미 끝낸 것이다. 여기서 라운드를 무효로
         * 하면 스테이지가 끝내면서 보낸 결과까지 버리게 된다. 결과 없이 끝난 것인지는 읽는 쪽이 가린다 */
        (void)msg_send_once(st.to, MSG_INPUT, 0, 0, &out, sizeof out);
    } else if (phase == PH_BOSS && seats[s].pane >= 0 && ie.kind == IN_KEY) {
        /* 보스전의 키. A와 D는 옆걸음이고 방향키 좌우는 도는 키다(마우스가 없을 때와 봇이 쓴다).
         * C는 살금살금을 켜고 끈다(사람이 누르는 키가 아니다: 클라이언트가 Shift를 누른 채 걷는 동안만 켜지게 맞춰 보낸다,
         * boss/sneak_want.h). R은 막기, 스페이스는 뛰어오르기, E는 무기 쓰기다(마우스 왼쪽 버튼도 E로 온다).
         * Shift와 함께 누른 이동은 그 걸음만 살금살금이다 */
        int key;
        switch (ie.code) {
        case 'a': case 'A': key = SK_LEFT | BOSS_STRAFE; break;
        case 'd': case 'D': key = SK_RIGHT | BOSS_STRAFE; break;
        case 'c': case 'C': key = BOSS_SNEAK; break;
        case 'r': case 'R': key = BOSS_GUARD; break;
        case ' ':           key = BOSS_JUMP; break;
        case 'e': case 'E': key = SK_ACT; break;
        default:            key = input_stage_key(&ie); break;
        }
        if (key == SK_NONE) return;
        if ((ie.flags & IN_F_SHIFT) && key != BOSS_SNEAK && key != BOSS_GUARD && key != BOSS_JUMP) key |= BOSS_SLOW;
        boss_input(&boss, seats[s].pane, key);
    } else if (phase == PH_BOSS && seats[s].pane >= 0 && ie.kind == INPUT_LOOK) {
        /* 보스전의 시선. 클라이언트가 마우스로 정한 방향을 통째로 알려 온다 */
        boss_look(&boss, seats[s].pane, (float)ie.code * (6.2831853f / 65536.0f));
    }
}

/* 관리 창구로 온 명령 */
static void on_ctl(const char *cmd)
{
    static const char *names[] = { "로비", "소개", "준비", "게임", "판정", "보스전", "랭킹" };
    fprintf(stderr, "서버: 관리 명령 '%s'\n", cmd);
    if (strcmp(cmd, "status") == 0) {
        fprintf(stderr, "서버: 단계 %s, 라운드 %d/%d\n", names[phase], round_no + (phase != PH_LOBBY), opt.n_rounds);
        for (int s = 0; s < PROTO_SEATS; s++)
            if (seats[s].used) fprintf(stderr, "서버:   자리 %d %s %s 기회 %d 점수 %d\n", s, seats[s].name,
                                       seats[s].connected ? "접속" : "끊김", seats[s].lives, seats[s].total);
    } else if (strcmp(cmd, "boss") == 0) {
        if (!chase_on && (phase == PH_CARD || phase == PH_READY || phase == PH_PLAY) && opt.boss_sec != 0) jump_to_boss();
    } else if (strcmp(cmd, "lobby") == 0) {
        if (phase != PH_LOBBY) { to_lobby(); send_phase(); }
    } else if (strcmp(cmd, "quit") == 0) {
        stage_kill();
        exit(0);
    }
}

static void game_master(void)
{
    for (;;) {
        struct pollfd pf[2] = { { evfd, POLLIN, 0 }, { st.open ? st.from : -1, POLLIN, 0 } };
        int timeout = -1;
        if (deadline) {
            int64_t left = deadline - now_ms();
            timeout = left < 0 ? 0 : (int)left;
        }
        int brain_left = brain_sup_wait_ms();        /* 뇌를 다시 띄우기로 한 시각이 있으면 그때까지만 */
        if (brain_left >= 0 && (timeout < 0 || brain_left < timeout)) timeout = brain_left;
        int away_left = away_wait_ms();              /* 끊긴 사람을 기다리는 시간이 끝나는 때에도 깨어난다 */
        if (away_left >= 0 && (timeout < 0 || away_left < timeout)) timeout = away_left;
        if (poll(pf, 2, timeout) < 0 && errno != EINTR) { perror("poll"); exit(1); }

        if (pf[0].revents) {
            uint64_t n;
            event_t e;
            if (read(evfd, &n, sizeof n) < 0) { /* 다른 깨움이 이미 읽었다 */ }
            while (ev_pop(&e)) {
                if (e.type == EV_JOIN) on_join(&e);
                else if (e.type == EV_LEAVE) on_leave(&e);
                else if (e.type == EV_INPUT) on_input(&e);
                else if (e.type == EV_BRAIN) brain_sup_stalled((uint32_t)e.gen);
                else if (e.type == EV_CTL) on_ctl(e.name);
                else if (e.signo == SIGALRM) { if (timer_wants && phase == timer_phase) deadline = now_ms(); }      /* 주기 타이머: 틱을 진행할 때다 */
                else if (e.signo == SIGCHLD) reap_children();
                else if (e.signo == SIGINT || e.signo == SIGTERM) { stage_kill(); exit(0); }
            }
        }
        /* 사건을 처리하다 스테이지가 바뀌었을 수 있으므로 다시 확인하고 읽는다 */
        if (st.open) {
            struct pollfd sp = { st.from, POLLIN, 0 };
            if (poll(&sp, 1, 0) > 0 && sp.revents) on_stage_readable();
        }
        away_check();
        if (deadline && now_ms() >= deadline) on_deadline();
        brain_sup_tick();
    }
}

/* --help, -h: 이 프로그램이 받는 옵션(아래 main의 해석과 같은 것) */
static void usage(const char *prog)
{
    printf("쓰는 법: %s [옵션]\n", prog);
    printf("  --port=N             기다릴 포트(기본 %d. make에서는 PORT=N)\n", PROTO_PORT);
    printf("  --brain=fast|slow|real  초파리 뇌(기본 fast. real은 data/brain.bin이 있어야 한다)\n");
    printf("  --order=이름,이름,...  미니게임 차례(stages/의 폴더 이름. 빼면 여섯 게임을 섞는다)\n");
    printf("  --rounds=N           미니게임 라운드 수(기본 4)\n");
    printf("  --lives=N            처음 기회 수(1~9, 기본 3)\n");
    printf("  --seed=N             섞는 씨앗(0이면 시각)\n");
    printf("  --boss=초            3D 싸움의 길이. 0이면 보스전을 건너뜀\n");
    printf("  --chase=초           보스전 1페이즈(추격)의 길이. 0이면 추격 없이 3D 싸움\n");
    printf("  --ranking=파일       랭킹 파일(기본 %s)\n", RANKING_PATH);
    printf("  --daemon             뒤에서 돈다(--log=파일, --pid=파일. 기본 build/logs/server.log, build/server.pid)\n");
    printf("  --nice=N             우선순위를 N만큼 낮춘다\n");
    printf("  --brain-inproc       뇌를 따로 띄우지 않고 서버 안에서 계산\n");
    printf("  --brain-strict       뇌가 뜨지 못해도 규칙 뇌로 바꾸지 않음\n");
    printf("  --once               한 판 뒤에 끝남\n");
    printf("  --fast               기다리지 않고 진행(검사용)\n");
    printf("  검사용: --tick-ms=N, --ticks=N, --idle-ms=N(기본 %d), --rejoin-ms=N(기본 %d), --chase-stage=이름\n",
           IDLE_WAIT_MS, REJOIN_WAIT_MS);
    printf("  -h, --help           이 안내\n");
    printf("자세히: make help, README의 F. 사용 설명\n");
}

int main(int argc, char **argv)
{
    int brain_inproc = 0, brain_strict = 0, as_daemon = 0, nice_by = 0;
    const char *log_path = "build/logs/server.log", *pid_path = "build/server.pid";
    setvbuf(stdout, NULL, _IOLBF, 0);
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (strncmp(a, "--port=", 7) == 0)         opt.port = atoi(a + 7);
        else if (strncmp(a, "--rounds=", 9) == 0)  opt.n_rounds = atoi(a + 9);
        else if (strncmp(a, "--lives=", 8) == 0)   opt.lives = atoi(a + 8);
        else if (strncmp(a, "--seed=", 7) == 0)    opt.seed = (uint32_t)strtoul(a + 7, NULL, 10);
        else if (strncmp(a, "--ranking=", 10) == 0) ranking_path = a + 10;
        else if (strncmp(a, "--brain=", 8) == 0)   opt.brain = a + 8;
        else if (strcmp(a, "--fast") == 0)         opt.fast = 1;
        else if (strcmp(a, "--once") == 0)         opt.once = 1;
        else if (strncmp(a, "--tick-ms=", 10) == 0) opt.tick_ms = atoi(a + 10);
        else if (strncmp(a, "--ticks=", 8) == 0)   opt.ticks = atoi(a + 8);
        else if (strncmp(a, "--boss=", 7) == 0)    opt.boss_sec = atoi(a + 7);
        else if (strncmp(a, "--chase=", 8) == 0)   opt.chase_sec = atoi(a + 8);
        else if (strncmp(a, "--chase-stage=", 14) == 0) chase_stage = a + 14;
        else if (strncmp(a, "--idle-ms=", 10) == 0) opt.idle_ms = atoi(a + 10);
        else if (strncmp(a, "--rejoin-ms=", 12) == 0) opt.rejoin_ms = atoi(a + 12);
        else if (strcmp(a, "--daemon") == 0)       as_daemon = 1;
        else if (strncmp(a, "--log=", 6) == 0)     log_path = a + 6;
        else if (strncmp(a, "--pid=", 6) == 0)     pid_path = a + 6;
        else if (strncmp(a, "--nice=", 7) == 0)    nice_by = atoi(a + 7);
        else if (strcmp(a, "--brain-inproc") == 0) brain_inproc = 1;
        else if (strcmp(a, "--brain-strict") == 0) brain_strict = 1;
        else if (strncmp(a, "--order=", 8) == 0) {
            const char *p = a + 8;
            while (*p && opt.n_order < MAX_ORDER) {
                size_t len = strcspn(p, ",");
                if (len > 0 && len < 32) { memcpy(opt.order[opt.n_order], p, len); opt.order[opt.n_order++][len] = '\0'; }
                p += len;
                if (*p == ',') p++;
            }
        } else if (strcmp(a, "--help") == 0 || strcmp(a, "-h") == 0) {
            usage(argv[0]);
            return 0;
        } else {
            printf("모르는 옵션: %s (--help로 옵션 보기)\n", a);
            return 2;
        }
    }
    if (opt.n_order == 0) {                          /* --order가 없을 때의 순서 */
        static const char *const usual[] = { "example", "swat", "web", "food", "flap", "boat" };
        for (size_t i = 0; i < sizeof usual / sizeof usual[0]; i++) snprintf(opt.order[opt.n_order++], 32, "%s", usual[i]);
    }
    if (opt.n_rounds < 1) opt.n_rounds = 1;
    if (opt.lives < 1 || opt.lives > 9) opt.lives = 3;     /* 주지 않았거나 이상하면 기본 3 */
    if (opt.fast) opt.card_ms = opt.ready_ms = opt.verdict_ms = opt.rank_ms = 100;

    /* 데몬으로 뜨는 것은 스레드와 자식을 만들기 전에 한다(fork는 부른 스레드만 복사한다) */
    if (as_daemon && daemonize(log_path, pid_path) != 0) return 1;     /* 까닭은 daemonize가 알렸다 */
    /* 우선순위를 낮춘다(--nice=N). 여럿이 쓰는 컴퓨터에서 뇌 계산이 남의 일을 밀어내지 않게 한다. 자식(스테이지, 뇌)도
     * 이 값을 물려받는다. 높이는 것(음수)은 관리자만 할 수 있다 */
    if (nice_by != 0 && setpriority(PRIO_PROCESS, 0, nice_by) != 0) perror("우선순위를 바꿀 수 없습니다");

    /* 규칙 1: 스레드를 만들기 전에 시그널을 막는다. 새 스레드는 이 마스크를 물려받는다 */
    static sigset_t set;
    sigemptyset(&set);
    sigaddset(&set, SIGCHLD);
    sigaddset(&set, SIGALRM);
    sigaddset(&set, SIGINT);
    sigaddset(&set, SIGTERM);
    pthread_sigmask(SIG_BLOCK, &set, NULL);
    signal(SIGPIPE, SIG_IGN);

    evfd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    for (int i = 0; i < MAX_CONN; i++) {
        pthread_mutex_init(&conns[i].mu, NULL);
        pthread_cond_init(&conns[i].cv, NULL);
    }
    for (int s = 0; s < PROTO_SEATS; s++) seats[s].pane = -1;

    static int lfd;
    lfd = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    int one = 1;
    setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    struct sockaddr_in addr = { .sin_family = AF_INET, .sin_port = htons((uint16_t)opt.port),
                                .sin_addr = { htonl(INADDR_ANY) } };
    if (evfd < 0 || lfd < 0 || bind(lfd, (struct sockaddr *)&addr, sizeof addr) != 0 || listen(lfd, 16) != 0) {
        int err = errno;
        if (err == EADDRINUSE) {                     /* 흔한 경우: 다른 서버가 이미 그 포트에 떠 있다 */
            char what[480];
            snprintf(what, sizeof what, "서버를 열 수 없습니다: 포트 %d번을 이미 다른 프로그램(먼저 띄운 서버일 수 있습니다)이 "
                     "쓰고 있습니다. 그 서버를 끄거나 다른 포트로 띄우세요: --port=N (make server PORT=N). "
                     "접속하는 쪽도 같은 --port=N (make client PORT=N)", opt.port);
            start_fail(what, 0);
        } else {
            start_fail("서버를 열 수 없습니다", err);
        }
        return 1;
    }

    /* 뇌 프로세스와 감시 스레드. 환경 변수를 바꾸므로 다른 스레드를 만들기 전에 한다 */
    if (!brain_inproc && brain_sup_start(opt.brain, opt.fast, brain_strict, brain_stall_event) != 0) {
        start_fail("뇌 프로세스를 띄울 수 없습니다(로그를 보세요)", 0);
        return 1;
    }
    if (brain_inproc) {                              /* 보스전의 뇌를 서버 안에서 계산한다 */
        if (strcmp(opt.brain, "slow") == 0) boss_brain = BRAIN_FAKE_SLOW;
        else if (strcmp(opt.brain, "real") == 0 && brain_host_open_real("data") == 0) boss_brain = BRAIN_REAL;
    }

    pthread_t t_sig, t_acc, t_find, t_ctl;
    pthread_create(&t_sig, NULL, signal_main, &set);
    pthread_create(&t_acc, NULL, accept_main, &lfd);
    /* 서버 찾기: 같은 번호의 UDP 포트에서 물음을 기다린다. 열지 못해도 게임은 된다(주소를 직접 치면 된다) */
    static int ufd;
    ufd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    setsockopt(ufd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    if (ufd >= 0 && bind(ufd, (struct sockaddr *)&addr, sizeof addr) == 0) pthread_create(&t_find, NULL, find_main, &ufd);
    else fprintf(stderr, "서버: 서버 찾기(UDP %d)를 열지 못했습니다\n", opt.port);
    /* 관리 창구 */
    snprintf(ctl_path, sizeof ctl_path, "/tmp/ssp_ctl_%d", opt.port);
    unlink(ctl_path);
    if (mkfifo(ctl_path, 0600) == 0) { atexit(ctl_remove); pthread_create(&t_ctl, NULL, ctl_main, NULL); }
    else ctl_path[0] = '\0';
    /* 틱의 박자: TICK_MS마다 SIGALRM. 시그널 스레드가 받는다 */
    struct itimerval beat = { { 0, TICK_MS * 1000 }, { 0, TICK_MS * 1000 } };
    setitimer(ITIMER_REAL, &beat, NULL);
    printf("서버: 포트 %d에서 기다립니다 (스테이지 %d종, %d라운드)\n", opt.port, opt.n_order, opt.n_rounds);
    ready_ok();                                  /* --daemon: 기다리던 처음 부모가 0으로 끝난다 */

    game_master();
    return 0;
}
