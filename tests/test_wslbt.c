/* WSL에서 블루투스 어댑터를 넘겨받기(ui/wslbt.c): 진짜 usbipd와 WSL 명령 없이 가짜 프로그램으로 본다.
 *   목록 읽기: usbipd list 의 출력에서 블루투스 어댑터의 자리와 상태를 맞게 읽어 내는가. 출력은 실제 usbipd-win이
 *              한국어 윈도우에서 찍은 것을 옮겨 적었다
 *   순서:      이미 Shared, 이미 Attached, 허락함, 거절함, usbipd 없음(깔림, 못 깖), 어댑터 없음, attach 실패, 오래 걸림에서
 *              맞는 명령을 맞는 차례로 돌리고 맞는 데서 끝나는가. 우리가 넘겨받은 것만 돌려주는가. 자식이 남지 않는가
 *   셸 없이:   wsl.exe에는 프로그램 하나씩(modprobe 이름, systemctl start bluetooth, service bluetooth start)만 넘어가고
 *              sh는 한 번도 불리지 않는가. 어댑터 기다림(0.1초마다 50번)은 이 프로세스가 sysfs 폴더를 직접 보는가.
 *              systemctl이 실패하면 service로 넘어가는가, 그 오류는 가리는가. modprobe가 실패해도 다음으로 가는가
 * 가짜 usbipd, winget, powershell, wsl(tests/fake_usbipd.c, fake_winget.c, fake_powershell.c, fake_wsl.c)은 받은 명령을
 * 한 파일에 한 줄씩 적는다. 시간은 실제로 흐른다(가짜가 프로세스라서). 기다림의 한도(15초, 30초, 180초)는 시계를
 * 앞으로 돌려 본다 */
#include "ui/wslbt.h"
#include "t.h"

#include <errno.h>
#include <signal.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define BT_LINE "2-6    8087:0037  인텔(R) 무선 Bluetooth(R)                                         "
#define BIND_CMD "powershell -NoProfile -Command Start-Process -FilePath '" FAKE_DIR "/fake_usbipd' " \
                 "-ArgumentList 'bind','--busid','2-6' -Verb RunAs -Wait\n"
#define WINGET_CMD "winget install --id dorssel.usbipd-win -e --silent --accept-source-agreements --accept-package-agreements\n"

static char log_path[64], state_path[64], sysfs[64], hci[80], install_to[64];
static int64_t skew;                     /* 시계를 앞으로 돌린 만큼(기다림의 한도를 볼 때) */
static char trace[160];                  /* run_end가 밟은 걸음들(예: "LIST PREP ATTACH START DONE") */

static const char *const step_name[] = { "IDLE", "LIST", "INSTALL", "BIND", "PREP", "ATTACH", "START", "DONE", "FAIL" };

static int64_t now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000 + skew;
}

/* ---- 목록 읽기 --------------------------------------------------------------------------- */
static void test_parse(void)
{
    static const char real[] =
        "Connected:\r\n"
        "BUSID  VID:PID    DEVICE                                                        STATE\r\n"
        "2-4    046d:c092  G102 LIGHTSYNC, USB 입력 장치, VHF(가상 HID 프레임워크) HID 장치           Not shared\r\n"
        "2-5    3277:0059  ASUS FHD webcam, ASUS IR camera, USB 입력 장치, Camera DFU De...  Not shared\r\n"
        "2-6    8087:0037  인텔(R) 무선 Bluetooth(R)                                         Attached\r\n"
        "\r\n"
        "Persisted:\r\n"
        "GUID                                  DEVICE\r\n";
    static const char no_bt[] =
        "Connected:\r\n"
        "BUSID  VID:PID    DEVICE                                                        STATE\r\n"
        "2-4    046d:c092  G102 LIGHTSYNC, USB 입력 장치, VHF(가상 HID 프레임워크) HID 장치           Not shared\r\n"
        "\r\n"
        "Persisted:\r\n"
        "GUID                                  DEVICE\r\n";
    char id[16];
    T_EQ_INT(wslbt_parse_list(real, id, sizeof id), 2);
    T_CHECK(strcmp(id, "2-6") == 0);
    T_EQ_INT(wslbt_parse_list(BT_LINE "Not shared\r\n", id, sizeof id), 0);
    T_EQ_INT(wslbt_parse_list(BT_LINE "Shared\r\n", id, sizeof id), 1);
    T_EQ_INT(wslbt_parse_list(BT_LINE "Shared (forced)\r\n", id, sizeof id), 1);    /* bind --force 로 넘긴 것 */
    T_EQ_INT(wslbt_parse_list(BT_LINE "Attached   \r\n", id, sizeof id), 2);         /* 끝의 빈칸은 본다 */

    /* 블루투스 어댑터가 없다. 자리는 건드리지 않는다 */
    snprintf(id, sizeof id, "x");
    T_EQ_INT(wslbt_parse_list(no_bt, id, sizeof id), -1);
    T_EQ_INT(wslbt_parse_list("", id, sizeof id), -1);
    T_CHECK(strcmp(id, "x") == 0);
    /* Persisted 절의 줄은 GUID로 시작한다. 이름에 Bluetooth가 있어도 장치 줄이 아니다 */
    T_EQ_INT(wslbt_parse_list("Persisted:\r\nGUID                                  DEVICE\r\n"
                              "6c9b1f2e-3a4d-4e5f-8a7b-1c2d3e4f5a6b  인텔(R) 무선 Bluetooth(R)\r\n", id, sizeof id), -1);
    T_EQ_INT(wslbt_parse_list("2-6    80870037   Intel Bluetooth  Attached\r\n", id, sizeof id), -1);    /* VID:PID가 아니다 */

    /* 허브를 거친 자리, 소문자 bluetooth, \r 없는 줄 */
    T_EQ_INT(wslbt_parse_list("1-10.2 8087:0026  Intel(R) Wireless Bluetooth(R)  Not shared\r\n", id, sizeof id), 0);
    T_CHECK(strcmp(id, "1-10.2") == 0);
    T_EQ_INT(wslbt_parse_list("Connected:\nBUSID  VID:PID    DEVICE                    STATE\n"
                              "3-1    0a12:0001  Generic bluetooth radio   Attached\n", id, sizeof id), 2);
    T_CHECK(strcmp(id, "3-1") == 0);

    /* 둘이면 첫 줄 */
    T_EQ_INT(wslbt_parse_list("4-2    0a12:0001  CSR bluetooth dongle      Shared\r\n"
                              "2-6    8087:0037  Intel Bluetooth           Attached\r\n", id, sizeof id), 1);
    T_CHECK(strcmp(id, "4-2") == 0);

    /* 자리를 담을 곳이 작으면 잘라 담는다(넘치지 않는다) */
    char small[8];
    memset(small, 'z', sizeof small);
    T_EQ_INT(wslbt_parse_list("1-10.2 8087:0026  Bluetooth  Shared\r\n", small, 4), 1);
    T_CHECK(memcmp(small, "1-1\0zzzz", 8) == 0);
}

