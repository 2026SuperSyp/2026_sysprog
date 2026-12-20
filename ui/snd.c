/* 효과음의 소리 스레드와 내보내기(ui/snd.h).
 *
 * 게임 쪽(그리기, 수신, 입력 스레드)은 snd_play로 "이 소리를 내라"를 고리(snd_ring_t)에 넣기만 하고 곧바로 돌아온다.
 * 소리 스레드는 내보낼 곳이 달라는 만큼 표본을 만든다: 만들기 직전에 고리를 비워 새 소리를 섞기 시작하고(snd_mix_t),
 * 날갯소리의 목표(snd_buzz가 적어 둔 원자 값)를 읽는다. 그래서 소리는 게임의 틱(50ms)과 따로 돌고 틱을 밀지 않는다.
 *   PulseAudio   서버의 REQUEST에 맞춰 보낸다(ui/snd_pa.c). 목표 지연 60ms, 한 번에 10ms씩 달라고 한다
 *   파이프       paplay 등을 띄워 표준 입력에 10ms씩 쓴다. 파이프를 한 쪽(4KB, 23ms)으로 줄여 지연이 쌓이지 않게 한다
 * 내보낼 곳이 없거나 끊기면 스레드가 끝나고 snd_play는 아무것도 하지 않는다.
 * 소리 스레드는 모든 신호를 막고 뜬다: 끝내라는 신호(SIGTERM 등)는 그리는 스레드가 받아 보통의 끝내는 길로 간다. 그 길의
 * snd_shutdown(atexit)이 스레드를 멈추고 거두며, 띄운 플레이어는 표준 입력을 닫아 끝나게 하고 거둔다(안 끝나면 SIGTERM,
 * SIGKILL). 이 프로세스가 SIGKILL로 죽어도 플레이어는 표준 입력이 닫혀 스스로 끝난다. fork한 자식이 exit하면 그 자식의
 * atexit은 아무것도 하지 않는다(스레드는 부모에만 있다). */
#include "ui/snd.h"
#include "ui/bgm.h"

#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define TARGET_MS  60                /* PulseAudio에 청하는 지연 */
#define CHUNK_MS   10                /* 한 번에 만드는 양 */
#define BUZZ_STALE 200               /* 날갯소리를 이만큼(ms) 새로 받지 못하면 잦아든다 */
#define FRAME      4                 /* 표본 한 쌍의 바이트(16비트 x 2) */

static struct {
    atomic_int inited, stop, muted, backend;
    pid_t pid;
    pthread_t th;
    snd_ring_t ring;
    atomic_int bz_pan, bz_gain, bz_pitch;            /* 1000배 */
    atomic_llong bz_at;
    atomic_llong rv_at;              /* 강물을 켜라고 마지막으로 부른 때(0이면 꺼라) */
    pthread_mutex_t out_mu;          /* out을 지킨다(소리 스레드가 쓰고 snd_output이 베낀다) */
    char out[256];
    int log_fd;
    int64_t t0;
    atomic_ullong asked, sent;
    atomic_uint requests, underflows, tlength, minreq, proto, played, dropped;
    atomic_uint thinned;             /* 같은 때에 몰려 줄이거나 버린 소리 */
    atomic_llong mute_at;            /* 음소거가 실제로 걸리는 때(켬 소리를 마저 낸 뒤) */
    atomic_uint kinds_seen[(SND_N + 31) / 32];   /* 이번에 낸 소리의 종류(로그에 몇 종류인지 적는다) */
    int voice_off;                   /* --no-voice */
    int vonset[SND_V_N];             /* 조각마다 말소리가 시작하는 자리(ms) */
    int capture;                     /* 검사용: 소리 스레드 없이 켰다 */
    snd_vclip_t vclip[SND_V_N];      /* 목소리 조각. snd_init이 소리 스레드를 띄우기 전에 읽고 snd_shutdown이 놓는다 */
    atomic_uint said;                /* 낸 말의 수 */
} G = { .log_fd = -1, .out_mu = PTHREAD_MUTEX_INITIALIZER };
static int kinds_count(void);

