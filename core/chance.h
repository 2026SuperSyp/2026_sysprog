/* chance.h : 꼴찌 역전 찬스의 규칙
 *
 * 서버(판정 때 누적 점수에 더한다)와 클라이언트(규칙 카드, 카운트다운, 판정 화면에 보인다)가 같은 규칙을 쓰도록 여기 한 곳에
 * 적는다. 함수와 상수뿐이고 전역 변수는 없다.
 *   - 마지막 미니게임 라운드에서만(보스전 1페이즈의 추격은 아니다), 그 라운드를 뛰는 사람이 둘 이상일 때.
 *   - 그 라운드가 시작할 때(규칙 카드가 뜰 때)의 누적 점수로 꼴찌인 사람이 1등보다 CHANCE_GAP점 이상 뒤처져 있으면 그
 *     사람이 찬스를 받는다. 꼴찌가 둘 이상(같은 점수)이면 아무도 받지 않는다.
 *   - 찬스를 받은 사람이 그 라운드에서 초파리를 이기면(판정의 passed) 누적 점수에 BONUS_CHANCE를 더한다
 *     (core/combo.h의 BONUS_F_CHANCE). 그 판의 점수와 승패는 바꾸지 않는다.
 * 서버는 라운드를 시작할 때 고르고, 클라이언트는 그 라운드의 규칙 카드가 뜰 때 받은 단계 메시지(누적 점수, 앉은 자리, 칸)로
 * 같은 사람을 고른다. 뛰는 사람은 자리에 있고 이번 라운드의 칸이 있는 사람이다(봇도 사람 쪽 참가자로 센다) */
#ifndef SSP_CHANCE_H
#define SSP_CHANCE_H

#define CHANCE_GAP   20          /* 1등과 이만큼 이상 차이 나는 꼴찌 */
#define BONUS_CHANCE 30          /* 찬스를 받은 사람이 이기면 */

/* 찬스를 받는 자리(0..n-1). 없으면 -1. in_play[s]는 그 자리가 이번 라운드를 뛰는가, total[s]는 이번 라운드 전의 누적 점수,
 * last는 이번이 마지막 미니게임 라운드인가 */
static inline int chance_pick(int n, const int in_play[], const int total[], int last)
{
    if (!last || n <= 0) return -1;
    int players = 0, lo = -1, hi = 0, tie = 0;
    for (int s = 0; s < n; s++) {
        if (!in_play[s]) continue;
        if (players == 0 || total[s] > hi) hi = total[s];
        if (lo < 0 || total[s] < total[lo]) { lo = s; tie = 0; }
        else if (total[s] == total[lo]) tie = 1;
        players++;
    }
    if (players < 2 || tie || hi - total[lo] < CHANCE_GAP) return -1;
    return lo;
}

/* 판정 때 그 자리에 더할 찬스 보너스: 찬스를 받은 자리(chance)이고 이겼으면 BONUS_CHANCE, 아니면 0 */
static inline int chance_bonus(int seat, int chance, int passed)
{
    return seat >= 0 && seat == chance && passed ? BONUS_CHANCE : 0;
}

#endif
