/* 고개 움직임을 키로 바꾸기. 까닭과 쓰는 법은 headkeys.h */
#include "ui/headkeys.h"

#include <math.h>

#define TURN_ON    12.0              /* 좌우: 이만큼 넘게 돌리면 누른다(도) */
#define TURN_OFF   7.0               /*       이 안으로 돌아오면 놓는다 */
#define DOWN_ON    12.0              /* 숙임: 누르는 각도 */
#define UP_ON      9.0               /* 듦: 고개는 위로 덜 젖혀지므로 문턱이 낮다 */
#define LIFT_OFF   0.6               /* 위아래는 누른 문턱의 이 비율 안으로 돌아오면 놓는다 */
#define FIRST_MS   300               /* 누른 뒤 되풀이가 시작되기까지(키보드의 뜸) */
#define REPEAT_MS  70                /* 되풀이 간격 */
#define CENTER_S   1.5               /* 가운데 근처에서 쌓인 오차가 1/e로 줄어드는 시간 */

/* 한 축: 값 v가 문턱을 넘었는지 보고 누르고 있는 쪽(*held)을 바꾼다. 이번에 눌린 쪽(-1, +1)이나 0을 돌려준다 */
static int axis(double v, double neg_on, double pos_on, double neg_off, double pos_off, int *held, int64_t *next, int64_t now)
{
    int want = v >= pos_on ? 1 : v <= -neg_on ? -1 : 0;
    if (*held > 0 && v < pos_off) *held = 0;
    if (*held < 0 && v > -neg_off) *held = 0;
    if (want != 0 && want != *held) {                /* 새로 눌렀다(반대쪽에서 한 번에 넘어온 것도) */
        *held = want;
        *next = now + FIRST_MS;
        return want;
    }
    if (*held != 0 && now >= *next) {                /* 그대로 있다: 되풀이 */
        *next = now + REPEAT_MS;
        return *held;
    }
    return 0;
}

int headkeys_step(headkeys_t *h, double dyaw, double pitch, double dt_s, int64_t now_ms, uint16_t keys[HEADKEYS_MAX])
{
    int n = 0;
    h->yaw += dyaw;
    /* 돌리고 있지 않을 때만 가운데로 끌어당긴다. 돌린 채로 있는 것까지 끌어당기면 키가 저절로 놓인다 */
    if (h->side == 0 && fabs(h->yaw) < TURN_ON && dt_s > 0.0) h->yaw *= exp(-dt_s / CENTER_S);

    int s = axis(h->yaw, TURN_ON, TURN_ON, TURN_OFF, TURN_OFF, &h->side, &h->side_next, now_ms);
    if (s != 0) keys[n++] = s > 0 ? 'd' : 'a';
    int l = axis(pitch, UP_ON, DOWN_ON, UP_ON * LIFT_OFF, DOWN_ON * LIFT_OFF, &h->lift, &h->lift_next, now_ms);
    if (l != 0) keys[n++] = l > 0 ? 's' : 'w';
    return n;
}

int headkeys_held(const headkeys_t *h)
{
    return (h->side < 0 ? HEADKEY_A : h->side > 0 ? HEADKEY_D : 0) | (h->lift < 0 ? HEADKEY_W : h->lift > 0 ? HEADKEY_S : 0);
}
