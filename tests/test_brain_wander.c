/* 진짜 뇌(brain/brain_real.c)의 자발적 좌우 움직임(wander)을 본다. 배선 자료(data/brain.bin)가 없으면 건너뛴다.
 *   - 0이면 논문 모델 그대로: 켰다 끈 뇌와 한 번도 켜지 않은 뇌가 같은 자극에 같은 반응을 낸다
 *   - 켜면 자극이 없어도 방향 전환 명령(DNa02, BR_STEER_L/R)이 왼쪽과 오른쪽 모두 나온다
 *   - 방향 전환 말고 다른 행동(도약, 먹기, 걷기, 후진, 착지, 날며 꺾기)은 나오지 않는다(기준 0.5에 한참 못 미친다)
 *   - 폭주하지 않는다(한 틱의 발화가 2,000을 넘지 않는다)
 *   - 같은 씨앗이면 같은 결과
 *   - 게임이 정하는 세기(brain_real_wander_game, 설정 파일의 brain_wander)가 쓰인다
 *   - 도약 길의 입구(DNp01 앞단)에 넣는 것(brain_real_wander_escape, 설정 파일의 brain_wander_escape): 가끔 도약만 나온다 */
#include "brain/brain_real.h"
#include "brain.h"
#include "t.h"

#include <stdio.h>
#include <string.h>

#define TICKS 400                /* 20초 */

static float rates[TICKS][BRAIN_GROUP_COUNT];

/* 왼쪽 다가옴을 0.4초마다 0.2초씩 주고 나머지는 조용히 */
static void run(uint32_t seed, int with_stim)
{
    float stim[BRAIN_GROUP_COUNT];
    brain_real_reset(seed);
    for (int t = 0; t < TICKS; t++) {
        memset(stim, 0, sizeof stim);
        if (with_stim && t % 8 < 4) stim[BR_LOOM_L] = 1.0f;
        brain_real_tick(stim, rates[t]);
    }
}

int main(void)
{
    if (brain_real_open("data") != 0) { printf("  건너뜀: data/brain.bin 이 없습니다(make brain-data)\n"); T_DONE(); }
    static float base[TICKS][BRAIN_GROUP_COUNT];

    /* 0이면 그대로 */
    brain_real_wander(0.0f, 1.0f);
    run(4, 1);
    memcpy(base, rates, sizeof base);
    brain_real_wander(3.0f, 1.0f);
    brain_real_wander(0.0f, 1.0f);
    run(4, 1);
    T_CHECK(memcmp(base, rates, sizeof base) == 0);

    /* 켜면 자극 없이도 좌우 방향 전환이 나오고 다른 행동은 없다 */
    brain_real_wander(3.0f, 1.0f);
    run(7, 0);
    float steer_l = 0, steer_r = 0, other = 0, arousal = 0;
    static const int OTHER[] = { BR_ESCAPE, BR_FEED, BR_WALK_L, BR_WALK_R, BR_BACKWARD, BR_LAND, BR_AIRTURN_L, BR_AIRTURN_R };
    for (int t = 0; t < TICKS; t++) {
        if (rates[t][BR_STEER_L] > steer_l) steer_l = rates[t][BR_STEER_L];
        if (rates[t][BR_STEER_R] > steer_r) steer_r = rates[t][BR_STEER_R];
        for (size_t k = 0; k < sizeof OTHER / sizeof OTHER[0]; k++) if (rates[t][OTHER[k]] > other) other = rates[t][OTHER[k]];
        if (rates[t][BR_AROUSAL] > arousal) arousal = rates[t][BR_AROUSAL];
    }
    printf("  자극 없이 20초: 방향 왼 최대 %.2f, 오른 최대 %.2f, 다른 행동 최대 %.2f, 각성 최대 %.3f\n", steer_l, steer_r, other, arousal);
    T_CHECK(steer_l > 0.2f && steer_r > 0.2f);
    T_CHECK(other < 0.2f);
    T_CHECK(arousal < 0.66f);    /* 각성이 s / 2500이든 s / (s + 1000)이든 한 틱의 발화 s가 2,000 아래 */

    /* 게임이 정하는 세기(설정 파일의 brain_wander): brain_host_wander가 다음 판부터 쓰인다. 0이면 방향 반응이 없다 */
    brain_real_wander(0.0f, 1.0f);
    for (int on = 0; on < 2; on++) {
        brain_real_wander_game(on ? 1.0f : 0.0f);
        run(11, 0);
        float m = 0;
        for (int t = 0; t < TICKS; t++) { if (rates[t][BR_STEER_L] > m) m = rates[t][BR_STEER_L]; if (rates[t][BR_STEER_R] > m) m = rates[t][BR_STEER_R]; }
        if (on) T_CHECK(m > 0.2f); else T_CHECK(m == 0.0f);
    }
    brain_real_wander(3.0f, 1.0f);

    /* 도약 길의 입구(DNp01 앞단)에 넣는 자발적 입력: 0이면 그대로, 켜면 자극 없이도 가끔 도약 반응이 기준을 넘고
     * 다른 행동(먹기, 걷기, 후진, 착지)은 나오지 않는다 */
    brain_real_wander(0.0f, 1.0f);
    brain_real_wander_escape(0.0f);
    run(4, 1);
    T_CHECK(memcmp(base, rates, sizeof base) == 0);
    brain_real_wander_escape(40.0f);
    run(12, 0);
    int esc_ticks = 0, esc_events = 0, other2 = 0;
    for (int t = 0; t < TICKS; t++) {
        if (rates[t][BR_ESCAPE] >= 0.5f) { esc_ticks++; if (t == 0 || rates[t - 1][BR_ESCAPE] < 0.5f) esc_events++; }
        static const int O2[] = { BR_FEED, BR_WALK_L, BR_WALK_R, BR_BACKWARD, BR_LAND };
        for (size_t k = 0; k < sizeof O2 / sizeof O2[0]; k++) other2 += rates[t][O2[k]] >= 0.5f;
    }
    printf("  도약 입구 40 Hz, 자극 없이 20초: 도약 %d번(%d틱), 다른 행동 %d틱\n", esc_events, esc_ticks, other2);
    T_CHECK(esc_events >= 2 && esc_ticks < TICKS / 4);
    T_EQ_INT(other2, 0);
    brain_real_wander_escape(0.0f);
    brain_real_wander(3.0f, 1.0f);

    /* 같은 씨앗이면 같다 */
    run(9, 1);
    memcpy(base, rates, sizeof base);
    run(9, 1);
    T_CHECK(memcmp(base, rates, sizeof base) == 0);
    T_DONE();
}
