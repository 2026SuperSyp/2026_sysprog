/* 설정: 입장 화면의 "4 설정". 네 줄을 위아래로 고르고 좌우로 바꾼다.
 *
 *   이름              로비와 랭킹에 나오는 내 이름. ENTER로 고치기 시작하고, 글자를 치고, ENTER로 정한다(ESC는 그만두기)
 *   마우스 감도       보스전에서 마우스로 시선이 도는 빠르기. 1~9단계, 기본 5(마우스가 2400만큼 움직이면 한 바퀴)
 *   고개로 움직이기   미니게임에서 에어팟의 고개 움직임을 W A S D로 바꿀지. 기본은 켬
 *   고개 감도         보스전에서 고개로 시선을 돌리는 배율. 에어팟 화면의 배율과 같은 값이다
 *
 * 값마다 둘 곳은 한 군데다. 이름은 방 화면의 것(room.name, ~/.ssp_name)이고 고치는 것도 그쪽의 이름 고치기를 그대로
 * 부른다(한글은 UTF-8의 바이트가 하나씩 온다). 고개 감도는 에어팟 설정의 배율(pods.gain, ~/.ssp_airpods)이라 어느 화면에서
 * 바꿔도 다른 화면에 그대로 보인다(pods_setup_set_gain). 마우스 감도와 고개로 움직이기만 이 모듈이 따로 적는다(~/.ssp_prefs).
 *
 * 파일은 사람이 읽을 수 있게 한 줄에 "키 값"이다. 모르는 키와 깨진 값은 건너뛰고 기본값을 쓴다. 값을 바꿀 때마다
 * 바로 적는다(임시 파일에 다 쓴 뒤 rename으로 바꿔 끼워서, 쓰다가 꺼져도 반쯤 쓴 파일이 남지 않는다).
 *
 * 화면은 시간에 따라 할 일이 없어서 tick이 없다. 검사에서는 파일 자리를 바꿔 끼운다(tests/test_prefs.c) */
#ifndef UI_PREFS_H
#define UI_PREFS_H

#include <stdint.h>
#include "ui/pods_setup.h"
#include "ui/room.h"

#define PREFS_MOUSE_MIN     1
#define PREFS_MOUSE_MAX     9
#define PREFS_MOUSE_DEFAULT 5

enum { PREFS_NAME, PREFS_MOUSE, PREFS_HEADKEYS, PREFS_HEADGAIN, PREFS_ROWS };     /* 줄의 차례 */

typedef struct {
    const char *path;                /* 마우스 감도와 고개로 움직이기를 적는 파일. NULL이면 적지 않는다 */
    room_t *room;                    /* 이름을 가진 곳. NULL이면 이름 줄은 보여 주기만 한다 */
    pods_setup_t *pods;              /* 고개 감도를 가진 곳. NULL이면 그 줄은 기본값을 보여 주기만 한다 */
} prefs_hooks_t;

typedef struct {
    prefs_hooks_t hooks;
    int mouse;                       /* 마우스 감도 단계(PREFS_MOUSE_MIN~MAX) */
    int head_keys;                   /* 미니게임에서 고개 움직임을 키로 바꾼다 */
    int sel;                         /* 고른 줄(PREFS_*) */
} prefs_t;

/* 기본값으로 채우고 적어 둔 파일이 있으면 읽는다 */
void prefs_init(prefs_t *p, const prefs_hooks_t *hooks);

/* 마우스 감도 단계를 시선이 도는 양의 배율로: 5가 1이고 한 단계마다 1.25배(9는 2.44배, 1은 0.41배). 범위 밖은 끝으로 자른다 */
double prefs_mouse_scale(int level);

/* 설정 화면을 열었다: 맨 위 줄(이름)부터 고른다 */
void prefs_show(prefs_t *p);

/* 설정 화면에서 누른 키(글자 코드 또는 IN_K_*. 한글은 UTF-8의 바이트가 하나씩 온다). 화면을 닫을 키였으면 1.
 *   이름을 고치는 중: 키는 room_key가 받는다(Q도 글자다). ESC는 고친 것을 버리고 그만둔다
 *   아니면: 위아래(W S) 줄 고르기, 좌우(A D) 값 바꾸기, ENTER나 스페이스는 이름 고치기 시작 또는 켬과 끔 바꾸기,
 *           Q나 ESC는 돌아가기(게임을 끄지 않는다) */
int prefs_key(prefs_t *p, int code, int64_t now_ms);

/* ---- 화면에 보일 것 ---- */
typedef struct {
    int sel;
    char name[ROOM_NAME_CAP];        /* 지금 이름(없으면 "") */
    int editing;                     /* 이름을 고치는 중이다: edit를 깜빡이는 막대와 함께 보여 준다 */
    char edit[ROOM_NAME_CAP];
    int mouse;                       /* 마우스 감도 단계 */
    int head_keys;
    double gain;                     /* 고개 감도(배율) */
    int gain_step, gain_steps;       /* 그 배율이 몇째 칸인가(1부터)와 칸의 수: 배율은 PODS_GAIN_MIN부터 0.5씩이다 */
    char about[PREFS_ROWS][96];      /* 줄마다 한 줄 설명. 한 줄이 글자 칸 화면에 들어가게 222픽셀(한글 12, 영문 6) 이하 */
    int about_warn;                  /* 이름 줄의 설명 자리에 안 된 일(빈 이름 따위)을 적었다: 경고 색으로 */
} prefs_view_t;

void prefs_view(const prefs_t *p, prefs_view_t *v);

#endif
