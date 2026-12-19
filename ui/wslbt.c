/* WSL에서 블루투스 어댑터를 넘겨받기. 쓰는 법과 까닭은 wslbt.h.
 *
 * 읽어 내는 줄(usbipd-win의 usbipd list, 한국어 윈도우에서 실제로 찍힌 것. 줄 끝은 \r\n)
 *   Connected:
 *   BUSID  VID:PID    DEVICE                                                        STATE
 *   2-4    046d:c092  G102 LIGHTSYNC, USB 입력 장치, VHF(가상 HID 프레임워크) HID 장치           Not shared
 *   2-6    8087:0037  인텔(R) 무선 Bluetooth(R)                                         Attached
 *
 *   Persisted:
 *   GUID                                  DEVICE
 * 장치 줄은 자리(숫자-숫자, 허브를 거치면 .숫자가 더 붙는다)와 VID:PID(16진수 4자리:4자리)로 시작하고 상태로 끝난다:
 * Not shared, Shared, Shared (forced)(bind --force 로 넘긴 것), Attached. Persisted 절의 줄은 GUID로 시작하므로 장치 줄이 아니다.
 *
 * 자식은 한 번에 하나다. 걸음마다 그 걸음의 명령을 띄우고, 끝나면 거두고 다음 걸음의 명령을 띄운다. 표준 출력과 오류는
 * 한 파이프로 받아 w->out에 모은다(attach가 실패하면 부르는 쪽이 그 말을 보여 줄 수 있게) */
#include "ui/wslbt.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define WAIT_MS         15000        /* 자식 하나를 기다리는 한도 */
#define BIND_WAIT_MS    30000        /* BIND는 사람이 허락 창을 눌러야 한다 */
#define INSTALL_WAIT_MS 180000       /* INSTALL은 내려받고 관리자 권한도 묻는다 */
#define RETURN_WAIT_MS  5000         /* wslbt_return이 detach를 기다리는 한도 */
#define SETTLE_MS       1500
#define HCI_TRIES       50           /* START에서 어댑터를 몇 번 보나 */
#define HCI_GAP_MS      100          /* 그 사이(50번 x 0.1초 = 5초) */

/* BIND: PowerShell에 넘기는 문장은 이 하나뿐이다. usbipd bind는 관리자 권한이 있어야 하고, 윈도우에서 권한을 올려
 * 띄우는 길은 ShellExecuteEx의 runas(허락을 묻는 창)라 리눅스 프로그램이 직접 부를 수 없다. Start-Process -Verb RunAs가
 * 그것을 부른다. -Wait는 사람이 창을 누르고 bind가 끝날 때까지 기다리게 한다(끝나야 다음 LIST로 결과를 본다).
 * 넘기는 것: 띄울 usbipd(PATH에서 찾았으면 이름만, 깔리는 자리에서 찾았으면 그 자리의 윈도우 경로)와 어댑터의 자리.
 * 둘 다 작은따옴표 안에 넣는다(경로와 자리에는 작은따옴표가 없다) */
#define BIND_PS  "Start-Process -FilePath '%s' -ArgumentList 'bind','--busid','%s' -Verb RunAs -Wait"

/* INSTALL: winget.exe에 바로 넘기는 인자들(PowerShell을 거치지 않는다) */
static const char *const install_args[] = {
    "install", "--id", "dorssel.usbipd-win", "-e", "--silent", "--accept-source-agreements", "--accept-package-agreements"
};

/* PREP: 올릴 드라이버. 하나씩 wsl.exe -u root -e modprobe 이름 으로 */
static const char *const drivers[] = { "vhci_hcd", "btusb" };
#define N_DRIVERS ((int)(sizeof drivers / sizeof *drivers))

int wslbt_is_wsl(void)
{
    /* systemd를 켠 WSL 가운데에는 이 항목의 이름이 WSLInterop-late인 것이 있다 */
    return access("/proc/sys/fs/binfmt_misc/WSLInterop", F_OK) == 0 || access("/proc/sys/fs/binfmt_misc/WSLInterop-late", F_OK) == 0;
}

/* ---- 목록 읽기 --------------------------------------------------------------------------- */
static int is_gap(char c) { return c == ' ' || c == '\t'; }

/* p에서 숫자가 하나 이상 이어지면 그 뒤의 자리, 아니면 NULL */
static const char *digits(const char *p, const char *e)
{
    const char *s = p;
    while (p < e && isdigit((unsigned char)*p)) p++;
    return p > s ? p : NULL;
}

