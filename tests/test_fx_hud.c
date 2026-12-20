/* 미니게임 진행 화면의 보상 연출(ui/fx_hud.c)을 본다.
 *   - 콤보 마디: 3, 5, 10, 20, 30에 닿는 순간만 고르고(건너뛴 틱이면 가장 큰 마디), 그 사이와 30 너머는 고르지 않는다
 *   - 기준과 새 라운드: 처음 본 틱은 기준만 잡고, 같은 틱을 다시 주면 아무 일도 없고, 틱이 되돌아가거나 라운드, 판 길이,
 *     보스전 2페이즈, 칸 수가 바뀌면 새로 잡는다(지난 라운드의 점수와 견주지 않는다)
 *   - 득점의 "+N": 점수가 오른 자리(칸마다, 초파리)에만 뜨고, 뜬 뒤 FXH_POP_MERGE틱 안의 득점은 같은 숫자에 더한다.
 *     실점, 빨리 감기에는 뜨지 않는다. 매 틱 점수가 올라도 새로 뜨는(흰색으로 시작하는) 것은 FXH_POP_MERGE틱에 한 번이다
 *   - "+N"의 때: 첫 틱만 흰색, 끝 세 틱은 어둡게, 높이는 줄지 않고 FXH_POP_RISE칸까지
 *   - 역전: 내가 앞지른 알림이 새로 뜬 틱에만, FXH_FLIP_GAP틱 안에는 다시 띄우지 않는다. 따라잡힌 알림은 큰 글자를 띄우지
 *     않고 떠 있던 콤보 마디 글자를 거둔다(점수 차이 딱지가 보이게)
 *   - 10초 진입: 10초보다 많이 남았다가 10초 이하가 되는 틱에 한 번. 10초 이하인 판, 도중에 들어온 사람, 빨리 감기에는 없다
 *   - 알림 자리의 순서: 역전 > 콤보 마디. 낮은 것은 높은 것을 밀어내지 못한다. "마지막 10초!"는 초파리 칸 위의 따로 된
 *     알림이라 둘과 함께 뜨고, 2초쯤 머물며, 첫 틱에 커졌다 제 크기로 돌아온다. 언제나 초파리 칸 안쪽(위 띠와 말풍선 밖)이다
 *   - 시간 판: 마지막 10초에만 커지고, 진입 때 FXH_FLASH틱만 밝게 뒤집히고, 테두리 색은 FXH_PULSE틱 넘게 머물러 1초에 세 번
 *     넘게 뒤집히지 않는다
 *   - 그림: 연출이 떠 있어도 내 칸과 초파리 칸의 안쪽 픽셀은 연출이 없을 때와 같다. 큰 글자는 알림 자리에 그려진다
 *   - 가로지르는 큰 글자("FEVER!", "20콤보!", "30콤보!"): 머무는 동안 준 빈 곳(시간 판의 숫자 오른쪽부터 시프봇 열 앞까지)에
 *     다 들어간다. 지나가는 내내 남은 시간(초시계와 숫자)과 시프봇의 말풍선은 큰 글자가 없을 때와 같은 픽셀이다 */
#include "ui/fx_hud.h"
#include "ui/fx_big.h"
#include "ui/fx_pane.h"
#include "core/late.h"
#include "t.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* 판 길이 n, 틱 t의 입력. 점수는 모두 0 */
static fxh_in_t at(int round, int n, int t)
{
    fxh_in_t in = { .round = round, .n_ticks = n, .ticks_left = n - 1 - t, .n = 2, .me = 0 };
    return in;
}

static void marks(void)
{
    T_EQ_INT(fxh_mark(0, 1), 0);
    T_EQ_INT(fxh_mark(1, 2), 0);
    T_EQ_INT(fxh_mark(2, 3), 3);
    T_EQ_INT(fxh_mark(3, 4), 0);
    T_EQ_INT(fxh_mark(4, 5), 5);
    T_EQ_INT(fxh_mark(5, 6), 0);
    T_EQ_INT(fxh_mark(9, 10), 10);
    T_EQ_INT(fxh_mark(19, 20), 20);
    T_EQ_INT(fxh_mark(20, 21), 0);
    T_EQ_INT(fxh_mark(29, 30), 30);
    T_EQ_INT(fxh_mark(30, 31), 0);
    T_EQ_INT(fxh_mark(39, 40), 0);           /* 30 너머는 마디가 없다 */
    T_EQ_INT(fxh_mark(25, 31), 30);
    T_EQ_INT(fxh_mark(0, 35), 30);
    T_EQ_INT(fxh_mark(2, 6), 5);             /* 틱을 건너뛰었다: 가장 큰 마디 */
    T_EQ_INT(fxh_mark(0, 25), 20);
    T_EQ_INT(fxh_mark(5, 4), 0);             /* 줄었다 */
    T_EQ_INT(fxh_mark(3, 3), 0);
    T_EQ_INT(fxh_mark(5, 0), 0);
    T_EQ_INT(fxh_mark(-3, 3), 3);
}

static void baseline(void)
{
    fxh_state_t s;
    fxh_reset(&s);
    fxh_in_t in = at(1, 400, 10);
    in.score[0] = 30;
    in.fly = 50;
    in.combo = 4;
    T_EQ_INT(fxh_step(&s, &in), FXH_EV_RESET);               /* 처음: 점수가 있어도 득점이 아니다 */
    int age;
    T_EQ_INT(fxh_pop_at(&s, 0, &age), 0);
    T_EQ_INT(fxh_pop_at(&s, FXH_FLY, &age), 0);
    T_EQ_INT(fxh_stamp_now(&s, &age), FXH_STAMP_NONE);
    in.combo = 5;                                            /* 같은 틱을 다시: 콤보가 달라 보여도 아무 일도 없다 */
    T_EQ_INT(fxh_step(&s, &in), 0);
    T_EQ_INT(fxh_stamp_now(&s, &age), FXH_STAMP_NONE);
    in.combo = 4;

    /* 새 라운드로 보는 것들. 새로 잡은 뒤에는 점수가 달라도 득점이 아니다 */
    fxh_in_t r = at(1, 400, 5);                              /* 틱이 되돌아갔다 */
    r.score[0] = 90;
    T_EQ_INT(fxh_step(&s, &in), 0);
    T_EQ_INT(fxh_step(&s, &r), FXH_EV_RESET);
    T_EQ_INT(fxh_pop_at(&s, 0, &age), 0);
    r = at(2, 400, 6);                                       /* 라운드 */
    T_EQ_INT(fxh_step(&s, &r), FXH_EV_RESET);
    r = at(2, 300, 7);                                       /* 판 길이 */
    T_EQ_INT(fxh_step(&s, &r), FXH_EV_RESET);
    r.phase2 = 1;                                            /* 보스전 2페이즈 */
    r.ticks_left--;
    T_EQ_INT(fxh_step(&s, &r), FXH_EV_RESET);
    r.n = 3;                                                 /* 칸 수 */
    r.ticks_left--;
    T_EQ_INT(fxh_step(&s, &r), FXH_EV_RESET);
    r.ticks_left--;
    T_EQ_INT(fxh_step(&s, &r), 0);                           /* 그다음 틱은 평소대로 */
}

