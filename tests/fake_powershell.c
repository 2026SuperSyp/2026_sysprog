/* 검사용 가짜 powershell.exe(tests/test_wslbt.c). 받는 명령은 관리자 권한으로 usbipd bind 띄우기 하나다
 * (usbipd 깔기는 이제 winget.exe를 바로 띄운다: tests/fake_winget.c).
 *   FAKE_PS_MODE       accept(기본): 사람이 허락했다. FAKE_USBIPD_STATE의 Not shared를 Shared로 고친다.
 *                      refuse: 사람이 거절했다. 아무것도 고치지 않고 진짜가 찍는 오류를 찍고 1로 끝난다
 *   FAKE_USBIPD_STATE  가짜 usbipd가 알리는 어댑터의 상태를 적은 파일(tests/fake_usbipd.c)
 *   FAKE_WSLBT_LOG     받은 명령을 한 줄씩 적을 파일(없으면 적지 않는다)
 *   FAKE_HANG          받은 명령에 이 글자열이 들어 있으면 답하지 않고 멈춰 있다(기다림의 한도를 볼 때) */
#include "fake.h"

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
    if (strstr(args, "Start-Process") && strstr(args, "-Verb RunAs") && strstr(args, "'bind'")) {
        const char *state_path = getenv("FAKE_USBIPD_STATE");
        fake_read(state_path, state, sizeof state);
        if (strcmp(state, "Not shared") == 0) fake_write(state_path, "Shared");
    }
    return 0;
}