static int64_t now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/* 로그 한 줄(build/logs/sound.log). 화면에는 찍지 않는다 */
static void slog(const char *fmt, ...)
{
    if (G.log_fd < 0) return;
    char line[2048];
    int64_t t = now_ms() - G.t0;
    int n = snprintf(line, sizeof line, "[%3lld.%03lld] ", (long long)(t / 1000), (long long)(t % 1000));
    va_list ap;
    va_start(ap, fmt);
    n += vsnprintf(line + n, sizeof line - (size_t)n - 1, fmt, ap);
    va_end(ap);
    if (n > (int)sizeof line - 2) n = (int)sizeof line - 2;
    line[n++] = '\n';
    ssize_t w = write(G.log_fd, line, (size_t)n);
    (void)w;
}

static void log_open(void)
{
    const char *p = getenv("SSP_SOUND_LOG");
    if (!p || !*p) {
        mkdir("build/logs", 0777);                   /* 저장소 맨 위에서 띄운다(make client). 없으면 로그 없이 */
        p = "build/logs/sound.log";
    }
    G.log_fd = open(p, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
    if (G.log_fd < 0) return;
    char when[64] = "";
    time_t now = time(NULL);
    struct tm tm;
    if (localtime_r(&now, &tm)) strftime(when, sizeof when, "%Y-%m-%d %H:%M:%S", &tm);
    slog("---- 소리 켬 %s (pid %d) ----", when, (int)getpid());
}

static void set_backend(int b, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    pthread_mutex_lock(&G.out_mu);
    vsnprintf(G.out, sizeof G.out, fmt, ap);
    pthread_mutex_unlock(&G.out_mu);
    va_end(ap);
    atomic_store_explicit(&G.backend, b, memory_order_release);
}

/* ---- 고리 ---- */
void snd_ring_init(snd_ring_t *q)
{
    memset(q->slot, 0, sizeof q->slot);
    atomic_init(&q->head, 0);
    atomic_init(&q->tail, 0);
    atomic_flag_clear(&q->busy);
}

int snd_ring_push(snd_ring_t *q, snd_req_t r)
{
    if (atomic_flag_test_and_set_explicit(&q->busy, memory_order_acquire)) return 0;    /* 다른 스레드가 넣는 중: 버린다 */
    unsigned h = atomic_load_explicit(&q->head, memory_order_relaxed);
    unsigned t = atomic_load_explicit(&q->tail, memory_order_acquire);
    int ok = h - t < SND_RING;
    if (ok) {
        q->slot[h % SND_RING] = r;
        atomic_store_explicit(&q->head, h + 1, memory_order_release);
    }
    atomic_flag_clear_explicit(&q->busy, memory_order_release);
    return ok;
}

int snd_ring_pop(snd_ring_t *q, snd_req_t *r)
{
    unsigned t = atomic_load_explicit(&q->tail, memory_order_relaxed);
    unsigned h = atomic_load_explicit(&q->head, memory_order_acquire);
    if (t == h) return 0;
    *r = q->slot[t % SND_RING];
    atomic_store_explicit(&q->tail, t + 1, memory_order_release);
    return 1;
}

/* ---- 섞기: 내보낼 곳이 달라는 만큼 ---- */
/* 고리에 들어온 소리를 섞기 시작하고 날갯소리의 목표를 맞춘다. 음소거이면 들어온 것을 버리고 나던 소리도 멈춘다 */
static void pump(snd_mix_t *m)
{
    snd_req_t q[SND_RING];
    int n = 0;
    /* 음소거를 켠 직후 MUTE_AT_MS 동안은 "음소거 켬" 소리를 마저 낸다 */
    int muted = atomic_load(&G.muted) && now_ms() >= atomic_load(&G.mute_at);
    while (n < SND_RING && snd_ring_pop(&G.ring, &q[n])) {
        if (muted) continue;
        if (q[n].kind >= SND_REQ_VOICE) {            /* 목소리: 나중 말이 앞의 말을 끊는다 */
            int v = q[n].kind - SND_REQ_VOICE;
            if (v < SND_V_N)
                snd_mix_say(m, &G.vclip[v], (float)q[n].pan / 100.0f, (float)q[n].gain / 255.0f,
                            1.0f + (float)q[n].step / 100.0f, q[n].pad[0] * 10);
            continue;
        }
        n++;
    }
    if (muted) { m->vo_pcm = NULL; m->vo_old = NULL; }
    if (n > 0) {
        int started = snd_mix_batch(m, q, n);        /* 한꺼번에 몰린 것은 중요한 차례로 줄인다 */
        atomic_fetch_add(&G.played, (unsigned)started);
        if (started < n) atomic_fetch_add(&G.thinned, (unsigned)(n - started));
    }
    if (muted) for (int i = 0; i < SND_VOICES; i++) m->v[i].on = 0;
    int64_t rv_at = atomic_load(&G.rv_at);
    snd_mix_river(m, !muted && rv_at > 0 && now_ms() - rv_at <= 300);   /* 강물: 음소거이거나 0.3초 넘게 안 부르면 잦아든다 */
    int stale = now_ms() - atomic_load(&G.bz_at) > BUZZ_STALE;
    snd_mix_buzz(m, (float)atomic_load(&G.bz_pan) / 1000.0f, muted || stale ? 0.0f : (float)atomic_load(&G.bz_gain) / 1000.0f,
                 (float)atomic_load(&G.bz_pitch) / 1000.0f);
}

static void render(snd_mix_t *m, int16_t *pcm, int frames)
{
    pump(m);
    snd_mix_render(m, pcm, frames);
    bgm_add(pcm, frames, atomic_load(&G.muted));     /* 배경 음악을 더한다(ui/bgm.h). 음소거이면 만들지 않는다 */
}

/* ---- 1. PulseAudio 직접 ---- */
static int run_pulse(snd_mix_t *m)
{
    static pa_conn_t c;                              /* 받는 버퍼가 커서 스택에 두지 않는다. 소리 스레드만 쓴다 */
    char why[300];
    uint32_t tl = SND_RATE * FRAME * TARGET_MS / 1000, mr = SND_RATE * FRAME * CHUNK_MS / 1000;
    if (pa_open(&c, SND_RATE, tl, mr, why, sizeof why) != 0) {
        slog("PulseAudio 직접 연결 실패: %s", why);
        return -1;
    }
    atomic_store(&G.proto, c.version);
    atomic_store(&G.tlength, c.tlength);
    atomic_store(&G.minreq, c.minreq);
    slog("PulseAudio 직접 연결: %s, 서버의 프로토콜 %u, 인증(AUTH) 답 받음, 이름 알리기(SET_CLIENT_NAME) 답 받음, "
         "재생 흐름(CREATE_PLAYBACK_STREAM) 답 받음: 통로 %u, 흐름 %u, 장치 \"%s\", 처음 달라는 양 %u바이트, "
         "버퍼 tlength %u(%.1fms) prebuf %u minreq %u(%.1fms) maxlength %u, 장치 쪽 지연 %.1fms",
         c.where, c.version, c.channel, c.stream, c.sink, c.initial, c.tlength, c.tlength * 1000.0 / (SND_RATE * FRAME),
         c.prebuf, c.minreq, c.minreq * 1000.0 / (SND_RATE * FRAME), c.maxlength, c.sink_usec / 1000.0);
    set_backend(SND_OUT_PULSE, "PulseAudio 직접 연결 (프로토콜 %u, %s)", c.version, c.where);
    uint32_t want = c.initial, requests = 0, underflows = 0;
    atomic_fetch_add(&G.asked, c.initial);
    int16_t pcm[1024 * 2];
    int lost = 0;
    int64_t began = now_ms(), noted = began;
    while (!atomic_load(&G.stop)) {
        while (want >= FRAME && !lost) {
            uint32_t frames = want / FRAME > 1024 ? 1024 : want / FRAME;
            render(m, pcm, (int)frames);
            if (pa_send_pcm(&c, pcm, frames * FRAME) != 0) { snprintf(why, sizeof why, "보내다가 끊김(%s)", strerror(errno)); lost = 1; break; }
            want -= frames * FRAME;
            atomic_fetch_add(&G.sent, frames * FRAME);
        }
        if (lost) break;
        uint32_t add = 0, req0 = requests, und0 = underflows;
        if (pa_poll(&c, 20, &add, &requests, &underflows, why, sizeof why) != 0) { lost = 1; break; }
        want += add;
        atomic_fetch_add(&G.asked, add);
        atomic_fetch_add(&G.requests, requests - req0);
        atomic_fetch_add(&G.underflows, underflows - und0);
        if (now_ms() - noted >= 10000) {             /* 10초마다 한 줄: 끊기지 않고 달라는 만큼 보내고 있는가 */
            noted = now_ms();
            slog("PulseAudio: %.0f초 동안 REQUEST %u번, 달라고 한 %llu바이트, 보낸 %llu바이트, 바닥남 %u번, 소리 %u개",
                 (noted - began) / 1000.0, (unsigned)atomic_load(&G.requests), (unsigned long long)atomic_load(&G.asked),
                 (unsigned long long)atomic_load(&G.sent), (unsigned)atomic_load(&G.underflows), (unsigned)atomic_load(&G.played));
        }
    }
    pa_close(&c);
    slog("PulseAudio: %s. %.1f초 동안 REQUEST %u번, 달라고 한 %llu바이트, 보낸 %llu바이트, 바닥남 %u번, 소리 %u개, 버린 소리 %u개",
         lost ? why : "끝냄", (now_ms() - began) / 1000.0, (unsigned)atomic_load(&G.requests),
         (unsigned long long)atomic_load(&G.asked), (unsigned long long)atomic_load(&G.sent), (unsigned)atomic_load(&G.underflows),
         (unsigned)atomic_load(&G.played), (unsigned)atomic_load(&G.dropped));
    return lost ? 1 : 0;
}

/* ---- 2. 플레이어를 띄워 파이프로 ---- */
/* argv를 띄워 표준 입력에 파이프를 잇는다. 표준 출력과 오류는 /dev/null(터미널에 글자가 섞이지 않게). 실행하지 못하면 -1.
 * 실행했는지는 따로 연 파이프(O_CLOEXEC)로 안다: exec가 되면 닫혀서 0바이트, 안 되면 errno가 온다 */
static int spawn_player(char *const argv[], pid_t *pid)
{
    int data[2], st[2];
    if (pipe2(data, O_CLOEXEC) != 0) return -1;
    if (pipe2(st, O_CLOEXEC) != 0) { close(data[0]); close(data[1]); return -1; }
    pid_t p = fork();
    if (p < 0) { close(data[0]); close(data[1]); close(st[0]); close(st[1]); return -1; }
    if (p == 0) {
        sigset_t none;
        sigemptyset(&none);
        sigprocmask(SIG_SETMASK, &none, NULL);       /* 소리 스레드가 막아 둔 신호를 풀어 준다 */
        int nul = open("/dev/null", O_RDWR);
        dup2(data[0], STDIN_FILENO);
        if (nul >= 0) { dup2(nul, STDOUT_FILENO); dup2(nul, STDERR_FILENO); }
        execvp(argv[0], argv);
        int e = errno;
        ssize_t w = write(st[1], &e, sizeof e);
        (void)w;
        _exit(127);
    }
    close(data[0]);
    close(st[1]);
    int e = 0;
    ssize_t r;
    while ((r = read(st[0], &e, sizeof e)) < 0 && errno == EINTR) {}
    close(st[0]);
    if (r > 0) {                                     /* 실행하지 못했다 */
        close(data[1]);
        while (waitpid(p, NULL, 0) < 0 && errno == EINTR) {}
        errno = e;
        return -1;
    }
    *pid = p;
    fcntl(data[1], F_SETFL, O_NONBLOCK);
    fcntl(data[1], F_SETPIPE_SZ, 4096);              /* 쌓이는 지연을 한 쪽(23ms)까지로 */
    return data[1];
}

/* 플레이어를 끝내고 거둔다: 표준 입력을 닫았으니 스스로 끝나기를 0.5초 기다리고, 아니면 SIGTERM, 그래도 아니면 SIGKILL */
static int reap(pid_t p)
{
    int st = 0;
    for (int i = 0; i < 50; i++) {
        pid_t r = waitpid(p, &st, WNOHANG);
        if (r == p || (r < 0 && errno == ECHILD)) return st;
        nanosleep(&(struct timespec){ 0, 10 * 1000000L }, NULL);
    }
    kill(p, SIGTERM);
    for (int i = 0; i < 20; i++) {
        if (waitpid(p, &st, WNOHANG) == p) return st;
        nanosleep(&(struct timespec){ 0, 10 * 1000000L }, NULL);
    }
    kill(p, SIGKILL);
    while (waitpid(p, &st, 0) < 0 && errno == EINTR) {}
    return st;
}

static int run_pipe(snd_mix_t *m)
{
    static char *const paplay[] = { "paplay", "--raw", "--format=s16le", "--rate=44100", "--channels=2", "--latency-msec=60",
                                    "--client-name=ssp-party", NULL };
    static char *const pwplay[] = { "pw-play", "--raw", "--format=s16", "--rate=44100", "--channels=2", "--latency=60ms", "-", NULL };
    static char *const aplay[] = { "aplay", "-q", "-t", "raw", "-f", "S16_LE", "-r", "44100", "-c", "2", "--buffer-time=60000", "-", NULL };
    static char *const *const players[] = { paplay, pwplay, aplay };
    const int chunk = SND_RATE * CHUNK_MS / 1000;
    int16_t pcm[(SND_RATE * CHUNK_MS / 1000) * 2];
    for (int k = 0; k < 3 && !atomic_load(&G.stop); k++) {
        pid_t pid;
        int fd = spawn_player(players[k], &pid);
        if (fd < 0) { slog("%s: 실행하지 못함(%s)", players[k][0], strerror(errno)); continue; }
        slog("%s 를 띄움(pid %d). 표준 입력으로 16비트 스테레오 44100을 흘림", players[k][0], (int)pid);
        set_backend(SND_OUT_PIPE, "%s (파이프)", players[k][0]);
        int64_t began = now_ms();
        size_t pend = 0, off = 0;
        int dead = 0;
        while (!atomic_load(&G.stop)) {
            struct pollfd pf = { fd, POLLOUT, 0 };
            int r = poll(&pf, 1, 20);
            if (r < 0 && errno != EINTR) { dead = 1; break; }
            if (r <= 0) continue;
            if (pf.revents & (POLLERR | POLLHUP)) { dead = 1; break; }
            if (pend == 0) { render(m, pcm, chunk); pend = (size_t)chunk * FRAME; off = 0; }
            ssize_t w = write(fd, (const char *)pcm + off, pend - off);
            if (w < 0 && (errno == EAGAIN || errno == EINTR)) continue;
            if (w <= 0) { dead = 1; break; }
            off += (size_t)w;
            atomic_fetch_add(&G.sent, (unsigned long long)w);
            if (off == pend) pend = 0;
        }
        close(fd);
        int st = reap(pid);
        double sec = (now_ms() - began) / 1000.0;
        if (!dead) {
            slog("%s: 끝냄. %.1f초 동안 %llu바이트, 소리 %u개", players[k][0], sec, (unsigned long long)atomic_load(&G.sent),
                 (unsigned)atomic_load(&G.played));
            return 0;
        }
        slog("%s 가 끝남(%.1f초 만에, 종료 %d)", players[k][0], sec, WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st));
        if (sec >= 1.0) return 1;                    /* 한동안 잘 돌다가 끊겼다: 소리만 끈다 */
        atomic_store_explicit(&G.backend, SND_OUT_WAIT, memory_order_release);   /* 곧바로 끝났다: 다음 플레이어로 */
    }
    return -1;
}

