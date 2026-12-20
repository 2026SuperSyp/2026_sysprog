/* 게임의 가장 큰 순간의 연출(ui/fx_big.c, 피버는 ui/fx_hud.c)에서 계산만 하는 곳을 본다.
 *   - 큰 글자: 두 틱에 한 글자씩 박히고, 박힌 첫 틱만 한 배 크며, 한 번 보인 글자는 사라지지 않는다
 *   - 이긴 판정: 보는 사람이 이긴 판에만 쓴다(비김, 짐, 연장전 패, 관전은 아니다). 뜸은 이기든 지든 같고 한 단계를
 *     4틱 이상 둔다. 흰 장은 3초에 꼭 한 틱(공개 틱)이다. 빛 기둥은 차례로 내려와 그대로 있고, 무지개 고리의 색은
 *     4틱보다 자주 바뀌지 않으며, 움직임은 판정이 끝나기 전에 멈춘다
 *   - 1등 발표: 서버의 랭킹 단계 가운데 3초 넘게 표가 남는다. 두구두구(북채가 번갈아 치고 점점 빨라져 1등이 멈출 때 둘이
 *     함께 친다) 동안 단상 셋은 같은 높이이고 조명 둘은 한 방향으로만 훑는다. 단상은 함께 오르다 3등, 2등, 1등 차례로
 *     멈추며 한 번 튕기고, 끝 높이는 1등 > 2등 > 3등이다. 흰 장은 꼭 한 번이다. 발표 뒤는 밤 무대다: 바탕은 어두운
 *     남색에서 보라(금빛이 아니다), 조명 줄기 셋은 서로 떨어진 등에서 살짝 기울어 1등 단상으로 모인다(햇살 무늬가
 *     아니다), 무지개 고리가 지나던 양옆 하늘은 어둡다
 *   - 숨은 보너스: 조명은 이름들 위를 오가며 느려지다 공개 틱에 받는 사람에 닿고(길은 ui/award_show.c의 award_show_path), 터짐은 공개 틱부터다
 *   - 보스 격파: 흰 장은 정지가 끝난 첫 틱 하나뿐이다
 *   - 피버: 한 판에 처음 피버에 들어갈 때만 "FEVER!"가 가로지르고 하늘은 들어갈 때마다 바뀐다. 콤보 단계마다 하늘이
 *     바뀐다(10 속도선, 20 밤하늘과 "20콤보!", 30 네온 전광판과 "30콤보!"). 하늘은 콤보로만 정해진다(환경변수와 상관없다).
 *     피버가 끊기면 하늘이 바로 돌아오고, 새 라운드와 빨리 감기에는 띄우지 않는다(빨리 감기는 하늘만 바로 바꾼다).
 *     큰 글자는 오른쪽 밖에서 들어와 왼쪽 밖으로 나가며 거꾸로 가지 않는다. 그동안 알림 자리의 작은 글자는 쉰다
 *   - 밤하늘의 큰 별과 전광판의 전구는 한 상태를 4틱 이상 두고, 전구는 이웃한 셋에 꼭 하나만 켜진다 */
#include "ui/fx_big.h"
#include "ui/fx_end.h"
#include "ui/fx_hud.h"
#include "core/combo.h"
#include "t.h"

#include <stdlib.h>
#include <string.h>

/* 설계 초 te의 틱 하나를 지나는 te들 */
static double at_tick(int k) { return (double)k * 0.05 + 0.01; }

static void letters(void)
{
    T_EQ_INT(fxb_letter_age(-1, 0), -1);
    T_EQ_INT(fxb_letter_age(0, 0), -1);                  /* 0틱은 흰 장의 자리 */
    T_EQ_INT(fxb_letter_age(1, 0), 0);
    T_EQ_INT(fxb_letter_age(2, 0), 1);
    T_EQ_INT(fxb_letter_age(2, 1), -1);
    T_EQ_INT(fxb_letter_age(1 + FXB_LETTER_GAP, 1), 0);
    int prev = 0;
    for (int k = 0; k < 40; k++) {
        int n = fxb_letters_shown(k, 5);
        T_CHECK(n >= prev && n <= 5);                     /* 늘기만 한다 */
        T_CHECK(n - prev <= 1);                           /* 한 틱에 하나까지 */
        prev = n;
    }
    T_EQ_INT(fxb_letters_shown(1 + 4 * FXB_LETTER_GAP, 5), 5);
    T_EQ_INT(fxb_letter_scale(0, 2), 3);
    T_EQ_INT(fxb_letter_scale(1, 2), 2);
    T_EQ_INT(fxb_letter_scale(7, 3), 3);
}

