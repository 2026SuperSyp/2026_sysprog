/* 게임 밖의 장면 그리기. 진행자 시프봇이 말풍선으로 안내한다. */
#include "core/scenes.h"
#include "ui/hd.h"                         /* ART_PODS_* */
#include "ui/ui_internal.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define LINE_PITCH 14          /* 한글 여러 줄의 줄 간격 */
#define BUBBLE_PAD 5
#define MAX_LINES  4

static void center_text(canvas_t *c, int y, const char *s, color_t col)
{
    ui_text(c, (SCREEN_W - ui_text_w(s)) / 2, y, s, col);
}

/* 한글 줄(12픽셀)에 맞춰 쓴다: 영문과 숫자만 있는 글은 한글이 섞였을 때처럼 조금 내려 쓴다 */
static void line_text(canvas_t *c, int x, int y, const char *s, color_t col)
{
    ui_text(c, x, ui_text_h(s) > UI_FONT_H ? y : y + UI_KFONT_LATIN_DY, s, col);
}

/* 글을 너비 max_w(픽셀)에 맞춰 dst에 담는다. 넘치면 글자 경계에서 자르고 ".."를 붙인다 */
static void fit_text(char *dst, size_t cap, const char *src, int max_w)
{
    const char *p = src ? src : "";
    size_t n = 0;
    int w = 0, cut = ui_text_w(p) > max_w;
    if (cut) max_w -= ui_text_w("..");
    for (;;) {
        const char *at = p;
        int cp = utf8_next(&p);
        if (!cp) break;
        w += cp < 128 ? UI_FONT_W : UI_KFONT_W;
        if (w > max_w || n + (size_t)(p - at) + 3 > cap) break;
        memcpy(dst + n, at, (size_t)(p - at));
        n += (size_t)(p - at);
    }
    if (cut) { memcpy(dst + n, "..", 2); n += 2; }
    dst[n] = '\0';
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

static int group_w(const keycap_group_t *g)
{
    int w = 0;
    for (int k = 0; k < g->n; k++) w += ui_keycap_w(g->key[k]) + 2;
    return w + 2 + ui_text_w(g->what);
}

/* 조작법의 자판들을 (CARD_KEYS_X, top)부터 늘어놓는다. c가 NULL이면 그리지 않고 재기만 한다. 맨 아래 줄의 바닥을 돌려주고,
 * 그린 키의 비트를 shown에 모은다 */
static int card_keys(canvas_t *c, const keycap_group_t *g, int n, int top, const keycap_press_t *press, uint64_t *shown);

/* 규칙 설명의 배치(240x134). 위에서부터 제목(왼쪽), 말풍선(규칙), 시프봇과 그 오른쪽의 자판들, 오른쪽 맨 아래 할 일 한 마디.
 * 오른쪽 맨 위는 클라이언트가 "SPACE 넘기기"를 쓰는 자리라 비워 둔다 */
#define CARD_TITLE_Y  3
#define CARD_BUBBLE_Y 19
#define CARD_KEYS_X   94       /* 자판을 놓는 곳의 왼쪽 끝. 시프봇(x 36~85)의 오른쪽 */
#define CARD_KEYS_R   (SCREEN_W - 4)

#define CARD_PROMPT_H 14       /* 맨 아래 안내 띠의 높이 */

void scene_card(canvas_t *full, const char *title, const char *rule, const char *controls, const char *verb, int tick,
                const keycap_press_t *press, const char *prompt, color_t prompt_col)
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
    keycap_group_t g[KEYCAP_GROUPS];
    int n = keycap_parse(controls, verb, g), top = cat_y - 1;
    uint64_t shown = 0;
    int bottom = card_keys(NULL, g, n, top, press, &shown);
    card_keys(full, g, n, top, press, &shown);

    /* 할 일 한 마디: 자판 밑에 자리가 있으면 두 배로 크게 외치고, 자판이 두 줄이라 모자라면 보통 크기로 쓴다 */
    int floor_y = SCREEN_H - (prompt ? CARD_PROMPT_H : 0);   /* 안내 띠가 있으면 그 위까지 쓴다 */
    int cx = (CARD_KEYS_X + CARD_KEYS_R) / 2, vmax = 2 * (CARD_KEYS_R - cx), vh = compose_shout(NULL, 0, 0, vmax, verb, C_YELLOW);
    if (floor_y - 1 - vh >= bottom + 2) compose_shout(full, cx, floor_y - 1 - vh, vmax, verb, C_YELLOW);
    else if (verb && verb[0]) ui_text(full, cx - ui_text_w(verb) / 2, bottom + 4, verb, C_YELLOW);

    /* 시프봇 아래: 눌러 보라는 말. 나온 키를 다 눌러 봤으면 칭찬한다 */
    if (press && shown) {
        int done = (press->tried & shown) == shown;
        const char *s = done ? "좋아요!" : "눌러 봐요!";
        int sy = cat_y + ui_sprite_h(cat);
        if (!prompt || sy + UI_KFONT_H <= floor_y) ui_text(full, 60 - ui_text_w(s) / 2, sy, s, done ? C_GOOD : C_TEXT);
    }

    /* 맨 아래 안내 띠: "준비되면 SPACE를 눌러 주세요" 같은 말을 가운데에 */
    if (prompt) {
        ui_rect(full, 0, floor_y, SCREEN_W, CARD_PROMPT_H, C_BLACK);
        ui_line(full, 0, floor_y, SCREEN_W - 1, floor_y, prompt_col);
        ui_text(full, (SCREEN_W - ui_text_w(prompt)) / 2, floor_y + 2, prompt, prompt_col);
    }
}

