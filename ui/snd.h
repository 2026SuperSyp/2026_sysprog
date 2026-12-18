/* snd.h : 효과음 (클라이언트 전용, ui/snd.c, ui/snd_mix.c, ui/snd_pa.c)
 *
 * 녹음한 파일 없이 코드로 파형을 만들어(사각파, 삼각파, 사인파, 잡음, 음량 변화, 음 높이 미끄러짐) 섞고 내보낸다.
 * 16비트 스테레오, 1초에 44100 표본.
 *
 * 내보내는 길은 차례로 셋을 해 본다.
 *   1. PulseAudio 서버에 UNIX 소켓으로 직접 붙어 그 통신 규약(native protocol)으로 보낸다(ui/snd_pa.c).
 *      서버의 자리: $PULSE_SERVER(unix:경로). 없으면 $XDG_RUNTIME_DIR/pulse/native, /mnt/wslg/PulseServer(WSLg)
 *   2. 안 되면 PATH에 있는 paplay, pw-play, aplay 가운데 하나를 fork/execvp로 띄워 표준 입력으로 표본을 흘린다
 *   3. 둘 다 안 되면 소리 없이 간다
 * 무엇으로 붙었는지, 붙지 못한 까닭은 build/logs/sound.log 에 적는다(화면에는 찍지 않는다. SSP_SOUND_LOG로 바꾼다).
 *
 * 스레드: 소리 스레드 하나가 섞고 보낸다. 게임 쪽에서 부르는 snd_play, snd_buzz, snd_mute는 막히지 않는다
 * (고정 크기 고리에 넣기만 한다. 고리가 차 있거나 다른 스레드가 넣는 중이면 그 소리를 버린다). 소리 장치가 없거나 연결이
 * 끊겨도 게임은 그대로 돈다: 소리만 꺼진다.
 *
 * 끄기: 클라이언트의 --no-sound, 환경 변수 SSP_SOUND=0, 게임 중 M 키(켜고 끄기). */
#ifndef SSP_SND_H
#define SSP_SND_H

#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>

#define SND_RATE   44100
#define SND_MASTER 0.30f             /* 기본 음량(최대의 이만큼). 소리 하나의 꼭대기가 최대의 절반 아래다 */

/* 소리 종류 */
enum {
    SND_MENU,          /* 메뉴에서 고르는 자리를 옮김: 아주 짧은 톡 */
    SND_SELECT,        /* 메뉴를 고름, 준비 완료 */
    SND_COUNT,         /* 카운트다운의 3, 2, 1 */
    SND_GO,            /* 시작 */
    SND_CLOCK,         /* 마지막 10초의 째깍 */
    SND_TIMEUP,        /* 시간 끝, FINISH */
    SND_GAIN,          /* 점수를 얻음: 짧은 삑 */
    SND_LOSS,          /* 실수, 맞음: 낮은 퍽 */
    SND_OUT,           /* 탈락 */
    SND_COMBO3, SND_COMBO5, SND_COMBO10, SND_COMBO20, SND_COMBO30,   /* 콤보 마디: 올라가는 음, 마디가 클수록 길다 */
    SND_FEVER,         /* 피버 진입: 짧은 팡파르 */
    SND_WIN,           /* 판정: 이김 */
    SND_LOSE,          /* 판정: 짐(낮게 내려가는 두 음) */
    SND_PASS,          /* 판정: 비겨서 통과 */
    SND_BONUS,         /* 판정의 보너스 한 줄: 딩 */
    SND_AWARD,         /* 숨은 보너스 시상: 짠 */
    SND_DRUM,          /* 1등 발표의 북 한 타 */
    SND_CRASH,         /* 1등 발표의 쾅과 심벌 */
    SND_CHAMP,         /* 우승 팡파르 */
    SND_SWING,         /* 보스전: 파리채 휘두름(휙) */
    SND_SWAT,          /* 파리채가 맞음(찰싹) */
    SND_SPRAY,         /* 스프레이(치익) */
    SND_TRAP,          /* 끈끈이 던짐 */
    SND_STUCK,         /* 초파리가 끈끈이에 붙음 */
    SND_HURT,          /* 내가 맞음 */
    SND_CHARGE,        /* 초파리의 돌진 예고(경고음) */
    SND_BLOCK,         /* 돌진을 막음 */
    SND_KO,            /* 초파리 격파: 쾅 뒤에 팡파르 */
    SND_DEFEAT,        /* 보스전 패배 */
    SND_N
};