static void cycle_and_pillars(void)
{
    /* 색 순환은 4틱보다 자주 바뀌지 않고, stop에서 멈춘다 */
    int last_change = -100, prev = fxb_cycle(0, 20);
    for (int k = 1; k < 60; k++) {
        int c = fxb_cycle(k, 20);
        if (c != prev) { T_CHECK(k - last_change >= FXB_CYCLE); last_change = k; }
        if (k >= 20) T_EQ_INT(c, fxb_cycle(20, 20));
        prev = c;
    }
    /* 빛 기둥: 차례로 내려와 다 내려오면 그대로다 */
    for (int i = 0; i < 6; i++) {
        float p = 0.0f;
        T_CHECK(fxb_pillar(i, i) == 0.0f);
        for (int k = 0; k < 30; k++) {
            float q = fxb_pillar(i, k);
            T_CHECK(q >= p && q <= 1.0f);
            p = q;
        }
        T_CHECK(fxb_pillar(i, 4 + i) == 1.0f);
    }
}

static round_result_t verdict(int passed, float me, float fly)
{
    round_result_t r;
    memset(&r, 0, sizeof r);
    r.n = 2;
    r.me = 0;
    r.score[0] = me;
    r.score[1] = 3.0f;
    r.passed[0] = passed;
    r.fly_score = fly;
    r.dur = 3.0;
    return r;
}

static void win(void)
{
    round_result_t r = verdict(1, 12.0f, 9.0f);
    T_EQ_INT(fxb_win_on(&r), 1);
    r = verdict(0, 5.0f, 9.0f);
    T_EQ_INT(fxb_win_on(&r), 0);                         /* 진 판은 조용하게 */
    r = verdict(1, 9.0f, 9.0f);
    T_EQ_INT(fxb_win_on(&r), 0);                         /* 같은 점수로 통과(비겼어요!) */
    r = verdict(0, 9.0f, 9.0f);
    T_EQ_INT(fxb_win_on(&r), 0);                         /* 연장전 패 */
    r = verdict(1, 12.0f, 9.0f);
    r.me = -1;
    T_EQ_INT(fxb_win_on(&r), 0);                         /* 관전자 */
    T_EQ_INT(fxb_win_on(NULL), 0);

    /* 뜸: 공개 전에만, 단계는 4틱 이상 머문다 */
    T_EQ_INT(fxb_dim_level(0.0), 0);
    T_EQ_INT(fxb_dim_level(FXB_DIM1 - 0.06), 0);
    T_EQ_INT(fxb_dim_level(at_tick(fx_end_tick(FXB_DIM1))), 1);
    T_EQ_INT(fxb_dim_level(at_tick(fx_end_tick(FXB_DIM2))), 2);
    T_EQ_INT(fxb_dim_level(at_tick(fx_end_tick(FX_END_REVEAL))), 0);
    T_CHECK(FXB_DIM1 >= FX_END_COUNT_END - 0.1 - 1e-9);  /* 점수를 거의 다 센 뒤에 */
    int prev = 0, last = -100;
    for (int k = 0; k < 60; k++) {
        int d = fxb_dim_level(at_tick(k));
        if (d != prev && d != 0) { T_CHECK(k - last >= 4); last = k; }
        if (d == 0 && prev != 0) T_CHECK(k - last >= 4);
        prev = d;
    }

    /* 흰 장은 3초에 꼭 한 틱이고 공개 틱이다 */
    int flashes = 0, at = -1;
    for (int k = 0; k < 60; k++)
        if (fxb_win_flash(at_tick(k))) { flashes++; at = k; }
    T_EQ_INT(flashes, 1);
    T_EQ_INT(at, fx_end_tick(FX_END_REVEAL));
    T_EQ_INT(fxb_win_k(at_tick(at)), 0);
    T_EQ_INT(fxb_win_k(at_tick(at - 1)), -1);

    /* 움직임은 판정이 끝나기 전에 멈추고 그 뒤 그대로다 */
    T_CHECK(FXB_WIN_STOP > FX_END_REVEAL && FXB_WIN_STOP < FX_END_DESIGN);
    T_EQ_INT(fxb_win_motion(at_tick(at - 1)), -1);
    int stop = fxb_win_motion(FXB_WIN_STOP + 0.01);
    T_CHECK(stop > 0);
    T_EQ_INT(fxb_win_motion(2.99), stop);
    T_EQ_INT(fxb_win_motion(5.0), stop);
    /* 큰 글자 "이겼어요!"(다섯 글자)는 움직임이 멈추기 전에 다 박힌다 */
    T_CHECK(fxb_letters_shown(stop, 5) == 5);
    /* 빛 기둥은 판정이 끝나기 한참 전에 다 내려와 있다 */
    T_CHECK(fxb_pillar(5, stop) == 1.0f);
}