static void gains(void)
{
    fxh_state_t s;
    fxh_reset(&s);
    fxh_in_t in = at(1, 400, 0);
    in.n = 3;
    fxh_step(&s, &in);
    int age = -1;

    in = at(1, 400, 10); in.n = 3;
    in.score[0] = 3;
    T_CHECK(fxh_step(&s, &in) & FXH_EV_GAIN);
    T_EQ_INT(fxh_pop_at(&s, 0, &age), 3);
    T_EQ_INT(age, 0);
    T_EQ_INT(fxh_pop_at(&s, 1, &age), 0);                    /* 다른 칸과 초파리는 그대로 */
    T_EQ_INT(fxh_pop_at(&s, FXH_FLY, &age), 0);

    in = at(1, 400, 13); in.n = 3;                           /* 3틱 뒤 +2: 같은 숫자에 더한다 */
    in.score[0] = 5;
    fxh_step(&s, &in);
    T_EQ_INT(fxh_pop_at(&s, 0, &age), 5);
    T_EQ_INT(age, 3);

    in = at(1, 400, 10 + FXH_POP_MERGE); in.n = 3;           /* 합치는 때가 지났다: 새 "+N" */
    in.score[0] = 6;
    fxh_step(&s, &in);
    T_EQ_INT(fxh_pop_at(&s, 0, &age), 1);
    T_EQ_INT(age, 0);

    in = at(1, 400, 20); in.n = 3;                           /* 초파리와 다른 칸 */
    in.score[0] = 6; in.score[2] = 4; in.fly = 7;
    fxh_step(&s, &in);
    T_EQ_INT(fxh_pop_at(&s, 2, &age), 4);
    T_EQ_INT(fxh_pop_at(&s, FXH_FLY, &age), 7);
    T_EQ_INT(fxh_pop_at(&s, 1, &age), 0);

    in = at(1, 400, 21); in.n = 3;                           /* 실점은 "+N"이 아니다(떠 있던 것은 그대로) */
    in.score[0] = 2; in.score[2] = 4; in.fly = 7;
    T_CHECK(!(fxh_step(&s, &in) & FXH_EV_GAIN));
    T_EQ_INT(fxh_pop_at(&s, 0, &age), 1);

    in = at(1, 400, 22 + FXH_POP_LIFE); in.n = 3;            /* 다 떠오른 뒤에는 없다 */
    in.score[0] = 2; in.score[2] = 4; in.fly = 7;
    fxh_step(&s, &in);
    T_EQ_INT(fxh_pop_at(&s, 0, &age), 0);
    T_EQ_INT(fxh_pop_at(&s, FXH_FLY, &age), 0);

    /* 빨리 감는 동안 오른 점수는 띄우지 않고, 기준은 따라간다(다음 틱에 몰아서 뜨지 않는다) */
    in = at(1, 400, 40); in.n = 3;
    in.score[0] = 50; in.fly = 60; in.quiet = 1;
    T_CHECK(!(fxh_step(&s, &in) & FXH_EV_GAIN));
    T_EQ_INT(fxh_pop_at(&s, 0, &age), 0);
    in = at(1, 400, 41); in.n = 3;
    in.score[0] = 50; in.fly = 60;
    fxh_step(&s, &in);
    T_EQ_INT(fxh_pop_at(&s, 0, &age), 0);
    T_EQ_INT(fxh_pop_at(&s, FXH_FLY, &age), 0);

    /* 매 틱 1점씩 오르는 스테이지: 새로 뜨는 것은 FXH_POP_MERGE틱에 한 번, 사이에는 숫자만 는다 */
    fxh_reset(&s);
    in = at(1, 400, 0);
    fxh_step(&s, &in);
    int last_new = -1000, news = 0, worst_gap = 1000;
    for (int t = 1; t < 200; t++) {
        in = at(1, 400, t);
        in.fly = t;
        fxh_step(&s, &in);
        int a, amt = fxh_pop_at(&s, FXH_FLY, &a);
        T_CHECK(amt > 0);
        if (a == 0) {
            if (last_new > -1000 && t - last_new < worst_gap) worst_gap = t - last_new;
            last_new = t;
            news++;
        }
        T_CHECK(amt == a + 1);                               /* 뜬 뒤 오른 점수를 모두 보인다 */
    }
    T_EQ_INT(worst_gap, FXH_POP_MERGE);
    T_CHECK(news >= 199 / FXH_POP_MERGE);
}

static void pop_timing(void)
{
    T_EQ_INT(fxh_pop_rise(0), 0);
    int prev = 0, top = 0;
    for (int a = 0; a < FXH_POP_LIFE; a++) {
        int r = fxh_pop_rise(a);
        T_CHECK(r >= prev);                                  /* 내려오지 않는다 */
        T_CHECK(r >= 0 && r <= FXH_POP_RISE);
        prev = r;
        if (r > top) top = r;
        T_CHECK(fxh_pop_on(a));
        T_EQ_INT(fxh_pop_shade(a), a == 0 ? 0 : (a >= FXH_POP_LIFE - 3 ? 2 : 1));
    }
    T_EQ_INT(top, FXH_POP_RISE);
    T_CHECK(fxh_pop_rise(2) * 2 >= FXH_POP_RISE);            /* 빨리 올라가서 천천히 멈춘다 */
    T_CHECK(!fxh_pop_on(FXH_POP_LIFE));
    T_CHECK(!fxh_pop_on(-1));
}

