/* scenes.h : 게임 밖의 장면 그리기 (make run과 클라이언트가 같이 쓴다) */
#ifndef SSP_SCENES_H
#define SSP_SCENES_H

#include "ui.h"
#include "ui/ui_internal.h"          /* keycap_press_t */
#include "ui/pods_setup.h"           /* pods_view_t */
#include "ui/prefs.h"                /* prefs_view_t */
#include "ui/room.h"                 /* room_view_t */

/* 말풍선. (x, y)는 왼쪽 위이고 크기는 글에 맞춰진다. 글은 '\n'에서 줄을 나눈다(4줄까지).
 * tail_x는 아래로 내려오는 꼬리의 가로 위치다. 풍선 밖이면 꼬리를 그리지 않는다. */
void scene_bubble(canvas_t *c, int x, int y, const char *text, color_t ink, int tail_x);
int  scene_bubble_w(const char *text);
int  scene_bubble_h(const char *text);

/* 규칙 설명: 위에 제목, 시프봇이 말풍선으로 규칙(두 줄까지, '\n'에서 나눈다)을 말한다. 그 아래 시프봇 옆에 조작법을
 * 키보드 자판 그림으로 늘어놓고(controls를 "키 키 할일 키 할일" 꼴로 읽는다. "또는"은 같은 묶음), 맨 아래에 할 일
 * 한 마디(verb, 없으면 NULL)를 두 배로 크게 쓴다. press가 있으면(이 장면에서 누른 키, ui_internal.h) 누른 자판이
 * 빛나고 시프봇 아래에 "눌러 봐요!" 또는 "좋아요!"가 뜬다. NULL이면 자판만 그린다.
 * tick은 이 장면이 뜬 뒤 지난 틱 수다(입 모양이 움직인다). prompt가 있으면 맨 아래 띠에 prompt_col 색으로 쓴다
 * ("준비되면 SPACE를 눌러 주세요" 같은 안내). NULL이면 띠가 없다. */
void scene_card(canvas_t *full, const char *title, const char *rule, const char *controls, const char *verb, int tick,
                const keycap_press_t *press, const char *prompt, color_t prompt_col);
/* 카운트다운: tick 0~9는 3, 10~19는 2, 20~29는 1, 그 뒤는 GO! 시프봇 그림이 크게 나온다.
 * GO 때는 그 아래에 할 일 한 마디(verb, 없으면 NULL)를 크게 쓴다 */
void scene_count(canvas_t *full, int tick, const char *verb);
/* 입장 화면: 파티장 앞에서 시프봇이 인사한다. 아래에 메뉴 여섯(방 만들기, 방 참가, 에어팟, 설정, 지난 랭킹, 나가기.
 * "만들기", "참가", "랭킹"으로 줄여 쓴다)이 세 개씩 두 줄로 있고 selected(0~5)가 고른 것이다. pods_live는 ui/hd.h의
 * ART_PODS_*다: 연결돼 값이 오고 있거나(LIVE) 블루투스를 넘겨받아 쓰는 중이면(HOLD) "에어팟"을 초록으로, 적어 둔 에어팟이
 * 확인을 기다리면(WAIT) 하늘색으로 쓰고, HOLD와 WAIT은 시프봇의 말풍선이 그 까닭과 키를 말한다. name은 적어 둔 내 이름이다(없으면 "" 또는 NULL). 있으면 간판의
 * 오른쪽에 쓴다. tick으로 불빛과 시프봇이 움직인다. */
void scene_title(canvas_t *full, int tick, int selected, int pods_live, const char *name);
/* 설정: 위에 제목, 네 줄(이름, 마우스 감도, 고개로 움직이기, 고개 감도). 줄마다 이름과 값, 그 아래 한 줄 설명. 고른 줄은
 * 옅은 바탕과 왼쪽의 노란 막대. 값은 단계를 칸으로(마우스 감도 9칸, 고개 감도는 배율 0.5마다 한 칸) 채우고 옆에 숫자,
 * 고개로 움직이기는 끔과 켬. 이름을 고치는 중이면 이름 칸에 노란 테두리와 깜빡이는 막대. 맨 아래 키 안내.
 * tick은 이 장면이 뜬 뒤 지난 틱 수다(막대가 깜빡인다) */
void scene_prefs(canvas_t *full, int tick, const prefs_view_t *v);
/* 에어팟 설정: 위에 제목, 왼쪽에 네 단계의 표시와 이름, 그 아래 안내(v->say)와 직전에 안 된 일(v->note), 맨 아래 키 안내.
 * 연결돼 값이 오는 동안(PODS_LIVE)은 단계들의 오른쪽에 보스전의 시선이 도는 각도를 바늘로, 고개가 지금 누르고 있는 키
 * (v->keys, 미니게임이 받을 키)를 W A S D 자판으로, 그리고 고개가 돈 각도, 숙인 각도, 배율을 보여 준다.
 * tick은 이 장면이 뜬 뒤 지난 틱 수다(하고 있는 단계의 표시가 깜빡인다) */
void scene_pods(canvas_t *full, int tick, const pods_view_t *v);
/* 방 만들기(v->mode가 ROOM_HOST)와 방 참가(ROOM_JOIN): 맨 위에 제목과 내 이름(고치는 중이면 깜빡이는 막대와 함께),
 * 맨 아래에 키 안내. 방 만들기는 지금 하는 일, 크게 쓴 방 번호와 전체 주소, 다른 컴퓨터가 들어올 수 있는지.
 * 방 참가는 방 번호 칸과 찾은 방 목록. 둘 다 안내(v->say)와 직전에 안 된 일(v->note).
 * tick은 이 장면이 뜬 뒤 지난 틱 수다(하고 있는 일의 표시와 막대가 깜빡인다) */
void scene_room(canvas_t *full, int tick, const room_view_t *v);
/* 보스전 갈림길(protocol.h의 GATE_MS): 위에 크게 title(col 색), 시프봇이 말풍선으로 까닭(say, '\n'에서 나눈다, 4줄까지)을
 * 말하고, 시프봇 오른쪽에 참가자마다 이름과 진출 여부(go[i]가 1이면 "진출", 0이면 "탈락")를 n줄 적는다. me는 내 줄(없으면 -1).
 * tick은 이 장면이 뜬 뒤 지난 틱 수다 */
void scene_gate(canvas_t *full, int tick, const char *title, color_t col, const char *say,
                const char *const name[], const int go[], int n, int me);
/* 가운데에 한 줄 */
void scene_message(canvas_t *full, const char *line, color_t col);

#endif