static void champion(void)
{
    T_CHECK(FXB_CHAMP_LEN <= 4.0);
    T_CHECK(FXB_RANK_MS / 1000.0 - FXB_CHAMP_LEN >= 3.0);   /* 서버의 랭킹 단계에서 발표 뒤에도 표가 3초 넘게 남는다 */
    T_EQ_INT(fxb_champ_tick(-0.1), -1);
    T_EQ_INT(fxb_champ_tick(0.0), 0);
    T_EQ_INT(fxb_champ_tick(0.51), 10);
    T_EQ_INT(fxb_champ_tick(FXB_CHAMP_LEN + 0.01), -1);
    int flashes = 0;
    for (int c = -5; c < FXB_CHAMP_TICKS + 5; c++) flashes += fxb_champ_flash(c);
    T_EQ_INT(flashes, 1);
    T_EQ_INT(fxb_champ_flash(FXB_CHAMP_HIT), 1);
    /* 시간표: 두구두구(북) 1초쯤 -> 단상이 솟음 -> 쾅(흰 장) -> 밤 무대. 쾅 뒤의 밤 무대 길이는 전과 같다(41틱) */
    T_CHECK(FXB_CHAMP_RISE >= 16 && FXB_CHAMP_RISE <= 26);
    T_CHECK(FXB_CHAMP_HIT > FXB_CHAMP_RISE);
    T_EQ_INT(FXB_CHAMP_TICKS - FXB_CHAMP_HIT - 1, 41);
    /* 북을 훑는 조명 둘: 양 끝에서 엇갈려 반대 끝으로, 한 방향으로만 가서 솟기 전에 닿는다 */
    for (int side = 0; side < 2; side++) {
        float prev = fxb_champ_sweep(side, 0);
        T_CHECK(side ? prev > 200.0f : prev < 90.0f);
        for (int c = 1; c < FXB_CHAMP_HIT; c++) {
            float x = fxb_champ_sweep(side, c);
            T_CHECK(side ? x <= prev : x >= prev);
            prev = x;
        }
        T_CHECK(fxb_champ_sweep(side, FXB_CHAMP_RISE) == fxb_champ_sweep(side, FXB_CHAMP_HIT - 1));
        T_CHECK(side ? prev < 90.0f : prev > 200.0f);
    }
    /* 단상의 높이(위 끝의 격자 줄, 작을수록 높다): 북을 치는 동안 셋이 같고, 함께 오르다 3등 -> 2등 -> 1등 차례로 멈춘다.
     * 멈춘 틱에 한 번 튕기고(조금 더 높게) 그 뒤 제자리. 쾅 전에 셋 다 멈췄고, 끝 높이는 1등 > 2등 > 3등 */
    for (int c = 0; c <= FXB_CHAMP_RISE; c++) {
        T_EQ_INT(fxb_champ_step_top(1, c), fxb_champ_step_top(3, c));
        T_EQ_INT(fxb_champ_step_top(2, c), fxb_champ_step_top(3, c));
    }
    T_CHECK(fxb_champ_stop(3) > FXB_CHAMP_RISE);
    T_CHECK(fxb_champ_stop(3) < fxb_champ_stop(2) && fxb_champ_stop(2) < fxb_champ_stop(1));
    T_CHECK(fxb_champ_stop(1) + 1 < FXB_CHAMP_HIT);       /* 1등이 멈춘 모습을 한 틱 넘게 보고 쾅 */
    for (int pl = 1; pl <= 3; pl++) {
        int s = fxb_champ_stop(pl), prev = fxb_champ_step_top(pl, 0);
        for (int c = 1; c < s; c++) {                     /* 오르기만 한다 */
            int y = fxb_champ_step_top(pl, c);
            T_CHECK(y <= prev);
            prev = y;
        }
        int fin = fxb_champ_step_top(pl, FXB_CHAMP_TICKS - 1);
        T_CHECK(fxb_champ_step_top(pl, s) < fin);         /* 멈춘 틱에 튕긴다 */
        T_EQ_INT(fxb_champ_step_top(pl, s + 2), fin);
        T_EQ_INT(fxb_champ_step_top(pl, FXB_CHAMP_HIT), fin);
        T_CHECK(fxb_champ_step_top(pl, s - 1) > fin);     /* 멈추기 전에는 아직 아래 */
    }
    T_CHECK(fxb_champ_step_top(1, FXB_CHAMP_HIT) < fxb_champ_step_top(2, FXB_CHAMP_HIT));
    T_CHECK(fxb_champ_step_top(2, FXB_CHAMP_HIT) < fxb_champ_step_top(3, FXB_CHAMP_HIT));
    T_CHECK(fxb_champ_step_top(3, 0) > fxb_champ_step_top(3, FXB_CHAMP_HIT));   /* 3등도 처음보다는 오른다 */
    /* 북채: 처음부터 친다. 왼쪽과 오른쪽이 번갈아 치고 마지막은 둘이 함께(1등이 멈춘 틱). 사이는 줄기만 한다(빨라진다).
     * 1등이 멈춘 뒤로는 치지 않는다. 북을 치는 동안 "두구두구" 넉 자가 한 타에 한 자씩 다 나온다 */
    T_CHECK(fxb_drum_hit(0) == 1 || fxb_drum_hit(0) == 2);
    int last_side = 0, last_at = -1, last_gap = 1000, hits = 0;
    for (int c = 0; c < FXB_CHAMP_TICKS; c++) {
        int hsd = fxb_drum_hit(c);
        if (c > fxb_champ_stop(1) || c < 0) T_EQ_INT(hsd, 0);
        if (!hsd) continue;
        hits++;
        if (c == fxb_champ_stop(1)) T_EQ_INT(hsd, 3);
        else {
            T_CHECK(hsd == 1 || hsd == 2);
            T_CHECK(hsd != last_side);
        }
        if (last_at >= 0) {
            T_CHECK(c - last_at <= last_gap);
            last_gap = c - last_at;
        }
        last_side = hsd;
        last_at = c;
        T_EQ_INT(fxb_drum_count(c), hits);
    }
    T_EQ_INT(fxb_drum_hit(fxb_champ_stop(1)), 3);
    T_CHECK(last_gap == 1);                               /* 끝에는 한 틱마다 */
    T_CHECK(fxb_drum_count(FXB_CHAMP_RISE - 1) >= 4);
    T_EQ_INT(fxb_drum_count(-1), 0);
    /* 순위: 같은 점수는 같은 등수 */
    art_champ_t v = { .n = 3, .name = { "가", "나", "다" }, .total = { 300, 300, 90 }, .me = -1 };
    int pl[3];
    fxb_places(&v, pl);
    T_EQ_INT(pl[0], 1);
    T_EQ_INT(pl[1], 1);
    T_EQ_INT(pl[2], 3);
    v.total[1] = 120;
    fxb_places(&v, pl);
    T_EQ_INT(pl[1], 2);
    T_EQ_INT(pl[2], 3);

    /* 발표 뒤의 밤 무대: 바탕은 어두운 남색에서 보라로 위아래가 은은하게 다르다(금빛이 아니다) */
    rgb_t top = fxb_champ_sky(0.0f), bot = fxb_champ_sky(1.0f);
    for (int i = 0; i <= 10; i++) {
        rgb_t c = fxb_champ_sky((float)i / 10.0f);
        T_CHECK(c.b > c.r && c.b > c.g);                     /* 파랑과 보라 쪽 */
        T_CHECK(c.r * 3 + c.g * 6 + c.b < 100 * 10);         /* 어둡다(밝기 100 미만) */
    }
    T_CHECK(abs(top.r - bot.r) + abs(top.g - bot.g) + abs(top.b - bot.b) >= 24);   /* 단색 덩어리가 아니다 */
    T_CHECK(bot.r > top.r);                                  /* 아래로 갈수록 보라 */

    /* 조명 줄기: 셋뿐이고 모두 1등 단상(가운데 144, 너비 52) 안으로 모인다. 등은 서로 떨어져 있고(한 점에서 퍼지는
     * 햇살 무늬가 아니다) 줄기는 세로에서 살짝만 기운다 */
    int tops[FXB_CHAMP_SPOTS], ns = 0;
    T_EQ_INT(FXB_CHAMP_SPOTS, 3);
    for (int i = -1; i <= FXB_CHAMP_SPOTS; i++) {
        int tx = -1000, bx = -1000;
        int ok = fxb_champ_spot(i, &tx, &bx);
        T_EQ_INT(ok, i >= 0 && i < FXB_CHAMP_SPOTS);
        if (!ok) continue;
        T_CHECK(bx >= 144 - 14 && bx <= 144 + 14);
        T_CHECK(abs(bx - tx) * 10 <= FXB_CHAMP_FLOOR * 6);    /* 기울기 0.6 이하 */
        tops[ns++] = tx;
    }
    T_EQ_INT(ns, 3);
    for (int i = 0; i < ns; i++)
        for (int j = i + 1; j < ns; j++) T_CHECK(abs(tops[i] - tops[j]) >= 40);

    /* 그린 장: 발표 뒤 바탕에 금빛이 깔리지 않는다. 무지개 고리가 지나던 양옆 하늘(트로피와 조명 밖)은 어둡다 */
    image_t *im = image_new(1440, 804);
    T_CHECK(im != NULL);
    if (!im) return;
    art_champ_t cv = { .n = 3, .name = { "민수", "지우", "하나" }, .total = { 302, 92, 89 }, .color = { 0, 1, 2 }, .me = 0 };
    for (int f = 0; f < 3; f++) {
        const double ts[3] = { (FXB_CHAMP_HIT + 2) * 0.05 + 0.01, (FXB_CHAMP_HIT + 22) * 0.05 + 0.01, FXB_CHAMP_LEN - 0.04 };
        T_EQ_INT(art_champion(im, &cv, ts[f]), 1);
        px_t P = px_begin(im);
        long gold = 0, all = 0;
        for (int y = 0; y < im->h; y += 2)
            for (int x = 0; x < im->w; x += 2) {
                const uint8_t *q = im->px + ((size_t)y * im->w + x) * 3;
                gold += q[0] >= 0xe0 && q[1] >= 0x90 && q[2] <= 0x70;
                all++;
            }
        T_CHECK(gold * 100 < all * 12);                      /* 금빛 바탕이면 절반을 넘는다 */
        static const int side[2][4] = { { 24, 44, 30, 30 }, { 234, 44, 30, 30 } };
        for (int s = 0; s < 2; s++) {
            long sum = 0, cnt = 0;
            for (int gy = side[s][1]; gy < side[s][1] + side[s][3]; gy++)
                for (int gx = side[s][0]; gx < side[s][0] + side[s][2]; gx++) {
                    int x = P.ox + gx * P.s + P.s / 2, y = P.oy + gy * P.s + P.s / 2;
                    const uint8_t *q = im->px + ((size_t)y * im->w + x) * 3;
                    sum += (q[0] * 3 + q[1] * 6 + q[2]) / 10;
                    cnt++;
                }
            T_CHECK(sum < cnt * 100);
        }
    }
    image_free(im);
}

