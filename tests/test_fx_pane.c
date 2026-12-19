/* 미니게임 진행 화면의 칸 안 손맛(ui/fx_pane.c, ui/fx_parts.c)에서 계산만 하는 곳을 본다.
 *   - 사건 판정: 받은 점수, 상태, 칸 번쩍임, 초파리의 맞은 모습만으로 득점, 실점, 맞음, 탈락, 부활과 세기를 가린다.
 *     처음 본 틱과 같은 틱은 사건이 아니고, 틱이 되돌아가면 새 판이다. 점수가 틱마다 조금씩 오르거나 내려가는 판의 득점과 작은 실점은 넘긴다
 *   - 멈춤과 흔들림: 큰 사건일수록 길고(5틱까지) 참가자가 많으면 줄어든다. 흔들림은 2칸 안에서 번갈아 잦아들고
 *     땅 위는 좌우, 공중은 위아래다. 좋은 일은 흔들지 않는다
 *   - 도장: 막 찍힌 틱에만 크고, 좋은 일은 위로 나쁜 일은 아래로 가며, 깜빡이지 않고 어두워지며 사라진다.
 *     높이는 찍힐 때 정하고 사라질 때까지 그대로다(떠 있는 동안 남은 시간이 3초 밑으로 내려가도 뛰지 않는다)
 *   - 깜빡임 안전: 사건이 매 틱 와도 같은 칸의 흰 실루엣은 어느 20틱(1초)에도 3번 이하, 칸이 멈춰 있는 틱은 절반 이하
 *   - 초파리의 기호: 역전, 초파리의 실수, 막판에만 뜨고 사이를 둔다. 평소 득점에는 뜨지 않는다
 *   - 칸 그림 읽기: 스테이지의 칸 번쩍임(ui/fx.c)을 찾아 되돌리고, 사람과 초파리 그림을 정확한 자리에서 찾는다
 *   - 알갱이: 세기가 클수록 많고, 수명은 8틱 이하, 가장 크고 밝은 때가 앞 4분의 1 안, 순수한 흰색은 태어난 틱만,
 *     틀마다 주된 색 하나, 같은 씨앗이면 같은 모습, 배열은 64칸을 넘지 않는다
 *   - 도장의 띠: 빈 칸에서는 지금까지의 자리이고, 스테이지가 칸에 쓴 글(음식 골라 먹기의 "콤보!", 달리기의 "쿵!", 깜빡이는
 *     보트의 "지금!")이 있는 줄과 붙지 않으며, 오래전에 한 번 지나간 물건은 막지 않는다. 아래 한계를 지킨다.
 *     플래핑 플라이(날개 단 사람)의 맞음에는 도장을 찍지 않는다(스테이지가 몸 옆에 "쿵!"을 쓴다). 다른 판의 맞음은 찍는다
 *   - 의성어: 한 번에 하나, 뇌 칸 이름표의 말과 겹치지 않는다. 도장의 띠와 부활 안내의 줄을 피해 아래로(없으면 위로) 간다
 *   - 자국: 가만히 있는 바닥에만 찍고, 칸마다 10개까지, 바탕 색이 그대로인 곳에만 그린다 */
#include "ui/fx_pane.h"
#include "ui/fx_parts.h"
#include "stage.h"
#include "t.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static fxp_obs_t ob(int tick, int score, int rival)
{
    return (fxp_obs_t){ .tick = tick, .score = score, .rival = rival, .state = STAGE_PLAYING };
}

#define EV_IS(expr, k, t, g, w) do { fxp_event_t ev_ = (expr); T_EQ_INT(ev_.kind, k); T_EQ_INT(ev_.tier, t); T_EQ_INT(ev_.good, g); T_EQ_INT(ev_.word, w); } while (0)

static void classify_me(void)
{
    fxp_track_t t;
    fxp_track_reset(&t);
    fxp_obs_t o = ob(0, 0, 0);
    fxp_event_t e = fxp_classify(&t, FXP_ME, &o);
    T_EQ_INT(e.kind, FXP_NONE);                          /* 처음 본 틱은 기준만 */
    o = ob(1, 3, 0); o.judge = JUDGE_GOOD;
    e = fxp_classify(&t, FXP_ME, &o);
    EV_IS(e, FXP_GAIN, 1, 1, FXP_W_GOOD);
    e = fxp_classify(&t, FXP_ME, &o);                    /* 같은 틱을 다시 */
    T_EQ_INT(e.kind, FXP_NONE);
    o = ob(2, 4, 0);                                     /* 판정이 나오지 않은 득점은 사건이 아니다 */
    T_EQ_INT(fxp_classify(&t, FXP_ME, &o).kind, FXP_NONE);
    o = ob(3, 6, 5); o.judge = JUDGE_CLOSE;
    EV_IS(fxp_classify(&t, FXP_ME, &o), FXP_GAIN, 2, 1, FXP_W_CLOSE);
    o = ob(4, 20, 5); o.judge = JUDGE_PERFECT;
    EV_IS(fxp_classify(&t, FXP_ME, &o), FXP_GAIN, 3, 1, FXP_W_PERFECT);
    o = ob(5, 19, 5);                                    /* 조금 잃었다 */
    EV_IS(fxp_classify(&t, FXP_ME, &o), FXP_LOSS, 1, 0, FXP_W_OOPS);
    o = ob(6, 13, 5);                                    /* 크게 잃었다 */
    EV_IS(fxp_classify(&t, FXP_ME, &o), FXP_HIT, 2, 0, FXP_W_OUCH);
    o = ob(7, 13, 5); o.flash = -1;                      /* 점수는 그대로인데 칸이 나쁜 색으로 번쩍였다(부딪힘) */
    EV_IS(fxp_classify(&t, FXP_ME, &o), FXP_HIT, 2, 0, FXP_W_OUCH);
    o = ob(8, 13, 5); o.flash = -1;                      /* 번쩍임이 이어지는 틱은 새 사건이 아니다 */
    T_EQ_INT(fxp_classify(&t, FXP_ME, &o).kind, FXP_NONE);
    o = ob(9, 13, 5); o.flash = 1;                       /* 좋은 색의 번쩍임만으로는 사건이 아니다(득점은 판정으로 본다) */
    T_EQ_INT(fxp_classify(&t, FXP_ME, &o).kind, FXP_NONE);
    o = ob(10, 10, 5); o.state = STAGE_DOWN; o.flash = -1;   /* 같은 틱에 잃고 탈락했다: 탈락이 이긴다 */
    EV_IS(fxp_classify(&t, FXP_ME, &o), FXP_DOWN, 3, 0, FXP_W_DOWN);
    o = ob(11, 10, 5); o.state = STAGE_DOWN;
    T_EQ_INT(fxp_classify(&t, FXP_ME, &o).kind, FXP_NONE);
    o = ob(12, 5, 5);                                    /* 되살아나며 벌점을 냈다: 부활이다 */
    EV_IS(fxp_classify(&t, FXP_ME, &o), FXP_REVIVE, 2, 1, FXP_W_REVIVE);
    o = ob(13, 5, 5); o.state = STAGE_DONE;              /* 끝까지 갔다: 사건이 아니다 */
    T_EQ_INT(fxp_classify(&t, FXP_ME, &o).kind, FXP_NONE);
    o = ob(2, 0, 0);                                     /* 틱이 되돌아갔다: 새 판, 기준만 */
    T_EQ_INT(fxp_classify(&t, FXP_ME, &o).kind, FXP_NONE);
    o = ob(3, 1, 0); o.judge = JUDGE_GOOD;
    EV_IS(fxp_classify(&t, FXP_ME, &o), FXP_GAIN, 1, 1, FXP_W_GOOD);

    /* 점수가 매 틱 오르는 판(달리기, 노 젓기): 득점은 사건이 아니다(판정 한 마디가 PERFECT여도. 피버가 이어질 뿐이다) */
    fxp_track_reset(&t);
    int s = 0;
    for (int k = 0; k < 12; k++) { o = ob(k, s++, 0); fxp_classify(&t, FXP_ME, &o); }
    T_CHECK(fxp_continuous(t.rise));
    o = ob(12, s++, 0); o.judge = JUDGE_GOOD;
    T_EQ_INT(fxp_classify(&t, FXP_ME, &o).kind, FXP_NONE);
    o = ob(13, s++, 0); o.judge = JUDGE_CLOSE;
    T_EQ_INT(fxp_classify(&t, FXP_ME, &o).kind, FXP_NONE);
    o = ob(14, s++, 0); o.judge = JUDGE_PERFECT;
    T_EQ_INT(fxp_classify(&t, FXP_ME, &o).kind, FXP_NONE);
    /* 점수가 매 틱 조금씩 내려가는 판(거리가 줄어드는 것): 작은 실점도 사건이 아니다. 큰 실점은 맞음이다 */
    fxp_track_reset(&t);
    s = 100;
    for (int k = 0; k < 12; k++) { o = ob(k, s--, 0); fxp_classify(&t, FXP_ME, &o); }
    o = ob(12, s--, 0);
    T_EQ_INT(fxp_classify(&t, FXP_ME, &o).kind, FXP_NONE);
    o = ob(13, s - 10, 0);
    T_EQ_INT(fxp_classify(&t, FXP_ME, &o).kind, FXP_HIT);
    T_CHECK(!fxp_continuous(0x0u));
    T_CHECK(!fxp_continuous(0x0Fu));                     /* 최근 10틱에 4번 */
    T_CHECK(fxp_continuous(0x1Fu));
    T_CHECK(!fxp_continuous(0x1Fu << 10));               /* 오래전 일 */
    /* 32틱 안에 여섯 번 넘게 조금씩 오르면 꾸준한 득점이다(달리기에서 피버가 이어져 PERFECT가 되풀이되는 것) */
    T_CHECK(fxp_steady(0x41041041u, 1));
    T_CHECK(!fxp_steady(0x41041041u, 5));                /* 큰 득점은 사건이다 */
    T_CHECK(!fxp_steady(0x1Fu, 1));
    fxp_track_reset(&t);
    for (int k = 0; k <= 48; k++) {                      /* 4틱마다 1점(달리기): 판정이 나와도 넘긴다 */
        o = ob(k, k / 4, 0);
        if (k % 4 == 0 && k >= 40) { o.judge = JUDGE_PERFECT; T_EQ_INT(fxp_classify(&t, FXP_ME, &o).kind, FXP_NONE); }
        else fxp_classify(&t, FXP_ME, &o);
    }
    for (int w = FXP_W_GOOD; w < FXP_WORDS; w++) T_CHECK(fxp_word_text(w)[0] != '\0');
}

