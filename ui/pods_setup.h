/* 에어팟 설정: 입장 화면의 "에어팟"에서 에어팟을 찾아 짝짓고 센서 통로를 열어 고개가 도는 것을 보여 주기까지.
 *
 * 전에는 터미널에서 bluetoothctl로 직접 짝짓고 주소를 옵션(--airpods=주소)으로 적어 줘야 했다. 여기서는 그 순서를
 * 화면이 대신 밟는다. 화면을 멈추지 않으려고 기다리는 일(프로그램 출력, 접속, 패킷 사이의 간격)을 전부 "지금 할 수 있는
 * 만큼만 하고 돌아오는" 한 걸음(pods_setup_tick)으로 쪼갰다. 부르는 쪽은 화면을 그릴 때마다 한 번씩 부른다.
 *
 *   IDLE ─(화면을 엶)→ CHECK ─→ SCAN ─(에어팟이 보임)→ PAIR ─→ CONNECT ─→ START ─→ LIVE
 *                        │  └→ NO_TOOL, NO_DAEMON, NO_ADAPTER  (실패하면 SCAN으로)  (끊기면 처음으로)
 *                        └─(전에 쓰던 에어팟이 있음)────────────→ CONNECT
 *
 *   CHECK    bluetoothctl을 띄우고(btctl.c) 블루투스 어댑터가 있는지, 켜져 있는지 본다. 꺼져 있으면 켠다.
 *            bluetoothctl이 없으면 NO_TOOL, 블루투스 데몬이 꺼져 있으면 NO_DAEMON, 어댑터가 없으면 NO_ADAPTER에서
 *            기다린다(어댑터가 없으면 데몬도 뜨지 않으므로, 어댑터가 있는지는 커널의 /sys/class/bluetooth에서 직접 본다)
 *   ASK      WSL에서 어댑터가 리눅스에 없다. 넘겨받으면 그동안 윈도우의 블루투스가 꺼져 헤드셋 소리가 끊기므로, 먼저
 *            그것을 알리고 확인(ENTER, Y)을 기다린다. 취소(N, ESC, Q)하면 화면을 닫고 아무것도 건드리지 않는다.
 *            한 번 확인했으면(consent) 다시 묻지 않는다. --airpods=주소 로 직접 고른 것도 확인한 것으로 친다
 *   HANDOVER WSL에서는 어댑터가 없거나 데몬이 꺼져 있으면 스스로 고친다: 윈도우에서 어댑터를 넘겨받고 데몬을 켠다
 *            (wslbt.c). 되면 CHECK로 돌아가고, 안 되면 까닭을 알려 주며 NO_ADAPTER에서 기다린다. 넘겨받은 어댑터는
 *            게임이 끝날 때 돌려준다(pods_setup_giveback). 어댑터가 이미 리눅스에 있고 데몬만 꺼져 있으면 뺏을 것이
 *            없으므로 묻지 않는다
 *   SCAN     둘레의 기기를 찾는다. 에어팟은 케이스의 버튼을 눌러 흰 불이 깜빡이는 동안에만 보인다
 *   PAIR     보인 에어팟과 짝짓는다(리눅스에 암호 열쇠가 저장된다)
 *   CONNECT  센서 통로를 연다(airpods.c). bluetoothctl 없이 소켓으로 직접 한다
 *   START    센서를 켜 달라는 패킷 다섯을 간격을 두고 보낸다
 *   LIVE     표본이 온다. 고개가 돈 각도를 쌓아 화면에 보여 준다. 여기서 끄덕임도 맞춘다: 똑바로 보고 잠깐 멈추면
 *            기준이 잡히고, 그 뒤 처음으로 고개를 크게 기울인 쪽을 "숙인 쪽"으로 배운다(airpods_nod_learn).
 *            배운 뒤로는 고개 움직임이 미니게임에서 어떤 키가 되는지(headkeys.c)를 자판 그림으로 보여 준다
 *
 * 한 번 연결된 에어팟은 주소를 파일에 적어 두고, 다음에 실행할 때 화면을 열지 않아도 조용히 다시 연결한다
 * (pods_setup_auto: 이미 짝지어 있으므로 CONNECT부터 한다. bluetoothctl도 띄우지 않는다). 단 WSL에서 어댑터를 넘겨받아야
 * 하면 스스로 넘겨받지 않고 기다린다(pods_setup_waiting): 사람이 에어팟 화면을 열어 안내(ASK)를 보고 확인해야 한다.
 *
 * 블루투스 없이 검사할 수 있게, 띄울 프로그램과 통로를 여는 함수와 파일 경로를 바꿔 끼울 수 있다(tests/test_pods_setup.c) */
#ifndef UI_PODS_SETUP_H
#define UI_PODS_SETUP_H

#include <stddef.h>
#include <stdint.h>
#include "ui/airpods.h"
#include "ui/btctl.h"
#include "ui/headkeys.h"
#include "ui/wslbt.h"

