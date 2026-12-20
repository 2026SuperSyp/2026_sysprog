/* 키보드 자판 그림. 규칙 설명과 보스전 안내에서 키를 글자 대신 자판 모양으로 그린다.
 *
 * 자판은 밝은 윗면과 그 아래 2픽셀의 어두운 옆면으로 되어 있어서 튀어나온 키처럼 보인다. 그 화면이 떠 있는 동안
 * 사람이 누른 키는 옆면이 없어지고 2픽셀 내려앉은 노란 윗면(눌림)으로, 한 번이라도 눌러 본 키는 초록 윗면으로
 * 그린다. 누른 키는 클라이언트가 적어 넘긴다(keycap_press_t). 글자는 ui_text로 써서 픽셀 그림으로 보낼 때는
 * 실제 해상도로 다시 그려진다. */
#include "ui/ui_internal.h"

#include <stdio.h>
#include <string.h>

/* ---- 조작 글 나누기 ---- */
/* 조작 글("A D 젓기 W 물튀김 F 열매", "스페이스 또는 W")을 묶음으로 나눈다. 묶음은 키 몇 개와 그 키로 하는 일이다.
 * 키는 영문 한 글자, 숫자 한 글자, "스페이스"/"SPACE", "마우스"/"클릭", "ESC"이고, 그 밖의 낱말은 앞의 키들이 하는 일이다.
 * "또는"은 앞뒤의 키를 한 묶음으로 둔다. 하는 일이 적혀 있지 않은 묶음은 키를 보고 채운다(A D는 "좌우 이동" 등) */
static int key_token(char *t)
{
    if (!strcmp(t, "스페이스") || !strcmp(t, "SPACE")) { strcpy(t, "SPACE"); return 1; }
    if (!strcmp(t, "마우스") || !strcmp(t, "클릭")) return 1;
    if (!strcmp(t, "ESC")) return 1;                              /* 일시 정지(혼자일 때 클라이언트가 붙인다) */
    if (t[0] && !t[1] && ((t[0] >= 'A' && t[0] <= 'Z') || (t[0] >= 'a' && t[0] <= 'z') || (t[0] >= '0' && t[0] <= '9'))) {
        if (t[0] >= 'a') t[0] = (char)(t[0] - ('a' - 'A'));
        return 1;
    }
    return 0;
}

int keycap_parse(const char *controls, const char *verb, keycap_group_t g[KEYCAP_GROUPS])
{
    char buf[128];
    int n = 0;
    snprintf(buf, sizeof buf, "%s", controls ? controls : "");
    memset(g, 0, sizeof(keycap_group_t) * KEYCAP_GROUPS);
    for (char *save = NULL, *t = strtok_r(buf, " ", &save); t; t = strtok_r(NULL, " ", &save)) {
        if (!strcmp(t, "또는")) continue;
        if (key_token(t)) {
            /* 하는 일까지 적힌 묶음 뒤의 키: 새 묶음. ESC는 늘 따로 묶는다: 진행 화면이 혼자일 때 끝에 "ESC 일시 정지"를 붙이는데,
             * 하는 일을 적지 않은 조작("스페이스 또는 W", "A D")이면 앞의 키와 한 묶음이 되어 "SPACE W ESC 일시 정지"로 읽혔다 */
            if (n == 0 || g[n - 1].what[0] || !strcmp(t, "ESC")) {
                if (n == KEYCAP_GROUPS) break;
                n++;
            }
            keycap_group_t *k = &g[n - 1];
            if (k->n < KEYCAP_GROUP_KEYS) snprintf(k->key[k->n++], sizeof k->key[0], "%s", t);
        } else if (n > 0) {
            keycap_group_t *k = &g[n - 1];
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

int keycap_code_bit(int code)
{
    if (code >= 'a' && code <= 'z') code -= 'a' - 'A';
    if (code >= 'A' && code <= 'Z') return code - 'A';
    if (code >= '0' && code <= '9') return 26 + code - '0';
    if (code == ' ') return KEY_BIT_SPACE;
    if (code == '\t') return KEY_BIT_TAB;
    return -1;
}

int keycap_bit(const char *label)
{
    if (!label || !label[0]) return -1;
    if (!label[1]) return keycap_code_bit((unsigned char)label[0]);
    if (!strcmp(label, "SPACE") || !strcmp(label, "스페이스")) return KEY_BIT_SPACE;
    if (!strcmp(label, "클릭") || !strcmp(label, "마우스")) return KEY_BIT_CLICK;
    if (!strcmp(label, "TAB")) return KEY_BIT_TAB;
    return -1;
}

int ui_keycap_w(const char *label)
{
    int w = ui_text_w(label ? label : "") + 6;
    if (label && !strcmp(label, "SPACE")) w += 6;                /* 스페이스 바는 길쭉하게 */
    return w < 11 ? 11 : w;
}

/* 모서리를 한 픽셀씩 깎은 네모 */
static void chamfer(canvas_t *c, int x, int y, int w, int h, color_t col)
{
    ui_rect(c, x + 1, y, w - 2, h, col);
    ui_rect(c, x, y + 1, w, h - 2, col);
}

/* 낮은 자판(게임 화면의 위 띠용, 높이 KEYCAP_MINI_H). 영문만 쓴다: 한글 자판 이름은 영문으로 바꾼다 */
static const char *mini_label(const char *label)
{
    if (!strcmp(label, "마우스") || !strcmp(label, "클릭")) return "MOUSE";
    if (!strcmp(label, "스페이스")) return "SPACE";
    return label;
}

int ui_keycap_mini_w(const char *label)
{
    int w = ui_text_w(mini_label(label ? label : "")) + 4;
    return w < 9 ? 9 : w;
}

int ui_keycap_mini(canvas_t *c, int x, int y, const char *label, const keycap_press_t *press)
{
    if (!label) return 0;
    const char *s = mini_label(label);
    int bit = keycap_bit(label), w = ui_keycap_mini_w(label), down = press && bit >= 0 && ((press->down >> bit) & 1u);
    int top = y + (down ? 1 : 0);
    if (!down) chamfer(c, x, top + 1, w, KEYCAP_MINI_H - 1, C_GRAY1);      /* 옆면 1픽셀 */
    chamfer(c, x, top, w, KEYCAP_MINI_H - 1, down ? C_YELLOW : C_GRAY3);
    ui_text(c, x + (w - ui_text_w(s)) / 2, top + 1, s, C_BLACK);
    return w;
}

int ui_keycap(canvas_t *c, int x, int y, const char *label, const keycap_press_t *press)
{
    if (!label) return 0;
    int bit = keycap_bit(label), w = ui_keycap_w(label), tw = ui_text_w(label);
    int fh = ui_text_h(label) + 3;                               /* 윗면의 높이: 영문 11, 한글 15 */
    int top = y + KEYCAP_H - 2 - fh;                             /* 아래를 맞춘다(한 줄의 자판들이 같은 바닥에 선다) */
    int down = press && bit >= 0 && ((press->down >> bit) & 1u);
    int tried = press && bit >= 0 && ((press->tried >> bit) & 1u);
    color_t face = down ? C_YELLOW : (tried ? C_GOOD : C_GRAY3), side = tried ? C_GREEN : C_GRAY1;
    if (down) top += 2;                                          /* 눌린 키: 옆면만큼 내려앉는다 */
    else chamfer(c, x, top + 2, w, fh, side);
    chamfer(c, x, top, w, fh, face);
    ui_text(c, x + (w - tw) / 2, top + 2, label, C_BLACK);
    return w;
}
