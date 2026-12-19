/* 검사용 가짜 usbipd.exe(tests/test_wslbt.c). 진짜 usbipd-win이 찍는 꼴로 답한다(줄 끝은 \r\n, 이름은 한국어 윈도우의 것).
 *   FAKE_USBIPD_STATE   블루투스 어댑터의 상태를 적어 둔 파일: Not shared, Shared, Attached,
 *                       none(목록에 블루투스 어댑터가 없다), flood(목록 앞에 아주 긴 출력이 붙고 어댑터는 Shared).
 *                       attach가 Attached로, detach가 Shared로 고쳐 쓴다(bind는 가짜 powershell이 고친다)
 *   FAKE_USBIPD_ATTACH  fail이면 attach가 진짜가 찍는 오류를 찍고 1로 끝난다
 *   FAKE_SYSFS          attach가 여기에 hci0을 만들고 detach가 지운다(커널에 어댑터가 나타나는 것을 흉내 낸다)
 *   FAKE_WSLBT_LOG      받은 명령을 한 줄씩 적을 파일(없으면 적지 않는다)
 *   FAKE_HANG           받은 명령에 이 글자열이 들어 있으면 답하지 않고 멈춰 있다(기다림의 한도를 볼 때)
 * 가짜 winget(tests/fake_winget.c)이 이 실행 파일을 깔리는 자리에 복사한다 */
#include "fake.h"

int main(int argc, char **argv)
{
    char args[16384], state[256], hci[4096];
    fake_join(argc, argv, args, sizeof args);
    fake_log("FAKE_WSLBT_LOG", "usbipd", args);
    fake_hang(args, 10);
    const char *state_path = getenv("FAKE_USBIPD_STATE");
    fake_read(state_path, state, sizeof state);
    const char *cmd = argc > 1 ? argv[1] : "";
    const char *sysfs = fake_env("FAKE_SYSFS", NULL);
    if (sysfs) snprintf(hci, sizeof hci, "%s/hci0", sysfs);

    if (strcmp(cmd, "list") == 0) {
        if (strcmp(state, "flood") == 0) {
            for (int i = 0; i < 2000; i++)
                fputs("1-1    0000:0000  USB filler device                                             Not shared\r\n", stdout);
            snprintf(state, sizeof state, "Shared");
        }
        fputs("Connected:\r\n", stdout);
        fputs("BUSID  VID:PID    DEVICE                                                        STATE\r\n", stdout);
        fputs("2-4    046d:c092  G102 LIGHTSYNC, USB 입력 장치, VHF(가상 HID 프레임워크) HID 장치           Not shared\r\n", stdout);
        fputs("2-5    3277:0059  ASUS FHD webcam, ASUS IR camera, USB 입력 장치, Camera DFU De...  Not shared\r\n", stdout);
        if (strcmp(state, "none") != 0)
            printf("2-6    8087:0037  인텔(R) 무선 Bluetooth(R)                                         %s\r\n", state);
        fputs("\r\nPersisted:\r\nGUID                                  DEVICE\r\n", stdout);
    } else if (strcmp(cmd, "attach") == 0) {
        if (strcmp(fake_env("FAKE_USBIPD_ATTACH", ""), "fail") == 0) {
            fputs("usbipd: error: The device appears to be used by Windows; stop the software using the device, "
                  "or bind the device using the '--force' option.\r\n", stderr);
            return 1;
        }
        fputs("usbipd: info: Using WSL distribution 'Ubuntu-24.04' to attach; "
              "the device will be available in all WSL 2 distributions.\r\n", stdout);
        fake_write(state_path, "Attached");
        if (sysfs) fake_mkdir_p(hci);
    } else if (strcmp(cmd, "detach") == 0) {
        fake_write(state_path, "Shared");
        if (sysfs) rmdir(hci);
    } else {
        fprintf(stderr, "usbipd: error: Unrecognized command or argument '%s'.\r\n", cmd);
        return 1;
    }
    return 0;
}
