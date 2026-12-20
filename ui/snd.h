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
 * 끄기: 클라이언트의 --no-sound, 환경 변수 SSP_SOUND=0, 게임 중 M 키(켜고 끄기).
 *
 * 목소리: "READY", "GO!", "YOU WIN!" 같은 오락실 아나운서의 외침은 미리 만든 조각(ui/assets/voice/이름.raw. 출처는 그 폴더의
 * SOURCE.txt)을 읽어 두었다가
 * 다른 소리와 섞어 낸다(snd_say). 한 번에 한 말만 나고 나중 말이 앞의 말을 끊는다. 말하는 동안 효과음은 0.7배로 낮아진다.
 * 목소리만 끄기: 클라이언트의 --no-voice, 환경 변수 SSP_VOICE=0. 조각 파일이 없거나 깨졌으면 그 말만 조용히 빠진다. */
#ifndef SSP_SND_H
#define SSP_SND_H

#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>

#define SND_RATE   44100
#define SND_MASTER 0.30f             /* 기본 음량(최대의 이만큼). 소리 하나의 꼭대기가 최대의 절반 아래다 */

/* 소리 종류. 묶음(SND_G_*)과 갈래(SND_CAT_*)는 ui/snd_mix.c의 표에 있다 */
enum {
    /* ---- 공통: 흐름과 판정 ---- */
    SND_MENU,          /* 메뉴에서 고르는 자리를 옮김: 아주 짧은 톡 */
    SND_SELECT,        /* 메뉴를 고름, 준비 완료 */
    SND_COUNT,         /* 카운트다운의 3, 2, 1 */
    SND_GO,            /* 시작 */
    SND_CLOCK,         /* 마지막 10초의 째깍(째깍과 똑을 번갈아) */
    SND_CLOCK_HI,      /* 마지막 3초: 더 높고 센 째깍 */
    SND_TIMEUP,        /* 시간 끝, FINISH */
    SND_GAIN,          /* 점수를 얻음(어느 게임에도 맞는 것): 짧은 삑 */
    SND_LOSS,          /* 실수, 맞음: 낮은 퍽 */
    SND_OUT,           /* 탈락 */
    SND_REVIVE,        /* 게임 도중에 되살아남(R) */
    SND_COMBO3, SND_COMBO5, SND_COMBO10, SND_COMBO20, SND_COMBO30,   /* 콤보 마디: 올라가는 음, 마디가 클수록 길다 */
    SND_FEVER,         /* 피버 진입: 짧은 팡파르 */
    SND_FLY_GAIN,      /* 초파리 칸이 점수를 얻음: 그 칸 쪽에서 작게 */
    SND_FLIP,          /* "역전!" */
    SND_WIN,           /* 판정: 이김 */
    SND_LOSE,          /* 판정: 짐(낮게 내려가는 두 음) */
    SND_PASS,          /* 판정: 비겨서 통과 */
    SND_BONUS,         /* 판정의 보너스 한 줄: 딩 */
    SND_AWARD,         /* 숨은 보너스 시상: 짠 */
    SND_DRUM,          /* 1등 발표의 북 한 타 */
    SND_CRASH,         /* 1등 발표의 쾅과 심벌 */
    SND_CHAMP,         /* 우승 팡파르 */
    SND_CARD_IN,       /* 규칙 카드가 뜸 */
    SND_CARD_OUT,      /* 규칙 카드가 넘어감 */
    SND_WIPE,          /* 화면이 넘어가는 쓸림 */
    SND_JOIN,          /* 로비: 누가 들어옴 */
    SND_READY,         /* 로비, 규칙 카드: 다른 사람이 준비함 */
    SND_ROLL,
    SND_CHAMP_ROLL,    /* 1등 발표: 쾅 앞까지 점점 빠르고 크고 높아지는 두구두구의 한 타(두와 구를 번갈아) */          /* 판정: 끝 신호 뒤 공개 직전까지 점점 빨라지는 두구두구의 한 타 */
    SND_STAMP_GOOD,    /* 도장 "좋아!" */
    SND_STAMP_PERFECT, /* 도장 "PERFECT" */
    SND_STAMP_CLOSE,   /* 도장 "아슬!", "접전!" */
    SND_OVERTIME,      /* 연장전 시작 */
    SND_GATE_GO,       /* 갈림길: 보스전 진출! */
    SND_GATE_FAIL,     /* 갈림길: 보스전 실패 */
    SND_RANK_ROW,      /* 랭킹 표가 한 줄 뜸 */
    SND_RECORD,        /* 새 기록 */
    SND_DISCONNECT,    /* 접속이 끊김 */
    SND_RECONNECT,     /* 다시 붙음 */
    SND_MUTE_ON,       /* 음소거를 켬 */
    SND_MUTE_OFF,      /* 음소거를 끔 */
    /* ---- 게임별 ---- */
    SND_ROCK_LAND,     /* 돌 피하기: 돌이 떨어지는 쿵(피함) */
    SND_ROCK_GRAZE,    /* 돌 피하기: 아슬하게 스침 */
    SND_SWAT_SLAM,     /* 파리채 피하기: 파리채가 바닥을 내려침(피함) */
    SND_SWAT_NEAR,     /* 파리채 피하기: 바로 옆에서 휙 피함 */
    SND_SWAT_SMACK,    /* 파리채 피하기: 맞음 */
    SND_FOOD_YUM,      /* 음식 골라 먹기: 냠(탑이 한 층 쌓임) */
    SND_FOOD_YUCK,     /* 음식 골라 먹기: 웩(탑이 무너짐) */
    SND_FOOD_SKIP,     /* 음식 골라 먹기: 나쁜 음식을 피함 */
    SND_FLAP_PASS,     /* 플래핑 플라이: 기둥 통과(딩) */
    SND_FLAP_CRASH,    /* 플래핑 플라이: 부딪힘 */
    SND_WEB_CLIMB,     /* 거미줄 탈출: 더 높이 올라감 */
    SND_WEB_STUCK,     /* 거미줄 탈출: 거미줄에 걸림(끈적) */
    SND_WEB_GOAL,      /* 거미줄 탈출: 도착 */
    SND_RUN_BITTEN,    /* 초파리 추격: 물림 */
    SND_RUN_CHOMP,     /* 초파리 추격: 물린 뒤 초파리가 무는 콱(아삭) */
    SND_CHASE_SAFE,    /* 추격 판정: 안 물리고 빠져나감 */
    SND_CHASE_CAUGHT,  /* 추격 판정: 물렸음 */
    /* ---- 조작: 내가 누른 키에 바로 ---- */
    SND_STEP,          /* 좌우로 움직이는 게임의 발소리 */
    SND_WING,          /* 플래핑 플라이의 날갯짓 */
    SND_OAR,           /* 보트: 노 젓기 */
    SND_OAR_MISS,      /* 보트: 너무 빨리 저음(엇박) */
    SND_SPLASH,        /* 보트: 물 튀김 */
    SND_FRUIT,         /* 보트: 쓴 열매 던짐 */
    SND_JUMP,          /* 초파리 추격: 점프 */
    SND_SLIDE,         /* 초파리 추격: 슬라이드 */
    SND_LANE,          /* 초파리 추격: 차선 바꾸기 */
    SND_WEB_STEP,      /* 거미줄 탈출: 한 걸음 */
    SND_BOSS_STEP,     /* 보스전: 걷는 발소리 */
    SND_BOSS_JUMP,     /* 보스전: 뛰어오름 */
    SND_BOSS_LAND,     /* 보스전: 내려섬 */
    SND_WEAPON,        /* 보스전: 무기 바꾸기 */
    SND_SNEAK_ON,      /* 보스전: 살금살금 켬 */
    SND_SNEAK_OFF,     /* 보스전: 살금살금 끔 */
    SND_BAIT,          /* 보스전: 먹이 놓기 */
    /* ---- 보스전 ---- */
    SND_SWING,         /* 파리채 휘두름(휙: 오른쪽에서 왼쪽으로 지나간다) */
    SND_SWAT,          /* 파리채가 맞음(찰싹) */
    SND_SPRAY,         /* 스프레이(치익) */
    SND_TRAP,          /* 끈끈이 던짐 */
    SND_STUCK,         /* 초파리가 끈끈이에 붙음 */
    SND_HURT,          /* 내가 맞음 */
    SND_CHARGE,        /* 초파리의 돌진 예고(경고음) */
    SND_BLOCK,         /* 돌진을 막음 */
    SND_KO,            /* 초파리 격파: 쾅 뒤에 팡파르 */
    SND_DEFEAT,        /* 보스전 패배 */
    SND_WARNING,       /* 보스전 등장 컷의 WARNING */
    SND_FLY_PAIN,      /* 초파리가 맞아 끽(체력이 줄수록 높다) */
    SND_FLY_EAT,       /* 초파리가 먹이를 먹음 */
    SND_WAVE_WARN,     /* 초파리의 날갯짓 예고 */
    SND_PUSHED,        /* 날갯짓 바람에 밀려남 */
    SND_UNSTUCK,       /* 초파리가 끈끈이에서 벗어남 */
    SND_HP_LOW,        /* 내 체력이 하나 남음: 두근 */
    SND_DOWNED,        /* 쓰러짐 */
    SND_FINISH,        /* 결정타(멈춘 순간의 칭) */
    SND_N
};
/* 소리 시험(make sound-test)이 묶어 들려주는 묶음 */
enum { SND_G_COMMON, SND_G_GAME, SND_G_CTRL, SND_G_BOSS, SND_G_N };
/* 갈래: 음량과 중요도. 조작음은 작고 짧게, 결과음은 또렷하게, 경고는 다른 소리에 밀리지 않게 */
enum { SND_CAT_ACT, SND_CAT_UI, SND_CAT_EVT, SND_CAT_RES, SND_CAT_ALERT, SND_CAT_N };

