/* 준비 안내(ui/guide.c)의 문구 고르기.
 *   - 로비: 준비 전이면 SPACE, 준비한 방장은 모두 준비됐을 때만 R, 아니면 기다림. 방장이 아니면 방장을 기다림.
 *     혼자인 방장도 준비하면 R로 시작한다고 알린다. 관전자에게는 안내가 없다
 *   - 규칙 카드: 누르기 전이면 SPACE, 누른 뒤에는 몇 명이 눌렀는지, 모두 누르면 곧 시작. 관전이면 구경.
 *     저절로 시작까지 20초 이하일 때만 남은 초
 *   - 글자 칸 한 줄은 키 이름과 말을 붙인 것이다
 *   - 눈길을 끄는 밝기는 0~1이고 다섯 단계이며 초당 세 번보다 훨씬 느리게 오르내린다 */
#include "ui/guide.h"
#include "t.h"

#include <string.h>

static int has(const char *s, const char *part) { return s && strstr(s, part) != NULL; }

static void lobby(void)
{
    guide_t g = guide_lobby(1, 0, 0, 2, 3);                          /* 준비 전 */
    T_EQ_INT(g.tone, GUIDE_PRESS);
    T_CHECK(g.key && !strcmp(g.key, "SPACE"));
    T_CHECK(has(g.say, "준비"));

    g = guide_lobby(1, 1, 1, 3, 3);                                  /* 방장, 모두 준비 */
    T_EQ_INT(g.tone, GUIDE_PRESS);
    T_CHECK(g.key && !strcmp(g.key, "R"));
    T_CHECK(has(g.say, "시작"));

    g = guide_lobby(1, 1, 1, 2, 3);                                  /* 방장, 한 명 아직 */
    T_EQ_INT(g.tone, GUIDE_WAIT);
    T_CHECK(g.key == NULL);
    T_CHECK(has(g.say, "기다려요"));
    T_CHECK(has(g.say, "2/3"));

    g = guide_lobby(1, 1, 0, 3, 3);                                  /* 방장이 아님, 모두 준비 */
    T_EQ_INT(g.tone, GUIDE_WAIT);
    T_CHECK(g.key == NULL);
    T_CHECK(has(g.say, "방장"));

    g = guide_lobby(1, 1, 0, 2, 3);                                  /* 방장이 아님, 한 명 아직 */
    T_EQ_INT(g.tone, GUIDE_WAIT);
    T_CHECK(has(g.say, "2/3"));

    g = guide_lobby(1, 0, 1, 0, 1);                                  /* 혼자, 준비 전: 혼자서도 된다고 */
    T_CHECK(g.key && !strcmp(g.key, "SPACE"));
    T_CHECK(has(g.sub, "혼자"));
    g = guide_lobby(1, 1, 1, 1, 1);                                  /* 혼자, 준비함: R로 시작 */
    T_CHECK(g.key && !strcmp(g.key, "R"));
    T_CHECK(has(g.sub, "혼자"));

    g = guide_lobby(0, 0, 0, 1, 2);                                  /* 관전자 */
    T_EQ_INT(g.tone, GUIDE_NONE);
    g = guide_lobby(1, 0, 0, 0, 0);                                  /* 목록이 아직 비었다 */
    T_EQ_INT(g.tone, GUIDE_NONE);
}

static void card(void)
{
    guide_t g = guide_card(1, 0, 0, 3, 0);                           /* 누르기 전 */
    T_EQ_INT(g.tone, GUIDE_PRESS);
    T_CHECK(g.key && !strcmp(g.key, "SPACE"));
    T_CHECK(has(g.say, "준비"));
    T_EQ_INT(g.sub[0], 0);

    g = guide_card(1, 1, 1, 3, 0);                                   /* 누른 뒤 */
    T_EQ_INT(g.tone, GUIDE_DONE);
    T_CHECK(g.key == NULL);
    T_CHECK(has(g.say, "준비 완료"));
    T_CHECK(has(g.say, "기다려요"));
    T_CHECK(has(g.say, "1/3"));

    g = guide_card(1, 1, 3, 3, 0);                                   /* 모두 누름 */
    T_EQ_INT(g.tone, GUIDE_DONE);
    T_CHECK(has(g.say, "곧 시작"));

    g = guide_card(0, 0, 1, 2, 0);                                   /* 관전 */
    T_EQ_INT(g.tone, GUIDE_WAIT);
    T_CHECK(g.key == NULL);
    T_CHECK(has(g.say, "1/2"));

    g = guide_card(1, 0, 0, 2, 12);                                  /* 저절로 시작까지 12초 */
    T_CHECK(has(g.sub, "12초"));
    g = guide_card(1, 1, 1, 2, 5);
    T_CHECK(has(g.sub, "5초"));
    g = guide_card(1, 0, 0, 2, 45);                                  /* 아직 멀다: 적지 않는다 */
    T_EQ_INT(g.sub[0], 0);
    g = guide_card(1, 1, 2, 2, 5);                                   /* 모두 눌렀으면 곧 시작이니 적지 않는다 */
    T_EQ_INT(g.sub[0], 0);
}

static void text_line(void)
{
    char buf[96];
    guide_t g = guide_card(1, 0, 0, 3, 0);
    guide_text(&g, buf, sizeof buf);
    T_CHECK(!strcmp(buf, "SPACE를 눌러 준비해요!"));
    g = guide_lobby(1, 1, 1, 2, 2);
    guide_text(&g, buf, sizeof buf);
    T_CHECK(!strcmp(buf, "R을 누르면 시작해요!"));
    g = guide_card(1, 1, 1, 3, 0);
    guide_text(&g, buf, sizeof buf);
    T_CHECK(!strcmp(buf, g.say));
    char tiny[6];                                                    /* 모자란 자리에도 넘치지 않는다 */
    guide_text(&g, tiny, sizeof tiny);
    T_CHECK(strlen(tiny) < sizeof tiny);
}

static void pulse(void)
{
    float lo = 1.0f, hi = 0.0f;
    int flips = 0, steps = 0;
    float prev = guide_pulse(0.0);
    for (int i = 1; i <= 1000; i++) {                                /* 10초를 0.01초 간격으로 */
        float v = guide_pulse(i * 0.01);
        T_CHECK(v >= 0.0f && v <= 1.0f);
        if (v < lo) lo = v;
        if (v > hi) hi = v;
        if (v != prev) steps++;
        if ((v > 0.5f) != (prev > 0.5f)) flips++;
        prev = v;
    }
    T_CHECK(lo == 0.0f && hi == 1.0f);
    T_CHECK(flips <= 2 * 10 * 1);                                    /* 밝음과 어두움의 오감이 초당 한 번 이하 */
    T_CHECK(steps < 100);                                            /* 단계로 끊어서 다시 그리는 일이 적다 */
}

int main(void)
{
    lobby();
    card();
    text_line();
    pulse();
    T_DONE();
}
