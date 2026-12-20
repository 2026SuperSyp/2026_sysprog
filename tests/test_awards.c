/* 숨은 보너스(core/awards.h)의 규칙과 공개 화면(ui/award_show.c)을 본다 */
#include "core/awards.h"
#include "ui/award_show.h"
#include "ui/ui_internal.h"
#include "t.h"

#include <string.h>

static award_stats_t everyone(void)
{
    award_stats_t s;
    memset(&s, 0, sizeof s);
    s.in = 1;
    return s;
}

/* 캔버스의 받은 사람 줄(AWARD_SHOW_WHO_Y부터 28줄)에 바탕이 아닌 픽셀이 몇 개인가 */
static int who_pixels(const canvas_t *c)
{
    int k = 0;
    for (int y = AWARD_SHOW_WHO_Y; y < AWARD_SHOW_WHO_Y + 28; y++)
        for (int x = 0; x < c->w; x++) k += c->px[y * c->w + x] != C_BG;
    return k;
}

/* 오가는 조명(award_show_path): 받는 사람으로 정해지는 길, 머무는 틱이 느려지고(4틱 이상), 버금 후보에서 멈춘 뒤 공개 틱에
 * 받는 사람에 닿는다. 공개는 상 하나의 시간 안에 들고 그 뒤 14틱 이상 남는다. 참가자가 하나면 오가지 않는다 */
static void spotlight(void)
{
    int col[AWARD_SPOT_N], col2[AWARD_SPOT_N];
    for (int rows = 2; rows <= AWARD_SEATS; rows++)
        for (int w = 0; w < rows; w++) {
            T_EQ_INT(award_show_path(rows, w, col), AWARD_SPOT_N);
            award_show_path(rows, w, col2);
            T_CHECK(memcmp(col, col2, sizeof col) == 0);                    /* 같은 받는 사람이면 같은 길 */
            T_EQ_INT(col[AWARD_SPOT_N - 1], w);
            T_EQ_INT(col[AWARD_SPOT_N - 2], w + 1 < rows ? w + 1 : w - 1);   /* 버금 후보는 이웃 */
            int bad = 0, turns = 0;
            for (int i = 0; i < AWARD_SPOT_N; i++) bad += col[i] < 0 || col[i] >= rows;
            for (int i = 1; i < AWARD_SPOT_N; i++) bad += col[i] - col[i - 1] != 1 && col[i] - col[i - 1] != -1;
            for (int i = 2; i < AWARD_SPOT_N; i++) turns += (col[i] - col[i - 1]) != (col[i - 1] - col[i - 2]);
            T_EQ_INT(bad, 0);
            if (rows <= 3) T_CHECK(turns >= 1);                               /* 후보가 적으면 오간다 */
        }
    T_EQ_INT(award_show_path(1, 0, col), 1);
    T_EQ_INT(col[0], 0);
    /* 머무는 틱: 4, 6, 9로 느려지고 버금 후보 6틱, 공개 틱이 마지막 */
    static const int dwell[AWARD_SPOT_N - 1] = { 4, 6, 9, 6 };
    for (int i = 0; i + 1 < AWARD_SPOT_N; i++) T_EQ_INT(AWARD_SPOT_AT[i + 1] - AWARD_SPOT_AT[i], dwell[i]);
    T_EQ_INT(AWARD_SPOT_AT[AWARD_SPOT_N - 1], AWARD_SHOW_REVEAL);
    T_CHECK(AWARD_EACH_MS / 50 - AWARD_SHOW_REVEAL >= 14);                 /* 공개 뒤 터짐을 볼 시간 */

    /* 화면의 조명: 틱마다 서 있는 줄이 길과 같고, 옮기는 틱은 한 틱뿐이며, 공개 뒤에는 받는 사람에 있다 */
    award_view_t v;
    memset(&v, 0, sizeof v);
    v.rows = 3;
    v.name[0] = "A"; v.name[1] = "B"; v.name[2] = "C";
    v.me = 0;
    v.n = 1;
    v.a[0] = (award_t){ AWARD_COMBO, 1 << 1, 7, AWARD_POINTS };
    award_show_path(3, 1, col);
    int intro = AWARD_INTRO_MS / 50, moving = 0, bad = 0, last_hop = -1;
    for (int k = 0; k < AWARD_EACH_MS / 50; k++) {
        award_spot_t o;
        award_show_spot(&v, (intro + k) * 0.05 + 0.001, &o);
        if (k < AWARD_SPOT_AT[0]) { bad += o.beam >= 0.0f || o.hop != -1; continue; }
        bad += o.hop < last_hop;
        last_hop = o.hop;
        if (o.at < 0) { moving++; bad += o.k + 1 != AWARD_SPOT_AT[o.hop + 1]; continue; }
        bad += o.at != col[o.hop];
        if (k >= AWARD_SHOW_REVEAL) bad += o.at != 1;
    }
    T_EQ_INT(bad, 0);
    T_EQ_INT(moving, AWARD_SPOT_N - 1);
    v.rows = 1;                                                              /* 하나뿐: 처음부터 그 자리 */
    v.a[0].winners = 1;
    for (int k = AWARD_SPOT_AT[0]; k < AWARD_EACH_MS / 50; k++) {
        award_spot_t o;
        award_show_spot(&v, (intro + k) * 0.05 + 0.001, &o);
        T_CHECK(o.at == 0);
    }
}

