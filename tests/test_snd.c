/* 효과음(ui/snd.h)을 소리 서버 없이 본다.
 *   합성     주파수와 길이대로 표본이 나오는가, 미끄러지는가, 섞어도 넘쳐 뒤집히지 않는가, 좌우 위치대로 좌우 음량이 다른가,
 *            종류마다 소리가 나고 3초 안에 끝나며 기본 음량에서 꼭대기가 최대의 절반 아래인가
 *   좌우     시선에서 본 왼쪽, 오른쪽, 앞, 뒤
 *   고리     차면 버리고 막히지 않는다. 꺼내는 차례가 넣은 차례다. 넣는 스레드와 꺼내는 스레드가 따로여도 된다
 *   꾸러미   AUTH, SET_CLIENT_NAME, CREATE_PLAYBACK_STREAM의 바이트가 PulseAudio의 규약(src/pulsecore/tagstruct.c,
 *            protocol-native.c의 command_auth, command_create_playback_stream이 읽는 차례)과 같은가. 답을 읽는가
 *   내보내기 서버가 없고 플레이어도 없으면 "없음"으로 조용히 간다. 서버가 없고 paplay가 있으면 그것을 띄워 표본을 흘리고,
 *            끝내면 자식이 남지 않는다(가짜 paplay: tests/fake_paplay.c) */
#include "ui/snd.h"
#include "ui/snd_cue.h"
#include "ui/fx_big.h"
#include "ui/fx_end.h"
#include "ui/hd.h"
#include "t.h"

#include <errno.h>
#include <math.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#ifndef FAKE_DIR
#define FAKE_DIR "build/dev/tests"
#endif

static int16_t buf[SND_RATE * 2 * 4];

static int crossings(const int16_t *s, int from, int to, int ch)    /* 부호가 바뀐 수(0은 앞의 부호를 잇는다) */
{
    int n = 0, sign = 0;
    for (int i = from; i < to; i++) {
        int v = s[i * 2 + ch], g = v > 0 ? 1 : (v < 0 ? -1 : 0);
        if (g && sign && g != sign) n++;
        if (g) sign = g;
    }
    return n;
}

static int peak(const int16_t *s, int from, int to, int ch)
{
    int m = 0;
    for (int i = from; i < to; i++) { int v = abs(s[i * 2 + ch]); if (v > m) m = v; }
    return m;
}

static void test_synth(void)
{
    snd_mix_t m;
    /* 441Hz 사각파 100ms(4410표본): 한 주기에 부호가 두 번 바뀐다 -> 44주기, 88번 안팎. 그 뒤로는 0이다 */
    snd_mix_init(&m);
    m.master = 1.0f;
    snd_note_t sq = { .dur_ms = 100, .wave = SND_W_SQ50, .env = SND_E_FLAT, .f0 = 441.0f, .f1 = 441.0f, .vol = 0.5f };
    snd_mix_note(&m, &sq, 0.0f, 1.0f);
    T_EQ_INT(snd_mix_busy(&m), 1);
    snd_mix_render(&m, buf, 8820);
    int c = crossings(buf, 0, 4410, 0);
    T_CHECK(c >= 86 && c <= 89);
    T_CHECK(peak(buf, 0, 4410, 0) > 8000);
    T_EQ_INT(peak(buf, 4410, 8820, 0), 0);
    T_EQ_INT(peak(buf, 4410, 8820, 1), 0);
    T_EQ_INT(snd_mix_busy(&m), 0);

    /* 시작 때(at_ms): 50ms 뒤에 나온다 */
    snd_mix_init(&m);
    m.master = 1.0f;
    snd_note_t late = sq;
    late.at_ms = 50;
    snd_mix_note(&m, &late, 0.0f, 1.0f);
    snd_mix_render(&m, buf, 8820);
    T_EQ_INT(peak(buf, 0, 2205, 0), 0);
    T_CHECK(peak(buf, 2205, 2205 + 4410, 0) > 8000);

    /* 미끄러짐: 400Hz에서 1600Hz로 400ms. 끝의 50ms가 처음의 50ms보다 훨씬 자주 바뀐다 */
    snd_mix_init(&m);
    m.master = 1.0f;
    snd_note_t gl = { .dur_ms = 400, .wave = SND_W_SQ50, .env = SND_E_FLAT, .f0 = 400.0f, .f1 = 1600.0f, .vol = 0.5f };
    snd_mix_note(&m, &gl, 0.0f, 1.0f);
    snd_mix_render(&m, buf, 17640);
    int a = crossings(buf, 0, 2205, 0), b = crossings(buf, 17640 - 2205, 17640, 0);
    T_CHECK(a >= 38 && a <= 52);                     /* 400~480Hz의 50ms */
    T_CHECK(b >= 140 && b <= 162);                   /* 1330~1600Hz의 50ms */

    /* 넘침: 같은 사각파 여덟을 같이 내면 최대 가까이에서 눌린다. 뒤집혀 음수가 되지 않는다 */
    snd_mix_init(&m);
    m.master = 1.0f;
    snd_note_t loud = sq;
    loud.vol = 1.0f;
    for (int i = 0; i < 8; i++) snd_mix_note(&m, &loud, 0.0f, 1.0f);
    snd_mix_render(&m, buf, 4410);
    T_CHECK(peak(buf, 0, 4410, 0) >= 32000);
    int flipped = 0;
    for (int i = 0; i < 50; i++) flipped += buf[i * 2] < 0;    /* 첫 반 주기(50표본)는 모두 위 */
    T_EQ_INT(flipped, 0);
    T_EQ_INT(snd_clip(2.0f), 32767);
    T_EQ_INT(snd_clip(-2.0f), -32767);
    T_EQ_INT(snd_clip(0.0f), 0);
    T_CHECK(abs(snd_clip(0.5f) - 16384) <= 1);

    /* 좌우: 왼쪽 끝이면 오른쪽은 0, 조금 오른쪽이면 오른쪽이 크다 */
    snd_mix_init(&m);
    m.master = 1.0f;
    snd_mix_note(&m, &sq, -1.0f, 1.0f);
    snd_mix_render(&m, buf, 4410);
    T_CHECK(peak(buf, 0, 4410, 0) > 8000);
    T_EQ_INT(peak(buf, 0, 4410, 1), 0);
    snd_mix_init(&m);
    m.master = 1.0f;
    snd_mix_note(&m, &sq, 0.5f, 1.0f);
    snd_mix_render(&m, buf, 4410);
    T_CHECK(peak(buf, 0, 4410, 1) > peak(buf, 0, 4410, 0) * 2);
    float l, r;
    snd_pan_gains(0.0f, &l, &r);
    T_CHECK(fabsf(l - 0.7071f) < 0.01f && fabsf(r - 0.7071f) < 0.01f);
    snd_pan_gains(-1.0f, &l, &r);
    T_CHECK(fabsf(l - 1.0f) < 0.001f && r < 0.001f);
    snd_pan_gains(1.0f, &l, &r);
    T_CHECK(l < 0.001f && fabsf(r - 1.0f) < 0.001f);
    snd_pan_gains(5.0f, &l, &r);                     /* 넘는 값은 끝으로 */
    T_CHECK(l < 0.001f && fabsf(r - 1.0f) < 0.001f);

    /* 종류마다: 소리가 나고, 3초 안에 끝나고, 기본 음량에서 소리 하나의 꼭대기가 최대의 절반 아래다(크지 않게) */
    for (int k = 0; k < SND_N; k++) {
        const snd_note_t *ns;
        T_CHECK(snd_kind_notes(k, &ns) > 0);
        T_CHECK(snd_kind_name(k) && snd_kind_name(k)[0]);
        snd_mix_init(&m);
        snd_mix_start(&m, k, 0.0f, 1.0f);
        snd_mix_render(&m, buf, SND_RATE * 4);
        int pk = peak(buf, 0, SND_RATE * 4, 0) > peak(buf, 0, SND_RATE * 4, 1) ? peak(buf, 0, SND_RATE * 4, 0) : peak(buf, 0, SND_RATE * 4, 1);
        if (!(pk > 600 && pk < 16384)) printf("  %s: 꼭대기 %d\n", snd_kind_name(k), pk);
        T_CHECK(pk > 600 && pk < 16384);
        T_EQ_INT(snd_mix_busy(&m), 0);
    }
    T_CHECK(snd_kind_notes(SND_N, NULL) == 0);
    T_CHECK(SND_N >= 90);                            /* 처음 33가지에서 늘렸다 */

    /* 날갯소리: 오른쪽에 있으면 오른쪽이 크고, gain 0이면 잦아들어 조용해진다. 소리가 튀지 않게 천천히 따라간다 */
    snd_mix_init(&m);
    snd_mix_buzz(&m, 0.9f, 1.0f, 1.0f);
    snd_mix_render(&m, buf, SND_RATE / 2);
    int bl = peak(buf, SND_RATE / 4, SND_RATE / 2, 0), br = peak(buf, SND_RATE / 4, SND_RATE / 2, 1);
    T_CHECK(br > 300 && br > bl * 3);
    T_CHECK(peak(buf, 0, 20, 1) < br / 4);           /* 처음 20표본은 아직 작다(갑자기 켜지지 않는다) */
    snd_mix_buzz(&m, 0.9f, 0.0f, 1.0f);
    snd_mix_render(&m, buf, SND_RATE / 2);
    T_CHECK(peak(buf, SND_RATE / 4, SND_RATE / 2, 1) < 20);
    snd_mix_buzz(&m, -0.9f, 1.0f, 1.0f);             /* 왼쪽으로 옮김 */
    snd_mix_render(&m, buf, SND_RATE / 2);
    T_CHECK(peak(buf, SND_RATE / 4, SND_RATE / 2, 0) > peak(buf, SND_RATE / 4, SND_RATE / 2, 1) * 3);
}

