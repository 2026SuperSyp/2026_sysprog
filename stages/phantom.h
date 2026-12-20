/* phantom.h : 헛것 다가옴(우리가 더한 것). 실제 세상에서 바람이나 지나가는 그림자처럼 무작위로 들어오는 감각을 흉내 낸다.
 * 무작위한 때에 한쪽에서 무언가 다가오는 것으로 쳐서, 게임이 실제로 다가오는 물체에 쓰는 것과 같은 감각(다가옴 자극,
 * BR_LOOM_L/R)으로 뇌에 넣는다. 초파리의 행동은 그 자극에 대한 뇌의 반응(도약, 방향)을 스테이지가 평소대로 읽어서 나온다.
 *
 * 쓰는 법(스테이지):
 *   stage_start에서  phantom_init(&ph, cfg_get("phantom_rate", 0), cfg_get("phantom_gain", 0), 지속 틱, ctx->seed)
 *   틱마다           float lv = phantom_step(&ph, 진짜 자극이 있는가, &side);   lv > 0이면 side(-1 왼쪽, +1 오른쪽)에서 다가옴
 * 진짜 자극이 있는 틱에는 새로 시작하지 않고, 하던 것도 멈춘다. rate나 gain이 0이면 언제나 0이다(지금 게임 그대로).
 * 난수는 판의 씨앗에서 따로 만든다(게임의 다른 난수 차례를 바꾸지 않는다). 세기는 지속 동안 gain의 40%에서 100%로
 * 오른다(다가오는 물체처럼). 한 틱은 0.05초다. */
#ifndef SSP_PHANTOM_H
#define SSP_PHANTOM_H

#include "stage.h"

typedef struct {
    float p_tick, gain;          /* 한 틱에 시작할 확률, 세기 */
    int dur, left, side, age;    /* 지속 틱, 남은 틱, 쪽(-1, +1), 시작한 뒤 지난 틱(그림용, 없으면 -1) */
    stage_rng_t rng;
} phantom_t;

static inline void phantom_init(phantom_t *ph, float rate_per_s, float gain, int dur_ticks, uint32_t seed)
{
    ph->p_tick = rate_per_s > 0.0f ? rate_per_s * 0.05f : 0.0f;
    ph->gain = gain > 0.0f ? (gain > 1.0f ? 1.0f : gain) : 0.0f;
    ph->dur = dur_ticks > 0 ? dur_ticks : 1;
    ph->left = 0;
    ph->side = 0;
    ph->age = -1;
    stage_rng_seed(&ph->rng, seed ^ 0x9A7317u);
}

/* 이번 틱의 헛것 다가옴의 세기(0이면 없음)와 쪽 */
static inline float phantom_step(phantom_t *ph, int real_active, int *side)
{
    if (ph->age >= 0) ph->age++;
    if (ph->p_tick <= 0.0f || ph->gain <= 0.0f) return 0.0f;
    float u = stage_rng_float(&ph->rng), s = stage_rng_float(&ph->rng);   /* 틱마다 두 번씩 뽑는다(차례가 판마다 같게) */
    if (real_active) { ph->left = 0; return 0.0f; }
    if (ph->left == 0 && u < ph->p_tick) {
        ph->left = ph->dur;
        ph->side = s < 0.5f ? -1 : 1;
        ph->age = 0;
    }
    if (ph->left == 0) return 0.0f;
    int k = ph->dur - ph->left;
    ph->left--;
    if (side) *side = ph->side;
    float f = ph->dur > 1 ? (float)k / (float)(ph->dur - 1) : 1.0f;
    return ph->gain * (0.4f + 0.6f * f);
}

#endif
