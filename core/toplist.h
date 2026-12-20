/* toplist.h : 역대 순위를 메시지에 담고 화면에 그린다 (서버와 클라이언트가 같이 쓴다) */
#ifndef SSP_TOPLIST_H
#define SSP_TOPLIST_H

#include "core/ranking.h"
#include "protocol.h"
#include "ui.h"

/* 랭킹 파일에서 위 PROTO_TOP_N개를 읽어 메시지를 채운다. 파일이 없으면 빈 목록이 된다.
 * just[0..n_just)와 같은 기록에는 fresh 표시를 한다(방금 끝난 판의 기록). 없으면 NULL, 0.
 * 0이면 성공. 읽지 못하면 -1을 돌려주고 m은 그대로 둔다. */
int  toplist_load(top_msg_t *m, const char *path, const rank_rec_t *just, int n_just);

/* 전체 화면의 y0 이상 y1 미만인 띠에 역대 순위를 그린다. 화면 함수가 그린 뒤에 덧그린다(지우지 않는다).
 * 띠가 높으면 한 줄에 한 명씩 그리고, 낮으면 두 단으로 나누며 긴 이름은 줄인다.
 * mark_fresh가 1이면 방금 끝난 판의 기록을 밝게 그린다. */
void toplist_draw(canvas_t *full, const top_msg_t *m, int y0, int y1, int mark_fresh);

/* 새 기록 줄 오르기(랭킹 화면): toplist_draw와 같되 t(랭킹 표의 시간, 초)에 따라 새 기록(fresh) 줄이 표의 맨 아래에서
 * 시작해 TOPLIST_CLIMB_AT초부터 TOPLIST_CLIMB_TICKS틱마다 한 줄씩 앞지르며 제자리까지 오른다(세 장에 옮기고 한 장 쉰다.
 * 앞질린 줄은 아래로 미끄러지고, 오르는 줄의 순위 숫자는 한 칸마다 바뀐다). 새 기록이 여럿이면 순위가 높은 것부터 차례로.
 * 새 기록이 없거나(TOP 10 밖), 이미 맨 아래 자리이거나, t가 음수이거나, 표가 띠에 다 들어가지 않으면 toplist_draw와 같다 */
#define TOPLIST_CLIMB_AT    1.75     /* 오르기 시작(새 기록 소리 1.65초 뒤) */
#define TOPLIST_CLIMB_TICKS 4
void toplist_draw_at(canvas_t *full, const top_msg_t *m, int y0, int y1, int mark_fresh, double t);
int  toplist_climb_total(const top_msg_t *m);              /* 앞지르기 수(0이면 오르지 않는다) */
int  toplist_climb_started(const top_msg_t *m, double t);  /* t까지 시작한 앞지르기 수(소리를 낼 때) */
/* 줄마다 지금 있는 칸(n은 줄 수, 소수면 옮기는 중). 오를 것이 없거나 t가 음수면 제 순위의 칸 */
void toplist_climb_pos(const top_msg_t *m, int n, double t, float pos[PROTO_TOP_N]);

/* 직전에 불린 화면 함수가 코어의 기본 화면이었으면 1을 돌려준다(한 번 읽으면 지워진다).
 * 팀원이 만든 화면 위에는 덧그리지 않으려고 쓴다. 화면 함수를 부르기 전에 한 번 읽어 지워 둔다. */
int  default_screen_drew(void);

/* 기본 화면(core/default_screens.c)에서 비어 있는 띠 */
#define TOPLIST_RANK_Y0   (16 + 13 * PROTO_SEATS)    /* 이번 판 순위 줄들(13픽셀 간격)의 아래 */
#define TOPLIST_RANK_Y1   SCREEN_H
#define TOPLIST_LOBBY_Y0  (32 + 10 * PROTO_SEATS)    /* 참가자 줄들의 아래 */
#define TOPLIST_LOBBY_Y1  118                        /* 아래 안내 글자의 위 */

#endif