/* 보스전 갈림길. 위에서부터 크게 쓴 제목, 말풍선(까닭), 왼쪽 아래 시프봇과 그 오른쪽의 참가자 줄들 */
void scene_gate(canvas_t *full, int tick, const char *title, color_t col, const char *say,
                const char *const name[], const int go[], int n, int me)
{
    static sprite_id_t talk = SPR_MISSING;
    static const int talk_frames[] = { 0, 1, 2, 1 };
    ui_clear(full, C_BG);
    int th = compose_shout(full, SCREEN_W / 2, 2, SCREEN_W - 8, title, col);
    int bw = scene_bubble_w(say), bh = scene_bubble_h(say), bx = (SCREEN_W - bw) / 2, by = 2 + th + 3;
    int cat_y = by + bh + 3, tail_x = bx + 14 < 36 ? 36 : bx + 14;
    bubble(full, bx, by, say, C_TEXT, tail_x, -1, C_TEXT);
    sprite_id_t cat = sipbot("sipbot_talk", &talk);
    ui_sprite(full, cat, 10, cat_y, tick < 40 ? talk_frames[(tick / 4) % 4] : 0);    /* 2초 동안 말하고 다문다 */
    for (int i = 0; i < n; i++) {
        int y = cat_y + 2 + i * 13, x = 72;                          /* 내 이름은 노랗게 */
        if (y + 12 > SCREEN_H) break;
        ui_text(full, x, y, name[i] ? name[i] : "", i == me ? C_YELLOW : C_GRAY3);
        const char *tag = go[i] ? "진출" : "탈락";
        ui_text(full, SCREEN_W - 8 - ui_text_w(tag), y, tag, go[i] ? C_GOOD : C_BAD);
    }
}

static int card_keys(canvas_t *c, const keycap_group_t *g, int n, int top, const keycap_press_t *press, uint64_t *shown)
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

void scene_title(canvas_t *full, int tick, int selected, int pods_live, const char *name)
{
    static sprite_id_t idle = SPR_MISSING;
    static const char *const menu[6] = { "만들기", "참가", "에어팟", "설정", "랭킹", "나가기" };
    static const color_t party[] = { C_PINK, C_CYAN, C_GREEN, C_YELLOW, C_ORANGE, C_PURPLE };
    const int n_party = (int)(sizeof party / sizeof party[0]);
    const char *sign = "슈퍼 시프 파티";
    const int ground = 98;                                       /* 메뉴 두 줄(y 101~132)의 위 */

    ui_clear(full, C_BG);

    /* 간판: 둘레의 전구가 번갈아 켜진다 */
    int sw = ui_text_w(sign) + 24, sx = (SCREEN_W - sw) / 2;
    ui_rect(full, sx, 4, sw, 20, C_BLACK);
    for (int x = sx; x < sx + sw; x += 4) {
        color_t on = ((x / 4 + tick / 5) % 2) ? C_YELLOW : C_GRAY1;
        ui_rect(full, x, 4, 2, 2, on);
        ui_rect(full, x, 22, 2, 2, on);
    }
    ui_text(full, sx + 12, 8, sign, C_YELLOW);

    /* 내 이름: 간판 오른쪽의 빈자리에 두 줄로(이름이 길면 줄여 쓴다) */
    if (name && name[0]) {
        char shown[64];
        fit_text(shown, sizeof shown, name, SCREEN_W - 4 - (sx + sw + 2));
        ui_text(full, SCREEN_W - 4 - ui_text_w("이름"), 6, "이름", C_GRAY2);
        line_text(full, SCREEN_W - 4 - ui_text_w(shown), 19, shown, C_TEXT);
    }

    /* 파티장: 건물, 색이 바뀌는 창문 둘, 빛이 새어 나오는 문(문 앞은 바로 메뉴라 길에 퍼지는 빛은 없다) */
    ui_rect(full, 142, 44, 90, ground - 44, C_GRAY1);
    ui_rect(full, 138, 40, 98, 5, C_GRAY2);
    for (int k = 0; k < 2; k++)
        ui_rect(full, 152 + k * 52, 54, 18, 14, party[(tick / 8 + k * 2) % n_party]);
    ui_rect(full, 174, 68, 26, ground - 68, C_BLACK);
    ui_rect(full, 176, 70, 22, ground - 70, (tick / 6) % 2 ? C_WARN : C_YELLOW);
    ui_line(full, 0, ground, SCREEN_W - 1, ground, C_GRAY2);

    /* 시프봇과 인사말. 말풍선은 한 줄이라야 간판(y 4~24)과 시프봇의 머리(y 58) 사이에 들어간다 */
    /* 고개 인식 때문에 블루투스를 넘겨받아 쓰는 중이면 소리가 안 나는 까닭을, 적어 둔 에어팟이 기다리면 켜는 키를 말한다 */
    scene_bubble(full, 8, 32, pods_live == ART_PODS_HOLD ? "고개 인식 켬, 블루투스 소리 끔"
                            : pods_live == ART_PODS_WAIT ? "고개 인식: 3 눌러 연결" : "파티에 어서 와요!", C_TEXT, 40);
    ui_sprite(full, sipbot("sipbot_idle", &idle), 30, ground - 40, (tick / 6) % 6);

    /* 메뉴 여섯. 한 줄(240픽셀)에 다 들어가지 않아 세 개씩 두 줄로 놓는다. 상자는 가장 긴 낱말에 맞춘 같은 너비로 하고
     * 가로세로 모두 2픽셀씩 띄워 가운데에 놓는다(그래서 위아래 줄의 상자가 줄을 맞춘다). 번호와 낱말은 상자의 가운데에,
     * 그 사이는 2픽셀. 고른 것은 노랗게. 에어팟이 연결돼 값이 오고 있으면 "에어팟"을 초록으로 쓴다 */
    const int cols = 3, gap = 2, bh = 15, top = ground + 3;
    int bw = 0;
    for (int i = 0; i < 6; i++)
        if (UI_FONT_W + 2 + ui_text_w(menu[i]) + 6 > bw) bw = UI_FONT_W + 2 + ui_text_w(menu[i]) + 6;
    for (int i = 0; i < 6; i++) {
        int bx = (SCREEN_W - (cols * bw + (cols - 1) * gap)) / 2 + (i % cols) * (bw + gap), by = top + (i / cols) * (bh + gap);
        int tx = bx + (bw - (UI_FONT_W + 2 + ui_text_w(menu[i]))) / 2;
        const char num[2] = { (char)('1' + i), '\0' };
        color_t col = i == selected ? C_YELLOW : C_GRAY2;
        color_t ink = i == 2 && (pods_live == ART_PODS_LIVE || pods_live == ART_PODS_HOLD) ? C_GOOD
                    : i == 2 && pods_live == ART_PODS_WAIT ? C_CYAN : (i == selected ? C_YELLOW : C_GRAY3);
        ui_rect(full, bx, by, bw, bh, C_BLACK);
        ui_line(full, bx, by, bx + bw - 1, by, col);
        ui_line(full, bx, by + bh - 1, bx + bw - 1, by + bh - 1, col);
        ui_line(full, bx, by, bx, by + bh - 1, col);
        ui_line(full, bx + bw - 1, by, bx + bw - 1, by + bh - 1, col);
        ui_text(full, tx, by + 1 + UI_KFONT_LATIN_DY, num, ink);         /* 번호는 한글의 가운데 높이로 */
        ui_text(full, tx + UI_FONT_W + 2, by + 1, menu[i], ink);
    }
}

