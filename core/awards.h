/* awards.h : 숨은 보너스의 규칙
 *
 * 판(미니게임 라운드들과 보스전)이 끝나 랭킹으로 갈 때, 판 내내 서버가 세어 둔 기록으로 상 셋을 정해 누적 점수에 더한다.
 * 종류와 크기는 정해져 있고 무작위로 뽑지 않는다(규칙 설명은 docs/guide.md). 랭킹을 보여 주기 전에 받은 사람이 있는 상만
 * 아래 차례대로 하나씩 공개한다(ui/award_show.c). 같은 기록이면 모두 받는다(공동 수상).
 *   아까워상   미니게임에서 초파리에게 AWARD_CLOSE_GAP점 이하 차이로 진 판(연장전에서 진 판 포함)이 가장 많은 사람. 1판 이상
 *   콤보왕     미니게임 한 판의 최고 콤보(core/combo.h)가 가장 높은 사람. AWARD_COMBO_MIN 이상
 *   막판 역전  마지막 미니게임 판정에서 누적 점수로 앞지른 사람(그 판정 전에는 나보다 높았고 뒤에는 낮아진 사람)이 가장 많은 사람.
 *              1명 이상
 * 크기는 셋 다 AWARD_POINTS점이다. 미니게임 한 판을 잘하면 100점 근처이므로(include/stage.h) 그 5분의 1이다. 점수 차가 작은
 * 순위는 뒤집을 수 있지만 한 판 이상 벌어진 순위는 뒤집지 못한다. 아까워상은 진 판이 많은 사람도 받을 수 있는 상이다.
 * 보스전(1페이즈 추격과 2페이즈 3D 싸움)의 기록은 세지 않는다(보스전은 이긴 사람에게 따로 점수를 준다). 받을 수 있는 사람은 판이 끝날 때
 * 자리에 앉아 접속해 있는 참가자다(in). 나간 사람은 받지 못하고, 막판 역전에서 앞지른 사람으로도 세지 않는다.
 * 도중에 다시 들어온 사람은 그 자리의 기록을 그대로 이어서 겨룬다. 랭킹 파일에는 상을 더한 점수가 들어간다.
 * 함수와 상수뿐이고 전역 변수는 없다. 서버(판정 때 기록, 끝날 때 결정)와 클라이언트(공개 화면)가 같이 쓴다. */
#ifndef SSP_AWARDS_H
#define SSP_AWARDS_H

#define AWARD_POINTS     20      /* 상 하나의 크기 */
#define AWARD_COMBO_MIN  3       /* 콤보왕이 되려면 최고 콤보가 이 이상 */
#define AWARD_CLOSE_GAP  10      /* 이만큼 이하의 점수 차로 진 판이 "아깝게 진 판"이다 */
#define AWARD_KINDS      3
#define AWARD_SEATS      8       /* 기록을 받는 자리의 최대 수(서버는 PROTO_SEATS개를 쓴다) */
#define AWARD_INTRO_MS   600     /* 공개 화면의 머리("BONUS") */
#define AWARD_EACH_MS    2200    /* 상 하나: 이름이 들어오고 조명이 후보들 위를 오가며 느려진 뒤 수상자를 보여 준다 */

/* 상의 종류. 공개하는 차례이기도 하다 */
enum { AWARD_CLOSE = 1, AWARD_COMBO, AWARD_LAST };

/* 한 자리의 이번 판 기록 */
typedef struct {
    int in;                      /* 받을 수 있다(판이 끝날 때 앉아 있고 접속해 있다) */
    int best_combo;              /* 미니게임 판마다의 최고 콤보 가운데 가장 큰 것 */
    int close_losses;            /* 아깝게 진 판의 수 */
    int before, after;           /* 마지막 미니게임 판정 바로 전과 바로 뒤의 누적 점수 */
} award_stats_t;

/* 미니게임 판정마다 그 판을 뛴 자리에 부른다. played: 판정 때 접속해 있었다(아니면 세지 않는다).
 * score, fly는 판정의 라운드 점수(마지막 10초 배율과 연장전의 1점을 붙인 것), passed는 이겼는가다 */