/* ---- 게임 쪽에서 부르는 것 ---- */
/* 소리를 켠다(on이 0이면 아무것도 하지 않는다). 소리 스레드를 띄우고 곧바로 돌아온다(붙는 일은 그 스레드가 한다).
 * 한 번만 부른다. 끝낼 때 snd_shutdown(atexit로 걸어도 된다) */
void snd_init(int on);
void snd_shutdown(void);
/* 소리 하나를 낸다. pan은 -1(왼쪽)~1(오른쪽), gain은 0~1. 막히지 않는다. 켜지 않았으면 아무것도 하지 않는다 */
void snd_play(int kind, float pan, float gain);
/* snd_play에 더해: step은 음 높이를 반음 단위로 올리고 내림(-24~24. 연속 득점이 음계를 타고 오를 때),
 * lvl은 세기(0~3. 클수록 화려한 음이 더 붙는다) */
void snd_play_ex(int kind, float pan, float gain, int step, int lvl);
/* snd_play_ex를 delay_ms(2550까지) 늦춰서. 화면의 사건보다 조금 앞서 불러 그 순간에 맞춰 들리게 할 때 쓴다 */
void snd_play_at(int kind, float pan, float gain, int step, int lvl, int delay_ms);
/* 소리를 넣은 때부터 스피커에서 들리기까지(ms): WSLg의 PulseAudio가 정한 버퍼(tlength 40ms)와 장치 쪽 지연(20ms),
 * build/logs/sound.log의 "버퍼 tlength 7056(40.0ms) ... 장치 쪽 지연 20.0ms". 화면 사건에 맞출 소리는 이만큼 앞서 낸다 */
