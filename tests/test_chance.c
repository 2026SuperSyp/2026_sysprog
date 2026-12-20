/* 꼴찌 역전 찬스(core/chance.h)의 규칙.
 *   - 마지막 미니게임 라운드에서만, 뛰는 사람이 둘 이상일 때
 *   - 누적 점수로 꼴찌인 사람이 1등보다 20점 이상 뒤처졌으면 그 사람. 꼴찌가 같은 점수로 둘 이상이면 아무도 없다
 *   - 뛰지 않는 자리(빈 자리, 이번 라운드에 칸이 없는 사람)는 세지 않는다
 *   - 찬스를 받은 사람이 이기면 +30, 지거나 다른 사람이면 0
 *   - 보너스의 가지 비트(BONUS_F_CHANCE)는 다른 가지와 겹치지 않는다 */
#include "core/chance.h"
#include "core/combo.h"
#include "t.h"

static void pick(void)
{
    int in3[3] = { 1, 1, 1 };
    int a[3] = { 100, 80, 50 };                          /* 1등 100, 꼴찌 50: 50점 차 */
    T_EQ_INT(chance_pick(3, in3, a, 1), 2);
    T_EQ_INT(chance_pick(3, in3, a, 0), -1);              /* 마지막 라운드가 아니면 없다 */
    int b[3] = { 70, 60, 50 };                            /* 딱 20점 차: 받는다 */
    T_EQ_INT(chance_pick(3, in3, b, 1), 2);
    int c[3] = { 69, 60, 50 };                            /* 19점 차: 없다 */
    T_EQ_INT(chance_pick(3, in3, c, 1), -1);
    int d[3] = { 100, 40, 40 };                           /* 꼴찌가 둘(같은 점수): 없다 */
    T_EQ_INT(chance_pick(3, in3, d, 1), -1);
    int e[3] = { 40, 100, 70 };                           /* 꼴찌가 앞자리여도 */
    T_EQ_INT(chance_pick(3, in3, e, 1), 0);
    int f[3] = { -30, -15, -20 };                         /* 음수 누적 점수: 15점 차 */
    T_EQ_INT(chance_pick(3, in3, f, 1), -1);
    int g[3] = { -30, 0, -10 };
    T_EQ_INT(chance_pick(3, in3, g, 1), 0);

    /* 뛰지 않는 자리는 세지 않는다: 둘만 뛰면 그 둘 사이에서 */
    int in2[3] = { 1, 0, 1 };
    T_EQ_INT(chance_pick(3, in2, a, 1), 2);
    int h[3] = { 100, 0, 90 };                            /* 안 뛰는 0점은 꼴찌가 아니다 */
    T_EQ_INT(chance_pick(3, in2, h, 1), -1);
    int t2[3] = { 50, 0, 50 };                            /* 뛰는 둘이 같으면 꼴찌가 둘 */
    T_EQ_INT(chance_pick(3, in2, t2, 1), -1);
    /* 혼자 뛰면 없다 */
    int in1[3] = { 0, 1, 0 };
    T_EQ_INT(chance_pick(3, in1, a, 1), -1);
    int in0[3] = { 0, 0, 0 };
    T_EQ_INT(chance_pick(3, in0, a, 1), -1);
    T_EQ_INT(chance_pick(0, in0, a, 1), -1);
    /* 둘: 1등과 꼴찌 */
    int in_ab[2] = { 1, 1 }, p[2] = { 10, 35 };
    T_EQ_INT(chance_pick(2, in_ab, p, 1), 0);
    /* 1등이 둘이어도 꼴찌가 하나면 받는다 */
    int q[3] = { 90, 90, 10 };
    T_EQ_INT(chance_pick(3, in3, q, 1), 2);
}

static void bonus(void)
{
    T_EQ_INT(BONUS_CHANCE, 30);
    T_EQ_INT(chance_bonus(2, 2, 1), 30);                  /* 받은 사람이 이겼다 */
    T_EQ_INT(chance_bonus(2, 2, 0), 0);                   /* 졌다 */
    T_EQ_INT(chance_bonus(1, 2, 1), 0);                   /* 다른 사람 */
    T_EQ_INT(chance_bonus(0, -1, 1), 0);                  /* 찬스가 없는 판 */
    T_EQ_INT(chance_bonus(-1, -1, 1), 0);
    /* 고르고 더하기까지: 꼴찌가 이기면 누적 점수가 30 오르고, 다른 사람은 그대로 */
    int in3[3] = { 1, 1, 1 }, tot[3] = { 120, 95, 60 }, passed[3] = { 1, 1, 1 };
    int ch = chance_pick(3, in3, tot, 1);
    for (int s = 0; s < 3; s++) tot[s] += chance_bonus(s, ch, passed[s]);
    T_EQ_INT(tot[0], 120);
    T_EQ_INT(tot[1], 95);
    T_EQ_INT(tot[2], 90);
    /* 가지 비트 */
    T_EQ_INT(BONUS_F_CHANCE, 16);
    T_EQ_INT(BONUS_F_CHANCE & (BONUS_F_COMEBACK | BONUS_F_PERFECT | BONUS_F_FEVER | BONUS_F_STREAK), 0);
}

int main(void)
{
    pick();
    bonus();
    T_DONE();
}