static void *snd_main(void *arg)
{
    (void)arg;
    snd_mix_t *m = malloc(sizeof *m);
    if (!m) { set_backend(SND_OUT_NONE, "없음 (메모리가 모자람)"); return NULL; }
    snd_mix_init(m);
    int r = run_pulse(m);
    if (r < 0 && !atomic_load(&G.stop)) r = run_pipe(m);
    if (r < 0) {
        slog("소리를 낼 곳이 없습니다. 소리 없이 갑니다");
        set_backend(SND_OUT_NONE, "없음 (PulseAudio 서버도 paplay, pw-play, aplay도 없음)");
    } else if (r > 0) {
        slog("소리를 내던 곳이 끊겼습니다. 소리 없이 갑니다");
        set_backend(SND_OUT_NONE, "없음 (끊김)");
    }
    free(m);
    return NULL;
}

/* ---- 게임 쪽 ---- */
/* ---- 목소리 조각 ---- */
static const char *const VFILE[SND_V_N] = { "ready", "three", "two", "one", "go", "fever", "timeup", "finish", "perfect", "warning", "combo", "bonus",
                                            "win", "lose", "gate", "ko", "defeat", "safe", "caught", "champ" };
static const char *const VTEXT[SND_V_N] = { "Ready", "Three!", "Two!", "One!", "Go!!", "Fever time!", "Time!", "Finish!", "Perfect!", "Warning!", "Combo!",
                                            "Bonus!", "You win!", "You lose", "Final round", "K.O.!", "Game over", "Safe!",
                                            "Caught!", "Winner!" };