#define SND_OUT_LAT_MS 60
int  snd_voice_onset_ms(int v);     /* 조각의 말소리가 시작하는 자리(ms. 앞머리의 숨, 약한 자음) */

/* 목소리의 말 */
enum { SND_V_READY, SND_V_THREE, SND_V_TWO, SND_V_ONE, SND_V_GO, SND_V_FEVER, SND_V_TIMEUP, SND_V_FINISH, SND_V_PERFECT, SND_V_WARNING, SND_V_COMBO, SND_V_BONUS,
       SND_V_WIN, SND_V_LOSE, SND_V_GATE, SND_V_KO, SND_V_DEFEAT, SND_V_SAFE, SND_V_CAUGHT, SND_V_CHAMP, SND_V_N };
const char *snd_voice_file(int v);   /* 조각 파일의 이름("ready") */
const char *snd_voice_text(int v);   /* 하는 말("Ready") */
/* 목소리를 쓸지(snd_init 전에 부른다. --no-voice). 환경 변수 SSP_VOICE=0이어도 쓰지 않는다 */
void snd_voice_enable(int on);
/* 말 하나를 낸다. pitch는 높이의 배율(1이 그대로. 높이면 빨라지고 짧아진다), delay_ms 뒤에(2550까지). 막히지 않는다 */
void snd_say(int v, float pan, float gain, float pitch, int delay_ms);
int  snd_voice_ms(int v);            /* 읽어 둔 조각의 길이(ms). 없으면 0 */
/* 보스전 초파리의 날갯소리. 그리는 장마다 부른다: pan은 내 시선에서 본 초파리의 좌우(-1~1), gain은 크기(0이면 끔),
 * pitch는 음 높이의 배율(1이 보통, 날아오르면 높다). 0.2초 넘게 부르지 않으면 저절로 잦아든다 */