/* 콤보를 틱마다 하나씩 올린다 */
static void combo_marks(void)
{
    fxh_state_t s;
    fxh_reset(&s);
    fxh_in_t in = at(1, 4000, 0);                            /* 긴 판: 10초 진입이 끼지 않는다 */
    fxh_step(&s, &in);
    int age, seen[25] = { 0 };
    for (int c = 1; c <= 24; c++) {
        in = at(1, 4000, c * 20);                            /* 앞의 큰 글자가 사라질 만큼 띄운다 */
        in.combo = c;
        int ev = fxh_step(&s, &in);
        int st = fxh_stamp_now(&s, &age);
        if (ev & FXH_EV_MARK) {
            seen[c] = 1;
            T_EQ_INT(st, FXH_STAMP_MARK);
            T_EQ_INT(s.stamp_val, c);
            T_EQ_INT(age, 0);
        } else {
            T_EQ_INT(st, FXH_STAMP_NONE);
        }
    }
    for (int c = 1; c <= 24; c++) T_EQ_INT(seen[c], c == 3 || c == 5 || c == 10 || c == 20);

    /* 떠 있는 시간: 마디가 클수록 길고, 다 되면 사라진다 */
    T_CHECK(fxh_stamp_life(FXH_STAMP_MARK, 3) <= fxh_stamp_life(FXH_STAMP_MARK, 5));
    T_CHECK(fxh_stamp_life(FXH_STAMP_MARK, 5) <= fxh_stamp_life(FXH_STAMP_MARK, 10));
    T_CHECK(fxh_stamp_life(FXH_STAMP_MARK, 10) <= fxh_stamp_life(FXH_STAMP_MARK, 20));
    T_CHECK(fxh_stamp_life(FXH_STAMP_MARK, 3) >= 8 && fxh_stamp_life(FXH_STAMP_MARK, 20) <= 20);
    fxh_reset(&s);
    in = at(1, 400, 0); in.combo = 2;
    fxh_step(&s, &in);
    in = at(1, 400, 1); in.combo = 3;
    fxh_step(&s, &in);
    int life = fxh_stamp_life(FXH_STAMP_MARK, 3);
    in = at(1, 400, life); in.combo = 3;
    fxh_step(&s, &in);
    T_EQ_INT(fxh_stamp_now(&s, &age), FXH_STAMP_MARK);
    T_EQ_INT(age, life - 1);
    in = at(1, 400, 1 + life); in.combo = 3;
    fxh_step(&s, &in);
    T_EQ_INT(fxh_stamp_now(&s, &age), FXH_STAMP_NONE);

    /* 끊겼다가 다시 이으면 다시 마디 */
    in = at(1, 400, 100); in.combo = 0;
    fxh_step(&s, &in);
    in = at(1, 400, 101); in.combo = 3;
    T_CHECK(fxh_step(&s, &in) & FXH_EV_MARK);

    /* 크게 보는 칸이 바뀌었다(관전하던 사람이 바뀜): 그 사람의 콤보로 기준만 옮긴다 */
    in = at(1, 400, 200); in.combo = 1;
    fxh_step(&s, &in);
    in = at(1, 400, 201); in.combo = 6; in.me = 1;
    T_CHECK(!(fxh_step(&s, &in) & FXH_EV_MARK));
    in = at(1, 400, 202); in.combo = 10; in.me = 1;
    T_CHECK(fxh_step(&s, &in) & FXH_EV_MARK);

    /* 빨리 감기에는 없다 */
    in = at(1, 400, 300); in.combo = 0; in.me = 1;
    fxh_step(&s, &in);
    in = at(1, 400, 301); in.combo = 3; in.me = 1; in.quiet = 1;
    T_CHECK(!(fxh_step(&s, &in) & FXH_EV_MARK));
}

static void flips(void)
{
    fxh_state_t s;
    fxh_reset(&s);
    fxh_in_t in = at(1, 400, 0);
    fxh_step(&s, &in);
    int age;
    /* 알림은 client.c가 FLIP_TICKS(14)틱 동안 같은 값으로 준다. 새로 뜬 틱에만 */
    int t = 50, fired = 0;
    for (int k = 0; k < 14; k++, t++) {
        in = at(1, 400, t); in.flip = 1;
        if (fxh_step(&s, &in) & FXH_EV_FLIP) fired++;
    }
    T_EQ_INT(fired, 1);
    T_EQ_INT(s.flip_tick, 50);
    T_EQ_INT(fxh_stamp_now(&s, &age), FXH_STAMP_FLIP);
    /* 쉬었다가 25틱 뒤에 다시 앞지름: 재사용 대기 안이라 띄우지 않는다 */
    for (; t < 75; t++) { in = at(1, 400, t); fxh_step(&s, &in); }
    in = at(1, 400, 75); in.flip = 1;
    T_CHECK(!(fxh_step(&s, &in) & FXH_EV_FLIP));
    for (t = 76; t < 50 + FXH_FLIP_GAP - 1; t++) { in = at(1, 400, t); in.flip = 1; fxh_step(&s, &in); }
    T_EQ_INT(s.flip_tick, 50);
    in = at(1, 400, 50 + FXH_FLIP_GAP - 1);
    fxh_step(&s, &in);
    /* 대기가 끝난 틱에 새로 앞지름: 띄운다 */
    in = at(1, 400, 50 + FXH_FLIP_GAP); in.flip = 1;
    T_CHECK(fxh_step(&s, &in) & FXH_EV_FLIP);
    T_EQ_INT(s.flip_tick, 50 + FXH_FLIP_GAP);

    /* 어떻게 바뀌어도 "역전!" 사이는 FXH_FLIP_GAP틱 이상이다 */
    fxh_reset(&s);
    in = at(1, 4000, 0);
    fxh_step(&s, &in);
    srand(7);
    int last = -100000, worst = 100000, flip = 0, n_fired = 0;
    for (t = 1; t < 3000; t++) {
        if (rand() % 6 == 0) flip = rand() % 3 - 1;
        in = at(1, 4000, t); in.flip = flip;
        if (fxh_step(&s, &in) & FXH_EV_FLIP) {
            if (t - last < worst) worst = t - last;
            last = t;
            n_fired++;
        }
    }
    T_CHECK(n_fired > 10);
    T_CHECK(worst >= FXH_FLIP_GAP);

    /* 따라잡힘: 큰 글자는 없고, 떠 있던 콤보 마디 글자를 거둔다 */
    fxh_reset(&s);
    in = at(1, 400, 0); in.combo = 2;
    fxh_step(&s, &in);
    in = at(1, 400, 1); in.combo = 3;
    fxh_step(&s, &in);
    T_EQ_INT(fxh_stamp_now(&s, &age), FXH_STAMP_MARK);
    in = at(1, 400, 2); in.combo = 3; in.flip = -1;
    T_CHECK(!(fxh_step(&s, &in) & FXH_EV_FLIP));
    T_EQ_INT(fxh_stamp_now(&s, &age), FXH_STAMP_NONE);
    /* 따라잡힌 알림에서 바로 앞지른 알림으로 바뀌어도 새로 뜬 것으로 본다 */
    in = at(1, 400, 3); in.combo = 3; in.flip = 1;
    T_CHECK(fxh_step(&s, &in) & FXH_EV_FLIP);
    /* 빨리 감기에는 없다 */
    fxh_reset(&s);
    in = at(1, 400, 0);
    fxh_step(&s, &in);
    in = at(1, 400, 1); in.flip = 1; in.quiet = 1;
    T_CHECK(!(fxh_step(&s, &in) & FXH_EV_FLIP));
}