const char *snd_voice_file(int v) { return v >= 0 && v < SND_V_N ? VFILE[v] : "?"; }
const char *snd_voice_text(int v) { return v >= 0 && v < SND_V_N ? VTEXT[v] : "?"; }
void snd_voice_enable(int on) { G.voice_off = !on; }

/* 말소리가 시작하는 자리: 10ms 마디의 실효값이 가장 큰 마디의 20%를 처음 넘는 곳(앞머리의 숨, 약한 자음은 뺀다) */
static int clip_onset(const snd_vclip_t *c)
{
    int w = c->rate / 100, nw = c->n / w;
    double top = 0.0;
    for (int k = 0; k < nw; k++) {
        double e = 0.0;
        for (int i = 0; i < w; i++) e += (double)c->pcm[k * w + i] * c->pcm[k * w + i];
        if (e > top) top = e;
    }
    for (int k = 0; k < nw; k++) {
        double e = 0.0;
        for (int i = 0; i < w; i++) e += (double)c->pcm[k * w + i] * c->pcm[k * w + i];
        if (e >= top * 0.04) return k * 10;          /* 실효값의 20% = 에너지의 4% */
    }
    return 0;
}

int snd_voice_onset_ms(int v) { return v >= 0 && v < SND_V_N && G.vclip[v].pcm ? G.vonset[v] : 0; }