static void classify_fly(void)
{
    fxp_track_t t;
    fxp_track_reset(&t);
    fxp_obs_t o = ob(0, 0, 20);
    T_EQ_INT(fxp_classify(&t, FXP_FLY, &o).kind, FXP_NONE);
    o = ob(1, 2, 20);                                    /* 초파리의 평범한 득점은 사건이 아니다(상대의 일상이다) */
    T_EQ_INT(fxp_classify(&t, FXP_FLY, &o).kind, FXP_NONE);
    o = ob(10, 4, 20);                                   /* 24틱 안의 득점은 판정하지 않는다 */
    T_EQ_INT(fxp_classify(&t, FXP_FLY, &o).kind, FXP_NONE);
    o = ob(30, 6, 7);                                    /* 나와 붙어 있다 */
    EV_IS(fxp_classify(&t, FXP_FLY, &o), FXP_GAIN, 2, 1, FXP_W_CLOSE);
    o = ob(60, 60, 20);                                  /* 평균보다 크게 */
    EV_IS(fxp_classify(&t, FXP_FLY, &o), FXP_GAIN, 3, 1, FXP_W_PERFECT);
    o = ob(61, 60, 20); o.hurt = 1;                      /* 맞은 모습이 됐다 */
    EV_IS(fxp_classify(&t, FXP_FLY, &o), FXP_HIT, 2, 0, FXP_W_OUCH);
    o = ob(62, 60, 20); o.hurt = 1;
    T_EQ_INT(fxp_classify(&t, FXP_FLY, &o).kind, FXP_NONE);
    o = ob(63, 60, 20);
    fxp_classify(&t, FXP_FLY, &o);
    o = ob(66, 60, 20); o.hurt = 1;                      /* 곧바로 또: 같은 실수로 본다 */
    T_EQ_INT(fxp_classify(&t, FXP_FLY, &o).kind, FXP_NONE);
    o = ob(70, 60, 20);
    fxp_classify(&t, FXP_FLY, &o);
    o = ob(90, 60, 20); o.hurt = 1;
    T_EQ_INT(fxp_classify(&t, FXP_FLY, &o).kind, FXP_HIT);
    o = ob(91, 58, 20); o.hurt = 1;                      /* 초파리의 실점은 맞은 모습으로 본다(점수만 내려간 것은 넘긴다) */
    T_EQ_INT(fxp_classify(&t, FXP_FLY, &o).kind, FXP_NONE);
}

static void hold_and_shake(void)
{
    T_EQ_INT(fxp_hold_ticks(FXP_GAIN, 1, 2), 1);
    T_EQ_INT(fxp_hold_ticks(FXP_GAIN, 2, 2), 1);
    T_EQ_INT(fxp_hold_ticks(FXP_GAIN, 3, 2), 2);
    T_EQ_INT(fxp_hold_ticks(FXP_REVIVE, 2, 2), 1);
    T_EQ_INT(fxp_hold_ticks(FXP_LOSS, 1, 2), 1);
    T_EQ_INT(fxp_hold_ticks(FXP_HIT, 2, 2), 3);
    T_EQ_INT(fxp_hold_ticks(FXP_DOWN, 3, 2), 5);
    T_EQ_INT(fxp_hold_ticks(FXP_DOWN, 3, 3), 5);
    T_EQ_INT(fxp_hold_ticks(FXP_DOWN, 3, 4), 4);         /* 4명은 0.862배 */
    for (int k = FXP_GAIN; k <= FXP_DOWN; k++)
        for (int n = 1; n <= 8; n++) {
            int h = fxp_hold_ticks(k, 3, n);
            T_CHECK(h >= 1 && h <= 5);
            T_CHECK(n == 1 || h <= fxp_hold_ticks(k, 3, n - 1));   /* 많을수록 길어지지 않는다 */
        }
    const fxp_event_t bad[] = { { FXP_LOSS, 1, 0, FXP_W_OOPS }, { FXP_HIT, 2, 0, FXP_W_OUCH }, { FXP_DOWN, 3, 0, FXP_W_DOWN } };
    for (int i = 0; i < 3; i++)
        for (int air = 0; air < 2; air++) {
            int hold = fxp_hold_ticks(bad[i].kind, bad[i].tier, 2), prev = 99, psign = 0;
            for (int a = 0; a < hold + 3; a++) {
                int dx = 9, dy = 9;
                fxp_shake(&bad[i], hold, a, air, &dx, &dy);
                int m = abs(dx) + abs(dy), sign = dx + dy > 0 ? 1 : (dx + dy < 0 ? -1 : 0);
                T_CHECK(m <= 2);
                T_CHECK(m <= prev);                      /* 잦아든다 */
                if (air) T_EQ_INT(dx, 0); else T_EQ_INT(dy, 0);
                if (a >= hold) T_EQ_INT(m, 0);
                if (sign && psign) T_CHECK(sign != psign);   /* 번갈아 */
                if (a == 0) T_CHECK(m >= 1);             /* 첫 틱은 보인다 */
                if (sign) psign = sign;
                prev = m;
            }
        }
    fxp_event_t good = { FXP_GAIN, 3, 1, FXP_W_PERFECT };
    for (int a = 0; a < 4; a++) {
        int dx = 9, dy = 9;
        fxp_shake(&good, 2, a, 0, &dx, &dy);
        T_EQ_INT(dx, 0); T_EQ_INT(dy, 0);
    }
    int dx, dy;
    fxp_shake(&bad[2], 5, 0, 0, &dx, &dy);
    T_EQ_INT(abs(dx), 2);                                /* 탈락은 2칸에서 시작 */
}

static void stamps(void)
{
    for (int tier = 1; tier <= 3; tier++) {
        T_CHECK(fxp_stamp_life(tier, 1) > fxp_stamp_life(tier, 0));   /* 나쁜 일은 짧게 */
        if (tier > 1) T_CHECK(fxp_stamp_life(tier, 1) > fxp_stamp_life(tier - 1, 1));
        for (int good = 0; good < 2; good++) {
            int life = fxp_stamp_life(tier, good), pdy = 0;
            T_CHECK(life >= 6 && life <= 14);
            for (int a = 0; a < life + 3; a++) {
                fxp_look_t l = fxp_stamp_look(tier, good, a);
                T_EQ_INT(l.visible, a < life);           /* 한 번 뜨고 한 번 사라진다(깜빡이지 않는다) */
                T_EQ_INT(l.pop, a == 0);
                if (!l.visible) continue;
                if (good) T_CHECK(l.dy <= pdy); else T_CHECK(l.dy >= pdy);
                T_CHECK(abs(l.dy) <= 6);
                T_EQ_INT(l.fade, a >= life - 3);
                pdy = l.dy;
            }
            T_CHECK(fxp_stamp_look(tier, good, life - 1).dy != 0);   /* 움직인다 */
        }
    }
}

