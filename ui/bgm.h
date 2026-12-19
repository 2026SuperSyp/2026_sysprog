/* bgm.h : 배경 음악 (클라이언트 전용, ui/bgm.c)
 *
 * 녹음한 파일 없이 C 코드 안의 음표 표로 곡을 적고 칩 음원 방식(펄스파, 삼각파, 잡음)으로 연주한다.
 * 연주기는 다섯 갈래(가락: 펄스 폭이 천천히 바뀌고 조금 어긋난 두 발진기, 반주: 화음을 분산화음이나 끊어 치기로,
 * 베이스: 삼각파와 걸러낸 펄스, 타악: 잡음과 내려가는 사인, 대선율: 가락 아래의 둘째 줄)와 가락의 짧은 메아리,
 * 세기를 올리면 더하는 한 겹(가락을 한 칸 늦게 한 옥타브 위로 따라가는 얇은 펄스와 16분 하이햇)을 박자에 맞춰 돌린다.
 * 곡은 A, B 두 구간(구간 끝마다 필인)이고 끝나면 처음으로 돌아가 끊김 없이 이어진다. 가락은 모두 이 게임을 위해 지은 것이다.
 *
 * 스레드: 게임 쪽은 bgm_play로 "이 곡을 이렇게"를 원자 값 하나에 적기만 한다(막히지 않는다). 소리 스레드는 효과음을 섞은
 * 다음 bgm_add로 음악을 더한다. 곡이 바뀌면 0.12초에 걸쳐 줄이고 새 곡을 0.15초에 걸쳐 키운다. 같은 곡에서 바꿔 연주하기,
 * 세기, 음량만 바뀌면 처음으로 돌아가지 않고 갈래마다의 음량만 부드럽게 옮긴다(규칙 카드 -> 카운트다운 -> 진행이 이어진다).
 *
 * 끄기: 효과음을 끄면(--no-sound, SSP_SOUND=0, M 키) 음악도 나지 않는다. 음악만 끄려면 클라이언트의 --no-music 이나
 * 환경 변수 SSP_MUSIC=0. 음악은 효과음보다 작다(BGM_MASTER). */
#ifndef SSP_BGM_H
#define SSP_BGM_H

#include <stdint.h>

/* 곡 */
enum {
    BGM_NONE = 0,
    BGM_TITLE,         /* 입장 화면, 로비 */
    BGM_ROCK,          /* 돌 피하기 */
    BGM_SWAT,          /* 파리채 피하기 */
    BGM_FOOD,          /* 음식 골라 먹기 */
    BGM_FLAP,          /* 플래핑 플라이 */
    BGM_WEB,           /* 거미줄 탈출 */
    BGM_BOAT,          /* 보트 탈출 */
    BGM_RUN,           /* 초파리 추격(미니게임, 보스전 1페이즈) */
    BGM_FIGHT,         /* 보스전 2페이즈 3D 싸움 */
    BGM_JUDGE,         /* 판정: 점수를 세는 동안 */
    BGM_WIN,           /* 판정: 이김, 비겨서 통과 */
    BGM_LOSE,          /* 판정: 짐 */
    BGM_AWARD,         /* 숨은 보너스 시상 */
    BGM_GATE_GO,       /* 갈림길: 보스전 진출! */
    BGM_GATE_FAIL,     /* 갈림길: 보스전에 못 감 */
    BGM_WARN,          /* 보스전 등장 컷(WARNING) */
    BGM_BOSS_WIN,      /* 3D 싸움 이김 */
    BGM_BOSS_LOSE,     /* 3D 싸움 짐 */
    BGM_DRUMROLL,      /* 1등 발표의 두구두구 밑에 까는 낮은 지속음(타악 없음) */
    BGM_RANK,          /* 최종 랭킹 */
    BGM_N
};

/* 바꿔 연주하기 */
enum {
    BGM_V_FULL = 0,    /* 그대로 */
    BGM_V_SOFT,        /* 가락과 베이스 위주로 여리게, 0.95배 빠르기(규칙 카드) */
    BGM_V_PULSE,       /* 베이스와 화음만, 타악 없음(카운트다운: 3, 2, 1과 박자가 부딪치지 않게) */
    BGM_V_N
};

#define BGM_MASTER 0.06f             /* 음악 전체의 음량(최대의 이만큼). 꼭대기가 효과음 한 소리의 꼭대기(0.1~0.15)보다 낮다 */
#define BGM_FAST   1.08f             /* 세기 2(마지막 10초)의 빠르기 배율 */

/* ---- 게임 쪽에서 부르는 것 ---- */
/* 음악을 켜고 끈다. on이 0이거나 환경 변수 SSP_MUSIC=0이면 끈다. snd_init 다음에 한 번 부른다 */
void bgm_setup(int on);
int  bgm_enabled(void);
/* 이 곡을 낸다. var는 BGM_V_*, level은 세기 0~2(1: 한 겹 더, 2: 한 겹 더하고 BGM_FAST배 빠르게), gain은 0~1(효과음이
 * 주인공인 순간에 낮춘다). 같은 값이면 아무것도 바뀌지 않는다. 막히지 않는다. 어느 스레드에서 불러도 된다 */