static int ends_with(const char *s, const char *e, const char *tail)
{
    size_t n = strlen(tail);
    return (size_t)(e - s) >= n && memcmp(e - n, tail, n) == 0;
}

static int has_bluetooth(const char *s, const char *e)
{
    static const char want[] = "bluetooth";
    for (; (size_t)(e - s) >= sizeof want - 1; s++) {
        size_t i = 0;
        while (i < sizeof want - 1 && tolower((unsigned char)s[i]) == want[i]) i++;
        if (i == sizeof want - 1) return 1;
    }
    return 0;
}

/* 한 줄 [s, e). 블루투스 어댑터의 장치 줄이면 상태(0, 1, 2)를 돌려주고 *id_end에 자리의 끝을 넣는다. 아니면 -1 */
static int device_line(const char *s, const char *e, const char **id_end)
{
    const char *p = digits(s, e);
    if (!p || p == e || *p != '-' || !(p = digits(p + 1, e))) return -1;
    while (p < e && *p == '.')
        if (!(p = digits(p + 1, e))) return -1;
    *id_end = p;
    if (p == e || !is_gap(*p)) return -1;
    while (p < e && is_gap(*p)) p++;
    for (int i = 0; i < 9; i++)
        if (p + i >= e || (i == 4 ? p[i] != ':' : !isxdigit((unsigned char)p[i]))) return -1;
    if (p + 9 >= e || !is_gap(p[9])) return -1;
    if (!has_bluetooth(p + 9, e)) return -1;
    while (e > p && (is_gap(e[-1]) || e[-1] == '\r')) e--;
    if (ends_with(p, e, "Not shared")) return 0;
    if (ends_with(p, e, "Attached")) return 2;
    if (ends_with(p, e, "Shared") || ends_with(p, e, "Shared (forced)")) return 1;
    return -1;
}

int wslbt_parse_list(const char *out, char *busid, size_t cap)
{
    for (const char *s = out; *s;) {
        const char *e = strchr(s, '\n'), *id_end;
        if (!e) e = s + strlen(s);
        int st = device_line(s, e, &id_end);
        if (st >= 0) {
            if (busid && cap > 0) snprintf(busid, cap, "%.*s", (int)(id_end - s), s);
            return st;
        }
        s = *e ? e + 1 : e;
    }
    return -1;
}

/* ---- 자식 -------------------------------------------------------------------------------- */
/* argv[0]을 띄운다(이름에 /가 없으면 PATH에서 찾는다). 셸을 거치지 않는다. 표준 입력은 /dev/null, 표준 출력과 오류는
 * 한 파이프로 받는다(부모 쪽은 논블로킹). quiet_err면 표준 오류는 /dev/null로 버린다(셸의 2>/dev/null).
 * 모은 출력은 그대로 두고 뒤에 붙인다(비우는 것은 go가 걸음에 들어갈 때). 띄우지 못했으면 pid가 -1로 남는다:
 * wait_child가 끝난 값 127로 친다 */
static void spawn(wslbt_t *w, const char *const argv[], int quiet_err)
{
    int fd[2];
    if (pipe2(fd, O_CLOEXEC) != 0) return;
    pid_t pid = fork();
    if (pid < 0) {
        close(fd[0]); close(fd[1]);
        return;
    }
    if (pid == 0) {
        /* 자식: dup2로 만든 번호는 exec 뒤에도 열려 있고 원래의 파이프 번호는 O_CLOEXEC라 닫힌다. 표준 입력을
         * /dev/null로 두는 것은 윈도우 프로그램이 게임의 터미널에서 키를 가져가지 않게 하려는 것이다.
         * 부르는 쪽이 무시하던 SIGPIPE는 되돌린다 */
        signal(SIGPIPE, SIG_DFL);
        int in = open("/dev/null", O_RDONLY), err = quiet_err ? open("/dev/null", O_WRONLY) : fd[1];
        if (in < 0 || err < 0 || dup2(in, STDIN_FILENO) < 0 || dup2(fd[1], STDOUT_FILENO) < 0 || dup2(err, STDERR_FILENO) < 0)
            _exit(126);
        if (in > STDERR_FILENO) close(in);
        if (quiet_err && err > STDERR_FILENO) close(err);
        execvp(argv[0], (char *const *)argv);
        _exit(127);                                              /* 셸이 "명령을 찾지 못함"에 쓰는 값 */
    }
    close(fd[1]);
    int fl = fcntl(fd[0], F_GETFL);
    if (fl >= 0) fcntl(fd[0], F_SETFL, fl | O_NONBLOCK);
    w->pid = pid;
    w->out_fd = fd[0];
}