/* ---- 순서 -------------------------------------------------------------------------------- */
/* 파일의 내용을 읽는다(없으면 "") */
static const char *slurp(const char *path)
{
    static char buf[16384];
    buf[0] = '\0';
    FILE *f = fopen(path, "r");
    if (f) {
        size_t n = fread(buf, 1, sizeof buf - 1, f);
        buf[n] = '\0';
        fclose(f);
    }
    return buf;
}

/* 명령 기록에 이 글자열들이 이 차례로 나오는가(끝은 NULL) */
static int in_order(const char *first, ...)
{
    const char *s = slurp(log_path);
    va_list ap;
    va_start(ap, first);
    for (const char *want = first; want; want = va_arg(ap, const char *)) {
        const char *p = strstr(s, want);
        if (!p) {
            printf("  기록에 없거나 차례가 다름: %s\n", want);
            va_end(ap);
            return 0;
        }
        s = p + strlen(want);
    }
    va_end(ap);
    return 1;
}

/* 명령 기록에서 prefix로 시작하는 줄의 수 */
static int lines(const char *prefix)
{
    int n = 0;
    for (const char *s = slurp(log_path); *s;) {
        if (strncmp(s, prefix, strlen(prefix)) == 0) n++;
        const char *e = strchr(s, '\n');
        if (!e) break;
        s = e + 1;
    }
    return n;
}

/* 셸을 한 번도 부르지 않았다: wsl.exe -e 뒤에 sh가 없고, 가짜 wsl이 모르는 프로그램이라고 한 것도 없다 */
static int no_shell(void)
{
    const char *s = slurp(log_path);
    if (!strstr(s, " -e sh") && !strstr(s, "sh -c")) return 1;
    printf("  셸이 불렸음:\n%s", s);
    return 0;
}

/* 자식이 하나도 남지 않았다(좀비도 없다) */
static int no_children(void) { return waitpid(-1, NULL, WNOHANG) < 0 && errno == ECHILD; }

static void set_state(const char *state)
{
    FILE *f = fopen(state_path, "w");
    if (f) { fputs(state, f); fclose(f); }
}

/* 장면마다 새로: 명령 기록을 지우고, 가짜 usbipd가 알릴 어댑터의 상태와 가짜들의 행동을 정한다.
 *   ps      가짜 powershell: accept(허락한다), refuse(거절한다)
 *   attach  가짜 usbipd attach: ok, fail
 *   hang    받은 명령에 이 글자열이 든 가짜는 답하지 않고 멈춰 있다("" 이면 없음) */
static wslbt_hooks_t scene(const char *state, const char *ps, const char *attach, const char *hang)
{
    unlink(log_path);
    unlink(install_to);
    rmdir(hci);
    set_state(state);
    setenv("FAKE_PS_MODE", ps, 1);
    setenv("FAKE_USBIPD_ATTACH", attach, 1);
    setenv("FAKE_HANG", hang, 1);
    unsetenv("FAKE_INSTALL_TO");
    unsetenv("FAKE_WSL_FAIL");
    skew = 0;
    return (wslbt_hooks_t){ .usbipd = FAKE_DIR "/fake_usbipd", .powershell = FAKE_DIR "/fake_powershell",
                            .wsl = FAKE_DIR "/fake_wsl", .winget = FAKE_DIR "/fake_winget",
                            .distro = "Test-Distro", .sysfs = sysfs, .settle_ms = 50 };
}