static void award(void)
{
    /* 조명: 뜸 전에는 처음 자리, 공개 틱에 받는 사람, 그 사이는 한 방향으로만 움직인다 */
    for (int dir = 0; dir < 2; dir++) {
        float from = dir ? 220.0f : 20.0f, to = 120.0f, prev = from;
        for (int k = 0; k <= FXB_AW_SWEEP; k++) T_CHECK(fxb_award_beam(k, from, to) == from);
        for (int k = 0; k < 32; k++) {
            float x = fxb_award_beam(k, from, to);
            T_CHECK(dir ? x <= prev + 1e-4f : x >= prev - 1e-4f);
            prev = x;
        }
        T_CHECK(fxb_award_beam(AWARD_SHOW_REVEAL, from, to) == to);
        T_CHECK(fxb_award_beam(AWARD_SHOW_REVEAL - 1, from, to) != to);   /* 공개 틱 전에는 아직 닿지 않았다 */
        T_CHECK(fxb_award_beam(31, from, to) == to);
    }
    T_EQ_INT(fxb_award_burst(AWARD_SHOW_REVEAL - 1), -1);
    T_EQ_INT(fxb_award_burst(AWARD_SHOW_REVEAL), 0);
    T_EQ_INT(fxb_award_burst(AWARD_SHOW_REVEAL + 3), 3);
}