/* 와 있는 출력을 모두 읽어 w->out에 붙인다. 넘치는 것은 버린다(읽기는 계속한다: 자식이 쓰다가 막히지 않게) */
static void drain(wslbt_t *w)
{
    char buf[1024];
    if (w->out_fd < 0) return;
    for (;;) {
        ssize_t n = read(w->out_fd, buf, sizeof buf);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return;                                      /* 아직 없다(EAGAIN) 또는 다 왔다(0) */
        size_t room = sizeof w->out - 1 - w->len, k = (size_t)n < room ? (size_t)n : room;
        memcpy(w->out + w->len, buf, k);
        w->len += k;
        w->out[w->len] = '\0';
    }
}

/* 도는 자식이 있으면 죽이고 거둔다. 좀비를 남기지 않는다 */
static void stop_child(wslbt_t *w)
{
    if (w->pid > 0) {
        kill(w->pid, SIGKILL);
        while (waitpid(w->pid, NULL, 0) < 0 && errno == EINTR) {}
    }
    if (w->out_fd >= 0) close(w->out_fd);
    w->pid = -1;
    w->out_fd = -1;
}

/* 출력을 모으고 자식이 끝났는지 본다. 기다리지 않는다.
 *   0 아직 돈다, 1 끝났고 거뒀다(*code: 끝난 값. exec를 못 했거나 띄우지 못했으면 127, 신호로 끝났으면 -1),
 *   2 이 걸음에 들어온 뒤 limit_ms가 지나 죽이고 거뒀다 */
static int wait_child(wslbt_t *w, int64_t now, int limit_ms, int *code)
{
    int st = 0;
    *code = 127;
    if (w->pid < 0) return 1;
    pid_t r = waitpid(w->pid, &st, WNOHANG);
    int running = r == 0 || (r < 0 && errno == EINTR);
    drain(w);                                                    /* 끝났으면 남은 출력은 이미 파이프 안에 있다 */
    if (running) {
        if (now - w->at < limit_ms) return 0;
        stop_child(w);
        return 2;
    }
    *code = r == w->pid && WIFEXITED(st) ? WEXITSTATUS(st) : -1;
    w->pid = -1;                                                 /* 이미 거뒀다. stop_child는 파이프만 닫는다 */
    stop_child(w);
    return 1;
}

/* ---- 걸음 -------------------------------------------------------------------------------- */
/* 띄울 usbipd. 훅이 있으면 늘 그것, 없으면 PATH의 usbipd.exe, fallback이면 깔리는 자리 */
static const char *usbipd(const wslbt_t *w)
{
    if (w->hooks.usbipd) return w->hooks.usbipd;
    return w->fallback ? WSLBT_USBIPD_PATH : "usbipd.exe";
}

/* av에 powershell.exe -NoProfile -Command 를 채운다. 채운 수 */
static int powershell(const wslbt_t *w, const char **av)
{
    av[0] = w->hooks.powershell ? w->hooks.powershell : "powershell.exe";
    av[1] = "-NoProfile";
    av[2] = "-Command";
    return 3;
}

/* root로 프로그램 하나를 셸 없이 띄운다: wsl.exe [-d 배포판] -u root -e 프로그램 인자... (-e는 셸을 거치지 않고 그
 * 프로그램을 바로 exec한다). 배포판 이름을 모르면 -d를 빼서 기본 배포판으로 간다. quiet_err는 spawn의 것 */
static void as_root(wslbt_t *w, int quiet_err, const char *prog, const char *a1, const char *a2)
{
    const char *d = w->hooks.distro ? w->hooks.distro : getenv("WSL_DISTRO_NAME");
    const char *av[12];
    int n = 0;
    av[n++] = w->hooks.wsl ? w->hooks.wsl : "wsl.exe";
    if (d && *d) { av[n++] = "-d"; av[n++] = d; }
    av[n++] = "-u"; av[n++] = "root";
    av[n++] = "-e"; av[n++] = prog;
    if (a1) av[n++] = a1;
    if (a2) av[n++] = a2;
    av[n] = NULL;
    spawn(w, av, quiet_err);
}

/* 커널에 어댑터가 있는가: sysfs 폴더에 hci로 시작하는 항목이 있다. 이 폴더는 root가 아니어도 읽힌다.
 * 폴더가 없으면(드라이버가 아직 없다) 없는 것이다 */
static int has_hci(const wslbt_t *w)
{
    DIR *d = opendir(w->hooks.sysfs ? w->hooks.sysfs : "/sys/class/bluetooth");
    if (!d) return 0;
    int found = 0;
    for (struct dirent *e; !found && (e = readdir(d)) != NULL;) found = strncmp(e->d_name, "hci", 3) == 0;
    closedir(d);
    return found;
}