/* 조각을 읽는다. 자리는 다른 자료(글꼴 등)처럼 저장소 맨 위에서 본 ui/assets/voice/, 없으면 실행 파일(build/방식/)에서
 * 두 층 올라간 곳의 ui/assets/voice/. 없거나 깨진 조각은 빠진다 */
static void voice_load(void)
{
    char exe[1024], base[1100], path[1200];
    ssize_t k = readlink("/proc/self/exe", exe, sizeof exe - 1);
    base[0] = '\0';
    if (k > 0) {
        exe[k] = '\0';
        char *slash = strrchr(exe, '/');
        if (slash) { *slash = '\0'; snprintf(base, sizeof base, "%s/../../", exe); }
    }
    int got = 0;
    for (int v = 0; v < SND_V_N; v++) {
        snprintf(path, sizeof path, "ui/assets/voice/%s.raw", VFILE[v]);
        if (snd_vclip_load(path, &G.vclip[v]) != 0 && base[0]) {
            snprintf(path, sizeof path, "%sui/assets/voice/%s.raw", base, VFILE[v]);
            snd_vclip_load(path, &G.vclip[v]);
        }
        if (G.vclip[v].pcm) { got++; G.vonset[v] = clip_onset(&G.vclip[v]); }
        else slog("목소리 조각이 없거나 깨짐: ui/assets/voice/%s.raw (그 말은 빠집니다)", VFILE[v]);
    }
    slog("목소리 조각 %d/%d개를 읽음", got, SND_V_N);
}