/* 남은 틱을 차례로 준다. 10초 진입이 뜬 틱(남은 틱)을 돌려준다(없으면 -1) */
static int run_ten(int n, int from_left, int step, int quiet)
{
    fxh_state_t s;
    fxh_reset(&s);
    int got = -1;
    for (int left = from_left; left >= 0; left -= step) {
        fxh_in_t in = at(1, n, n - 1 - left);
        in.quiet = quiet;
        if (fxh_step(&s, &in) & FXH_EV_TEN) {
            T_EQ_INT(got, -1);                               /* 한 번만 */
            got = left;
            int age;
            T_EQ_INT(fxh_notice_now(&s, &age), FXH_STAMP_TEN);   /* 초파리 칸의 알림이다(위 띠의 알림 자리가 아니다) */
            T_EQ_INT(age, 0);
            T_CHECK(fxh_stamp_now(&s, &age) != FXH_STAMP_TEN);
        }
    }
    return got;
}

static void ten(void)
{
    T_EQ_INT(run_ten(400, 399, 1, 0), FXH_TEN);              /* 10.0초가 보이는 틱 */
    T_EQ_INT(run_ten(400, 399, 7, 0), 196);                  /* 장을 건너뛰어도 넘어선 첫 장에 */
    T_EQ_INT(run_ten(200, 199, 1, 0), -1);                   /* 10초 이하인 판 */
    T_EQ_INT(run_ten(400, 150, 1, 0), -1);                   /* 10초 안쪽에서 들어왔다 */
    T_EQ_INT(run_ten(400, 201, 1, 0), FXH_TEN);              /* 10초 바로 앞에서 들어왔다 */
    T_EQ_INT(run_ten(400, 399, 1, 1), -1);                   /* 빨리 감기 */
    T_EQ_INT(run_ten(600, 599, 1, 0), FXH_TEN);
    /* "마지막 10초" 표시는 1.2배 구간(core/late.h)과 같은 때다. 연장전(OT_TICKS, 10초 판)에는 처음부터 "마지막 10초!"가
     * 뜨지 않고 시간 판도 커지지 않는다(판 전체가 10초라서) */
    T_EQ_INT(FXH_TEN, LATE_TICKS);
    T_EQ_INT(run_ten(OT_TICKS, OT_TICKS - 1, 1, 0), -1);
    int big = 0;
    for (int left = OT_TICKS - 1; left >= 0; left--) big += fxh_timer(OT_TICKS, left, -1).last10;
    T_EQ_INT(big, 0);
}

static void priority(void)
{
    fxh_state_t s;
    int age;
    /* "마지막 10초!"는 초파리 칸의 알림이라 위 띠의 알림 자리와 따로다: 떠 있어도 콤보 마디와 역전은 위 띠에 뜨고,
     * 역전은 콤보 마디를 밀어낸다. 그동안 "마지막 10초!"는 그대로 FXH_NOTICE_LIFE틱 머문다 */
    fxh_reset(&s);
    fxh_in_t in = at(1, 400, 190); in.combo = 2;
    fxh_step(&s, &in);
    in = at(1, 400, 199); in.combo = 2;
    T_CHECK(fxh_step(&s, &in) & FXH_EV_TEN);
    T_EQ_INT(fxh_stamp_now(&s, &age), FXH_STAMP_NONE);
    in = at(1, 400, 201); in.combo = 3;
    fxh_step(&s, &in);
    T_EQ_INT(fxh_stamp_now(&s, &age), FXH_STAMP_MARK);
    T_EQ_INT(fxh_notice_now(&s, &age), FXH_STAMP_TEN);
    in = at(1, 400, 203); in.combo = 3; in.flip = 1;
    fxh_step(&s, &in);
    T_EQ_INT(fxh_stamp_now(&s, &age), FXH_STAMP_FLIP);
    T_EQ_INT(age, 0);
    T_EQ_INT(fxh_notice_now(&s, &age), FXH_STAMP_TEN);
    T_EQ_INT(age, 4);
    for (int t = 204; t < 199 + FXH_NOTICE_LIFE; t++) {
        in = at(1, 400, t);
        fxh_step(&s, &in);
        T_EQ_INT(fxh_notice_now(&s, &age), FXH_STAMP_TEN);
    }
    in = at(1, 400, 199 + FXH_NOTICE_LIFE);
    fxh_step(&s, &in);
    T_EQ_INT(fxh_notice_now(&s, &age), FXH_STAMP_NONE);
    T_CHECK(FXH_NOTICE_LIFE >= 30 && FXH_NOTICE_LIFE <= 50);   /* 2초쯤 */
    /* 나타날 때 한 번 커졌다 제 크기로: 첫 틱이 가장 크고, 몇 틱 안에 1배가 되어 그대로 머문다 */
    T_CHECK(fxh_notice_scale(0) > fxh_notice_scale(1));
    T_CHECK(fxh_notice_scale(1) > 1.0f);
    for (int a = 3; a < FXH_NOTICE_LIFE; a++) T_CHECK(fxh_notice_scale(a) == 1.0f);
    /* 역전 글자가 떠 있을 때 10초 진입: 역전 그대로, 10초 알림도 뜬다 */
    fxh_reset(&s);
    in = at(1, 400, 195);
    fxh_step(&s, &in);
    in = at(1, 400, 197); in.flip = 1;
    fxh_step(&s, &in);
    in = at(1, 400, 199); in.flip = 1;
    T_CHECK(fxh_step(&s, &in) & FXH_EV_TEN);
    T_EQ_INT(fxh_stamp_now(&s, &age), FXH_STAMP_FLIP);
    T_EQ_INT(fxh_notice_now(&s, &age), FXH_STAMP_TEN);
    T_EQ_INT(s.ten_tick, 199);
    /* 콤보 마디가 떠 있을 때 10초 진입: 콤보 마디는 그대로. 콤보 마디끼리는 새것이 밀어낸다 */
    fxh_reset(&s);
    in = at(1, 400, 196); in.combo = 2;
    fxh_step(&s, &in);
    in = at(1, 400, 197); in.combo = 3;
    fxh_step(&s, &in);
    in = at(1, 400, 199); in.combo = 3;
    fxh_step(&s, &in);
    T_EQ_INT(fxh_stamp_now(&s, &age), FXH_STAMP_MARK);
    T_EQ_INT(fxh_notice_now(&s, &age), FXH_STAMP_TEN);
    fxh_reset(&s);
    in = at(1, 400, 10); in.combo = 2;
    fxh_step(&s, &in);
    in = at(1, 400, 11); in.combo = 3;
    fxh_step(&s, &in);
    in = at(1, 400, 13); in.combo = 5;
    fxh_step(&s, &in);
    T_EQ_INT(fxh_stamp_now(&s, &age), FXH_STAMP_MARK);
    T_EQ_INT(s.stamp_val, 5);
    T_EQ_INT(age, 0);
}

