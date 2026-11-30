/* 게임 밖의 장면 그리기. 진행자 시프봇이 말풍선으로 안내한다. */
#include "core/scenes.h"
#include "ui/ui_internal.h"

#include <stdio.h>
#include <string.h>

#define LINE_PITCH 14          /* 한글 여러 줄의 줄 간격 */
#define BUBBLE_PAD 5
#define MAX_LINES  4

static void center_text(canvas_t *c, int y, const char *s, color_t col)
{
    ui_text(c, (SCREEN_W - ui_text_w(s)) / 2, y, s, col);
}

/* 진행자 그림. 처음 쓸 때 한 번만 읽는다. */
static sprite_id_t sipbot(const char *name, sprite_id_t *slot)
{
    if (*slot == SPR_MISSING) *slot = ui_sprite_load(name);
    return *slot;
}

/* 글을 '\n'에서 나눠 줄마다 lines[i]에 복사한다. 줄 수를 돌려준다. */
static int split_lines(const char *text, char lines[MAX_LINES][96])
{
    int n = 0;
    const char *p = text ? text : "";
    while (n < MAX_LINES) {
        size_t len = strcspn(p, "\n");
        snprintf(lines[n], 96, "%.*s", (int)(len < 95 ? len : 95), p);
        n++;
        if (p[len] == '\0') break;
        p += len + 1;
    }
    return n;
}

static void bubble_size(const char *text, int *w, int *h)
{
    char lines[MAX_LINES][96];
    int n = split_lines(text, lines), widest = 0;
    for (int i = 0; i < n; i++)
        if (ui_text_w(lines[i]) > widest) widest = ui_text_w(lines[i]);
    *w = widest + 2 * BUBBLE_PAD + 2;
    *h = n * LINE_PITCH - 2 + 2 * BUBBLE_PAD + 2;
}

int scene_bubble_w(const char *text) { int w, h; bubble_size(text, &w, &h); return w; }
int scene_bubble_h(const char *text) { int w, h; bubble_size(text, &w, &h); return h; }

/* 말풍선의 상자와 꼬리. hd가 1이면 화면을 픽셀 그림으로 보낼 때 상자를 실제 해상도로 다시 그린다(ui/hd_art.c).
 * 다시 그린 상자는 캔버스 위에 덮이므로, 상자 안에 그림(글자 말고)을 넣을 때는 0을 준다. 글자는 부르는 쪽이 쓴다 */
static void bubble_box(canvas_t *c, int x, int y, int w, int h, int tail_x, int hd)
{
    int tail = tail_x >= x + 4 && tail_x <= x + w - 8;
    if (hd && ui_capture_note(c, UI_HD_BUBBLE, x, y, w, h, tail ? tail_x : -1, NULL)) return;

    /* 모서리를 한 픽셀씩 깎은 상자 */
    ui_rect(c, x + 1, y, w - 2, h, C_BLACK);
    ui_rect(c, x, y + 1, w, h - 2, C_BLACK);
    ui_line(c, x + 2, y, x + w - 3, y, C_WHITE);
    ui_line(c, x + 2, y + h - 1, x + w - 3, y + h - 1, C_WHITE);
    ui_line(c, x, y + 2, x, y + h - 3, C_WHITE);
    ui_line(c, x + w - 1, y + 2, x + w - 1, y + h - 3, C_WHITE);
    ui_px(c, x + 1, y + 1, C_WHITE);
    ui_px(c, x + w - 2, y + 1, C_WHITE);
    ui_px(c, x + 1, y + h - 2, C_WHITE);
    ui_px(c, x + w - 2, y + h - 2, C_WHITE);

    /* 아래로 내려오는 꼬리. 말하는 쪽을 가리킨다 */
    if (tail) {
        for (int k = 0; k < 5; k++) {
            ui_line(c, tail_x + k / 2, y + h - 1 + k, tail_x + 4 - (k + 1) / 2, y + h - 1 + k, C_BLACK);
            ui_px(c, tail_x + k / 2, y + h - 1 + k, C_WHITE);
            ui_px(c, tail_x + 4 - (k + 1) / 2, y + h - 1 + k, C_WHITE);
        }
    }
}