int snd_voice_ms(int v)
{
    if (v < 0 || v >= SND_V_N || !G.vclip[v].pcm || G.vclip[v].rate <= 0) return 0;
    return (int)((long)G.vclip[v].n * 1000 / G.vclip[v].rate);
}

void snd_say(int v, float pan, float gain, float pitch, int delay_ms)
{
    if (v < 0 || v >= SND_V_N || !G.vclip[v].pcm || !snd_on() || atomic_load(&G.muted)) return;
    if (!(pan >= -1.0f)) pan = -1.0f;
    if (pan > 1.0f) pan = 1.0f;
    if (!(gain >= 0.0f)) gain = 0.0f;
    if (gain > 1.0f) gain = 1.0f;
    int step = (int)lrintf((pitch - 1.0f) * 100.0f), d = delay_ms / 10;
    snd_req_t r = { .kind = (uint8_t)(SND_REQ_VOICE + v), .pan = (int8_t)lrintf(pan * 100.0f), .gain = (uint8_t)lrintf(gain * 255.0f),
                    .step = (int8_t)(step < -50 ? -50 : step > 50 ? 50 : step), .pad = { (uint8_t)(d < 0 ? 0 : d > 255 ? 255 : d) } };
    if (!snd_ring_push(&G.ring, r)) { atomic_fetch_add(&G.dropped, 1); return; }
    atomic_fetch_add(&G.said, 1);
}