static void rings(void)
{
    /* 3과 5는 고리 하나, 10은 둘, 20과 30은 셋. k번째 고리는 2k틱 늦게 나와 FXH_RING_LIFE틱 동안 퍼진다 */
    const int val[5] = { 3, 5, 10, 20, 30 }, n_rings[5] = { 1, 1, 2, 3, 3 };
    for (int i = 0; i < 5; i++)
        for (int k = 0; k < 4; k++) {
            int prev = 0;
            for (int a = -1; a < 30; a++) {
                int r = fxh_ring(val[i], k, a);
                int on = k < n_rings[i] && a >= 2 * k && a < 2 * k + FXH_RING_LIFE;
                T_EQ_INT(r > 0, on);
                if (on) { T_CHECK(r > prev); prev = r; }      /* 바깥으로만 퍼진다 */
            }
        }
    T_EQ_INT(fxh_ring(4, 0, 0), 0);                          /* 마디가 아니다 */
}

/* 1초(20틱) 안에서 값이 바뀐 횟수의 가장 큰 값 */
static int worst_changes(const int *v, int n)
{
    int worst = 0;
    for (int a = 0; a + 20 <= n; a++) {
        int c = 0;
        for (int i = a + 1; i < a + 20; i++) c += v[i] != v[i - 1];
        if (c > worst) worst = c;
    }
    return worst;
}

static void timer_look(void)
{
    fxh_timer_t L = fxh_timer(400, 250, -1);
    T_CHECK(!L.last10 && !L.flash && !L.pulse);
    L = fxh_timer(400, FXH_TEN, 0);
    T_CHECK(L.last10 && L.flash);
    L = fxh_timer(400, FXH_TEN - 1, 1);
    T_CHECK(L.last10 && L.flash);
    L = fxh_timer(400, FXH_TEN - 2, FXH_FLASH);
    T_CHECK(L.last10 && !L.flash);
    L = fxh_timer(400, FXH_TEN - 30, -1);                    /* 진입을 못 봤어도 마지막 10초의 모양 */
    T_CHECK(L.last10 && !L.flash);
    L = fxh_timer(200, 150, -1);                             /* 10초 이하인 판: 내내 그대로 */
    T_CHECK(!L.last10);
    L = fxh_timer(400, 0, 199);                              /* 끝났다 */
    T_CHECK(!L.last10 && !L.flash);

    /* 밝기가 바뀌는 것들: 한 상태를 FXH_PULSE틱 넘게 두고, 1초에 여섯 번(세 번 뒤집힘) 넘게 바뀌지 않는다 */
    int pulse[400], flash[400], beat[400], n = 0;
    for (int left = 399; left >= 0; left--, n++) {
        L = fxh_timer(400, left, left <= FXH_TEN ? FXH_TEN - left : -1);
        pulse[n] = L.pulse;
        flash[n] = L.flash;
        beat[n] = L.beat;
    }
    T_CHECK(worst_changes(pulse, n) <= 6);
    T_CHECK(worst_changes(flash, n) <= 2);
    int run = 1, first = 1;
    for (int i = 1; i < n; i++) {
        if (pulse[i] == pulse[i - 1]) { run++; continue; }
        if (!first) T_CHECK(run >= FXH_PULSE);
        first = 0;
        run = 1;
    }
    /* 초 숫자가 바뀐 장에서만 한 칸 뛴다: 마지막 10초에 1초에 한 번 */
    int beats = 0;
    for (int i = 0; i < n; i++) beats += beat[i];
    T_CHECK(beats >= 9 && beats <= 11);
    T_CHECK(worst_changes(beat, n) <= 2);
}

/* ---- 가로지르는 큰 글자의 길 ----
 * 머무는 자리는 부르는 쪽이 준 빈 곳 [lo, hi)(진행 화면에서는 시간 판의 초시계와 숫자 오른쪽부터 시프봇 열 앞까지)다.
 * 세 글자 모두 머무는 동안(8~19틱) 그 안에 다 들어간다. 오른쪽 밖에서 들어와 왼쪽 밖으로 나가고 되돌아가지 않는다 */
static void banner_room(void)
{
    const char *words[3] = { "FEVER!", "20콤보!", "30콤보!" };
    const int lo = 129, hi = 225;
    for (int i = 0; i < 3; i++) {
        int w = fxb_word_rainbow(NULL, 0, 0, words[i], 2, -1, 0);
        T_CHECK(w <= hi - lo);
        float prev = 1e9f;
        for (int a = 0; a < FXH_BANNER_LIFE; a++) {
            float cx = fxh_banner_cx_in(a, w, lo, hi);
            T_CHECK(cx <= prev);
            prev = cx;
            if (a >= 8 && a < 20) {
                T_CHECK(cx - (float)w * 0.5f >= (float)lo - 0.5f);
                T_CHECK(cx + (float)w * 0.5f <= (float)hi + 0.5f);
            }
        }
        T_CHECK(fxh_banner_cx_in(0, w, lo, hi) - (float)w * 0.5f >= (float)PX_GW);
        T_CHECK(fxh_banner_cx_in(FXH_BANNER_LIFE - 1, w, lo, hi) + (float)w * 0.5f <= 0.0f);
    }
    /* 화면 전체를 자리로 주면 지금까지의 길(화면 가운데에서 머문다) */
    for (int a = 0; a < FXH_BANNER_LIFE; a++) T_CHECK(fabsf(fxh_banner_cx_in(a, 90, 0, PX_GW) - fxh_banner_cx(a, 90)) < 0.01f);
}

/* 큰 글자가 왼쪽으로 나가며 시간 판 뒤로 들어가기 시작하면(왼쪽 끝이 머무는 곳의 왼쪽 lo보다 왼쪽) 앞의 숫자를 통째로
 * 뺀다: "20콤보!"의 "2"만 가려 "0콤보!"로 읽히는 장이 없다. 숫자가 없는 글자와 머무는 동안은 그대로다 */