/* 말풍선을 그린다. hi_line 번째 줄(0부터)만 hi_ink 색으로 쓴다. 강조할 줄이 없으면 hi_line에 -1을 준다 */
static void bubble(canvas_t *c, int x, int y, const char *text, color_t ink, int tail_x, int hi_line, color_t hi_ink)
{
    char lines[MAX_LINES][96];
    int n = split_lines(text, lines), w, h;
    bubble_size(text, &w, &h);
    bubble_box(c, x, y, w, h, tail_x, 1);
    for (int i = 0; i < n; i++)
        ui_text(c, x + (w - ui_text_w(lines[i])) / 2, y + 1 + BUBBLE_PAD + i * LINE_PITCH, lines[i],
                i == hi_line ? hi_ink : ink);
}

void scene_bubble(canvas_t *c, int x, int y, const char *text, color_t ink, int tail_x)
{
    bubble(c, x, y, text, ink, tail_x, -1, ink);
}

/* ---- 규칙 설명의 조작법 ---- */
/* 조작법 글("A D 젓기 W 물튀김 F 열매", "스페이스 또는 W")을 묶음으로 나눈다. 묶음은 키 몇 개와 그 키로 하는 일이다.
 * 키는 영문 한 글자, 숫자 한 글자, "스페이스"/"SPACE", "마우스"/"클릭"이고, 그 밖의 낱말은 앞의 키들이 하는 일이다.
 * "또는"은 앞뒤의 키를 한 묶음으로 둔다. 하는 일이 적혀 있지 않은 묶음은 키를 보고 채운다(A D는 "좌우 이동" 등) */
#define KG_MAX   4
#define KG_KEYS  5
typedef struct { int n; char key[KG_KEYS][16]; char what[40]; } kgroup_t;

static int key_token(char *t)
{
    if (!strcmp(t, "스페이스") || !strcmp(t, "SPACE")) { strcpy(t, "SPACE"); return 1; }
    if (!strcmp(t, "마우스") || !strcmp(t, "클릭")) return 1;
    if (t[0] && !t[1] && ((t[0] >= 'A' && t[0] <= 'Z') || (t[0] >= 'a' && t[0] <= 'z') || (t[0] >= '0' && t[0] <= '9'))) {
        if (t[0] >= 'a') t[0] = (char)(t[0] - ('a' - 'A'));
        return 1;
    }
    return 0;
}

static int parse_controls(const char *controls, const char *verb, kgroup_t g[KG_MAX])
{
    char buf[128];
    int n = 0;
    snprintf(buf, sizeof buf, "%s", controls ? controls : "");
    memset(g, 0, sizeof(kgroup_t) * KG_MAX);
    for (char *save = NULL, *t = strtok_r(buf, " ", &save); t; t = strtok_r(NULL, " ", &save)) {
        if (!strcmp(t, "또는")) continue;
        if (key_token(t)) {
            if (n == 0 || g[n - 1].what[0]) {                    /* 하는 일까지 적힌 묶음 뒤의 키: 새 묶음 */
                if (n == KG_MAX) break;
                n++;
            }
            kgroup_t *k = &g[n - 1];
            if (k->n < KG_KEYS) snprintf(k->key[k->n++], sizeof k->key[0], "%s", t);
        } else if (n > 0) {
            kgroup_t *k = &g[n - 1];
            size_t len = strlen(k->what);
            snprintf(k->what + len, sizeof k->what - len, "%s%s", len ? " " : "", t);
        }
    }
    for (int i = 0; i < n; i++) {
        if (g[i].what[0]) continue;
        int ad = 0, ws = 0, other = 0;
        for (int k = 0; k < g[i].n; k++) {
            const char *s = g[i].key[k];
            if (!strcmp(s, "A") || !strcmp(s, "D")) ad++;
            else if (!strcmp(s, "W") || !strcmp(s, "S")) ws++;
            else if (strcmp(s, "마우스") && strcmp(s, "클릭")) other++;
        }
        if (ad && ws && !other) snprintf(g[i].what, sizeof g[i].what, "이동");
        else if (ad && !ws && !other) snprintf(g[i].what, sizeof g[i].what, "좌우 이동");
        else {                                                   /* 할 일 한 마디에서 느낌표를 뗀 것 */
            snprintf(g[i].what, sizeof g[i].what, "%s", verb ? verb : "");
            size_t len = strlen(g[i].what);
            while (len > 0 && (g[i].what[len - 1] == '!' || g[i].what[len - 1] == ' ')) g[i].what[--len] = '\0';
        }
    }
    return n;
}

