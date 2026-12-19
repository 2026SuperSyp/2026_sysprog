/* 판이 끝나는 순간과 판정 화면의 순서(ui/fx_end.c)에서 계산만 하는 곳을 본다.
 *   - 3초의 시간표: 멈춘 화면과 도장이 0.4~0.6초, 원이 닫혔다 열리는 넘김이 0.5초 안팎, 점수 세기 1초, 그 뒤 0.3초 이상의 뜸,
 *     공개가 끝난 뒤 1초 이상 다 보인 채 남는다. 짧게 받은 판정(다시 붙은 사람)은 같은 비로 줄인다
 *   - 원의 반지름: 닫힐 때는 줄기만, 열릴 때는 늘기만 한다. 다 닫힌 장이 있다. 판 수 한 줄은 원이 작을 때만
 *   - 점수 세기와 보너스: 세기 전에는 0, 세기가 끝나면 다 보이고 거꾸로 가지 않는다. 보너스는 본 점수 다음에 하나씩
 *   - 깜빡임: 공개 뒤 켜졌다 꺼지는 것(전구)은 한 상태를 4틱 이상 유지하고, 움직임은 정해진 때에 멈춘다
 *   - 끝의 한마디: 시간이 다 되어 끝났으면 TIME UP!, 모두 일찍 끝내 빨리 감았으면 FINISH!
 *   - 이유 한 줄: 서버가 보내는 값(점수, 보너스의 가지, 최고 콤보)으로만 고르고, 같은 값이면 같은 글이다 */
#include "ui/fx_end.h"
#include "ui/arcade.h"
#include "t.h"

#include <string.h>

static int near(double a, double b) { return a - b < 1e-6 && b - a < 1e-6; }

static void timeline(void)
{
    /* 단계의 길이 */
    T_CHECK(FX_END_STAMP_END >= 0.4 - 1e-9 && FX_END_STAMP_END <= 0.6 + 1e-9);
    double iris = FX_END_IRIS_END - FX_END_STAMP_END;
    T_CHECK(iris >= 0.4 - 1e-9 && iris <= 0.6 + 1e-9);
    T_CHECK(FX_END_IRIS_SHUT > FX_END_STAMP_END && FX_END_IRIS_OPEN >= FX_END_IRIS_SHUT && FX_END_IRIS_END > FX_END_IRIS_OPEN);
    T_CHECK(near(FX_END_COUNT_END - FX_END_COUNT_AT, 1.0));
    T_CHECK(FX_END_COUNT_AT >= FX_END_IRIS_OPEN);                    /* 원이 열리기 시작한 뒤에 센다 */
    T_CHECK(FX_END_REVEAL - FX_END_COUNT_END >= 0.3 - 1e-9);         /* 뜸 */
    T_CHECK(FX_END_REASON >= FX_END_REVEAL);
    T_CHECK(FX_END_DESIGN - FX_END_REASON >= 1.0 - 1e-9);            /* 다 보인 채 1초 */
    T_CHECK(FX_END_SETTLE > FX_END_REVEAL && FX_END_SETTLE <= FX_END_DESIGN);

    /* 실제 초 -> 설계 초 */
    T_CHECK(near(fx_end_time(1.2, 3.0), 1.2));
    T_CHECK(near(fx_end_time(1.2, 0.0), 1.2));                        /* 모르면 3초로 본다 */
    T_CHECK(near(fx_end_time(0.75, 1.5), 1.5));                       /* 1.5초만 받았으면 두 배 빠르게 */
    T_CHECK(near(fx_end_time(0.05, 0.1), 1.5));                       /* --fast(0.1초) */
    T_CHECK(near(fx_end_time(2.0, 5.0), 2.0));                        /* 길게 받으면 늘리지 않는다 */
    T_CHECK(fx_end_time(-1.0, 3.0) <= 0.0);

    /* 틱(50ms)으로 끊는다: 같은 틱 안에서는 같은 장이라 터미널로 보낼 것이 없다 */
    T_EQ_INT(fx_end_tick(0.0), 0);
    T_EQ_INT(fx_end_tick(0.049), 0);
    T_EQ_INT(fx_end_tick(0.05), 1);
    T_EQ_INT(fx_end_tick(1.0), 20);
    T_EQ_INT(fx_end_tick(-0.3), 0);
}

