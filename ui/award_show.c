/* award_show.c : 랭킹 앞의 숨은 보너스 공개. 차례와 배치는 award_show.h에 적었다 */
#include "ui/award_show.h"
#include "ui/snd_cue.h"
#include "ui/ui_internal.h"

#include <stdio.h>
#include <string.h>

#define TICK_S     0.05       /* 한 틱(초). 화면은 초당 20장 */
#define TOP_Y      30         /* 머리의 "BONUS"(2배)의 위. 상을 공개하는 동안은 왼쪽 위에 작게 "BONUS 1/3"만 둔다 */
#define NAME_Y     8          /* 상 이름(2배)의 위 */
#define RULE_Y     40         /* 받는 기준 */
#define WHO_Y      AWARD_SHOW_WHO_Y    /* 받은 사람(2배). 아래 끝이 85다 */
#define STAT_Y     (WHO_Y + 30)        /* 근거가 이름 옆에 들어가지 않을 때 그 아래 줄 */
#define LINE_Y     101        /* 아래 띠의 위 선 */
#define ROW_NAME_Y 102        /* 아래 띠의 이름 */
#define ROW_SUM_Y  114        /* 아래 띠의 누적 점수(2배). 아래 끝이 133이다 */
#define SLIDE      4          /* 머리와 상 이름이 들어오는 틱. 이동안 흰색이다 */
#define FLASH      4          /* 받은 사람의 누적 점수가 흰색인 틱 */
#define COUNT      6          /* 누적 점수가 올라가는 틱 */

static color_t kind_col(int kind)
{
    return kind == AWARD_CLOSE ? C_CYAN : (kind == AWARD_COMBO ? C_ORANGE : C_PINK);
}

static double ease_out(double k)
{
    if (k < 0.0) k = 0.0;
    if (k > 1.0) k = 1.0;
    double r = 1.0 - k;
    return 1.0 - r * r * r;
}

/* 한글이 없는 글자열은 한글 줄의 영문과 같은 높이로 내린다 */
static void row_text(canvas_t *c, int x, int y, const char *s, color_t col)
{
    ui_text(c, x, ui_text_h(s) > UI_FONT_H ? y : y + UI_KFONT_LATIN_DY, s, col);
}

static void center_row(canvas_t *c, int cx, int y, const char *s, color_t col)
{
    row_text(c, cx - ui_text_w(s) / 2, y, s, col);
}

/* s를 너비 max_w에 들어가게 뒤에서부터 글자 단위로 자른다 */
static void fit(char *out, size_t cap, const char *s, int max_w)
{
    snprintf(out, cap, "%s", s ? s : "");
    while (out[0] && ui_text_w(out) > max_w) {
        size_t n = strlen(out);
        do n--; while (n > 0 && ((unsigned char)out[n] & 0xC0) == 0x80);
        out[n] = '\0';
    }
}

/* 받은 사람의 이름을 이어 쓴다. 한 줄에 다 들어가지 않으면 첫 사람 이름과 "외 N명" */
static void winners_text(char *out, size_t cap, const award_view_t *v, int rows, int winners)
{
    int total = 0, first = -1;
    out[0] = '\0';
    for (int i = 0; i < rows; i++) {
        if (!((winners >> i) & 1)) continue;
        if (first < 0) first = i;
        size_t len = strlen(out);
        snprintf(out + len, cap - len, "%s%s", total ? "   " : "", v->name[i] ? v->name[i] : "");
        total++;
    }
    if (ui_text_w(out) <= SCREEN_W - 8) return;
    char head[64];
    fit(head, sizeof head, v->name[first], SCREEN_W / 2);
    snprintf(out, cap, "%s 외 %d명", head, total - 1);
}

static void stat_text(char *out, size_t cap, const award_t *a, int joint)
{
    char s[48];
    if (a->kind == AWARD_CLOSE) snprintf(s, sizeof s, "아깝게 진 판 %d번", a->stat);
    else if (a->kind == AWARD_COMBO) snprintf(s, sizeof s, "최고 콤보 %d", a->stat);
    else snprintf(s, sizeof s, "%d명을 앞지름", a->stat);
    snprintf(out, cap, "%s%s", joint ? "공동 수상, " : "", s);
}

/* 머무는 틱: 4, 6, 9(느려진다), 버금 후보 6, 그다음 받는 사람(공개). 자리를 옮기는 틱은 한 틱(가운데에 한 장) */
const int AWARD_SPOT_AT[AWARD_SPOT_N] = { 4, 8, 14, 23, AWARD_SHOW_REVEAL };

int award_show_path(int rows, int winner, int col[AWARD_SPOT_N])
{
    if (rows <= 1 || winner < 0 || winner >= rows) {
        for (int i = 0; i < AWARD_SPOT_N; i++) col[i] = winner;
        return 1;
    }
    int d = winner + 1 < rows ? 1 : -1, q = winner;      /* 받는 사람에서 거꾸로 걷는다: 첫걸음이 버금 후보 */
    col[AWARD_SPOT_N - 1] = winner;
    for (int i = AWARD_SPOT_N - 2; i >= 0; i--) {
        if (q + d < 0 || q + d >= rows) d = -d;           /* 끝에서 되돌아온다 */
        q += d;
        col[i] = q;
    }
    return AWARD_SPOT_N;
}