static void test_pan_toward(void)
{
    const float PI = 3.14159265f;
    /* 시선 0(+x를 본다). y가 아래로 느는 좌표에서 +y는 오른쪽이다 */
    T_CHECK(fabsf(snd_pan_toward(5.0f, 0.0f, 0.0f)) < 0.01f);          /* 바로 앞 */
    T_CHECK(snd_pan_toward(0.0f, 3.0f, 0.0f) > 0.99f);                 /* 오른쪽 */
    T_CHECK(snd_pan_toward(0.0f, -3.0f, 0.0f) < -0.99f);               /* 왼쪽 */
    T_CHECK(fabsf(snd_pan_toward(-4.0f, 0.0f, 0.0f)) < 0.01f);         /* 바로 뒤 */
    T_CHECK(snd_pan_toward(1.0f, 1.0f, 0.0f) > 0.6f);                  /* 오른쪽 앞 */
    /* 고개를 오른쪽으로 90도 돌리면(+y를 본다) 앞에 있던 +x의 것이 왼쪽이 된다 */
    T_CHECK(snd_pan_toward(5.0f, 0.0f, PI / 2.0f) < -0.99f);
    T_CHECK(snd_pan_toward(5.0f, 0.0f, -PI / 2.0f) > 0.99f);
    T_CHECK(fabsf(snd_pan_toward(0.0f, 0.0f, 1.0f)) < 0.01f);          /* 같은 자리 */
}

/* ---- 고리 ---- */
static snd_ring_t ring;
static void *consumer(void *arg)
{
    (void)arg;
    int want = 0, bad = 0;
    struct timespec ts = { 0, 100000 };
    while (want < 20000) {
        snd_req_t r;
        if (snd_ring_pop(&ring, &r)) {
            int v = r.kind | (r.gain << 8);
            if (v != (want & 0xffff)) bad++;
            want++;
        } else {
            nanosleep(&ts, NULL);
        }
    }
    return (void *)(long)bad;
}

static void test_ring(void)
{
    snd_ring_t q;
    snd_ring_init(&q);
    snd_req_t r = { 0 };
    for (int i = 0; i < SND_RING; i++) { r.kind = (uint8_t)i; T_EQ_INT(snd_ring_push(&q, r), 1); }
    r.kind = 200;
    T_EQ_INT(snd_ring_push(&q, r), 0);               /* 가득: 버리고 곧바로 돌아온다 */
    for (int i = 0; i < SND_RING; i++) { T_EQ_INT(snd_ring_pop(&q, &r), 1); T_EQ_INT(r.kind, i); }
    T_EQ_INT(snd_ring_pop(&q, &r), 0);
    r.kind = 7;
    T_EQ_INT(snd_ring_push(&q, r), 1);
    T_EQ_INT(snd_ring_pop(&q, &r), 1);
    T_EQ_INT(r.kind, 7);

    /* 꺼내는 스레드가 따로: 차면 넣는 쪽이 같은 것을 다시 넣어 본다. 꺼낸 차례가 넣은 차례다 */
    snd_ring_init(&ring);
    pthread_t th;
    pthread_create(&th, NULL, consumer, NULL);
    struct timespec ts = { 0, 50000 };
    for (int i = 0; i < 20000;) {
        snd_req_t x = { .kind = (uint8_t)(i & 0xff), .gain = (uint8_t)((i >> 8) & 0xff) };
        if (snd_ring_push(&ring, x)) i++;
        else nanosleep(&ts, NULL);
    }
    void *bad;
    pthread_join(th, &bad);
    T_EQ_INT((long)bad, 0);
}

/* ---- 꾸러미 ---- */
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

static void test_packets(void)
{
    pa_pkt_t p;
    uint8_t cookie[PA_COOKIE];
    for (int i = 0; i < PA_COOKIE; i++) cookie[i] = (uint8_t)i;
    /* AUTH: 'L' 8, 'L' tag, 'L' 판, 'x' 256 쿠키. 몸 15 + 1 + 4 + 256 = 276바이트 */
    size_t n = pa_build_auth(&p, 0, 32, cookie);
    T_EQ_INT(n, PA_HDR + 276);
    T_EQ_INT(be32(p.b), 276);
    T_EQ_INT(be32(p.b + 4), 0xffffffffu);
    T_EQ_INT(be32(p.b + 8), 0);
    T_EQ_INT(be32(p.b + 12), 0);
    T_EQ_INT(be32(p.b + 16), 0);
    const uint8_t *b = p.b + PA_HDR;
    T_EQ_INT(b[0], 'L'); T_EQ_INT(be32(b + 1), 8);
    T_EQ_INT(b[5], 'L'); T_EQ_INT(be32(b + 6), 0);
    T_EQ_INT(b[10], 'L'); T_EQ_INT(be32(b + 11), 32);  /* 판. 공유 메모리 표시(맨 위 두 비트)는 세우지 않는다 */
    T_EQ_INT(b[15], 'x'); T_EQ_INT(be32(b + 16), 256);
    T_EQ_INT(b[20], 0); T_EQ_INT(b[20 + 255], 255);

    /* SET_CLIENT_NAME(판 13부터): 'P' 다음에 열쇠 글자열, 'L' 값의 길이(끝의 0까지), 'x' 값, 끝에 'N' */
    n = pa_build_client_name(&p, 1, "AB");
    b = p.b + PA_HDR;
    static const uint8_t want_cn[] = {
        'L', 0, 0, 0, 9, 'L', 0, 0, 0, 1, 'P',
        't', 'a', 'p', 'p', 'l', 'i', 'c', 'a', 't', 'i', 'o', 'n', '.', 'n', 'a', 'm', 'e', 0,
        'L', 0, 0, 0, 3, 'x', 0, 0, 0, 3, 'A', 'B', 0, 'N' };
    T_EQ_INT(n, PA_HDR + sizeof want_cn);
    T_EQ_INT(be32(p.b), sizeof want_cn);
    T_CHECK(memcmp(b, want_cn, sizeof want_cn) == 0);

    /* CREATE_PLAYBACK_STREAM, 판 32: 서버의 command_create_playback_stream이 읽는 차례 그대로 */
    n = pa_build_create_playback(&p, 2, 32, 44100, 10584, 1764);
    b = p.b + PA_HDR;
    size_t len = n - PA_HDR, i = 0;
    T_EQ_INT(be32(p.b), len);
#define TAG(c) do { T_EQ_INT(b[i], (c)); i++; } while (0)
#define U32(v) do { TAG('L'); T_EQ_INT(be32(b + i), (v)); i += 4; } while (0)
    U32(3); U32(2);
    TAG('a'); T_EQ_INT(b[i], 3); T_EQ_INT(b[i + 1], 2); T_EQ_INT(be32(b + i + 2), 44100); i += 6;   /* S16LE, 2통로 */
    TAG('m'); T_EQ_INT(b[i], 2); T_EQ_INT(b[i + 1], 1); T_EQ_INT(b[i + 2], 2); i += 3;               /* 앞 왼쪽, 앞 오른쪽 */
    U32(0xffffffffu);                                 /* 장치 번호: 기본 */
    TAG('N');                                         /* 장치 이름: 기본 */
    U32(0xffffffffu);                                 /* maxlength: 서버가 정함 */
    TAG('0');                                         /* corked */
    U32(10584); U32(0xffffffffu); U32(1764); U32(0);  /* tlength, prebuf, minreq, syncid */
    TAG('v'); T_EQ_INT(b[i], 2); T_EQ_INT(be32(b + i + 1), 0x10000); T_EQ_INT(be32(b + i + 5), 0x10000); i += 9;
    for (int k = 0; k < 7; k++) TAG('0');             /* 판 12: no_remap .. variable_rate */
    TAG('0'); TAG('1');                               /* 판 13: muted, adjust_latency */
    TAG('P');
    while (i < len && b[i] != 'N') {                  /* 속성: 't' 열쇠, 'L' 길이, 'x' 값 */
        TAG('t'); while (i < len && b[i]) i++; i++;
        TAG('L'); uint32_t vl = be32(b + i); i += 4;
        TAG('x'); T_EQ_INT(be32(b + i), vl); i += 4 + vl;
    }
    TAG('N');
    TAG('0'); TAG('0');                               /* 판 14: volume_set, early_requests */
    TAG('0'); TAG('0'); TAG('0');                     /* 판 15: muted_set, dont_inhibit_auto_suspend, fail_on_suspend */
    TAG('0');                                         /* 판 17: relative_volume */
    TAG('0');                                         /* 판 18: passthrough */
    TAG('B'); T_EQ_INT(b[i], 0); i++;                 /* 판 21: 형식 수 0(표본 꼴을 쓴다) */
    T_EQ_INT(i, len);
#undef TAG
#undef U32
    T_CHECK(memmem(b, len, "media.name", 10) != NULL);

    /* 판이 낮으면 그 판의 칸만: 판 13이면 판 14부터의 칸이 없다 */
    size_t n13 = pa_build_create_playback(&p, 2, 13, 44100, 10584, 1764);
    T_EQ_INT(n13, n - 9);                             /* 참거짓 7개('0' x7)와 'B' 0 (2바이트)이 없다 */

    /* 읽기: REQUEST 꾸러미의 몸 */
    static const uint8_t req[] = { 'L', 0, 0, 0, 61, 'L', 0xff, 0xff, 0xff, 0xff, 'L', 0, 0, 0, 5, 'L', 0, 0, 0x10, 0 };
    pa_rd_t rd = { req, sizeof req, 0 };
    uint32_t cmd, tag, ch, bytes;
    T_EQ_INT(pa_get_u32(&rd, &cmd), 0);
    T_EQ_INT(pa_get_u32(&rd, &tag), 0);
    T_EQ_INT(pa_get_u32(&rd, &ch), 0);
    T_EQ_INT(pa_get_u32(&rd, &bytes), 0);
    T_EQ_INT(cmd, 61); T_EQ_INT(tag, 0xffffffffu); T_EQ_INT(ch, 5); T_EQ_INT(bytes, 4096);
    T_EQ_INT(pa_get_u32(&rd, &cmd), -1);             /* 끝 */
    /* 건너뛰기: 표본 꼴, 통로 배치, 글자열, 참거짓, 'U' */
    static const uint8_t mix[] = { 'a', 3, 2, 0, 0, 0xac, 0x44, 'm', 2, 1, 2, 't', 'x', 0, '1',
                                   'U', 0, 0, 0, 0, 0, 0, 0x27, 0x10, 'L', 0, 0, 0, 9 };
    rd = (pa_rd_t){ mix, sizeof mix, 0 };
    T_EQ_INT(pa_skip(&rd), 0); T_EQ_INT(pa_skip(&rd), 0); T_EQ_INT(pa_skip(&rd), 0); T_EQ_INT(pa_skip(&rd), 0);
    uint64_t us;
    T_EQ_INT(pa_get_usec(&rd, &us), 0);
    T_EQ_INT(us, 10000);
    T_EQ_INT(pa_get_u32(&rd, &cmd), 0);
    T_EQ_INT(cmd, 9);
    static const uint8_t cut[] = { 'L', 0, 0 };      /* 잘린 값 */
    rd = (pa_rd_t){ cut, sizeof cut, 0 };
    T_EQ_INT(pa_get_u32(&rd, &cmd), -1);

    /* 표본 꾸러미의 머리: 길이, 통로 번호, 자리 0, 표시 0(이어 붙임) */
    uint8_t h[PA_HDR];
    pa_head(h, 1764, 3);
    T_EQ_INT(be32(h), 1764); T_EQ_INT(be32(h + 4), 3); T_EQ_INT(be32(h + 8), 0); T_EQ_INT(be32(h + 12), 0); T_EQ_INT(be32(h + 16), 0);
}

