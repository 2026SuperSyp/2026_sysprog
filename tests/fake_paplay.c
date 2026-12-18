/* 검사용 가짜 paplay(tests/test_snd.c). 표준 입력을 끝까지 읽고, 받은 인자와 바이트 수를 한 파일에 적는다.
 *   FAKE_PAPLAY_OUT   적을 파일. "paplay 인자...\nbytes=N\n"
 * 진짜 paplay처럼 표준 입력이 닫히면 끝난다 */
#include "fake.h"

int main(int argc, char **argv)
{
    char args[4096], line[4200];
    fake_join(argc, argv, args, sizeof args);
    long total = 0;
    char buf[8192];
    for (;;) {
        ssize_t r = read(STDIN_FILENO, buf, sizeof buf);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) break;
        total += r;
    }
    int n = snprintf(line, sizeof line, "paplay %s\nbytes=%ld\n", args, total);
    if (n > 0) fake_write(fake_env("FAKE_PAPLAY_OUT", NULL), line);
    return 0;
}