/* DONE이나 FAIL이 될 때까지 밟는다(ms까지). 밟은 걸음을 trace에 적는다 */
static wslbt_step_t run_end(wslbt_t *w, int ms)
{
    wslbt_step_t last = w->step;
    snprintf(trace, sizeof trace, "%s", step_name[last]);
    for (int64_t end = now_ms() + ms;; usleep(2000)) {
        wslbt_tick(w, now_ms());
        if (w->step != last) {
            size_t n = strlen(trace);
            last = w->step;
            snprintf(trace + n, sizeof trace - n, " %s", step_name[last]);
        }
        if (last == WSLBT_DONE || last == WSLBT_FAIL || now_ms() >= end) return last;
    }
}

static int traced(const char *want)
{
    if (strcmp(trace, want) == 0) return 1;
    printf("  걸음: %s (바란 것: %s)\n", trace, want);
    return 0;
}

/* 그 걸음이 될 때까지 밟는다. 되면 1 */
static int run_to(wslbt_t *w, wslbt_step_t want, int ms)
{
    for (int64_t end = now_ms() + ms; now_ms() < end; usleep(2000)) {
        wslbt_tick(w, now_ms());
        if (w->step == want) return 1;
    }
    return 0;
}

static void run_for(wslbt_t *w, int ms)
{
    for (int64_t end = now_ms() + ms; now_ms() < end; usleep(2000)) wslbt_tick(w, now_ms());
}

/* 지금 걸음의 한도 바로 앞에서는 그대로이고, 한도가 되면 자식을 죽이고 then으로 가는가 */
static void time_out(wslbt_t *w, int limit, wslbt_step_t then)
{
    wslbt_step_t was = w->step;
    T_CHECK(w->pid > 0);
    wslbt_tick(w, w->at + limit - 1);
    T_EQ_INT(w->step, was);
    T_CHECK(w->pid > 0);
    skew += limit;
    wslbt_tick(w, now_ms());
    T_EQ_INT(w->step, then);
}

static void test_idle(void)
{
    wslbt_t w;
    unlink(log_path);
    wslbt_init(&w, NULL);
    T_EQ_INT(w.step, WSLBT_IDLE);
    T_EQ_INT(w.why, WSLBT_WHY_NONE);
    T_EQ_INT(w.pid, -1);
    T_EQ_INT(w.out_fd, -1);
    T_CHECK(w.hooks.usbipd == NULL && w.hooks.sysfs == NULL && w.hooks.settle_ms == 0);
    wslbt_tick(&w, now_ms());                            /* 시작하기 전에는 아무것도 하지 않는다 */
    T_EQ_INT(w.step, WSLBT_IDLE);
    T_EQ_INT(w.pid, -1);
    wslbt_return(&w);                                    /* 넘겨받은 것이 없으면 돌려줄 것도 없다 */
    T_EQ_INT(w.step, WSLBT_IDLE);
    T_CHECK(slurp(log_path)[0] == '\0');
    T_CHECK(no_children());
    T_EQ_INT(wslbt_is_wsl(), access("/proc/sys/fs/binfmt_misc/WSLInterop", F_OK) == 0);
}

/* 이미 넘겨도 된다고 해 둔 어댑터(Shared): 드라이버를 올리고 넘겨받고 데몬을 켠다. 끝나면 돌려준다 */
static void test_shared(void)
{
    wslbt_hooks_t h = scene("Shared", "accept", "ok", "");
    wslbt_t w;
    wslbt_init(&w, &h);
    wslbt_begin(&w, now_ms());
    T_EQ_INT(w.step, WSLBT_LIST);
    T_CHECK(w.pid > 0);
    T_EQ_INT(run_end(&w, 2000), WSLBT_DONE);
    T_CHECK(traced("LIST PREP ATTACH START DONE"));
    T_EQ_INT(w.why, WSLBT_WHY_NONE);
    T_EQ_INT(w.ours, 1);
    T_CHECK(strcmp(w.busid, "2-6") == 0);
    T_EQ_INT(w.pid, -1);
    T_EQ_INT(w.out_fd, -1);
    /* 셸 없이 프로그램 하나씩: 드라이버마다 modprobe, attach, 데몬 켜기 */
    T_CHECK(in_order("usbipd list\n",
                     "wsl -d Test-Distro -u root -e modprobe vhci_hcd\n", "> modprobe vhci_hcd\n",
                     "wsl -d Test-Distro -u root -e modprobe btusb\n", "> modprobe btusb\n",
                     "usbipd attach --wsl --busid 2-6\n",
                     "wsl -d Test-Distro -u root -e systemctl start bluetooth\n",
                     "> systemctl start bluetooth\n", (char *)NULL));
    T_CHECK(no_shell());
    T_EQ_INT(lines("wsl "), 3);
    T_EQ_INT(lines("usbipd "), 2);
    T_EQ_INT(lines("powershell "), 0);
    T_EQ_INT(lines("winget "), 0);
    T_EQ_INT(lines("> service"), 0);                     /* systemctl이 됐으면 service는 부르지 않는다 */

    wslbt_return(&w);
    T_CHECK(in_order("usbipd attach --wsl --busid 2-6\n", "usbipd detach --busid 2-6\n", (char *)NULL));
    T_EQ_INT(w.ours, 0);
    T_EQ_INT(w.step, WSLBT_IDLE);
    T_EQ_INT(w.pid, -1);
    T_CHECK(w.hooks.usbipd == h.usbipd && w.hooks.settle_ms == 50);    /* 띄울 프로그램은 그대로 둔다 */
    T_CHECK(no_children());
}