/* ---- 설정 화면들(에어팟, 방 만들기, 방 참가)이 같이 쓰는 것 ---- */
/* 한글 한 줄이 12픽셀이라 줄 간격 13으로 쌓는다. 맨 아래 줄(y 121)이 키 안내다 */
#define LINE_GAP 13
#define KEYS_Y   121

/* 단계의 표시: 모서리를 깎은 6x6 네모. fill이 0이면 테두리만 */
static void step_mark(canvas_t *c, int x, int y, int fill, color_t col)
{
    if (fill) {
        ui_rect(c, x + 1, y, 4, 6, col);
        ui_rect(c, x, y + 1, 6, 4, col);
        return;
    }
    ui_line(c, x + 1, y, x + 4, y, col);
    ui_line(c, x + 1, y + 5, x + 4, y + 5, col);
    ui_line(c, x, y + 1, x, y + 4, col);
    ui_line(c, x + 5, y + 1, x + 5, y + 4, col);
}

/* 안내 세 줄(첫 줄은 밝게, 나머지는 조금 흐리게)과 직전에 안 된 일(경고 색)을 y부터 쌓는다. 빈 줄은 건너뛴다.
 * 화면보다 긴 줄은 가운데에 두지 않고 왼쪽에 붙여 쓴다(오른쪽 끝이 잘린다). c가 NULL이면 쓰지 않고 줄 수만 센다 */
static int say_lines(canvas_t *c, int y, const char say[3][96], const char *note)
{
    int n = 0;
    for (int i = 0; i < 4; i++) {
        const char *s = i < 3 ? say[i] : note;
        if (!s[0]) continue;
        int w = ui_text_w(s);
        if (c) ui_text(c, w > SCREEN_W - 4 ? 2 : (SCREEN_W - w) / 2, y + n * LINE_GAP, s, i == 0 ? C_TEXT : (i < 3 ? C_GRAY3 : C_WARN));
        n++;
    }
    return n;
}

typedef struct { const char *key, *what; } key_hint_t;

/* 맨 아래의 키 안내를 가운데에 늘어놓는다: 노란 키 이름과 그 뒤의 할 일 */
static void key_hints(canvas_t *c, const key_hint_t *k, int n)
{
    int w = 0;
    for (int i = 0; i < n; i++) w += (i ? 10 : 0) + ui_text_w(k[i].key) + 4 + ui_text_w(k[i].what);
    for (int i = 0, x = (SCREEN_W - w) / 2; i < n; i++) {
        ui_text(c, x, KEYS_Y + UI_KFONT_LATIN_DY, k[i].key, C_YELLOW);          /* 영문만 있는 키 이름은 한글의 가운데 높이로 */
        x += ui_text_w(k[i].key) + 4;
        ui_text(c, x, KEYS_Y, k[i].what, C_TEXT);
        x += ui_text_w(k[i].what) + 10;
    }
}