/* ---- 내보내기: 서버 없이 ---- */
static int64_t now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static void test_output(void)
{
    char dir[] = "/tmp/ssp_snd_XXXXXX", link[128], out[160], logp[160], path[600], got[4096] = "";
    if (!mkdtemp(dir)) { T_CHECK(0); return; }
    snprintf(link, sizeof link, "%s/paplay", dir);
    snprintf(out, sizeof out, "%s/played", dir);
    snprintf(logp, sizeof logp, "%s/sound.log", dir);
    char fake[4096];                                 /* realpath는 PATH_MAX만큼을 받는다 */
    if (!realpath(FAKE_DIR "/fake_paplay", fake)) { printf("  가짜 paplay가 없습니다: %s\n", FAKE_DIR "/fake_paplay"); T_CHECK(0); return; }
    T_EQ_INT(symlink(fake, link), 0);
    const char *old_path = getenv("PATH");
    char *keep_path = old_path ? strdup(old_path) : NULL;

    /* 서버 자리가 없는 곳이고 PATH에 플레이어가 없다: 없음. snd_play는 그대로 돌아온다 */
    setenv("PULSE_SERVER", "unix:/nonexistent/ssp/native", 1);
    setenv("PATH", "/nonexistent/ssp", 1);
    setenv("SSP_SOUND_LOG", logp, 1);
    setenv("FAKE_PAPLAY_OUT", out, 1);
    snd_init(1);
    T_CHECK(strstr(snd_output(3000), "없음") != NULL);
    T_EQ_INT(snd_stats().backend, SND_OUT_NONE);
    int64_t t0 = now_ms();
    for (int i = 0; i < 1000; i++) snd_play(SND_GAIN, 0.0f, 1.0f);
    T_CHECK(now_ms() - t0 < 200);
    T_EQ_INT(snd_on(), 0);
    snd_shutdown();

    /* PATH에 paplay가 있다: 그것을 띄워 표준 입력으로 흘린다 */
    snprintf(path, sizeof path, "%s:/usr/bin:/bin", dir);
    setenv("PATH", path, 1);
    snd_init(1);
    const char *o = snd_output(3000);
    T_CHECK(strstr(o, "paplay") != NULL);
    T_EQ_INT(snd_stats().backend, SND_OUT_PIPE);
    T_EQ_INT(snd_on(), 1);
    snd_play(SND_WIN, -0.5f, 1.0f);
    snd_buzz(0.3f, 0.5f, 1.0f);
    struct timespec ts = { 0, 400 * 1000000L };
    nanosleep(&ts, NULL);
    snd_stats_t st = snd_stats();
    T_CHECK(st.sent >= 30000);                       /* 0.4초면 7만 바이트쯤(파이프가 다 받는 만큼) */
    T_CHECK(st.played >= 1);
    T_EQ_INT(snd_mute_toggle(), 1);
    T_EQ_INT(snd_mute_toggle(), 0);
    snd_shutdown();
    /* 자식이 남지 않았다(거두었다) */
    errno = 0;
    T_CHECK(waitpid(-1, NULL, WNOHANG) == -1 && errno == ECHILD);
    /* 가짜 paplay가 적은 것: 받은 인자와 바이트 수 */
    for (int i = 0; i < 50; i++) {
        FILE *f = fopen(out, "r");
        if (f) { size_t k = fread(got, 1, sizeof got - 1, f); got[k] = '\0'; fclose(f); }
        if (strstr(got, "bytes=")) break;
        nanosleep(&(struct timespec){ 0, 20 * 1000000L }, NULL);
    }
    T_CHECK(strstr(got, "--raw") != NULL);
    T_CHECK(strstr(got, "--format=s16le") != NULL);
    T_CHECK(strstr(got, "--rate=44100") != NULL);
    T_CHECK(strstr(got, "--channels=2") != NULL);
    const char *bs = strstr(got, "bytes=");
    T_CHECK(bs && atol(bs + 6) >= 30000);
    struct stat lst;
    T_CHECK(stat(logp, &lst) == 0 && lst.st_size > 0);  /* 무엇으로 붙었는지 로그에 적었다 */

    if (keep_path) { setenv("PATH", keep_path, 1); free(keep_path); }
    unsetenv("PULSE_SERVER");
    unsetenv("SSP_SOUND_LOG");
    unlink(link);
    unlink(out);
    unlink(logp);
    rmdir(dir);
}

/* ---- 다양함과 균형 ---- */
static int16_t buf2[SND_RATE * 2 * 2];

static int differ(const int16_t *a, const int16_t *b, int frames)
{
    int n = 0;
    for (int i = 0; i < frames * 2; i++) n += a[i] != b[i];
    return n;
}

