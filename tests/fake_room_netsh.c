/* 검사용 가짜 netsh.exe(tests/test_room.c). interface portproxy show v4tov4 에 FAKE_ROOM_PROXY 파일의 줄을 진짜의 꼴로
 * 찍는다(줄 끝은 \r\n. 한국어 윈도우에서는 머리글이 다른 코드 페이지로 와서 깨진다. 읽는 쪽은 숫자 줄만 본다).
 * 열린 것이 없으면 진짜처럼 아무것도 찍지 않는다.
 *   FAKE_ROOM_PROXY  열려 있는 portproxy 줄들(가짜 powershell이 적는다)
 *   FAKE_ROOM_LOG    받은 명령을 한 줄씩 적을 파일(없으면 적지 않는다)
 *   FAKE_HANG        받은 명령에 이 글자열이 들어 있으면 답하지 않고 멈춰 있다 */
#include "fake.h"

int main(int argc, char **argv)
{
    char args[16384], buf[65536];
    fake_join(argc, argv, args, sizeof args);
    fake_log("FAKE_ROOM_LOG", "netsh", args);
    fake_hang(args, 60);
    const char *proxy = getenv("FAKE_ROOM_PROXY");
    struct stat st;
    if (strcmp(args, "interface portproxy show v4tov4") == 0 && proxy && stat(proxy, &st) == 0 && st.st_size > 0) {
        fputs("\r\nListen on ipv4:             Connect to ipv4:\r\n\r\n", stdout);
        fputs("Address         Port        Address         Port\r\n", stdout);
        fputs("--------------- ----------  --------------- ----------\r\n", stdout);
        int fd = open(proxy, O_RDONLY | O_CLOEXEC);
        for (ssize_t n; fd >= 0 && (n = read(fd, buf, sizeof buf)) > 0;) fwrite(buf, 1, (size_t)n, stdout);
        if (fd >= 0) close(fd);
        fputs("\r\n", stdout);
    }
    return 0;
}