void bgm_play(int track, int var, int level, float gain);

/* 화면에서 곡을 고른다(core/client.c가 채워 그리는 장마다 부른다) */
enum {
    BGM_S_TITLE,       /* 입장 화면, 접속 중 */
    BGM_S_LOBBY,
    BGM_S_CARD,        /* 규칙 카드. title, chase */
    BGM_S_READY,       /* 카운트다운(READY, GO). title, chase */
    BGM_S_PLAY,        /* 미니게임 진행. title, chase, last10, fever */
    BGM_S_VERDICT,     /* 판정. result(0 공개 전, 1 이김이나 통과, 2 짐, 3 관전), since(공개 뒤 초) */
    BGM_S_AWARD,       /* 숨은 보너스 시상 */
    BGM_S_GATE_GO,     /* 갈림길: 보스전 진출 */
    BGM_S_GATE_FAIL,   /* 갈림길: 아무도 못 감 */
    BGM_S_WARN,        /* 보스전 등장 컷 */
    BGM_S_BOSS_HELP,   /* 3D 싸움이 시작하기 전의 키 안내 */
    BGM_S_FIGHT,       /* 3D 싸움. fly_hp(0~1), outcome(0 싸우는 중, 1 이김, 2 짐), since(승패가 난 뒤 초) */
    BGM_S_CHAMP,       /* 1등 발표. champ_tick(발표의 틱) */
    BGM_S_RANK,        /* 최종 랭킹 표 */
    BGM_S_N
};
typedef struct {
    int screen;
    const char *title;               /* 이번 스테이지(phase_msg_t의 title). "연장전"이면 앞의 미니게임 곡을 세게 */
    int chase;                       /* 보스전 1페이즈(초파리 추격)의 단계 */
    int last10, fever;
    int result;
    double since;
    float fly_hp;
    int outcome;
    int champ_tick;
} bgm_scene_t;
typedef struct { int track, var, level; float gain; } bgm_cmd_t;
/* 화면에 맞는 곡을 고른다. 모든 화면에 곡이 있다(BGM_NONE을 돌려주지 않는다). 미니게임의 곡을 기억해 두었다가
 * 연장전에 쓴다(부르는 스레드 하나만 쓴다) */
bgm_cmd_t bgm_pick(const bgm_scene_t *s);
int bgm_stage_track(const char *title);              /* 스테이지 이름 -> 곡. 모르는 이름이면 BGM_NONE */

/* ---- 곡의 정보(sound_test, 검사) ---- */
typedef struct {
    const char *name, *where, *mood;
    int bpm, beats, spb, bars;       /* 한 박의 빠르기, 한 마디의 박 수, 한 박의 칸 수, 마디 수 */
    int key;                         /* 으뜸음(0 도 ~ 11 시), 단조면 +12 */
} bgm_info_t;
bgm_info_t bgm_info(int track);
const char *bgm_key_name(int key);
/* 곡 표를 읽는다(처음 한 번). 표가 틀렸으면(마디의 칸 수가 박자와 다름, 모르는 음 이름) 그 곡과 까닭을 why에 적고 -1 */
int bgm_load(char *why, int cap);
/* 곡의 갈래(BGM_L_*)가 몇 칸이고 칸마다 무엇인지(검사용). 음이면 MIDI 번호(12 이상), 0은 앞의 음을 잇기, 1은 쉼.
 * 반주 갈래의 음은 화음의 밑음이다(화음의 꼴은 따로 적는다). 타악은 비트(BGM_D_*) */
int bgm_lane(int track, int lane, const uint8_t **steps);
float bgm_freq(int midi);                            /* MIDI 번호 -> Hz(69 = 라 = 440Hz) */

