/* stage.h : 스테이지와 코어 사이의 약속
 *
 * 스테이지 하나는 C 파일 하나 이상과 config.ini 하나다. 아래 함수들을 구현한다.
 *
 * 부르는 규칙
 *  1. 아래 함수들은 한 스레드에서 차례로만 불린다. 시그널 처리기에서는 불리지 않는다.
 *  2. 프로세스 하나가 한 판이다. stage_start는 프로세스마다 한 번만 불린다.
 *     그래서 static 변수를 써도 되고, 처음 상태로 되돌리는 코드는 필요 없다.
 *  3. stage_info는 stage_start보다 먼저 불릴 수 있다.
 *  4. stage_start는 READY GO 전에 불린다. 첫 stage_tick 전에도 stage_draw가 불릴 수 있다.
 *  5. stage_tick은 한 판에 정확히 ctx->n_ticks번 불린다. dt는 항상 STAGE_TICK_DT다.
 *  6. 입력(stage_input, stage_pointer)은 GO 뒤부터 마지막 stage_tick 전까지만 온다.
 *     그 사이에 들어온 입력이 도착한 순서대로 먼저 불리고, 그다음 stage_tick이 한 번 불린다.
 *  7. 시간은 틱 수(정수)로 센다. 초가 필요하면 틱 수 * STAGE_TICK_DT로 구한다.
 *     시계를 읽거나 sleep하지 않는다.
 *  8. stage_draw와 stage_result는 몇 번이든 불릴 수 있고 상태를 바꾸지 않는다.
 *  9. 문제는 ctx->seed에서만 만든다. rand, srand, time을 쓰지 않고 stage_rng_*를 쓴다.
 * 10. 소켓, 스레드, fork, 파일 쓰기를 쓰지 않는다. 화면에 직접 쓰지 않는다.
 *     printf와 fprintf(stderr, ...)는 화면이 아니라 로그 파일로 간다.
 *
 * 그 밖의 약속
 *  - player는 항상 0부터 n_players-1까지 빈 번호 없이 온다. score[i]도 같은 번호다.
 *  - 유저마다 상태를 따로 둔다. 참가자의 결과는 다른 참가자의 입력에 영향받지 않는다.
 *  - 키는 누른 순간마다 온다. 뗀 순간은 오지 않는다. 누르고 있으면 같은 key가 계속 오지만
 *    한 틱에 한 번만 온다. 이동은 "누를 때마다 한 걸음"으로 만든다.
 *  - fly에 그리는 내용은 player와 무관해야 한다(모두가 같은 초파리 칸을 본다). */
#ifndef SSP_STAGE_API_H
#define SSP_STAGE_API_H

#include <stdint.h>
#include "ui.h"

#define STAGE_MAX_PLAYERS 8        /* 유저별 배열의 크기. 지금 게임은 최대 3명 */
#define STAGE_TICK_DT     0.05     /* 초 */

typedef struct {
    const char *title;      /* 게임 이름. 한글 8자(영문 16자)까지. 예: "거미줄 미로" */
    const char *rule;       /* 시프봇이 말해 주는 규칙. 세 줄까지('\n'으로 나눔), 모두 95바이트(한글 약 30자)까지.
                             * 줄 앞의 "+ " "- " "! "는 초록 O(할 것), 빨강 X(피할 것), 노랑 !(점수) 표시가 되고
                             * [ ]로 싼 낱말은 그 색으로 나온다. 예: "+ [단 것]만 먹기\n- [쓴 것] 피하기" */
    const char *controls;   /* 조작. 키를 한 칸씩 띄우고 뒤에 하는 일. 예: "A D 젓기 W 물튀김" (규칙 카드에 자판 그림으로 나온다) */
    const char *verb;       /* 할 일을 외치는 한 마디. 한글 4자쯤, 느낌표를 붙인다. 예: "피해!"
                               규칙 설명과 게임 시작 때 크게 나온다. 없으면 NULL(아무것도 띄우지 않는다) */
    int score_at_end;       /* 1이면 점수가 판이 끝날 때 정해진다(판 도중의 점수는 보여 주기용이다. 예: 보트 탈출).
                               코어는 이런 스테이지에 마지막 10초 배율을 붙이지 않고, 연장전의 승패도 끝 점수로만 정한다
                               (core/late.h). 보통의 스테이지는 쓰지 않는다(0) */
    int score_by_time;      /* 1이면 판 도중의 점수가 사람이 한 일이 아니라 시간이 지나면서 저절로 오른다(예: 보트 탈출).
                               코어는 그 오름을 콤보로 세지 않는다: 진행 화면의 콤보가 없고, 판정의 보너스는 연승뿐이다
                               (core/combo.h의 combo_bonus_by_time). score_at_end와 같이 쓴다. 보통의 스테이지는 0 */
} stage_info_t;