void snd_buzz(float pan, float gain, float pitch);
/* 강물 소리: 보트 탈출을 하는 동안 그리는 장마다 on 1로 부른다. 0이거나 0.3초 넘게 부르지 않으면 0.3초에 걸쳐 잦아든다.
 * 음소거이면 나지 않는다 */
void snd_river(int on);
#define SND_RIVER_LEVEL 0.11f        /* 강물의 크기(SND_MASTER를 곱하기 전). 배경 음악과 첨벙보다 한참 작게 */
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
enum { SND_W_SQ50, SND_W_SQ25, SND_W_SQ12, SND_W_TRI, SND_W_SINE, SND_W_NOISE,
       SND_W_PULSE,                  /* 사각파의 폭이 pw0에서 pw1로 바뀐다 */
       SND_W_FM };                   /* 주파수 변조: 사인파를 fm_ratio배 높이의 사인파로 흔든다(금속성, 종소리) */
/* 음량 변화: 곧게 줄어듦, 빨리 줄어듦(타악기), 그대로(검사용),
 * 네 구간(atk_ms 동안 올라가고, dec_ms 동안 sus까지 내려가 머물다가, 끝의 rel_ms 동안 사라짐) */
enum { SND_E_LINE, SND_E_PERC, SND_E_FLAT, SND_E_ADSR };
typedef struct {
    uint16_t at_ms, dur_ms;          /* 소리의 시작에서 이 음이 나오는 때와 길이 */
    uint8_t  wave, env, atk_ms;
    uint8_t  hp;                     /* 잡음: 1이면 높은 쪽만 남긴다 */
    float    f0, f1;                 /* 시작과 끝의 주파수(Hz). 잡음이면 거르는 주파수 */
    float    vol;                    /* 0~1 */
    /* 아래는 0이면 쓰지 않는다 */
    uint8_t  var;                    /* 변형: 비트 k가 켜져 있으면 변형 k에서만 난다(0이면 늘) */
    uint8_t  lvl;                    /* 세기가 이 값 이상일 때만 난다 */
    uint8_t  fixed;                  /* 1이면 step과 흔들림으로 높이를 옮기지 않는다(도장의 쿵처럼 늘 같은 바닥) */
    uint8_t  dec_ms, rel_ms;         /* SND_E_ADSR의 내려가는 시간과 사라지는 시간 */
    float    sus;                    /* SND_E_ADSR의 머무는 크기(0~1) */
    float    vib_hz, vib_dep;        /* 떨림: 1초에 몇 번, 높이를 몇 배 흔드는가(0.02면 2%) */
    float    pw0, pw1;               /* SND_W_PULSE의 처음과 끝 폭(0.05~0.5) */
    float    ratio2;                 /* 두 음 화음: 이 배율 높이의 같은 파형을 겹친다(1.26이면 장3도, 1.5면 5도) */
    uint8_t  arp_ms;                 /* 빠른 분산 화음: 이 간격마다 0, arp[0], arp[1], arp[2] 반음을 돈다(0인 칸까지) */
    int8_t   arp[3];
    float    fm_ratio, fm_idx;       /* SND_W_FM: 흔드는 사인파의 배율과 깊이(음량 변화를 따라 줄어든다) */
    uint8_t  echo_n, echo_ms;        /* 메아리: echo_ms 뒤마다 echo_n번, 0.45배씩 작게, 좌우를 번갈아 */
    float    pan;                    /* 소리의 좌우에 더하는 값(-1~1). 왼쪽에서 오른쪽으로 지나가는 소리 */
} snd_note_t;