/* 지금 상의 조명: 받는 사람(여럿이면 첫 사람)으로 가는 길 위의 자리 */
static void spot_path(award_spot_t *o)
{
    int win = -1;
    for (int i = 0; i < o->rows; i++) if ((o->winners >> i) & 1) { win = i; break; }
    if (win < 0 || o->k < AWARD_SPOT_AT[0]) return;
    int col[AWARD_SPOT_N], m = award_show_path(o->rows, win, col), j = 0;
    while (j + 1 < AWARD_SPOT_N && o->k >= AWARD_SPOT_AT[j + 1]) j++;
    o->hop = j;
    o->at = col[j];
    o->beam = (float)o->col_x[col[j]];
    if (m > 1 && j + 1 < AWARD_SPOT_N && o->k == AWARD_SPOT_AT[j + 1] - 1) {   /* 옮기는 틱: 두 자리의 가운데 */
        o->beam = 0.5f * (float)(o->col_x[col[j]] + o->col_x[col[j + 1]]);
        o->at = -1;
    }
}

void award_show_spot(const award_view_t *v, double t, award_spot_t *o)
{
    memset(o, 0, sizeof *o);
    o->cur = -1;
    o->beam = -1.0f;
    o->at = o->hop = -1;
    if (!v) return;
    int tick = t > 0.0 ? (int)(t / TICK_S + 1e-6) : 0;
    int intro = AWARD_INTRO_MS / 50, each = AWARD_EACH_MS / 50;
    int n = v->n < 0 ? 0 : (v->n > AWARD_KINDS ? AWARD_KINDS : v->n);
    o->rows = v->rows < 0 ? 0 : (v->rows > AWARD_SEATS ? AWARD_SEATS : v->rows);
    o->line_y = LINE_Y;
    o->name_y = ROW_NAME_Y;
    o->sum_y = ROW_SUM_Y;
    o->sum_h = SCREEN_H - ROW_SUM_Y;
    for (int i = 0; i < o->rows; i++) o->col_x[i] = (SCREEN_W / o->rows) * i + (SCREEN_W / o->rows) / 2;
    if (n == 0 || tick < intro) return;
    o->cur = (tick - intro) / each;
    if (o->cur >= n) o->cur = n - 1;
    o->k = tick - intro - o->cur * each;
    o->winners = v->a[o->cur].winners;
    char buf[16];
    const char *nm = award_name(v->a[o->cur].kind);
    snprintf(buf, sizeof buf, "+%d", v->a[o->cur].points);
    int w = compose_big_w(nm, 2), x0 = (SCREEN_W - w) / 2;
    o->plus_w = compose_big_w(buf, 2);
    o->plus_h = compose_big_h(buf, 2);
    o->plus_x = x0 + w + 6;
    if (o->plus_x + o->plus_w > SCREEN_W) o->plus_x = SCREEN_W - o->plus_w;
    o->plus_y = NAME_Y + (compose_big_h(nm, 2) - o->plus_h) / 2;
    spot_path(o);
}

