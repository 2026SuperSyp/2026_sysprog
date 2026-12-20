/* 기본 화면. 글자 위주로 찍고, 판정과 랭킹에는 움직임을 조금 넣는다.
 * screens/ 안에 같은 이름의 함수를 만들면 그쪽이 쓰인다(약한 심볼).
 *
 * 이름과 스테이지 제목은 한글일 수 있다. 그래서 목록은 줄 간격을 한글 높이에 맞추고,
 * 이름, 점수 같은 조각을 정해진 x에 따로 찍는다(한글은 글자 수와 바이트 수가 달라서
 * 빈칸으로 폭을 맞출 수 없다).
 *
 * 움직임은 받은 t로만 정한다(screen.h). 색종이의 자리도 조각 번호를 섞은 수와 t로 계산한다. */
#include "screen.h"
#include "core/toplist.h"
#include "ui/ui_internal.h"
#include "ui/fx_end.h"
#include "ui/guide.h"

#include <stdio.h>

#define WEAK __attribute__((weak))

/* 코어는 기본 화면의 빈 자리에 역대 순위를 덧그린다. 팀원이 같은 이름의 화면을 만들었으면
 * 그 배치를 모르므로 덧그리면 안 된다. 그래서 기본 화면이 불렸는지를 여기서 알려 준다. */
static int drew;
int default_screen_drew(void)
{
    int was = drew;
    drew = 0;
    return was;
}

static void center(canvas_t *c, int y, const char *s, color_t col)
{
    ui_text(c, (SCREEN_W - ui_text_w(s)) / 2, y, s, col);
}

/* 목록의 한 줄에 글자열을 놓는다. 영문만 있는 조각은 한글 줄의 영문과 같은 높이로 내린다. */
static void row_text(canvas_t *c, int x, int y, const char *s, color_t col)
{
    ui_text(c, x, ui_text_h(s) > UI_FONT_H ? y : y + UI_KFONT_LATIN_DY, s, col);
}

/* row_text와 같고 오른쪽 끝을 x1에 맞춘다 */
static void row_text_r(canvas_t *c, int x1, int y, const char *s, color_t col)
{
    row_text(c, x1 - ui_text_w(s), y, s, col);
}

/* n줄을 top부터 bottom 앞까지 놓을 때의 줄 간격.
 * 14픽셀이면 한글 줄 사이가 두 픽셀 비고, 12픽셀이면 위아래 줄이 맞닿는다.
 * 그래도 넘치면 영문용 간격(tight)으로 좁힌다. 그때는 한글 이름끼리 겹친다. */
static int row_pitch(int n, int top, int bottom, int tight)
{
    if (top + (n - 1) * 14 + UI_KFONT_H <= bottom) return 14;
    if (top + (n - 1) * UI_KFONT_H + UI_KFONT_H <= bottom) return UI_KFONT_H;
    return tight;
}

/* ---- 움직임에 쓰는 것 ---- */
/* 수 셋을 고르게 섞은 수. 색종이 조각마다의 자리, 빠르기, 색을 정한다 */
static uint32_t mix(uint32_t x, uint32_t y, uint32_t f)
{
    uint32_t h = (x * 73856093u) ^ (y * 19349663u) ^ (f * 83492791u);
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    return h;
}

/* 0~1로 자른 진행도 */
static double prog(double t, double from, double len)
{
    double k = (t - from) / len;
    return k < 0.0 ? 0.0 : (k > 1.0 ? 1.0 : k);
}

/* 빨리 움직이다가 끝에서 느려진다(0~1 -> 0~1) */
static double ease_out(double k)
{
    double r = 1.0 - k;
    return 1.0 - r * r * r;
}

static int round_i(double v) { return (int)(v < 0.0 ? v - 0.5 : v + 0.5); }

static const color_t confetti_col[] = { C_RED, C_ORANGE, C_YELLOW, C_GREEN, C_CYAN, C_BLUE, C_PURPLE, C_PINK };