/* 섞는 것. 소리 스레드가 하나를 쓴다(검사는 따로 만든다) */
#define SND_VOICES 48
#define SND_MAX_SOUNDS 10            /* 동시에 나는 소리(종류 하나를 낸 것)의 한도 */
#define SND_BATCH_FULL 2             /* 한꺼번에 몰린 소리 가운데 중요한 이 수만 제 크기로 */
#define SND_BATCH_MAX 4              /* 그다음 둘은 줄여서, 나머지는 버린다 */
typedef struct {
    snd_note_t n;
    int on, wait, len, i;            /* 시작까지 남은 표본, 길이, 지난 표본 */
    float gl, gr;                    /* 좌우 음량(pan, gain, 음 자체의 vol을 곱한 것) */
    double ph, f, fmul;              /* 위상(0~1), 지금 주파수, 표본마다 곱할 값 */
    double ph2, phm, phv;            /* 화음, 변조, 떨림의 위상 */
    float arpm[4];                   /* 분산 화음의 배율 */
    int arpn, arps;                  /* 분산 화음의 음 수와 한 음의 표본 수 */
    uint32_t rnd;                    /* 잡음 */
    float lp;                        /* 잡음 거르개의 상태 */
    uint32_t sid;                    /* 어느 소리의 음인가(소리를 낼 때마다 새 번호) */
    uint8_t prio;                    /* 그 소리의 중요도(SND_CAT_*) */
} snd_voice_t;
typedef struct {
    snd_voice_t v[SND_VOICES];
    float master;
    uint32_t seed;                   /* 변형의 흔들림 */
    uint32_t sid;                    /* 다음 소리의 번호 */
    uint64_t clock;                  /* 섞은 표본 수 */
    uint16_t cnt[SND_N];             /* 종류마다 낸 수(변형을 번갈아 고른다) */
    uint64_t last[SND_N];            /* 종류마다 마지막으로 낸 때(clock) */
    /* 목소리: 한 말만 난다. 새 말이 오면 앞의 말은 5ms에 걸쳐 사라진다 */
    const int16_t *vo_pcm, *vo_old;
    int vo_n, vo_wait, vo_old_n, vo_fade;
    double vo_pos, vo_step, vo_old_pos, vo_old_step;
    float vo_gl, vo_gr, vo_old_gl, vo_old_gr;
    float duck;                      /* 효과음에 곱하는 값(말하는 동안 0.7로 부드럽게 내려간다) */
    /* 날갯소리 */
    float bz_pan, bz_gain, bz_pitch;         /* 목표 */
    float bz_cl, bz_cr, bz_p;                /* 지금(부드럽게 따라간다) */
    double bz_ph1, bz_ph2, bz_ph3;
    float bz_lp;
    /* 강물(보트 탈출을 하는 동안 깔리는 물소리. snd_mix_river) */
    float rv_target, rv_gain;                /* 켜짐의 목표와 지금(0.3초에 걸쳐 따라간다) */
    uint32_t rv_seedl, rv_seedr, rv_seed;    /* 왼쪽, 오른쪽 잡음(서로 달라 넓게 들린다), 흔들림과 꼴깍 */
    float rv_hl, rv_hr, rv_l1, rv_r1, rv_l2, rv_r2;   /* 거르개의 상태: 낮은 쪽 거르개(400Hz), 높은 쪽 거르개 두 겹 */
    float rv_amp, rv_amp_to, rv_cut, rv_cut_to;      /* 천천히 흔들리는 크기와 거르는 주파수 */
    int rv_ctl, rv_bwait, rv_blen, rv_bi;            /* 흔들림을 다시 정할 때까지, 다음 꼴깍까지, 꼴깍의 길이와 지난 표본 */
    double rv_bph, rv_bf, rv_bfm;                    /* 꼴깍의 위상, 주파수, 표본마다 곱할 값 */
    float rv_bl, rv_br, rv_bamp;
    uint32_t started;
} snd_mix_t;
void snd_mix_init(snd_mix_t *m);
void snd_mix_note(snd_mix_t *m, const snd_note_t *n, float pan, float gain);
void snd_mix_start(snd_mix_t *m, int kind, float pan, float gain);   /* 그 종류의 음들을 모두 넣는다 */
/* 소리 하나를 낸다: 변형을 번갈아 고르고, 높이와 크기를 조금 흔들고(종류마다 정한 만큼), step 반음 옮기고, 세기 lvl에
 * 맞는 음만 넣는다. 갈래의 음량을 곱한다. 같은 종류를 방금(40ms 안) 냈거나 동시에 나는 소리가 한도이고 이것이 더
 * 중요하지 않으면 내지 않고 0을 돌려준다(더 중요하면 가장 덜 중요한 소리를 끊는다) */
