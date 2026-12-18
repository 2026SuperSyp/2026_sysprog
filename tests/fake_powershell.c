/* 검사용 가짜 powershell.exe(tests/test_wslbt.c). 받는 명령은 둘뿐이다: winget으로 usbipd 깔기, 관리자 권한으로 usbipd bind 띄우기.
 *   FAKE_PS_MODE       accept(기본): 사람이 허락했다. bind면 FAKE_USBIPD_STATE의 Not shared를 Shared로 고친다.
 *                      winget이면 FAKE_INSTALL_TO가 있을 때 그 자리에 가짜 usbipd(이 실행 파일 옆의 fake_usbipd)를 놓는다
 *                      refuse: 사람이 거절했다. 아무것도 고치지 않고 진짜가 찍는 오류를 찍고 1로 끝난다
 *   FAKE_INSTALL_TO    winget이 usbipd를 깔 자리(없으면 깔리는 것이 없다)
 *   FAKE_USBIPD_STATE  가짜 usbipd가 알리는 어댑터의 상태를 적은 파일(tests/fake_usbipd.c)
 *   FAKE_WSLBT_LOG     받은 명령을 한 줄씩 적을 파일(없으면 적지 않는다)
 *   FAKE_HANG          받은 명령에 이 글자열이 들어 있으면 답하지 않고 멈춰 있다(기다림의 한도를 볼 때) */
#include "fake.h"

#include <libgen.h>

/* 이 실행 파일 옆의 fake_usbipd를 to에 복사하고 실행할 수 있게 한다. 되면 0 */
static int install_usbipd(const char *to)
{
    char self[4096], from[4200], buf[65536];
    ssize_t n = readlink("/proc/self/exe", self, sizeof self - 1);
    if (n < 0) return -1;
    self[n] = '\0';
    snprintf(from, sizeof from, "%s/fake_usbipd", dirname(self));
    int in = open(from, O_RDONLY | O_CLOEXEC);
    if (in < 0) { fprintf(stderr, "cp: cannot stat '%s': %s\n", from, strerror(errno)); return -1; }
    int out = open(to, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0755);
    if (out < 0) { fprintf(stderr, "cp: cannot create regular file '%s': %s\n", to, strerror(errno)); close(in); return -1; }
    int ok = 1;
    while ((n = read(in, buf, sizeof buf)) > 0)
        if (write(out, buf, (size_t)n) != n) { ok = 0; break; }
    if (n < 0) ok = 0;
    close(in);
    if (close(out) < 0) ok = 0;
    return ok && chmod(to, 0755) == 0 ? 0 : -1;
}

int main(int argc, char **argv)
{
    char args[16384], state[256];
    fake_join(argc, argv, args, sizeof args);
    fake_log("FAKE_WSLBT_LOG", "powershell", args);
    fake_hang(args, 10);
    if (strcmp(fake_env("FAKE_PS_MODE", "accept"), "refuse") == 0) {
        fputs("Start-Process : This command cannot be run due to the error: The operation was canceled by the user.\r\n", stderr);
        return 1;
    }
    if (strstr(args, "winget")) {
        fputs("Found USBIPD-WIN [dorssel.usbipd-win] Version 4.3.0\r\n", stdout);
        const char *to = fake_env("FAKE_INSTALL_TO", NULL);
        if (to) {
            fflush(stdout);
            if (install_usbipd(to) == 0) fputs("Successfully installed\r\n", stdout);
        }
    } else if (strstr(args, "bind")) {
        const char *state_path = getenv("FAKE_USBIPD_STATE");
        fake_read(state_path, state, sizeof state);
        if (strcmp(state, "Not shared") == 0) fake_write(state_path, "Shared");
    }
    return 0;
}