/* 색종이 한 조각. 2x1과 1x2를 번갈아 그려 팔랑이게 한다. y_max 아래와 화면 밖은 그리지 않는다 */
static void confetti_piece(canvas_t *c, double x, double y, double t, uint32_t h, int y_max)
{
    int phase = (int)(t * 10.0 + (double)(h % 4)) % 4;
    int ix = (int)x + (phase == 1) - (phase == 3), iy = (int)y;
    if (iy < 0 || iy >= y_max || ix < 0 || ix >= SCREEN_W) return;
    ui_rect(c, ix, iy, phase % 2 ? 2 : 1, phase % 2 ? 1 : 2, confetti_col[(h >> 24) % 8]);
}

/* ---- 로비 ---- */
WEAK void screen_lobby(canvas_t *full, const lobby_state_t *s)
{
    drew = 1;
    char buf[64];
    int n = s->n < 8 ? s->n : 8;
    int pitch = row_pitch(n, 22, 120, 10);
    ui_clear(full, C_BG);
    center(full, 8, "SUPER SYSPROG PARTY", C_YELLOW);
    int n_ready = 0, me_ready = 0, me_host = 0;
    for (int i = 0; i < n; i++) {
        int y = 22 + i * pitch;
        color_t col = i == s->me ? C_WHITE : C_GRAY3;
        if (i == s->me) row_text(full, 30, y, ">", col);
        row_text(full, 42, y, s->p[i].name, col);
        snprintf(buf, sizeof buf, "%s%s", s->p[i].ready ? "준비" : "대기", s->p[i].is_host ? "  방장" : "");
        row_text(full, 138, y, buf, s->p[i].ready && i != s->me ? C_GOOD : col);
        n_ready += s->p[i].ready != 0;
        if (i == s->me) { me_ready = s->p[i].ready; me_host = s->p[i].is_host; }
    }
    /* 맨 아래: 지금 무엇을 누르면 되는지(ui/guide.h). 눌러야 하면 0.5초마다 노랑과 흰색을 오간다. 자리가 남으면 나가는 키도 */
    guide_t g = guide_lobby(s->me >= 0 && s->me < n, me_ready, me_host, n_ready, n);
    char say[96];
    guide_text(&g, say, sizeof say);
    color_t gc = g.tone == GUIDE_PRESS ? ((int)(s->t * 2) % 2 == 0 ? C_YELLOW : C_WHITE) : C_GRAY3;
    const char *quit = "Q 나가기";
    if (g.tone == GUIDE_NONE) {
        center(full, 120, quit, C_GRAY3);
    } else if (ui_text_w(say) + 16 + ui_text_w(quit) <= SCREEN_W - 8) {
        int x = (SCREEN_W - ui_text_w(say) - 16 - ui_text_w(quit)) / 2;
        ui_text(full, x, 120, say, gc);
        ui_text(full, x + ui_text_w(say) + 16, 120, quit, C_GRAY2);
    } else {
        center(full, 120, say, gc);
    }
}

/* ---- 판정 ----
 * 3초 동안의 순서(아래의 초는 화면이 3초 떠 있을 때다. 판정이 더 짧으면 그만큼 빨리 돌린다):
 *   0     ~ 0.6   점수가 0부터 빠르게 올라간다(참가자와 초파리 모두). 줄은 왼쪽에서 미끄러져 들어온다
 *   0.65          승패가 뜬다. 이겼으면 "WIN!"이 크게 내리꽂히고 잠깐 흔들리며 색종이가 터진다. 졌으면 "LOSE"가 조용히 내려앉는다
 *   0.95          내 승패 아래에 "부활!", "아슬아슬!"(3점 차 이하로 이겼다), "N연승!"(2연승부터),
 *                 "연장전 패"(초파리와 같은 점수인데 졌다: 연장전에서 먼저 1점을 내줬다, core/late.h)
 *   1.1   ~ 1.97  내 보너스가 한 줄씩(0.18초 간격) 오른쪽에 뜨고 마지막에 합계. 줄마다의 "+N"도 그때 뜬다
 *   2.0   ~       다 보인 채로 멈춰 있다(색종이도 그 전에 다 떨어진다)
 * 화면 배치: 맨 위 스테이지 제목, 왼쪽(보너스가 없으면 가운데)에 내 승패, 오른쪽에 내 보너스, 아래에 초파리 점수와 줄들 */