/* 사건이 매 틱 와도 깜빡임과 멈춤이 한도를 넘지 않는다 */
static void director(void)
{
    const fxp_event_t hit = { FXP_HIT, 2, 0, FXP_W_OUCH }, down = { FXP_DOWN, 3, 0, FXP_W_DOWN }, gain = { FXP_GAIN, 1, 1, FXP_W_GOOD },
                      loss = { FXP_LOSS, 1, 0, FXP_W_OOPS };
    const fxp_event_t *kinds[] = { &hit, &down, &gain, &loss };
    for (int k = 0; k < 4; k++)
        for (int n = 2; n <= 4; n++) {
            fxp_dir_t d;
            fxp_dir_reset(&d);
            int sil[400] = { 0 }, frozen = 0, streak = 0, max_streak = 0;
            for (int t = 0; t < 400; t++) {
                if (fxp_direct(&d, t, kinds[k], n) && d.sil) sil[t] = 1;
                int f = fxp_frozen(&d, t);
                frozen += f;
                streak = f ? streak + 1 : 0;
                if (streak > max_streak) max_streak = streak;
            }
            for (int t = 0; t + 20 <= 400; t++) {
                int c = 0;
                for (int q = t; q < t + 20; q++) c += sil[q];
                T_CHECK(c <= 3);
            }
            T_CHECK(frozen * 2 <= 400);
            T_CHECK(max_streak <= 4);
        }
    /* 진행 중인 큰 연출을 작은 사건이 밀어내지 않는다. 끝나면 받는다 */
    fxp_dir_t d;
    fxp_dir_reset(&d);
    T_CHECK(fxp_direct(&d, 100, &down, 2));
    T_CHECK(d.sil);
    T_EQ_INT(d.hold, 5);
    T_CHECK(!fxp_frozen(&d, 100));                       /* 사건 틱은 그 틱의 그림 그대로 */
    T_CHECK(fxp_frozen(&d, 101) && fxp_frozen(&d, 104));
    T_CHECK(!fxp_frozen(&d, 105));
    T_CHECK(!fxp_direct(&d, 102, &loss, 2));
    T_EQ_INT(d.ev.kind, FXP_DOWN);
    T_CHECK(fxp_direct(&d, 100 + fxp_stamp_life(3, 0), &loss, 2));
    T_EQ_INT(d.ev.kind, FXP_LOSS);
    /* 같은 세기는 새것으로 바꾸되, 멈춤은 쉬는 틱이 지나야 다시 건다 */
    fxp_dir_reset(&d);
    T_CHECK(fxp_direct(&d, 10, &hit, 2));
    T_EQ_INT(d.hold, 3);
    T_CHECK(fxp_direct(&d, 14, &hit, 2));
    T_EQ_INT(d.hold, 1);
    T_CHECK(fxp_direct(&d, 10 + 3 + FXP_HOLD_GAP, &hit, 2));
    T_EQ_INT(d.hold, 3);
}

static void symbols(void)
{
    fxp_sym_t s;
    fxp_sym_reset(&s);
    fxp_sym_in_t in = { .tick = 0, .ticks_left = 399, .me = 0, .fly = 0 };
    T_EQ_INT(fxp_symbol(&s, &in), FXP_SYM_NONE);
    for (int t = 1; t < 40; t++) {                       /* 평소의 득점에는 뜨지 않는다 */
        in = (fxp_sym_in_t){ .tick = t, .ticks_left = 399 - t, .me = t, .fly = t / 2 };
        T_EQ_INT(fxp_symbol(&s, &in), FXP_SYM_NONE);
    }
    in = (fxp_sym_in_t){ .tick = 40, .ticks_left = 359, .me = 25, .fly = 21, .flip = 1 };
    T_EQ_INT(fxp_symbol(&s, &in), FXP_SYM_BANG);         /* 내가 앞질렀다: 깜짝 */
    in.tick = 41; in.ticks_left = 358;
    T_EQ_INT(fxp_symbol(&s, &in), FXP_SYM_NONE);         /* 같은 역전이 이어지는 틱 */
    in = (fxp_sym_in_t){ .tick = 50, .ticks_left = 349, .me = 25, .fly = 21, .fly_hurt = 1 };
    T_EQ_INT(fxp_symbol(&s, &in), FXP_SYM_NONE);         /* 앞의 기호에서 30틱이 안 됐다 */
    in = (fxp_sym_in_t){ .tick = 80, .ticks_left = 319, .me = 10, .fly = 30, .fly_hurt = 1 };
    T_EQ_INT(fxp_symbol(&s, &in), FXP_SYM_ANGER);        /* 실수가 잇따랐다(50틱 전에도): 화남 */
    fxp_sym_reset(&s);
    in = (fxp_sym_in_t){ .tick = 0, .ticks_left = 399, .me = 10, .fly = 30 };
    fxp_symbol(&s, &in);
    in = (fxp_sym_in_t){ .tick = 5, .ticks_left = 394, .me = 10, .fly = 30, .fly_hurt = 1 };
    T_EQ_INT(fxp_symbol(&s, &in), FXP_SYM_STARS);        /* 앞서다가 처음 맞았다: 어지러움 */
    fxp_sym_reset(&s);
    in = (fxp_sym_in_t){ .tick = 0, .ticks_left = 399, .me = 30, .fly = 10 };
    fxp_symbol(&s, &in);
    in = (fxp_sym_in_t){ .tick = 5, .ticks_left = 394, .me = 30, .fly = 10, .fly_hurt = 1 };
    T_EQ_INT(fxp_symbol(&s, &in), FXP_SYM_ANGER);        /* 뒤처지는데 맞았다: 화남 */
    /* 막판(남은 10초, 3초): 초파리가 뒤처지거나 붙어 있으면 땀 */
    fxp_sym_reset(&s);
    in = (fxp_sym_in_t){ .tick = 198, .ticks_left = 201, .me = 30, .fly = 29 };
    T_EQ_INT(fxp_symbol(&s, &in), FXP_SYM_NONE);
    in.tick = 199; in.ticks_left = 200;
    T_EQ_INT(fxp_symbol(&s, &in), FXP_SYM_SWEAT);
    in.tick = 339; in.ticks_left = 60;
    T_EQ_INT(fxp_symbol(&s, &in), FXP_SYM_SWEAT);
    fxp_sym_reset(&s);
    in = (fxp_sym_in_t){ .tick = 198, .ticks_left = 201, .me = 5, .fly = 40 };
    fxp_symbol(&s, &in);
    in.tick = 199; in.ticks_left = 200;
    T_EQ_INT(fxp_symbol(&s, &in), FXP_SYM_NONE);         /* 크게 앞선 초파리는 땀 흘리지 않는다 */
    /* 틱이 되돌아가면 새 판 */
    in = (fxp_sym_in_t){ .tick = 3, .ticks_left = 396, .me = 9, .fly = 0, .flip = 1 };
    T_EQ_INT(fxp_symbol(&s, &in), FXP_SYM_NONE);         /* 새 판의 첫 틱은 기준만 */
}

static canvas_t *scene(void)
{
    canvas_t *c = canvas_new(PANE_W, PANE_H);
    ui_clear(c, C_BG);
    ui_rect(c, 0, PANE_H - 14, PANE_W, 2, C_GRAY2);      /* 바닥 */
    ui_rect(c, 0, PANE_H - 12, PANE_W, 12, C_GRAY1);
    ui_rect(c, 60, 20, 20, 6, C_GRAY3);                  /* 기둥 하나 */
    return c;
}

static int same(const canvas_t *a, const canvas_t *b)
{
    int n = 0;
    for (int i = 0; i < PANE_W * PANE_H; i++) n += a->px[i] == b->px[i];
    return n;
}

