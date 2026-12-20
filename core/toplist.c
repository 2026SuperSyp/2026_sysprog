/* 역대 순위를 메시지에 담고 화면에 그린다. */
#include "core/toplist.h"
#include "ui/ui_internal.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

_Static_assert(RANKING_NAME_LEN == PROTO_NAME_LEN, "이름 길이가 같아야 그대로 옮길 수 있다");

int toplist_load(top_msg_t *m, const char *path, const rank_rec_t *just, int n_just)
{
    rank_rec_t top[PROTO_TOP_N];
    int n = ranking_load_top(path, top, PROTO_TOP_N);
    if (n < 0) return -1;
    memset(m, 0, sizeof *m);
    for (int i = 0; i < n; i++) {
        m->score[i] = top[i].score;
        memcpy(m->name[i], top[i].name, PROTO_NAME_LEN);
        for (int k = 0; just && k < n_just; k++)
            if (top[i].when == just[k].when && top[i].score == just[k].score &&
                strncmp(top[i].name, just[k].name, RANKING_NAME_LEN - 1) == 0) m->fresh[i] = 1;
    }
    m->n = (uint8_t)n;
    return 0;
}

/* ---- 그리기 ------------------------------------------------------------------ */
#define HEAD_H     11                /* 가름선 1, 빈 줄 1, 제목 8, 빈 줄 1 */
/* 줄 간격. 자리가 모자라면 TIGHT로 줄인다. 한글 이름이 하나라도 있으면 한글 글자 높이(12)로 잡는다.
 * 영문 높이(8)로 잡으면 한글 이름이 아래 줄과 겹친다 */
#define ROW_LOOSE(h) ((h) + 1)
#define ROW_TIGHT(h) (h)
#define ONE_X      20                /* 한 단일 때의 왼쪽 끝. 기본 랭킹 화면의 줄과 맞춘다 */
#define ONE_NAME_W (15 * UI_FONT_W)
#define TWO_X      3                 /* 두 단일 때의 왼쪽 끝 */
#define TWO_STEP   120               /* 단과 단 사이 */
#define TWO_NAME_W (10 * UI_FONT_W)

/* 이름을 가로 max_w 픽셀 안에 들어오게 뒤에서부터 글자 단위로 줄인다. */
static void fit_name(char out[PROTO_NAME_LEN], const char *name, int max_w)
{
    size_t len = strnlen(name, PROTO_NAME_LEN - 1);
    memcpy(out, name, len);
    out[len] = '\0';
    while (len > 0 && ui_text_w(out) > max_w) {
        len--;
        while (len > 0 && ((unsigned char)out[len] & 0xC0) == 0x80) len--;   /* UTF-8 글자의 뒤쪽 바이트 */
        out[len] = '\0';
    }
}

/* ---- 새 기록 줄 오르기 ----
 * 처음 차례: 새 기록(fresh)이 아닌 줄을 순위대로 두고 그 밑에 새 기록 줄을 순위대로 둔다. 새 기록 줄은 순위가 높은 것부터
 * 하나씩 제자리까지 한 줄씩 앞지르며 오른다(새 기록끼리는 엇갈리지 않는다). ord[칸] = 줄 번호. 앞지르기 수를 돌려준다 */
static int climb_plan(const top_msg_t *m, int n, int ord[PROTO_TOP_N])
{
    int k = 0, total = 0;
    for (int i = 0; i < n; i++) if (!m->fresh[i]) ord[k++] = i;
    for (int i = 0; i < n; i++) if (m->fresh[i]) { total += k - i; ord[k++] = i; }
    return total;
}

static int climb_n(const top_msg_t *m) { return m->n > PROTO_TOP_N ? PROTO_TOP_N : m->n; }

/* t의 틱: 오르기 전이면 음수 */
static int climb_tick(double t) { return (int)floor((t - TOPLIST_CLIMB_AT) / 0.05 + 1e-6); }