/* ---- 에어팟 설정 ---- */
/* 배치(240x134). 위에서부터 제목, 왼쪽에 네 단계, 안내와 직전에 안 된 일, 맨 아래 키 안내. 줄 간격 13으로 쌓아야
 * 가장 많은 경우(안내 셋과 안 된 일 하나)가 키 안내 위에 들어간다.
 * 연결돼 있으면 네 단계의 오른쪽(y 16~66)에 시선 다이얼, 고개가 누르는 W A S D 자판, 세 값(고개, 끄덕, 배율)을 나란히 둔다.
 * 셋을 나란히 두려면 가로 138픽셀이 들어서 네 단계를 왼쪽 끝 가까이에 붙인다 */
#define PODS_TITLE_Y 2
#define PODS_STEP_X  6           /* 네 단계의 표시. 이름은 그 10픽셀 오른쪽(가장 긴 이름이 x 99까지) */
#define PODS_STEP_Y  16          /* 네 단계의 첫 줄 */
#define PODS_SAY_Y   69          /* 안내의 첫 줄 */
#define PODS_DIAL_X  113         /* 시선 다이얼의 가운데(x 101~125). 높이는 네 단계의 가운데 */
#define PODS_DIAL_Y  41
#define PODS_DIAL_R  12
#define PODS_CAPS_X  129         /* W A S D 자판(x 129~166, y 28~54)의 왼쪽 위 */
#define PODS_CAPS_Y  28
#define PODS_VALUE_X 172         /* 세 값. "고개 -123도"까지 화면 안에 들어간다 */

/* 시선 다이얼: 반지름 r의 원과 가운데에서 뻗는 바늘. 바늘은 0도면 위를 가리키고 deg만큼 시계 방향으로 돈다.
 * 원 위의 짧은 금이 0도(앞)다 */
static void pods_dial(canvas_t *c, int cx, int cy, int r, double deg, color_t needle)
{
    /* 원: 8분의 1을 구해 여덟 군데에 찍는다(중점 원 그리기) */
    for (int x = 0, y = r, d = 1 - r; x <= y; x++) {
        const int px[8] = { x, y, y, x, -x, -y, -y, -x }, py[8] = { y, x, -x, -y, -y, -x, x, y };
        for (int k = 0; k < 8; k++) ui_px(c, cx + px[k], cy + py[k], C_GRAY2);
        if (d < 0) d += 2 * x + 3;
        else { d += 2 * (x - y) + 5; y--; }
    }
    ui_line(c, cx, cy - r - 2, cx, cy - r - 1, C_GRAY3);
    double a = fmod(deg, 360.0) * 3.14159265 / 180.0;
    ui_line(c, cx, cy, cx + (int)lround((r - 2) * sin(a)), cy - (int)lround((r - 2) * cos(a)), needle);
    ui_rect(c, cx - 1, cy - 1, 3, 3, needle);
}

/* 고개가 지금 누르고 있는 키(HEADKEY_*): 키보드에서처럼 W를 위에, A S D를 그 아래에 1픽셀씩 띄워 놓는다. (x, y)는 A 자판의
 * 왼쪽, W 자판의 위. 규칙 설명의 자판 그림(ui_keycap)을 그대로 써서 누르고 있는 키는 노랗게 내려앉는다 */
static void pods_caps(canvas_t *c, int x, int y, int keys)
{
    static const struct { const char *label; int bit, col, row; } cap[4] = {
        { "W", HEADKEY_W, 1, 0 }, { "A", HEADKEY_A, 0, 1 }, { "S", HEADKEY_S, 1, 1 }, { "D", HEADKEY_D, 2, 1 },
    };
    const int lift = KEYCAP_H - 2 - (UI_FONT_H + 3);        /* ui_keycap은 줄의 바닥에 맞춘다: 영문 자판은 그 줄의 아래 13픽셀 */
    keycap_press_t press = { 0, 0 };
    for (int i = 0; i < 4; i++)
        if (keys & cap[i].bit) press.down |= (uint64_t)1 << keycap_bit(cap[i].label);
    for (int i = 0; i < 4; i++)
        ui_keycap(c, x + cap[i].col * (ui_keycap_w(cap[i].label) + 1), y - lift + cap[i].row * 14, cap[i].label, &press);
}

/* "고개 +23도" 꼴의 한 줄. 반올림하고 -0은 +0으로 쓴다 */
static void pods_deg(char *buf, size_t cap, const char *label, double deg)
{
    double d = round(deg);
    snprintf(buf, cap, "%s %+.0f도", label, d == 0.0 ? 0.0 : d);
}

