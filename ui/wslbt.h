/* WSL에서 블루투스 어댑터를 윈도우에서 넘겨받고, 끝나면 돌려준다.
 *
 * WSL의 리눅스는 가상 머신이라 컴퓨터의 블루투스 어댑터가 보이지 않는다. 윈도우의 usbipd(usbipd-win)가 USB 장치를
 * 통째로 WSL에 넘겨주면 리눅스의 블루투스가 그 어댑터를 쓴다. 전에는 사람이 윈도우 터미널에서 명령을 쳐야 했다.
 * 여기서는 게임이 그 명령을 대신 돌린다: WSL은 리눅스에서 윈도우 프로그램(.exe)을 exec할 수 있다(binfmt_misc의
 * WSLInterop). 그래서 fork, exec으로 usbipd.exe, winget.exe, powershell.exe, wsl.exe를 띄우고 파이프로 출력을 읽는다.
 * 셸(sh -c)에 명령 글자열을 넘기는 곳은 없다. 프로그램마다 인자를 따로 넘겨 바로 띄우고, 차례와 판단은 여기 C가 한다.
 * 명령 글자열을 넘기는 곳은 BIND의 PowerShell 한 문장뿐이다(관리자 권한을 묻는 일은 윈도우 API라 리눅스에서 부를 수 없다).
 *
 * 순서(wslbt_tick이 한 걸음씩 밟는다. 기다리지 않으므로 화면이 멈추지 않는다)
 *   LIST    usbipd.exe list 로 블루투스 어댑터의 자리(BUSID)와 상태를 본다
 *   INSTALL usbipd가 없으면(띄우지 못했으면) 윈도우의 꾸러미 관리자로 깐다: winget.exe install 을 인자와 함께 바로 띄운다.
 *           설치 프로그램이 관리자 권한을 묻는 창을 띄운다. 다 깔리면 LIST부터 다시 한다(컴퓨터마다 한 번)
 *   BIND    상태가 "Not shared"면 넘겨도 된다고 한 번 허락해야 한다(usbipd bind). 관리자 권한이 필요해서
 *           powershell.exe의 Start-Process -Verb RunAs 로 띄운다. 윈도우가 허락을 묻는 창을 띄운다(컴퓨터마다 한 번)
 *   PREP    리눅스에 USB 넘겨받기와 블루투스 드라이버를 올린다. root여야 해서 wsl.exe -u root -e modprobe 이름 을
 *           드라이버마다(vhci_hcd, btusb) 하나씩 띄운다(WSL은 윈도우 쪽에서 들어오면 비밀번호 없이 root가 된다).
 *           실패해도 다음으로 간다(드라이버가 커널에 들어 있으면 modprobe는 실패해도 된다)
 *   ATTACH  usbipd.exe attach --wsl --busid 자리. 이때부터 윈도우의 블루투스는 꺼진다
 *   START   어댑터가 커널에 나타나기를 기다렸다가(이 프로세스가 sysfs 폴더를 0.1초마다 50번까지 본다. root가 필요 없다)
 *           블루투스 데몬을 켠다: wsl.exe -u root -e systemctl start bluetooth, 실패하면 ... -e service bluetooth start.
 *           데몬이 저장된 열쇠를 커널에 올릴 틈을 준다
 *   DONE / FAIL
 *
 * 넘겨받은 것이 우리라면(이미 넘어와 있던 것이 아니라면) 게임이 끝날 때 wslbt_return으로 돌려준다.
 *
 * 검사에서는 띄울 프로그램을 가짜 프로그램으로 바꾼다(tests/test_wslbt.c) */
#ifndef UI_WSLBT_H
#define UI_WSLBT_H

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

typedef enum {
    WSLBT_IDLE, WSLBT_LIST, WSLBT_INSTALL, WSLBT_BIND, WSLBT_PREP, WSLBT_ATTACH, WSLBT_START, WSLBT_DONE, WSLBT_FAIL
} wslbt_step_t;

typedef enum {
    WSLBT_WHY_NONE,
    WSLBT_WHY_NO_USBIPD,             /* 윈도우에 usbipd가 없고 깔지도 못했다(거절했다, winget이 없다, 내려받지 못했다) */
    WSLBT_WHY_NO_DEVICE,             /* 목록에 블루투스 어댑터가 없다 */
    WSLBT_WHY_REFUSED,               /* 허락을 묻는 창에서 거절했거나 bind가 되지 않았다 */
    WSLBT_WHY_ATTACH                 /* 넘겨받지 못했다(다른 프로그램이 쓰는 중, usbipd 오류) */
} wslbt_why_t;