/* 이미 넘어와 있던 어댑터(Attached): 넘겨받지 않고 데몬만 켠다. 우리 것이 아니므로 돌려주지 않는다.
 * 어댑터가 커널에 나타날 때까지 기다렸다가 데몬을 켜고, 데몬이 열쇠를 올릴 틈(settle_ms)을 준다 */
static void test_attached(void)
{
    wslbt_hooks_t h = scene("Attached", "accept", "ok", "");
    h.distro = NULL;                                     /* 배포판 이름은 환경 변수에서 */
    h.settle_ms = 200;
    setenv("WSL_DISTRO_NAME", "Env-Distro", 1);
    wslbt_t w;
    wslbt_init(&w, &h);
    wslbt_begin(&w, now_ms());
    T_EQ_INT(run_to(&w, WSLBT_START, 2000), 1);
    run_for(&w, 250);
    T_EQ_INT(w.step, WSLBT_START);                       /* 어댑터(hci0)가 아직 없다: 이 프로세스가 폴더를 보며 기다린다 */
    T_EQ_INT(w.sub, WSLBT_START_HCI);
    T_EQ_INT(w.pid, -1);                                 /* 기다리는 데 자식(셸)을 띄우지 않는다 */
    T_CHECK(w.tries >= 2 && w.tries <= 4);               /* 0.1초마다 한 번 */
    T_EQ_INT(lines("wsl "), 0);

    mkdir(hci, 0700);
    for (int64_t end = now_ms() + 2000; w.sub != WSLBT_START_SETTLE && w.step == WSLBT_START && now_ms() < end; usleep(2000))
        wslbt_tick(&w, now_ms());
    T_EQ_INT(w.step, WSLBT_START);                       /* 데몬은 켰고 틈을 주는 중이다 */
    T_EQ_INT(w.sub, WSLBT_START_SETTLE);
    T_EQ_INT(w.pid, -1);
    T_EQ_INT(lines("> systemctl start bluetooth"), 1);
    int64_t t0 = now_ms();
    T_EQ_INT(run_end(&w, 2000), WSLBT_DONE);
    T_CHECK(now_ms() - t0 >= 190);
    T_CHECK(now_ms() - t0 < 1000);

    T_EQ_INT(w.ours, 0);
    T_CHECK(strcmp(w.busid, "2-6") == 0);
    T_CHECK(in_order("usbipd list\n", "wsl -d Env-Distro -u root -e systemctl start bluetooth\n", "> systemctl start bluetooth\n",
                     (char *)NULL));
    T_CHECK(no_shell());
    T_EQ_INT(lines("usbipd attach"), 0);
    T_EQ_INT(lines("wsl "), 1);                          /* 드라이버도 올리지 않는다(이미 넘어와 있다) */
    wslbt_return(&w);
    T_EQ_INT(lines("usbipd detach"), 0);
    T_EQ_INT(w.step, WSLBT_IDLE);
    unsetenv("WSL_DISTRO_NAME");
    T_CHECK(no_children());
}

/* 처음 쓰는 컴퓨터(Not shared): 허락을 묻고(bind), 허락하면 넘겨받는다 */
static void test_bind_accept(void)
{
    wslbt_hooks_t h = scene("Not shared", "accept", "ok", "");
    h.distro = NULL;                                     /* 배포판 이름을 모르면 -d를 빼고 기본 배포판에 */
    wslbt_t w;
    wslbt_init(&w, &h);
    wslbt_begin(&w, now_ms());
    T_EQ_INT(run_end(&w, 2000), WSLBT_DONE);
    T_CHECK(traced("LIST BIND LIST PREP ATTACH START DONE"));
    T_EQ_INT(w.asked, 1);
    T_EQ_INT(w.ours, 1);
    T_CHECK(in_order("usbipd list\n", BIND_CMD, "usbipd list\n", "wsl -u root -e modprobe vhci_hcd\n",
                     "wsl -u root -e modprobe btusb\n", "usbipd attach --wsl --busid 2-6\n",
                     "wsl -u root -e systemctl start bluetooth\n", "> systemctl start bluetooth\n", (char *)NULL));
    T_CHECK(no_shell());
    T_EQ_INT(lines("powershell "), 1);
    wslbt_return(&w);
    T_EQ_INT(lines("usbipd detach --busid 2-6"), 1);
    T_CHECK(no_children());
}

/* 허락하지 않으면 두 번 묻지 않고 끝낸다. 다시 시작하면(wslbt_begin) 처음부터 다시 묻는다 */
static void test_bind_refuse_then_again(void)
{
    wslbt_hooks_t h = scene("Not shared", "refuse", "ok", "");
    wslbt_t w;
    wslbt_init(&w, &h);
    wslbt_begin(&w, now_ms());
    T_EQ_INT(run_end(&w, 2000), WSLBT_FAIL);
    T_CHECK(traced("LIST BIND LIST FAIL"));
    T_EQ_INT(w.why, WSLBT_WHY_REFUSED);
    T_EQ_INT(lines("powershell "), 1);
    T_EQ_INT(lines("usbipd attach"), 0);
    T_EQ_INT(lines("wsl "), 0);
    T_EQ_INT(w.ours, 0);
    T_EQ_INT(w.pid, -1);
    wslbt_tick(&w, now_ms());                            /* 끝난 뒤에는 아무 일도 없다 */
    T_EQ_INT(w.step, WSLBT_FAIL);

    /* 다시 시작: 까닭과 물어본 것을 지우고 LIST부터 */
    setenv("FAKE_PS_MODE", "accept", 1);
    unlink(log_path);
    wslbt_begin(&w, now_ms());
    T_EQ_INT(w.step, WSLBT_LIST);
    T_EQ_INT(w.why, WSLBT_WHY_NONE);
    T_EQ_INT(w.asked, 0);
    pid_t pid = w.pid;
    wslbt_begin(&w, now_ms());                           /* 도는 중이면 아무 일도 없다 */
    T_EQ_INT(w.pid, pid);
    T_EQ_INT(run_end(&w, 2000), WSLBT_DONE);
    T_CHECK(traced("LIST BIND LIST PREP ATTACH START DONE"));
    T_EQ_INT(lines("usbipd list"), 2);
    T_EQ_INT(lines("powershell "), 1);
    wslbt_return(&w);
    T_EQ_INT(lines("usbipd detach --busid 2-6"), 1);
    T_CHECK(no_children());
}