#define V_DESIGN    3.0       /* 아래 때들은 이 길이(초)를 기준으로 정했다 */
#define V_COUNT     0.6       /* 점수를 세는 시간 */
#define V_SLAM      0.65      /* 승패가 뜨는 때 */
#define V_TAGS      0.95      /* 부활, 아슬아슬, 연승이 뜨는 때 */
#define V_LINES     1.1       /* 보너스 첫 줄이 뜨는 때 */
#define V_GAP       0.18      /* 보너스 줄 사이. 넷과 합계가 V_STILL 전에 다 들어온다(1.1 + 4 x 0.18 + 0.15 = 1.97) */
#define V_STILL     2.0       /* 이때부터는 움직이는 것이 없다 */
#define V_ROW_TOP   93        /* 줄들의 위치(줄이 3개 이하일 때) */
#define V_PITCH     13
#define V_HEAD_Y    18        /* 내 승패(3배 글자)의 위 */
#define V_TAG_Y     51
#define V_PANEL_X   134       /* 보너스 칸 */
#define V_PANEL_Y   15
#define V_LPITCH    13        /* 보너스 줄 사이(한글 줄 사이가 한 픽셀 빈다) */
#define CLOSE_WIN   3         /* 이만큼 이하의 점수 차로 이기면 "아슬아슬!" */

/* 색종이: 내 승패 자리에서 위로 터져 나와 떨어지는 것과 위에서 떨어지는 것. a는 터진 뒤 지난 초다.
 * 빠르기를 골라 두어서 1.3초 안에 모두 화면 아래나 옆으로 나간다 */
static void verdict_confetti(canvas_t *c, int cx, int cy, double a)
{
    for (int i = 0; i < 44; i++) {
        uint32_t h = mix((uint32_t)i, 17u, 5u);
        double s = a - (double)(h % 4) * 0.04;                       /* 조금씩 늦게 터지는 조각도 있다 */
        if (s < 0.0) continue;
        double vx = (double)((h >> 4) % 241) - 120.0;                /* 초당 -120 ~ 120 픽셀 */
        double vy = -40.0 - (double)((h >> 12) % 111);               /* 초당 40 ~ 150 픽셀 위로 */
        confetti_piece(c, cx + vx * s, cy + vy * s + 200.0 * s * s, s, h, SCREEN_H);
    }
    for (int i = 0; i < 30; i++) {
        uint32_t h = mix((uint32_t)i, 29u, 11u);
        double x = (double)(h % SCREEN_W), y = -(double)((h >> 8) % 30);
        double v = 130.0 + (double)((h >> 16) % 60);                 /* 초당 130 ~ 190 픽셀 아래로 */
        confetti_piece(c, x, y + v * a, a, h, SCREEN_H);
    }
}

/* 내 승패. 이기면 6배에서 3배로 줄어들며 내리꽂히고(흰색으로 번쩍), 몇 장 동안 좌우로 흔들린다.
 * 지면 위에서 조금 내려앉으며 회색에서 빨강이 된다. 관전자에게는 "RESULT"를 같은 식으로 조용히 띄운다 */
static void verdict_headline(canvas_t *c, const char *s, int cx, int win, color_t col, double te)
{
    int k = (int)((te - V_SLAM) * 20.0);                             /* 뜬 뒤 몇 장째인가(한 장 0.05초) */
    if (te < V_SLAM) return;
    if (win) {
        int scale = k < 3 ? 6 - k : 3, dx = 0;
        if (k >= 3 && k < 9) dx = (k % 2 ? 3 : -3) * (9 - k) / 6;  /* 내려앉은 뒤 잦아드는 흔들림 */
        int w = compose_big_w(s, scale), h = compose_big_h(s, scale);
        int cy = V_HEAD_Y + compose_big_h(s, 3) / 2, x = cx - w / 2 + dx;
        compose_big_text(c, x < 0 ? 0 : x, cy - h / 2, s, k == 3 ? C_WHITE : col, scale);    /* 크게 뜰 때 왼쪽 끝을 넘지 않게 */
        if (k >= 3 && k < 5) {                                       /* 내려앉는 순간 양옆에 짧은 선 */
            int x0 = cx - compose_big_w(s, 3) / 2 - 4, x1 = cx + compose_big_w(s, 3) / 2 + 4;
            for (int i = 0; i < 3; i++) {
                int y = cy - 8 + i * 8, len = 10 - (k - 3) * 4 - (i == 1 ? 0 : 3);
                ui_line(c, x0 - len, y, x0, y, C_WHITE);
                ui_line(c, x1, y, x1 + len, y, C_WHITE);
            }
        }
    } else {
        int dy = k < 2 ? -4 + k * 2 : 0;                             /* 맨 위의 스테이지 제목(한글 12줄)에 닿지 않는 데서 */
        compose_big_text(c, cx - compose_big_w(s, 3) / 2, V_HEAD_Y + dy, s, k < 2 ? C_GRAY2 : col, 3);
    }
}