static void banner_digits(void)
{
    const int lo = 132;
    T_CHECK(strcmp(fxh_banner_text("20콤보!", lo, lo), "20콤보!") == 0);
    T_CHECK(strcmp(fxh_banner_text("20콤보!", lo + 40, lo), "20콤보!") == 0);
    T_CHECK(strcmp(fxh_banner_text("20콤보!", lo - 2, lo), "20콤보!") == 0);   /* 반올림과 테두리 몫 */
    T_CHECK(strcmp(fxh_banner_text("20콤보!", lo - 3, lo), "콤보!") == 0);
    T_CHECK(strcmp(fxh_banner_text("30콤보!", -80, lo), "콤보!") == 0);
    T_CHECK(strcmp(fxh_banner_text("10콤보!", lo - 5, lo), "콤보!") == 0);
    T_CHECK(strcmp(fxh_banner_text("FEVER!", lo - 30, lo), "FEVER!") == 0);
    /* 머무는 동안(8~19틱)에는 왼쪽 끝이 lo 안쪽이라 뺄 일이 없다(진행 화면이 주는 lo는 130~134쯤, 끝은 시프봇 열 앞 224) */
    const char *words[3] = { "FEVER!", "20콤보!", "30콤보!" };
    for (int l = 128; l <= 136; l++)
        for (int i = 0; i < 3; i++) {
            int w = fxb_word_rainbow(NULL, 0, 0, words[i], 2, -1, 0);
            for (int a = 8; a < 20; a++) {
                int left = (int)fxh_banner_cx_in(a, w, l, 224) - w / 2;
                T_CHECK(strcmp(fxh_banner_text(words[i], left, l), words[i]) == 0);
            }
        }
}

/* ---- 그림: 연출이 칸 안쪽을 덮지 않고, 큰 글자는 알림 자리에 그려진다 ---- */
static canvas_t *panes[3], *fly;

static void view(art_play_t *v, hud_t *h, int t, int my, int fl, int combo, int flip)
{
    *h = (hud_t){ .title = "시험", .ticks_left = 400 - 1 - t, .round = 1, .my_score = my, .fly_score = fl, .lives = 3,
                  .controls = "A D 좌우 이동", .watch = -1, .verb = "피해!", .n_ticks = 400, .flip = flip };
    h->juice.on = 1;
    h->juice.tick = t;
    h->juice.combo = combo;
    h->juice.gain_age = h->juice.loss_age = h->juice.break_age = h->juice.fly_age = h->juice.judge_age = JUICE_NEVER;
    h->juice.fever_age = JUICE_NEVER;
    *v = (art_play_t){ .hud = h, .n = 3, .me = 0, .panes = panes, .fly = fly, .n_rounds = 4 };
    static const char *names[3] = { "민수", "지우", "하나" };
    for (int p = 0; p < 3; p++) {
        v->name[p] = names[p];
        v->color[p] = p;
        v->score[p] = p == 0 ? my : 10 + p;
        v->lives[p] = 3;
    }
}

/* 그림 im의 격자 칸 (gx, gy, gw, gh) 안의 픽셀이 둘 사이에 다른 수 */
static long diff_in(const image_t *a, const image_t *b, int gx, int gy, int gw, int gh)
{
    int s = px_scale(a->w), ox = (a->w - PX_GW * s) / 2, oy = (a->h - PX_GH * s) / 2;
    long n = 0;
    for (int y = oy + gy * s; y < oy + (gy + gh) * s; y++)
        for (int x = ox + gx * s; x < ox + (gx + gw) * s; x++)
            if (memcmp(a->px + ((size_t)y * (size_t)a->w + (size_t)x) * 3, b->px + ((size_t)y * (size_t)b->w + (size_t)x) * 3, 3))
                n++;
    return n;
}