/* usbipd가 없다: 한 번 깔아 보고(winget), 그래도 없으면 끝낸다 */
static void test_no_usbipd(void)
{
    /* 경로가 없는 프로그램. 깔기를 거절했다(winget이 1로 끝난다). winget은 PowerShell을 거치지 않고 바로 띄운다 */
    wslbt_hooks_t h = scene("Shared", "refuse", "ok", "");
    h.usbipd = "tests/no_such_program";
    wslbt_t w;
    wslbt_init(&w, &h);
    wslbt_begin(&w, now_ms());
    T_EQ_INT(run_end(&w, 2000), WSLBT_FAIL);
    T_CHECK(traced("LIST INSTALL LIST FAIL"));
    T_EQ_INT(w.why, WSLBT_WHY_NO_USBIPD);
    T_EQ_INT(w.installed, 1);
    T_EQ_INT(lines(WINGET_CMD), 1);
    T_EQ_INT(lines("winget "), 1);
    T_EQ_INT(lines("powershell "), 0);
    T_EQ_INT(lines("wsl "), 0);

    /* winget이 없다(띄우지 못했다): 깔지 못한 것과 같다 */
    h = scene("Shared", "accept", "ok", "");
    h.usbipd = "tests/no_such_program";
    h.winget = "tests/no_such_winget";
    wslbt_init(&w, &h);
    wslbt_begin(&w, now_ms());
    T_EQ_INT(run_end(&w, 2000), WSLBT_FAIL);
    T_CHECK(traced("LIST INSTALL LIST FAIL"));
    T_EQ_INT(w.why, WSLBT_WHY_NO_USBIPD);
    T_EQ_INT(lines("winget "), 0);
    T_EQ_INT(lines("powershell "), 0);
    T_CHECK(no_children());

    h = scene("Shared", "refuse", "ok", "");
    h.usbipd = "tests/no_such_program";
    wslbt_init(&w, &h);
    wslbt_begin(&w, now_ms());
    T_EQ_INT(run_end(&w, 2000), WSLBT_FAIL);

    /* 다시 시작하면 깔아 본 것도 지운다(또 한 번 깔아 본다) */
    wslbt_begin(&w, now_ms());
    T_EQ_INT(w.installed, 0);
    T_EQ_INT(w.fallback, 0);
    T_EQ_INT(w.why, WSLBT_WHY_NONE);
    T_EQ_INT(run_end(&w, 2000), WSLBT_FAIL);
    T_CHECK(traced("LIST INSTALL LIST FAIL"));
    T_EQ_INT(lines(WINGET_CMD), 2);
    wslbt_return(&w);
    T_CHECK(no_children());

    /* PATH에서 찾지 못하는 이름. winget은 됐다고 했는데 깔린 것이 없다 */
    h = scene("Shared", "accept", "ok", "");
    h.usbipd = "no_such_usbipd_for_wslbt_test";
    wslbt_init(&w, &h);
    wslbt_begin(&w, now_ms());
    T_EQ_INT(run_end(&w, 2000), WSLBT_FAIL);
    T_CHECK(traced("LIST INSTALL LIST FAIL"));
    T_EQ_INT(w.why, WSLBT_WHY_NO_USBIPD);
    T_EQ_INT(lines(WINGET_CMD), 1);
    T_CHECK(no_children());
}

/* usbipd가 없다가 깔린다: 가짜 powershell이 winget을 받으면 가짜 usbipd를 그 자리에 놓는다 */
static void test_install(void)
{
    wslbt_hooks_t h = scene("Shared", "accept", "ok", "");
    h.usbipd = install_to;
    setenv("FAKE_INSTALL_TO", install_to, 1);
    wslbt_t w;
    wslbt_init(&w, &h);
    wslbt_begin(&w, now_ms());
    T_EQ_INT(run_end(&w, 3000), WSLBT_DONE);
    T_CHECK(traced("LIST INSTALL LIST PREP ATTACH START DONE"));
    T_EQ_INT(w.installed, 1);
    T_EQ_INT(w.ours, 1);
    T_EQ_INT(lines(WINGET_CMD), 1);
    T_CHECK(in_order(WINGET_CMD, "usbipd list\n", "usbipd attach --wsl --busid 2-6\n", "> systemctl start bluetooth\n",
                     (char *)NULL));
    wslbt_return(&w);
    T_EQ_INT(lines("usbipd detach --busid 2-6"), 1);
    unlink(install_to);
    T_CHECK(no_children());
}

