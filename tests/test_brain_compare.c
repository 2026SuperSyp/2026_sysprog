/* 대조 실험 도구(tools/brain_compare.c)
 *   난수     SplitMix64 값이 처음 섞은 배선을 만든 값과 같은가(씨앗과 갈래 번호별로 적어 둔 값)
 *   섞기     작은 배선에서: 같은 씨앗이면 같은 결과, 뉴런마다 받는 연결 수가 그대로인가, 자기 자신에게 가는 연결과
 *            같은 쌍이 겹친 연결이 없는가, 보내는 쪽(줄 시작 위치)은 건드리지 않는가
 *   표       brainprobe 출력 두 개를 칸을 맞춰 나란히 놓는가(자극 이름에 빈칸이 있어도 뒤에서부터 센다) */
#define BRAIN_COMPARE_NO_MAIN
#include "tools/brain_compare.c"
#include "t.h"

#include <stdlib.h>
#include <string.h>

/* 뉴런 6개, 연결 24개. 일부러 겹친 쌍이 많게 만든다 */
#define N 6
#define M 24

static int clean(const uint32_t *row, const uint32_t *post)
{
    for (uint32_t i = 0; i < N; i++)
        for (uint32_t e = row[i]; e < row[i + 1]; e++) {
            if (post[e] == i) return 0;
            for (uint32_t f = row[i]; f < e; f++)
                if (post[f] == post[e]) return 0;
        }
    return 1;
}

int main(void)
{
    /* 난수 */
    T_CHECK(bc_rand64(1, 0, 0) == 0xa706dd2f4d197e6fULL);
    T_CHECK(bc_rand64(1, 0, 1) == 0xb382a305f4414f5eULL);
    T_CHECK(bc_rand64(1, 0, 2) == 0x631a9154fbabf717ULL);
    T_CHECK(bc_rand64(7, 5, 0) == 0x7a7c0dad5a03a3b6ULL);
    T_CHECK(bc_rand64(7, 5, 1) == 0x5cad61302de27683ULL);

    /* 섞기 */
    uint32_t row[N + 1] = { 0, 4, 8, 12, 16, 20, 24 }, post[M], a[M], b[M], c[M];
    for (uint32_t e = 0; e < M; e++) post[e] = (e * 7 + 3) % N;
    T_EQ_INT(bc_shuffle(N, row, post, M, 1, a), 0);
    T_EQ_INT(bc_shuffle(N, row, post, M, 1, b), 0);
    T_EQ_INT(bc_shuffle(N, row, post, M, 2, c), 0);
    T_CHECK(memcmp(a, b, sizeof a) == 0);
    T_CHECK(memcmp(a, c, sizeof a) != 0);
    T_CHECK(clean(row, a));
    T_CHECK(clean(row, c));
    int in0[N] = { 0 }, in1[N] = { 0 };
    for (uint32_t e = 0; e < M; e++) { in0[post[e]]++; in1[a[e]]++; }
    T_CHECK(memcmp(in0, in1, sizeof in0) == 0);

    /* 표 */
    const char *real =
        "뉴런 3개\n"
        "자극(초당 발화 수)  도주 ...\n"
        "없음                           0.0     0.0     0.0     0.0     0.0 |        0       0 |   1.00   2.00\n"
        "왼쪽 다가옴 20                 1.5     2.0     0.0     0.0     3.0 |     1234      17 |   1.25   3.50\n";
    const char *shuf =
        "뉴런 3개\n"
        "자극(초당 발화 수)  도주 ...\n"
        "없음                           0.0     0.0     0.0     0.0     0.0 |        0       0 |   1.10   2.10\n"
        "왼쪽 다가옴 20                 0.5     0.0     1.0     0.0     0.0 |       99       3 |   1.20   3.40\n";
    const char *texts[] = { real, shuf }, *names[] = { "data", "data/shuffled" };
    char *got = NULL;
    size_t len = 0;
    FILE *f = open_memstream(&got, &len);
    bc_table(2, texts, names, f);
    fclose(f);
    char want[2048];
    snprintf(want, sizeof want,
             "진짜 배선: %-47s | 섞은 배선: %-47s\n"
             "   도주   왼쪽 오른쪽   후진   먹기   총발화   틱ms 최대ms |"
             "    도주   왼쪽 오른쪽   후진   먹기   총발화   틱ms 최대ms | 자극(초당 발화 수)\n"
             "%7.1f%7.1f%7.1f%7.1f%7.1f%9d%7.2f%7.2f | %7.1f%7.1f%7.1f%7.1f%7.1f%9d%7.2f%7.2f | 없음\n"
             "%7.1f%7.1f%7.1f%7.1f%7.1f%9d%7.2f%7.2f | %7.1f%7.1f%7.1f%7.1f%7.1f%9d%7.2f%7.2f | 왼쪽 다가옴 20\n",
             "data", "data/shuffled",
             0.0, 0.0, 0.0, 0.0, 0.0, 0, 1.0, 2.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0, 1.1, 2.1,
             1.5, 2.0, 0.0, 0.0, 3.0, 1234, 1.25, 3.5, 0.5, 0.0, 1.0, 0.0, 0.0, 99, 1.2, 3.4);
    T_CHECK(got && strcmp(got, want) == 0);
    if (got && strcmp(got, want) != 0) printf("받은 표:\n%s맞는 표:\n%s", got, want);
    free(got);
    T_DONE();
}
