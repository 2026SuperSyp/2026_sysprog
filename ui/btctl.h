/* bluetoothctl을 자식 프로세스로 두고 파이프로 다룬다.
 *
 * 에어팟의 센서 통로는 블루투스 소켓으로 직접 열지만(airpods.c), 그러려면 리눅스가 에어팟과 한 번 짝지어 암호 열쇠를
 * 갖고 있어야 한다. 짝짓기는 블루투스 데몬(bluetoothd)이 하는 일이고 데몬에게 말을 거는 길은 D-Bus뿐이라, 라이브러리
 * 없이 직접 하려면 그 규격을 통째로 구현해야 한다. 그래서 데몬과 같이 깔리는 bluetoothctl을 띄워 사람이 치듯 명령을
 * 한 줄씩 보내고 찍히는 글자를 읽는다: pipe 둘, fork, dup2, exec. 설정 화면(pods_setup.c)이 이것으로 에어팟을 찾고 짝짓는다.
 *
 * bluetoothctl이 떠 있는 동안은 짝짓기를 받아 줄 대리인(agent)이 등록돼 있다. 명령 한 줄만 돌리고 끝나는
 * "bluetoothctl pair 주소"는 대리인 없이 짝지어서, 실물(에어팟 프로 2)에서 열쇠가 저장되지 않고 다음 접속이 거절됐다.
 *
 * 출력은 사람이 보라고 찍는 글이라 색 코드와 프롬프트가 섞여 있고 줄의 중간에서 잘려 온다. btctl_feed가 줄로 모아
 * 필요한 것만 읽어 낸다. 프로세스 없이 글자열만 넣어 검사할 수 있다(tests/test_btctl.c).
 *
 * 부르는 쪽은 SIGPIPE를 무시해 두어야 한다(자식이 죽은 뒤에 보내면 그 신호가 온다). */
#ifndef UI_BTCTL_H
#define UI_BTCTL_H

#include <stddef.h>
#include <sys/types.h>

#define BTCTL_DEVS 6                 /* 기억하는 에어팟의 수. 넘치면 버린다 */
#define BTCTL_NAME 48
#define BTCTL_ADDR 18                /* "00:11:22:33:44:55"와 끝의 0 */

typedef struct {
    char addr[BTCTL_ADDR];
    char name[BTCTL_NAME];
    int seen;                        /* 찾기를 켠 뒤에 보였다(지금 짝지을 수 있다). 0이면 리눅스가 전부터 알던 기기다 */
} btctl_dev_t;

typedef struct {
    pid_t pid;                       /* 자식. 없으면 -1 */
    int in_fd, out_fd;               /* 자식의 표준 입력에 쓰는 쪽, 표준 출력을 읽는 쪽(논블로킹) */
    char line[512];                  /* 아직 줄이 끝나지 않은 조각 */
    size_t len;
    int skip;                        /* 너무 긴 줄을 버리는 중이다 */
    /* 출력에서 읽어 낸 것 */
    int adapter;                     /* 블루투스 어댑터: -1 아직 모름, 0 없음, 1 있음 */
    int powered;                     /* 어댑터가 켜져 있는가: -1 아직 모름, 0, 1 */
    int waiting;                     /* 블루투스 데몬(bluetoothd)이 꺼져 있어 붙기를 기다리는 중이다 */
    int discovering;                 /* 찾기가 켜졌다 */
    btctl_dev_t dev[BTCTL_DEVS];     /* 이름에 AirPods가 들어 있는 기기만 담는다 */
    int n_dev;
    int pair;                        /* 짝짓기: 0 아직, 1 됐다, -1 실패 */
    char pair_why[48];               /* 실패한 까닭(bluez가 준 이름. 예: AuthenticationFailed) */
    int ask;                         /* yes/no를 묻고 있다. 답을 보낸 쪽이 0으로 되돌린다 */
    int bad_arg;                     /* 보낸 명령의 인자를 모른다고 했다(옛 판) */
} btctl_t;

/* 처음 상태로: 자식 없음, 읽어 낸 것 없음. 떠 있는 자식이 있으면 먼저 btctl_close로 끝낸다 */
void btctl_init(btctl_t *b);

/* prog(NULL이면 "bluetoothctl")를 PATH에서 찾아 띄운다. 0이면 자식이 생겼다. 프로그램이 없으면 자식이 곧 끝나므로
 * btctl_read가 -1을 돌려주고 btctl_close가 127을 돌려준다 */
int btctl_spawn(btctl_t *b, const char *prog);

/* 명령 한 줄을 보낸다(줄 끝은 붙여 준다). 0이면 보냈다 */
int btctl_send(btctl_t *b, const char *cmd);

/* 와 있는 출력을 모두 읽어 btctl_feed에 넣는다. 기다리지 않는다. 자식이 끝났으면 -1 */
int btctl_read(btctl_t *b);

/* 출력의 조각을 넣는다. 줄이 끝날 때마다 읽어 낸다 */
void btctl_feed(btctl_t *b, const char *bytes, size_t n);

/* 지금 보이는 에어팟(seen) 가운데 첫 번째. 없으면 NULL */
const btctl_dev_t *btctl_seen(const btctl_t *b);

/* addr를 목록에서 뺀다(없으면 아무 일도 없다) */
void btctl_forget(btctl_t *b, const char *addr);

/* 자식을 끝내고 거둔다. 자식이 스스로 끝난 값(exec를 못 했으면 127), 신호로 끝났거나 자식이 없었으면 -1 */
int btctl_close(btctl_t *b);

#endif
