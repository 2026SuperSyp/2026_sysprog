/* protocol.h : 통신 규격 (코어 전용)
 *
 * 메시지는 8바이트 머리와 내용으로 되어 있다. 같은 틀을 두 곳에서 쓴다.
 *   - 클라이언트와 서버 사이의 TCP 소켓
 *   - 서버와 스테이지 프로세스 사이의 파이프
 * 숫자는 리틀 엔디언이다. 구조체는 양쪽이 같은 컴파일러로 빌드된다고 보고 그대로 보낸다
 * (채움 바이트가 생기지 않게 크기 순서를 맞춰 두었다).
 * 모르는 종류의 메시지는 len만큼 건너뛴다. len이 상한을 넘으면 접속을 끊는다. */
#ifndef SSP_PROTOCOL_H
#define SSP_PROTOCOL_H

#include <stdint.h>

#define PROTO_VERSION    12            /* 12: 보스전의 순서가 추격(1페이즈) 다음 3D 싸움(2페이즈)이 되었다. phase_msg_t의 flags에
                                        *     PHASE_F_CHASE, 추격 동안의 lives는 3D 싸움에 들고 갈 체력.
                                        * 11: 숨은 보너스(MSG_AWARDS, awards_msg_t), 스테이지 INFO의 flags(INFO_SCORE_AT_END)와
                                        *     그것을 클라이언트에 넘기는 phase_msg_t의 flags.
                                        * 10: 판정의 보너스와 연승(phase_msg_t의 bonus, bonus_flags, streak, max_combo).
                                        * 9: 탈락한 뒤의 부활과 넘기기(frame_head_t의 state, FRAME_FAST), HELLO의 bot.
                                        * 8: 할 일 한 마디(info_msg_t와 phase_msg_t의 verb), 부활(phase_msg_t의 revived).
                                        * 7: 재접속(HELLO와 WELCOME에 세션 토큰).
                                        * 6: 보스전 초파리의 나는 자세와 벽에 붙기(boss_snap_t에 높이, 기울기).
                                        * 5: 보스전 초파리의 다리(boss_snap_t에 걸음의 위상과 크기).
                                        * 4: 보스전의 먹이(boss_snap_t에 놓인 먹이와 먹는 상태).
                                        * 3: 보스전의 키(스페이스 뛰기, E 쓰기, R 막기), boss_snap_t의 막기와 높이.
                                        * 2: 보스전의 시선 입력(INPUT_LOOK), MSG_BOSS에 붙는 뇌 표시, boss_snap_t의 각도 */
#define PROTO_PORT       4620
#define PROTO_MAX_LEN    (256u * 1024u)
#define PROTO_NAME_LEN   16
#define PROTO_SEATS      3             /* 참가자 자리 수. 그 뒤로 들어온 사람은 관전자다 */
#define PROTO_PANES      8             /* 화면 메시지 하나에 담는 칸의 최대 수 */
#define PROTO_GROUPS     32            /* 뇌 집단 값을 담는 칸 수(BRAIN_GROUP_COUNT 이상) */

typedef struct {
    uint32_t len;                      /* 머리 뒤에 오는 내용의 길이 */
    uint8_t  type;                     /* MSG_* */
    uint8_t  flags;
    uint16_t slot;                     /* 보낸 사람 또는 대상의 자리 */
} msg_hdr_t;