static void flash(void)
{
    canvas_t *c = scene(), *o = scene();
    ui_sprite(c, ui_sprite_load("person"), 30, PANE_H - 14 - 22, 0);
    ui_sprite(o, ui_sprite_load("person"), 30, PANE_H - 14 - 22, 0);
    color_t col = 0;
    int par = -1;
    T_CHECK(!fxp_flash_find(o, &col, &par));
    const color_t cols[] = { C_BAD, C_GOOD, C_PURPLE };
    for (int k = 0; k < 3; k++) {
        memcpy(c->px, o->px, PANE_W * PANE_H);
        fx_reset();
        fx_flash(0, cols[k], 50);
        fx_apply(0, c);
        T_CHECK(fxp_flash_find(c, &col, &par));
        T_EQ_INT(col, cols[k]);
        fxp_deflash(c, col, par, NULL);
        T_CHECK(same(c, o) >= PANE_W * PANE_H * 97 / 100);
        T_CHECK(!fxp_flash_find(c, &col, &par));
    }
    /* 번쩍임과 흔들림이 같은 틱에 와도 */
    memcpy(c->px, o->px, PANE_W * PANE_H);
    fx_reset();
    fx_flash(0, C_BAD, 80);
    fx_shake(0, 2, 150);
    fx_apply(0, c);
    T_CHECK(fxp_flash_find(c, &col, &par));
    T_EQ_INT(col, C_BAD);
    /* 거의 빈 칸(바탕이 90% 넘게): 덮이지 않은 쪽의 바탕색을 번쩍임으로 잘못 보지 않는다 */
    canvas_t *e = canvas_new(PANE_W, PANE_H), *eo = canvas_new(PANE_W, PANE_H);
    ui_clear(e, C_BG);
    ui_rect(e, 0, PANE_H - 4, PANE_W, 4, C_GRAY2);
    ui_sprite(e, ui_sprite_load("person"), 40, PANE_H - 26, 0);
    memcpy(eo->px, e->px, PANE_W * PANE_H);
    fx_reset();
    fx_flash(0, C_BAD, 50);
    fx_apply(0, e);
    T_CHECK(fxp_flash_find(e, &col, &par));
    T_EQ_INT(col, C_BAD);
    fxp_deflash(e, col, par, NULL);
    T_CHECK(same(e, eo) >= PANE_W * PANE_H * 97 / 100);
    canvas_free(e);
    canvas_free(eo);
    /* 앞 틱의 그림이 있으면 가만히 있는 곳(가는 글자 획)은 그대로 되돌린다 */
    canvas_t *g = scene(), *go = scene();
    ui_text(go, 4, 2, "PASS 12", C_GRAY3);
    memcpy(g->px, go->px, PANE_W * PANE_H);
    fx_reset();
    fx_flash(0, C_BAD, 50);
    fx_apply(0, g);
    T_CHECK(fxp_flash_find(g, &col, &par));
    fxp_deflash(g, col, par, go);
    T_EQ_INT(same(g, go), PANE_W * PANE_H);
    /* 스테이지가 같은 틱에 칸을 흔들었어도(가로로 밀림) 앞 틱의 그림을 밀어 맞춰 되돌린다 */
    canvas_t *want = scene();
    memcpy(want->px, go->px, PANE_W * PANE_H);
    fx_reset();
    fx_shake(0, 2, 150);
    fx_apply(0, want);
    memcpy(g->px, go->px, PANE_W * PANE_H);
    fx_reset();
    fx_shake(0, 2, 150);
    fx_flash(0, C_BAD, 50);
    fx_apply(0, g);
    T_CHECK(fxp_flash_find(g, &col, &par));
    fxp_deflash(g, col, par, go);
    T_CHECK(same(g, want) >= PANE_W * PANE_H * 99 / 100);
    int text_bad = 0;                                    /* 가는 글자 획이 있는 곳은 한 칸도 틀리지 않는다 */
    for (int y = 0; y < 14; y++)
        for (int x = 4; x < 70; x++) text_bad += g->px[y * PANE_W + x] != want->px[y * PANE_W + x];
    T_EQ_INT(text_bad, 0);
    /* 세상이 흘러가는 판(플래핑 플라이의 기둥): 기둥은 앞 틱보다 왼쪽으로 갔고 칸 전체는 흔들렸다. 가만히 있는 글자는
     * 그래도 한 칸도 틀리지 않는다 */
    canvas_t *moved = scene();
    memcpy(go->px, moved->px, PANE_W * PANE_H);
    ui_text(go, 4, 2, "PASS 12", C_GRAY3);
    for (int k = 0; k < 4; k++) ui_rect(go, 14 + k * 22, 30, 8, 60, C_GREEN);
    memcpy(moved->px, go->px, PANE_W * PANE_H);
    ui_rect(moved, 0, 30, PANE_W, 60, C_BG);
    for (int k = 0; k < 4; k++) ui_rect(moved, 11 + k * 22, 30, 8, 60, C_GREEN);   /* 3칸 흘러갔다 */
    memcpy(want->px, moved->px, PANE_W * PANE_H);
    fx_reset();
    fx_shake(0, 2, 150);
    fx_apply(0, want);
    memcpy(g->px, moved->px, PANE_W * PANE_H);
    fx_reset();
    fx_shake(0, 2, 150);
    fx_flash(0, C_BAD, 50);
    fx_apply(0, g);
    T_CHECK(fxp_flash_find(g, &col, &par));
    fxp_deflash(g, col, par, go);
    text_bad = 0;
    for (int y = 0; y < 14; y++)
        for (int x = 4; x < 70; x++) text_bad += g->px[y * PANE_W + x] != want->px[y * PANE_W + x];
    T_EQ_INT(text_bad, 0);
    canvas_free(moved);
    fx_reset();
    canvas_free(want);
    canvas_free(g);
    canvas_free(go);
    /* 칸의 절반을 한 색으로 칠한 그림은 번쩍임이 아니다 */
    memcpy(c->px, o->px, PANE_W * PANE_H);
    ui_rect(c, 0, 0, PANE_W, PANE_H / 2 + 4, C_BAD);
    T_CHECK(!fxp_flash_find(c, &col, &par));
    fx_reset();
    canvas_free(c);
    canvas_free(o);
}

static void find_person(void)
{
    sprite_id_t person = ui_sprite_load("person");
    T_CHECK(person != SPR_MISSING);
    canvas_t *c = scene();
    fxp_target_t t;
    T_CHECK(!fxp_find_person(c, -1, &t));
    T_CHECK(!t.found);
    static const int pos[][2] = { { 3, 72 }, { 40, 72 }, { 80, 50 }, { 20, 10 }, { 0, 0 } };
    int miss = 0;
    for (int f = 0; f < ui_sprite_frames(person); f++)
        for (size_t k = 0; k < sizeof pos / sizeof pos[0]; k++) {
            canvas_t *d = scene();
            ui_sprite(d, person, pos[k][0], pos[k][1], f);
            if (!fxp_find_person(d, -1, &t) || t.x != pos[k][0] || t.y != pos[k][1] || t.air) miss++;
            canvas_free(d);
        }
    T_EQ_INT(miss, 0);
    /* 스테이지가 칸을 번쩍인 틱: 되돌린 뒤에 찾는다 */
    canvas_t *d = scene();
    ui_sprite(d, person, 40, 72, 3);
    fx_reset();
    fx_flash(0, C_BAD, 50);
    fx_apply(0, d);
    color_t col;
    int par;
    T_CHECK(fxp_flash_find(d, &col, &par));
    fxp_deflash(d, col, par, NULL);
    T_CHECK(fxp_find_person(d, -1, &t));
    T_EQ_INT(t.x, 40); T_EQ_INT(t.y, 72);
    fx_reset();
    canvas_free(d);
    /* 초파리만 있는 칸에서는 찾지 않는다 */
    d = scene();
    ui_sprite(d, SPR_FLY_IDLE, 40, 60, 0);
    T_CHECK(!fxp_find_person(d, -1, &t));
    canvas_free(d);
    /* 날개 단 사람(플래핑 플라이): 공중이다 */
    ui_set_stage_dir("stages/flap");
    sprite_id_t wing = ui_sprite_load("person_wing");
    ui_set_stage_dir(NULL);
    T_CHECK(wing != SPR_MISSING);
    for (int f = 0; f < ui_sprite_frames(wing); f++) {
        d = scene();
        ui_sprite(d, wing, 18, 33 + f * 7, f);
        T_CHECK(fxp_find_person(d, -1, &t));
        T_EQ_INT(t.x, 18); T_EQ_INT(t.y, 33 + f * 7);
        T_CHECK(t.air);
        canvas_free(d);
        d = scene();
        ui_sprite(d, wing, 18, 60, f);
        fx_reset();
        fx_flash(0, C_BAD, 80);
        fx_apply(0, d);
        T_CHECK(fxp_flash_find(d, &col, &par));
        fxp_deflash(d, col, par, NULL);
        T_CHECK(fxp_find_person(d, -1, &t));
        T_EQ_INT(t.x, 18); T_EQ_INT(t.y, 60);
        fx_reset();
        canvas_free(d);
    }
    /* 부딪힌 틱의 그대로(번쩍임, 흔들림, 충격파가 함께): 덮이지 않은 쪽 칸만 맞춰 찾는다 */
    for (int f = 0; f < ui_sprite_frames(wing); f++) {
        d = scene();
        ui_sprite(d, wing, 18, 60, f);
        fx_reset();
        fx_shake(0, 2, 200);
        fx_flash(0, C_BAD, 80);
        fx_shockwave(0, 26, 66);
        fx_apply(0, d);
        T_CHECK(fxp_flash_find(d, &col, &par));
        T_CHECK(fxp_find_person(d, par, &t));
        T_CHECK(abs(t.x - 18) <= 2 && t.y == 60 && t.air);
        fx_reset();
        canvas_free(d);
    }
    /* 초파리도: 맞은 모습에 번쩍임 */
    d = scene();
    ui_sprite(d, SPR_FLY_HIT, 40, 50, 0);
    fx_reset();
    fx_flash(PANE_FLY, C_BAD, 80);
    fx_apply(PANE_FLY, d);
    T_CHECK(fxp_flash_find(d, &col, &par));
    T_CHECK(fxp_find_fly(d, par, &t));
    T_CHECK(t.x == 40 && t.y == 50 && t.hurt);
    fx_reset();
    canvas_free(d);
    canvas_free(c);
}

static void find_fly(void)
{
    static const sprite_id_t ids[] = { SPR_FLY_IDLE, SPR_FLY_EAT, SPR_FLY_JUMP, SPR_FLY_HIT };
    fxp_target_t t;
    for (int i = 0; i < 4; i++)
        for (int x = 4; x < PANE_W - 20; x += 23) {
            canvas_t *c = scene();
            ui_sprite(c, ids[i], x, 50, 0);
            T_CHECK(fxp_find_fly(c, -1, &t));
            T_EQ_INT(t.x, x); T_EQ_INT(t.y, 50);
            T_EQ_INT(t.hurt, ids[i] == SPR_FLY_HIT);
            T_EQ_INT(t.air, ids[i] == SPR_FLY_JUMP);
            T_EQ_INT(t.eat, ids[i] == SPR_FLY_EAT);
            canvas_free(c);
        }
    canvas_t *c = scene();
    ui_sprite(c, ui_sprite_load("person"), 40, 72, 0);
    T_CHECK(!fxp_find_fly(c, -1, &t));
    T_CHECK(!fxp_find_fly(NULL, -1, &t));
    canvas_free(c);
}