void scene_pods(canvas_t *full, int tick, const pods_view_t *v)
{
    ui_clear(full, C_BG);
    center_text(full, PODS_TITLE_Y, "에어팟 연결", C_YELLOW);

    /* 넘겨받기 전의 안내(ASK): 노란 테두리 판에 물음과 세 줄, 맨 아래에 계속과 취소 */
    if (v->stage == PODS_ASK) {
        static const key_hint_t k[2] = { { "ENTER", "계속" }, { "Q", "취소" } };
        const int bx = 2, by = 18, bw = SCREEN_W - 4, bh = 70;
        ui_rect(full, bx, by, bw, bh, C_BLACK);
        ui_line(full, bx, by, bx + bw - 1, by, C_YELLOW);
        ui_line(full, bx, by + bh - 1, bx + bw - 1, by + bh - 1, C_YELLOW);
        ui_line(full, bx, by, bx, by + bh - 1, C_YELLOW);
        ui_line(full, bx + bw - 1, by, bx + bw - 1, by + bh - 1, C_YELLOW);
        center_text(full, by + 4, "에어팟 고개 인식을 켤까요?", C_YELLOW);
        for (int i = 0; i < 3; i++) center_text(full, by + 20 + i * LINE_GAP, v->say[i], i == 0 ? C_TEXT : C_GRAY3);
        key_hints(full, k, 2);
        return;
    }

    /* 네 단계: 할 차례가 아니면 흐리게, 하고 있으면 노란 표시가 1초에 두 번 깜빡이고, 끝났으면 초록, 안 됐으면 빨강 */
    for (int i = 0; i < PODS_STEPS; i++) {
        int y = PODS_STEP_Y + i * LINE_GAP, m = v->mark[i];
        color_t name = C_GRAY2;
        if (m == PODS_MARK_DOING) { step_mark(full, PODS_STEP_X, y + 3, (tick / 5) % 2 == 0, C_YELLOW); name = C_TEXT; }
        else if (m == PODS_MARK_DONE) { step_mark(full, PODS_STEP_X, y + 3, 1, C_GOOD); name = C_GRAY3; }
        else if (m == PODS_MARK_BAD) { step_mark(full, PODS_STEP_X, y + 3, 1, C_BAD); name = C_TEXT; }
        else step_mark(full, PODS_STEP_X, y + 3, 0, C_GRAY2);
        ui_text(full, PODS_STEP_X + 10, y, pods_step_name[i], name);
    }

    /* 연결돼 있으면 네 단계의 오른쪽에: 보스전에서 시선이 도는 각도(고개가 돈 각도 x 배율)를 바늘로(최근 1초 안에 값이
     * 왔으면 노랗고 아니면 회색), 미니게임이 받을 키를 자판으로, 그리고 고개가 돈 각도, 숙인 각도, 배율.
     * 숙인 각도는 끄덕임을 배운 뒤에만 뜻이 있다. 그 전이나 쉬는 동안은 "끄덕 -"을 흐리게 쓴다 */
    if (v->stage == PODS_LIVE) {
        char line[48];
        int nod_ok = v->nod == PODS_NOD_OK;
        pods_dial(full, PODS_DIAL_X, PODS_DIAL_Y, PODS_DIAL_R, v->turned * v->gain, v->fresh ? C_YELLOW : C_GRAY3);
        pods_caps(full, PODS_CAPS_X, PODS_CAPS_Y, v->keys);
        pods_deg(line, sizeof line, "고개", v->turned);
        ui_text(full, PODS_VALUE_X, PODS_DIAL_Y - 19, line, C_TEXT);
        if (nod_ok) pods_deg(line, sizeof line, "끄덕", v->pitch);
        else snprintf(line, sizeof line, "끄덕 -");
        ui_text(full, PODS_VALUE_X, PODS_DIAL_Y - 6, line, nod_ok ? C_TEXT : C_GRAY2);
        snprintf(line, sizeof line, "배율 %.1f", v->gain);
        ui_text(full, PODS_VALUE_X, PODS_DIAL_Y + 7, line, C_TEXT);
    }

    say_lines(full, PODS_SAY_Y, v->say, v->note);

    /* 키 안내. 연결돼 있으면 배율 바꾸기, 끄덕임 다시 배우기, 다른 에어팟, 완료(넷이 240픽셀에 들어가게 할 일을 줄여 쓴다).
     * 아니면 다시 해 볼 수 있을 때 ENTER, 그리고 돌아가기 */
    key_hint_t k[4];
    int n = 0;
    if (v->stage == PODS_LIVE) {
        k[n++] = (key_hint_t){ "A D", "배율" };
        k[n++] = (key_hint_t){ "N", "끄덕임" };
        k[n++] = (key_hint_t){ "R", "다른것" };
        k[n++] = (key_hint_t){ "ENTER", "완료" };
    } else {
        int none = v->stage == PODS_NO_TOOL || v->stage == PODS_NO_DAEMON || v->stage == PODS_NO_ADAPTER;
        if (none || v->can_retry) k[n++] = (key_hint_t){ "ENTER", none ? "다시 확인" : "다시 연결" };
        k[n++] = (key_hint_t){ "Q", "돌아가기" };
    }
    key_hints(full, k, n);
}

/* ---- 방 만들기, 방 참가 ---- */
/* 배치(240x134). 맨 위 줄 왼쪽에 제목, 오른쪽에 내 이름. 맨 아래 줄에 키 안내.
 *   방 만들기: 지금 하는 일(표시와 한 마디), 방 번호(두 배 크기)와 그 오른쪽의 전체 주소, 다른 컴퓨터가 들어올 수 있는지,
 *              그 아래 안내와 안 된 일
 *   방 참가: 방 번호 칸, 찾은 방 목록(이름, 사람 수, 상태. 주소는 자리가 없어 뺀다), 키 안내 바로 위에 붙인 안내와 안 된 일.
 *            목록은 안내가 남긴 자리만큼만 보이고(안내 셋과 안 된 일이 다 있으면 세 줄) 고른 줄이 늘 보이게 넘긴다.
 *            다 보이지 않으면 방 번호 칸 오른쪽에 "고른 줄/전부"를 쓴다
 * 이름을 고치는 중에는 이름 칸만 노란 테두리와 깜빡이는 막대로 살아 있고, 나머지(하는 일의 깜빡임, 방 번호 칸의 막대와
 * 노란 테두리, 목록의 노란 막대)는 가라앉는다 */