static void iris(void)
{
    /* 도장 동안은 원이 없다(-1). 닫힐 때 줄고, 다 닫힌 장이 있고, 열릴 때 늘고, 끝나면 다시 없다 */
    T_CHECK(fx_end_iris(0.0) < 0.0);
    T_CHECK(fx_end_iris(FX_END_STAMP_END - 0.01) < 0.0);
    T_CHECK(fx_end_iris(FX_END_IRIS_END) < 0.0);
    T_CHECK(fx_end_iris(2.5) < 0.0);
    double prev = 2.0;
    int shut = 0, bad = 0;
    for (double te = FX_END_STAMP_END; te < FX_END_IRIS_SHUT; te += 0.01) {
        double r = fx_end_iris(te);
        if (r < 0.0 || r > 1.0 || r > prev + 1e-9) bad++;
        prev = r;
    }
    for (double te = FX_END_IRIS_SHUT; te < FX_END_IRIS_OPEN; te += 0.01) shut += fx_end_iris(te) == 0.0;
    prev = -1.0;
    for (double te = FX_END_IRIS_OPEN; te < FX_END_IRIS_END; te += 0.01) {
        double r = fx_end_iris(te);
        if (r < 0.0 || r > 1.0 || r < prev - 1e-9) bad++;
        prev = r;
    }
    T_EQ_INT(bad, 0);
    T_CHECK(shut > 0);
    T_CHECK(fx_end_iris(FX_END_STAMP_END) > 0.5);                     /* 첫 장은 모서리만 덮는다 */
    T_CHECK(fx_end_iris(FX_END_IRIS_END - 0.01) > 0.5);
    /* 닫히는 장과 열리는 장은 합쳐 열 장 안쪽(화면 전체가 바뀌는 장 수) */
    int frames = 0;
    for (int k = fx_end_tick(FX_END_STAMP_END); k < fx_end_tick(FX_END_IRIS_END); k++) frames++;
    T_CHECK(frames <= 10);
    /* 판 수 한 줄은 원이 작을 때만(무늬 위에 글이 오래 얹히지 않게), 그래도 네 장 이상 */
    int on = 0;
    for (int k = 0; k < 60; k++) {
        double te = k * 0.05;
        if (!fx_end_round_on(te)) continue;
        on++;
        double r = fx_end_iris(te);
        T_CHECK(r >= 0.0 && r <= 0.6);
    }
    T_CHECK(on >= 4);
    /* 도장은 처음 두 장만 크고 하얗다 */
    T_CHECK(fx_end_stamp_big(0.0) && fx_end_stamp_big(0.06));
    T_CHECK(!fx_end_stamp_big(0.10) && !fx_end_stamp_big(0.3));
}