typedef enum {
    PODS_IDLE, PODS_CHECK, PODS_NO_TOOL, PODS_NO_DAEMON, PODS_NO_ADAPTER, PODS_HANDOVER, PODS_SCAN, PODS_PAIR, PODS_CONNECT, PODS_START, PODS_LIVE,
    PODS_ASK                         /* 넘겨받기 전의 안내. 끝에 붙였다(앞의 번호는 그대로) */
} pods_stage_t;

typedef struct {
    const char *bluetoothctl;                                    /* 띄울 프로그램. NULL이면 "bluetoothctl" */
    const char *save_path;                                       /* 주소와 배율을 적어 두는 파일. NULL이면 적지 않는다 */
    int (*open_begin)(const char *addr, char *err, size_t cap);  /* 통로 열기를 시작한다. NULL이면 airpods_open_begin */
    const char *sysfs;                                           /* 커널이 어댑터를 늘어놓는 폴더. NULL이면 /sys/class/bluetooth */
    int handover;                                                /* 어댑터가 없으면 윈도우에서 넘겨받아 본다(WSL일 때 1로 준다) */
    wslbt_hooks_t wsl;                                           /* 그때 띄울 프로그램들(전부 0이면 기본값) */
} pods_hooks_t;

#define PODS_GAIN_DEFAULT 3.0        /* 고개가 돈 각도에 곱하는 배율: 60도를 돌리면 시선이 반 바퀴 돈다 */
#define PODS_GAIN_MIN 0.5
#define PODS_GAIN_MAX 8.0

typedef struct {
    pods_stage_t stage;
    pods_hooks_t hooks;
    int shown;                       /* 설정 화면이 열려 있다. 닫혀 있으면 찾지 않는다(연결돼 있는 것은 그대로 둔다) */
    btctl_t bt;
    int bt_on;                       /* bluetoothctl이 떠 있다 */
    int step;                        /* 단계 안에서의 순서(PAIR, START) */
    int fresh;                       /* 방금 짝지은 에어팟에 접속하는 중이다(실패하면 짝지은 것을 지우고 다시 찾는다) */
    int scan_plain;                  /* "scan bredr"를 모르는 옛 판이라 "scan on"으로 바꿨다 */
    int64_t at, next_at;             /* 이 단계에 들어온 때, 다음 일을 할 때(ms) */
    int64_t known_at;                /* 전에 쓰던 에어팟에 마지막으로 접속해 본 때. 해 본 적이 없으면 0 */
    char saved[BTCTL_ADDR];          /* 파일에 적혀 있던 주소(없으면 "")와 그 에어팟의 이름 */
    char saved_name[BTCTL_NAME];
    char addr[BTCTL_ADDR];           /* 지금 다루는 에어팟 */
    char name[BTCTL_NAME];
    char note[96];                   /* 직전에 안 된 일. 화면에 한 줄로 보여 준다 */
    double gain;
    int fd;                          /* 센서 통로. 없으면 -1 */
    airpods_yaw_t yaw;
    double turned;                   /* LIVE가 된 뒤 고개가 오른쪽으로 돈 각도의 합(도) */
    int samples;
    int64_t sample_at;               /* 마지막 표본이 온 때 */
    airpods_nod_t nod;               /* 끄덕임. 배운 것은 파일에 적어 두고 다음에도 쓴다 */
    double pitch;                    /* 마지막 표본의 숙인 각도(도) */
    headkeys_t keys;                 /* 화면에 보여 주려고 여기서도 키로 바꿔 본다. 게임에서는 클라이언트가 따로 한다 */
    wslbt_t wsl;                     /* 윈도우에서 어댑터 넘겨받기 */
    int wsl_tried;                   /* 이번에 한 번 해 봤다(안 되면 사람이 ENTER를 누를 때까지 다시 하지 않는다) */
    char pending[BTCTL_ADDR];        /* 넘겨받은 뒤 조용히 접속할 주소(없으면 "") */
    int consent;                     /* 넘겨받아도 된다고 했다(ASK에서 확인, 또는 --airpods=주소) */
    int waiting;                     /* 적어 둔 에어팟이 있지만 넘겨받기를 확인받지 못해 접속하지 않고 기다린다 */
} pods_setup_t;

/* 처음 상태로 만들고 적어 둔 파일이 있으면 읽는다 */
void pods_setup_init(pods_setup_t *p, const pods_hooks_t *hooks);

/* 화면을 열지 않고 조용히 접속을 시작한다. addr가 NULL이면 적어 둔 주소로(없으면 아무 일도 없다). 실패해도 알리지 않는다.
 * WSL에서 어댑터를 넘겨받아야 하면: addr를 직접 줬으면(--airpods=주소, 사람이 고른 것) 넘겨받고, 적어 둔 주소이면 넘겨받지
 * 않고 기다린다(pods_setup_waiting이 1) */