/* 목록에 블루투스 어댑터가 없다. 이름만 준 프로그램은 PATH에서 찾는다 */
static void test_no_device(void)
{
    static char old_path[16384];
    const char *p = getenv("PATH");
    snprintf(old_path, sizeof old_path, "%s", p ? p : "/usr/bin:/bin");
    wslbt_hooks_t h = scene("none", "accept", "ok", "");
    h.usbipd = "fake_usbipd";
    setenv("PATH", FAKE_DIR ":/usr/local/bin:/usr/bin:/bin", 1);
    wslbt_t w;
    wslbt_init(&w, &h);
    wslbt_begin(&w, now_ms());
    T_EQ_INT(run_end(&w, 2000), WSLBT_FAIL);
    setenv("PATH", old_path, 1);
    T_CHECK(traced("LIST FAIL"));
    T_EQ_INT(w.why, WSLBT_WHY_NO_DEVICE);
    T_EQ_INT(lines("usbipd list"), 1);
    T_CHECK(strstr(w.out, "Connected:") != NULL);
    T_CHECK(no_children());

    /* 출력이 아주 길다(파이프를 넘친다): 막히지 않고 앞의 것만 모은다. 블루투스 줄은 뒤에 있어 버려진다 */
    h = scene("flood", "accept", "ok", "");
    wslbt_init(&w, &h);
    wslbt_begin(&w, now_ms());
    T_EQ_INT(run_end(&w, 2000), WSLBT_FAIL);
    T_EQ_INT(w.why, WSLBT_WHY_NO_DEVICE);
    T_CHECK(w.len > 4000 && w.len < sizeof w.out);
    T_EQ_INT(strlen(w.out), w.len);
    T_CHECK(no_children());
}

/* attach가 되지 않는다(다른 프로그램이 쓰는 중): 그 말을 out에 남기고 끝낸다. 넘겨받지 않았으니 돌려주지 않는다 */
static void test_attach_fails(void)
{
    wslbt_hooks_t h = scene("Shared", "accept", "fail", "");
    wslbt_t w;
    wslbt_init(&w, &h);
    wslbt_begin(&w, now_ms());
    T_EQ_INT(run_end(&w, 2000), WSLBT_FAIL);
    T_CHECK(traced("LIST PREP ATTACH FAIL"));
    T_EQ_INT(w.why, WSLBT_WHY_ATTACH);
    T_EQ_INT(w.ours, 0);
    T_CHECK(strstr(w.out, "usbipd: error:") != NULL);
    T_EQ_INT(strlen(w.out), w.len);
    wslbt_return(&w);
    T_EQ_INT(lines("usbipd detach"), 0);
    T_CHECK(no_children());
}

/* 어댑터가 끝내 나타나지 않는다: 옛 셸 스크립트의 while과 같이 0.1초마다 50번 보고(5초), 그래도 데몬을 켜 본다.
 * 시계는 손으로 넘긴다(어댑터를 보는 것은 이 프로세스라서 가짜가 끼지 않는다) */
static void test_hci_never(void)
{
    wslbt_hooks_t h = scene("Attached", "accept", "ok", "");
    wslbt_t w;
    wslbt_init(&w, &h);
    wslbt_begin(&w, now_ms());
    T_EQ_INT(run_to(&w, WSLBT_START, 2000), 1);
    T_EQ_INT(w.sub, WSLBT_START_HCI);
    T_EQ_INT(w.tries, 1);                                /* 들어오자마자 한 번 봤다 */
    int64_t t0 = w.at;
    int ok = 1;
    for (int k = 1; k < 50; k++) {
        wslbt_tick(&w, t0 + 100 * k - 1);                /* 0.1초가 차기 전에는 다시 보지 않는다 */
        if (w.tries != k) ok = 0;
        wslbt_tick(&w, t0 + 100 * k);
        if (w.tries != k + 1 || w.sub != WSLBT_START_HCI || w.pid != -1) ok = 0;
    }
    T_CHECK(ok);
    T_EQ_INT(w.tries, 50);
    T_EQ_INT(lines("wsl "), 0);
    wslbt_tick(&w, t0 + 4999);
    T_EQ_INT(w.sub, WSLBT_START_HCI);
    wslbt_tick(&w, t0 + 5000);                           /* 50번 봤다: 더 보지 않고 데몬을 켠다 */
    T_EQ_INT(w.tries, 50);
    T_EQ_INT(w.sub, WSLBT_START_SYSTEMCTL);
    T_CHECK(w.pid > 0);
    T_EQ_INT(run_end(&w, 2000), WSLBT_DONE);
    T_EQ_INT(lines("wsl -d Test-Distro -u root -e systemctl start bluetooth\n"), 1);
    T_CHECK(no_shell());
    wslbt_return(&w);
    T_CHECK(no_children());
}

/* systemd가 없는 WSL: systemctl이 실패하면 service로 켠다(옛 스크립트의 ||). systemctl이 찍는 오류는 가리고
 * (옛 스크립트의 2>/dev/null), service가 찍는 말은 남긴다. 둘 다 실패해도 끝까지 간다(옛 스크립트도 끝난 값을 보지 않았다) */