/* 같은 소리를 두 번 내면 표본이 다르다(변형을 번갈아 고르고, 높이를 흔든다) */
static void test_variation(void)
{
    static const int kinds[] = { SND_STEP, SND_ROCK_LAND, SND_SWAT_SLAM, SND_LOSS, SND_BOSS_STEP, SND_CLOCK, SND_FOOD_YUM,
                                 SND_OAR, SND_WEB_STEP, SND_MENU, SND_SWING };
    for (size_t i = 0; i < sizeof kinds / sizeof kinds[0]; i++) {
        int ms = snd_kind_ms(kinds[i]) > 60 ? snd_kind_ms(kinds[i]) : 60, fr = ms * SND_RATE / 1000;   /* 그 소리의 길이만큼 견준다 */
        snd_mix_t m;
        snd_mix_init(&m);
        T_EQ_INT(snd_mix_play(&m, kinds[i], 0.0f, 1.0f, 0, 0), 1);
        snd_mix_render(&m, buf, fr);
        T_EQ_INT(snd_mix_play(&m, kinds[i], 0.0f, 1.0f, 0, 0), 1);
        snd_mix_render(&m, buf2, fr);
        int d = differ(buf, buf2, fr);
        if (d < fr / 10) printf("  %s: 두 번째가 거의 같다(%d)\n", snd_kind_name(kinds[i]), d);
        T_CHECK(d >= fr / 10);
    }
    /* 변형이 둘 이상인 종류는 낼 때마다 번갈아 고른다 */
    snd_mix_t m;
    snd_mix_init(&m);
    for (int k = 0; k < 4; k++) { snd_mix_play(&m, SND_STEP, 0.0f, 1.0f, 0, 0); snd_mix_render(&m, buf, SND_RATE / 10); }
    T_EQ_INT(m.cnt[SND_STEP], 4);
    T_CHECK(snd_kind_vars(SND_STEP) == 2 && snd_kind_vars(SND_WIN) == 1);
}

/* 높이: step을 올리면 빨라지고, 연속 득점의 음은 음계를 타고 오른다. 세기가 크면 음이 더 붙는다 */
static void test_step_and_level(void)
{
    int c[3], steps[3] = { 0, 7, 12 };
    for (int k = 0; k < 3; k++) {
        snd_mix_t m;
        snd_mix_init(&m);
        snd_mix_play(&m, SND_GAIN, 0.0f, 1.0f, steps[k], 0);
        snd_mix_render(&m, buf, SND_RATE / 25);      /* 40ms */
        c[k] = crossings(buf, 0, SND_RATE / 25, 0);
    }
    T_CHECK(c[1] > c[0] && c[2] > c[1]);
    T_CHECK(c[2] > c[0] * 17 / 10 && c[2] < c[0] * 23 / 10);   /* 한 옥타브: 두 배쯤 */
    for (int n = 1; n < 11; n++) T_CHECK(snd_cue_run_step(n + 1) > snd_cue_run_step(n));
    T_EQ_INT(snd_cue_run_step(1), 0);
    T_EQ_INT(snd_cue_run_step(8), 12);
    T_CHECK(snd_cue_run_step(50) <= 17);             /* 끝없이 오르지 않는다 */
    T_EQ_INT(snd_cue_run_step(12), 0);               /* 꼭대기 다음은 처음 음으로 돌아간다 */
    T_EQ_INT(snd_cue_run_step(13), snd_cue_run_step(2));
    /* PERFECT: 5, 10, 15...번째만 세기가 있고(목소리도 그때만), 10의 배수가 더 화려하다 */
    int loud = 0;
    for (int n = 1; n <= 20; n++) loud += snd_cue_judge_lvl(n) > 0;
    T_EQ_INT(loud, 4);
    T_EQ_INT(snd_cue_judge_lvl(4), 0);
    T_EQ_INT(snd_cue_judge_lvl(5), 1);
    T_EQ_INT(snd_cue_judge_lvl(10), 2);
    /* 매번 나는 도장은 짧고(0.2초 안), 고비의 도장은 음이 더 붙고 길다. 쿵은 step으로 옮겨지지 않는다 */
    {
        snd_mix_t a, b2;
        snd_mix_init(&a);
        snd_mix_init(&b2);
        snd_mix_play(&a, SND_STAMP_PERFECT, 0.0f, 1.0f, 0, 0);
        snd_mix_play(&b2, SND_STAMP_PERFECT, 0.0f, 1.0f, 0, 2);
        T_CHECK(snd_mix_busy(&b2) > snd_mix_busy(&a) + 2);
        int la = 0;
        for (int i = 0; i < SND_VOICES; i++)
            if (a.v[i].on && a.v[i].n.at_ms + a.v[i].n.dur_ms > la) la = a.v[i].n.at_ms + a.v[i].n.dur_ms;
        T_CHECK(la <= 200);
        snd_mix_init(&a);
        snd_mix_play(&a, SND_STAMP_PERFECT, 0.0f, 1.0f, 12, 0);
        int fixed = 0;
        for (int i = 0; i < SND_VOICES; i++) fixed += a.v[i].on && a.v[i].n.fixed && fabsf(a.v[i].n.f0 - 150.0f) < 0.01f;
        T_EQ_INT(fixed, 1);
    }
    snd_mix_t a, b;
    snd_mix_init(&a);
    snd_mix_init(&b);
    snd_mix_play(&a, SND_GAIN, 0.0f, 1.0f, 0, 0);
    snd_mix_play(&b, SND_GAIN, 0.0f, 1.0f, 0, 2);
    T_CHECK(snd_mix_busy(&b) > snd_mix_busy(&a));   /* 큰 점수는 반짝임과 분산 화음이 더 붙는다 */
}

/* 게임마다 같은 사건의 소리가 다르다 */
static void test_palette(void)
{
    static const struct { const char *title; int pal; } T[] = {
        { "돌 피하기", SND_PAL_ROCK }, { "파리채 피하기", SND_PAL_SWAT }, { "음식 골라 먹기", SND_PAL_FOOD },
        { "플래핑 플라이", SND_PAL_FLAP }, { "거미줄 탈출", SND_PAL_WEB }, { "보트 탈출", SND_PAL_BOAT },
        { "초파리 추격", SND_PAL_RUN }, { "연장전", SND_PAL_NONE }, { "", SND_PAL_NONE },
    };
    for (size_t i = 0; i < sizeof T / sizeof T[0]; i++) T_EQ_INT(snd_pal_of(T[i].title), T[i].pal);
    T_EQ_INT(snd_pal_of(NULL), SND_PAL_NONE);
    /* 점수를 얻음(8점)과 잃음: 소리가 있는 묶음끼리 모두 다른 종류다 */
    int gains[SND_PAL_N], losses[SND_PAL_N], ng = 0, nl = 0;
    for (int p = 0; p < SND_PAL_N; p++) {
        int g = snd_cue_gain_kind(p, 8), l = snd_cue_loss_kind(p);
        if (g >= 0) gains[ng++] = g;
        if (p != SND_PAL_ROCK && p != SND_PAL_BOAT && p != SND_PAL_RUN) losses[nl++] = l;
    }
    T_CHECK(ng >= 6 && nl >= 5);
    for (int i = 0; i < ng; i++) for (int j = i + 1; j < ng; j++) T_CHECK(gains[i] != gains[j]);
    for (int i = 0; i < nl; i++) for (int j = i + 1; j < nl; j++) T_CHECK(losses[i] != losses[j]);
    /* 점수의 크기로 사건을 가린다: 돌 +2 쿵, +4 스침, 파리채 +6.5 탁, +8.5 휙, 음식 +4 피함, +8 냠 */
    T_EQ_INT(snd_cue_gain_kind(SND_PAL_ROCK, 2), SND_ROCK_LAND);
    T_EQ_INT(snd_cue_gain_kind(SND_PAL_ROCK, 4), SND_ROCK_GRAZE);
    T_EQ_INT(snd_cue_gain_kind(SND_PAL_SWAT, 7), SND_SWAT_SLAM);
    T_EQ_INT(snd_cue_gain_kind(SND_PAL_SWAT, 9), SND_SWAT_NEAR);
    T_EQ_INT(snd_cue_gain_kind(SND_PAL_FOOD, 4), SND_FOOD_SKIP);
    T_EQ_INT(snd_cue_gain_kind(SND_PAL_FOOD, 8), SND_FOOD_YUM);
    T_EQ_INT(snd_cue_gain_kind(SND_PAL_BOAT, 1), -1);      /* 시간에 따라 오르는 점수에는 소리가 없다 */
    /* 그리고 실제 표본도 다르다 */
    snd_mix_t a, b;
    snd_mix_init(&a);
    snd_mix_init(&b);
    snd_mix_play(&a, snd_cue_gain_kind(SND_PAL_FOOD, 8), 0.0f, 1.0f, 0, 0);
    snd_mix_play(&b, snd_cue_gain_kind(SND_PAL_FLAP, 8), 0.0f, 1.0f, 0, 0);
    snd_mix_render(&a, buf, SND_RATE / 4);
    snd_mix_render(&b, buf2, SND_RATE / 4);
    T_CHECK(differ(buf, buf2, SND_RATE / 4) > SND_RATE / 8);
}