/* ---- 규칙 설명의 규칙 ---- */
/* 규칙 글의 줄이 "+ ", "- ", "! "로 시작하면 그 줄 앞에 둥근 딱지를 붙인다: 초록 O(할 것), 빨강 X(피할 것), 노랑 !(점수).
 * 줄 안의 [ ]로 싼 낱말은 그 딱지의 색으로 쓴다(괄호는 그리지 않는다). 딱지가 있는 줄은 왼쪽에 맞춰 늘어놓는다 */
#define RULE_PITCH  13
#define RULE_MARK_W 13           /* 딱지(지름 10)와 그 뒤의 빈칸 */

/* 지름 10픽셀의 둥근 딱지와 그 안의 글자 하나 */
static void rule_badge(canvas_t *c, int x, int y, char mark, color_t col)
{
    static const int inset[10] = { 3, 1, 1, 0, 0, 0, 0, 1, 1, 3 };
    const char m[2] = { mark, '\0' };
    for (int r = 0; r < 10; r++) ui_line(c, x + inset[r], y + r, x + 9 - inset[r], y + r, col);
    ui_text(c, x + 2, y + 1, m, C_BLACK);
}

static int rule_mark(const char *line, char *mark, color_t *col)
{
    if ((line[0] != '+' && line[0] != '-' && line[0] != '!') || line[1] != ' ') return 0;
    *mark = line[0] == '+' ? 'O' : (line[0] == '-' ? 'X' : '!');
    *col = line[0] == '+' ? C_GOOD : (line[0] == '-' ? C_BAD : C_YELLOW);
    return 1;
}

/* 괄호를 뺀 글의 너비 */
static int rule_text_w(const char *s)
{
    char buf[96];
    size_t n = 0;
    for (; *s && n < sizeof buf - 1; s++) if (*s != '[' && *s != ']') buf[n++] = *s;
    buf[n] = '\0';
    return ui_text_w(buf);
}

/* 한 줄을 조각(괄호 안과 밖)으로 나눠 색을 바꿔 가며 쓴다. 한글이 섞인 줄에서 영문만 있는 조각은 한글 글자의 가운데에
 * 맞춰 조금 내린다(ui_text가 한 글자열 안에서 하는 것과 같다) */
static void rule_text(canvas_t *c, int x, int y, const char *s, color_t ink, color_t hi)
{
    char seg[96];
    int wide = ui_text_h(s) > UI_FONT_H, on = 0;
    while (*s) {
        size_t n = 0;
        while (*s && *s != '[' && *s != ']' && n < sizeof seg - 1) seg[n++] = *s++;
        seg[n] = '\0';
        if (n) {
            int dy = wide && ui_text_h(seg) <= UI_FONT_H ? UI_KFONT_LATIN_DY : 0;
            ui_text(c, x, y + dy, seg, on ? hi : ink);
            x += ui_text_w(seg);
        }
        if (*s == '[') on = 1;
        else if (*s == ']') on = 0;
        if (*s) s++;
    }
}

/* 표시가 붙은 규칙: 말풍선의 크기를 구하고(c가 NULL이면 그리지 않는다), 그 안에 줄마다 표시와 글을 쓴다.
 * 표시가 하나도 없으면 0을 돌려주고 아무것도 하지 않는다 */