static float lum(rgb_t c) { return 0.2126f * (float)c.r + 0.7152f * (float)c.g + 0.0722f * (float)c.b; }

static void particles(void)
{
    for (int k = 0; k < FXQ_PRESETS; k++) {
        T_CHECK(fxq_count(k, 3) > 0);
        T_CHECK(fxq_count(k, 1) <= fxq_count(k, 2) && fxq_count(k, 2) <= fxq_count(k, 3));
        for (int tier = 1; tier <= 3; tier++) {
            int life = fxq_life(k, tier);
            T_CHECK(life == 0 || (life >= 3 && life <= FXQ_MAX_LIFE));
        }
    }
    T_CHECK(fxq_count(FXQ_SPARK, 1) < fxq_count(FXQ_SPARK, 3));
    T_CHECK(fxq_count(FXQ_POP, 1) < fxq_count(FXQ_POP, 3));
    for (int k = 0; k < FXQ_PRESETS; k++)
        for (int tier = 1; tier <= 3; tier++) {
            int n0 = fxq_count(k, tier), life = fxq_life(k, tier);
            if (!n0) continue;
            fxq_reset();
            int n = fxq_emit(k, tier, 0, 40.0f, 60.0f, 100, 7u);
            T_EQ_INT(n, n0);
            T_EQ_INT(fxq_alive(100), n);
            T_EQ_INT(fxq_alive(100 + life), 0);
            float best_l = -1.0f;
            int best_s = -1, at_l = -1, at_s = -1;
            for (int a = 0; a < life; a++) {
                int same_col = 0, alive = 0;
                rgb_t first = { 0, 0, 0 };
                for (int i = 0; i < FXQ_POOL; i++) {
                    int x, y, w, h;
                    rgb_t c;
                    if (!fxq_look(i, 100 + a, &x, &y, &w, &h, &c)) continue;
                    if (a > 0) T_CHECK(!(c.r == 255 && c.g == 255 && c.b == 255));   /* 순수한 흰색은 태어난 틱만 */
                    if (alive == 0) first = c;
                    alive++;
                    same_col += c.r == first.r && c.g == first.g && c.b == first.b;
                    if (lum(c) > best_l) { best_l = lum(c); at_l = a; }
                    if (w * h > best_s) { best_s = w * h; at_s = a; }
                }
                if (a == 1 && alive > 0) T_CHECK(same_col * 3 >= alive * 2);   /* 주된 색 하나 */
            }
            int q = life / 4 > 1 ? life / 4 : 1;         /* 가장 밝고 큰 때는 앞 4분의 1 안 */
            T_CHECK(at_l >= 0 && at_l <= q);
            T_CHECK(at_s >= 0 && at_s <= q);
        }
    /* 같은 씨앗이면 같은 모습, 다른 씨앗이면 다르다 */
    int xs[FXQ_POOL], ys[FXQ_POOL];
    fxq_reset();
    fxq_emit(FXQ_SPARK, 3, 0, 40.0f, 60.0f, 10, 11u);
    for (int i = 0; i < FXQ_POOL; i++) { int w, h; rgb_t c; xs[i] = ys[i] = -999; fxq_look(i, 13, &xs[i], &ys[i], &w, &h, &c); }
    fxq_reset();
    fxq_emit(FXQ_SPARK, 3, 0, 40.0f, 60.0f, 10, 11u);
    int diff = 0;
    for (int i = 0; i < FXQ_POOL; i++) { int x = -999, y = -999, w, h; rgb_t c; fxq_look(i, 13, &x, &y, &w, &h, &c); diff += x != xs[i] || y != ys[i]; }
    T_EQ_INT(diff, 0);
    fxq_reset();
    fxq_emit(FXQ_SPARK, 3, 0, 40.0f, 60.0f, 10, 12u);
    diff = 0;
    for (int i = 0; i < FXQ_POOL; i++) { int x = -999, y = -999, w, h; rgb_t c; fxq_look(i, 13, &x, &y, &w, &h, &c); diff += x != xs[i] || y != ys[i]; }
    T_CHECK(diff > 0);
    /* 배열이 차면 오래된 것을 덮는다 */
    fxq_reset();
    for (int k = 0; k < 20; k++) fxq_emit(FXQ_SPARK, 3, k % 2, 40.0f, 60.0f, 50, (uint32_t)k);
    T_CHECK(fxq_alive(50) <= FXQ_POOL);
    T_CHECK(fxq_alive(50) >= FXQ_POOL - fxq_count(FXQ_SPARK, 3));
    for (int i = 0; i < FXQ_POOL; i++) T_CHECK(fxq_pane(i) >= -1 && fxq_pane(i) <= 1);
    fxq_reset();
    T_EQ_INT(fxq_alive(50), 0);
}

static void words(void)
{
    /* 뇌 칸 이름표의 말(core/client.c의 say_text)과 겹치지 않는다 */
    static const char *const tag[] = { "도망!", "냠!", "퉤!", "왼쪽!", "오른쪽!", "가자!", "뒤로!" };
    for (int w = 0; w < FXQ_WORDS; w++) {
        T_CHECK(fxq_word_text(w)[0] != '\0');
        for (size_t k = 0; k < sizeof tag / sizeof tag[0]; k++) T_CHECK(strcmp(fxq_word_text(w), tag[k]) != 0);
        for (int s = FXP_W_GOOD; s < FXP_WORDS; s++) T_CHECK(strcmp(fxq_word_text(w), fxp_word_text(s)) != 0);
    }
    T_CHECK(fxq_word_ok(1, NULL));
    T_CHECK(!fxq_word_ok(1, "도망!"));
    T_CHECK(fxq_word_ok(0, "도망!"));
    T_CHECK(FXQ_WORD_LIFE >= 4 && FXQ_WORD_LIFE <= 6);
    fxq_reset();
    fxq_word(0, 40, 40, FXQ_W_TAK, 10);
    T_EQ_INT(fxq_word_live(10), FXQ_W_TAK);
    fxq_word(1, 40, 40, FXQ_W_KWANG, 11);                /* 한 번에 하나: 새것이 앞의 것을 밀어낸다 */
    T_EQ_INT(fxq_word_live(11), FXQ_W_KWANG);
    T_EQ_INT(fxq_word_live(11 + FXQ_WORD_LIFE - 1), FXQ_W_KWANG);
    T_EQ_INT(fxq_word_live(11 + FXQ_WORD_LIFE), -1);
    fxq_reset();
    T_EQ_INT(fxq_word_live(11), -1);
}

static void decals(void)
{
    fxq_decal_reset();
    canvas_t *c = scene();
    for (int t = 0; t < FXQ_STILL - 1; t++) fxq_still_step(0, c, t);
    T_CHECK(!fxq_decal_add(0, c, 40, PANE_H - 15, FXQ_STILL - 1));   /* 아직 바닥이 가만히 있는지 모른다 */
    fxq_still_step(0, c, FXQ_STILL);
    T_CHECK(fxq_decal_add(0, c, 40, PANE_H - 15, FXQ_STILL));
    T_EQ_INT(fxq_decal_count(0), 1);
    T_EQ_INT(fxq_decal_count(1), 0);
    int on = 0;
    rgb_t col;
    for (int y = 0; y < PANE_H; y++)
        for (int x = 0; x < PANE_W; x++)
            if (fxq_decal_at(0, c, x, y, &col)) {
                on++;
                T_CHECK(y >= PANE_H - 15 && y <= PANE_H - 8 && abs(x - 40) <= 6);
            }
    T_CHECK(on >= 5);
    /* 그 자리를 다른 것이 덮으면 그 칸에는 그리지 않는다 */
    canvas_t *d = scene();
    ui_rect(d, 30, PANE_H - 16, 20, 8, C_CYAN);
    int left = 0;
    for (int y = 0; y < PANE_H; y++)
        for (int x = 0; x < PANE_W; x++) left += fxq_decal_at(0, d, x, y, &col);
    T_EQ_INT(left, 0);
    for (int k = 0; k < 15; k++) fxq_decal_add(0, c, 5 + k * 5, PANE_H - 15, FXQ_STILL + k);
    T_EQ_INT(fxq_decal_count(0), FXQ_DECALS);
    /* 칸 맨 밑의 두 줄짜리 얇은 바닥(파리채 피하기) */
    fxq_decal_reset();
    canvas_t *thin = canvas_new(PANE_W, PANE_H);
    ui_clear(thin, C_BG);
    ui_rect(thin, 0, PANE_H - 2, PANE_W, 2, C_GRAY2);
    for (int t = 0; t <= FXQ_STILL; t++) fxq_still_step(0, thin, t);
    T_CHECK(fxq_decal_add(0, thin, 40, PANE_H - 3, FXQ_STILL));
    canvas_free(thin);
    /* 바닥이 없는 곳(발밑이 계속 바탕색) */
    canvas_t *e = canvas_new(PANE_W, PANE_H);
    ui_clear(e, C_BG);
    for (int t = 0; t <= FXQ_STILL; t++) fxq_still_step(1, e, t);
    T_CHECK(!fxq_decal_add(1, e, 40, 50, FXQ_STILL));
    /* 흘러가는 바닥(틱마다 무늬가 바뀐다) */
    fxq_decal_reset();
    for (int t = 0; t <= FXQ_STILL + 2; t++) {
        ui_rect(e, 0, 80, PANE_W, 6, (t % 2) ? C_BROWN : C_ORANGE);
        fxq_still_step(1, e, t);
    }
    T_CHECK(!fxq_decal_add(1, e, 40, 79, FXQ_STILL + 2));
    fxq_decal_reset();
    T_EQ_INT(fxq_decal_count(0), 0);
    canvas_free(c);
    canvas_free(d);
    canvas_free(e);
}