WEAK void screen_result(canvas_t *full, const round_result_t *r)
{
    drew = 1;
    char buf[64];
    int n = r->n < 8 ? r->n : 8;
    int me = r->me >= 0 && r->me < n ? r->me : -1;
    /* 판정이 3초보다 짧으면(검사용 --fast) 그만큼 빨리 돌려 끝 모습이 보이게 한다 */
    double te = r->dur > 0.0 && r->dur < V_DESIGN ? r->t * V_DESIGN / r->dur : r->t;
    ui_clear(full, C_BG);

    /* 줄들의 자리. 3줄까지는 아래에 13픽셀 간격으로, 더 많으면(혼자 해 보기의 많은 인원) 간격을 좁혀 위로 늘린다 */
    int pitch = V_PITCH, top = V_ROW_TOP;
    if (n > 3) {
        pitch = (SCREEN_H - 2 - 64) / n;
        if (pitch > V_PITCH) pitch = V_PITCH;
        if (pitch < 8) pitch = 8;
        top = SCREEN_H - 2 - n * pitch;
    }
    int fly_y = top - 11;

    /* 내 보너스의 줄들 */
    struct { char s[32]; int v; color_t col; } line[5];
    int n_lines = 0, sum = 0;
    if (me >= 0) {
        if (r->bonus_comeback[me] > 0) {
            snprintf(line[n_lines].s, sizeof line[n_lines].s, "역전승");
            line[n_lines].col = C_CYAN;
            sum += line[n_lines++].v = r->bonus_comeback[me];
        }
        if (r->bonus_perfect[me] > 0) {
            snprintf(line[n_lines].s, sizeof line[n_lines].s, "퍼펙트");
            line[n_lines].col = C_GOOD;
            sum += line[n_lines++].v = r->bonus_perfect[me];
        }
        if (r->bonus_fever[me] > 0) {
            snprintf(line[n_lines].s, sizeof line[n_lines].s, "피버 X%d", r->max_combo[me]);
            line[n_lines].col = C_ORANGE;
            sum += line[n_lines++].v = r->bonus_fever[me];
        }
        if (r->bonus_streak[me] > 0) {
            snprintf(line[n_lines].s, sizeof line[n_lines].s, "%d연승", r->streak[me]);
            line[n_lines].col = C_PINK;
            sum += line[n_lines++].v = r->bonus_streak[me];
        }
    }
    /* 보너스 칸이 초파리 점수 위에 들어가는가(넷과 합계). 줄이 많아 자리가 없으면 줄마다의 "+N"만 쓴다 */
    int panel = n_lines > 0 && fly_y >= V_PANEL_Y + 4 * V_LPITCH + 2 + UI_KFONT_H + 1;
    int cx = panel ? V_PANEL_X / 2 : SCREEN_W / 2;                   /* 내 승패의 가로 가운데 */
    int win = me >= 0 && r->passed[me];
    int chase = fx_end_chase(r);                                     /* 보스전 1페이즈(추격): 물렸는가와 3D 싸움 체력만 */
    double row_bonus_at = V_LINES + (panel ? n_lines : 0) * V_GAP;  /* 줄마다의 "+N"이 뜨는 때(내 합계와 같이) */

    /* 색종이(이겼을 때). 글자보다 먼저 그려 글자를 가리지 않게 한다 */
    if (win && te >= V_SLAM && te < V_STILL)
        verdict_confetti(full, cx, V_HEAD_Y + 15, te - V_SLAM);

    /* 내 승패와 그 아래의 짧은 말. 크게 내리꽂히는 몇 장 동안 제목에 닿으므로 제목을 그 뒤에 그려 위에 둔다 */
    if (chase) {                                                     /* 한글 머리말(안 물렸어요! / 물렸어요...)을 두 배로 */
        if (te >= V_SLAM) {
            const char *s = fx_end_head(r);
            compose_big_text(full, cx - compose_big_w(s, 2) / 2, V_HEAD_Y + 1, s, me < 0 ? C_CYAN : (win ? C_GOOD : C_BAD), 2);
        }
    } else if (me >= 0)
        verdict_headline(full, win ? "WIN!" : "LOSE", cx, win, win ? C_GOOD : C_BAD, te);
    else
        verdict_headline(full, "RESULT", cx, 0, C_CYAN, te);
    center(full, 2, chase ? FX_END_CHASE_SUB : (r->stage_name ? r->stage_name : ""), C_YELLOW);
    if (chase && te >= V_TAGS && V_TAG_Y + 12 <= fly_y) {            /* 다음 단계: 이제 3D 싸움! */
        char next[128];
        fx_end_reason(r, next, sizeof next);
        center(full, V_TAG_Y, next, C_TEXT);
    }
    if (me >= 0 && !chase && te >= V_TAGS && V_TAG_Y + 12 <= fly_y) {
        const char *tag[3];
        color_t tcol[3];
        char streak[24];
        int nt = 0, w = 0;
        int margin = round_i((double)r->score[me]) - round_i((double)r->fly_score);
        if (r->revived[me]) { tag[nt] = "부활!"; tcol[nt++] = C_ORANGE; }
        if (win && margin <= CLOSE_WIN) { tag[nt] = "아슬아슬!"; tcol[nt++] = C_WARN; }
        if (!win && margin == 0) { tag[nt] = "연장전 패"; tcol[nt++] = C_GRAY3; }   /* 비긴 뒤 연장전에서 먼저 1점을 내줬다 */
        if (r->streak[me] >= 2) {
            snprintf(streak, sizeof streak, "%d연승!", r->streak[me]);
            tag[nt] = streak;
            tcol[nt++] = C_PINK;
        }
        for (int i = 0; i < nt; i++) w += ui_text_w(tag[i]) + (i ? 8 : 0);
        int k = (int)((te - V_TAGS) * 20.0), x = cx - w / 2;
        for (int i = 0; i < nt; i++) {                               /* 처음 두 장은 흰색으로 두 픽셀 뛰어오른다 */
            ui_text(full, x, V_TAG_Y - (k < 2 ? 2 - k : 0), tag[i], k < 2 ? C_WHITE : tcol[i]);
            x += ui_text_w(tag[i]) + 8;
        }
    }

    /* 내 보너스: 한 줄씩 오른쪽에서 미끄러져 들어온다. 막 뜬 줄은 한 장 동안 흰색이다 */
    if (panel && te >= V_LINES) {
        int bottom = V_PANEL_Y + n_lines * V_LPITCH + 2 + UI_KFONT_H;   /* 합계 줄의 아래 */
        ui_rect(full, V_PANEL_X, V_PANEL_Y - 1, SCREEN_W - 2 - V_PANEL_X, bottom - V_PANEL_Y + 1, CX_SLATE);
        for (int i = 0; i <= n_lines; i++) {
            double at = V_LINES + i * V_GAP;
            if (te < at) break;
            int dx = round_i(30.0 * (1.0 - ease_out(prog(te, at, 0.15)))), fresh = te < at + 0.05;
            int y = V_PANEL_Y + i * V_LPITCH + (i == n_lines ? 2 : 0);
            if (i == n_lines) {                                      /* 합계 */
                ui_line(full, V_PANEL_X + 3, y - 2, SCREEN_W - 6, y - 2, C_GRAY2);
                row_text(full, V_PANEL_X + 4 + dx, y, "합계", fresh ? C_WHITE : C_TEXT);
                snprintf(buf, sizeof buf, "+%d", sum);
            } else {
                row_text(full, V_PANEL_X + 4 + dx, y, line[i].s, fresh ? C_WHITE : line[i].col);
                snprintf(buf, sizeof buf, "+%d", line[i].v);
            }
            row_text_r(full, SCREEN_W - 6 + dx, y, buf, fresh ? C_WHITE : C_YELLOW);
        }
    }

    /* 초파리 점수와 줄들. 점수는 0부터 세어 올라가고, 승패와 남은 기회는 내 승패와 같이 뜬다 */
    double count = ease_out(prog(te, 0.0, V_COUNT));
    int shown_res = te >= V_SLAM;
    if (chase) snprintf(buf, sizeof buf, "물리면 %s -1", FX_END_CHASE_HP);   /* 추격은 초파리 점수로 가르지 않는다 */
    else snprintf(buf, sizeof buf, "FLY %d", round_i((double)r->fly_score * count));
    center(full, chase ? fly_y - 4 : fly_y, buf, C_TEXT);     /* 추격의 한글 줄은 영문보다 키가 커서 조금 위로 */
    for (int i = 0; i < n; i++) {
        int y = top + i * pitch;
        int dx = -round_i(60.0 * (1.0 - ease_out(prog(te, i * 0.06, 0.2))));
        color_t col = !shown_res ? C_TEXT : (r->passed[i] ? C_GOOD : C_BAD);
        if (i == me) {                                               /* 내 줄: 회색 띠와 왼쪽 끝의 세모 */
            ui_rect(full, 1, y - 1, SCREEN_W - 2, pitch < V_PITCH ? pitch : V_PITCH, C_GRAY1);
            for (int k = 0; k < 4; k++) ui_line(full, 3 + dx + k, y + 3 + k, 3 + dx + k, y + 9 - k, C_WHITE);
        }
        row_text(full, 11 + dx, y, r->name[i], col);
        snprintf(buf, sizeof buf, "%d", round_i((double)r->score[i] * count));
        row_text_r(full, 132 + dx, y, buf, col);
        if (shown_res && chase) {                                    /* 추격: 물렸는가와 3D 싸움에 들고 갈 체력 */
            row_text(full, 137 + dx, y, r->passed[i] ? "안 물림" : "물림", col);
            snprintf(buf, sizeof buf, "체력 %d", r->lives[i]);
            row_text(full, 189 + dx, y, buf, col);
        } else if (shown_res) {
            /* 기회 0에서 이겨 돌아온 사람은 WIN 자리에 "부활!"을 쓴다 */
            if (r->revived[i]) row_text(full, 137 + dx, y, "부활!", C_ORANGE);
            else row_text(full, 137 + dx, y, r->passed[i] ? "WIN" : "LOSE", col);
            snprintf(buf, sizeof buf, "LIVES %d", r->lives[i]);
            row_text(full, 173 + dx, y, buf, col);
        }
        int b = r->bonus_comeback[i] + r->bonus_perfect[i] + r->bonus_fever[i] + r->bonus_streak[i];
        if (b > 0 && te >= row_bonus_at) {
            snprintf(buf, sizeof buf, "+%d", b);
            row_text_r(full, SCREEN_W - 3, y, buf, te < row_bonus_at + 0.05 ? C_WHITE : C_YELLOW);
        }
    }
}