static int rule_bubble(canvas_t *c, const char *rule, int y, int tail_x, int *w_out, int *h_out)
{
    char lines[MAX_LINES][96], mark;
    color_t col;
    int n = split_lines(rule, lines), marked = 0, widest = 0;
    for (int i = 0; i < n; i++) {
        int w = rule_mark(lines[i], &mark, &col) ? (marked = 1, RULE_MARK_W + rule_text_w(lines[i] + 2)) : rule_text_w(lines[i]);
        if (w > widest) widest = w;
    }
    if (!marked) return 0;
    int w = widest + 2 * BUBBLE_PAD + 4, h = n * RULE_PITCH - 1 + 2 * BUBBLE_PAD + 2, x = (SCREEN_W - w) / 2;
    *w_out = w;
    *h_out = h;
    if (!c) return 1;
    bubble_box(c, x, y, w, h, tail_x, 0);            /* 딱지가 덮이지 않게 상자도 캔버스에 그린다 */
    for (int i = 0; i < n; i++) {
        int ly = y + 1 + BUBBLE_PAD + i * RULE_PITCH, lx = x + BUBBLE_PAD + 2;
        if (rule_mark(lines[i], &mark, &col)) {
            rule_badge(c, lx, ly + 1, mark, col);
            rule_text(c, lx + RULE_MARK_W, ly, lines[i] + 2, C_TEXT, col);
        } else {
            rule_text(c, lx, ly, lines[i], C_TEXT, C_CYAN);
        }
    }
    return 1;
}

static int group_w(const kgroup_t *g)
{
    int w = 0;
    for (int k = 0; k < g->n; k++) w += ui_keycap_w(g->key[k]) + 2;
    return w + 2 + ui_text_w(g->what);
}

/* 조작법의 자판들을 (CARD_KEYS_X, top)부터 늘어놓는다. c가 NULL이면 그리지 않고 재기만 한다. 맨 아래 줄의 바닥을 돌려주고,
 * 그린 키의 비트를 shown에 모은다 */
static int card_keys(canvas_t *c, const kgroup_t *g, int n, int top, const keycap_press_t *press, uint64_t *shown);

/* 규칙 설명의 배치(240x134). 위에서부터 제목(왼쪽), 말풍선(규칙), 시프봇과 그 오른쪽의 자판들, 오른쪽 맨 아래 할 일 한 마디.
 * 오른쪽 맨 위는 클라이언트가 "SPACE 넘기기"를 쓰는 자리라 비워 둔다 */
#define CARD_TITLE_Y  3
#define CARD_BUBBLE_Y 19
#define CARD_KEYS_X   94       /* 자판을 놓는 곳의 왼쪽 끝. 시프봇(x 36~85)의 오른쪽 */
#define CARD_KEYS_R   (SCREEN_W - 4)