/* 진행 화면의 한 틱(내 칸만). judge가 0이 아니면 이 틱에 판정 한 마디가 나왔다 */
static void pane_tick(hud_t *h, canvas_t *c, int n_ticks, int ticks_left, int score, int judge)
{
    *h = (hud_t){ .n_ticks = n_ticks, .ticks_left = ticks_left, .round = 1, .my_score = score, .watch = -1 };
    h->juice.on = 1;
    h->juice.tick = n_ticks - 1 - ticks_left;
    h->juice.gain_age = h->juice.loss_age = h->juice.break_age = h->juice.fly_age = h->juice.fever_age = JUICE_NEVER;
    h->juice.judge = judge;
    h->juice.judge_age = judge ? 0 : JUICE_NEVER;
    fx_pane_step(h, c, 0, 1, NULL);
}

static void stamp_band(void)
{
    /* 도장의 높이는 찍힐 때 정하고 사라질 때까지 그대로다: 떠 있는 동안 남은 시간이 3초 밑으로 내려가도 뛰지 않는다.
     * 떠오르는 몫(fxp_stamp_look의 dy)만큼만 움직인다 */
    canvas_t *c = canvas_new(PANE_W, PANE_H);
    T_CHECK(c != NULL);
    if (!c) return;
    ui_clear(c, C_BG);
    hud_t h;
    fx_pane_reset();
    pane_tick(&h, c, 400, 62, 0, 0);                     /* 기준 */
    pane_tick(&h, c, 400, 61, 3, JUDGE_GOOD);            /* 3초 조금 앞에서 "좋아!" */
    int y0 = fx_pane_stamp_y(FXP_ME);
    T_CHECK(y0 >= 0);
    int life = fxp_stamp_life(1, 1);
    for (int a = 1; a < life; a++) {
        pane_tick(&h, c, 400, 61 - a, 3, 0);
        T_EQ_INT(fx_pane_stamp_y(FXP_ME), y0 + fxp_stamp_look(1, 1, a).dy);
    }
    pane_tick(&h, c, 400, 61 - life, 3, 0);
    T_EQ_INT(fx_pane_stamp_y(FXP_ME), -1);               /* 사라졌다 */
    /* 스테이지가 칸 위쪽 띠 바로 밑에 쓰는 한 줄(30째 줄까지. 음식 골라 먹기의 "이제 혼자서!", 보트 탈출의 "좋아요!")과
     * 붙지 않는다: 가장 높이 떠오르는 PERFECT도 윤곽선까지 그 밑이다 */
    pane_tick(&h, c, 400, 301, 6, 0);                    /* 틱이 되돌아갔다: 새 판의 기준 */
    pane_tick(&h, c, 400, 300, 20, JUDGE_PERFECT);
    int top = fx_pane_stamp_y(FXP_ME);
    T_CHECK(top >= 0);
    for (int a = 1; a < fxp_stamp_life(3, 1); a++) {
        pane_tick(&h, c, 400, 300 - a, 20, 0);
        int y = fx_pane_stamp_y(FXP_ME);
        T_CHECK(y >= 0);
        if (y >= 0 && y < top) top = y;
    }
    T_CHECK(top - 1 > 30);
    /* 마지막 3초에 찍힌 도장은 큰 숫자 밑에 찍히고 그 자리에 머문다 */
    pane_tick(&h, c, 400, 41, 20, 0);
    pane_tick(&h, c, 400, 40, 26, JUDGE_GOOD);
    int y1 = fx_pane_stamp_y(FXP_ME);
    T_CHECK(y1 > y0);
    pane_tick(&h, c, 400, 39, 26, 0);
    T_EQ_INT(fx_pane_stamp_y(FXP_ME), y1);
    fx_pane_reset();
    T_EQ_INT(fx_pane_stamp_y(FXP_ME), -1);
    canvas_free(c);
}

/* 도장이 쓰는 줄 [a0, a1]과 [b0, b1]이 겹치거나 한 줄 안으로 붙었나 */
static int touch(int a0, int a1, int b0, int b1) { return a0 <= b1 + 1 && b0 <= a1 + 1; }

/* 스테이지가 칸에 쓴 글(음식 골라 먹기의 "콤보!", 달리기의 "쿵!", 보트의 "지금!")이 있는 줄에는 도장을 찍지 않는다 */
static void free_band(void)
{
    canvas_t *c = canvas_new(PANE_W, PANE_H);
    T_CHECK(c != NULL);
    if (!c) return;
    uint32_t hist[PANE_H];
    int y0, y1;
    /* 빈 칸: 지금까지의 자리(38째 줄, 초파리 칸은 24째 줄) */
    ui_clear(c, C_BG);
    memset(hist, 0, sizeof hist);
    fxp_rows_note(hist, c);
    T_EQ_INT(fxp_band_pick(hist, FXP_ME, 1, 0), 38);
    T_EQ_INT(fxp_band_pick(hist, FXP_ME, 0, 0), 38);
    T_EQ_INT(fxp_band_pick(hist, FXP_FLY, 1, 0), 24);
    /* 글 한 줄은 바쁜 줄이고 빈 줄은 아니다 */
    ui_text(c, 30, 24, "쿵! 붙었다", C_BAD);
    T_CHECK(fxp_row_busy(c, 30) >= FXP_BUSY_EDGES);
    T_CHECK(fxp_row_busy(c, 60) < FXP_BUSY_EDGES);
    /* 달리기: 칸 위 띠 밑의 "쿵!"(24~36째 줄)과 붙지 않는다(나쁜 일은 아래로 처진다) */
    memset(hist, 0, sizeof hist);
    fxp_rows_note(hist, c);
    for (int good = 0; good < 2; good++) {
        int b = fxp_band_pick(hist, FXP_ME, good, 0);
        fxp_band_rows(b, good, &y0, &y1);
        T_CHECK(!touch(y0, y1, 24, 24 + UI_KFONT_H));
        T_CHECK(y0 >= 0 && y1 < PANE_H);
    }
    /* 음식 골라 먹기: 탑 꼭대기의 "콤보!"가 지금 자리(38째 줄 근처)에 있으면 다른 띠로 */
    ui_clear(c, C_BG);
    ui_text(c, 34, 40, "콤보!", C_YELLOW);
    memset(hist, 0, sizeof hist);
    fxp_rows_note(hist, c);
    int b = fxp_band_pick(hist, FXP_ME, 1, 0);
    fxp_band_rows(b, 1, &y0, &y1);
    T_CHECK(!touch(y0, y1, 40, 40 + UI_KFONT_H));
    /* 보트: 깜빡이는 "지금!"은 지금 틱에 꺼져 있어도 최근에 자주 보였으면 피한다 */
    canvas_t *off = canvas_new(PANE_W, PANE_H);
    T_CHECK(off != NULL);
    if (off) {
        ui_clear(off, C_BG);
        ui_clear(c, C_BG);
        ui_text(c, 36, 44, "지금!", C_YELLOW);
        memset(hist, 0, sizeof hist);
        for (int k = 0; k < 24; k++) fxp_rows_note(hist, (k / 3) % 2 ? c : off);
        fxp_rows_note(hist, off);
        b = fxp_band_pick(hist, FXP_ME, 1, 0);
        fxp_band_rows(b, 1, &y0, &y1);
        T_CHECK(!touch(y0, y1, 44, 44 + UI_KFONT_H));
        /* 오래전에 한 번 지나간 것(움직이는 물건)은 막지 않는다 */
        memset(hist, 0, sizeof hist);
        fxp_rows_note(hist, c);
        for (int k = 0; k < 30; k++) fxp_rows_note(hist, off);
        T_EQ_INT(fxp_band_pick(hist, FXP_ME, 1, 0), 38);
        canvas_free(off);
    }
    /* 아래 한계(부활 안내, 마지막 3초의 큰 숫자 밑)를 지킨다 */
    ui_clear(c, C_BG);
    memset(hist, 0, sizeof hist);
    fxp_rows_note(hist, c);
    T_CHECK(fxp_band_pick(hist, FXP_ME, 0, 44) >= 44);
    T_CHECK(fxp_band_pick(hist, FXP_ME, 1, 50) >= 50);
    /* 칸 전체가 고르게 바쁘면(무늬로 가득 찬 바탕) 기본 자리 */
    for (int x = 0; x < PANE_W; x += 2) ui_rect(c, x, 0, 1, PANE_H, C_WHITE);
    memset(hist, 0, sizeof hist);
    fxp_rows_note(hist, c);
    T_EQ_INT(fxp_band_pick(hist, FXP_ME, 1, 0), 38);
    canvas_free(c);
}