/* 좌우: 소리의 자리와 음마다의 자리(휙은 오른쪽에서 왼쪽으로 지나간다) */
static void test_stereo(void)
{
    snd_mix_t m;
    snd_mix_init(&m);
    snd_mix_play(&m, SND_OAR, -0.7f, 1.0f, 0, 0);    /* 왼쪽 노 */
    snd_mix_render(&m, buf, SND_RATE / 5);
    T_CHECK(peak(buf, 0, SND_RATE / 5, 0) > peak(buf, 0, SND_RATE / 5, 1) * 2);
    snd_mix_init(&m);
    snd_mix_play(&m, SND_OAR, 0.7f, 1.0f, 0, 0);     /* 오른쪽 노 */
    snd_mix_render(&m, buf, SND_RATE / 5);
    T_CHECK(peak(buf, 0, SND_RATE / 5, 1) > peak(buf, 0, SND_RATE / 5, 0) * 2);
    snd_mix_init(&m);
    snd_mix_play(&m, SND_SWING, 0.0f, 1.0f, 0, 0);
    snd_mix_render(&m, buf, SND_RATE / 5);
    int a0 = SND_RATE * 20 / 1000, a1 = SND_RATE * 40 / 1000, b0 = SND_RATE * 150 / 1000, b1 = SND_RATE * 185 / 1000;
    T_CHECK(peak(buf, a0, a1, 1) > peak(buf, a0, a1, 0));       /* 처음은 오른쪽 */
    T_CHECK(peak(buf, b0, b1, 0) > peak(buf, b0, b1, 1));       /* 끝은 왼쪽 */
}

/* 균형: 동시에 나는 소리의 한도, 중요한 소리가 앞선다, 한꺼번에 몰리면 줄인다, 섞은 값이 범위를 넘지 않는다 */
static void test_balance(void)
{
    snd_mix_t m;
    snd_mix_init(&m);
    for (int k = 0; k < SND_N; k++) {
        snd_mix_play(&m, k, (float)(k % 5 - 2) * 0.4f, 1.0f, 0, 3);
        T_CHECK(snd_mix_sounds(&m) <= SND_MAX_SOUNDS);
    }
    T_CHECK(snd_mix_busy(&m) <= SND_VOICES);
    static int16_t big[SND_RATE * 3 * 2];
    snd_mix_render(&m, big, SND_RATE * 3);
    int hard = 0;
    for (int i = 0; i < SND_RATE * 3 * 2; i++) hard += big[i] == 32767 || big[i] == -32767;
    if (hard > SND_RATE / 100) printf("  최대에 닿은 표본 %d개\n", hard);
    T_CHECK(hard <= SND_RATE / 100);                 /* 눌러서 찌그러지지 않는다 */
    T_EQ_INT(snd_mix_busy(&m), 0);

    /* 조작음으로 가득 차면 다른 조작음은 버리고, 경고는 덜 중요한 것을 끊고 난다 */
    static const int fill[] = { SND_STEP, SND_WING, SND_OAR, SND_OAR_MISS, SND_SPLASH, SND_FRUIT, SND_JUMP, SND_SLIDE, SND_LANE,
                                SND_WEB_STEP };
    snd_mix_init(&m);
    for (size_t i = 0; i < sizeof fill / sizeof fill[0]; i++) T_EQ_INT(snd_mix_play(&m, fill[i], 0.0f, 1.0f, 0, 0), 1);
    T_EQ_INT(snd_mix_sounds(&m), SND_MAX_SOUNDS);
    T_EQ_INT(snd_mix_play(&m, SND_BOSS_STEP, 0.0f, 1.0f, 0, 0), 0);
    T_EQ_INT(snd_mix_play(&m, SND_WARNING, 0.0f, 1.0f, 0, 0), 1);
    T_EQ_INT(snd_mix_sounds(&m), SND_MAX_SOUNDS);
    /* 같은 종류를 40ms 안에 또 내지 않는다 */
    snd_mix_init(&m);
    T_EQ_INT(snd_mix_play(&m, SND_GAIN, 0.0f, 1.0f, 0, 0), 1);
    T_EQ_INT(snd_mix_play(&m, SND_GAIN, 0.0f, 1.0f, 0, 0), 0);
    snd_mix_render(&m, buf, SND_RATE / 20);
    T_EQ_INT(snd_mix_play(&m, SND_GAIN, 0.0f, 1.0f, 0, 0), 1);
    /* 같은 때에 몰린 일곱: 같은 종류는 하나로, 중요한 차례로 넷까지 */
    snd_mix_init(&m);
    snd_req_t q[7] = { { .kind = SND_GAIN, .gain = 200 }, { .kind = SND_GAIN, .gain = 255 }, { .kind = SND_LOSS, .gain = 255 },
                       { .kind = SND_STEP, .gain = 255 }, { .kind = SND_WIN, .gain = 255 }, { .kind = SND_CLOCK, .gain = 255 },
                       { .kind = SND_MENU, .gain = 255 } };
    T_EQ_INT(snd_mix_batch(&m, q, 7), SND_BATCH_MAX);
    T_EQ_INT(m.cnt[SND_WIN], 1);
    T_EQ_INT(m.cnt[SND_GAIN], 1);
    T_EQ_INT(m.cnt[SND_STEP], 0);                    /* 조작음이 가장 덜 중요하다 */
    /* 갈래의 음량: 조작음이 가장 작다 */
    T_CHECK(snd_cat_gain(SND_CAT_ACT) < snd_cat_gain(SND_CAT_UI) && snd_cat_gain(SND_CAT_UI) < snd_cat_gain(SND_CAT_EVT) &&
            snd_cat_gain(SND_CAT_EVT) < snd_cat_gain(SND_CAT_RES));
}

/* 소리 종류마다 길이가 갈래의 한도 안이고, 이름이 있고, 효과음을 거는 곳에서 한 번 이상 쓰인다 */
static char *slurp(const char *path, size_t *n)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    static char data[600000];
    *n = fread(data, 1, sizeof data - 1, f);
    data[*n] = '\0';
    fclose(f);
    return data;
}