/* ---- 게임 쪽에서 부르는 것 ---- */
/* 소리를 켠다(on이 0이면 아무것도 하지 않는다). 소리 스레드를 띄우고 곧바로 돌아온다(붙는 일은 그 스레드가 한다).
 * 한 번만 부른다. 끝낼 때 snd_shutdown(atexit로 걸어도 된다) */
void snd_init(int on);
void snd_shutdown(void);
/* 소리 하나를 낸다. pan은 -1(왼쪽)~1(오른쪽), gain은 0~1. 막히지 않는다. 켜지 않았으면 아무것도 하지 않는다 */
void snd_play(int kind, float pan, float gain);
/* 보스전 초파리의 날갯소리. 그리는 장마다 부른다: pan은 내 시선에서 본 초파리의 좌우(-1~1), gain은 크기(0이면 끔),
 * pitch는 음 높이의 배율(1이 보통, 날아오르면 높다). 0.2초 넘게 부르지 않으면 저절로 잦아든다 */
void snd_buzz(float pan, float gain, float pitch);
int  snd_mute_toggle(void);          /* 음소거를 켜고 끈다. 바뀐 뒤 음소거이면 1 */
int  snd_on(void);                   /* 켰고 아직 낼 곳이 있거나 찾는 중이다 */
/* 무엇으로 내는지 한 줄("PulseAudio 직접 연결 (프로토콜 35, unix:/mnt/wslg/PulseServer)", "paplay", "없음 (...)").
 * 아직 찾는 중이면 "찾는 중". ms까지 정해지기를 기다린다(0이면 기다리지 않는다) */
const char *snd_output(int wait_ms);
/* 소리 스레드가 센 것(검사와 sound-test가 본다) */
typedef struct {
    int backend;                     /* SND_OUT_* */
    uint32_t proto;                  /* PulseAudio: 서버의 프로토콜 버전 */
    uint64_t asked, sent;            /* PulseAudio: 서버가 달라고 한 바이트와 보낸 바이트. 파이프: 쓴 바이트 */
    uint32_t requests, underflows;   /* PulseAudio: REQUEST 수, 서버가 알린 바닥남(UNDERFLOW) 수 */
    uint32_t tlength, minreq;        /* PulseAudio: 서버가 정한 버퍼(바이트) */
    uint32_t played, dropped;        /* 소리를 섞기 시작한 수, 고리가 차서 버린 수 */
} snd_stats_t;
enum { SND_OUT_WAIT, SND_OUT_PULSE, SND_OUT_PIPE, SND_OUT_NONE };
snd_stats_t snd_stats(void);

/* ---- 아래는 안에서 쓰고 검사(tests/test_snd.c)가 부르는 순수한 부분 ---- */

/* 좌우: 같은 힘 배분. pan -1이면 왼쪽만, 1이면 오른쪽만, 0이면 양쪽이 0.707 */
void  snd_pan_gains(float pan, float *l, float *r);
/* 내가 보는 방향(라디안. 0이 +x, 늘면 오른쪽으로 돈다: x 오른쪽, y 아래 좌표)에서 (dx, dy)에 있는 것의 좌우(-1~1).
 * 바로 앞과 바로 뒤는 0, 바로 오른쪽은 1 */
float snd_pan_toward(float dx, float dy, float look);
int16_t snd_clip(float v);           /* -1~1을 16비트로. 넘치면 자른다(뒤집히지 않는다) */

