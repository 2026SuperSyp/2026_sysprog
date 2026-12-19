/* 3D 싸움의 살금살금(boss/sneak_want.h): Shift를 누른 채 움직이는 동안만 살금살금이다.
 * 대문자 이동 글자는 살금, 소문자는 보통, 이동 글자가 끊기면 보통. 누름과 뗌을 알려 주는 터미널은 눌린 키와 Shift를 본다.
 * 서버에 맞추는 키는 받은 상태와 바라는 상태가 다를 때만, 답을 기다리는 동안에는 다시 보내지 않는다 */
#include "boss/sneak_want.h"
#include "t.h"

static void test_case(void)
{
    sneak_want_t s;
    sneak_want_reset(&s);
    T_EQ_INT(sneak_want(&s, 0, 0, 1000), 0);                         /* 아무것도 오지 않았으면 보통 */
    T_EQ_INT(sneak_want_key(&s, 'W', 1000), 1);                     /* 이동 글자다 */
    T_EQ_INT(sneak_want(&s, 0, 0, 1010), 1);                         /* 대문자: 살금 */
    sneak_want_key(&s, 'a', 1020);
    T_EQ_INT(sneak_want(&s, 0, 0, 1030), 0);                         /* 소문자: 보통 */
    sneak_want_key(&s, 'D', 1040);
    T_EQ_INT(sneak_want(&s, 0, 0, 1050), 1);                         /* 마지막 글자를 따른다 */
    T_EQ_INT(sneak_want_key(&s, 'e', 1060), 0);                     /* 이동이 아닌 글자는 보지 않는다 */
    T_EQ_INT(sneak_want(&s, 0, 0, 1070), 1);
}

static void test_stop(void)
{
    sneak_want_t s;
    sneak_want_reset(&s);
    sneak_want_key(&s, 'S', 0);
    T_EQ_INT(sneak_want(&s, 0, 0, SNEAK_IDLE_MS - 1), 1);            /* 터미널의 되풀이가 시작되기 전의 틈은 이어진 것으로 친다 */
    T_EQ_INT(sneak_want(&s, 0, 0, SNEAK_IDLE_MS), 0);                /* 글자가 더 오지 않으면 멈춘 것: 보통 */
}

static void test_held(void)
{
    sneak_want_t s;
    sneak_want_reset(&s);
    T_EQ_INT(sneak_want(&s, 1, 1, 0), 1);                            /* 이동 키를 누른 채 Shift */
    T_EQ_INT(sneak_want(&s, 1, 0, 10), 0);                           /* Shift를 뗐다 */
    T_EQ_INT(sneak_want(&s, 0, 1, 20), 0);                           /* 움직이지 않으면 Shift만으로는 아니다 */
    sneak_want_key(&s, 'W', 30);                                     /* 키가 눌려 있으면 눌린 키와 Shift가 먼저다 */
    T_EQ_INT(sneak_want(&s, 1, 0, 40), 0);
    T_EQ_INT(sneak_want(&s, 0, 0, 40), 1);                           /* 아니면 받은 글자(누름과 뗌을 알려 주지 않는 터미널) */
}

static void test_sync(void)
{
    sneak_want_t s;
    sneak_want_reset(&s);
    T_EQ_INT(sneak_want_sync(&s, 0, 1, 0, 100), 0);                  /* 받은 상태와 같으면 보내지 않는다 */
    T_EQ_INT(sneak_want_sync(&s, 1, 1, 1, 100), 0);
    T_EQ_INT(sneak_want_sync(&s, 1, 1, 0, 100), 1);                  /* 다르면 한 번 보낸다 */
    T_EQ_INT(sneak_want_sync(&s, 1, 1, 0, 150), 0);                  /* 답을 기다리는 동안에는 다시 보내지 않는다 */
    T_EQ_INT(sneak_want_sync(&s, 1, 1, 0, 100 + SNEAK_WAIT_MS), 1);  /* 답이 끝내 오지 않으면 다시 보낸다 */
    T_EQ_INT(sneak_want_sync(&s, 1, 1, 1, 600), 0);                  /* 맞았다 */
    T_EQ_INT(sneak_want_sync(&s, 0, 1, 1, 610), 1);                  /* 맞은 뒤에 바뀌면 바로 보낸다 */
    T_EQ_INT(sneak_want_sync(&s, 1, 0, 0, 2000), 0);                 /* 걸을 수 없을 때(쓰러짐, 안내, 끝남)는 보내지 않는다 */
    T_EQ_INT(sneak_want_sync(&s, 1, 1, 0, 2001), 1);                 /* 다시 걸을 수 있으면 받은 상태에 맞춘다(재접속, 새 판) */
}

int main(void)
{
    test_case();
    test_stop();
    test_held();
    test_sync();
    T_DONE();
}