static int used_in(const char *text, const char *id)
{
    size_t k = strlen(id);
    for (const char *p = strstr(text, id); p; p = strstr(p + 1, id)) {
        char c = p[k];
        if (!(c == '_' || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) return 1;
    }
    return 0;
}

static void test_kinds(void)
{
    static const int limit[SND_CAT_N] = { [SND_CAT_ACT] = 150, [SND_CAT_UI] = 600, [SND_CAT_EVT] = 1300,
                                          [SND_CAT_RES] = 3600, [SND_CAT_ALERT] = 1200 };
    int groups[SND_G_N] = { 0 };
    for (int k = 0; k < SND_N; k++) {
        int ms = snd_kind_ms(k), cat = snd_kind_cat(k);
        if (ms > limit[cat]) printf("  %s: %dms (한도 %d)\n", snd_kind_name(k), ms, limit[cat]);
        T_CHECK(ms > 0 && ms <= limit[cat]);
        T_CHECK(strcmp(snd_kind_name(k), "?") != 0 && strncmp(snd_kind_id(k), "SND_", 4) == 0);
        groups[snd_kind_group(k)]++;
    }
    for (int g = 0; g < SND_G_N; g++) T_CHECK(groups[g] >= 10);
    static const char *const files[] = { "ui/snd_cue.c", "ui/snd.c", "core/client.c" };
    static char all[1800000];
    size_t at = 0;
    for (size_t i = 0; i < sizeof files / sizeof files[0]; i++) {
        size_t n = 0;
        char *t = slurp(files[i], &n);
        T_CHECK(t != NULL);
        if (!t || at + n + 1 >= sizeof all) continue;
        memcpy(all + at, t, n);
        at += n;
        all[at++] = '\n';
    }
    all[at] = '\0';
    for (int k = 0; k < SND_N; k++) {
        if (!used_in(all, snd_kind_id(k))) printf("  %s(%s)를 내는 곳이 없다\n", snd_kind_id(k), snd_kind_name(k));
        T_CHECK(used_in(all, snd_kind_id(k)));
    }
}

/* ---- 목소리 조각 ---- */
static size_t make_clip(uint8_t *b, uint32_t rate, int n, int16_t v)     /* 머리와 같은 값 n개 */
{
    memcpy(b, "SSPV", 4);
    uint32_t h[2] = { rate, (uint32_t)n };
    memcpy(b + 4, h, 8);
    for (int i = 0; i < n; i++) { b[12 + i * 2] = (uint8_t)(v & 0xff); b[13 + i * 2] = (uint8_t)((uint16_t)v >> 8); }
    return 12 + (size_t)n * 2;
}

static int sound_frames(const int16_t *s, int frames)     /* 0이 아닌 마지막 표본 쌍의 자리 + 1 */
{
    int last = 0;
    for (int i = 0; i < frames; i++) if (s[i * 2] || s[i * 2 + 1]) last = i + 1;
    return last;
}

static void test_voice(void)
{
    static uint8_t b[12 + SND_VCLIP_MAX * 2 + 16];
    snd_vclip_t c;
    /* 머리와 길이 */
    size_t n = make_clip(b, 16000, 1600, 1000);
    T_EQ_INT(snd_vclip_parse(b, n, &c), 0);
    T_EQ_INT(c.n, 1600);
    T_EQ_INT(c.rate, 16000);
    T_EQ_INT(c.pcm[5], 1000);
    snd_vclip_free(&c);
    T_CHECK(c.pcm == NULL);
    T_EQ_INT(snd_vclip_parse(b, n - 2, &c), -1);       /* 길이가 머리와 다르다 */
    b[0] = 'X';
    T_EQ_INT(snd_vclip_parse(b, n, &c), -1);           /* 표시가 다르다 */
    T_EQ_INT(snd_vclip_parse(b, 4, &c), -1);
    T_EQ_INT(snd_vclip_load("build/없는/목소리.raw", &c), -1);      /* 없으면 조용히 빠진다 */
    T_CHECK(c.pcm == NULL);
    snd_mix_t m;
    snd_mix_init(&m);
    snd_mix_say(&m, &c, 0.0f, 1.0f, 1.0f, 0);          /* 빈 조각: 아무것도 하지 않는다 */
    T_EQ_INT(snd_mix_saying(&m), 0);

    /* 저장소의 조각: 모두 읽히고 1.5초 안이며 너무 작지 않다 */
    for (int v = 0; v < SND_V_N; v++) {
        char path[128];
        snprintf(path, sizeof path, "ui/assets/voice/%s.raw", snd_voice_file(v));
        int ok = snd_vclip_load(path, &c) == 0;
        if (!ok) printf("  %s를 읽지 못함\n", path);
        T_CHECK(ok);
        if (!ok) continue;
        int pk = 0;
        for (int i = 0; i < c.n; i++) if (abs(c.pcm[i]) > pk) pk = abs(c.pcm[i]);
        T_EQ_INT(c.rate, 16000);
        T_CHECK(c.n <= c.rate * 3 / 2 && c.n >= c.rate / 5);
        T_CHECK(pk > 15000 && pk <= 32767);
        T_CHECK(strcmp(snd_voice_text(v), "?") != 0);
        for (const char *t = snd_voice_text(v); *t; t++) T_CHECK((unsigned char)*t < 128);   /* 모두 영어 외침 */
        /* 섞으면 길이가 표본율만큼 늘고(16000 -> 44100), 범위 안이고, 효과음과 같은 정도의 크기다 */
        snd_mix_init(&m);
        snd_mix_say(&m, &c, 0.0f, 1.0f, 1.0f, 0);
        static int16_t out[SND_RATE * 2 * 2];
        snd_mix_render(&m, out, SND_RATE * 2);
        int len = sound_frames(out, SND_RATE * 2), want = (int)((long)c.n * SND_RATE / c.rate);
        T_CHECK(abs(len - want) < SND_RATE / 50);
        int opk = peak(out, 0, SND_RATE * 2, 0);
        T_CHECK(opk > 4000 && opk < 32767);
        T_EQ_INT(snd_mix_saying(&m), 0);
        /* 높이를 1.25배로 하면 길이가 1/1.25 */
        snd_mix_init(&m);
        snd_mix_say(&m, &c, 0.0f, 1.0f, 1.25f, 0);
        snd_mix_render(&m, out, SND_RATE * 2);
        int len2 = sound_frames(out, SND_RATE * 2);
        T_CHECK(abs(len2 - (int)(want / 1.25)) < SND_RATE / 50);
        snd_vclip_free(&c);
    }

    /* 나중 말이 앞의 말을 끊는다: 앞의 말(+)은 5ms에 사라지고 그 뒤로는 새 말(-)만 난다. 늦춘 말은 그만큼 뒤에 난다 */
    snd_vclip_t a, z;
    n = make_clip(b, 16000, 16000, 12000);
    T_EQ_INT(snd_vclip_parse(b, n, &a), 0);
    n = make_clip(b, 16000, 8000, -12000);
    T_EQ_INT(snd_vclip_parse(b, n, &z), 0);
    snd_mix_init(&m);
    snd_mix_say(&m, &a, 0.0f, 1.0f, 1.0f, 0);
    snd_mix_render(&m, buf, SND_RATE / 10);
    T_CHECK(buf[(SND_RATE / 10 - 1) * 2] > 1000);
    snd_mix_say(&m, &z, 0.0f, 1.0f, 1.0f, 0);
    snd_mix_render(&m, buf, SND_RATE / 10);
    int pos = 0;
    for (int i = SND_RATE / 100; i < SND_RATE / 10; i++) pos += buf[i * 2] > 0;
    T_EQ_INT(pos, 0);
    T_CHECK(buf[(SND_RATE / 20) * 2] < -1000);
    snd_mix_init(&m);
    snd_mix_say(&m, &a, 0.0f, 1.0f, 1.0f, 200);
    snd_mix_render(&m, buf, SND_RATE / 2);
    T_EQ_INT(peak(buf, 0, SND_RATE * 19 / 100, 0), 0);
    T_CHECK(peak(buf, SND_RATE * 21 / 100, SND_RATE / 2, 0) > 1000);
    /* 말하는 동안 효과음은 낮아진다(0.7배) */
    snd_note_t sq = { .dur_ms = 400, .wave = SND_W_SQ50, .env = SND_E_FLAT, .f0 = 441.0f, .f1 = 441.0f, .vol = 0.5f };
    snd_vclip_t q;
    n = make_clip(b, 16000, 16000, 0);
    T_EQ_INT(snd_vclip_parse(b, n, &q), 0);
    snd_mix_init(&m);
    snd_mix_note(&m, &sq, 0.0f, 1.0f);
    snd_mix_render(&m, buf, SND_RATE / 10);
    int loud = peak(buf, SND_RATE / 20, SND_RATE / 10, 0);
    snd_mix_say(&m, &q, 0.0f, 1.0f, 1.0f, 0);
    snd_mix_render(&m, buf, SND_RATE / 5);
    int ducked = peak(buf, SND_RATE / 10, SND_RATE / 5, 0);
    T_CHECK(ducked < loud * 75 / 100 && ducked > loud * 65 / 100);
    snd_vclip_free(&a);
    snd_vclip_free(&z);
    snd_vclip_free(&q);
}

/* ---- 화면 사건과 소리의 때 ----
 * 소리 스레드 없이 켠 것처럼 하고(snd_test_capture), 그리는 장(50ms 사이, 0~20ms 흔들림)마다 연출의 시간으로 효과음을 부른
 * 뒤 넣은 요청을 꺼내 "들리는 때 = 넣은 때 + 늦춘 시간 + 출력 지연(SND_OUT_LAT_MS) + 말소리의 앞머리"를 화면 사건의 때와
 * 견준다. 기준: 시간표를 아는 사건은 ±50ms(카운트다운의 첫 "Three!"만 단계가 바뀌는 그 장에 나므로 +100ms까지) */
typedef struct { double ms; int kind; } heard_t;
static heard_t heard[512];
static int n_heard;

static void hear(double now_ms)
{
    snd_req_t r;
    while (snd_test_pop(&r) && n_heard < 512) {
        int v = r.kind >= SND_REQ_VOICE ? r.kind - SND_REQ_VOICE : -1;
        heard[n_heard].ms = now_ms + r.pad[0] * 10 + SND_OUT_LAT_MS + (v >= 0 ? snd_voice_onset_ms(v) : 0);
        heard[n_heard].kind = r.kind;
        n_heard++;
    }
}

static double frame_ms(int i) { return 3.0 + 50.0 * i + (double)((i * 37) % 21); }   /* 그리는 장의 때(흔들림 0~20ms) */

static double heard_at(int kind, int nth)    /* kind의 nth번째(0부터)가 들리는 때. 없으면 -1e9 */
{
    for (int i = 0; i < n_heard; i++) if (heard[i].kind == kind && nth-- == 0) return heard[i].ms;
    return -1e9;
}

static int near(const char *what, double got, double want, double tol)
{
    printf("  %-28s 화면 %7.0fms  소리 %7.0fms  차이 %+5.0fms\n", what, want, got, got - want);
    return fabs(got - want) <= tol;
}

static void test_timing(void)
{
    snd_test_capture();
    printf("  화면 사건과 소리가 들리는 때\n");
    /* 카운트다운: 3, 2, 1, 시작(card_count_at의 경계)과 그 목소리, 삑 */
    for (int k = 0; k < 4; k++) {
        card_count_t c = card_count_at(snd_cue_count_at(k) + 0.001);
        T_CHECK(k == 3 ? c.go : c.digit == 3 - k);
        if (k > 0) T_CHECK(card_count_at(snd_cue_count_at(k) - 0.001).digit == 4 - k);
    }
    n_heard = 0;
    snd_cue_phase(PH_CARD, 1, 0.0, 1);
    hear(-100.0);
    n_heard = 0;
    for (int i = 0; frame_ms(i) < 2000.0; i++) {
        snd_cue_phase(PH_READY, 2, frame_ms(i) / 1000.0, -1);
        hear(frame_ms(i));
    }
    static const int VK[4] = { SND_V_THREE, SND_V_TWO, SND_V_ONE, SND_V_GO };
    static const char *const VN[4] = { "목소리 Three!", "목소리 Two!", "목소리 One!", "목소리 Go!!" };
    for (int k = 0; k < 4; k++) {
        double want = snd_cue_count_at(k) * 1000.0, got = heard_at(SND_REQ_VOICE + VK[k], 0);
        T_CHECK(near(VN[k], got, want, k == 0 ? 100.0 : 50.0));
        if (k < 3) {                                 /* 다음 숫자가 뜨기 전에 다 끝난다 */
            double end = got - snd_voice_onset_ms(VK[k]) + snd_voice_ms(VK[k]);
            T_CHECK(end <= snd_cue_count_at(k + 1) * 1000.0 + 10.0);
        }
        T_CHECK(near(k < 3 ? "삑" : "시작 소리", heard_at(k < 3 ? SND_COUNT : SND_GO, k < 3 ? k : 0), want, k == 0 ? 100.0 : 50.0));
    }
    T_CHECK(heard_at(SND_REQ_VOICE + SND_V_READY, 0) < -1e8);   /* "Ready"는 카운트다운과 겹쳐 나지 않는다 */
    snd_cue_phase(PH_PLAY, 3, 0.0, -1);

    /* 마지막 3초의 째깍과 끝 신호: 화면의 큰 숫자 3, 2, 1과 시간 판 3.0, 2.0, 1.0(남은 틱 59, 39, 19), 끝(남은 틱 -1)에.
     * 간격은 1초씩 */
    n_heard = 0;
    for (int i = 0; i <= 90; i++) {
        int tl = 89 - i;                             /* 남은 틱. 틱 i는 i x 50ms에 온다 */
        snd_cue_clock(1000 + i, tl, 600, 0);
        hear(50.0 * i + (double)((i * 37) % 21));
    }
    double prev = 0.0;
    for (int k = 0; k < 4; k++) {
        int b = k < 3 ? 59 - 20 * k : -1;
        double want = (89 - b) * 50.0, got = heard_at(k < 3 ? SND_CLOCK_HI : SND_TIMEUP, k < 3 ? k : 0);
        char what[64];
        if (k < 3) snprintf(what, sizeof what, "째깍 %d", 3 - k);
        else snprintf(what, sizeof what, "끝 신호");
        T_CHECK(near(what, got, want, 50.0));
        if (k > 0) T_CHECK(fabs(got - prev - 1000.0) <= 30.0);
        prev = got;
    }

    /* 판정: 두구두구는 끝 신호 뒤에 시작해 공개 직전에 멈추고, 공개 순간에 팡파르, 0.3초 뒤에 목소리 */
    for (int lose = 0; lose < 2; lose++) {
        round_result_t r = { .n = 1, .me = 0, .dur = 3.0, .fly_score = 10.0f };
        r.score[0] = lose ? 5.0f : 20.0f;
        r.passed[0] = (uint8_t)!lose;
        n_heard = 0;
        for (int i = 0; frame_ms(i) < 3000.0; i++) {
            r.t = frame_ms(i) / 1000.0;
            snd_cue_verdict(&r);
            hear(frame_ms(i));
        }
        double reveal = FX_END_REVEAL * 1000.0, first = heard_at(SND_ROLL, 0), last = first, gap0 = 0.0, gapn = 0.0;
        int rolls = 0;
        for (int i = 0; i < n_heard; i++) if (heard[i].kind == SND_ROLL) {
            if (rolls == 1) gap0 = heard[i].ms - last;
            if (rolls > 0) gapn = heard[i].ms - last;
            last = heard[i].ms;
            rolls++;
        }
        if (!lose) {
            T_CHECK(near("두구두구 시작", first, 850.0, 50.0));
            T_CHECK(near("두구두구 멈춤(공개 앞)", last, reveal - 60.0, 50.0));
            T_CHECK(rolls >= 12 && gapn < gap0);     /* 점점 촘촘하게 */
        }
        T_CHECK(last <= reveal - 20.0);
        T_CHECK(near(lose ? "짐 소리" : "이김 팡파르", heard_at(lose ? SND_LOSE : SND_WIN, 0), reveal, 50.0));
        T_CHECK(near(lose ? "목소리 You lose" : "목소리 You win!", heard_at(SND_REQ_VOICE + (lose ? SND_V_LOSE : SND_V_WIN), 0),
                     reveal + 300.0, 50.0));
    }

    /* 사진 판정(초파리와 3점 이하): 두구두구는 돋보기 앞에서 멈추고, 마지막 한 번이 공개 순간에 팡파르와 함께 */
    {
        round_result_t r = { .n = 1, .me = 0, .dur = 3.0, .fly_score = 10.0f };
        r.score[0] = 11.0f;
        r.passed[0] = 1;
        n_heard = 0;
        for (int i = 0; frame_ms(i) < 3000.0; i++) {
            r.t = frame_ms(i) / 1000.0;
            snd_cue_verdict(&r);
            hear(frame_ms(i));
        }
        double reveal = FX_END_REVEAL * 1000.0, hold = FX_END_PHOTO_END * 1000.0, last = -1e9, before = -1e9;
        int rolls = 0;
        for (int i = 0; i < n_heard; i++) if (heard[i].kind == SND_ROLL) { before = last; last = heard[i].ms; rolls++; }
        T_CHECK(rolls >= 6);
        T_CHECK(near("사진 판정 두구두구의 마지막 한 번(공개)", last, reveal, 50.0));
        T_CHECK(before <= hold - 20.0);                              /* 그 앞은 돋보기 전에 멈춘다 */
        T_CHECK(near("사진 판정 팡파르", heard_at(SND_WIN, 0), reveal, 50.0));
        T_CHECK(snd_cue_roll_at_p(0, 1) >= 0.0 && snd_cue_roll_at_p(-1, 1) < 0.0);
        for (int i = 0; i < 64; i++)                                 /* 붙지 않은 판은 그대로 */
            T_CHECK(snd_cue_roll_at_p(i, 0) == snd_cue_roll_at(i));
    }

    /* 1등 발표: 쾅(하얀 화면)과 "Winner!"가 FXB_CHAMP_HIT 틱에 */
    n_heard = 0;
    for (int i = 0; frame_ms(i) < FXB_CHAMP_LEN * 1000.0 - 60.0; i++) {
        snd_cue_champ(frame_ms(i) / 1000.0);
        hear(frame_ms(i));
    }
    T_CHECK(near("1등 발표 쾅", heard_at(SND_CRASH, 0), FXB_CHAMP_HIT * 50.0, 50.0));
    T_CHECK(near("목소리 Winner!", heard_at(SND_REQ_VOICE + SND_V_CHAMP, 0), FXB_CHAMP_HIT * 50.0, 50.0));
    T_CHECK(heard_at(SND_DRUM, 0) > -1e8);

    /* 보스전 결과: 격파는 결정타 정지(400ms) 뒤 쓰러지는 장면에, 짐은 "졌어요..." 글자에 */
    static boss_snap_t b;
    memset(&b, 0, sizeof b);
    b.n_players = 1;
    b.p[0].alive = 1;
    b.p[0].hp = 3;
    b.fly.hp = 10;
    b.fly.hp_max = 90;
    b.tick = 5;
    b.outcome = BOSS_GOING;
    snd_cue_boss(&b, 0, 0, 3.0f);
    n_heard = 0;
    hear(0.0);
    b.tick = 6;
    b.fly.hp = 0;
    b.outcome = BOSS_PLAYERS_WIN;
    snd_cue_boss(&b, 0, 0, 3.0f);
    hear(0.0);
    /* 쓰러짐: 번쩍(정지가 풀린 때), 뛰어오름, 착지의 쾅이 그 순간에. "K.O.!"는 쾅 뒤, 팡파르 앞 */
    const snd_note_t *ns;
    int nn = snd_kind_notes(SND_KO, &ns);
    double flash = -1e9, jump = -1e9, land = -1e9, fan = 1e9, base = heard_at(SND_KO, 0);
    for (int i = 0; i < nn; i++) {
        double at = base + ns[i].at_ms;
        if (ns[i].wave == SND_W_NOISE && ns[i].hp && ns[i].dur_ms <= 100 && flash < -1e8) flash = at;
        if (ns[i].wave == SND_W_PULSE && jump < -1e8) jump = at;
        if (ns[i].wave == SND_W_SINE && ns[i].dur_ms >= 800) land = at;
        if (ns[i].wave == SND_W_SQ25 && at < fan) fan = at;
    }
    T_CHECK(near("격파 번쩍", flash, BOSS_FINISH_MS, 50.0));
    T_CHECK(near("뛰어오름 부우웅", jump, BOSS_FINISH_MS + 100, 50.0));
    T_CHECK(near("착지 쾅", land, BOSS_FINISH_MS + BOSS_DIE_LAND_MS, 50.0));
    double ko = heard_at(SND_REQ_VOICE + SND_V_KO, 0);
    T_CHECK(near("목소리 K.O.!", ko, 1800.0, 50.0));
    T_CHECK(ko - snd_voice_onset_ms(SND_V_KO) + snd_voice_ms(SND_V_KO) <= fan);   /* 목소리가 끝난 뒤 팡파르 */
    T_CHECK(near("승리 팡파르", fan, 2400.0, 50.0));
    b.tick = 1;                                      /* 새 싸움 */
    b.fly.hp = 10;
    b.outcome = BOSS_GOING;
    snd_cue_boss(&b, 0, 0, 3.0f);
    n_heard = 0;
    hear(0.0);
    b.tick = 2;
    b.p[0].alive = 0;
    b.outcome = BOSS_FLY_WINS;                       /* 모두 쓰러짐: 정지 뒤에 글자 */
    snd_cue_boss(&b, 0, 0, 3.0f);
    hear(0.0);
    T_CHECK(near("보스전 패배 소리", heard_at(SND_DEFEAT, 0), BOSS_FINISH_MS + BOSS_LOSE_WAIT, 50.0));
    T_CHECK(near("목소리 Game over", heard_at(SND_REQ_VOICE + SND_V_DEFEAT, 0), BOSS_FINISH_MS + BOSS_LOSE_WAIT, 50.0));
    snd_shutdown();
}

/* 돌의 쾅과 파리채의 철썩은 다른 소리다: 돌이 낮고(첫 0.15초의 부호 바뀜이 적다) 길다. 노의 첨벙은 0.25~0.35초이고 헛저음은 둔하다 */
static void test_impacts(void)
{
    int cr[3], len[3];
    static const int K[3] = { SND_ROCK_LAND, SND_SWAT_SLAM, SND_OAR };
    for (int k = 0; k < 3; k++) {
        snd_mix_t m;
        snd_mix_init(&m);
        m.seed = 1;
        snd_mix_play(&m, K[k], 0.0f, 1.0f, 0, 0);
        snd_mix_render(&m, buf, SND_RATE / 2);
        cr[k] = crossings(buf, 0, SND_RATE * 15 / 100, 0);
        len[k] = snd_kind_ms(K[k]);
        T_CHECK(snd_kind_vars(K[k]) >= 3);
    }
    printf("  돌의 쾅 %dms 부호 바뀜 %d, 파리채의 철썩 %dms 부호 바뀜 %d, 노 %dms\n", len[0], cr[0], len[1], cr[1], len[2]);
    T_CHECK(len[0] >= 400 && len[0] <= 600);
    T_CHECK(len[1] >= 250 && len[1] <= 400 && len[1] < len[0]);
    T_CHECK(cr[1] > cr[0] * 2);
    T_CHECK(len[2] >= 250 && len[2] <= 350);
    T_CHECK(snd_cat_gain(snd_kind_cat(SND_ROCK_LAND)) > snd_cat_gain(snd_kind_cat(SND_STEP)));
    T_CHECK(snd_cat_gain(snd_kind_cat(SND_OAR)) > snd_cat_gain(snd_kind_cat(SND_STEP)));
    snd_mix_t a, b;
    snd_mix_init(&a);
    snd_mix_init(&b);
    snd_mix_play(&a, SND_OAR, 0.0f, 1.0f, 0, 0);
    snd_mix_play(&b, SND_OAR_MISS, 0.0f, 1.0f, 0, 0);
    snd_mix_render(&a, buf, SND_RATE / 4);
    snd_mix_render(&b, buf2, SND_RATE / 4);
    T_CHECK(crossings(buf, 0, SND_RATE / 4, 0) > crossings(buf2, 0, SND_RATE / 4, 0));   /* 헛저음은 높은 쪽이 없다 */
}

/* 1등 발표의 두구두구: 사이가 줄기만 하고(0.11초 -> 0.03초쯤), 마지막 타가 끝나고 쾅까지 80ms 넘게 비며, 장면의 시간만으로
 * 정해진다(누구에게나 같다) */
static void test_champ_roll(void)
{
    int n = 0;
    double prev = -1.0, gap = 1.0, first = 0.0;
    for (double at; (at = snd_cue_champ_roll_at(n)) >= 0.0; n++) {
        T_CHECK(at == snd_cue_champ_roll_at(n));
        if (prev >= 0.0) {
            double g = at - prev;
            if (n == 1) first = g;
            T_CHECK(g <= gap + 1e-9);
            gap = g;
        }
        prev = at;
    }
    T_CHECK(n >= 15 && n <= 40);
    T_CHECK(first >= 0.10 && gap <= 0.04);
    T_CHECK(snd_cue_champ_roll_at(0) == 0.0);
    T_CHECK(prev * 1000.0 + snd_kind_ms(SND_CHAMP_ROLL) <= FXB_CHAMP_HIT * 50.0 - 80.0);
    T_CHECK(snd_cue_champ_roll_at(-1) < 0.0 && snd_cue_champ_roll_at(n) < 0.0);
    T_CHECK(snd_kind_vars(SND_CHAMP_ROLL) == 2);     /* 두와 구 */
}

/* 강물: 보트 탈출을 하는 동안(진행 단계, 빨리 감기가 아닐 때)만. 켜면 0.3초에 걸쳐 커지고, 배경 음악보다 작은 크기로
 * 이어지며(-50~-36 dBFS), 끄면 0.3초 뒤 조용하다 */
static double rms_dbfs(const int16_t *x, int from, int to)
{
    double e = 0.0;
    for (int i = from * 2; i < to * 2; i++) e += (double)x[i] * x[i];
    return 20.0 * log10(sqrt(e / ((to - from) * 2.0)) / 32768.0 + 1e-12);
}

static void test_river(void)
{
    T_EQ_INT(snd_cue_river_on(SND_PAL_BOAT, PH_PLAY, 0, 0), 1);
    T_EQ_INT(snd_cue_river_on(SND_PAL_BOAT, PH_READY, 0, 0), 0);      /* 카운트다운 동안은 아직 */
    T_EQ_INT(snd_cue_river_on(SND_PAL_BOAT, PH_VERDICT, 0, 0), 0);    /* 판정이면 멈춘다 */
    T_EQ_INT(snd_cue_river_on(SND_PAL_BOAT, PH_PLAY, 1, 0), 0);       /* 빨리 감기 */
    T_EQ_INT(snd_cue_river_on(SND_PAL_FOOD, PH_PLAY, 0, 0), 0);       /* 다른 게임 */
    T_EQ_INT(snd_cue_river_on(SND_PAL_BOAT, PH_PLAY, 0, 1), 0);       /* 일시 정지 */
    snd_mix_t m;
    snd_mix_init(&m);
    snd_mix_render(&m, buf, SND_RATE / 10);
    T_EQ_INT(peak(buf, 0, SND_RATE / 10, 0), 0);                    /* 켜기 전에는 소리가 없다 */
    snd_mix_river(&m, 1);
    snd_mix_render(&m, buf, SND_RATE * 2);
    double db = rms_dbfs(buf, SND_RATE, SND_RATE * 2);
    T_CHECK(db > -50.0 && db < -36.0);
    T_CHECK(rms_dbfs(buf, 0, SND_RATE / 20) < db - 6.0);            /* 처음은 작게 시작한다 */
    T_CHECK(peak(buf, 0, SND_RATE * 2, 0) < 8000);
    snd_mix_river(&m, 0);
    snd_mix_render(&m, buf, SND_RATE / 2);
    T_EQ_INT(peak(buf, SND_RATE * 35 / 100, SND_RATE / 2, 0), 0);    /* 0.3초 뒤에는 조용하다 */
}

int main(void)
{
    /* make test는 검사가 띄우는 게임이 소리를 내지 않게 SSP_SOUND=0을 준다. 이 검사는 소리 모듈 자체를 보므로 그 값을
     * 지우고 돈다(진짜 소리 서버에는 붙지 않는다: 없는 주소와 가짜 재생 프로그램만 쓴다) */
    unsetenv("SSP_SOUND");
    test_synth();
    test_variation();
    test_step_and_level();
    test_palette();
    test_stereo();
    test_balance();
    test_kinds();
    test_voice();
    test_pan_toward();
    test_ring();
    test_packets();
    test_output();
    test_impacts();
    test_timing();
    test_champ_roll();
    test_river();
    T_DONE();
}