typedef struct {
    const char *usbipd;              /* 띄울 프로그램들. NULL이면 "usbipd.exe", "powershell.exe", "wsl.exe", "winget.exe"
                                      * (PATH에서 찾는다). usbipd는 NULL일 때, PATH에 없으면 깔리는 자리(WSLBT_USBIPD_PATH)도
                                      * 본다: 방금 깐 프로그램은 이미 떠 있는 WSL의 PATH에 아직 없다 */
    const char *powershell;
    const char *wsl;
    const char *winget;
    const char *distro;              /* wsl.exe -d 에 줄 이름. NULL이면 환경 변수 WSL_DISTRO_NAME */
    const char *sysfs;               /* 커널이 어댑터를 늘어놓는 폴더. NULL이면 /sys/class/bluetooth */
    int settle_ms;                   /* START에서 데몬을 켠 뒤 DONE이 되기까지 기다릴 시간. 0이면 1500 */
} wslbt_hooks_t;

typedef struct {
    wslbt_step_t step;
    wslbt_why_t why;                 /* FAIL일 때의 까닭 */
    wslbt_hooks_t hooks;
    char busid[16];                  /* 블루투스 어댑터의 자리(예: "2-6") */
    int ours;                        /* 우리가 넘겨받았다(끝날 때 돌려줄 것이다) */
    int asked;                       /* BIND를 한 번 해 봤다(두 번 묻지 않는다) */
    int installed;                   /* INSTALL을 한 번 해 봤다 */
    int fallback;                    /* usbipd를 PATH가 아니라 깔리는 자리에서 띄운다 */
    pid_t pid;                       /* 지금 도는 자식. 없으면 -1 */
    int out_fd;                      /* 그 자식의 출력을 읽는 쪽(논블로킹). 없으면 -1 */
    char out[4096];                  /* 모은 출력(넘치면 뒤를 버린다) */
    size_t len;
    int64_t at;                      /* 이 걸음에 들어온 때(ms). START의 SETTLE에서는 데몬 켜기가 끝난 때 */
    int sub;                         /* 걸음 안의 차례. PREP: 몇 번째 드라이버(0부터). START: WSLBT_START_* */
    int tries;                       /* START의 HCI에서 어댑터를 본 횟수 */
    int64_t next;                    /* START의 HCI에서 다음에 볼 때(ms) */
} wslbt_t;

/* START 안의 차례(wslbt_t의 sub) */
enum {
    WSLBT_START_HCI,                 /* 어댑터가 sysfs에 나타나기를 기다린다(자식 없음) */
    WSLBT_START_SYSTEMCTL,           /* systemctl start bluetooth 가 돈다 */
    WSLBT_START_SERVICE,             /* systemctl이 실패해서 service bluetooth start 가 돈다 */
    WSLBT_START_SETTLE               /* 데몬 켜기가 끝났다. 열쇠를 올릴 틈을 준다(자식 없음) */
};

#define WSLBT_USBIPD_PATH "/mnt/c/Program Files/usbipd-win/usbipd.exe"
#define WSLBT_USBIPD_WIN  "C:\\Program Files\\usbipd-win\\usbipd.exe"  /* 같은 자리를 윈도우가 부르는 이름 */

/* 지금 WSL 안인가(/proc/sys/fs/binfmt_misc에 WSLInterop 또는 WSLInterop-late가 있다) */
int wslbt_is_wsl(void);

/* usbipd.exe list 의 출력에서 블루투스 어댑터를 찾는다. 줄은 "2-6    8087:0037  인텔(R) 무선 Bluetooth(R)    Attached" 꼴이고
 * 줄 끝이 \r\n이다. 이름에 Bluetooth(대소문자 무관)가 든 첫 줄의 자리를 busid에 넣고 상태를 돌려준다:
 * 0 Not shared, 1 Shared, 2 Attached. 없으면 -1 */
int wslbt_parse_list(const char *out, char *busid, size_t cap);

/* 처음 상태로(자식 없음). hooks가 NULL이면 전부 기본값 */
void wslbt_init(wslbt_t *w, const wslbt_hooks_t *hooks);

/* 넘겨받기를 시작한다(LIST부터). 이미 도는 중이면 아무 일도 없다 */
void wslbt_begin(wslbt_t *w, int64_t now_ms);

/* 한 걸음. 기다리지 않는다. step이 DONE이나 FAIL이 되면 끝난 것이다 */
void wslbt_tick(wslbt_t *w, int64_t now_ms);

/* 우리가 넘겨받았으면(ours) 윈도우에 돌려준다(usbipd.exe detach --busid 자리). 끝날 때까지 기다린다(길어야 몇 초).
 * 도는 자식이 있으면 끝낸다. 그 뒤 처음 상태가 된다 */
void wslbt_return(wslbt_t *w);

#endif