static void test_daemon_fallback(void)
{
    wslbt_hooks_t h = scene("Shared", "accept", "ok", "");
    setenv("FAKE_WSL_FAIL", "systemctl", 1);
    wslbt_t w;
    wslbt_init(&w, &h);
    wslbt_begin(&w, now_ms());
    T_EQ_INT(run_end(&w, 2000), WSLBT_DONE);
    T_CHECK(traced("LIST PREP ATTACH START DONE"));
    T_CHECK(in_order("usbipd attach --wsl --busid 2-6\n",
                     "wsl -d Test-Distro -u root -e systemctl start bluetooth\n", "> systemctl start bluetooth\n",
                     "wsl -d Test-Distro -u root -e service bluetooth start\n", "> service bluetooth start\n", (char *)NULL));
    T_EQ_INT(lines("wsl "), 4);
    T_CHECK(strstr(w.out, "systemctl: fake failure") == NULL);
    T_CHECK(no_shell());
    T_EQ_INT(w.ours, 1);
    wslbt_return(&w);
    T_CHECK(no_children());

    h = scene("Shared", "accept", "ok", "");
    setenv("FAKE_WSL_FAIL", "systemctl service", 1);
    wslbt_init(&w, &h);
    wslbt_begin(&w, now_ms());
    T_EQ_INT(run_end(&w, 2000), WSLBT_DONE);
    T_EQ_INT(lines("> service bluetooth start"), 1);
    T_CHECK(strstr(w.out, "service: fake failure") != NULL);
    T_CHECK(strstr(w.out, "systemctl: fake failure") == NULL);
    wslbt_return(&w);
    T_CHECK(no_children());
    unsetenv("FAKE_WSL_FAIL");
}

/* modprobe가 실패해도(드라이버가 커널에 들어 있다) 두 드라이버를 다 올려 보고 넘겨받는다(옛 스크립트의 ; true) */
static void test_modprobe_fails(void)
{
    wslbt_hooks_t h = scene("Shared", "accept", "ok", "");
    setenv("FAKE_WSL_FAIL", "modprobe", 1);
    wslbt_t w;
    wslbt_init(&w, &h);
    wslbt_begin(&w, now_ms());
    T_EQ_INT(run_end(&w, 2000), WSLBT_DONE);
    T_CHECK(traced("LIST PREP ATTACH START DONE"));
    T_CHECK(in_order("> modprobe vhci_hcd\n", "> modprobe btusb\n", "usbipd attach --wsl --busid 2-6\n",
                     "> systemctl start bluetooth\n", (char *)NULL));
    T_EQ_INT(w.ours, 1);
    wslbt_return(&w);
    T_CHECK(no_children());
    unsetenv("FAKE_WSL_FAIL");
}

/* usbipd를 PATH에서 찾았으면 관리자 권한 창에도 이름만 넘긴다(윈도우도 같은 PATH에서 찾는다).
 * PATH의 usbipd.exe는 가짜 usbipd를 가리키는 링크다 */
static void test_bind_path_name(void)
{
    static char old_path[16384], dir[64], link_path[96], path[256], target[4096];
    const char *p = getenv("PATH");
    snprintf(old_path, sizeof old_path, "%s", p ? p : "/usr/bin:/bin");
    snprintf(dir, sizeof dir, "/tmp/ssp_test_wslbt_%d_bin", (int)getpid());
    snprintf(link_path, sizeof link_path, "%s/usbipd.exe", dir);
    mkdir(dir, 0700);
    unlink(link_path);
    /* 링크가 가리킬 곳은 절대 경로로(FAKE_DIR은 상대 경로다). 링크가 맞게 서지 않으면 PATH에서 찾지 못해 깔리는 자리의
     * 진짜 usbipd.exe로 가게 되므로 그때는 이 장면을 돌리지 않는다 */
    int linked = realpath(FAKE_DIR "/fake_usbipd", target) && symlink(target, link_path) == 0 && access(link_path, X_OK) == 0;
    T_CHECK(linked);
    if (!linked) return;
    wslbt_hooks_t h = scene("Not shared", "accept", "ok", "");
    h.usbipd = NULL;
    snprintf(path, sizeof path, "%s:/usr/bin:/bin", dir);
    setenv("PATH", path, 1);
    wslbt_t w;
    wslbt_init(&w, &h);
    wslbt_begin(&w, now_ms());
    T_EQ_INT(run_end(&w, 2000), WSLBT_DONE);
    wslbt_return(&w);
    setenv("PATH", old_path, 1);
    T_EQ_INT(w.fallback, 0);
    T_EQ_INT(lines("powershell -NoProfile -Command Start-Process -FilePath 'usbipd' "
                   "-ArgumentList 'bind','--busid','2-6' -Verb RunAs -Wait\n"), 1);
    T_EQ_INT(lines("usbipd detach --busid 2-6"), 1);
    unlink(link_path);
    rmdir(dir);
    T_CHECK(no_children());
}