enum {
    /* 클라이언트 <-> 서버 */
    MSG_HELLO = 1,                     /* C->S  hello_msg_t. 접속 뒤 첫 메시지 */
    MSG_WELCOME,                       /* S->C  welcome_msg_t */
    MSG_REJECT,                        /* S->C  이유를 적은 글자열. 보낸 뒤 서버가 끊는다 */
    MSG_PHASE,                         /* S->C  phase_msg_t. 단계가 바뀌거나 로비 상태가 바뀔 때 */
    MSG_INPUT,                         /* C->S, S->스테이지  input_msg_t */
    MSG_FRAME,                         /* 스테이지->S->C  frame_head_t와 줄여 담은 그림들 */
    MSG_PING,
    MSG_PONG,
    MSG_TOP,                           /* S->C  top_msg_t. 접속한 직후와 한 판이 끝났을 때 */
    MSG_BOSS,                          /* S->C  boss_snap_t(boss/boss.h), boss_brain_msg_t, 뇌 지도(flags에 FRAME_HAS_MAP이
                                          있을 때)를 차례로 붙인 것. 보스전 동안 틱마다. 최신 것만 있으면 된다 */
    MSG_AWARDS,                        /* S->C  awards_msg_t. 판이 끝나 랭킹으로 갈 때 랭킹의 MSG_PHASE보다 먼저, 그리고
                                          랭킹 단계에 들어온 사람에게 */
    /* 서버 <-> 스테이지 */
    MSG_INFO = 32,                     /* 스테이지->S  info_msg_t. 뜨자마자 한 번 */
    MSG_TICK,                          /* S->스테이지  내용 없음. 한 틱을 진행하라 */
    MSG_RESULT,                        /* 스테이지->S  result_msg_t. 마지막 틱 뒤에 한 번 */
};

/* 서버 찾기(UDP). 클라이언트가 같은 망 전체에 "서버 있나요"를 보내면(브로드캐스트, 포트는 PROTO_PORT) 서버가 보낸
 * 사람에게만 답한다. 그 답이 온 주소가 서버의 주소다. TCP 접속과는 따로 도는 한 번 묻고 한 번 답하는 대화다 */
#define FIND_MAGIC 0x46505353u         /* "SSPF" */
typedef struct {
    uint32_t magic;                    /* FIND_MAGIC */
    uint16_t version;                  /* PROTO_VERSION */
    uint16_t port;                     /* 답: 게임이 도는 TCP 포트. 물음에서는 0 */
    uint8_t  phase, n_seats;           /* 답: 지금 단계와 앉아 있는 사람 수 */
    uint8_t  pad[2];
    char     host[32];                 /* 답: 서버 컴퓨터의 이름 */
} find_msg_t;

/* 단계. 게임 마스터의 상태 기계와 같다. */
enum { PH_LOBBY = 0, PH_CARD, PH_READY, PH_PLAY, PH_VERDICT, PH_BOSS, PH_RANK };

/* 보스전 갈림길: 마지막 라운드의 판정 뒤에 GATE_MS 동안 "보스전 진출!"(기회가 남은 사람이 있다) 또는 "보스전 실패"(아무도
 * 없다. 랭킹을 거쳐 처음으로 돌아간다)를 알린다. 단계를 따로 두지 않고 보스전 첫 단계와 랭킹의 앞부분을 쓴다: 서버는 그만큼
 * 보스전 1페이즈(추격)의 규칙 설명(추격이 없으면 3D 싸움의 첫 틱)과 랭킹의 끝을 늦추고, 클라이언트는 그동안 갈림길 화면을
 * 그린다. 통신 내용은 그대로다 */
#define GATE_MS          3000

typedef struct {
    uint16_t version;                  /* PROTO_VERSION */
    uint16_t peek;                     /* 1이면 역대 순위(MSG_TOP)만 받고 끊는다. 자리에 앉지 않는다 */
    char     name[PROTO_NAME_LEN];
    uint8_t  bot;                      /* 1이면 사람이 아니다(client --bot). 봇은 "남은 시간 넘기기"를 막지 않는다 */
    uint8_t  pad[3];
    uint64_t token;                    /* 재접속: 전에 받은 세션 토큰. 처음 들어오는 것이면 0 */
} hello_msg_t;
/* 세션 토큰은 서버가 접속마다 무작위로 만들어 그 사람에게만 알려 주는 수다. 게임 도중에 접속이 끊긴 사람이 다시 들어오며
 * 이 수를 대면, 서버는 그 사람이 앉아 있던 자리(점수, 남은 기회, 이번 라운드의 칸)를 돌려준다. 남이 이름만 대고
 * 그 자리에 앉을 수는 없다. 새 접속에는 새 토큰을 주고, 다음 재접속에는 그것을 쓴다 */
typedef struct {
    uint16_t version;
    uint16_t slot;                     /* 서버가 준 접속 번호 */
    uint8_t  pad[4];
    uint64_t token;                    /* 이 접속의 세션 토큰 */
} welcome_msg_t;