/* ---- 랭킹 ----
 * 줄이 꼴찌부터 하나씩 오른쪽에서 미끄러져 들어오고 점수가 0부터 올라간다. 1등은 맨 마지막에 들어와 금색 상자에 담기고
 * 테두리가 깜빡이며, 그때부터 색종이가 내린다. 아래 띠(TOPLIST_RANK_Y0부터)는 코어가 역대 순위를 덧그리므로 비워 둔다 */
#define R_TOP    14           /* 첫 줄의 위치 */
#define R_PITCH  13
#define R_START  0.25         /* 첫 줄이 들어오기 시작하는 때(초) */
#define R_SLIDE  0.3          /* 한 줄이 들어오는 시간 */

static const char *const place_name[] = { "1ST", "2ND", "3RD" };
static const color_t place_col[] = { C_YELLOW, C_GRAY3, CX_CLAY };

/* 글자 둘레의 네모(색종이가 들어가지 않는 곳) */
typedef struct { int x0, y0, x1, y1; } keep_out_t;

/* 색종이: 위 띠 안에서 계속 내린다(아래 띠의 역대 순위는 가리지 않는다). a는 내리기 시작한 뒤 지난 초다.
 * 글자 둘레(keep)에는 그리지 않는다. 터미널 칸으로 볼 때 글자 옆의 한 점이 점이나 쉼표처럼 읽히기 때문이다 */