/* 자식이 끝나지 않는다: 걸음마다의 한도가 지나면 죽이고 거둔다 */
static void test_timeouts(void)
{
    wslbt_t w;
    wslbt_hooks_t h = scene("Shared", "accept", "ok", "list");
    wslbt_init(&w, &h);
    wslbt_begin(&w, now_ms());
    time_out(&w, 15000, WSLBT_FAIL);
    T_EQ_INT(w.why, WSLBT_WHY_NO_USBIPD);
    T_EQ_INT(w.pid, -1);
    T_CHECK(no_children());

    h = scene("Shared", "accept", "ok", "winget");       /* 깔기가 끝나지 않는다: 180초 뒤 다시 LIST */
    h.usbipd = "tests/no_such_program";
    wslbt_init(&w, &h);
    wslbt_begin(&w, now_ms());
    T_EQ_INT(run_to(&w, WSLBT_INSTALL, 2000), 1);
    time_out(&w, 180000, WSLBT_LIST);
    T_EQ_INT(run_end(&w, 2000), WSLBT_FAIL);
    T_EQ_INT(w.why, WSLBT_WHY_NO_USBIPD);
    T_CHECK(no_children());

    h = scene("Not shared", "accept", "ok", "bind");     /* 허락 창을 30초 동안 누르지 않았다 */
    wslbt_init(&w, &h);
    wslbt_begin(&w, now_ms());
    T_EQ_INT(run_to(&w, WSLBT_BIND, 2000), 1);
    time_out(&w, 30000, WSLBT_FAIL);
    T_EQ_INT(w.why, WSLBT_WHY_REFUSED);
    T_CHECK(no_children());

    h = scene("Shared", "accept", "ok", "modprobe");     /* 드라이버 올리기가 끝나지 않는다: 그래도 넘어간다 */
    wslbt_init(&w, &h);
    wslbt_begin(&w, now_ms());
    T_EQ_INT(run_to(&w, WSLBT_PREP, 2000), 1);
    time_out(&w, 15000, WSLBT_ATTACH);
    T_EQ_INT(run_end(&w, 2000), WSLBT_DONE);
    T_CHECK(traced("ATTACH START DONE"));
    T_EQ_INT(w.ours, 1);
    wslbt_return(&w);
    T_EQ_INT(lines("usbipd detach --busid 2-6"), 1);
    T_CHECK(no_children());

    h = scene("Shared", "accept", "ok", "attach");
    wslbt_init(&w, &h);
    wslbt_begin(&w, now_ms());
    T_EQ_INT(run_to(&w, WSLBT_ATTACH, 2000), 1);
    time_out(&w, 15000, WSLBT_FAIL);
    T_EQ_INT(w.why, WSLBT_WHY_ATTACH);
    T_EQ_INT(w.ours, 0);
    T_CHECK(no_children());

    h = scene("Shared", "accept", "ok", "systemctl");    /* 데몬 켜기가 끝나지 않는다: 틈을 주고 DONE */
    wslbt_init(&w, &h);
    wslbt_begin(&w, now_ms());
    T_EQ_INT(run_to(&w, WSLBT_START, 2000), 1);
    time_out(&w, 15000, WSLBT_START);
    T_EQ_INT(w.pid, -1);
    T_EQ_INT(run_end(&w, 2000), WSLBT_DONE);
    T_EQ_INT(w.ours, 1);
    wslbt_return(&w);
    T_CHECK(no_children());
}

/* 도중에 끝내도(게임을 닫았다) 자식을 거두고, 넘겨받은 것은 돌려준다 */
static void test_return_midway(void)
{
    wslbt_hooks_t h = scene("Shared", "accept", "ok", "systemctl");
    wslbt_t w;
    wslbt_init(&w, &h);
    wslbt_begin(&w, now_ms());
    T_EQ_INT(run_to(&w, WSLBT_START, 2000), 1);
    T_CHECK(w.pid > 0);
    T_EQ_INT(w.ours, 1);
    int64_t t0 = now_ms();
    wslbt_return(&w);
    T_CHECK(now_ms() - t0 < 1000);
    T_EQ_INT(lines("usbipd detach --busid 2-6"), 1);
    T_EQ_INT(w.step, WSLBT_IDLE);
    T_EQ_INT(w.pid, -1);
    T_EQ_INT(w.out_fd, -1);
    T_EQ_INT(w.ours, 0);
    T_CHECK(no_children());
}

int main(void)
{
    signal(SIGPIPE, SIG_IGN);
    int pid = (int)getpid();
    snprintf(log_path, sizeof log_path, "/tmp/ssp_test_wslbt_%d.log", pid);
    snprintf(state_path, sizeof state_path, "/tmp/ssp_test_wslbt_%d.state", pid);
    snprintf(install_to, sizeof install_to, "/tmp/ssp_test_wslbt_%d_usbipd", pid);
    snprintf(sysfs, sizeof sysfs, "/tmp/ssp_test_wslbt_%d_sysfs", pid);
    snprintf(hci, sizeof hci, "%s/hci0", sysfs);
    mkdir(sysfs, 0700);
    setenv("FAKE_WSLBT_LOG", log_path, 1);
    setenv("FAKE_USBIPD_STATE", state_path, 1);
    setenv("FAKE_SYSFS", sysfs, 1);
    unsetenv("WSL_DISTRO_NAME");

    test_parse();
    test_idle();
    test_shared();
    test_attached();
    test_bind_accept();
    test_bind_refuse_then_again();
    test_no_usbipd();
    test_install();
    test_no_device();
    test_attach_fails();
    test_hci_never();
    test_daemon_fallback();
    test_modprobe_fails();
    test_bind_path_name();
    test_timeouts();
    test_return_midway();

    unlink(log_path);
    unlink(state_path);
    unlink(install_to);
    rmdir(hci);
    rmdir(sysfs);
    T_DONE();
}
