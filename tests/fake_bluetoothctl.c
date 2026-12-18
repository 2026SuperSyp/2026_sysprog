/* 검사용 가짜 bluetoothctl. 표준 입력으로 받은 명령에 진짜가 찍는 글자열로 답한다(tests/test_btctl.c, test_pods_setup.c).
 *   FAKE_BT_MODE  ok(기본): 어댑터가 있고, 찾으면 에어팟 하나가 보이고, 짝짓기가 된다
 *                 noadapter: 어댑터가 없다      pairfail: 짝짓기가 실패한다
 *                 known: 전부터 알던 에어팟이 하나 있다(찾기에서는 보이지 않는다)
 *                 nodaemon: 블루투스 데몬이 꺼져 있다(기다린다는 말만 하고 아무 답도 하지 않는다)
 *                 handover: 뜰 때 FAKE_SYSFS 폴더에 hci0이 있으면 ok, 없으면 nodaemon(어댑터를 넘겨받기 전과 후)
 *   FAKE_BT_LOG   받은 명령을 한 줄씩 적을 파일(없으면 적지 않는다)
 * 명령 한 줄은 빈칸으로 나눈 첫 낱말(명령)과 둘째 낱말(인자)만 본다. 답은 명령마다 바로 내보낸다 */
#include "fake.h"

#define POD "11:22:33:44:55:66"

/* 표준 입력에서 한 줄을 읽어 첫 낱말과 둘째 낱말을 꺼낸다(셸의 read -r cmd arg rest).
 * 줄바꿈으로 끝나는 줄만 센다. 입력이 끝났으면 0 */
static int read_cmd(char *cmd, char *arg, size_t cap)
{
    static char line[4096];
    if (!fgets(line, sizeof line, stdin) || !strchr(line, '\n')) return 0;
    const char *s = line;
    char *dst[2] = { cmd, arg };
    for (int i = 0; i < 2; i++) {
        s += strspn(s, " \t\n");
        size_t n = strcspn(s, " \t\n");
        snprintf(dst[i], cap, "%.*s", (int)n, s);
        s += n;
    }
    return 1;
}

int main(void)
{
    char cmd[2048], arg[2048], hci[4096];
    const char *mode = fake_env("FAKE_BT_MODE", "ok");
    const char *log = fake_env("FAKE_BT_LOG", NULL);
    if (strcmp(mode, "handover") == 0) {
        snprintf(hci, sizeof hci, "%s/hci0", fake_env("FAKE_SYSFS", ""));
        mode = access(hci, F_OK) == 0 ? "ok" : "nodaemon";
    }
    if (strcmp(mode, "nodaemon") == 0) {
        fputs("Waiting to connect to bluetoothd...\n", stdout);
        fflush(stdout);
        while (read_cmd(cmd, arg, sizeof cmd)) {}
        return 0;
    }
    fputs("Agent registered\n", stdout);
    fflush(stdout);
    while (read_cmd(cmd, arg, sizeof cmd)) {
        if (log) {
            char line[4200];
            int n = snprintf(line, sizeof line, "%s %s\n", cmd, arg);
            fake_append(log, line, (size_t)n < sizeof line ? (size_t)n : sizeof line - 1);
        }
        if (strcmp(cmd, "show") == 0) {
            if (strcmp(mode, "noadapter") == 0)
                fputs("No default controller available\n", stdout);
            else
                fputs("\033[0;94m[bluetooth]\033[0m# Controller AA:AA:AA:AA:AA:AA (public)\n\tName: FAKE\n\tPowered: yes\n"
                      "\tDiscovering: no\n", stdout);
        } else if (strcmp(cmd, "devices") == 0) {
            if (strcmp(mode, "known") == 0) fputs("Device " POD " AirPods Pro\n", stdout);
        } else if (strcmp(cmd, "scan") == 0) {
            if (strcmp(arg, "off") == 0) {
                fputs("Discovery stopped\n", stdout);
            } else if (strcmp(mode, "noadapter") != 0) {
                fputs("Discovery started\n[\033[0;93mCHG\033[0m] Controller AA:AA:AA:AA:AA:AA Discovering: yes\n", stdout);
                if (strcmp(mode, "known") != 0) fputs("[\033[0;92mNEW\033[0m] Device " POD " AirPods Pro\n", stdout);
            }
        } else if (strcmp(cmd, "pair") == 0) {
            printf("Attempting to pair with %s\n", arg);
            if (strcmp(mode, "pairfail") == 0)
                fputs("\033[0;94m[AirPods Pro]\033[0m# Failed to pair: org.bluez.Error.AuthenticationFailed\n", stdout);
            else
                printf("[\033[0;93mCHG\033[0m] Device %s Paired: yes\nPairing successful\n", arg);
        } else if (strcmp(cmd, "trust") == 0) {
            printf("Changing %s trust succeeded\n", arg);
        } else if (strcmp(cmd, "remove") == 0) {
            printf("[\033[0;91mDEL\033[0m] Device %s AirPods Pro\nDevice has been removed\n", arg);
        } else if (strcmp(cmd, "quit") == 0) {
            return 0;
        }
        fflush(stdout);
    }
    return 0;
}