/* 단계가 바뀔 때 클라이언트가 화면을 그리는 데 필요한 것을 한 번에 싣는다. */
typedef struct {
    uint32_t ms_left;                  /* 이 단계가 끝날 때까지 남은 시간. 로비는 0 */
    int32_t  score[PROTO_SEATS];       /* 이번 라운드 점수(판정 단계) */
    int32_t  total[PROTO_SEATS];       /* 누적 점수(보너스를 더한 것) */
    int32_t  bonus[PROTO_SEATS];       /* 이번 라운드의 판정에서 누적 점수에 더한 보너스(판정 단계, core/combo.h) */
    int32_t  fly_score;                /* 이번 라운드 초파리 점수 */
    uint8_t  phase;                    /* PH_* */
    uint8_t  round;                    /* 1부터. 로비에서는 0 */
    uint8_t  n_rounds;
    uint8_t  n_seats;                  /* 지금 앉아 있는 참가자 수 */
    int8_t   me;                       /* 받는 사람의 자리. 관전자는 -1 */
    int8_t   host;                     /* 방장의 자리. 없으면 -1 */
    int8_t   pane_of[PROTO_SEATS];     /* 그 자리의 사람이 이번 라운드에 쓰는 칸. 안 뛰면 -1 */
    uint8_t  seated[PROTO_SEATS];      /* 자리에 사람이 있는가 */
    uint8_t  ready[PROTO_SEATS];
    uint8_t  lives[PROTO_SEATS];
    uint8_t  passed[PROTO_SEATS];      /* 이번 라운드에서 초파리를 이겼는가(판정 단계) */
    uint8_t  revived[PROTO_SEATS];     /* 기회 0에서 이번 라운드를 이겨 기회 1개로 돌아왔는가(판정 단계) */
    uint8_t  bonus_flags[PROTO_SEATS]; /* 받은 보너스의 가지(core/combo.h의 BONUS_F_*, 판정 단계) */
    uint8_t  streak[PROTO_SEATS];      /* 이번 라운드까지 연달아 이긴 판 수(판정 단계) */
    uint8_t  max_combo[PROTO_SEATS];   /* 이번 라운드의 최고 콤보(판정 단계, 255까지) */
    uint8_t  flags;                    /* 아래 여섯 비트는 이번 스테이지의 INFO_*(아래 info_msg_t의 flags). INFO_SCORE_AT_END이면
                                          진행 화면이 마지막 10초의 1.2배(core/late.h)를 알리지 않는다. 그 위는 PHASE_F_CHASE,
                                          맨 위 비트는 PHASE_F_NO_BOSS */
    uint8_t  pause;                    /* 일시 정지(아래 PAUSE_*). 전에는 채움 바이트(늘 0)였던 자리라 모르는 쪽은 보지 않을 뿐이다 */
    uint8_t  pad;
    char     name[PROTO_SEATS][PROTO_NAME_LEN];
    char     title[32];                /* 이번 스테이지 */
    char     rule[96];
    char     controls[48];
    char     verb[24];                 /* 할 일 한 마디. 없으면 빈 글자열 */
} phase_msg_t;
_Static_assert(sizeof(phase_msg_t) == 328, "phase_msg_t에 채움 바이트가 없어야 한다");

/* 역대 순위. 랭킹 파일에서 점수가 높은 순서로 뽑은 것이다. i번째가 i+1등이다. */
#define PROTO_TOP_N 10
typedef struct {
    int32_t  score[PROTO_TOP_N];
    uint8_t  n;                        /* 채워진 줄 수 */
    uint8_t  fresh[PROTO_TOP_N];       /* 방금 끝난 판에서 나온 기록이면 1 */
    uint8_t  pad;
    char     name[PROTO_TOP_N][PROTO_NAME_LEN];
} top_msg_t;

/* 숨은 보너스(core/awards.h). 받은 사람이 있는 상만 공개하는 차례대로 담는다. 랭킹 단계 메시지의 total에는 이미 더해져
 * 있다. 서버는 랭킹 단계를 core/awards.h의 awards_reveal_ms(n)만큼 늘리고, 클라이언트는 그동안 상을 하나씩 공개한 뒤
 * 순위를 보여 준다 */