int toplist_climb_total(const top_msg_t *m)
{
    int ord[PROTO_TOP_N];
    return m ? climb_plan(m, climb_n(m), ord) : 0;
}

int toplist_climb_started(const top_msg_t *m, double t)
{
    int total = toplist_climb_total(m), k = climb_tick(t);
    if (total <= 0 || k < 0) return 0;
    return k / TOPLIST_CLIMB_TICKS + 1 < total ? k / TOPLIST_CLIMB_TICKS + 1 : total;
}

/* 줄마다 지금 있는 칸(소수면 옮기는 중). 오를 것이 없거나 t가 음수면 제 순위의 칸 */
void toplist_climb_pos(const top_msg_t *m, int n, double t, float pos[PROTO_TOP_N])
{
    int ord[PROTO_TOP_N], total = climb_plan(m, n, ord), k = climb_tick(t);
    for (int i = 0; i < n; i++) pos[i] = (float)i;
    if (total <= 0 || t < 0.0) return;
    int done = k < 0 ? 0 : k / TOPLIST_CLIMB_TICKS, q = k < 0 ? 0 : k % TOPLIST_CLIMB_TICKS;
    float u = k < 0 ? 0.0f : (q >= 2 ? 1.0f : (float)(q + 1) / 3.0f);   /* 한 줄 앞지르기: 세 장에 옮기고 한 장 쉰다 */
    if (u >= 1.0f) { done++; u = 0.0f; }
    if (done >= total) return;
    int d = 0, mv = -1;
    for (int f = 0; f < n && mv < 0; f++) {
        if (!m->fresh[f]) continue;
        int p = 0;
        while (ord[p] != f) p++;
        while (p > f) {
            if (d == done) { mv = p; break; }
            int tmp = ord[p - 1]; ord[p - 1] = ord[p]; ord[p] = tmp;
            p--;
            d++;
        }
    }
    for (int s = 0; s < n; s++) pos[ord[s]] = (float)s;
    if (mv > 0) {                                    /* 오르는 줄은 위로, 앞질린 줄은 아래로 미끄러진다 */
        pos[ord[mv]] = (float)mv - u;
        pos[ord[mv - 1]] = (float)(mv - 1) + u;
    }
}

void toplist_draw(canvas_t *full, const top_msg_t *m, int y0, int y1, int mark_fresh)
{
    toplist_draw_at(full, m, y0, y1, mark_fresh, -1.0);
}

