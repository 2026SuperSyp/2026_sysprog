/* 미니게임 진행 화면과 판정 화면의 픽셀 그림(ui/play_hd.c, ui/result_hd.c)에서 계산만 하는 곳을 본다.
 *   - 판정 화면의 바탕 넷: 네 라운드마다 넷이 한 번씩 나오고, 같은 열쇠면 늘 같은 차례이고, 열쇠마다 차례가 고르게 갈린다.
 *     라운드가 넷보다 많아도(--rounds) 네 라운드 묶음마다 다시 한 번씩 나온다
 *   - 진행 화면의 마우스: 그림의 픽셀을 내 칸의 좌표로 바꾸고(배율 2~10), 그것을 서버가 받는 전체 화면 좌표로 바꾸면
 *     서버(compose_my_pane_xy)가 같은 칸 좌표로 되돌린다
 *   - 픽셀 글꼴: 이름이 칸에 들어가게 줄이기 */
#include "ui/arcade.h"
#include "t.h"

#include <string.h>

static void bg_rounds(void)
{
    /* 묶음마다 넷이 한 번씩 */
    for (uint32_t key = 0; key < 400; key += 7)
        for (int block = 0; block < 4; block++) {
            int seen[ART_RESULT_BGS] = { 0 };
            for (int pos = 0; pos < ART_RESULT_BGS; pos++) {
                int b = art_result_bg(key * 2654435761u, block * ART_RESULT_BGS + pos + 1);
                T_CHECK(b >= 0 && b < ART_RESULT_BGS);
                if (b >= 0 && b < ART_RESULT_BGS) seen[b]++;
            }
            for (int b = 0; b < ART_RESULT_BGS; b++) T_EQ_INT(seen[b], 1);
        }
    /* 같은 열쇠는 같은 차례(모든 참가자가 같은 바탕을 본다) */
    for (int r = 1; r <= 12; r++) T_EQ_INT(art_result_bg(12345u, r), art_result_bg(12345u, r));
    /* 열쇠가 다르면 차례가 갈린다: 24가지가 다 나오고 어느 것도 너무 잦지 않다 */
    int count[24] = { 0 };
    for (uint32_t key = 0; key < 2400; key++) {
        int code = 0;
        for (int pos = 0; pos < 4; pos++) code = code * 4 + art_result_bg(key * 40503u + 17u, pos + 1);
        int idx = -1, k = 0;
        for (int a = 0; a < 4; a++)
            for (int b = 0; b < 4; b++)
                for (int c = 0; c < 4; c++)
                    for (int d = 0; d < 4; d++) {
                        if (a == b || a == c || a == d || b == c || b == d || c == d) continue;
                        if (code == ((a * 4 + b) * 4 + c) * 4 + d) idx = k;
                        k++;
                    }
        T_CHECK(idx >= 0);
        if (idx >= 0) count[idx]++;
    }
    for (int i = 0; i < 24; i++) T_CHECK(count[i] > 40 && count[i] < 180);
    /* 다음 묶음은 지난 묶음과 차례가 달라지는 일이 많다 */
    int same = 0;
    for (uint32_t key = 0; key < 200; key++) {
        int eq = 1;
        for (int pos = 1; pos <= 4; pos++) eq &= art_result_bg(key, pos) == art_result_bg(key, pos + 4);
        same += eq;
    }
    T_CHECK(same < 40);
    /* 라운드 0이나 음수도 범위 안 */
    T_CHECK(art_result_bg(1u, 0) >= 0 && art_result_bg(1u, 0) < ART_RESULT_BGS);
    /* 열쇠: 제목과 이름이 같으면 같고, 하나라도 다르면 다르다. 이름 순서도 따진다 */
    const char *a[3] = { "민수", "Alice", "철수" }, *b[3] = { "민수", "Alice", "철수" }, *c[3] = { "Alice", "민수", "철수" };
    T_EQ_INT(art_result_key("파리 잡기", a, 3), art_result_key("파리 잡기", b, 3));
    T_CHECK(art_result_key("파리 잡기", a, 3) != art_result_key("배 젓기", a, 3));
    T_CHECK(art_result_key("파리 잡기", a, 3) != art_result_key("파리 잡기", c, 3));
    T_CHECK(art_result_key("파리 잡기", a, 3) != art_result_key("파리 잡기", a, 2));
    const char *e[2] = { "ab", "" }, *f[2] = { "a", "b" };       /* 이름 사이의 경계도 따진다 */
    T_CHECK(art_result_key("x", e, 2) != art_result_key("x", f, 2));
}