typedef struct {
    int32_t  before[PROTO_SEATS];      /* 보너스를 더하기 전의 누적 점수 */
    uint8_t  n;                        /* 담긴 상의 수(0~3) */
    uint8_t  pad[3];
    struct {
        uint8_t kind;                  /* AWARD_* */
        uint8_t winners;               /* 받은 자리의 비트(1 << 자리) */
        uint8_t points;
        uint8_t stat;                  /* 근거: 아깝게 진 판 수, 최고 콤보, 앞지른 사람 수(255까지) */
    } award[3];
} awards_msg_t;
_Static_assert(sizeof(awards_msg_t) == 28, "awards_msg_t에 채움 바이트가 없어야 한다");

/* 입력. 클라이언트는 해석만 한 원시 사건을 올린다.
 *   C->S        kind, flags, code는 ui의 in_event_t와 같다. 마우스의 x, y는 전체 화면(240x134) 픽셀이다.
 *               보스전에서는 kind가 INPUT_LOOK인 것도 올린다: code가 내가 보는 방향(0..65535가 한 바퀴)이다.
 *               마우스로 도는 양은 클라이언트가 계산하고 서버에는 결과인 방향만 알린다.
 *   S->스테이지  player가 채워진다. 키는 code가 SK_*이고, 마우스의 x, y는 칸 기준 좌표다. */
#define INPUT_LOOK 3
typedef struct {
    uint8_t  kind;                     /* 1: 키, 2: 마우스, 3: 보스전의 시선(INPUT_LOOK) */
    uint8_t  flags;                    /* 마우스: 1이면 왼쪽 버튼이 눌려 있다 */
    uint16_t code;
    int16_t  x, y;
    uint8_t  player;
    uint8_t  pad[3];
} input_msg_t;

/* 화면. 앞 화면에 기대지 않는 완결된 그림이다.
 * 머리 뒤에 (n_panes + 1)개의 그림이 온다. 첫째가 초파리 칸이고 그 뒤가 참가자 칸이다.
 * 그림 하나는 4바이트 길이와 그만큼의 바이트이고, (개수, 색 번호) 쌍으로 줄여 담는다.
 * flags에 FRAME_HAS_MAP이 있으면 뇌 지도 하나가 더 온다(칸마다 뉴런 유무, 발화, 표시 순서로 w*h씩).
 * flags의 FRAME_FAST는 서버가 클라이언트로 넘길 때 켠다: 지금 남은 시간을 빨리 감는 중이다.
 * FRAME_AUTO_MASK 자리의 두 비트도 서버가 채운다: 0이 아니면 그 초 뒤에 저절로 빨리 감기 시작한다(1~3). */
#define FRAME_HAS_MAP 1
#define FRAME_FAST    2
#define FRAME_AUTO_SHIFT 2
#define FRAME_AUTO_MASK  0x0C
/* state[i]는 칸 i의 참가자가 지금 뛰는 중인지다. 아래 두 비트(FRAME_STATE_MASK)가 stage.h의 STAGE_*이고,
 * FRAME_SKIP이 켜져 있으면 그 참가자가 "남은 시간 넘기기"(스페이스)를 눌렀다. 뛰는 중인 참가자는 0이다. */
#define FRAME_STATE_MASK 0x03
#define FRAME_SKIP       0x80
/* pad는 채움 바이트였던 자리다(모르는 쪽은 보지 않을 뿐이다). 스테이지 실행기가 골든 타임(core/late.h)을 알린다:
 * FRAME_PAD_GOLD_SOON은 시작 1초 전부터, FRAME_PAD_GOLD는 점수가 두 배인 3초 동안 켠다. 서버는 그대로 넘긴다 */
#define FRAME_PAD_GOLD_SOON 0x01
#define FRAME_PAD_GOLD      0x02
typedef struct {
    uint16_t tick, n_ticks;
    int32_t  score[PROTO_PANES];
    int32_t  fly_score;
    uint8_t  n_panes;
    uint8_t  map_w, map_h;
    uint8_t  pad;                      /* 골든 타임(FRAME_PAD_GOLD_SOON, FRAME_PAD_GOLD). 다른 비트는 0 */
    uint8_t  state[PROTO_PANES];
    uint8_t  stim[PROTO_GROUPS];       /* 뇌 집단별 자극(0~255) */
    uint8_t  rate[PROTO_GROUPS];       /* 뇌 집단별 반응(0~255) */
} frame_head_t;