void scene_card(canvas_t *full, const char *title, const char *rule, const char *controls, const char *verb, int tick,
                const keycap_press_t *press)
{
    static sprite_id_t talk = SPR_MISSING;
    static const int talk_frames[] = { 0, 1, 2, 1 };        /* 말하는 입 모양: 1 > 2 > 3 > 2 */
    const char *say = (rule && rule[0]) ? rule : "...";
    int bw = scene_bubble_w(say), bh = scene_bubble_h(say), marked = rule_bubble(NULL, say, 0, 0, &bw, &bh);
    int bx = (SCREEN_W - bw) / 2, by = CARD_BUBBLE_Y, cat_y = by + bh + 3, tail_x = bx + 14 < 60 ? 60 : bx + 14;

    ui_clear(full, C_BG);
    ui_text(full, 6, CARD_TITLE_Y, title ? title : "", C_YELLOW);

    /* 시프봇이 왼쪽 아래에서 말하고, 말풍선의 꼬리가 그쪽으로 내려온다 */
    if (marked) rule_bubble(full, say, by, tail_x, &bw, &bh);
    else bubble(full, bx, by, say, C_TEXT, tail_x, -1, C_CYAN);
    sprite_id_t cat = sipbot("sipbot_talk", &talk);
    ui_sprite(full, cat, 36, cat_y, talk_frames[(tick / 4) % 4]);

    /* 조작법: 묶음마다 자판들과 그 오른쪽에 하는 일. 자리가 모자라면 다음 줄로 내린다. 자판들은 시프봇의 머리 높이에서
     * 시작한다. 먼저 몇 줄이 되는지 재고, 그 밑에 할 일 한 마디를 둔다 */
    kgroup_t g[KG_MAX];
    int n = parse_controls(controls, verb, g), top = cat_y - 1;
    uint64_t shown = 0;
    int bottom = card_keys(NULL, g, n, top, press, &shown);
    card_keys(full, g, n, top, press, &shown);

    /* 할 일 한 마디: 자판 밑에 자리가 있으면 두 배로 크게 외치고, 자판이 두 줄이라 모자라면 보통 크기로 쓴다 */
    int cx = (CARD_KEYS_X + CARD_KEYS_R) / 2, vmax = 2 * (CARD_KEYS_R - cx), vh = compose_shout(NULL, 0, 0, vmax, verb, C_YELLOW);
    if (SCREEN_H - 1 - vh >= bottom + 2) compose_shout(full, cx, SCREEN_H - 1 - vh, vmax, verb, C_YELLOW);
    else if (verb && verb[0]) ui_text(full, cx - ui_text_w(verb) / 2, bottom + 4, verb, C_YELLOW);

    /* 시프봇 아래: 눌러 보라는 말. 나온 키를 다 눌러 봤으면 칭찬한다 */
    if (press && shown) {
        int done = (press->tried & shown) == shown;
        const char *s = done ? "좋아요!" : "눌러 봐요!";
        ui_text(full, 60 - ui_text_w(s) / 2, cat_y + ui_sprite_h(cat), s, done ? C_GOOD : C_TEXT);
    }
}

static int card_keys(canvas_t *c, const kgroup_t *g, int n, int top, const keycap_press_t *press, uint64_t *shown)
{
    int x = CARD_KEYS_X, y = top;
    for (int i = 0; i < n; i++) {
        int w = group_w(&g[i]);
        if (x > CARD_KEYS_X && x + w > CARD_KEYS_R) { x = CARD_KEYS_X; y += KEYCAP_H + 1; }
        if (y + KEYCAP_H > SCREEN_H) break;
        for (int k = 0; k < g[i].n; k++) {
            int bit = keycap_bit(g[i].key[k]);
            if (bit >= 0) *shown |= (uint64_t)1 << bit;
            x += (c ? ui_keycap(c, x, y, g[i].key[k], press) : ui_keycap_w(g[i].key[k])) + 2;
        }
        if (c) ui_text(c, x + 2, y + KEYCAP_H - UI_KFONT_H - 1, g[i].what, C_CYAN);
        x += 2 + ui_text_w(g[i].what) + 10;
    }
    return y + KEYCAP_H;
}

void scene_count(canvas_t *full, int tick, const char *verb)
{
    static sprite_id_t count = SPR_MISSING;
    static canvas_t *small;                        /* 그림 한 장을 받아 두 배로 키우는 데 쓴다 */
    sprite_id_t id = sipbot("sipbot_count", &count);
    int k = tick < 0 ? 0 : (tick / 10 > 3 ? 3 : tick / 10);
    int w = ui_sprite_w(id), h = ui_sprite_h(id);

    ui_clear(full, C_BG);
    if (!small || small->w != w || small->h != h) {
        canvas_free(small);
        small = canvas_new(w, h);
    }
    ui_clear(small, C_BG);
    ui_sprite(small, id, 0, 0, k);

    /* 3, 2, 1, GO 그림을 두 배로 키워 가운데에 놓는다. 숫자는 그림 안에 들어 있다.
     * 할 일 한 마디가 있으면 GO 때 그림 아래에 크게 쓴다. 그 자리만큼 그림을 처음부터 위로 올려 둔다 */
    int vh = compose_shout(NULL, 0, 0, SCREEN_W - 8, verb, C_YELLOW);
    int ox = (SCREEN_W - 2 * w) / 2, oy = (SCREEN_H - 2 * h - vh) / 2;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            ui_rect(full, ox + 2 * x, oy + 2 * y, 2, 2, small->px[y * w + x]);
    if (k == 3) compose_shout(full, SCREEN_W / 2, oy + 2 * h, SCREEN_W - 8, verb, C_YELLOW);
}