static void rank_confetti(canvas_t *c, double a, int y_max, const keep_out_t *keep, int n_keep)
{
    int span = y_max + 6;
    for (int i = 0; i < 36; i++) {
        uint32_t h = mix((uint32_t)i, 41u, 3u);
        double s = a - (double)(h % 8) * 0.1;                        /* 한꺼번에 나오지 않게 조금씩 늦춘다 */
        if (s < 0.0) continue;
        int x = (int)(h % SCREEN_W);
        int y = (int)(-6.0 + (double)((h >> 8) % 12) + (25.0 + (double)((h >> 16) % 25)) * s) % span - 6;
        int hit = 0;
        for (int k = 0; k < n_keep && !hit; k++)                     /* 조각은 흔들려도 x-1 ~ x+2, y ~ y+1 안에 있다 */
            hit = x + 2 >= keep[k].x0 && x - 1 <= keep[k].x1 && y + 1 >= keep[k].y0 && y <= keep[k].y1;
        if (!hit) confetti_piece(c, (double)x, (double)y, s, h, y_max);
    }
}

/* 랭킹 한 줄의 글자 조각들: 순위, 이름, 점수, 가장 잘한 스테이지. 글자 둘레 한 픽셀까지를 keep에 적는다(keep이 NULL이 아니면) */
static void rank_row(canvas_t *full, const ranking_t *r, int i, int dx, int y, double k, keep_out_t *keep)
{
    char buf[80];
    color_t col = i == 0 || i == r->me ? C_WHITE : C_GRAY3;
    const char *s[4];
    int x[4];
    color_t cc[4];
    if (i < 3) snprintf(buf, sizeof buf, "%s", place_name[i]);
    else snprintf(buf, sizeof buf, "%dTH", i + 1);
    char score[24];
    snprintf(score, sizeof score, "%d", round_i((double)r->total[i] * k));
    /* 스테이지 제목은 168부터 놓는다. 길어서 화면을 넘으면 166까지만 왼쪽으로 당긴다.
     * 한글 6자까지 다 보이고 그보다 긴 제목은 오른쪽이 잘린다 */
    int bx = SCREEN_W - 2 - ui_text_w(r->best_stage[i]);
    s[0] = buf;              x[0] = 6;                                  cc[0] = i < 3 ? place_col[i] : col;
    s[1] = r->name[i];       x[1] = 30;                                 cc[1] = col;
    s[2] = score;            x[2] = 164 - ui_text_w(score);             cc[2] = i == 0 ? C_YELLOW : col;
    s[3] = r->best_stage[i]; x[3] = bx > 168 ? 168 : (bx < 166 ? 166 : bx); cc[3] = C_CYAN;
    for (int p = 0; p < 4; p++) {
        if (keep) {
            int h = ui_text_h(s[p]) > UI_FONT_H ? UI_KFONT_H : UI_FONT_H;
            int ty = ui_text_h(s[p]) > UI_FONT_H ? y : y + UI_KFONT_LATIN_DY;
            keep[p] = (keep_out_t){ x[p] + dx - 1, ty - 1, x[p] + dx + ui_text_w(s[p]), ty + h };
        } else {
            row_text(full, x[p] + dx, y, s[p], cc[p]);
        }
    }
}