int  snd_mix_play(snd_mix_t *m, int kind, float pan, float gain, int step, int lvl);
int  snd_mix_play_at(snd_mix_t *m, int kind, float pan, float gain, int step, int lvl, int delay_ms);   /* delay_ms 뒤에 */
void snd_mix_buzz(snd_mix_t *m, float pan, float gain, float pitch);
void snd_mix_river(snd_mix_t *m, int on);                          /* 강물을 켜고 끈다(0.3초에 걸쳐) */
void snd_mix_render(snd_mix_t *m, int16_t *out, int frames);        /* 좌우가 번갈아 놓인 frames쌍 */
int  snd_mix_busy(const snd_mix_t *m);                              /* 아직 나오는(또는 나올) 음의 수 */
int  snd_mix_sounds(const snd_mix_t *m);                            /* 아직 나오는 소리의 수 */
int  snd_kind_notes(int kind, const snd_note_t **notes);            /* 종류의 음 목록과 수 */
const char *snd_kind_name(int kind);
const char *snd_kind_id(int kind);                                  /* 이름표의 이름("SND_GAIN") */
int  snd_kind_group(int kind);                                      /* SND_G_* */
int  snd_kind_cat(int kind);                                        /* SND_CAT_* */
int  snd_kind_vars(int kind);                                       /* 변형의 수(1 이상) */
int  snd_kind_ms(int kind);                                         /* 가장 긴 변형의 길이(메아리 포함, ms) */
float snd_cat_gain(int cat);                                        /* 갈래의 음량 */

/* 목소리 조각. 파일 꼴: "SSPV"(4바이트) + 표본율(u32) + 표본 수(u32, 둘 다 작은 끝) + 16비트 모노 표본(작은 끝) */
typedef struct { int16_t *pcm; int n, rate; } snd_vclip_t;
#define SND_VCLIP_MAX (16000 * 3)    /* 조각 하나의 가장 긴 길이(표본) */
int  snd_vclip_parse(const uint8_t *b, size_t n, snd_vclip_t *out);   /* 0이면 됐다(out->pcm은 새로 잡는다). 꼴이 틀리면 -1 */
int  snd_vclip_load(const char *path, snd_vclip_t *out);              /* 0이면 됐다. 없거나 깨졌으면 -1 */
void snd_vclip_free(snd_vclip_t *c);
#define SND_VOICE_LEVEL 0.5f         /* 목소리의 크기(효과음과 달리 SND_MASTER를 곱하지 않는다) */
/* 말을 낸다: 앞의 말을 끊고 delay_ms 뒤에 c를 pitch배 빠르기로. c가 비었으면 아무것도 하지 않는다 */
void snd_mix_say(snd_mix_t *m, const snd_vclip_t *c, float pan, float gain, float pitch, int delay_ms);
int  snd_mix_saying(const snd_mix_t *m);                            /* 말이 나오는(또는 나올) 중인가 */

/* 게임 쪽 스레드들이 넣고 소리 스레드가 꺼내는 고리. 넣는 쪽이 여럿이어도 된다(넣는 동안 다른 쪽은 버리고 돌아간다) */
#define SND_RING 64
typedef struct { uint8_t kind; int8_t pan; uint8_t gain; int8_t step; uint8_t lvl, pad[3]; } snd_req_t;   /* pan: -100~100, gain: 0~255 */
/* 효과음의 요청은 pad[0]이 늦출 시간(10ms 단위). 목소리의 요청은 kind가 SND_REQ_VOICE + 말이고, step은 높이(백분율로 100에서 더한 값), pad[0]은 늦출 시간(10ms 단위) */
#define SND_REQ_VOICE 200
/* 검사용: 소리 스레드 없이 켠 것처럼 하고(목소리 조각도 읽는다) 넣은 요청을 꺼내 본다 */
void snd_test_capture(void);
int  snd_test_pop(snd_req_t *r);
/* 한 번에 꺼낸 요청들을 낸다: 같은 종류는 가장 큰 것 하나만, 중요한 차례로 SND_BATCH_FULL개는 제 크기로,
 * SND_BATCH_MAX개까지는 0.6배로, 나머지는 버린다. 낸 수를 돌려준다(q의 차례는 바뀐다) */
int  snd_mix_batch(snd_mix_t *m, snd_req_t *q, int n);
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