static void drawing(void)
{
    fly = canvas_new(PANE_W, PANE_H);
    for (int p = 0; p < 3; p++) panes[p] = canvas_new(PANE_W, PANE_H);
    T_CHECK(fly && panes[0] && panes[1] && panes[2]);
    if (!fly || !panes[0] || !panes[1] || !panes[2]) return;
    ui_clear(fly, C_BG);
    for (int p = 0; p < 3; p++) ui_clear(panes[p], C_BG);
    image_t *a = image_new(1440, 804), *b = image_new(1440, 804);
    T_CHECK(a && b);
    if (!a || !b) return;
    art_play_t v;
    hud_t h;
    /* 기준을 잡고, 득점과 콤보 마디와 역전이 한꺼번에 온 장(a)과 그 장을 처음 본 장(b, 연출 없음)을 견준다.
     * 남은 시간이 10초보다 많아 시간 판은 같다. 칸 안 손맛(ui/fx_pane.c)도 art_play가 부르므로 덩어리마다 처음부터 센다.
     * b는 a와 같은 틱이라 칸 안 손맛은 a와 같게 그려진다 */
    fx_hud_reset();
    fx_pane_reset();
    view(&v, &h, 100, 10, 12, 2, 0);
    art_play(a, &v);
    view(&v, &h, 101, 15, 12, 3, 1);
    art_play(a, &v);
    T_EQ_INT(fx_hud_busy(), 1);
    fx_hud_reset();
    art_play(b, &v);
    T_EQ_INT(fx_hud_busy(), 0);
    const int MX = ART_PLAY_ME_X, PY = ART_PLAY_ME_Y, FXX = 120;
    T_EQ_INT(diff_in(a, b, MX, PY, PANE_W, PANE_H), 0);                 /* 내 칸 안쪽 */
    T_EQ_INT(diff_in(a, b, FXX, PY, PANE_W, PANE_H), 0);                /* 초파리 칸 안쪽 */
    T_CHECK(diff_in(a, b, 140, 0, 85, 21) > 1000);                      /* 알림 자리(시간 판 오른쪽 위 띠) */
    T_CHECK(diff_in(a, b, MX, PY + PANE_H, PANE_W, PX_GH - PY - PANE_H) > 100);   /* 내 점수 위의 "+5" */

    /* 10초 진입 장: 시간 판이 바뀌고, 내 칸 안쪽은 그대로. 초파리는 멀리 앞서게 둔다(초파리가 붙어 있으면 10초에
     * 칸 안 손맛이 초파리 머리에 땀을 띄워서, 아래의 10초 앞 장과 견줄 때 초파리 칸이 달라진다) */
    fx_hud_reset();
    fx_pane_reset();
    view(&v, &h, 400 - 1 - 205, 10, 30, 0, 0);
    art_play(a, &v);
    view(&v, &h, 400 - 1 - FXH_TEN, 10, 30, 0, 0);
    art_play(a, &v);
    T_EQ_INT(fx_hud_timer().flash, 1);
    int nx0, ny0, nx1, ny1;
    T_EQ_INT(fx_hud_notice_box(&nx0, &ny0, &nx1, &ny1), 1);
    T_EQ_INT(fx_hud_busy(), 0);
    fx_hud_reset();
    art_play(b, &v);
    T_EQ_INT(fx_hud_timer().flash, 0);
    T_EQ_INT(diff_in(a, b, MX, PY, PANE_W, PANE_H), 0);
    T_CHECK(diff_in(a, b, 80, 0, 64, 21) > 1000);                       /* 시간 판이 밝게 뒤집혔다 */
    /* "마지막 10초!"는 초파리 칸 안(화면 가운데쯤)에 뜬다. 바뀐 것은 그 글의 줄뿐이고, 위 띠의 두 딱지는 쉬지 않는다 */
    T_CHECK(nx0 >= FXX && nx1 < FXX + PANE_W && ny0 >= PY && ny1 < PY + PANE_H);
    T_CHECK(diff_in(a, b, FXX, ny0, PANE_W, ny1 - ny0 + 1) > 300);
    T_EQ_INT(diff_in(a, b, FXX, PY, PANE_W, ny0 - PY), 0);
    T_EQ_INT(diff_in(a, b, FXX, ny1 + 1, PANE_W, PY + PANE_H - ny1 - 1), 0);
    T_CHECK(abs((nx0 + nx1) / 2 - (FXX + PANE_W / 2)) <= 2);           /* 초파리 칸의 가로 가운데 */
    /* 머무는 동안(커졌다 줄어드는 첫 틱들 포함) 언제나 초파리 칸 안: 위 띠(남은 시간, 가로지르는 큰 글자의 길)와 시프봇
     * 열(말풍선)에 닿지 않는다. 피버가 같은 틱에 시작해 큰 글자가 위 띠를 지나가도 그렇다 */
    fx_hud_reset();
    fx_pane_reset();
    view(&v, &h, 400 - 1 - 205, 10, 30, 4, 0);
    art_play(a, &v);
    for (int k = 0; k < FXH_NOTICE_LIFE; k++) {
        view(&v, &h, 400 - 1 - FXH_TEN + k, 10, 30, 5, 0);
        h.juice.fever = 1;
        h.juice.fever_age = k;
        art_play(a, &v);
        T_EQ_INT(fx_hud_notice_box(&nx0, &ny0, &nx1, &ny1), 1);
        T_CHECK(nx0 >= FXX && nx1 < FXX + PANE_W && ny0 >= PY && ny1 < PY + PANE_H);
    }
    view(&v, &h, 400 - 1 - FXH_TEN + FXH_NOTICE_LIFE, 10, 30, 5, 0);
    art_play(a, &v);
    T_EQ_INT(fx_hud_notice_box(&nx0, &ny0, &nx1, &ny1), 0);           /* 2초 뒤 사라졌다 */
    /* 마지막 10초의 커진 시간 판도 칸 안쪽을 덮지 않는다: 알림이 사라진 뒤의 장을 10초 앞의 장과 견준다 */
    fx_hud_reset();
    fx_pane_reset();
    view(&v, &h, 400 - 1 - 205, 10, 30, 0, 0);
    art_play(a, &v);
    view(&v, &h, 400 - 1 - FXH_TEN, 10, 30, 0, 0);
    art_play(a, &v);
    view(&v, &h, 400 - 1 - FXH_TEN + FXH_NOTICE_LIFE, 10, 30, 0, 0);
    art_play(a, &v);
    T_EQ_INT(fx_hud_timer().last10, 1);
    fx_hud_reset();
    view(&v, &h, 400 - 1 - 205, 10, 30, 0, 0);
    art_play(b, &v);
    T_EQ_INT(fx_hud_timer().last10, 0);
    T_EQ_INT(diff_in(a, b, MX, PY, PANE_W, PANE_H), 0);
    T_EQ_INT(diff_in(a, b, FXX, PY, PANE_W, PANE_H), 0);

    /* 마지막 10초의 시간 판: 1.2배인 판(late_bonus)이면 판 수 밑에 "x1.2", 점수가 판 끝에 정해지는 판은 "판" 그대로.
     * 같은 틱을 두 번 그려 견준다(칸 안 손맛과 보상 연출은 같은 틱이면 같게 그린다). 바뀌는 곳은 위 띠의 시간 판뿐이다 */
    fx_hud_reset();
    fx_pane_reset();
    view(&v, &h, 400 - 1 - 150, 10, 30, 0, 0);
    h.late_bonus = 1;
    art_play(a, &v);
    T_EQ_INT(fx_hud_timer().last10, 1);
    h.late_bonus = 0;
    art_play(b, &v);
    T_CHECK(diff_in(a, b, 80, 0, 64, 21) > 50);
    T_EQ_INT(diff_in(a, b, 0, 21, PX_GW, PX_GH - 21), 0);
    T_EQ_INT(diff_in(a, b, 0, 0, 72, 21) + diff_in(a, b, 152, 0, PX_GW - 152, 21), 0);   /* 시간 판(테 포함) 밖 */
    /* 10초 전에는 1.2배인 판이라도 "판" 그대로다 */
    fx_hud_reset();
    fx_pane_reset();
    view(&v, &h, 400 - 1 - 205, 10, 30, 0, 0);
    h.late_bonus = 1;
    art_play(a, &v);
    h.late_bonus = 0;
    art_play(b, &v);
    T_EQ_INT(diff_in(a, b, 0, 0, PX_GW, PX_GH), 0);

    /* 판의 마지막 두 틱: 판정 앞의 멈춘 화면(ui/fx_end.h)으로 잡히므로 "+N"과 큰 글자, 칸 안 손맛(도장 등)을 그리지 않는다.
     * 득점과 콤보 마디와 PERFECT가 남은 1틱에 와도 연출이 없던 장과 같다(사건은 센다) */
    fx_hud_reset();
    fx_pane_reset();
    view(&v, &h, 400 - 1 - 3, 10, 30, 2, 0);
    art_play(a, &v);
    view(&v, &h, 400 - 1 - 1, 15, 30, 3, 0);
    h.juice.judge = JUDGE_PERFECT;
    h.juice.judge_age = 0;
    art_play(a, &v);
    T_EQ_INT(fx_hud_busy(), 1);
    fx_hud_reset();
    fx_pane_reset();
    art_play(b, &v);
    T_EQ_INT(diff_in(a, b, 0, 0, PX_GW, PX_GH), 0);

    /* 작은 그림(960x536)과 큰 그림(2400x1340)에서도 넘치지 않고 그린다 */
    image_t *sm = image_new(960, 536), *bg = image_new(2400, 1340);
    T_CHECK(sm && bg);
    if (sm && bg) {
        fx_hud_reset();
        for (int t = 150; t < 230; t++) {
            view(&v, &h, t, t / 3, t / 4, (t / 6) % 22, (t / 30) % 2 ? 1 : 0);
            art_play(sm, &v);
            art_play(bg, &v);
        }
    }
    image_free(sm);
    image_free(bg);
    image_free(a);
    image_free(b);
    for (int p = 0; p < 3; p++) canvas_free(panes[p]);
    canvas_free(fly);
}

