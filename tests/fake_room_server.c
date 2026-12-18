/* 검사용 가짜 서버(tests/test_room.c). 받은 인자를 적고 포트는 열지 않은 채 멈춰 있다(뜨기는 했는데 접속이 되지 않는 서버).
 *   FAKE_ROOM_LOG  받은 인자를 한 줄로 적을 파일(없으면 적지 않는다)
 * 60초가 지나면 스스로 끝난다 */
#include "fake.h"

int main(int argc, char **argv)
{
    char args[16384];
    fake_join(argc, argv, args, sizeof args);
    fake_log("FAKE_ROOM_LOG", "server", args);
    fake_sleep_ms(60000);
    return 0;
}