void pods_setup_auto(pods_setup_t *p, const char *addr, int64_t now_ms);

/* 적어 둔 에어팟이 있는데 넘겨받기를 확인받지 못해 기다리고 있다(입장 화면이 "에어팟 고개 인식: 3 연결"을 보여 준다) */
int pods_setup_waiting(const pods_setup_t *p);

/* WSL에서 넘겨받아 리눅스가 쓰고 있다: 그동안 윈도우의 블루투스(헤드셋 소리)가 꺼져 있다 */
int pods_setup_holding(const pods_setup_t *p);

/* 설정 화면을 열었다, 닫았다. 닫으면 찾기를 멈추고 bluetoothctl을 끝낸다 */
void pods_setup_show(pods_setup_t *p, int64_t now_ms);
void pods_setup_hide(pods_setup_t *p);

/* 한 걸음. 기다리지 않는다. 화면이 닫혀 있어도 부른다(조용한 접속이 이어지고, 온 표본이 쌓이지 않게 읽는다) */
void pods_setup_tick(pods_setup_t *p, int64_t now_ms);

/* 설정 화면에서 누른 키(글자 코드 또는 IN_K_*). 화면을 닫을 키였으면 1.
 * ASK에서: ENTER(또는 Y) 넘겨받기, N, ESC, Q 취소(닫기).
 * LIVE에서: 좌우(또는 A D) 배율, N 끄덕임 다시 배우기, R 다른 에어팟, ENTER 닫기 */
int pods_setup_key(pods_setup_t *p, int code, int64_t now_ms);

/* 배율을 바꾸고 바로 적어 둔다. 0.5 단위로 맞추고 PODS_GAIN_MIN~MAX로 자른다. 에어팟 화면의 좌우 키와 설정 화면
 * (ui/prefs.c의 고개 감도)이 둘 다 이것을 불러서 배율이 있는 곳은 여기 한 군데다. 에어팟을 연결한 적이 없어 적어 둔
 * 주소가 없어도 배율은 적는다(주소 자리에 "-") */
void pods_setup_set_gain(pods_setup_t *p, double gain);

/* 표본이 오는 통로를 게임에 넘긴다(그 뒤로는 받은 쪽이 읽고 닫는다). LIVE가 아니면 -1 */
int pods_setup_take(pods_setup_t *p);

/* 다 끝낸다: 통로를 닫고(센서를 끄고) bluetoothctl을 끝낸다. 넘겨받은 어댑터는 그대로 둔다(게임이 쓰고 있다) */
void pods_setup_end(pods_setup_t *p);

/* 윈도우에서 넘겨받은 어댑터가 있으면 돌려준다. 프로그램이 끝날 때 부른다(몇 초 걸릴 수 있다) */
void pods_setup_giveback(pods_setup_t *p);

/* ---- 화면에 보일 것 ---- */
enum { PODS_MARK_TODO, PODS_MARK_DOING, PODS_MARK_DONE, PODS_MARK_BAD };
enum {
    PODS_NOD_WAIT,                   /* 똑바로 보고 멈추기를 기다린다(기준이 아직 없다) */
    PODS_NOD_ASK,                    /* 한 번 숙여 보라고 한다 */
    PODS_NOD_OK,                     /* 배웠다: 숙이면 S, 들면 W */
    PODS_NOD_OFF                     /* 배웠는데 에어팟이 꽂힌 모양이 그때와 달라 쉬는 중이다(N으로 다시 배운다) */
};
#define PODS_STEPS 4
extern const char *const pods_step_name[PODS_STEPS];     /* 블루투스, 에어팟 찾기, 연결, 고개 돌려 보기 */

typedef struct {
    pods_stage_t stage;
    int mark[PODS_STEPS];            /* 네 단계의 표시(PODS_MARK_*) */
    char say[3][96];                 /* 안내 세 줄. 없는 줄은 "" */
    char note[96];                   /* 직전에 안 된 일(없으면 "") */
    int can_retry;                   /* ENTER로 전에 쓰던 에어팟에 다시 접속해 볼 수 있다 */
    double turned, gain;             /* 고개가 돈 각도(도)와 배율. 둘을 곱한 것이 보스전에서 시선이 도는 각도다 */
    int fresh;                       /* 최근 1초 안에 표본이 왔다 */
    int nod;                         /* 끄덕임 맞추기(PODS_NOD_*) */
    double pitch;                    /* 숙인 각도(도). 숙이면 양수, 들면 음수. 맞추기 전에는 0 */
    int keys;                        /* 고개가 지금 누르고 있는 키(HEADKEY_A | D | W | S). 미니게임이 받을 키다 */
} pods_view_t;

void pods_setup_view(const pods_setup_t *p, int64_t now_ms, pods_view_t *v);

#endif