/* 음 하나 */
enum { SND_W_SQ50, SND_W_SQ25, SND_W_SQ12, SND_W_TRI, SND_W_SINE, SND_W_NOISE };
enum { SND_E_LINE, SND_E_PERC, SND_E_FLAT };      /* 음량 변화: 곧게 줄어듦, 빨리 줄어듦(타악기), 그대로(검사용) */
typedef struct {
    uint16_t at_ms, dur_ms;          /* 소리의 시작에서 이 음이 나오는 때와 길이 */
    uint8_t  wave, env, atk_ms;
    uint8_t  hp;                     /* 잡음: 1이면 높은 쪽만 남긴다 */
    float    f0, f1;                 /* 시작과 끝의 주파수(Hz). 잡음이면 거르는 주파수 */
    float    vol;                    /* 0~1 */
} snd_note_t;

/* 섞는 것. 소리 스레드가 하나를 쓴다(검사는 따로 만든다) */
#define SND_VOICES 32
typedef struct {
    snd_note_t n;
    int on, wait, len, i;            /* 시작까지 남은 표본, 길이, 지난 표본 */
    float gl, gr;                    /* 좌우 음량(pan, gain, 음 자체의 vol을 곱한 것) */
    double ph, f, fmul;              /* 위상(0~1), 지금 주파수, 표본마다 곱할 값 */
    uint32_t rnd;                    /* 잡음 */
    float lp;                        /* 잡음 거르개의 상태 */
} snd_voice_t;
typedef struct {
    snd_voice_t v[SND_VOICES];
    float master;
    /* 날갯소리 */
    float bz_pan, bz_gain, bz_pitch;         /* 목표 */
    float bz_cl, bz_cr, bz_p;                /* 지금(부드럽게 따라간다) */
    double bz_ph1, bz_ph2, bz_ph3;
    float bz_lp;
    uint32_t started;
} snd_mix_t;
void snd_mix_init(snd_mix_t *m);
void snd_mix_note(snd_mix_t *m, const snd_note_t *n, float pan, float gain);
void snd_mix_start(snd_mix_t *m, int kind, float pan, float gain);   /* 그 종류의 음들을 모두 넣는다 */
void snd_mix_buzz(snd_mix_t *m, float pan, float gain, float pitch);
void snd_mix_render(snd_mix_t *m, int16_t *out, int frames);        /* 좌우가 번갈아 놓인 frames쌍 */
int  snd_mix_busy(const snd_mix_t *m);                              /* 아직 나오는(또는 나올) 음의 수 */
int  snd_kind_notes(int kind, const snd_note_t **notes);            /* 종류의 음 목록과 수 */
const char *snd_kind_name(int kind);

/* 게임 쪽 스레드들이 넣고 소리 스레드가 꺼내는 고리. 넣는 쪽이 여럿이어도 된다(넣는 동안 다른 쪽은 버리고 돌아간다) */
#define SND_RING 64
typedef struct { uint8_t kind; int8_t pan; uint8_t gain, pad; } snd_req_t;   /* pan: -100~100, gain: 0~255 */
typedef struct {
    snd_req_t slot[SND_RING];
    atomic_uint head, tail;
    atomic_flag busy;
} snd_ring_t;
void snd_ring_init(snd_ring_t *q);
int  snd_ring_push(snd_ring_t *q, snd_req_t r);       /* 넣었으면 1, 가득 찼거나 다른 쪽이 넣는 중이면 0(버림) */
int  snd_ring_pop(snd_ring_t *q, snd_req_t *r);       /* 꺼냈으면 1 */

/* ---- PulseAudio 통신 규약의 꾸러미(ui/snd_pa.c) ----
 * 꾸러미 = 머리 20바이트(길이, 통로, 자리 위, 자리 아래, 표시: 모두 큰 끝 32비트) + 몸.
 * 명령의 몸은 태그 구조다: 값마다 태그 한 바이트('L' 32비트, 'B' 8비트, 't' 글자열, 'N' 빈 글자열, 'x' 바이트 덩이,
 * '1'/'0' 참거짓, 'a' 표본 꼴, 'm' 통로 배치, 'v' 통로별 음량, 'P' 속성 목록, 'U' 마이크로초)와 값.
 * 소리 표본은 같은 머리에 통로 번호를 적고 몸에 그대로 싣는다 */