WEAK void screen_ranking(canvas_t *full, const ranking_t *r)
{
    drew = 1;
    int n = r->n < 12 ? r->n : 12;
    int bottom = TOPLIST_RANK_Y0 - 1;
    int pitch = n > 0 && R_TOP + n * R_PITCH > bottom ? (bottom - R_TOP) / n : R_PITCH;
    if (pitch < 9) pitch = 9;                                        /* 줄이 아주 많으면 아래 띠까지 넘친다 */
    double gap = n > 4 ? 1.6 / n : 0.4;                              /* 줄 사이의 시간. 많아도 2초 안에 다 들어온다 */
    double first_in = R_START + (n - 1) * gap + R_SLIDE;             /* 1등이 자리를 잡는 때 */
    ui_clear(full, C_BG);
    center(full, 3, "RANKING", C_YELLOW);

    /* 줄의 상자를 먼저 그리고, 그 위에 색종이, 맨 위에 글자를 그린다(색종이가 글자를 가리지 않게).
     * 색종이는 글자 둘레 한 픽셀 안에는 떨어지지 않는다 */
    for (int pass = 0; pass < 2; pass++)
    for (int i = n - 1; i >= 0; i--) {
        double at = R_START + (n - 1 - i) * gap;
        if (r->t < at) continue;
        double k = ease_out(prog(r->t, at, R_SLIDE));
        int dx = round_i((double)SCREEN_W * (1.0 - k)), y = R_TOP + i * pitch;
        if (pass == 0) {
            if (i == 0) {                                            /* 1등: 금색 상자, 자리를 잡은 뒤 테두리가 깜빡인다 */
                int blink = r->t >= at + R_SLIDE && (int)((r->t - at - R_SLIDE) * 4.0) % 2 == 1;
                ui_rect(full, 2 + dx, y - 1, SCREEN_W - 4, R_PITCH, C_BROWN);
                ui_line(full, 2 + dx, y - 1, SCREEN_W - 3 + dx, y - 1, blink ? C_WHITE : C_YELLOW);
                ui_line(full, 2 + dx, y + R_PITCH - 2, SCREEN_W - 3 + dx, y + R_PITCH - 2, blink ? C_WHITE : C_YELLOW);
            } else if (i == r->me) {
                ui_rect(full, 2 + dx, y - 1, SCREEN_W - 4, pitch < R_PITCH ? pitch : R_PITCH, C_GRAY1);
            }
            if (i == 0 && r->t >= first_in) {                        /* 1등이 자리를 잡은 뒤: 줄이 모두 제자리다 */
                keep_out_t keep[12 * 4 + 1];
                int n_keep = 0;
                for (int q = 0; q < n; q++, n_keep += 4) rank_row(full, r, q, 0, R_TOP + q * pitch, 1.0, keep + n_keep);
                const char *title = "RANKING";
                keep[n_keep++] = (keep_out_t){ (SCREEN_W - ui_text_w(title)) / 2 - 1, 2, (SCREEN_W + ui_text_w(title)) / 2, 11 };
                rank_confetti(full, r->t - first_in, bottom, keep, n_keep);
            }
            continue;
        }
        rank_row(full, r, i, dx, y, k, NULL);
    }
}

WEAK void screen_spectate(canvas_t *full, const spectate_state_t *s)
{
    char buf[48];
    snprintf(buf, sizeof buf, "WATCHING %s", s->watching);
    /* 위 띠의 왼쪽(관전 중에는 조작 키를 비워 둔다, ui/compose.c)에 오른쪽의 남은 시간과 겹치지 않을 만큼만 쓴다 */
    compose_fit(buf, compose_top_free_x() - 4);
    ui_line(full, 0, 0, SCREEN_W - 1, 0, C_PURPLE);
    ui_line(full, 0, SCREEN_H - 1, SCREEN_W - 1, SCREEN_H - 1, C_PURPLE);
    ui_line(full, 0, 0, 0, SCREEN_H - 1, C_PURPLE);
    ui_line(full, SCREEN_W - 1, 0, SCREEN_W - 1, SCREEN_H - 1, C_PURPLE);
    if ((int)(s->t * 2) % 2 == 0)
        ui_text(full, 4, 3, buf, C_PURPLE);
}