/* ---- 연주기(소리 스레드가 하나를 쓰고 검사는 따로 만든다) ---- */
enum { BGM_L_LEAD, BGM_L_COMP, BGM_L_BASS, BGM_L_DRUM, BGM_L_COUNTER, BGM_LANES };
enum { BGM_MIX_OCT = BGM_LANES, BGM_MIX_HATS, BGM_MIX_N };          /* 세기 1에서 더하는 두 겹 */
enum { BGM_D_KICK = 1, BGM_D_SNARE = 2, BGM_D_HAT = 4, BGM_D_OPEN = 8, BGM_D_SOFT = 16, BGM_D_GHOST = 32, BGM_D_CRASH = 64 };
#define BGM_ECHO 16384               /* 짧은 메아리의 길이 상한(표본, 0.37초) */
typedef struct {
    double ph, ph2, lfo;             /* 위상(0~1), 조금 어긋난 둘째 발진기의 위상, 떨림의 위상 */
    float f;                         /* 지금 주파수 */
    float env, lp;                   /* 지금 음량 변화 값, 베이스의 거르개 */
    int age, gate;                   /* 음이 나온 뒤의 표본, 떼는 때(표본). gate가 0이면 떼었다 */
    int on;
} bgm_voice_t;
typedef struct {
    float env, amp;                  /* 타악 하나의 남은 음량 */
    double ph;
    float lp, lp2;
    int age;
} bgm_drum_t;
typedef struct {
    int track, var, level;           /* 지금 연주하는 것 */
    float gain, gain_to;             /* 음량(효과음이 주인공일 때 낮춘다) */
    float fade;                      /* 곡을 바꿀 때의 줄였다 키우기(0~1) */
    int want;                        /* 바꾸려는 곡(줄이는 중이면 다 줄인 뒤 바꾼다) */
    double pos;                      /* 곡 안의 자리(칸, 소수) */
    int step;                        /* 지금 칸 */
    float mix[BGM_MIX_N], mix_to[BGM_MIX_N];         /* 갈래마다의 음량과 세기 1의 두 겹(BGM_MIX_OCT, BGM_MIX_HATS) */
    float tempo, tempo_to;
    bgm_voice_t lead, cnt, bass, oct, comp[4];       /* 가락, 대선율, 베이스, 옥타브 위로 따라가는 가락, 반주(화음 4음까지) */
    int chord[5], chord_n, arp;      /* 지금 반주 화음의 음들과 분산화음의 차례 */
    bgm_drum_t d[5];                 /* 킥, 스네어, 닫힌 하이햇, 열린 하이햇, 심벌 */
    float echo[BGM_ECHO];            /* 가락과 대선율의 짧은 메아리 */
    int echo_i, echo_len;
    double lfo;                      /* 펄스 폭을 천천히 바꾸는 떨림 */
    /* 받은 곡(ui/assets/bgm/)을 트는 중이면 file이 1이고 아래로 그 자리를 센다 */
    int file;
    uint32_t fpos;                   /* 다음에 풀 표본 */
    int fpred, fidx;                 /* ADPCM 풀기의 예측값과 걸음 번호 */
    double fph;                      /* 표본 사이의 자리(파일의 표본율 -> 44100) */
    float fprev, fcur, fvol, fvol_to;
    uint32_t rnd;
    uint64_t frames;                 /* 만든 표본 쌍(검사가 본다) */
} bgm_t;
void bgm_init(bgm_t *b);
/* 연주할 것을 정한다(소리 스레드에서는 bgm_add가 게임 쪽의 요청을 읽어 부른다) */
void bgm_set(bgm_t *b, int track, int var, int level, float gain);
/* 좌우가 번갈아 놓인 frames쌍의 float에 음악을 더한다(-1~1 크기, BGM_MASTER를 곱한 것) */
void bgm_render(bgm_t *b, float *out, int frames);
/* 소리 스레드: 효과음을 섞은 16비트 표본에 음악을 더한다. 끄거나 음소거(muted)이면 표본을 만들지 않고 돌아간다 */
void bgm_add(int16_t *pcm, int frames, int muted);
uint64_t bgm_frames(void);                           /* bgm_add가 지금까지 만든 표본 쌍(검사) */

/* ---- 받은 곡(ui/assets/bgm/의 .bgm 파일, 출처와 라이선스는 ui/assets/bgm/SOURCE.txt) ----
 * 로비, 음식 골라 먹기, 거미줄 탈출, 추격, 3D 싸움은 받은 곡을 튼다. 파일이 없거나 깨졌으면 그 장면은 합성 곡으로 돌아간다.
 * 파일: "SSPM", 표본율, 표본 수, 되풀이 시작(작은 끝 32비트), 첫 예측값(16비트), 첫 걸음 번호(8비트), 0, 그 뒤 모노 IMA
 * ADPCM(표본마다 4비트, 앞 표본이 낮은 4비트). 끝까지 가면 되풀이 시작으로 돌아간다. 끝의 0.3초는 읽을 때 되풀이 시작
 * 바로 앞의 0.3초와 겹쳐 이어 두어(같은 힘으로 넘김) 이음매에서 튀지 않는다 */
/* 시작할 때 한 번 읽는다(bgm_setup이 부른다). 저장소 맨 위의 ui/assets/bgm/, 없으면 실행 파일에서 두 층 위. 읽은 곡 수 */
int  bgm_files_load(void);
void bgm_files_use(int on);                          /* 검사: 0이면 받은 곡을 쓰지 않는다(합성 곡) */
int  bgm_has_file(int track);                        /* 그 곡을 받은 곡으로 트는가 */
const char *bgm_file_title(int track);               /* 받은 곡의 제목과 저자. 없으면 NULL */
/* 받은 곡의 되풀이 자리(검사): 표본율, 표본 수, 되풀이 시작. 없으면 0 */
int  bgm_file_loop(int track, uint32_t *rate, uint32_t *n, uint32_t *loop);

#endif
