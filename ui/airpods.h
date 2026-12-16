/* 에어팟 프로의 머리 움직임 센서를 블루투스 소켓으로 직접 읽는다.
 *
 * 에어팟은 소리(A2DP)와 따로, 설정과 센서를 주고받는 통로를 하나 더 연다. 블루투스의 L2CAP 계층 위에 바로 얹힌
 * 통로(PSM 0x1001)이고, 애플이 규격을 공개하지 않았다. 여기 쓴 패킷의 바이트와 자리는 그 통로를 관찰해 공개한
 * 분석 문서에서 가져온 사실이고(출처는 airpods.c의 맨 위), 코드는 그 사실만 보고 직접 썼다.
 *
 * 블루투스 라이브러리(libbluetooth) 없이 커널의 소켓 인터페이스만 쓴다: socket(AF_BLUETOOTH, SOCK_SEQPACKET,
 * BTPROTO_L2CAP), setsockopt로 암호화 수준과 받는 크기 한도, connect. 패킷 하나가 recv 한 번이다.
 *
 * 쓰기 전에: 에어팟이 이 컴퓨터의 리눅스에 짝지어져 있어야 한다. 입장 화면의 "에어팟"이 찾아서 짝지어 준다
 * (pods_setup.c). 문서에는 에어팟 프로 2와 3에서 되는 방식이라고 돼 있고, 프로 2는 실물로 확인했다(airpods.c의 맨 위).
 * 에어팟 3세대는 다른 방식이라 안 된다. */
#ifndef UI_AIRPODS_H
#define UI_AIRPODS_H

#include <stddef.h>
#include <stdint.h>

#define AIRPODS_MTU     2582         /* 받는 패킷의 크기 한도. 리눅스의 기본값(672)이면 센서가 안 보이는 기종이 있다 */
#define AIRPODS_REQ_MAX 32           /* 요청 패킷 하나의 최대 길이 */

/* 센서가 보낸 표본 하나. 값은 에어팟이 보낸 그대로다(부호 있는 16비트) */
typedef struct {
    uint64_t t_ns;                   /* 에어팟의 시계(나노초) */
    int16_t att[3];                  /* 자세: 단위 쿼터니언의 벡터 부분(x, y, z). 32768이 1 */
    int16_t gyro[3];                 /* 회전 빠르기. 1이 약 0.122도/초 */
    int16_t accel[3];                /* 중력을 뺀 가속도. 약 1000이 1g */
    int16_t grav[3];                 /* 중력의 방향(아래쪽). 약 1000이 1g */
} airpods_sample_t;

/* 받은 패킷이 움직임 표본이면 out에 풀어 넣고 1, 아니면(다른 알림, 상태 메시지) 0 */
int airpods_parse(const uint8_t *pkt, size_t len, airpods_sample_t *out);

/* 센서 흐름을 켜고 끄는 요청 패킷을 buf(AIRPODS_REQ_MAX 이상)에 만든다. seq는 요청의 일련번호, stream은 흐름 번호
 * (14, 16), interval_us는 표본 사이의 간격(마이크로초, 0이면 끈다). 패킷의 길이를 돌려준다 */
size_t airpods_request(uint8_t *buf, uint32_t seq, uint8_t stream, uint32_t interval_us);

/* "00:11:22:33:44:55" 꼴의 주소로 통로를 연다. 열린 소켓(논블로킹)이나 -1. 실패하면 err에 까닭을 적는다 */
int airpods_open(const char *addr, char *err, size_t cap);

/* airpods_open을 기다리지 않고 한다(설정 화면이 여는 동안에도 화면을 그리려고 쓴다). begin이 접속을 걸어 놓고
 * 바로 소켓을 돌려주면, poll이 그 소켓을 보고 1(열렸다), 0(아직), -1(실패. err에 까닭)을 돌려준다.
 * 실패했거나 그만두려면 부른 쪽이 소켓을 닫는다 */
int airpods_open_begin(const char *addr, char *err, size_t cap);
int airpods_open_poll(int fd, char *err, size_t cap);

/* 열린 통로에 첫 인사와 알림 요청을 보내고 움직임 흐름을 켠다(0.5초쯤 걸린다). 0이면 성공.
 * fd는 airpods_open이 준 것이 아니어도 된다(검사에서는 socketpair를 쓴다) */
int airpods_start(int fd, uint32_t interval_us);