/* START에서 어댑터를 기다리는 차례. 0.1초마다 한 번 보고, 보이거나 50번 보고도 없으면 데몬을 켠다
 * (어댑터가 늦게 붙는 컴퓨터도 데몬은 켜 둔다: 붙으면 데몬이 알아서 잡는다) */
static void wait_hci(wslbt_t *w, int64_t now)
{
    if (now < w->next) return;
    if (w->tries < HCI_TRIES && !has_hci(w)) {
        w->tries++;
        w->next = now + HCI_GAP_MS;
        return;
    }
    w->sub = WSLBT_START_SYSTEMCTL;
    as_root(w, 1, "systemctl", "start", "bluetooth");           /* systemctl의 오류는 버린다: 안 되면 service로 한다 */
}

/* 그 걸음에 들어가 그 걸음의 (첫) 명령을 띄운다 */
static void go(wslbt_t *w, wslbt_step_t step, int64_t now)
{
    const char *av[16];
    char arg[1024];
    int n = 0;
    w->step = step;
    w->at = now;
    w->sub = 0;
    w->len = 0;
    w->out[0] = '\0';
    switch (step) {
    case WSLBT_LIST:
        av[n++] = usbipd(w);
        av[n++] = "list";
        break;
    case WSLBT_INSTALL:
        av[n++] = w->hooks.winget ? w->hooks.winget : "winget.exe";
        for (size_t i = 0; i < sizeof install_args / sizeof *install_args; i++) av[n++] = install_args[i];
        break;
    case WSLBT_BIND:
        /* usbipd의 자리: 훅이 있으면 그것, 깔리는 자리에서 찾았으면 그 자리의 윈도우 경로, 아니면 이름만
         * (WSL의 PATH는 윈도우의 PATH를 물려받은 것이라 윈도우에서도 같은 이름으로 찾힌다) */
        snprintf(arg, sizeof arg, BIND_PS, w->hooks.usbipd ? w->hooks.usbipd : w->fallback ? WSLBT_USBIPD_WIN : "usbipd",
                 w->busid);
        n = powershell(w, av);
        av[n++] = arg;
        break;
    case WSLBT_PREP:
        as_root(w, 0, "modprobe", drivers[0], NULL);
        return;
    case WSLBT_ATTACH:
        av[n++] = usbipd(w);
        av[n++] = "attach"; av[n++] = "--wsl"; av[n++] = "--busid"; av[n++] = w->busid;
        break;
    case WSLBT_START:
        w->sub = WSLBT_START_HCI;
        w->tries = 0;
        w->next = now;
        wait_hci(w, now);                                        /* 바로 한 번 본다. 이미 있으면 데몬을 바로 켠다 */
        return;
    default:
        return;
    }
    av[n] = NULL;
    spawn(w, av, 0);
}

static void fail(wslbt_t *w, wslbt_why_t why)
{
    w->step = WSLBT_FAIL;
    w->why = why;
}

/* LIST가 끝났다 */
static void listed(wslbt_t *w, int r, int code, int64_t now)
{
    if (r == 2) { fail(w, WSLBT_WHY_NO_USBIPD); return; }
    if (code == 127) {                                           /* usbipd를 띄우지 못했다 */
        if (!w->hooks.usbipd && !w->fallback) { w->fallback = 1; go(w, WSLBT_LIST, now); return; }
        if (!w->installed) { w->installed = 1; go(w, WSLBT_INSTALL, now); return; }
        fail(w, WSLBT_WHY_NO_USBIPD);
        return;
    }
    switch (wslbt_parse_list(w->out, w->busid, sizeof w->busid)) {
    case 2:                                                      /* 이미 넘어와 있다. 우리가 넘겨받은 것은 아니다 */
        go(w, WSLBT_START, now);
        break;
    case 1:
        go(w, WSLBT_PREP, now);
        break;
    case 0:
        if (w->asked) { fail(w, WSLBT_WHY_REFUSED); break; }     /* 물어봤는데도 그대로다 */
        w->asked = 1;
        go(w, WSLBT_BIND, now);
        break;
    default:
        fail(w, WSLBT_WHY_NO_DEVICE);
    }
}

void wslbt_init(wslbt_t *w, const wslbt_hooks_t *hooks)
{
    memset(w, 0, sizeof *w);
    if (hooks) w->hooks = *hooks;
    w->pid = -1;
    w->out_fd = -1;
}

