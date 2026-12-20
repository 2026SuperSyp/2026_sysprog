/* 헛것 다가옴(stages/phantom.h)의 때 정하기를 본다.
 *   - 기본(0)은 꺼짐: 언제나 0
 *   - 같은 씨앗이면 같은 때, 다른 씨앗이면 다른 때
 *   - 진짜 자극이 있는 틱에는 시작하지 않고, 하던 것도 멈춘다
 *   - 켜면 정한 빈도쯤으로 일어나고, 지속 동안 세기가 오르며 쪽은 왼쪽과 오른쪽이 다 나온다 */
#include "stages/phantom.h"
#include "t.h"

#include <string.h>

#define N 4000                    /* 200초 */

static int run(phantom_t *ph, float *lv, int *sd, const int *real)
{
    int starts = 0, prev = 0;
    for (int t = 0; t < N; t++) {
        int s = 0;
        lv[t] = phantom_step(ph, real ? real[t] : 0, &s);
        sd[t] = lv[t] > 0.0f ? s : 0;
        if (lv[t] > 0.0f && !prev) starts++;
        prev = lv[t] > 0.0f;
    }
    return starts;
}

int main(void)
{
    static float a[N], b[N];
    static int sa[N], sb[N], real[N];
    phantom_t ph;

    phantom_init(&ph, 0.0f, 0.0f, 8, 1);
    T_EQ_INT(run(&ph, a, sa, NULL), 0);
    phantom_init(&ph, 0.5f, 0.0f, 8, 1);
    T_EQ_INT(run(&ph, a, sa, NULL), 0);

    phantom_init(&ph, 0.4f, 0.6f, 8, 7);
    int n1 = run(&ph, a, sa, NULL);
    phantom_init(&ph, 0.4f, 0.6f, 8, 7);
    run(&ph, b, sb, NULL);
    T_CHECK(memcmp(a, b, sizeof a) == 0 && memcmp(sa, sb, sizeof sa) == 0);
    phantom_init(&ph, 0.4f, 0.6f, 8, 8);
    run(&ph, b, sb, NULL);
    T_CHECK(memcmp(a, b, sizeof a) != 0);
    /* 200초에 초당 0.4번이면 80번쯤(지속 8틱 동안은 새로 시작하지 않으므로 조금 적다) */
    T_CHECK(n1 > 45 && n1 < 90);
    int left = 0, right = 0, rising = 1;
    for (int t = 0; t < N; t++) {
        left += sa[t] < 0; right += sa[t] > 0;
        if (t > 0 && a[t] > 0.0f && a[t - 1] > 0.0f && a[t] < a[t - 1] && a[t] > 0.6f * 0.4f + 1e-4f) rising = 0;   /* 새로 시작한 틱만 낮아진다 */
        T_CHECK(a[t] <= 0.6f + 1e-6f);
    }
    T_CHECK(left > 0 && right > 0 && rising);

    /* 진짜 자극이 있는 틱: 시작하지 않고 하던 것도 멈춘다 */
    for (int t = 0; t < N; t++) real[t] = (t / 20) % 2;            /* 1초씩 번갈아 */
    phantom_init(&ph, 0.4f, 0.6f, 8, 7);
    run(&ph, a, sa, real);
    int during = 0;
    for (int t = 0; t < N; t++) during += real[t] && a[t] > 0.0f;
    T_EQ_INT(during, 0);
    T_DONE();
}