/* 받아 둔 글자 가운데 s가 몇 번 나오는가 */
static int count_text(const ui_text_item_t *it, int n, const char *s)
{
    int k = 0;
    for (int i = 0; i < n; i++) if (it[i].kind == UI_HD_TEXT && strstr(it[i].s, s)) k++;
    return k;
}

int main(void)
{
    /* 크기는 셋 다 같고, 미니게임 한 판(잘하면 100점 근처)의 5분의 1이다 */
    T_EQ_INT(AWARD_POINTS, 20);
    T_EQ_INT(AWARD_KINDS, 3);

    /* 한 판의 기록: 아깝게 진 판은 10점 차 이하로 진 판이다(연장전에서 진 판은 0점 차). 이긴 판, 뛰지 않은 판은 세지 않는다 */
    award_stats_t a = everyone();
    award_note_round(&a, 1, 4, 0, 40, 50);           /* 10점 차로 졌다: 셈 */
    award_note_round(&a, 1, 2, 0, 39, 50);           /* 11점 차: 세지 않는다 */
    award_note_round(&a, 1, 9, 1, 50, 50);           /* 이겼다 */
    award_note_round(&a, 1, 1, 0, 50, 50);           /* 연장전에서 졌다(같은 점수로 진 것): 셈 */
    award_note_round(&a, 0, 30, 0, 49, 50);          /* 나가 있던 판: 콤보도, 진 판도 세지 않는다 */
    T_EQ_INT(a.close_losses, 2);
    T_EQ_INT(a.best_combo, 9);

    /* 셋이 다 받는 판 */
    award_stats_t st[3] = { everyone(), everyone(), everyone() };
    st[0].best_combo = 7;  st[1].best_combo = 3;  st[2].best_combo = 7;       /* 콤보왕: 0과 2가 같이 */
    st[0].close_losses = 0; st[1].close_losses = 2; st[2].close_losses = 1;  /* 아까워상: 1 */
    award_snap(&st[0], 100, 130);                    /* 마지막 미니게임: 0이 1을 앞질렀다 */
    award_snap(&st[1], 120, 125);
    award_snap(&st[2], 90, 95);
    awards_t r = awards_decide(st, 3);
    T_EQ_INT(r.n, 3);
    T_EQ_INT(r.a[0].kind, AWARD_CLOSE);              /* 공개 차례는 정해져 있다: 아까워상, 콤보왕, 막판 역전 */
    T_EQ_INT(r.a[1].kind, AWARD_COMBO);
    T_EQ_INT(r.a[2].kind, AWARD_LAST);
    T_EQ_INT(r.a[0].winners, 1 << 1);
    T_EQ_INT(r.a[0].stat, 2);
    T_EQ_INT(r.a[1].winners, (1 << 0) | (1 << 2));  /* 같으면 공동 수상 */
    T_EQ_INT(r.a[1].stat, 7);
    T_EQ_INT(r.a[2].winners, 1 << 0);
    T_EQ_INT(r.a[2].stat, 1);                        /* 앞지른 사람 수 */
    for (int k = 0; k < 3; k++) T_EQ_INT(r.a[k].points, AWARD_POINTS);
    T_EQ_INT(r.bonus[0], 2 * AWARD_POINTS);
    T_EQ_INT(r.bonus[1], AWARD_POINTS);
    T_EQ_INT(r.bonus[2], AWARD_POINTS);

    /* 받을 사람이 없는 상은 빼고 차례를 당긴다. 콤보가 AWARD_COMBO_MIN(3)보다 낮으면 콤보왕이 없다 */
    award_stats_t q[2] = { everyone(), everyone() };
    q[0].best_combo = 2; q[1].best_combo = 1;
    award_snap(&q[0], 50, 80);
    award_snap(&q[1], 60, 70);
    r = awards_decide(q, 2);
    T_EQ_INT(r.n, 1);
    T_EQ_INT(r.a[0].kind, AWARD_LAST);
    T_EQ_INT(r.a[0].winners, 1 << 0);
    T_EQ_INT(r.bonus[1], 0);

    /* 아무도 없으면 공개도 없다 */
    award_stats_t z[2] = { everyone(), everyone() };
    r = awards_decide(z, 2);
    T_EQ_INT(r.n, 0);
    T_EQ_INT(r.bonus[0] + r.bonus[1], 0);
    T_EQ_INT(awards_reveal_ms(0), 0);
    T_EQ_INT(awards_reveal_ms(1), AWARD_INTRO_MS + AWARD_EACH_MS);
    T_EQ_INT(awards_reveal_ms(3), AWARD_INTRO_MS + 3 * AWARD_EACH_MS);

    /* 판이 끝날 때 없는 사람(나갔다)은 받지 못하고, 막판 역전에서 앞지른 사람으로도 세지 않는다 */
    award_stats_t g[3] = { everyone(), everyone(), everyone() };
    g[0].in = 0;
    g[0].best_combo = 20; g[1].best_combo = 4; g[2].best_combo = 3;
    g[0].close_losses = 5;
    award_snap(&g[0], 200, 10);                      /* 나간 사람을 앞지른 것은 셈하지 않는다 */
    award_snap(&g[1], 50, 60);
    award_snap(&g[2], 40, 70);                       /* 2가 1을 앞질렀다 */
    r = awards_decide(g, 3);
    T_EQ_INT(r.n, 2);
    T_EQ_INT(r.a[0].kind, AWARD_COMBO);
    T_EQ_INT(r.a[0].winners, 1 << 1);
    T_EQ_INT(r.a[1].kind, AWARD_LAST);
    T_EQ_INT(r.a[1].winners, 1 << 2);
    T_EQ_INT(r.a[1].stat, 1);
    T_EQ_INT(r.bonus[0], 0);

    /* 막판 역전이 둘이면 더 많이 앞지른 사람. 같으면 둘 다 */
    award_stats_t m[4] = { everyone(), everyone(), everyone(), everyone() };
    award_snap(&m[0], 100, 100);
    award_snap(&m[1], 90, 101);                      /* 0을 앞질렀다: 1명 */
    award_snap(&m[2], 80, 102);                      /* 0과 1을 앞질렀다: 2명 */
    award_snap(&m[3], 70, 103);                      /* 0, 1, 2를 앞질렀다: 3명 */
    r = awards_decide(m, 4);
    T_EQ_INT(r.n, 1);
    T_EQ_INT(r.a[0].winners, 1 << 3);
    T_EQ_INT(r.a[0].stat, 3);
    award_snap(&m[3], 70, 79);                       /* 이제 3은 아무도 앞지르지 못했다 */
    award_snap(&m[1], 90, 102);                      /* 1은 0을 앞질렀다(2는 원래 1보다 아래였다): 1명 */
    award_snap(&m[2], 80, 101);                      /* 2도 0을 앞질렀다(1은 여전히 위): 1명 */
    r = awards_decide(m, 4);
    T_EQ_INT(r.a[0].stat, 1);                        /* 같은 수라서 둘이 공동 수상 */
    T_EQ_INT(r.a[0].winners, (1 << 1) | (1 << 2));

    /* 상 이름과 받는 기준 한 줄은 화면(240픽셀) 안에 들어간다 */
    for (int k = AWARD_CLOSE; k <= AWARD_LAST; k++) {
        T_CHECK(award_name(k)[0] != '\0');
        T_CHECK(ui_text_w(award_rule(k)) <= SCREEN_W - 8);
    }

    /* 공개 화면: 상의 이름과 받은 사람은 차례대로 뜸을 들인 뒤에 보인다. 받은 사람은 큰 픽셀 글자라 캔버스의 받은 사람 줄에
     * 그려지고, 읽는 글(기준, 근거, 아래 띠의 이름)은 받아 두는 글자로 간다. 아래 띠의 누적 점수는 보너스 전부터 센다 */
    canvas_t *c = canvas_new(SCREEN_W, SCREEN_H);
    award_view_t v;
    memset(&v, 0, sizeof v);
    v.rows = 3;
    v.name[0] = "MINSU"; v.name[1] = "JIHO"; v.name[2] = "DAEUN";
    v.before[0] = 300; v.before[1] = 280; v.before[2] = 250;
    v.me = 0;
    v.n = 2;
    v.a[0] = (award_t){ AWARD_CLOSE, 1 << 1, 2, AWARD_POINTS };
    v.a[1] = (award_t){ AWARD_COMBO, (1 << 0) | (1 << 2), 7, AWARD_POINTS };
    const ui_text_item_t *it;
    double intro = AWARD_INTRO_MS / 1000.0, each = AWARD_EACH_MS / 1000.0;
    ui_clear(c, C_BG);
    ui_text_capture_begin(c);
    award_show(c, &v, 0.1);                          /* 처음: 아래 띠의 이름만 있다 */
    int n = ui_text_capture_end(&it);
    T_EQ_INT(count_text(it, n, "JIHO"), 1);
    T_EQ_INT(count_text(it, n, "300"), 0);           /* 점수는 픽셀 글꼴(큰 숫자)이라 받아 두지 않는다 */
    T_EQ_INT(who_pixels(c), 0);
    ui_clear(c, C_BG);
    ui_text_capture_begin(c);
    award_show(c, &v, intro + 0.25);                 /* 첫 상의 뜸: 기준은 보이고 받은 사람은 아직 */
    n = ui_text_capture_end(&it);
    T_CHECK(count_text(it, n, award_rule(AWARD_CLOSE)) == 1);
    T_EQ_INT(count_text(it, n, "아깝게 진 판"), 0);
    T_EQ_INT(who_pixels(c), 0);
    ui_clear(c, C_BG);
    ui_text_capture_begin(c);
    award_show(c, &v, intro + each - 0.05);          /* 첫 상의 끝: 받은 사람(큰 글자)과 근거가 보인다 */
    n = ui_text_capture_end(&it);
    T_CHECK(who_pixels(c) > 20);
    T_EQ_INT(count_text(it, n, "아깝게 진 판 2번"), 1);
    T_EQ_INT(count_text(it, n, "JIHO"), 1);          /* 받아 두는 글자의 이름은 아래 띠의 것 하나뿐이다 */
    ui_clear(c, C_BG);
    ui_text_capture_begin(c);
    award_show(c, &v, intro + 2 * each - 0.05);      /* 둘째 상(공동 수상)의 끝 */
    n = ui_text_capture_end(&it);
    T_CHECK(who_pixels(c) > 20);
    T_EQ_INT(count_text(it, n, "공동 수상, 최고 콤보 7"), 1);
    /* 공개가 끝난 뒤, 상이 없을 때, 이름이 긴 4명일 때도 그린다(넘치지 않는다) */
    award_show(c, &v, 99.0);
    v.n = 0;
    award_show(c, &v, 0.5);
    v.n = 3;
    v.rows = 4;
    v.name[0] = v.name[1] = v.name[2] = v.name[3] = "가나다라마바사아";
    v.a[2] = (award_t){ AWARD_LAST, 0xF, 3, AWARD_POINTS };
    for (double t = 0.0; t < 10.0; t += 0.05) award_show(c, &v, t);
    canvas_free(c);
    spotlight();
    T_DONE();
}