void wslbt_begin(wslbt_t *w, int64_t now_ms)
{
    if (w->step != WSLBT_IDLE && w->step != WSLBT_DONE && w->step != WSLBT_FAIL) return;
    w->why = WSLBT_WHY_NONE;
    w->len = 0;
    w->out[0] = '\0';
    w->asked = w->installed = w->fallback = 0;
    go(w, WSLBT_LIST, now_ms);
}

void wslbt_tick(wslbt_t *w, int64_t now_ms)
{
    int code, r;
    if (w->step == WSLBT_IDLE || w->step == WSLBT_DONE || w->step == WSLBT_FAIL) return;
    if (w->step == WSLBT_START && w->sub == WSLBT_START_HCI) {   /* 어댑터를 기다린다(자식 없음) */
        wait_hci(w, now_ms);
        return;
    }
    if (w->step == WSLBT_START && w->sub == WSLBT_START_SETTLE) { /* 데몬을 켰다. 열쇠를 올릴 틈을 준다 */
        if (now_ms - w->at >= (w->hooks.settle_ms > 0 ? w->hooks.settle_ms : SETTLE_MS)) w->step = WSLBT_DONE;
        return;
    }
    int limit = w->step == WSLBT_BIND ? BIND_WAIT_MS : w->step == WSLBT_INSTALL ? INSTALL_WAIT_MS : WAIT_MS;
    if ((r = wait_child(w, now_ms, limit, &code)) == 0) return;
    switch (w->step) {
    case WSLBT_LIST:
        listed(w, r, code, now_ms);
        break;
    case WSLBT_INSTALL:                                          /* 됐든 안 됐든 다시 본다. PATH부터 */
        w->fallback = 0;
        go(w, WSLBT_LIST, now_ms);
        break;
    case WSLBT_BIND:
        if (r == 2) fail(w, WSLBT_WHY_REFUSED);
        else go(w, WSLBT_LIST, now_ms);                          /* 됐는지는 목록으로 본다 */
        break;
    case WSLBT_PREP:
        /* 드라이버가 커널에 들어 있으면 modprobe는 실패해도 된다: 끝난 값을 보지 않고 다음 드라이버로 간다.
         * 한도(이 걸음에 들어온 때부터 잰다)가 지났으면 남은 드라이버는 건너뛰고 넘겨받는다 */
        if (r == 1 && ++w->sub < N_DRIVERS) as_root(w, 0, "modprobe", drivers[w->sub], NULL);
        else go(w, WSLBT_ATTACH, now_ms);
        break;
    case WSLBT_ATTACH:
        if (r == 1 && code == 0) {
            w->ours = 1;
            go(w, WSLBT_START, now_ms);
        } else {
            fail(w, WSLBT_WHY_ATTACH);                           /* usbipd가 한 말은 w->out에 남아 있다 */
        }
        break;
    case WSLBT_START:
        /* systemctl이 실패했으면(0이 아닌 값, 띄우지 못한 것도) service로 한 번 더. 그 오류는 가리지 않는다.
         * 한도가 지났으면 더 하지 않는다. 데몬 켜기의 결과는 보지 않는다: 안 켜졌으면 다음 단계(찾기)가 알려 준다 */
        if (w->sub == WSLBT_START_SYSTEMCTL && r == 1 && code != 0) {
            w->sub = WSLBT_START_SERVICE;
            as_root(w, 0, "service", "bluetooth", "start");
            break;
        }
        w->sub = WSLBT_START_SETTLE;
        w->at = now_ms;                                          /* 틈은 여기서부터 잰다 */
        break;
    default:
        break;
    }
}

static int64_t mono_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

void wslbt_return(wslbt_t *w)
{
    wslbt_hooks_t hooks = w->hooks;
    int code;
    /* attach를 띄운 채 끝내면 우리가 자식을 거둬도 윈도우 쪽에서는 넘기기가 끝까지 갈 수 있다. LIST에서 아직 넘어가지
     * 않은 것을 보고 띄운 것이므로 우리 것으로 치고 돌려준다(넘어가지 않았으면 detach는 실패할 뿐이다) */
    if (w->step == WSLBT_ATTACH && w->pid > 0) w->ours = 1;
    stop_child(w);
    if (w->ours) {
        const char *av[] = { usbipd(w), "detach", "--busid", w->busid, NULL };
        spawn(w, av, 0);
        w->at = mono_ms();
        while (wait_child(w, mono_ms(), RETURN_WAIT_MS, &code) == 0) {
            struct timespec ts = { 0, 10 * 1000000L };
            nanosleep(&ts, NULL);
        }
    }
    wslbt_init(w, &hooks);
}