static void play_mouse(void)
{
    for (int n = 2; n <= HD_MAX_SCALE; n++) {               /* 그리는 쪽은 4배(가로 960)부터 쓰지만 변환은 어느 배율에서나 맞아야 한다 */
        int w = SCREEN_W * n, h = SCREEN_H * n, s = px_scale(w), x, y;
        T_EQ_INT(s, n * 5 / 6);
        T_CHECK(PX_GW * s <= w && PX_GH * s <= h);          /* 격자가 그림 안에 들어간다 */
        int ox = (w - PX_GW * s) / 2, oy = (h - PX_GH * s) / 2;
        /* 내 칸의 픽셀마다 그 안의 아무 자리(왼쪽 위, 가운데, 오른쪽 아래)를 눌러도 같은 칸 좌표 */
        int bad = 0, round_trip = 0;
        for (int py = 0; py < PANE_H; py++)
            for (int px = 0; px < PANE_W; px++) {
                int bx = ox + (ART_PLAY_ME_X + px) * s, by = oy + (ART_PLAY_ME_Y + py) * s;
                const int d[3] = { 0, s / 2, s - 1 };
                for (int k = 0; k < 3; k++) {
                    if (!art_play_pane_xy(w, h, bx + d[k], by + d[k], &x, &y) || x != px || y != py) bad++;
                }
                /* 서버가 받는 전체 화면 좌표로 바꿔 보내면 서버가 같은 칸 좌표로 되돌린다 */
                int sx, sy, qx = -1, qy = -1;
                if (!compose_pane_to_screen(px, py, &sx, &sy) || !compose_my_pane_xy(sx, sy, &qx, &qy) || qx != px || qy != py)
                    round_trip++;
            }
        T_EQ_INT(bad, 0);
        T_EQ_INT(round_trip, 0);
        /* 칸 밖(틀, 초파리 칸, 그림 둘레)은 칸이 아니다 */
        T_CHECK(!art_play_pane_xy(w, h, ox + (ART_PLAY_ME_X - 1) * s, oy + (ART_PLAY_ME_Y + 10) * s, &x, &y));
        T_CHECK(!art_play_pane_xy(w, h, ox + (ART_PLAY_ME_X + PANE_W) * s, oy + (ART_PLAY_ME_Y + 10) * s, &x, &y));
        T_CHECK(!art_play_pane_xy(w, h, ox + (ART_PLAY_ME_X + 10) * s, oy + (ART_PLAY_ME_Y - 1) * s, &x, &y));
        T_CHECK(!art_play_pane_xy(w, h, ox + (ART_PLAY_ME_X + 10) * s, oy + (ART_PLAY_ME_Y + PANE_H) * s, &x, &y));
        T_CHECK(!art_play_pane_xy(w, h, 0, 0, &x, &y));
        T_CHECK(!art_play_pane_xy(w, h, w - 1, h - 1, &x, &y));
        T_CHECK(!art_play_pane_xy(w, h, -5, -5, &x, &y));
    }
    /* 칸 밖의 칸 좌표는 바꾸지 않는다 */
    int sx, sy;
    T_CHECK(!compose_pane_to_screen(-1, 0, &sx, &sy));
    T_CHECK(!compose_pane_to_screen(0, PANE_H, &sx, &sy));
}

/* 매끈한 글자의 너비는 격자 칸이고 그림 크기와 무관하다: 한글은 한 글자가 size칸, 영문과 숫자 조각은 1.38배 칸의 반 폭 */
static int near(float a, float b) { return a - b < 0.01f && b - a < 0.01f; }

static void fit_names(void)
{
    T_CHECK(near(tx_w(7.0f, "민수"), 14.0f));
    T_CHECK(near(tx_w(7.0f, "AB"), 2.0f * 3.5f * 1.38f));
    T_CHECK(near(tx_w(7.0f, "R 부활"), 2.0f * 3.5f * 1.38f + 14.0f));   /* 빈칸은 앞 조각에 붙는다 */
    T_CHECK(near(tx_w(7.0f, ""), 0.0f));
    char out[64];
    tx_fit(7.0f, "민수", 200.0f, out, sizeof out);
    T_CHECK(strcmp(out, "민수") == 0);                    /* 들어가면 그대로 */
    const char *longest = "ABCDEFGHIJKLMNO";               /* 15자(이름의 한도) */
    tx_fit(7.0f, longest, 40.0f, out, sizeof out);
    T_CHECK(tx_w(7.0f, out) <= 40.0f);
    T_CHECK(strstr(out, "\xE2\x80\xA6") != NULL);          /* 줄였으면 "…"로 끝난다 */
    tx_fit(7.0f, "가나다라마바사아자", 30.0f, out, sizeof out);
    T_CHECK(tx_w(7.0f, out) <= 30.0f);
    T_CHECK(strncmp(out, "가", 3) == 0);                    /* 글자 경계에서 자른다 */
    tx_fit(7.0f, "가나다", 1.0f, out, sizeof out);          /* 한 글자도 안 들어가도 망가지지 않는다 */
    T_CHECK(strlen(out) < sizeof out);
    T_EQ_INT(pf_cap(), 11);                                /* 큰 한마디의 픽셀 글꼴(Galmuri11 Bold)을 읽었다 */
}

int main(void)
{
    bg_rounds();
    play_mouse();
    fit_names();
    T_DONE();
}
