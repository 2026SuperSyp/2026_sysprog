/* 키보드 자판 그림. 규칙 설명과 보스전 안내에서 키를 글자 대신 자판 모양으로 그린다.
 *
 * 자판은 밝은 윗면과 그 아래 2픽셀의 어두운 옆면으로 되어 있어서 튀어나온 키처럼 보인다. 그 화면이 떠 있는 동안
 * 사람이 누른 키는 옆면이 없어지고 2픽셀 내려앉은 노란 윗면(눌림)으로, 한 번이라도 눌러 본 키는 초록 윗면으로
 * 그린다. 누른 키는 클라이언트가 적어 넘긴다(keycap_press_t). 글자는 ui_text로 써서 픽셀 그림으로 보낼 때는
 * 실제 해상도로 다시 그려진다. */
#include "ui/ui_internal.h"

#include <string.h>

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