/* 그림 a의 격자 칸 (gx, gy, gw, gh)의 픽셀을 out에 옮긴다(작은 그림: 격자 한 칸이 3픽셀) */
#define GRAB_MAX (100 * 3 * 21 * 3 * 3)
static void grab(const image_t *a, int gx, int gy, int gw, int gh, uint8_t *out)
{
    int s = px_scale(a->w), ox = (a->w - PX_GW * s) / 2, oy = (a->h - PX_GH * s) / 2;
    for (int y = oy + gy * s; y < oy + (gy + gh) * s; y++, out += (size_t)gw * s * 3)
        memcpy(out, a->px + ((size_t)y * (size_t)a->w + (size_t)(ox + gx * s)) * 3, (size_t)gw * s * 3);
}

/* 가로지르는 큰 글자("FEVER!", "20콤보!", "30콤보!")가 지나가는 내내 남은 시간(초시계와 숫자)과 시프봇의 말풍선은 큰 글자가
 * 없을 때와 같은 픽셀이다(언제나 읽힌다). 큰 글자는 위 띠에 그려진다. 틱마다 큰 글자가 없는 그림(처음 본 장)을 먼저 그려
 * 두 곳을 적어 두고, 한 번에 이어 그린 장과 견준다 */
static void banner_clear(void)
{
    fly = canvas_new(PANE_W, PANE_H);
    for (int p = 0; p < 3; p++) panes[p] = canvas_new(PANE_W, PANE_H);
    image_t *a = image_new(960, 536);
    static uint8_t want[3][FXH_BANNER_LIFE][GRAB_MAX], got[GRAB_MAX];
    T_CHECK(fly && panes[0] && panes[1] && panes[2] && a);
    if (!fly || !panes[0] || !panes[1] || !panes[2] || !a) return;
    ui_clear(fly, C_BG);
    for (int p = 0; p < 3; p++) ui_clear(panes[p], C_BG);
    static const int rect[3][4] = { { 78, 1, 48, 15 },      /* 시간 판의 초시계와 남은 초 */
                                    { 227, 10, 56, 11 },    /* 시프봇의 말풍선 */
                                    { 129, 0, 96, 21 } };   /* 큰 글자가 머무는 곳(시간 판의 판 수와 알림 자리) */
    static const int from[3] = { 4, 19, 29 }, to[3] = { 5, 20, 30 };
    art_play_t v;
    hud_t h;
    for (int k = 0; k < 3; k++) {
        for (int age = 0; age < FXH_BANNER_LIFE; age++) {
            fx_hud_reset();
            fx_pane_reset();
            view(&v, &h, 101 + age, 10, 12, to[k], 0);
            h.juice.fever = 1;
            h.juice.fever_age = k == 0 ? age : 40;
            art_play(a, &v);
            T_EQ_INT(fx_hud_busy(), 0);
            for (int r = 0; r < 3; r++) grab(a, rect[r][0], rect[r][1], rect[r][2], rect[r][3], want[r][age]);
        }
        fx_hud_reset();
        fx_pane_reset();
        view(&v, &h, 100, 10, 12, from[k], 0);
        h.juice.fever = from[k] >= 5;
        h.juice.fever_age = 40;
        art_play(a, &v);
        for (int age = 0; age < FXH_BANNER_LIFE; age++) {
            view(&v, &h, 101 + age, 10, 12, to[k], 0);
            h.juice.fever = 1;
            h.juice.fever_age = k == 0 ? age : 40;
            art_play(a, &v);
            T_EQ_INT(fx_hud_busy(), 1);
            for (int r = 0; r < 2; r++) {
                grab(a, rect[r][0], rect[r][1], rect[r][2], rect[r][3], got);
                T_CHECK(memcmp(got, want[r][age], (size_t)rect[r][2] * 3 * rect[r][3] * 3 * 3) == 0);
            }
            if (age >= 8 && age < 20) {                  /* 머무는 동안 그 자리의 3분의 1 넘게를 큰 글자가 덮는다 */
                size_t n = (size_t)rect[2][2] * 3 * rect[2][3] * 3, differ = 0;
                grab(a, rect[2][0], rect[2][1], rect[2][2], rect[2][3], got);
                for (size_t i = 0; i < n; i++) differ += memcmp(got + i * 3, want[2][age] + i * 3, 3) != 0;
                T_CHECK(differ * 3 > n);
            }
        }
    }
    image_free(a);
    for (int p = 0; p < 3; p++) canvas_free(panes[p]);
    canvas_free(fly);
}

/* 위 띠의 조작 키: 혼자일 때 끝에 붙는 "ESC 일시 정지"는 하는 일을 적지 않은 조작("스페이스 또는 W", "A D")과도 늘 따로 묶인다 */
static void keycaps(void)
{
    keycap_group_t g[KEYCAP_GROUPS];
    int n = keycap_parse("스페이스 또는 W 날기 ESC 일시 정지", "날아!", g);
    T_EQ_INT(n, 2);
    T_EQ_INT(g[0].n, 2);
    T_CHECK(!strcmp(g[0].key[0], "SPACE") && !strcmp(g[0].key[1], "W") && !strcmp(g[0].what, "날기"));
    T_CHECK(g[1].n == 1 && !strcmp(g[1].key[0], "ESC") && !strcmp(g[1].what, "일시 정지"));
    n = keycap_parse("스페이스 또는 W ESC 일시 정지", "날아!", g);   /* 하는 일이 없으면 할 일 한 마디에서 */
    T_EQ_INT(n, 2);
    T_CHECK(g[0].n == 2 && !strcmp(g[0].what, "날아"));
    T_CHECK(g[1].n == 1 && !strcmp(g[1].key[0], "ESC"));
    n = keycap_parse("A D ESC 일시 정지", "골라 먹어!", g);
    T_EQ_INT(n, 2);
    T_CHECK(g[0].n == 2 && !strcmp(g[0].what, "좌우 이동"));
    n = keycap_parse("A D 또는 마우스 ESC 일시 정지", "피해!", g);
    T_EQ_INT(n, 2);
    T_CHECK(g[0].n == 3 && !strcmp(g[0].what, "좌우 이동"));
    n = keycap_parse("A D 차선 W 점프 S 슬라이드 ESC 일시 정지", "달려!", g);
    T_EQ_INT(n, 4);
    T_CHECK(!strcmp(g[3].key[0], "ESC") && !strcmp(g[3].what, "일시 정지"));
}

int main(void)
{
    keycaps();
    marks();
    baseline();
    gains();
    pop_timing();
    combo_marks();
    flips();
    ten();
    priority();
    rings();
    timer_look();
    banner_room();
    banner_digits();
    drawing();
    banner_clear();
    T_DONE();
}