static void knockout(void)
{
    int flashes = 0;
    for (int e = -400; e < 3000; e += 50) flashes += fxb_ko_flash(e);
    T_EQ_INT(flashes, 1);
    T_EQ_INT(fxb_ko_flash(0), 1);
    T_EQ_INT(fxb_ko_flash(-50), 0);                       /* 정지 동안은 아니다 */
    T_CHECK(FXB_KO_MS >= 500 && FXB_KO_MS <= 1500);
}

/* ---- 피버 ---- */
static fxh_in_t play(int round, int t, int combo)
{
    fxh_in_t in = { .round = round, .n_ticks = 400, .ticks_left = 400 - 1 - t, .n = 2, .me = 0, .combo = combo,
                    .fever = combo >= FEVER_AT };
    return in;
}

static void fever(void)
{
    fxh_state_t s;
    fxh_reset(&s);
    int t = 0, age, from;
    float fill;
    fxh_in_t in = play(1, t, 0);
    fxh_step(&s, &in);
    T_EQ_INT(fxh_sky_now(&s, &from, &fill), FXH_SKY_PLAIN);
    T_EQ_INT(fxh_banner_now(&s, &age), FXH_BANNER_NONE);
    for (int c = 1; c <= FEVER_AT; c++) { in = play(1, ++t, c); fxh_step(&s, &in); }
    /* 처음 피버: 큰 글자와 하늘 */
    T_EQ_INT(fxh_banner_now(&s, &age), FXH_BANNER_FEVER);
    T_EQ_INT(age, 0);
    T_EQ_INT(fxh_stamp_now(&s, &age), FXH_STAMP_NONE);      /* 알림 자리의 "5콤보!"는 큰 글자가 대신한다 */
    T_EQ_INT(fxh_sky_now(&s, &from, &fill), FXH_SKY_FEVER);
    T_EQ_INT(from, FXH_SKY_PLAIN);
    T_CHECK(fill > 0.0f && fill < 1.0f);
    float pf = fill;
    for (int k = 1; k < 3 * FXH_SKY_STEP; k++) {             /* 아래에서 위로 걸음마다 */
        in = play(1, ++t, FEVER_AT);
        fxh_step(&s, &in);
        fxh_sky_now(&s, &from, &fill);
        T_CHECK(fill >= pf);
        pf = fill;
    }
    in = play(1, ++t, FEVER_AT);
    fxh_step(&s, &in);
    fxh_sky_now(&s, &from, &fill);
    T_CHECK(fill == 1.0f);
    /* 떠 있는 동안 알림 자리는 쉰다 */
    T_EQ_INT(fxh_banner_now(&s, &age), FXH_BANNER_FEVER);
    /* 큰 글자는 FXH_BANNER_LIFE틱 뒤 사라진다 */
    for (int k = 0; k < FXH_BANNER_LIFE; k++) { in = play(1, ++t, FEVER_AT); fxh_step(&s, &in); }
    T_EQ_INT(fxh_banner_now(&s, &age), FXH_BANNER_NONE);
    /* 끊기면 하늘이 바로 돌아온다 */
    in = play(1, ++t, 0);
    fxh_step(&s, &in);
    T_EQ_INT(fxh_sky_now(&s, &from, &fill), FXH_SKY_PLAIN);
    T_CHECK(fill == 1.0f);
    /* 같은 판에서 다시 피버: 하늘만 바뀌고 큰 글자는 없다 */
    for (int c = 1; c <= FEVER_AT; c++) { in = play(1, ++t, c); fxh_step(&s, &in); }
    T_EQ_INT(fxh_sky_now(&s, &from, &fill), FXH_SKY_FEVER);
    T_EQ_INT(fxh_banner_now(&s, &age), FXH_BANNER_NONE);
    /* 콤보 단계마다 하늘. 옛 시안 장치(SSP_COMBO_SKY)는 없다: 하늘은 콤보로만 정해진다 */
    setenv("SSP_COMBO_SKY", "neon", 1);
    for (int c = FEVER_AT + 1; c <= 9; c++) { in = play(1, ++t, c); fxh_step(&s, &in); }
    T_EQ_INT(fxh_sky_now(&s, &from, &fill), FXH_SKY_FEVER);
    /* 9 -> 10: 속도선 하늘이 아래에서 차오르고, 큰 글자 없이 알림 자리의 "10콤보!" */
    in = play(1, ++t, 10);
    fxh_step(&s, &in);
    T_EQ_INT(fxh_sky_now(&s, &from, &fill), FXH_SKY_SPEED);
    T_EQ_INT(from, FXH_SKY_FEVER);
    T_CHECK(fill > 0.0f && fill < 1.0f);
    T_EQ_INT(fxh_banner_now(&s, &age), FXH_BANNER_NONE);
    T_EQ_INT(fxh_stamp_now(&s, &age), FXH_STAMP_MARK);
    T_EQ_INT(s.stamp_val, 10);
    for (int c = 11; c <= 19; c++) { in = play(1, ++t, c); fxh_step(&s, &in); }
    T_EQ_INT(fxh_sky_now(&s, &from, &fill), FXH_SKY_SPEED);
    T_CHECK(fill == 1.0f);
    /* 19 -> 20: 밤하늘과 "20콤보!" */
    in = play(1, ++t, 20);
    fxh_step(&s, &in);
    T_EQ_INT(fxh_banner_now(&s, &age), FXH_BANNER_20);
    T_EQ_INT(fxh_stamp_now(&s, &age), FXH_STAMP_NONE);
    T_EQ_INT(fxh_sky_now(&s, &from, &fill), FXH_SKY_NIGHT);
    T_EQ_INT(from, FXH_SKY_SPEED);
    T_CHECK(fill < 1.0f);
    for (int c = 21; c <= 29; c++) { in = play(1, ++t, c); fxh_step(&s, &in); }
    T_EQ_INT(fxh_sky_now(&s, &from, &fill), FXH_SKY_NIGHT);
    /* 29 -> 30: 네온 전광판과 "30콤보!"(떠 있던 "20콤보!"를 밀어낸다) */
    in = play(1, ++t, 30);
    fxh_step(&s, &in);
    T_EQ_INT(fxh_banner_now(&s, &age), FXH_BANNER_30);
    T_EQ_INT(age, 0);
    T_EQ_INT(fxh_sky_now(&s, &from, &fill), FXH_SKY_NEON);
    T_EQ_INT(from, FXH_SKY_NIGHT);
    for (int c = 31; c <= 40; c++) { in = play(1, ++t, c); fxh_step(&s, &in); }
    T_EQ_INT(fxh_sky_now(&s, &from, &fill), FXH_SKY_NEON);
    T_CHECK(fill == 1.0f);
    /* 끊기면(30 넘어서도) 바로 보통 하늘 */
    in = play(1, ++t, 0);
    fxh_step(&s, &in);
    T_EQ_INT(fxh_sky_now(&s, &from, &fill), FXH_SKY_PLAIN);
    T_CHECK(fill == 1.0f);
    unsetenv("SSP_COMBO_SKY");
    /* 다시 쌓으면 단계를 처음부터 밟는다 */
    for (int c = 1; c <= 20; c++) { in = play(1, ++t, c); fxh_step(&s, &in); }
    T_EQ_INT(fxh_sky_now(&s, &from, &fill), FXH_SKY_NIGHT);
    /* 새 라운드: 기준만 잡는다. 피버로 시작해도 큰 글자는 없다 */
    in = play(2, 0, 7);
    fxh_step(&s, &in);
    T_EQ_INT(fxh_banner_now(&s, &age), FXH_BANNER_NONE);
    /* 새 라운드의 첫 피버는 다시 큰 글자 */
    fxh_reset(&s);
    in = play(3, 0, 0);
    fxh_step(&s, &in);
    for (int c = 1; c <= FEVER_AT; c++) { in = play(3, c, c); in.quiet = 1; fxh_step(&s, &in); }
    T_EQ_INT(fxh_banner_now(&s, &age), FXH_BANNER_NONE);   /* 빨리 감는 중에는 띄우지 않는다 */
    for (int c = FEVER_AT + 1; c <= 30; c++) { in = play(3, c, c); in.quiet = 1; fxh_step(&s, &in); }
    T_EQ_INT(fxh_banner_now(&s, &age), FXH_BANNER_NONE);
    T_EQ_INT(fxh_sky_now(&s, &from, &fill), FXH_SKY_NEON);  /* 하늘은 걸음 없이 바로 */
    T_CHECK(fill == 1.0f);
}