void scene_title(canvas_t *full, int tick, int selected)
{
    static sprite_id_t idle = SPR_MISSING;
    static const char *const menu[3] = { "1 입장", "2 지난 랭킹", "3 나가기" };
    static const color_t party[] = { C_PINK, C_CYAN, C_GREEN, C_YELLOW, C_ORANGE, C_PURPLE };
    const int n_party = (int)(sizeof party / sizeof party[0]);
    const char *name = "슈퍼 시프 파티";
    const int ground = 110;

    ui_clear(full, C_BG);

    /* 간판: 둘레의 전구가 번갈아 켜진다 */
    int sw = ui_text_w(name) + 24, sx = (SCREEN_W - sw) / 2;
    ui_rect(full, sx, 4, sw, 20, C_BLACK);
    for (int x = sx; x < sx + sw; x += 4) {
        color_t on = ((x / 4 + tick / 5) % 2) ? C_YELLOW : C_GRAY1;
        ui_rect(full, x, 4, 2, 2, on);
        ui_rect(full, x, 22, 2, 2, on);
    }
    ui_text(full, sx + 12, 8, name, C_YELLOW);

    /* 파티장: 건물, 색이 바뀌는 창문 둘, 빛이 새어 나오는 문 */
    ui_rect(full, 142, 44, 90, ground - 44, C_GRAY1);
    ui_rect(full, 138, 40, 98, 5, C_GRAY2);
    for (int k = 0; k < 2; k++)
        ui_rect(full, 152 + k * 52, 54, 18, 14, party[(tick / 8 + k * 2) % n_party]);
    ui_rect(full, 174, 68, 26, ground - 68, C_BLACK);
    ui_rect(full, 176, 70, 22, ground - 70, (tick / 6) % 2 ? C_WARN : C_YELLOW);
    for (int k = 0; k < 6; k++)                                  /* 문에서 길로 퍼지는 빛 */
        ui_rect(full, 174 - 2 * k, ground + k, 26 + 4 * k, 1, k % 2 ? C_GRAY1 : C_WARN);
    ui_line(full, 0, ground, SCREEN_W - 1, ground, C_GRAY2);

    /* 시프봇과 인사말 */
    const char *hello = "어서 와요!\n파티가 곧 시작돼요";
    scene_bubble(full, 8, 30, hello, C_TEXT, 40);
    ui_sprite(full, sipbot("sipbot_idle", &idle), 30, ground - 40, (tick / 6) % 6);

    /* 메뉴 셋. 고른 것은 노랗게 */
    for (int i = 0; i < 3; i++) {
        int bx = 8 + i * 77, bw = 70;
        color_t col = i == selected ? C_YELLOW : C_GRAY2;
        ui_rect(full, bx, 118, bw, 15, C_BLACK);
        ui_line(full, bx, 118, bx + bw - 1, 118, col);
        ui_line(full, bx, 132, bx + bw - 1, 132, col);
        ui_line(full, bx, 118, bx, 132, col);
        ui_line(full, bx + bw - 1, 118, bx + bw - 1, 132, col);
        ui_text(full, bx + (bw - ui_text_w(menu[i])) / 2, 119, menu[i], i == selected ? C_YELLOW : C_GRAY3);
    }
}

void scene_message(canvas_t *full, const char *line, color_t col)
{
    ui_clear(full, C_BG);
    center_text(full, 60, line, col);
}