static void count(void)
{
    for (int bonus = 0; bonus <= 4; bonus++) {
        double prev = -1.0;
        int prev_n = -1, bad = 0;
        for (double te = 0.0; te <= FX_END_DESIGN; te += 0.01) {
            double c = fx_end_count(te, bonus);
            int n = fx_end_bonus_shown(te, bonus);
            if (c < prev - 1e-9 || c < 0.0 || c > 1.0) bad++;
            if (n < prev_n || n < 0 || n > bonus) bad++;
            if (n > 0 && c < 1.0) bad++;                               /* 보너스는 본 점수를 다 센 다음에 */
            prev = c;
            prev_n = n;
        }
        T_EQ_INT(bad, 0);
        T_CHECK(near(fx_end_count(FX_END_COUNT_AT - 0.01, bonus), 0.0));
        T_CHECK(near(fx_end_count(FX_END_COUNT_END, bonus), 1.0));
        T_EQ_INT(fx_end_bonus_shown(FX_END_COUNT_END, bonus), bonus);   /* 세기가 끝나면 다 보인다 */
        T_EQ_INT(fx_end_bonus_shown(FX_END_COUNT_AT, bonus), 0);
        if (bonus > 1) {                                               /* 하나씩: 한 틱에 둘 이상 늘지 않는다 */
            int jumps = 0;
            for (int k = 1; k < 60; k++)
                jumps += fx_end_bonus_shown(k * 0.05, bonus) - fx_end_bonus_shown((k - 1) * 0.05, bonus) > 1;
            T_EQ_INT(jumps, 0);
        }
    }
    /* 세는 동안 숫자가 실제로 오른다(처음과 끝만 있는 것이 아니다) */
    int steps = 0;
    for (int k = 1; k < 60; k++) steps += fx_end_count(k * 0.05, 0) > fx_end_count((k - 1) * 0.05, 0);
    T_CHECK(steps >= 10);
}

static void reveal_and_blink(void)
{
    T_CHECK(!fx_end_revealed(FX_END_REVEAL - 0.01));
    T_CHECK(fx_end_revealed(FX_END_REVEAL));
    T_CHECK(!fx_end_reason_on(FX_END_REASON - 0.01) && fx_end_reason_on(FX_END_REASON));
    /* 움직이는 시간: 공개 전에는 없고(-1), 공개 뒤로 늘다가 멈춘다 */
    T_CHECK(fx_end_motion(FX_END_REVEAL - 0.01) < 0.0);
    T_CHECK(near(fx_end_motion(FX_END_REVEAL), 0.0));
    T_CHECK(near(fx_end_motion(FX_END_DESIGN), fx_end_motion(FX_END_SETTLE)));
    T_CHECK(fx_end_motion(FX_END_SETTLE) > 0.3);
    /* 전구: 한 상태가 4틱 이상(초당 2.5번 이하로 바뀐다) */
    int run = 0, last = -1, short_run = 0, changes = 0;
    for (int k = 0; k < 60; k++) {
        int b = fx_end_blink(k * 0.05);
        if (b == last) run++;
        else {
            if (last >= 0 && run < 4) short_run++;
            if (last >= 0) changes++;
            run = 1;
            last = b;
        }
    }
    T_EQ_INT(short_run, 0);
    T_CHECK(changes >= 1);
    T_EQ_INT(fx_end_blink(FX_END_DESIGN), fx_end_blink(FX_END_SETTLE));    /* 멈춘 뒤로는 그대로 */
}

static void words(void)
{
    T_EQ_INT(fx_end_word(0), FX_END_TIME_UP);
    T_EQ_INT(fx_end_word(1), FX_END_FINISH);
    T_CHECK(strcmp(fx_end_word_text(FX_END_FINISH), "FINISH!") == 0);
    T_CHECK(strcmp(fx_end_word_text(FX_END_TIME_UP), "TIME UP!") == 0);
}

/* 한 사람(나)과 초파리 */
static round_result_t one(int score, int fly)
{
    round_result_t r;
    memset(&r, 0, sizeof r);
    r.n = 1;
    r.me = 0;
    r.score[0] = (float)score;
    r.fly_score = (float)fly;
    r.passed[0] = score >= fly;
    snprintf(r.name[0], sizeof r.name[0], "민수");
    return r;
}