typedef struct {
    int      n_players;     /* 이번 판 참가자 수. 1 이상이고 판 도중 바뀌지 않는다 */
    uint32_t seed;          /* 문제 생성용 씨앗. 초파리와 모든 유저가 같은 문제를 받는다 */
    float    duration;      /* 판 길이(초). 참고용이다. 판의 끝은 n_ticks로 안다 */
    float    speed;         /* 지금은 항상 1.0. 스테이지는 곱하지 않는다 */
    int      n_ticks;       /* 이번 판에 stage_tick이 불리는 횟수. 400을 직접 쓰지 않는다 */
} stage_ctx_t;              /* stage_start가 받은 ctx는 프로세스가 끝날 때까지 유효하다 */

typedef struct {
    float score[STAGE_MAX_PLAYERS];   /* score[i]는 player i의 점수. 0 이상, 클수록 좋다.
                                         한 판을 잘하면 100 근처가 되게 config.ini로 맞춘다 */
    float fly_score;                  /* 초파리 점수 */
} stage_result_t;

enum {
    SK_NONE = 0,
    SK_LEFT, SK_RIGHT, SK_UP, SK_DOWN,   /* 방향키 또는 A, D, W, S */
    SK_ACT,                              /* 스페이스(주 행동) */
    SK_SUB,                              /* F(보조 행동) */
    SK_1, SK_2, SK_3, SK_4, SK_5, SK_6, SK_7, SK_8, SK_9,
    SK_REVIVE                            /* R(부활). 탈락한 참가자가 누른다. 부활이 없는 스테이지는 무시하면 된다 */
};

/* 참가자의 지금 상태(stage_state가 돌려준다) */
enum {
    STAGE_PLAYING = 0,                   /* 뛰는 중 */
    STAGE_DONE,                          /* 이번 판에 더 할 일이 없다(완주, 협동 실패, 부활이 없는 탈락) */
    STAGE_DOWN                           /* 탈락했다. R(SK_REVIVE)을 누르면 그 자리에서 되살아난다 */
};

const stage_info_t *stage_info(void);
void stage_start  (const stage_ctx_t *ctx);
void stage_input  (int player, int key, double t);   /* t: 지금까지 불린 stage_tick 횟수 * STAGE_TICK_DT */

/* 마우스가 내 칸 위에 있을 때만 불린다. x는 0~93, y는 0~107이 보장된다.
 * 좌표가 몇 픽셀씩 변하는지는 가정하지 않는다. 중간 위치는 생략될 수 있다.
 * pressed는 왼쪽 버튼이 눌려 있는 동안 1이다.
 * 마우스를 쓰지 않는 스테이지는 이 함수를 만들지 않아도 된다. */
void stage_pointer(int player, int x, int y, int pressed);

void stage_tick   (double dt);
void stage_draw   (int player, canvas_t *fly, canvas_t *me);   /* fly와 me는 NULL이 아니다. 매번 전부 그린다 */
void stage_result (stage_result_t *out);                       /* 지금까지의 점수를 채우기만 한다 */

/* 참가자가 지금 뛰는 중인지 알려 준다(STAGE_*). 상태를 바꾸지 않는다. 탈락이 없는 스테이지는 만들지 않아도 된다
 * (그때는 모두가 판 내내 뛰는 중인 것으로 친다).
 * 뛰는 중이 아닌 참가자에게는 코어가 할 수 있는 일을 내 칸에 알려 준다.
 *   STAGE_DOWN  "R 부활"과 "SPACE 넘기기". R은 SK_REVIVE로 stage_input에 온다. 되살리는 것은 스테이지의 일이다
 *   STAGE_DONE  누를 것이 없다. 다른 사람을 기다리는 중임을 알린다
 * 사람 참가자가 모두 뛰지 않게 되면 코어가 남은 틱을 빠르게 돌린다(남은 시간 넘기기). 모두 STAGE_DONE이면 바로,
 * STAGE_DOWN인 사람이 있으면 3초를 기다린 뒤다. 그 3초 안에 되살아나면 없던 일이 되고, 탈락한 사람의 스페이스는
 * "기다리지 않고 넘기기"다. 그래서 뛰는 중이 아닌 참가자의 스페이스(SK_ACT)는 stage_input에 오지 않는다.
 * 빨리 돌릴 때도 stage_tick은 n_ticks번을 다 불린다. */
int  stage_state  (int player);

/* 설정. stages/이름/config.ini에서 읽는다. 없는 키는 fallback을 주고 로그에 경고를 남긴다 */
float cfg_get(const char *key, float fallback);

/* 난수. 상태를 직접 들고 있으므로 초파리용, 유저용을 따로 둘 수 있다 */
typedef struct { uint64_t s; } stage_rng_t;
void     stage_rng_seed (stage_rng_t *r, uint32_t seed);
uint32_t stage_rng_u32  (stage_rng_t *r);
float    stage_rng_float(stage_rng_t *r);                   /* 0.0 이상 1.0 미만 */
int      stage_rng_range(stage_rng_t *r, int lo, int hi);   /* lo 이상 hi 이하 */

#endif