/* airpods_start가 보내는 패킷을 하나씩 보낸다. k번째(0부터 AIRPODS_START_STEPS - 1까지)를 보내고, 다음 것을 보내기 전에
 * 기다릴 시간(밀리초)을 돌려준다. 보내지 못했거나 k가 범위 밖이면 -1 */
#define AIRPODS_START_STEPS 5
int airpods_start_step(int fd, int k, uint32_t interval_us);

/* 움직임 흐름을 끈다. 닫는 것은 부른 쪽이 한다 */
void airpods_stop(int fd);

/* 표본을 이어 받아 고개가 좌우로 돈 각도를 구한다. 처음에는 0으로 채워 둔다 */
typedef struct {
    uint64_t last_ns;
    int have;
} airpods_yaw_t;

/* 앞 표본부터 이 표본까지 고개가 오른쪽으로 돈 각도(도, 왼쪽이면 음수). 회전 빠르기에서 중력 방향 축의 성분만
 * 꺼내 시간으로 곱한다. 그래서 고개를 숙이거나 기울인 채 돌려도 좌우로 돈 양만 나온다 */
double airpods_yaw(airpods_yaw_t *y, const airpods_sample_t *s);

/* ---- 끄덕임: 고개를 숙이고 든 각도 --------------------------------------------------------
 * 표본에는 중력의 방향이 들어 있다. 고개를 숙이면 에어팟도 같이 기울어서 그 방향이 움직인다. 똑바로 볼 때의 방향(rest)을
 * 기억해 두고 지금의 방향이 거기서 얼마나 움직였는지를 보면, 회전 빠르기를 쌓지 않고도 기운 각도를 바로 안다(쌓이는
 * 오차가 없다).
 *
 * 다만 에어팟이 귀에 꽂힌 각도는 사람마다, 왼쪽 오른쪽마다 달라서, 중력의 방향이 "어느 쪽으로" 움직이는 것이 숙인 것인지는
 * 표본만 보고 알 수 없다(옆으로 기울인 것과 구별이 안 된다). 그래서 한 번 숙여 보게 해서 그때 움직인 쪽(down)을 배운다
 * (airpods_nod_learn. 설정 화면이 시킨다). 그 뒤로는 그 쪽으로 움직인 만큼만 센다.
 *
 * rest는 고개가 멈춰 있으면 그때의 방향으로 다시 잡는다(자세를 고쳐 앉아도 따라간다): 지금의 기준에서 조금(8도 안쪽)
 * 기운 자세는 1.5초, 더 기운 자세는 4초를 멈춰 있어야 한다. 숙이고 있는 동안에는 기준이 따라오지 않게 하려는 것이다.
 * 에어팟을 빼서 내려놓으면 rest가 배울 때와 딴판이 되므로 그동안은 재지 않고, 다시 꽂으면 이어서 잰다 */
typedef struct {
    double rest[3];                  /* 똑바로 볼 때의 중력 방향(단위 벡터) */
    double down[3];                  /* 고개를 숙이면 중력 방향이 움직이는 쪽(단위 벡터) */
    double learned[3];               /* down을 배웠을 때의 rest */
    double dir[3], lean;             /* 마지막 표본: rest에서 기운 쪽(단위 벡터)과 기운 각도(도, 0 이상) */
    int have_rest, have_down;
    double still_s;                  /* 고개가 멈춰 있은 시간(초) */
    uint64_t last_ns;
} airpods_nod_t;

/* 표본 하나를 넣고 숙인 각도(도)를 돌려준다: 숙이면 양수, 들면 음수. 잴 수 없으면(airpods_nod_ok가 0) 0.
 * 그때도 n->lean(어느 쪽으로든 기운 각도)은 채운다. 처음에는 전부 0으로 채워 둔다 */
double airpods_nod(airpods_nod_t *n, const airpods_sample_t *s);

/* 똑바로 볼 때의 방향이 잡혔는가(그래야 배울 수 있다) */
int airpods_nod_ready(const airpods_nod_t *n);

/* 숙이는 쪽을 배웠고 지금 잴 수 있는가 */
int airpods_nod_ok(const airpods_nod_t *n);

/* 지금 기운 쪽이 숙인 쪽이라고 배운다(충분히 기울었을 때 부른다) */
void airpods_nod_learn(airpods_nod_t *n);

#endif