static void combo_sky(void)
{
    for (int i = 0; i < 64; i++) {
        int tw = fxb_twinkle(i, 0), tw_at = 0, bu = fxb_bulb(i, 0), bu_at = 0;
        for (int k = 1; k < 400; k++) {
            int t = fxb_twinkle(i, k), b = fxb_bulb(i, k);
            if (t != tw) { T_CHECK(k - tw_at >= FXB_CYCLE); tw = t; tw_at = k; }
            if (b != bu) { T_CHECK(k - bu_at >= FXB_CYCLE); bu = b; bu_at = k; }
        }
    }
    for (int k = 0; k < 40; k++)
        for (int i = 0; i < 30; i++) T_EQ_INT(fxb_bulb(i, k) + fxb_bulb(i + 1, k) + fxb_bulb(i + 2, k), 1);
}

static void banner_path(void)
{
    const int w = 90;
    float prev = 1e9f;
    for (int a = 0; a < FXH_BANNER_LIFE; a++) {
        float cx = fxh_banner_cx(a, w);
        T_CHECK(cx <= prev);                                /* 오른쪽에서 왼쪽으로만 */
        prev = cx;
    }
    T_CHECK(fxh_banner_cx(0, w) - (float)w * 0.5f >= (float)PX_GW);       /* 오른쪽 밖에서 들어와 */
    T_CHECK(fxh_banner_cx(FXH_BANNER_LIFE - 1, w) + (float)w * 0.5f <= 0.0f);   /* 왼쪽 밖으로 */
    /* 가운데에서 머문다: 화면 가운데 40칸 안에 8틱 이상 */
    int mid = 0;
    for (int a = 0; a < FXH_BANNER_LIFE; a++) {
        float cx = fxh_banner_cx(a, w);
        mid += cx > (float)PX_GW * 0.5f - 20.0f && cx < (float)PX_GW * 0.5f + 20.0f;
    }
    T_CHECK(mid >= 8);
}

int main(void)
{
    letters();
    cycle_and_pillars();
    win();
    champion();
    award();
    knockout();
    fever();
    combo_sky();
    banner_path();
    T_DONE();
}