static inline void award_note_round(award_stats_t *a, int played, int max_combo, int passed, int score, int fly)
{
    if (!played) return;
    if (max_combo > a->best_combo) a->best_combo = max_combo;
    if (!passed && fly - score >= 0 && fly - score <= AWARD_CLOSE_GAP) a->close_losses++;
}

/* 미니게임 판정마다 모든 자리에 부른다(뛰지 않은 자리는 before와 after가 같다). 마지막에 부른 것이 남는다 */
static inline void award_snap(award_stats_t *a, int before, int after)
{
    a->before = before;
    a->after = after;
}

typedef struct {
    int kind;                    /* AWARD_* */
    int winners;                 /* 받은 자리의 비트(1 << 자리) */
    int stat;                    /* 수상의 근거: 아깝게 진 판 수, 최고 콤보, 앞지른 사람 수 */
    int points;
} award_t;

typedef struct {
    int n;                       /* 받은 사람이 있는 상의 수. a[0..n-1]이 공개하는 차례다 */
    award_t a[AWARD_KINDS];
    int bonus[AWARD_SEATS];      /* 자리마다 더할 점수 */
} awards_t;

/* 자리 i가 마지막 미니게임 판정에서 앞지른 사람 수 */
static inline int award_passes(const award_stats_t *st, int n, int i)
{
    int k = 0;
    for (int j = 0; j < n; j++)
        if (j != i && st[j].in && st[i].before < st[j].before && st[i].after > st[j].after) k++;
    return k;
}

/* 값(val)이 가장 큰 자리들을 받은 사람으로 해서 상 하나를 r에 붙인다. 가장 큰 값이 at_least보다 작으면 붙이지 않는다 */
static inline void award_pick(awards_t *r, int kind, const int *val, const award_stats_t *st, int n, int at_least)
{
    int best = at_least - 1, who = 0;
    for (int i = 0; i < n; i++) if (st[i].in && val[i] > best) best = val[i];
    if (best < at_least) return;
    for (int i = 0; i < n; i++) if (st[i].in && val[i] == best) { who |= 1 << i; r->bonus[i] += AWARD_POINTS; }
    r->a[r->n++] = (award_t){ kind, who, best, AWARD_POINTS };
}

/* 판이 끝날 때 n자리(AWARD_SEATS 이하)의 기록으로 상을 정한다 */
static inline awards_t awards_decide(const award_stats_t *st, int n)
{
    awards_t r = { 0 };
    int val[AWARD_SEATS] = { 0 };
    if (n > AWARD_SEATS) n = AWARD_SEATS;
    for (int i = 0; i < n; i++) val[i] = st[i].close_losses;
    award_pick(&r, AWARD_CLOSE, val, st, n, 1);
    for (int i = 0; i < n; i++) val[i] = st[i].best_combo;
    award_pick(&r, AWARD_COMBO, val, st, n, AWARD_COMBO_MIN);
    for (int i = 0; i < n; i++) val[i] = award_passes(st, n, i);
    award_pick(&r, AWARD_LAST, val, st, n, 1);
    return r;
}

/* 상 n개를 공개하는 데 드는 시간(ms). 서버는 랭킹 단계를 이만큼 늘리고, 클라이언트는 이만큼 공개한 뒤 순위를 보여 준다 */
static inline int awards_reveal_ms(int n)
{
    return n > 0 ? AWARD_INTRO_MS + n * AWARD_EACH_MS : 0;
}

static inline const char *award_name(int kind)
{
    return kind == AWARD_CLOSE ? "아까워상" : kind == AWARD_COMBO ? "콤보왕" : kind == AWARD_LAST ? "막판 역전" : "";
}

/* 받는 기준 한 줄(공개 화면에 쓴다. 화면 너비 240픽셀 안에 들어가야 한다: 검사가 본다) */
static inline const char *award_rule(int kind)
{
    return kind == AWARD_CLOSE ? "10점 차 이하로 진 판이 가장 많은 사람"
         : kind == AWARD_COMBO ? "한 판의 최고 콤보가 가장 높은 사람"
         : kind == AWARD_LAST  ? "마지막 판정에서 가장 많이 앞지른 사람" : "";
}

#endif