static void reason(void)
{
    char s[128];
    round_result_t r = one(12, 9);
    T_EQ_INT(fx_end_reason(&r, s, sizeof s), FX_END_WHY_WIN);
    T_CHECK(strstr(s, "12") && strstr(s, "9"));
    r.bonus_comeback[0] = 10;
    T_EQ_INT(fx_end_reason(&r, s, sizeof s), FX_END_WHY_COMEBACK);
    r.bonus_comeback[0] = 0;
    r.bonus_perfect[0] = 10;
    T_EQ_INT(fx_end_reason(&r, s, sizeof s), FX_END_WHY_PERFECT);
    r.bonus_perfect[0] = 0;
    r.max_combo[0] = 7;
    r.bonus_fever[0] = 7;
    T_EQ_INT(fx_end_reason(&r, s, sizeof s), FX_END_WHY_COMBO);
    T_CHECK(strstr(s, "7") != NULL);
    r.bonus_comeback[0] = 10;                                       /* 역전이 콤보보다 먼저 */
    T_EQ_INT(fx_end_reason(&r, s, sizeof s), FX_END_WHY_COMEBACK);

    r = one(10, 10);                                                /* 같은 점수: 통과 */
    T_EQ_INT(fx_end_reason(&r, s, sizeof s), FX_END_WHY_DRAW);
    T_CHECK(strstr(s, "10") != NULL);
    T_CHECK(fx_end_draw(&r));
    r = one(11, 10);
    T_CHECK(!fx_end_draw(&r));
    T_CHECK(!fx_end_ot_lost(&r));
    r = one(10, 10);                                                /* 같은 점수인데 짐: 연장전에서 졌다(core/late.h) */
    r.passed[0] = 0;
    T_CHECK(!fx_end_draw(&r));
    T_CHECK(fx_end_ot_lost(&r));
    T_EQ_INT(fx_end_reason(&r, s, sizeof s), FX_END_WHY_OT_LOSE);
    T_CHECK(strstr(s, "10") && strstr(s, "연장전"));

    r = one(10, 12);                                                /* 아깝게 짐: 실제 차이를 그대로 */
    T_EQ_INT(fx_end_reason(&r, s, sizeof s), FX_END_WHY_CLOSE);
    T_CHECK(strstr(s, "2") != NULL);
    r = one(3, 22);
    T_EQ_INT(fx_end_reason(&r, s, sizeof s), FX_END_WHY_LOSE);
    T_CHECK(strstr(s, "3") && strstr(s, "22"));
    r.max_combo[0] = 6;                                             /* 졌어도 콤보는 알려 준다 */
    T_EQ_INT(fx_end_reason(&r, s, sizeof s), FX_END_WHY_LOSE_COMBO);
    T_CHECK(strstr(s, "6") != NULL);

    /* 관전자: 몇 명이 넘었나 */
    r = one(12, 9);
    r.n = 3;
    r.me = -1;
    r.score[1] = 5; r.passed[1] = 0;
    r.score[2] = 9; r.passed[2] = 1;
    T_EQ_INT(fx_end_reason(&r, s, sizeof s), FX_END_WHY_WATCH);
    T_CHECK(strstr(s, "2") && strstr(s, "3"));

    /* 같은 값이면 같은 글(두 클라이언트가 같은 것을 본다), 작은 버퍼에도 넘치지 않는다 */
    char a[128], b[128], tiny[8];
    r = one(15, 11);
    r.max_combo[0] = 9; r.bonus_fever[0] = 9;
    fx_end_reason(&r, a, sizeof a);
    fx_end_reason(&r, b, sizeof b);
    T_CHECK(strcmp(a, b) == 0);
    fx_end_reason(&r, tiny, sizeof tiny);
    T_CHECK(strlen(tiny) < sizeof tiny);
    /* 가장 긴 글도 화면 가운데 144칸 안에 들어간다(왼쪽 위 보너스 영수증의 오른쪽 끝(70칸)에 닿지 않는다) */
    const int cases[][2] = { { 999, 998 }, { 998, 999 }, { 999, 999 }, { 0, 999 }, { -50, 999 }, { -999, -999 } };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++)
        for (int g = 0; g < 5; g++) {
            r = one(cases[i][0], cases[i][1]);
            if (g == 4) r.passed[0] = 0;                            /* 같은 점수면 연장전 패 */
            if (g == 0) { r.max_combo[0] = 255; r.bonus_fever[0] = 15; }
            if (g == 1 && r.passed[0]) r.bonus_comeback[0] = 10;
            if (g == 2 && r.passed[0]) r.bonus_perfect[0] = 10;
            if (g == 3) { r.n = 3; r.me = -1; }
            fx_end_reason(&r, s, sizeof s);
            T_CHECK(tx_w(FX_END_REASON_TS, s) <= 144.0f);
        }
}