/* 진행 화면의 한 틱(내 칸과 초파리 칸) */
static void both_tick(hud_t *h, canvas_t *c, canvas_t *fly, int ticks_left, int score, int fly_score)
{
    *h = (hud_t){ .n_ticks = 400, .ticks_left = ticks_left, .round = 1, .my_score = score, .fly_score = fly_score, .watch = -1 };
    h->juice.on = 1;
    h->juice.tick = 400 - 1 - ticks_left;
    h->juice.gain_age = h->juice.loss_age = h->juice.break_age = h->juice.fly_age = h->juice.fever_age = JUICE_NEVER;
    h->juice.judge_age = JUICE_NEVER;
    fx_pane_step(h, c, 0, 1, fly);
}

/* 부딪힌 틱의 칸: 사람(또는 날개 단 사람) 옆에 스테이지의 "쿵!", 스테이지의 번쩍임과 흔들림 */
static void crash_scene(canvas_t *c, sprite_id_t who, int pane)
{
    ui_clear(c, C_BG);
    ui_sprite(c, who, 18, 40, 0);
    ui_text(c, 34, 40, "쿵!", C_BAD);
    fx_reset();
    fx_shake(pane, 2, 200);
    fx_flash(pane, C_BAD, 80);
    fx_apply(pane, c);
    fx_reset();
}

/* 플래핑 플라이(날개 단 사람의 판)는 부딪힌 순간 스테이지가 몸 옆에 "쿵!"을 쓴다. 그 판의 맞음(내 칸과 초파리 칸)에는 같은
 * 뜻의 도장 "실수!"를 찍지 않는다(칸이 기둥으로 가득해 비어 있는 줄을 찾지 못하고 "쿵!"에 붙는다). 멈춤과 흰 실루엣은 그대로다.
 * 날개 없는 사람의 판(다른 미니게임)의 맞음은 지금처럼 도장을 찍는다 */
static void flap_hit(void)
{
    ui_set_stage_dir("stages/flap");
    sprite_id_t wing = ui_sprite_load("person_wing");
    ui_set_stage_dir(NULL);
    sprite_id_t person = ui_sprite_load("person");
    T_CHECK(wing != SPR_MISSING && person != SPR_MISSING);
    canvas_t *c = canvas_new(PANE_W, PANE_H), *fly = canvas_new(PANE_W, PANE_H);
    T_CHECK(c && fly);
    if (!c || !fly) return;
    for (int k = 0; k < 2; k++) {
        sprite_id_t who = k == 0 ? wing : person;
        hud_t h;
        fx_pane_reset();
        ui_clear(c, C_BG);
        ui_sprite(c, who, 18, 40, 0);
        ui_clear(fly, C_BG);
        ui_sprite(fly, SPR_FLY_IDLE, 40, 50, 0);
        both_tick(&h, c, fly, 300, 10, 10);              /* 기준 */
        both_tick(&h, c, fly, 299, 10, 10);
        crash_scene(c, who, 0);                          /* 내가 부딪혔다: 번쩍임과 5점 잃음 */
        both_tick(&h, c, fly, 298, 5, 10);
        T_CHECK(fx_pane_canvas(FXP_ME, c) != c);         /* 멈춤은 그대로 */
        if (k == 0) T_EQ_INT(fx_pane_stamp_y(FXP_ME), -1);
        else T_CHECK(fx_pane_stamp_y(FXP_ME) >= 0);
        /* 초파리가 부딪혔다(맞은 모습과 번쩍임). 내 칸은 그동안 가만히 */
        for (int t = 297; t > 280; t--) {
            ui_clear(c, C_BG);
            ui_sprite(c, who, 18, 40, 0);
            both_tick(&h, c, fly, t, 5, 10);
        }
        ui_clear(fly, C_BG);
        ui_sprite(fly, SPR_FLY_HIT, 40, 50, 0);
        ui_text(fly, 34, 46, "쿵!", C_BAD);
        fx_reset();
        fx_flash(PANE_FLY, C_BAD, 80);
        fx_apply(PANE_FLY, fly);
        fx_reset();
        both_tick(&h, c, fly, 280, 5, 5);
        if (k == 0) T_EQ_INT(fx_pane_stamp_y(FXP_FLY), -1);
        else T_CHECK(fx_pane_stamp_y(FXP_FLY) >= 0);
    }
    fx_pane_reset();
    canvas_free(c);
    canvas_free(fly);
}

/* 의성어는 도장과 안내 글의 줄을 피해 그 아래(없으면 위)로 간다 */
static void word_fit(void)
{
    fxq_rows_t ban[2] = { { 13, 41 }, { 42, 67 } };
    int th = 26;
    int y = fxq_word_fit(30, th, ban, 2);                /* 안내 글 위에 걸친 "쾅!" */
    for (int i = 0; i < 2; i++) T_CHECK(!touch(y - th + 1, y, ban[i].y0, ban[i].y1));
    T_CHECK(y < PANE_H);
    T_EQ_INT(fxq_word_fit(95, th, ban, 2), 95);          /* 걸치지 않으면 그대로 */
    fxq_rows_t low = { 60, 107 };
    y = fxq_word_fit(80, 14, &low, 1);                   /* 아래에 자리가 없으면 위로 */
    T_CHECK(!touch(y - 13, y, low.y0, low.y1));
    T_CHECK(y - 13 >= 0);
}

/* 바쁜 줄 [y0, y1]을 적은 기록(이번 틱에 바빴다) */
static void busy_rows(uint32_t hist[], int y0, int y1)
{
    for (int y = y0; y <= y1; y++)
        if (y >= 0 && y < PANE_H) hist[y] |= 1u;
}

/* 줄 [a0, a1] 가운데 바쁜 줄이 있나 */
static int any_busy(const uint32_t hist[], int a0, int a1)
{
    for (int y = a0; y <= a1; y++)
        if (y >= 0 && y < PANE_H && (hist[y] & 1u)) return 1;
    return 0;
}

/* 도장 곁의 콤보 줄: 기본은 도장 바로 밑, 밑이 바쁘면 바로 옆, 둘 다 안 되면 띄우지 않는다. 어느 쪽이든 스테이지의 글과
 * 겹치지 않는다 */
static void combo_band(void)
{
    uint32_t hist[PANE_H];
    int place, y0, y1, s0, s1;
    /* 빈 칸: 지금까지의 자리(38째 줄)에 도장, 그 밑에 콤보 줄 */
    memset(hist, 0, sizeof hist);
    T_EQ_INT(fxp_band_pick_combo(hist, 1, 0, 1, &place), 38);
    T_EQ_INT(place, FXP_COMBO_BELOW);
    fxp_band_rows(38, 1, &s0, &s1);
    fxp_band_rows_combo(38, 1, FXP_COMBO_BELOW, &y0, &y1);
    T_EQ_INT(y0, s0);
    T_EQ_INT(y1, s1 + FXP_COMBO_H);                      /* 도장의 줄 바로 밑에 콤보 줄의 높이만큼 */
    fxp_band_rows_combo(38, 1, FXP_COMBO_SIDE, &y0, &y1);
    T_EQ_INT(y0, s0);
    T_EQ_INT(y1, s1);                                    /* 옆이면 도장의 줄 그대로 */
    fxp_band_rows_combo(38, 1, FXP_COMBO_OFF, &y0, &y1);
    T_EQ_INT(y1, s1);
    /* 도장 밑에 스테이지의 글: 기본 자리에서 밑은 막히고 옆은 비어 있다. 밑을 비우려면 칸 위쪽 끝(30째 줄)까지 올라가야
     * 하므로 기본 자리의 옆을 고른다 */
    memset(hist, 0, sizeof hist);
    busy_rows(hist, 0, 8);
    busy_rows(hist, 62, PANE_H - 1);
    int b = fxp_band_pick_combo(hist, 1, 0, 1, &place);
    T_EQ_INT(b, 38);
    T_EQ_INT(place, FXP_COMBO_SIDE);
    fxp_band_rows_combo(b, 1, place, &y0, &y1);
    T_CHECK(!any_busy(hist, y0, y1));
    /* 옆에 나란히 들어가지 않는 도장(PERFECT)이면 밑이 비는 자리로 옮긴다 */
    b = fxp_band_pick_combo(hist, 1, 0, 0, &place);
    T_EQ_INT(place, FXP_COMBO_BELOW);
    fxp_band_rows_combo(b, 1, place, &y0, &y1);
    T_CHECK(!any_busy(hist, y0, y1));
    /* 음식 골라 먹기: 기본 자리 밑에 "콤보!"(52째 줄부터). 콤보 줄도 그 글과 겹치지 않는다 */
    canvas_t *c = canvas_new(PANE_W, PANE_H);
    T_CHECK(c != NULL);
    if (c) {
        ui_clear(c, C_BG);
        ui_text(c, 34, 52, "콤보!", C_YELLOW);
        memset(hist, 0, sizeof hist);
        fxp_rows_note(hist, c);
        for (int side_ok = 0; side_ok < 2; side_ok++) {
            b = fxp_band_pick_combo(hist, 1, 0, side_ok, &place);
            T_CHECK(place != FXP_COMBO_OFF);
            fxp_band_rows_combo(b, 1, place, &y0, &y1);
            T_CHECK(!touch(y0, y1, 52, 52 + UI_KFONT_H));
            T_CHECK(y0 >= 0 && y1 < PANE_H);
        }
        canvas_free(c);
    }
    /* 칸이 고르게 바쁘면(빈 자리가 없다) 도장처럼 가장 덜 바쁜 자리에, 콤보 줄은 그래도 붙는다 */
    memset(hist, 0, sizeof hist);
    for (int y = 0; y < PANE_H; y += 9) busy_rows(hist, y, y);
    b = fxp_band_pick_combo(hist, 1, 0, 1, &place);
    T_CHECK(place != FXP_COMBO_OFF);
    T_CHECK(b >= 22 && b <= 68);
    /* 나쁜 일에는 붙이지 않는다. 아래 한계를 지킨다 */
    memset(hist, 0, sizeof hist);
    fxp_band_pick_combo(hist, 0, 0, 1, &place);
    T_EQ_INT(place, FXP_COMBO_OFF);
    T_CHECK(fxp_band_pick_combo(hist, 1, 50, 1, &place) >= 50);
    T_EQ_INT(place, FXP_COMBO_BELOW);
}