void snd_init(int on)
{
    const char *env = getenv("SSP_SOUND");
    if (!on || (env && (strcmp(env, "0") == 0 || strcmp(env, "off") == 0))) return;
    if (atomic_load(&G.inited)) return;
    snd_ring_init(&G.ring);
    atomic_store(&G.stop, 0);
    atomic_store(&G.muted, 0);
    atomic_store(&G.backend, SND_OUT_WAIT);
    atomic_store(&G.bz_at, 0);
    atomic_store(&G.bz_gain, 0);
    atomic_store(&G.bz_pitch, 1000);
    atomic_store(&G.asked, 0);
    atomic_store(&G.sent, 0);
    atomic_store(&G.requests, 0);
    atomic_store(&G.underflows, 0);
    atomic_store(&G.played, 0);
    atomic_store(&G.dropped, 0);
    atomic_store(&G.thinned, 0);
    atomic_store(&G.mute_at, 0);
    for (int i = 0; i < (SND_N + 31) / 32; i++) atomic_store(&G.kinds_seen[i], 0);
    atomic_store(&G.proto, 0);
    G.pid = getpid();
    G.t0 = now_ms();
    log_open();
    atomic_store(&G.said, 0);
    const char *venv = getenv("SSP_VOICE");
    if (G.voice_off || (venv && (strcmp(venv, "0") == 0 || strcmp(venv, "off") == 0))) slog("목소리 끔");
    else voice_load();                               /* 소리 스레드를 띄우기 전에 읽는다(그 스레드는 읽기만 한다) */
    sigset_t all, old;                               /* 소리 스레드는 신호를 받지 않는다 */
    sigfillset(&all);
    pthread_sigmask(SIG_BLOCK, &all, &old);
    int rc = pthread_create(&G.th, NULL, snd_main, NULL);
    pthread_sigmask(SIG_SETMASK, &old, NULL);
    if (rc != 0) {
        slog("소리 스레드를 띄우지 못함(%s)", strerror(rc));
        if (G.log_fd >= 0) close(G.log_fd);
        G.log_fd = -1;
        return;
    }
    atomic_store_explicit(&G.inited, 1, memory_order_release);
}

void snd_test_capture(void)
{
    if (atomic_load(&G.inited)) return;
    snd_ring_init(&G.ring);
    G.pid = getpid();
    G.t0 = now_ms();
    G.capture = 1;
    voice_load();
    atomic_store(&G.backend, SND_OUT_PIPE);
    atomic_store_explicit(&G.inited, 1, memory_order_release);
}

int snd_test_pop(snd_req_t *r) { return G.capture && snd_ring_pop(&G.ring, r); }

void snd_shutdown(void)
{
    if (!atomic_load(&G.inited) || getpid() != G.pid) return;
    if (G.capture) {
        for (int v = 0; v < SND_V_N; v++) snd_vclip_free(&G.vclip[v]);
        atomic_store(&G.inited, 0);
        G.capture = 0;
        return;
    }
    atomic_store(&G.stop, 1);
    pthread_join(G.th, NULL);
    atomic_store(&G.inited, 0);
    char names[1500] = "";
    size_t at = 0;
    for (int k = 0; k < SND_N && at + 64 < sizeof names; k++)
        if (atomic_load(&G.kinds_seen[k / 32]) & (1u << (k % 32)))
            at += (size_t)snprintf(names + at, sizeof names - at, "%s%s", at ? ", " : "", snd_kind_name(k));
    slog("낸 소리 %u개, 종류 %d가지 (%s). 몰려서 줄이거나 버린 것 %u개, 고리가 차서 버린 것 %u개, 낸 말 %u개",
         (unsigned)atomic_load(&G.played), kinds_count(), names, (unsigned)atomic_load(&G.thinned), (unsigned)atomic_load(&G.dropped),
         (unsigned)atomic_load(&G.said));
    for (int v = 0; v < SND_V_N; v++) snd_vclip_free(&G.vclip[v]);
    slog("---- 소리 끔 ----");
    if (G.log_fd >= 0) close(G.log_fd);
    G.log_fd = -1;
}

int snd_on(void)
{
    return atomic_load_explicit(&G.inited, memory_order_acquire) &&
           atomic_load_explicit(&G.backend, memory_order_acquire) != SND_OUT_NONE;
}

static void push(int kind, float pan, float gain, int step, int lvl, int delay_ms)
{
    if (!(pan >= -1.0f)) pan = -1.0f;
    if (pan > 1.0f) pan = 1.0f;
    if (!(gain >= 0.0f)) gain = 0.0f;
    if (gain > 1.0f) gain = 1.0f;
    if (step < -24) step = -24;
    if (step > 24) step = 24;
    if (lvl < 0) lvl = 0;
    if (lvl > 3) lvl = 3;
    snd_req_t r = { .kind = (uint8_t)kind, .pan = (int8_t)lrintf(pan * 100.0f), .gain = (uint8_t)lrintf(gain * 255.0f),
                    .step = (int8_t)step, .lvl = (uint8_t)lvl };
    int d = delay_ms / 10;
    r.pad[0] = (uint8_t)(d < 0 ? 0 : d > 255 ? 255 : d);
    if (!snd_ring_push(&G.ring, r)) { atomic_fetch_add(&G.dropped, 1); return; }
    atomic_fetch_or(&G.kinds_seen[kind / 32], 1u << (kind % 32));
}