void toplist_draw_at(canvas_t *full, const top_msg_t *m, int y0, int y1, int mark_fresh, double t)
{
    static const char title[] = "ALL-TIME TOP 10", none[] = "NO RECORDS YET";
    char buf[PROTO_NAME_LEN];
    if (!full || !m) return;
    int n = m->n > PROTO_TOP_N ? PROTO_TOP_N : m->n, wide = 0;
    for (int i = 0; i < n && !wide; i++) {
        char nm[PROTO_NAME_LEN];
        size_t len = strnlen(m->name[i], PROTO_NAME_LEN - 1);
        memcpy(nm, m->name[i], len);
        nm[len] = '\0';
        wide = ui_text_h(nm) > UI_FONT_H;
    }
    int glyph_h = wide ? UI_KFONT_H : UI_FONT_H, dy = wide ? UI_KFONT_LATIN_DY : 0;
    int room = y1 - y0 - HEAD_H, row_h = ROW_LOOSE(glyph_h), cols = 1;
    if (room < ROW_TIGHT(glyph_h)) return;           /* 제목과 한 줄도 들어가지 않는 띠 */
    /* 넉넉한 줄 간격의 한 단, 좁은 간격의 한 단, 두 단의 순서로 들어가는 것을 고른다 */
    if (n > room / ROW_LOOSE(glyph_h)) {
        if (n <= room / ROW_TIGHT(glyph_h)) row_h = ROW_TIGHT(glyph_h);
        else {
            cols = 2;
            if (n > 2 * (room / ROW_LOOSE(glyph_h))) row_h = ROW_TIGHT(glyph_h);
        }
    }
    int per_col = room / row_h;
    if (n > cols * per_col) n = cols * per_col;
    int name_w = cols == 1 ? ONE_NAME_W : TWO_NAME_W;

    ui_line(full, ONE_X, y0, SCREEN_W - 1 - ONE_X, y0, C_GRAY1);
    ui_text(full, (SCREEN_W - ui_text_w(title)) / 2, y0 + 2, title, C_YELLOW);
    if (n == 0) {
        ui_text(full, (SCREEN_W - ui_text_w(none)) / 2, y0 + HEAD_H, none, C_GRAY2);
        return;
    }
    /* 새 기록 줄 오르기: 다 보이는 표(줄이 잘리지 않았다)에서만. 줄마다 지금 칸, 오르는 줄은 맨 나중에 그린다 */
    float pos[PROTO_TOP_N];
    int draw_ord[PROTO_TOP_N];
    for (int i = 0; i < n; i++) pos[i] = (float)i;
    if (mark_fresh && t >= 0.0 && n == climb_n(m)) toplist_climb_pos(m, n, t, pos);
    for (int i = 0, a = 0, b = n - 1; i < n; i++) {
        int moving = pos[i] != (float)(int)pos[i] || (m->fresh[i] && pos[i] != (float)i);
        if (moving) draw_ord[b--] = i; else draw_ord[a++] = i;
    }
    for (int j = 0; j < n; j++) {
        int i = draw_ord[j], s0 = (int)floorf(pos[i]), s1 = s0 + 1 < n ? s0 + 1 : s0;
        float f = pos[i] - (float)s0;
        int xa = cols == 1 ? ONE_X : TWO_X + (s0 / per_col) * TWO_STEP, ya = y0 + HEAD_H + (s0 % per_col) * row_h;
        int xb = cols == 1 ? ONE_X : TWO_X + (s1 / per_col) * TWO_STEP, yb = y0 + HEAD_H + (s1 % per_col) * row_h;
        if (xa != xb) { xb = f < 0.5f ? xa : xb; yb = f < 0.5f ? ya : yb; xa = xb; ya = yb; }   /* 단을 건널 때는 미끄러지지 않고 옮긴다 */
        int x = (int)lroundf((float)xa + (float)(xb - xa) * f), y = (int)lroundf((float)ya + (float)(yb - ya) * f);
        int fresh = mark_fresh && m->fresh[i];
        int score = m->score[i] > 99999 ? 99999 : (m->score[i] < -9999 ? -9999 : m->score[i]);
        color_t col = fresh ? C_WHITE : (pos[i] != (float)(int)pos[i] ? C_GRAY1 : C_GRAY3);   /* 앞질리는 줄은 지나가는 동안 흐리게 */

        /* 한글이 있는 줄에서는 영문과 숫자를 한글 글자의 가운데에 맞춰 조금 내린다(ui_text가 한 글자열 안에서 하는 것과 같다).
         * 순위 숫자는 지금 칸의 것이다(오르는 줄의 숫자가 한 칸마다 바뀐다) */
        snprintf(buf, sizeof buf, "%2d", (int)lroundf(pos[i]) + 1);
        ui_text(full, x, y + dy, buf, col);
        fit_name(buf, m->name[i], name_w);
        ui_text(full, x + 3 * UI_FONT_W, ui_text_h(buf) > UI_FONT_H ? y : y + dy, buf, col);
        snprintf(buf, sizeof buf, "%5d", score);
        ui_text(full, x + 4 * UI_FONT_W + name_w, y + dy, buf, col);
        if (fresh && cols == 1) ui_text(full, x + 10 * UI_FONT_W + name_w, y + dy, "NEW", C_GOOD);
    }
}