#define RM_TOP_Y   1
#define RM_STEP_Y  15
#define RM_CODE_X  50
#define RM_CODE_Y  29            /* 두 배 크기의 방 번호(검은 테두리까지 y 29~46, 글자는 31~44) */
#define RM_DOOR_Y  50
#define RM_SAY_Y   65            /* 방 만들기의 안내 첫 줄(넷이면 y 115까지) */
#define RM_FIELD_X 48            /* 방 번호 칸(x 48~169, y 14~27). 친 번호 19글자까지 들어간다 */
#define RM_FIELD_Y 14
#define RM_FIELD_W 122
#define RM_LIST_Y  30            /* 찾은 방의 첫 줄 */

/* 테두리만 있는 네모 */
static void outline(canvas_t *c, int x, int y, int w, int h, color_t col)
{
    ui_line(c, x, y, x + w - 1, y, col);
    ui_line(c, x, y + h - 1, x + w - 1, y + h - 1, col);
    ui_line(c, x, y, x, y + h - 1, col);
    ui_line(c, x + w - 1, y, x + w - 1, y + h - 1, col);
}

/* 맨 위 오른쪽의 "이름  홍길동". 고치는 중이면 고치는 글을 노란 테두리 칸에 깜빡이는 막대와 함께 쓴다(칸은 글에 맞춰
 * 왼쪽으로 자란다) */
static void room_name(canvas_t *c, int tick, const room_view_t *v)
{
    const char *s = v->editing ? v->edit : v->name;
    int w = ui_text_w(s), right = SCREEN_W - 4;
    if (v->editing) {
        int bw = w + 8 < 20 ? 20 : w + 8, bx = SCREEN_W - 2 - bw;       /* 글 앞 3픽셀, 뒤에 막대와 3픽셀 */
        ui_rect(c, bx, RM_TOP_Y - 1, bw, 14, C_BLACK);
        outline(c, bx, RM_TOP_Y - 1, bw, 14, C_YELLOW);
        line_text(c, bx + 3, RM_TOP_Y, s, C_TEXT);
        if ((tick / 5) % 2 == 0) ui_line(c, bx + 4 + w, RM_TOP_Y + 1, bx + 4 + w, RM_TOP_Y + 10, C_YELLOW);
        right = bx - 6;
    } else if (s[0]) {
        line_text(c, right - w, RM_TOP_Y, s, C_TEXT);
        right -= w + 8;
    } else {
        return;
    }
    ui_text(c, right - ui_text_w("이름"), RM_TOP_Y, "이름", C_GRAY2);
}

/* 방 만들기: 지금 하는 일, 방 번호와 주소, 문(포트)의 상태 */
static void room_host(canvas_t *c, int tick, const room_view_t *v)
{
    static const char *const what[] = {
        [RH_SERVER] = "방 만드는 중", [RH_ADDR] = "주소 알아보는 중", [RH_PORT] = "문 여는 중",
        [RH_READY] = "방이 열렸어요", [RH_FAIL] = "방을 만들지 못했어요",
    };
    /* 하고 있으면 노란 표시가 1초에 두 번 깜빡이고(이름을 고치는 동안은 흐린 테두리로 멈춘다), 열렸으면 초록, 안 됐으면 빨강 */
    if (v->step >= RH_SERVER && v->step <= RH_FAIL) {
        int ready = v->step == RH_READY, fail = v->step == RH_FAIL, busy = !ready && !fail;
        color_t col = ready ? C_GOOD : (fail ? C_BAD : (v->editing ? C_GRAY2 : C_YELLOW));
        step_mark(c, 4, RM_STEP_Y + 3, !busy || (!v->editing && (tick / 5) % 2 == 0), col);
        ui_text(c, 14, RM_STEP_Y, what[v->step], busy && v->editing ? C_GRAY3 : C_TEXT);
    }

    /* 방 번호: 친구에게 불러 줄 것이라 두 배로 크게(검은 테두리를 두른 큰 글자). 오른쪽에 작고 흐리게 전체 주소 */
    if (v->code[0]) {
        ui_text(c, 4, RM_CODE_Y + 3, "방 번호", C_GRAY3);
        compose_big_text(c, RM_CODE_X, RM_CODE_Y, v->code, C_YELLOW, 2);
        ui_text(c, RM_CODE_X + compose_big_w(v->code, 2) + 4, RM_CODE_Y + 9, v->ip, C_GRAY2);   /* 큰 글자의 바닥에 맞춘다 */
    }

    /* 다른 컴퓨터가 들어올 수 있는지(열 필요가 없으면 쓰지 않는다) */
    if (v->open != ROOM_PORT_NA) {
        int open = v->open == ROOM_PORT_OPEN;
        step_mark(c, 4, RM_DOOR_Y + 3, 1, open ? C_GOOD : C_ORANGE);
        ui_text(c, 14, RM_DOOR_Y, open ? "다른 컴퓨터도 들어올 수 있어요" : "이 컴퓨터에서만 들어와요", C_TEXT);
    }
    say_lines(c, RM_SAY_Y, v->say, v->note);
}

