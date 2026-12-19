/* brain3d.h : 실제 뉴런의 3차원 위치로 찍은 점으로 된 입체 뇌. 천천히 돌며, 그 위에 서버가 보낸 뇌의 값을 그린다
 * (코어 전용, ui/brain3d.c). 진행 화면의 뇌 칸(ui/brain_fx.c)이 쓰고, 다른 화면도 같은 함수로 그릴 수 있다.
 *
 *   점      ui/assets/brain_points.bin(tools/brain_points.c가 원본 표에서 만든다): 뉴런 네 개에 하나와 게임이 쓰는 집단의 뉴런 전부.
 *           먼 점은 어둡고 가까운 점은 밝다. 같은 자리에 점이 많으면 더 밝다(밝기를 쌓는다)
 *   발화    진짜 뇌일 때 받은 뇌 지도(앞에서 본 47x24칸의 최근 발화 수)가 큰 칸에 든 점이 주황에서 밝은 노랑으로 빛난다(셀수록 크고 밝다)
 *   자극    자극이 들어온 감각 뉴런 집단의 점이 파랑으로
 *   명령    반응을 읽는 명령 뉴런 집단의 중심에 흰 고리. 반응이 기준을 넘으면 속이 그 색으로 밝아지고, 반응이 가장 큰 것 하나에 짧은 이름표
 * 도는 각도는 틱으로 정한다(같은 틱에 다시 그리면 같은 그림). 상태는 읽어 둔 점뿐이다. 그리는 스레드에서만 부른다. */
#ifndef SSP_BRAIN3D_H
#define SSP_BRAIN3D_H

#include "ui/arcade.h"
#include "brain/brain_host.h"

#define B3_PATH       "ui/assets/brain_points.bin"
#define B3_ANG        1024       /* 한 바퀴를 몇으로 나누는가 */
#define B3_TURN_TICKS 50         /* 한 바퀴에 드는 틱(2.5초) */

/* 자료를 읽는다(처음 한 번만 실제로 읽는다). 점의 수, 실패하면 0 */
int  brain3d_load(const char *path);
int  brain3d_points(void);                          /* 읽은 점의 수 */
int  brain3d_centers(void);                         /* 읽은 집단 중심의 수 */
/* 틱의 각도(0 ~ B3_ANG - 1). 틱마다 같은 만큼 돈다 */
int  brain3d_angle(int tick);
/* 자료 단위의 점(가로, 세로, 깊이 0~255)을 각도 ang로 돌려 w x h 픽셀 네모에 놓는다. 돌린 뇌 전체가 늘 네모 안에 든다.
 * near는 0(가장 멂) ~ 256(가장 가까움) */
void brain3d_project(int x, int y, int z, int ang, int w, int h, int *sx, int *sy, int *near);

typedef struct {
    const float *stim, *rate;    /* 집단별 자극과 반응(BRAIN_GROUP_COUNT개). 없으면 NULL */
    const brain_map_t *map;      /* 진짜 뇌의 뇌 지도. 가짜 뇌이거나 판이 시작하기 전이면 NULL */
} brain3d_act_t;

/* 격자 (x, y)부터 w x h칸에 그린다. 자료가 없으면 0을 돌려주고 아무것도 그리지 않는다 */
int  brain3d_draw(px_t *p, int x, int y, int w, int h, int tick, const brain3d_act_t *a);
/* 집단 g의 중심이 그 그림에서 놓이는 격자 칸. 없으면 0 */
int  brain3d_spot(int g, int x, int y, int w, int h, int tick, int *gx, int *gy);

#endif
