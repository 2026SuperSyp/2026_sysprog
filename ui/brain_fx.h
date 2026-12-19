/* brain_fx.h : 미니게임 진행 화면에서 "초파리가 진짜 뇌로 움직인다"를 보이는 연출 (코어 전용, ui/brain_fx.c)
 *
 *   광섬유   뇌 칸과 초파리 칸을 잇는 두 가닥 선. 감각(본 것, 맛본 것)은 초파리에서 뇌로, 명령(달아나라, 돌아라,
 *            걸어라, 먹어라)은 뇌에서 초파리로 빛 알갱이가 간다. 알갱이의 색이 신호의 종류다. 선은 초파리 칸 틀의 소켓을
 *            지나 칸 안에서 초파리 몸까지 가고 초파리를 따라다닌다. 초파리를 못 찾으면 소켓에서 멈추고 틀이 빛난다
 *   뇌 칸    진짜 뉴런의 자리(앞에서 본 모습)로 그린 뇌 위에, 서버가 보내는 뇌 지도의 발화와 게임이 읽는 뉴런의 실제 자리
 *   원인     명령 뉴런의 반응이 기준을 넘어 초파리가 행동한 틱에 명령 가닥이 굵고 밝게 한 번 번쩍이고, 뇌 칸 이름표 자리에
 *            0.6초 동안 "DNp01 발화 → 도약!"처럼 그 뉴런과 행동이 뜬다
 *   발화 줄  뇌 칸 아래쪽에 이번 판에 켜진 명령 뉴런마다 한 줄(앞에 뉴런 이름). 심전도처럼 새 반응이 오른쪽 끝에 나타나
 *            왼쪽으로 흘러간다. 기준을 넘은 칸은 끝까지 솟고 끝이 희다. 그 위에 뉴런 수와, 진짜 뇌일 때 뇌 지도의 최근 발화 합
 *
 * 받는 값은 화면 메시지에 이미 실려 오는 것뿐이다(집단별 자극과 반응, 진짜 뇌일 때의 뇌 지도). 서버와 통신 규약은 그대로다.
 * 초파리의 자리는 받지 않으므로 초파리 칸의 그림에서 겹눈 두 덩어리를 찾아 어림한다.
 * 상태는 하나뿐이다. 그리는 스레드에서만 부른다. */
#ifndef SSP_BRAIN_FX_H
#define SSP_BRAIN_FX_H

#include "ui/arcade.h"

/* 신호의 종류. 앞의 BFX_SENSES개가 감각(자극), 나머지가 명령(반응)이다 */
enum { BFX_LOOM, BFX_OBJECT, BFX_TASTE, BFX_ESCAPE, BFX_TURN, BFX_WALK, BFX_FEED, BFX_KINDS };
#define BFX_SENSES 3

/* 뇌 집단(brain.h의 BR_*)이 어느 종류인가. 신호로 보이지 않는 집단은 -1이다: 전진(뉴런이 아니라 규칙), 각성(뇌 전체의 양),
 * 그리고 미니게임이 읽지 않는 후진, 착지, 날며 꺾기, 냄새 */
int         brain_fx_kind(int group);
rgb_t       brain_fx_color(int kind);
const char *brain_fx_name(int kind);

/* 뉴런의 위치(가로 0~255, 세로 0~254, data/brain_map.bin의 단위)가 뇌 지도(BRAIN_MAP_W x BRAIN_MAP_H)의 어느 칸인가.
 * 서버(brain/brain_real.c)와 같은 식이다. 지도 밖이면 0 */
int  brain_fx_cell(int px, int py, int *cx, int *cy);
/* 뇌 지도의 칸이 뇌의 윤곽(ui/assets/brain_front.bin) 안이면 1 */
int  brain_fx_inside(int cx, int cy);

/* 초파리 칸의 그림에서 초파리를 찾는다. 찾았으면 1이고 (x, y)에 몸의 가운데(칸 기준)를 준다 */
int  brain_fx_find_fly(const canvas_t *c, int *x, int *y);

/* 발화 띠에 올릴 종류를 고른다. busy는 종류마다 최근에 켜져 있던 정도, seen은 이번 라운드에 켜진 적이 있는지다.
 * 켜진 적 있는 것 가운데 busy가 큰 것부터, 감각은 둘까지(명령이 셋 이상이면 하나) max줄. out에 감각, 명령 순서로 적고
 * 줄 수를 돌려준다 */