/* 방 참가: 방 번호 칸, 찾은 방 목록, 안내 */
static void room_join(canvas_t *c, int tick, const room_view_t *v)
{
    /* 방 번호 칸: 친 번호와 깜빡이는 막대. 아직 안 쳤으면 흐린 보기("예: 12") */
    const int fx = RM_FIELD_X, fy = RM_FIELD_Y, tw = ui_text_w(v->typed);
    ui_text(c, 4, fy + 1, "방 번호", C_GRAY3);
    ui_rect(c, fx, fy, RM_FIELD_W, 14, C_BLACK);
    outline(c, fx, fy, RM_FIELD_W, 14, v->editing ? C_GRAY2 : C_YELLOW);
    if (v->typed[0]) line_text(c, fx + 3, fy + 1, v->typed, C_TEXT);
    else ui_text(c, fx + 8, fy + 1, "예: 12", C_GRAY2);                /* 막대(x fx+4)와 붙지 않게 */
    if (!v->editing && (tick / 5) % 2 == 0) ui_line(c, fx + 4 + tw, fy + 2, fx + 4 + tw, fy + 11, C_YELLOW);

    /* 안내는 키 안내 바로 위에 붙이고, 목록은 그 위에 남은 줄 수만큼 */
    int lines = say_lines(NULL, 0, v->say, v->note), say_y = KEYS_Y - lines * LINE_GAP;
    int n = v->n_found < 0 ? 0 : (v->n_found > ROOM_FOUND ? ROOM_FOUND : v->n_found);
    int rows = (say_y - (RM_LIST_Y + 13)) / LINE_GAP + 1, first = v->sel >= rows ? v->sel - rows + 1 : 0;
    if (first > n - rows) first = n - rows > 0 ? n - rows : 0;
    if (n == 0) ui_text(c, 10, RM_LIST_Y, "아직 보이는 방이 없어요", C_GRAY2);
    for (int i = first; i < n && i < first + rows; i++) {
        const room_found_t *f = &v->found[i];
        int y = RM_LIST_Y + (i - first) * LINE_GAP;
        char host[64], seats[16];
        if (i == v->sel) {                           /* 고른 줄: 옅은 바탕과 왼쪽의 노란 막대(이름을 고치는 중에는 바탕만) */
            ui_rect(c, 4, y - 1, SCREEN_W - 8, LINE_GAP, C_GRAY1);
            if (!v->editing) ui_rect(c, 4, y - 1, 2, LINE_GAP, C_YELLOW);
        }
        /* 이름(사람 수 앞까지), 사람 수, 상태(로비, 게임 중, 버전이 달라 못 들어감) */
        fit_text(host, sizeof host, f->host, 136);
        line_text(c, 10, y, host, C_TEXT);
        snprintf(seats, sizeof seats, "%d명", f->n_seats);
        ui_text(c, 176 - ui_text_w(seats), y, seats, C_GRAY3);
        const char *state = !f->ok ? "버전 다름" : (f->lobby ? "로비" : "게임 중");
        ui_text(c, SCREEN_W - 4 - ui_text_w(state), y, state, !f->ok ? C_WARN : (f->lobby ? C_GOOD : C_GRAY2));
    }
    if (n > rows) {
        char at[16];
        snprintf(at, sizeof at, "%d/%d", (v->sel < 0 ? 0 : v->sel) + 1, n);
        line_text(c, SCREEN_W - 4 - ui_text_w(at), fy + 1, at, C_GRAY2);
    }
    say_lines(c, say_y, v->say, v->note);
}

void scene_room(canvas_t *full, int tick, const room_view_t *v)
{
    int host = v->mode == ROOM_HOST;
    ui_clear(full, C_BG);
    ui_text(full, 4, RM_TOP_Y, host ? "방 만들기" : "방 참가", C_YELLOW);
    room_name(full, tick, v);
    if (host) room_host(full, tick, v);
    else room_join(full, tick, v);

    /* 키 안내. 이름을 고치는 중이면 정하기만. 방 만들기는 열렸으면 들어가기와 이름, 안 됐으면 다시. 방 참가는 들어가기와 이름 */
    key_hint_t k[3];
    int n = 0;
    if (v->editing) {
        k[n++] = (key_hint_t){ "ENTER", "정하기" };
    } else {
        if (!host || v->step == RH_READY) {
            k[n++] = (key_hint_t){ "ENTER", "들어가기" };
            k[n++] = (key_hint_t){ "N", "이름" };
        } else if (v->step == RH_FAIL) {
            k[n++] = (key_hint_t){ "ENTER", "다시" };
        }
        k[n++] = (key_hint_t){ "Q", "돌아가기" };
    }
    key_hints(full, k, n);
}

/* ---- 설정 ---- */
/* 배치(240x134). 맨 위 가운데 제목, 네 줄을 26픽셀마다(이름과 값 한 줄, 그 아래 설명 한 줄. 마지막 설명이 y 118에서
 * 끝난다), 맨 아래 줄(y 121)에 키 안내. 줄의 이름은 x 10, 값은 x 108부터(가장 긴 이름 "고개로 움직이기"가 x 99까지).
 * 칸 막대는 마우스 감도(9칸)와 고개 감도(16칸)가 같은 너비(79)라 뒤의 숫자가 같은 자리(x 194)에 선다. "8.0배"가 x 223까지 */
#define PF_TOP_Y  16
#define PF_PITCH  26
#define PF_NAME_X 10
#define PF_VAL_X  108
#define PF_NUM_X  194

