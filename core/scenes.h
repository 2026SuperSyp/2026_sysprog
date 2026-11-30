/* scenes.h : 게임 밖의 장면 그리기 (make run과 클라이언트가 같이 쓴다) */
#ifndef SSP_SCENES_H
#define SSP_SCENES_H

#include "ui.h"
#include "ui/ui_internal.h"          /* keycap_press_t */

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
/* 입장 화면: 파티장 앞에서 시프봇이 인사한다. 아래에 메뉴 셋(입장, 지난 랭킹, 나가기)이 있고
 * selected(0~2)가 고른 것이다. tick으로 불빛과 시프봇이 움직인다. */
void scene_title(canvas_t *full, int tick, int selected);
/* 보스전 갈림길(protocol.h의 GATE_MS): 위에 크게 title(col 색), 시프봇이 말풍선으로 까닭(say, '\n'에서 나눈다, 4줄까지)을
 * 말하고, 시프봇 오른쪽에 참가자마다 이름과 진출 여부(go[i]가 1이면 "진출", 0이면 "탈락")를 n줄 적는다. me는 내 줄(없으면 -1).
 * tick은 이 장면이 뜬 뒤 지난 틱 수다 */
void scene_gate(canvas_t *full, int tick, const char *title, color_t col, const char *say,
                const char *const name[], const int go[], int n, int me);
/* 가운데에 한 줄 */
void scene_message(canvas_t *full, const char *line, color_t col);

#endif