#define PA_HDR 20
#define PA_CMD_ERROR 0
#define PA_CMD_REPLY 2
#define PA_CMD_CREATE_PLAYBACK_STREAM 3
#define PA_CMD_AUTH 8
#define PA_CMD_SET_CLIENT_NAME 9
#define PA_CMD_REQUEST 61
#define PA_CMD_OVERFLOW 62
#define PA_CMD_UNDERFLOW 63
#define PA_CMD_PLAYBACK_STREAM_KILLED 64
#define PA_CONTROL 0xffffffffu       /* 명령 꾸러미의 통로 */
#define PA_COOKIE 256
#define PA_VERSION 32                /* 우리가 말하는 판(PulseAudio 13 이후의 규약) */

typedef struct { uint8_t b[1024]; size_t n; int bad; } pa_pkt_t;
void   pa_begin(pa_pkt_t *p, uint32_t cmd, uint32_t tag);
void   pa_put_u32(pa_pkt_t *p, uint32_t v);
void   pa_put_u8(pa_pkt_t *p, uint8_t v);
void   pa_put_bool(pa_pkt_t *p, int v);
void   pa_put_str(pa_pkt_t *p, const char *s);          /* NULL이면 'N' */
void   pa_put_arb(pa_pkt_t *p, const void *d, uint32_t n);
void   pa_put_props(pa_pkt_t *p, const char *const kv[], int n_pairs);   /* 열쇠, 값, 열쇠, 값... */
size_t pa_end(pa_pkt_t *p);                             /* 머리를 채우고 전체 길이를 돌려준다(넘쳤으면 0) */
void   pa_head(uint8_t out[PA_HDR], uint32_t len, uint32_t channel);
size_t pa_build_auth(pa_pkt_t *p, uint32_t tag, uint32_t version, const uint8_t cookie[PA_COOKIE]);
size_t pa_build_client_name(pa_pkt_t *p, uint32_t tag, const char *name);
size_t pa_build_create_playback(pa_pkt_t *p, uint32_t tag, uint32_t version, uint32_t rate, uint32_t tlength, uint32_t minreq);

typedef struct { const uint8_t *b; size_t n, i; } pa_rd_t;
int pa_get_u32(pa_rd_t *r, uint32_t *v);                /* 0이면 읽었다, -1이면 꼴이 다르다 */
int pa_get_usec(pa_rd_t *r, uint64_t *v);
int pa_get_str(pa_rd_t *r, char *out, size_t cap);      /* 't' 또는 'N'(빈 글자열) */
int pa_skip(pa_rd_t *r);                                /* 값 하나를 건너뛴다(꼴은 따지지 않는다) */

/* 서버와의 연결(소리 스레드만 쓴다) */
#define PA_RBUF 65600
typedef struct {
    int fd;
    uint32_t version;                /* 서버가 알린 판 */
    uint32_t channel, stream, initial;               /* 재생 흐름의 통로 번호, 서버 쪽 번호, 처음에 달라고 한 바이트 */
    uint32_t maxlength, tlength, prebuf, minreq;     /* 서버가 정한 버퍼(바이트) */
    uint64_t sink_usec;              /* 서버가 정한 장치 쪽 지연(마이크로초) */
    char where[160], sink[96];       /* 붙은 소켓, 내보내는 장치의 이름 */
    uint32_t tag;
    uint8_t rb[PA_RBUF];
    size_t rn;
} pa_conn_t;
/* 서버를 찾아 붙고 인증, 이름 알리기, 재생 흐름 만들기까지 한다. 0이면 됐다. 아니면 why에 까닭(서버의 오류 번호 포함) */
int  pa_open(pa_conn_t *c, uint32_t rate, uint32_t tlength, uint32_t minreq, char *why, size_t cap);
/* 서버가 보낸 것을 timeout_ms까지 기다려 읽는다. 더 보내라는 바이트를 *want에 더한다. -1이면 연결이 끊겼다(why에 까닭) */
int  pa_poll(pa_conn_t *c, int timeout_ms, uint32_t *want, uint32_t *requests, uint32_t *underflows, char *why, size_t cap);
int  pa_send_pcm(pa_conn_t *c, const void *pcm, uint32_t n);     /* 0이면 보냈다 */
void pa_close(pa_conn_t *c);

#endif