/* 보스전 1페이즈(초파리 추격)의 판정: 물렸는가와 3D 싸움에 들고 갈 체력만 정한다. 머리말과 이유 한 줄에 점수 견주기,
 * "동점", "통과", "연장전"이 나오지 않고 다음 단계(3D 싸움)를 말한다. 미니게임 판정의 머리말은 그대로다 */
static void chase(void)
{
    char s[128];
    round_result_t r = one(100, 100);
    T_CHECK(!fx_end_chase(&r));
    T_CHECK(strcmp(fx_end_head(&r), "비겼어요!") == 0);
    for (int i = 0; i < 8; i++) r.next[i] = NEXT_FIGHT;
    T_CHECK(fx_end_chase(&r));
    r.lives[0] = 3;
    T_CHECK(strcmp(fx_end_head(&r), "안 물렸어요!") == 0);
    T_EQ_INT(fx_end_reason(&r, s, sizeof s), FX_END_WHY_CHASE_SAFE);
    T_CHECK(strstr(s, "3D 싸움") && !strstr(s, "동점") && !strstr(s, "통과") && !strstr(s, "100"));

    r.passed[0] = 0;                                        /* 물렸다: 같은 점수여도 "연장전 패"가 아니다 */
    r.lives[0] = 2;
    T_CHECK(strcmp(fx_end_head(&r), "물렸어요...") == 0);
    T_EQ_INT(fx_end_reason(&r, s, sizeof s), FX_END_WHY_CHASE_BIT);
    T_CHECK(strstr(s, "3D 싸움") && strstr(s, "체력") && !strstr(s, "연장전") && !strstr(s, "동점"));

    r.n = 3;                                                /* 관전자: 몇 명이 안 물렸나 */
    r.me = -1;
    r.passed[0] = 1; r.passed[1] = 0; r.passed[2] = 1;
    T_CHECK(strcmp(fx_end_head(&r), "결과") == 0);
    T_EQ_INT(fx_end_reason(&r, s, sizeof s), FX_END_WHY_CHASE_WATCH);
    T_CHECK(strstr(s, "3명 중 2명") && strstr(s, "안 물림") && strstr(s, "3D 싸움") && !strstr(s, "통과"));

    /* 미니게임 판정의 머리말 */
    r = one(12, 9);
    T_CHECK(strcmp(fx_end_head(&r), "이겼어요!") == 0);
    r = one(3, 9);
    T_CHECK(strcmp(fx_end_head(&r), "아쉬워요...") == 0);
    r.me = -1;
    T_CHECK(strcmp(fx_end_head(&r), "결과") == 0);
    T_CHECK(strcmp(fx_end_head(NULL), "결과") == 0);

    /* 가장 긴 글도 화면 가운데 144칸 안에 들어간다 */
    for (int g = 0; g < 3; g++) {
        r = one(999, 999);
        r.n = 8;
        for (int i = 0; i < 8; i++) { r.next[i] = NEXT_FIGHT; r.passed[i] = g != 1; }
        if (g == 2) r.me = -1;
        fx_end_reason(&r, s, sizeof s);
        T_CHECK(tx_w(FX_END_REASON_TS, s) <= 144.0f);
        T_CHECK(tx_w(7.0f, FX_END_CHASE_SUB) <= 200.0f);
    }
}

int main(void)
{
    timeline();
    iris();
    count();
    reveal_and_blink();
    words();
    reason();
    chase();
    T_DONE();
}