/* 보스전의 뇌 표시. 미니게임의 화면 메시지에 실리는 뇌 값과 같은 것이다. 보스전에서는 MSG_BOSS의 상태 뒤에 붙는다
 * (따로 보내면 "최신 것만" 보내는 칸에서 상태와 서로 밀어낸다).
 * flags에 FRAME_HAS_MAP이 있으면 뒤에 뇌 지도가 온다(화면 메시지의 뇌 지도와 같은 모양). */
typedef struct {
    uint8_t  stim[PROTO_GROUPS];       /* 뇌 집단별 자극(0~255) */
    uint8_t  rate[PROTO_GROUPS];       /* 뇌 집단별 반응(0~255) */
    uint8_t  map_w, map_h;
    uint8_t  takeoff;                  /* 초파리가 뛰어오르는 기준. 달아남 반응이 이 값 이상이면 뛴다(0~255) */
    uint8_t  pad;
} boss_brain_msg_t;

#define INFO_SCORE_AT_END 1            /* info_msg_t의 flags: 점수가 판 끝에만 정해진다(stage_info_t의 score_at_end) */
#define INFO_SCORE_BY_TIME 2           /* info_msg_t의 flags: 판 도중의 점수가 시간에 따라 저절로 오른다(stage_info_t의
                                          score_by_time). 서버와 진행 화면이 콤보를 세지 않는다. 이 비트를 모르는 쪽은
                                          보지 않을 뿐이라 규격 번호는 그대로다 */
#define PHASE_F_NO_BOSS   0x80         /* phase_msg_t의 flags 맨 위 비트: 이 판은 보스전을 건너뛴다(server --boss=0). 판정 화면의
                                          시프봇이 마지막 라운드 뒤에 "보스전 가요!"라고 하지 않는다. 이 비트를 모르는 쪽은 보지 않을
                                          뿐이라 규격 번호는 그대로다 */
/* 일시 정지(phase_msg_t의 pause). 접속한 사람이 한 명뿐일 때(봇은 세지 않는다) 그 사람이 ESC로 멈추고 계속한다(클라이언트가
 * ESC를 P 키 입력으로 바꿔 올린다. 서버는 P를 본다). 서버가 정한다.
 * 진행 중인 단계(미니게임과 추격의 진행, 3D 싸움)에서만 된다. 멈춘 동안 서버는 스테이지에 틱을 보내지 않고 3D 싸움도
 * 돌리지 않으므로 남은 시간(ms_left)과 틱이 그대로다. 계속하면 PAUSE_RESUME_MS 뒤에 다음 틱을 진행한다.
 * 멈춘 동안 다른 사람이 들어오거나 멈춘 사람이 나가면 저절로 계속한다. 이 바이트를 모르는 쪽은 보지 않을 뿐이라
 * 규격 번호는 그대로다 */
#define PAUSE_ON          1            /* 멈춰 있다 */
#define PAUSE_RESUME      2            /* 계속하기로 했다. PAUSE_RESUME_MS 뒤에 다시 돈다 */
#define PAUSE_CAN         4            /* 지금 ESC(P)로 멈출 수 있다(받는 사람이 혼자인 참가자이고 진행 중인 단계다) */
#define PAUSE_RESUME_MS   800
#define PHASE_F_CHASE     0x40         /* phase_msg_t의 flags: 지금의 규칙 설명, 진행, 판정은 보스전 1페이즈(초파리 추격)다.
                                          lives[]는 3D 싸움(2페이즈)에 들고 갈 체력이다(물리면 하나 준다). 클라이언트는 첫 규칙
                                          설명 앞에 갈림길("보스전 진출!")을 띄우고, 판정에서 다음 갈 곳을 3D 싸움으로 말한다 */
typedef struct {
    uint16_t n_ticks;
    uint16_t flags;                    /* INFO_* */
    char     title[32];
    char     rule[96];
    char     controls[48];
    char     verb[24];
} info_msg_t;

typedef struct {
    int32_t  score[PROTO_PANES];       /* 반올림한 점수 */
    int32_t  fly_score;
} result_msg_t;

#endif