void award_show(canvas_t *full, const award_view_t *v, double t)
{
    if (!full || !v) return;
    snd_cue_award(v, t);                             /* 받은 사람이 뜨는 틱에 "짠"(ui/snd_cue.h) */
    int tick = t > 0.0 ? (int)(t / TICK_S + 1e-6) : 0;
    int intro = AWARD_INTRO_MS / 50, each = AWARD_EACH_MS / 50;
    int rows = v->rows < 0 ? 0 : (v->rows > AWARD_SEATS ? AWARD_SEATS : v->rows);
    int n = v->n < 0 ? 0 : (v->n > AWARD_KINDS ? AWARD_KINDS : v->n);
    int cur = (n == 0 || tick < intro) ? -1 : (tick - intro) / each;
    if (cur >= n) cur = n - 1;
    int k = cur >= 0 ? tick - intro - cur * each : 0;     /* 지금 상이 들어온 뒤의 틱(공개가 끝난 뒤로도 는다) */
    char buf[160];

    if (cur < 0) {
        /* 머리: 위에서 내려온다 */
        int ty = TOP_Y - (int)(22.0 * (1.0 - ease_out((double)tick / SLIDE)));
        compose_big_text(full, (SCREEN_W - compose_big_w("BONUS", 2)) / 2, ty, "BONUS", tick < SLIDE ? C_WHITE : C_YELLOW, 2);
        if (n > 0 && tick >= SLIDE) center_row(full, SCREEN_W / 2, TOP_Y + 26, "숨겨 둔 보너스를 공개합니다", C_TEXT);
    } else {
        const award_t *a = &v->a[cur];
        const char *nm = award_name(a->kind);
        int w = compose_big_w(nm, 2), x0 = (SCREEN_W - w) / 2;
        snprintf(buf, sizeof buf, "BONUS %d/%d", cur + 1, n);         /* 왼쪽 위: 오른쪽은 커지는 "+20"의 자리다 */
        ui_text(full, 4, 2, buf, C_YELLOW);
        /* 상 이름: 오른쪽에서 들어온다 */
        compose_big_text(full, x0 + (int)(60.0 * (1.0 - ease_out((double)k / SLIDE))), NAME_Y, nm,
                         k < SLIDE ? C_WHITE : kind_col(a->kind), 2);
        if (k >= 2) center_row(full, SCREEN_W / 2, RULE_Y, award_rule(a->kind), C_TEXT);
        if (k < AWARD_SHOW_REVEAL) {
            /* 뜸: 점이 4틱마다 하나씩 는다 */
            static const char *const dots[] = { ".", ". .", ". . ." };
            if (k >= 4) center_row(full, SCREEN_W / 2, WHO_Y, dots[(k - 4) / 4 > 2 ? 2 : (k - 4) / 4], C_GRAY3);
        } else {
            int r = k - AWARD_SHOW_REVEAL, sc = r < FLASH ? 3 : 2, joint = 0;
            for (int i = 0; i < rows; i++) joint += (a->winners >> i) & 1;
            snprintf(buf, sizeof buf, "+%d", a->points);
            int px = x0 + w + 6, pw = compose_big_w(buf, sc);
            if (px + pw > SCREEN_W) px = SCREEN_W - pw;
            compose_big_text(full, px, NAME_Y + (compose_big_h(nm, 2) - compose_big_h(buf, sc)) / 2, buf,
                             r < FLASH ? C_WHITE : C_YELLOW, sc);
            /* 받은 사람은 크게, 근거는 그 옆에 작게. 옆에 들어가지 않으면 근거를 아래 줄에, 이름도 크게 들어가지 않으면
             * 이름을 작은 글로 쓴다 */
            char why[96];
            winners_text(buf, sizeof buf, v, rows, a->winners);
            stat_text(why, sizeof why, a, joint > 1);
            int bw = compose_big_w(buf, 2), bh = compose_big_h(buf, 2), ww = ui_text_w(why), gap = 8;
            color_t who_col = r < FLASH ? C_YELLOW : C_WHITE;
            if (bw + gap + ww <= SCREEN_W - 8) {
                int x = (SCREEN_W - bw - gap - ww) / 2;
                compose_big_text(full, x, WHO_Y, buf, who_col, 2);
                row_text(full, x + bw + gap, WHO_Y + (bh - UI_KFONT_H) / 2, why, C_GRAY3);
            } else {
                if (bw <= SCREEN_W - 8) compose_big_text(full, (SCREEN_W - bw) / 2, WHO_Y, buf, who_col, 2);
                else center_row(full, SCREEN_W / 2, WHO_Y + 8, buf, C_WHITE);
                center_row(full, SCREEN_W / 2, STAT_Y, why, C_GRAY3);
            }
        }
    }

    /* 아래 띠: 참가자마다 이름과 누적 점수. 상이 공개되면 받은 사람의 점수가 올라간다 */
    if (rows == 0) return;
    award_spot_t sp;                                 /* 오가는 조명 밑의 이름은 노랗게(글자 칸 화면에서도 보인다) */
    award_show_spot(v, t, &sp);
    int lit = sp.cur >= 0 && sp.k < AWARD_SHOW_REVEAL ? sp.at : -1;
    ui_line(full, 4, LINE_Y, SCREEN_W - 5, LINE_Y, C_GRAY1);
    int col_w = SCREEN_W / rows;
    for (int i = 0; i < rows; i++) {
        int cx = col_w * i + col_w / 2, sum = v->before[i], flash = 0, fresh = 0;
        for (int j = 0; j < n; j++) {
            if (!((v->a[j].winners >> i) & 1)) continue;
            int at = intro + j * each + AWARD_SHOW_REVEAL;       /* 그 상의 받은 사람이 뜨는 틱 */
            if (tick < at) continue;
            sum += (int)((double)v->a[j].points * ease_out((double)(tick - at) / COUNT) + 0.5);
            if (tick < at + FLASH) flash = 1;
            if (j == cur) fresh = 1;
        }
        fit(buf, sizeof buf, v->name[i], col_w - 4);
        center_row(full, cx, ROW_NAME_Y, buf, i == lit ? C_YELLOW : (i == v->me ? C_WHITE : C_GRAY3));
        snprintf(buf, sizeof buf, "%d", sum);
        int sc = compose_big_w(buf, 2) <= col_w - 2 ? 2 : 1;
        compose_big_text(full, cx - compose_big_w(buf, sc) / 2, ROW_SUM_Y + (sc == 2 ? 0 : 6), buf,
                         flash ? C_WHITE : (fresh ? C_YELLOW : (i == v->me ? C_WHITE : C_GRAY3)), sc);
    }
}
