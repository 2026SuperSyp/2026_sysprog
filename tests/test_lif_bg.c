/* 진짜 뇌(brain/lif.c)의 배경 발화를 본다. 배선 자료(data/brain.bin)가 없으면 건너뛴다.
 *   - 0이면 논문 모델 그대로: 배경을 켰다 끈 뇌와 한 번도 켜지 않은 뇌가 같은 자극에 똑같이 발화한다
 *   - 켜면 자극이 없어도 뉴런들이 발화한다. 뉴런마다 비율이 다르다(불균일)
 *   - 게임이 쓰는 집단의 뉴런(자극하는 감각 뉴런, 반응을 읽는 명령, 운동 뉴런)은 배경 발화의 직접 대상이 아니다
 *   - 같은 씨앗이면 같은 결과, 다른 씨앗이면 다른 결과
 *   - 폭주는 틱 도중에 끊는다: lif_run_capped는 발화가 한도를 넘는 스텝에서 멈춘다
 * 배경 발화는 기본으로 꺼져 있다: 켜면 아주 약하게(뉴런당 0.001~0.01 Hz)도 몇 초 안에 뇌가 스스로 도는 상태에 불붙는다
 * (docs/brain-notes.md "배경 발화"). 그래서 행동이 그대로인지는 여기서 보지 않는다 */
#include "brain/lif.h"
#include "t.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TICK (50 * LIF_STEPS_PER_MS)

static const char *const GROUPS[] = { "BR_LOOM_L", "BR_LOOM_R", "BR_SUGAR", "BR_BITTER", "BR_SALT", "BR_WATER", "BR_ESCAPE",
                                      "BR_TURN_L", "BR_TURN_R", "BR_BACKWARD", "BR_FEED", "BR_OBJECT_L", "BR_OBJECT_R",
                                      "BR_WALK_L", "BR_WALK_R", "BR_STEER_L", "BR_STEER_R", "BR_SURFACE_L", "BR_SURFACE_R",
                                      "BR_AIRTURN_L", "BR_AIRTURN_R", "BR_LAND" };
#define N_GROUPS ((int)(sizeof GROUPS / sizeof GROUPS[0]))

/* 왼쪽 다가옴 150을 0.3초 넣고 0.2초 쉰 뒤의 발화 기록(뉴런마다 발화 수) */
static void run_loom(lif_t *l, uint64_t seed, uint32_t *out)
{
    const uint32_t *idx;
    lif_reset(l, seed);
    lif_stim_clear(l);
    int n = lif_group(l, "BR_LOOM_L", &idx);
    lif_stim_add(l, idx, n, 150.0f);
    for (int t = 0; t < 6; t++) lif_run(l, TICK);
    lif_stim_clear(l);
    for (int t = 0; t < 4; t++) lif_run(l, TICK);
    for (uint32_t i = 0; i < lif_neurons(l); i++) out[i] = lif_count(l, i);
}

int main(void)
{
    lif_t *l = lif_open("data/brain.bin", "data/brain_groups.txt");
    if (!l) { printf("  건너뜀: data/brain.bin 이 없습니다(make brain-data)\n"); T_DONE(); }
    uint32_t n = lif_neurons(l);
    uint32_t *a = malloc(sizeof(uint32_t) * n), *b = malloc(sizeof(uint32_t) * n);
    T_CHECK(a && b);
    if (!a || !b) T_DONE();

    /* 0이면 논문 모델 그대로 */
    run_loom(l, 3, a);
    lif_bg_set(l, 0.8f);
    lif_bg_set(l, 0.0f);
    run_loom(l, 3, b);
    T_CHECK(memcmp(a, b, sizeof(uint32_t) * n) == 0);
    T_EQ_INT((int)lif_bg_spikes(l), 0);

    /* 집단 뉴런은 직접 대상이 아니고, 나머지는 비율이 제각각이다 */
    lif_bg_set(l, 0.5f);
    int in_group_bad = 0;
    for (int g = 0; g < N_GROUPS; g++) {
        const uint32_t *idx;
        int m = lif_group(l, GROUPS[g], &idx);
        for (int k = 0; k < m; k++) in_group_bad += lif_bg_hz(l, idx[k]) != 0.0f;
    }
    T_EQ_INT(in_group_bad, 0);
    double sum = 0.0;
    float lo = 1e9f, hi = 0.0f;
    uint32_t elig = 0;
    for (uint32_t i = 0; i < n; i++) {
        float h = lif_bg_hz(l, i);
        if (h <= 0.0f) continue;
        elig++;
        sum += h;
        if (h < lo) lo = h;
        if (h > hi) hi = h;
    }
    T_CHECK(elig > n - 2000);
    T_CHECK(sum / elig > 0.49 && sum / elig < 0.51);          /* 평균이 정한 값 */
    T_CHECK(hi > 20.0f * lo);                                 /* 불균일 */

    /* 켜면 자극이 없어도 발화한다(0.1초에 뉴런당 평균 0.05번) */
    lif_reset(l, 5);
    lif_stim_clear(l);
    lif_run(l, 2 * TICK);
    uint64_t bg = lif_bg_spikes(l);
    T_CHECK(bg > (uint64_t)(0.04 * elig) && bg < (uint64_t)(0.06 * elig));
    T_CHECK(lif_total_spikes(l) >= bg);
    /* 같은 씨앗이면 같고 다른 씨앗이면 다르다(아주 약하게: 불붙기 전의 짧은 구간) */
    lif_bg_set(l, 0.005f);
    run_loom(l, 9, a);
    run_loom(l, 9, b);
    T_CHECK(memcmp(a, b, sizeof(uint32_t) * n) == 0);
    run_loom(l, 10, b);
    T_CHECK(memcmp(a, b, sizeof(uint32_t) * n) != 0);

    /* 폭주는 틱 도중에 끊는다(lif_run_capped): 배경 발화로 일부러 불붙이면 발화가 한도를 넘는 스텝에서 멈춘다 */
    lif_bg_set(l, 0.01f);
    lif_reset(l, 1);
    int cut = -1;
    for (int t = 0; t < 200 && cut < 0; t++) {
        int steps = lif_run_capped(l, TICK, 10000, 1000000);
        uint32_t fired = lif_fired(l, NULL);
        if (steps < TICK) { cut = t; T_CHECK(fired > 10000 && fired < 10000 + 2000); }   /* 한 스텝의 발화만큼만 넘는다 */
        else T_CHECK(fired <= 10000);
    }
    T_CHECK(cut >= 0);
    /* 5ms마다 본 발화로도 끊는다: 폭주는 5ms에 수천 번이라 한도 3,000이면 총 10,000에 닿기 전에 멈춘다 */
    lif_reset(l, 1);
    cut = -1;
    for (int t = 0; t < 200 && cut < 0; t++) {
        int steps = lif_run_capped(l, TICK, 10000, 3000);
        if (steps < TICK) { cut = t; T_CHECK(lif_fired(l, NULL) < 10000); T_CHECK(steps % (5 * LIF_STEPS_PER_MS) == 0); }
    }
    T_CHECK(cut >= 0);
    lif_bg_set(l, 0.0f);

    free(a);
    free(b);
    lif_close(l);
    T_DONE();
}