void snd_play_at(int kind, float pan, float gain, int step, int lvl, int delay_ms)
{
    if (kind < 0 || kind >= SND_N || !snd_on() || atomic_load(&G.muted)) return;
    push(kind, pan, gain, step, lvl, delay_ms);
}

void snd_play_ex(int kind, float pan, float gain, int step, int lvl)
{
    snd_play_at(kind, pan, gain, step, lvl, 0);
}

void snd_play(int kind, float pan, float gain)
{
    snd_play_ex(kind, pan, gain, 0, 0);
}

/* 이번에 낸 소리의 종류 수 */
static int kinds_count(void)
{
    int n = 0;
    for (int i = 0; i < (SND_N + 31) / 32; i++) n += __builtin_popcount(atomic_load(&G.kinds_seen[i]));
    return n;
}

void snd_river(int on)
{
    if (!atomic_load_explicit(&G.inited, memory_order_acquire)) return;
    atomic_store(&G.rv_at, on ? (long long)now_ms() : 0);
}

void snd_buzz(float pan, float gain, float pitch)
{
    if (!atomic_load_explicit(&G.inited, memory_order_acquire)) return;
    if (!(pan >= -1.0f)) pan = -1.0f;
    if (pan > 1.0f) pan = 1.0f;
    if (!(gain >= 0.0f)) gain = 0.0f;
    if (gain > 1.0f) gain = 1.0f;
    atomic_store(&G.bz_pan, (int)lrintf(pan * 1000.0f));
    atomic_store(&G.bz_gain, (int)lrintf(gain * 1000.0f));
    atomic_store(&G.bz_pitch, (int)lrintf(pitch * 1000.0f));
    atomic_store(&G.bz_at, (long long)now_ms());
}

/* 켜고 끄는 것도 소리로 알린다: 켤 때는 "음소거 켬"을 낸 뒤(MUTE_AT_MS) 조용해지고, 끌 때는 "음소거 끔"이 난다 */
#define MUTE_AT_MS 160
int snd_mute_toggle(void)
{
    if (!atomic_load(&G.inited)) return 0;
    int now_muted = !atomic_load(&G.muted);
    if (now_muted) {
        atomic_store(&G.mute_at, (long long)now_ms() + MUTE_AT_MS);
        if (snd_on()) push(SND_MUTE_ON, 0.0f, 0.8f, 0, 0, 0);
        atomic_store(&G.muted, 1);
    } else {
        atomic_store(&G.muted, 0);
        if (snd_on()) push(SND_MUTE_OFF, 0.0f, 0.8f, 0, 0, 0);
    }
    return now_muted;
}

const char *snd_output(int wait_ms)
{
    if (!atomic_load_explicit(&G.inited, memory_order_acquire)) return "꺼짐";
    for (int64_t until = now_ms() + wait_ms;
         atomic_load_explicit(&G.backend, memory_order_acquire) == SND_OUT_WAIT && now_ms() < until;)
        nanosleep(&(struct timespec){ 0, 10 * 1000000L }, NULL);
    if (atomic_load_explicit(&G.backend, memory_order_acquire) == SND_OUT_WAIT) return "찾는 중";
    static char copy[sizeof G.out];                  /* 부르는 쪽(한 스레드)이 읽는 사이에 소리 스레드가 고쳐 써도 되게 베낀다 */
    pthread_mutex_lock(&G.out_mu);
    memcpy(copy, G.out, sizeof copy);
    pthread_mutex_unlock(&G.out_mu);
    return copy;
}

snd_stats_t snd_stats(void)
{
    snd_stats_t s = {
        .backend = atomic_load(&G.backend), .proto = atomic_load(&G.proto), .asked = atomic_load(&G.asked),
        .sent = atomic_load(&G.sent), .requests = atomic_load(&G.requests), .underflows = atomic_load(&G.underflows),
        .tlength = atomic_load(&G.tlength), .minreq = atomic_load(&G.minreq), .played = atomic_load(&G.played),
        .dropped = atomic_load(&G.dropped),
    };
    return s;
}