int  brain_fx_pick(const float *busy, const int *seen, int max, int *out);

/* 틱마다: 진행 화면(art_play)이 한 장에 한 번 부른다. 같은 틱을 다시 주면 아무것도 하지 않는다. 틱이 되돌아가거나
 * 라운드가 바뀌면 새 라운드로 보고 기록을 지운다. 판의 길이(n_ticks)가 0인 화면(카운트다운)에서도 지운다: 그동안 선은
 * 그리지 않고 뇌 칸은 쉬는 모습이다. fly는 초파리 칸의 그림(없으면 NULL) */
void brain_fx_step(const hud_t *h, const canvas_t *fly);
void brain_fx_reset(void);
/* 그 종류의 마지막 발화(값이 기준을 넘어선 틱) 뒤 지난 틱. 기록 안에 없으면 -1. 명령은 다른 명령의 발화 뒤 3틱 안에 넘어선
 * 것을 따로 치지 않는다(달아남 바로 뒤에 오는 방향 전환이 두 번 번쩍이지 않게) */
int  brain_fx_burst_age(int kind);
/* 행동의 원인 한 줄: 명령이 기준을 넘어 초파리가 행동한 틱부터 0.6초(12틱) 동안 그 종류를 준다(없으면 -1). age는 띄운 뒤
 * 지난 틱. 한 줄이 떠 있는 동안은 다음 것을 띄우지 않고, 같은 행동은 1초에 한 번이다 */
int  brain_fx_cause(int *age);
/* 초당 발화: 이번 틱에 뇌 전체에서 일어난 발화 수(받은 뇌 지도에서 되찾은 것)를 초당으로 바꾼 값. 틱마다 바뀐다. 한 틱은
 * 뇌의 50ms이고 보통은 화면의 50ms라 20배, 빨리 감는 동안은 화면의 10ms라 100배다. 진짜 뇌의 지도를 받지 않았으면 0 */
int  brain_fx_fire_rate(float *per_sec);
const char *brain_fx_neuron(int kind);   /* 명령 종류의 반응을 읽는 뉴런("DNp01"). 감각이면 "" */
const char *brain_fx_act(int kind);      /* 그 뉴런이 일으키는 행동("도약"). 감각이면 "" */

/* 그리는 자리(격자 칸). 진행 화면이 채운다 */
typedef struct {
    int fx, fy, fw, fh, t;       /* 초파리 칸의 안쪽과 틀 두께 */
    int bx, by, bw, bh;          /* 뇌 칸의 안쪽 */
    int lane_x;                  /* 선이 세로로 지나가는 자리: 이 칸과 다음 칸이 두 가닥이고 양옆 한 칸이 피복이다 */
} brain_fx_geo_t;

void brain_fx_panel(px_t *p, const brain_fx_geo_t *g, const hud_t *h);   /* 뇌 칸의 안쪽 전체(틀과 이름표는 부르는 쪽) */
/* 뇌 칸 안의 뇌 그림 한 덩어리((x, y)부터 w x h칸). brain_fx_panel이 위 28줄에 부른다 */
void brain_fx_picture(px_t *p, int x, int y, int w, int h, const hud_t *hud);
/* 발화 줄의 칸 col(0이 왼쪽 끝, cols - 1이 오른쪽 끝, 오른쪽 끝이 가장 새 것)의 값. 한 칸이 3틱(그 가운데 큰 반응)이고
 * 세 틱마다 한 칸씩 왼쪽으로 흐른다. 그 칸에 기준을 넘은 틱(발화)이 있으면 burst. 기록이 없는 칸이면 0 */
int  brain_fx_strip_at(int kind, int col, int cols, float *v, int *burst);
void brain_fx_wire(px_t *p, const brain_fx_geo_t *g);                    /* 선. 다른 것을 다 그린 뒤 맨 위에 */
/* 행동의 원인 한 줄을 뇌 칸 이름표 자리(뇌 칸 위 10칸)에 쓴다. 떠 있지 않으면 아무것도 하지 않고 0. 쓰는 동안 이름표는 쉰다 */
int  brain_fx_cause_line(px_t *p, const brain_fx_geo_t *g, float size);

#endif
