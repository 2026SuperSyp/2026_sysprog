/* 고개 움직임을 키로 바꾼다: 미니게임을 에어팟으로 한다.
 *
 * 미니게임은 키(W A S D)로만 움직인다. 서버와 스테이지를 고치지 않으려고, 클라이언트가 고개의 움직임을 그 키를 누른 것으로
 * 바꿔 서버에 올린다. 스테이지는 키보드로 눌렀는지 고개로 눌렀는지 모른다.
 *
 *   고개를 오른쪽으로 돌림 → D     왼쪽으로 돌림 → A        (airpods_yaw: 좌우로 돈 각도)
 *   고개를 숙임           → S     고개를 듦     → W        (airpods_nod: 숙인 각도)
 *
 * 키보드와 같은 손맛이 나게 한다: 문턱을 넘는 순간 한 번 눌리고, 그대로 있으면 조금 뜸을 들였다가 되풀이된다.
 * 그래서 고개를 한 번 까딱하면 한 칸(차선 하나), 돌린 채로 있으면 계속 움직인다. 문턱은 누를 때와 놓을 때가 달라서
 * (놓는 쪽이 낮다) 문턱 근처에서 고개가 떨려도 키가 깜빡이지 않는다.
 *
 * 좌우로 돈 각도는 회전 빠르기를 쌓은 값이라 오차가 조금씩 쌓인다. 가운데 근처(누르고 있지 않을 때)에서는 0으로 천천히
 * 끌어당겨 지운다. 숙인 각도는 중력의 방향에서 바로 나오므로 쌓이는 오차가 없다. */
#ifndef UI_HEADKEYS_H
#define UI_HEADKEYS_H

#include <stdint.h>

#define HEADKEYS_MAX 2               /* 한 번에 나올 수 있는 키의 수: 좌우 하나, 위아래 하나 */
enum { HEADKEY_A = 1, HEADKEY_D = 2, HEADKEY_W = 4, HEADKEY_S = 8 };

typedef struct {
    double yaw;                      /* 가운데에서 오른쪽으로 돈 각도(도) */
    int side, lift;                  /* 누르고 있는 쪽. side: -1 왼쪽(A), +1 오른쪽(D). lift: -1 듦(W), +1 숙임(S). 0이면 없음 */
    int64_t side_next, lift_next;    /* 다음에 되풀이할 때(ms) */
} headkeys_t;

/* 한 걸음: 그동안 고개가 좌우로 dyaw도 돌았고(오른쪽이 양수) 지금 숙인 각도가 pitch도이며(숙이면 양수. 모르면 0)
 * 앞 걸음부터 dt_s초가 지났다. 이번에 눌린 키('a', 'd', 'w', 's')를 keys에 넣고 그 수를 돌려준다 */
int headkeys_step(headkeys_t *h, double dyaw, double pitch, double dt_s, int64_t now_ms, uint16_t keys[HEADKEYS_MAX]);

/* 지금 누르고 있는 키들(HEADKEY_*를 합친 값). 설정 화면이 자판 그림을 빛내는 데 쓴다 */
int headkeys_held(const headkeys_t *h);

#endif