/* 단계를 칸으로: n칸 가운데 앞의 k칸을 채운다. 빈 칸은 테두리만. (x, y)는 첫 칸의 왼쪽 위 */
static void pf_cells(canvas_t *c, int x, int y, int n, int k, int w, int gap, color_t on)
{
    for (int i = 0; i < n; i++, x += w + gap) {
        if (i < k) ui_rect(c, x, y, w, 8, on);
        else outline(c, x, y, w, 8, C_GRAY2);
    }
}

/* 끔과 켬: 고른 쪽은 채운 상자에 어두운 글자, 아닌 쪽은 흐린 테두리와 흐린 글자. 끔이 왼쪽(왼쪽 키), 켬이 오른쪽이다 */
static void pf_switch(canvas_t *c, int x, int y, int on, int sel)
{
    static const char *const word[2] = { "끔", "켬" };
    for (int i = 0; i < 2; i++, x += 22) {
        int lit = i == on;
        color_t fill = i ? C_GOOD : (sel ? C_GRAY3 : C_GRAY2);
        if (lit) ui_rect(c, x, y - 1, 20, 14, fill);
        else outline(c, x, y - 1, 20, 14, C_GRAY2);
        ui_text(c, x + 4, y, word[i], lit ? C_BLACK : C_GRAY2);
    }
}

void scene_prefs(canvas_t *full, int tick, const prefs_view_t *v)
{
    static const char *const label[PREFS_ROWS] = { "이름", "마우스 감도", "고개로 움직이기", "고개 감도" };
    ui_clear(full, C_BG);
    center_text(full, PODS_TITLE_Y, "설정", C_YELLOW);                   /* 에어팟 화면의 제목과 같은 자리 */

    for (int i = 0; i < PREFS_ROWS; i++) {
        int y = PF_TOP_Y + i * PF_PITCH, sel = i == v->sel;
        char num[16];
        /* 고른 줄: 옅은 바탕과 왼쪽의 노란 막대(이름을 고치는 중에는 바탕만). 설명까지 덮는다 */
        if (sel) {
            ui_rect(full, 4, y - 1, SCREEN_W - 8, PF_PITCH, C_GRAY1);
            if (!v->editing) ui_rect(full, 4, y - 1, 2, PF_PITCH, C_YELLOW);
        }
        ui_text(full, PF_NAME_X, y, label[i], sel ? C_TEXT : C_GRAY3);
        ui_text(full, PF_NAME_X, y + LINE_GAP, v->about[i], i == PREFS_NAME && v->about_warn ? C_WARN : (sel ? C_GRAY3 : C_GRAY2));
        color_t on = sel ? C_YELLOW : C_GRAY3;
        switch (i) {
        case PREFS_NAME:
            if (v->editing) {                        /* 노란 테두리 칸(글에 맞춰 자란다)과 깜빡이는 막대. 방 화면의 이름 칸과 같다 */
                int w = ui_text_w(v->edit), bw = w + 8 < 20 ? 20 : w + 8;
                ui_rect(full, PF_VAL_X - 3, y - 1, bw, 14, C_BLACK);
                outline(full, PF_VAL_X - 3, y - 1, bw, 14, C_YELLOW);
                line_text(full, PF_VAL_X, y, v->edit, C_TEXT);
                if ((tick / 5) % 2 == 0) ui_line(full, PF_VAL_X + 1 + w, y + 1, PF_VAL_X + 1 + w, y + 10, C_YELLOW);
            } else {
                line_text(full, PF_VAL_X, y, v->name[0] ? v->name : "없음", v->name[0] ? C_TEXT : C_GRAY2);
            }
            break;
        case PREFS_MOUSE:
            pf_cells(full, PF_VAL_X, y + 2, PREFS_MOUSE_MAX, v->mouse, 7, 2, on);
            snprintf(num, sizeof num, "%d", v->mouse);
            line_text(full, PF_NUM_X, y, num, C_TEXT);
            break;
        case PREFS_HEADKEYS:
            pf_switch(full, PF_VAL_X, y, v->head_keys != 0, sel);
            break;
        case PREFS_HEADGAIN:
            pf_cells(full, PF_VAL_X, y + 2, v->gain_steps, v->gain_step, 4, 1, on);
            snprintf(num, sizeof num, "%.1f배", v->gain);
            ui_text(full, PF_NUM_X, y, num, C_TEXT);
            break;
        }
    }

    /* 키 안내. 이름을 고치는 중이면 정하기와 그만두기. 아니면 줄 고르기, 그 줄에서 하는 일(이름은 고치기, 나머지는 바꾸기),
     * 돌아가기 */
    key_hint_t k[3];
    int n = 0;
    if (v->editing) {
        k[n++] = (key_hint_t){ "ENTER", "정하기" };
        k[n++] = (key_hint_t){ "ESC", "그만두기" };
    } else {
        k[n++] = (key_hint_t){ "W S", "고르기" };
        k[n++] = v->sel == PREFS_NAME ? (key_hint_t){ "ENTER", "고치기" } : (key_hint_t){ "A D", "바꾸기" };
        k[n++] = (key_hint_t){ "Q", "돌아가기" };
    }
    key_hints(full, k, n);
}

void scene_message(canvas_t *full, const char *line, color_t col)
{
    ui_clear(full, C_BG);
    center_text(full, 60, line, col);
}