/* 콤보 줄의 자리: 밑이면 도장 바로 밑 가운데, 옆이면 도장 바로 오른쪽. 칸 밖으로 나가지 않는다 */
static void combo_place(void)
{
    int th = pf_cap() + 2, x, y, tx0;
    int cw = (int)ceilf(tx_w(FXP_COMBO_SIZE, "콤보 x88"));
    T_CHECK(fxp_combo_side_ok(31, cw));                  /* "좋아!" 옆에는 들어간다 */
    T_CHECK(!fxp_combo_side_ok(56, cw));                 /* PERFECT 옆에는 칸이 모자란다 */
    /* 밑: 도장은 칸 가운데 그대로, 콤보 줄은 도장 글자(윤곽선까지)의 바로 밑 */
    tx0 = fxp_stamp_left(56, cw, FXP_COMBO_BELOW);
    T_EQ_INT(tx0, fxp_stamp_left(56, cw, FXP_COMBO_OFF));
    T_EQ_INT(tx0, PANE_W / 2 - 56 / 2);
    fxp_combo_xy(tx0, 40, 56, cw, FXP_COMBO_BELOW, &x, &y);
    T_EQ_INT(y, 40 + th + 2);                            /* PERFECT의 두 칸 그림자 밑 */
    T_CHECK(abs((x + cw / 2) - (tx0 + 28)) <= 1);
    /* 옆: 도장은 왼쪽으로 비켜 둘이 함께 칸 가운데에, 콤보 줄은 도장 오른쪽(반짝임 밖), 같은 높이 */
    tx0 = fxp_stamp_left(31, cw, FXP_COMBO_SIDE);
    T_CHECK(tx0 < fxp_stamp_left(31, cw, FXP_COMBO_OFF));
    T_CHECK(tx0 >= 3);                                   /* 왼쪽 반짝임도 칸 안 */
    fxp_combo_xy(tx0, 40, 31, cw, FXP_COMBO_SIDE, &x, &y);
    T_CHECK(x >= tx0 + 31 + 3);
    T_CHECK(x + cw <= PANE_W - 1);
    T_CHECK(y >= 40 - 1 && y + FXP_COMBO_H <= 40 + th + 2);
}

/* 진행 화면의 한 틱(내 칸만, 콤보를 준다) */
static void pane_tick_combo(hud_t *h, canvas_t *c, int ticks_left, int score, int judge, int combo)
{
    *h = (hud_t){ .n_ticks = 400, .ticks_left = ticks_left, .round = 1, .my_score = score, .watch = -1 };
    h->juice.on = 1;
    h->juice.tick = 400 - 1 - ticks_left;
    h->juice.combo = combo;
    h->juice.gain_age = h->juice.loss_age = h->juice.break_age = h->juice.fly_age = h->juice.fever_age = JUICE_NEVER;
    h->juice.judge = judge;
    h->juice.judge_age = judge ? 0 : JUICE_NEVER;
    fx_pane_step(h, c, 0, 1, NULL);
}

/* 진행 화면에서: 콤보 줄은 내 칸의 좋은 도장과 같이 뜨고 같이 사라지며, 도장을 따라 떠오르고, 숫자는 그 틱의 콤보다.
 * 콤보가 2 밑이거나 끊기면 띄우지 않는다 */
static void combo_follows(void)
{
    canvas_t *c = canvas_new(PANE_W, PANE_H);
    T_CHECK(c != NULL);
    if (!c) return;
    ui_clear(c, C_BG);
    hud_t h;
    int x, y, n, th = pf_cap() + 2;
    fx_pane_reset();
    pane_tick_combo(&h, c, 300, 0, 0, 11);
    T_EQ_INT(fx_pane_combo_at(&x, &y, &n), 0);           /* 도장이 없으면 없다 */
    pane_tick_combo(&h, c, 299, 3, JUDGE_PERFECT, 12);
    T_EQ_INT(fx_pane_combo_at(&x, &y, &n), 1);
    T_EQ_INT(n, 12);
    T_EQ_INT(y, fx_pane_stamp_y(FXP_ME) + th + 2);       /* 도장 바로 밑 */
    int life = fxp_stamp_life(3, 1);
    for (int a = 1; a < life; a++) {
        pane_tick_combo(&h, c, 299 - a, a < 4 ? 3 : 5, 0, a < 4 ? 12 : 13);   /* 도중에 콤보가 하나 오른다 */
        T_EQ_INT(fx_pane_combo_at(&x, &y, &n), 1);
        T_EQ_INT(n, a < 4 ? 12 : 13);                    /* 위 띠의 딱지와 같은 그 틱의 콤보 */
        T_EQ_INT(y, fx_pane_stamp_y(FXP_ME) + th + 2);   /* 떠오르는 도장을 따라간다 */
    }
    pane_tick_combo(&h, c, 299 - life, 5, 0, 13);
    T_EQ_INT(fx_pane_combo_at(&x, &y, &n), 0);           /* 도장과 같이 사라졌다 */
    /* 콤보 1이면 없다 */
    pane_tick_combo(&h, c, 250, 5, 0, 0);
    pane_tick_combo(&h, c, 249, 6, JUDGE_GOOD, 1);
    T_CHECK(fx_pane_stamp_y(FXP_ME) >= 0);
    T_EQ_INT(fx_pane_combo_at(&x, &y, &n), 0);
    /* 도장이 떠 있는 동안 콤보가 끊기면 바로 거둔다 */
    pane_tick_combo(&h, c, 220, 6, 0, 4);
    pane_tick_combo(&h, c, 219, 8, JUDGE_GOOD, 5);
    T_EQ_INT(fx_pane_combo_at(&x, &y, &n), 1);
    pane_tick_combo(&h, c, 218, 8, 0, 0);
    T_EQ_INT(fx_pane_combo_at(&x, &y, &n), 0);
    fx_pane_reset();
    T_EQ_INT(fx_pane_combo_at(&x, &y, &n), 0);
    canvas_free(c);
}

/* 판 전체의 알림("마지막 10초!")을 초파리 칸에 놓을 줄: 빈 칸이면 첫 후보, 스테이지의 글이 있는 줄과 피할 줄(초파리와
 * 그 머리 위 기호, 떠 있는 초파리 도장)을 비켜 간다. 언제나 칸 안이다 */
static void notice_band(void)
{
    uint32_t hist[PANE_H];
    const int h = 18;
    memset(hist, 0, sizeof hist);
    int y = fxp_notice_pick(hist, h, NULL, 0);
    T_EQ_INT(y, FXP_NOTICE_Y);
    T_CHECK(y >= 0 && y + h <= PANE_H);
    busy_rows(hist, 30, 50);                             /* 스테이지의 글 */
    y = fxp_notice_pick(hist, h, NULL, 0);
    T_CHECK(!touch(y, y + h - 1, 30, 50));
    T_CHECK(y >= 0 && y + h <= PANE_H);
    const int ban[1][2] = { { 55, 80 } };                /* 초파리 */
    y = fxp_notice_pick(hist, h, ban, 1);
    T_CHECK(!touch(y, y + h - 1, 30, 50));
    T_CHECK(!touch(y, y + h - 1, 55, 80));
    T_CHECK(y >= 0 && y + h <= PANE_H);
    /* 칸이 다 바빠도 칸 안의 후보 하나를 준다 */
    busy_rows(hist, 0, PANE_H - 1);
    y = fxp_notice_pick(hist, h, ban, 1);
    T_CHECK(y >= 0 && y + h <= PANE_H);
}

int main(void)
{
    combo_band();
    combo_place();
    combo_follows();
    notice_band();
    free_band();
    flap_hit();
    word_fit();
    classify_me();
    classify_fly();
    hold_and_shake();
    stamps();
    stamp_band();
    director();
    symbols();
    flash();
    find_person();
    find_fly();
    particles();
    words();
    decals();
    T_DONE();
}
