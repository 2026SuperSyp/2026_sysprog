/* 입력 해석(ui/input.c): Windows Terminal이 키를 누름·뗌으로 따로 알릴 때(win32-input-mode) 글자가 빠지지 않는가.
 *   한글 한 글자는 UTF-8로 세 바이트다. 세 바이트가 그 글자의 사건 하나에서 다 나와야 한다(전에는 한 바이트만 나오고
 *   나머지는 다음 글자를 칠 때까지 갇혀서, 이름을 "홍길동"이라고 치면 "홍"만 들어갔다).
 *   영문 글자, 싸여 온 마우스 보고, 방향키는 전과 같아야 한다.
 * 클라이언트가 하듯, 버퍼에 든 것을 input_parse가 0을 돌려줄 때까지 꺼낸다 */
#include "ui/ui_internal.h"
#include "t.h"

#include <string.h>

/* seq를 다 해석해 나온 키 사건의 코드를 out에 모은다(누른 것만). 사건의 수를 돌려준다 */
static int feed(const char *seq, uint16_t *out, int max)
{
    uint8_t buf[512];
    size_t len = strlen(seq), used;
    in_event_t ev;
    int n = 0, guard = 0;
    memcpy(buf, seq, len);
    while (len > 0 && input_parse(buf, len, &ev, &used) && guard++ < 1000) {
        memmove(buf, buf + used, len - used);
        len -= used;
        if (ev.kind == IN_KEY && n < max) out[n++] = ev.code;
    }
    T_EQ_INT(len, 0);                                    /* 남기는 것 없이 다 먹는다 */
    T_CHECK(guard < 1000);                               /* 제자리에서 돌지 않는다 */
    return n;
}

static void test_hangul(void)
{
    uint16_t k[32];
    /* '홍'(U+D64D = 54861)의 누름과 뗌. 키 번호 없이 글자만 온다. UTF-8로 ED 99 8D */
    int n = feed("\033[0;0;54861;1;0;1_\033[0;0;54861;0;0;1_", k, 32);
    T_EQ_INT(n, 3);
    T_CHECK(k[0] == 0xED && k[1] == 0x99 && k[2] == 0x8D);

    /* 세 글자를 잇달아 치고 ENTER: 아홉 바이트가 순서대로, 그 뒤에 ENTER */
    n = feed("\033[0;0;54861;1;0;1_\033[0;0;54861;0;0;1_"        /* 홍 */
             "\033[0;0;44600;1;0;1_\033[0;0;44600;0;0;1_"        /* 길 U+AE38: EA B8 B8 */
             "\033[0;0;46041;1;0;1_\033[0;0;46041;0;0;1_"        /* 동 U+B3D9: EB 8F 99 */
             "\033[13;28;13;1;0;1_\033[13;28;13;0;0;1_", k, 32);
    T_EQ_INT(n, 10);
    static const uint16_t want[10] = { 0xED, 0x99, 0x8D, 0xEA, 0xB8, 0xB8, 0xEB, 0x8F, 0x99, 13 };
    T_CHECK(memcmp(k, want, sizeof want) == 0);

    /* 키 번호가 붙어 와도(입력기가 넘긴 키) 글자가 영문이 아니면 글자로 다룬다 */
    n = feed("\033[229;0;54861;1;0;1_\033[229;0;54861;0;0;1_", k, 32);
    T_EQ_INT(n, 3);
    T_CHECK(k[0] == 0xED && k[2] == 0x8D);

    /* 두 바이트짜리 글자(é, U+00E9: C3 A9) */
    n = feed("\033[0;0;233;1;0;1_", k, 32);
    T_EQ_INT(n, 2);
    T_CHECK(k[0] == 0xC3 && k[1] == 0xA9);
}

static void test_unchanged(void)
{
    uint16_t k[32];
    /* 영문 키: 누름 하나에 사건 하나(뗌은 IN_KEY_UP이라 세지 않는다) */
    int n = feed("\033[65;30;97;1;0;1_\033[65;30;97;0;0;1_", k, 32);
    T_EQ_INT(n, 1);
    T_EQ_INT(k[0], 'a');
    /* 싸여 온 영문 글자 */
    n = feed("\033[0;0;98;1;0;1_", k, 32);
    T_EQ_INT(n, 1);
    T_EQ_INT(k[0], 'b');
    /* 방향키 */
    n = feed("\033[37;75;0;1;0;1_", k, 32);
    T_EQ_INT(n, 1);
    T_EQ_INT(k[0], IN_K_LEFT);
    /* 보통 글자와 한글의 UTF-8 바이트가 그대로 올 때(win32 방식이 아닌 터미널) */
    n = feed("a\xED\x99\x8D", k, 32);
    T_EQ_INT(n, 4);
    T_CHECK(k[0] == 'a' && k[1] == 0xED && k[3] == 0x8D);

    /* 싸여 온 마우스 보고: ESC [ < 0 ; 10 ; 5 M 이 한 글자씩 온다. 끝 글자에서 마우스 사건 하나가 나온다 */
    static const char mouse[] = "\033[<0;10;5M";
    char seq[400] = "";
    for (size_t i = 0; i < sizeof mouse - 1; i++) {
        char one[40];
        snprintf(one, sizeof one, "\033[0;0;%d;1;0;1_", (unsigned char)mouse[i]);
        strcat(seq, one);
    }
    uint8_t buf[512];
    size_t len = strlen(seq), used;
    in_event_t ev, got = { 0 };
    int pointers = 0;
    memcpy(buf, seq, len);
    while (len > 0 && input_parse(buf, len, &ev, &used)) {
        memmove(buf, buf + used, len - used);
        len -= used;
        if (ev.kind == IN_POINTER) { pointers++; got = ev; }
    }
    T_EQ_INT(pointers, 1);
    T_CHECK(got.x == 9 && got.y == 4);
}

int main(void)
{
    test_hangul();
    test_unchanged();
    T_DONE();
}
