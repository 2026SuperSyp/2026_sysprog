/* 에어팟 설정의 순서(ui/pods_setup.c): 블루투스 없이, 가짜 bluetoothctl(tests/fake_bluetoothctl.c)과
 * 가짜 에어팟(socketpair의 반대쪽 끝)으로 본다.
 *   처음 연결: 어댑터 확인, 찾기, 짝짓기, 통로 열기, 센서 켜기를 순서대로 하고 표본을 받아 각도를 쌓는가
 *   기억:      표본이 온 뒤에야 주소를 파일에 적는가, 다음에는 bluetoothctl 없이 그 주소로 바로 접속하는가
 *   배율:      0.5 단위로 맞추고 한도에서 자르는가, 연결한 적이 없어 주소가 없어도 적어 두는가
 *   안 될 때:  bluetoothctl이 없음, 어댑터가 없음, 짝짓기 실패, 통로 열기 실패, 도중에 끊김을 알아보고 다시 찾는가
 * 시간은 실제로 흐른다(가짜 bluetoothctl이 프로세스라서). 한 장면이 길어도 1~2초다 */
#include "ui/pods_setup.h"
#include "ui/ui_internal.h"
#include "t.h"

#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define POD "11:22:33:44:55:66"

static char save_path[64], log_path[64];
static int peer = -1;                    /* 가짜 에어팟 쪽 끝 */
static int opens;                        /* 통로를 열어 달라고 한 횟수 */
static char opened[BTCTL_ADDR];          /* 마지막으로 열어 달라고 한 주소 */

static int64_t now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static int open_ok(const char *addr, char *err, size_t cap)
{
    int sv[2];
    (void)err; (void)cap;
    opens++;
    snprintf(opened, sizeof opened, "%s", addr);
    if (socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK, 0, sv) != 0) return -1;
    if (peer >= 0) close(peer);
    peer = sv[1];
    return sv[0];
}

static int open_fail(const char *addr, char *err, size_t cap)
{
    opens++;
    snprintf(opened, sizeof opened, "%s", addr);
    snprintf(err, cap, "닿지 않음");
    return -1;
}

/* 장면마다 새로: 적어 둔 파일과 명령 기록을 지우고 가짜 bluetoothctl의 행동을 정한다 */
static pods_hooks_t scene(const char *mode, int (*open_begin)(const char *, char *, size_t))
{
    unlink(save_path);
    unlink(log_path);
    setenv("FAKE_BT_MODE", mode, 1);
    setenv("FAKE_BT_LOG", log_path, 1);
    opens = 0;
    opened[0] = '\0';
    return (pods_hooks_t){ .bluetoothctl = FAKE_DIR "/fake_bluetoothctl", .save_path = save_path, .open_begin = open_begin };
}

/* 그 단계가 될 때까지 걸음을 밟는다. 되면 1 */
static int run_to(pods_setup_t *p, pods_stage_t want, int ms)
{
    for (int64_t end = now_ms() + ms; now_ms() < end;) {
        pods_setup_tick(p, now_ms());
        if (p->stage == want) return 1;
        usleep(5000);
    }
    return 0;
}

static void run_for(pods_setup_t *p, int ms)
{
    for (int64_t end = now_ms() + ms; now_ms() < end; usleep(5000)) pods_setup_tick(p, now_ms());
}

/* 파일의 내용을 읽는다(없으면 "") */
static const char *slurp(const char *path)
{
    static char buf[4096];
    buf[0] = '\0';
    FILE *f = fopen(path, "r");
    if (f) {
        size_t n = fread(buf, 1, sizeof buf - 1, f);
        buf[n] = '\0';
        fclose(f);
    }
    return buf;
}

static int logged(const char *cmd) { return strstr(slurp(log_path), cmd) != NULL; }

/* 명령 기록에 a가 나오고 그 뒤에 b가 나오는가. 기록은 가짜 bluetoothctl이 명령을 읽은 뒤에 적으므로 1초까지 기다려 본다 */
static int in_order(const char *a, const char *b)
{
    for (int64_t end = now_ms() + 1000;; usleep(10000)) {
        const char *s = slurp(log_path), *pa = strstr(s, a);
        if (pa && strstr(pa + strlen(a), b) != NULL) return 1;
        if (now_ms() >= end) return 0;
    }
}

static void put16(uint8_t *p, int v) { p[0] = (uint8_t)v; p[1] = (uint8_t)((unsigned)v >> 8); }

static double grav_y, grav_z = -1000;    /* 가짜 에어팟의 중력 방향. 고개를 숙이면 y쪽으로 기운다고 하자 */
static int nodding;                      /* 고개가 위아래로 움직이는 중이다(회전 빠르기의 x가 0이 아니다) */

/* 가짜 에어팟이 오른쪽으로 초당 deg도로 sec초 동안 도는 표본을 보낸다(0.02초 간격) */
static void spin(uint64_t *t_ns, double deg, double sec)
{
    static const uint8_t head[] = { 0x04, 0x00, 0x04, 0x00, 0x17, 0x00, 0x00, 0x00, 0x10, 0x00 };
    for (int k = 0; k < (int)(sec / 0.02 + 0.5); k++) {
        uint8_t p[96];
        size_t n = sizeof head;
        memcpy(p, head, n);
        n += 2;
        static const uint8_t mid[] = { 0x08, 0x0f, 0x10, 0x01, 0x3a, 0x3e, 0x08, 0x0e, 0x1a, 0x3a };
        memcpy(p + n, mid, sizeof mid);
        n += sizeof mid;
        uint8_t *b = p + n;
        memset(b, 0, 58);
        b[0] = 0x01;
        *t_ns += 20000000ULL;
        for (int i = 0; i < 8; i++) b[1 + i] = (uint8_t)(*t_ns >> (8 * i));
        put16(b + 26, nodding ? 400 : 0);                /* 회전 빠르기의 x: 끄덕이는 중 */
        put16(b + 26 + 4, (int)(-deg / 0.122));          /* 회전 빠르기의 z. 중력이 -z(아래)라서 오른쪽이 음수다 */
        put16(b + 44 + 2, (int)grav_y);                  /* 중력의 y, z */
        put16(b + 44 + 4, (int)grav_z);
        n += 58;
        p[10] = (uint8_t)(n - 12);
        p[11] = 0;
        T_EQ_INT(send(peer, p, n, MSG_NOSIGNAL), (long)n);
    }
}

/* 가짜 에어팟이 받은 패킷의 수(있는 대로 읽어 버린다) */
static int drain_peer(void)
{
    uint8_t got[64];
    int n = 0;
    while (recv(peer, got, sizeof got, MSG_DONTWAIT) > 0) n++;
    return n;
}

/* 처음 연결: 화면을 열면 끝까지 스스로 간다 */
static void test_first_time(void)
{
    pods_hooks_t h = scene("ok", open_ok);
    pods_setup_t p;
    pods_view_t v;
    pods_setup_init(&p, &h);
    T_EQ_INT(p.stage, PODS_IDLE);
    T_CHECK(p.saved[0] == '\0');
    pods_setup_tick(&p, now_ms());                       /* 화면을 열기 전에는 아무것도 하지 않는다 */
    T_EQ_INT(p.stage, PODS_IDLE);
    T_EQ_INT(p.bt_on, 0);

    pods_setup_show(&p, now_ms());
    T_EQ_INT(p.stage, PODS_CHECK);
    pods_setup_view(&p, now_ms(), &v);
    T_EQ_INT(v.mark[0], PODS_MARK_DOING);
    T_EQ_INT(v.mark[1], PODS_MARK_TODO);

    T_EQ_INT(run_to(&p, PODS_SCAN, 3000), 1);
    pods_setup_view(&p, now_ms(), &v);
    T_EQ_INT(v.mark[0], PODS_MARK_DONE);
    T_EQ_INT(v.mark[1], PODS_MARK_DOING);
    T_CHECK(v.say[0][0] != '\0');                        /* 케이스의 버튼을 누르라는 안내 */

    T_EQ_INT(run_to(&p, PODS_LIVE, 5000), 1);
    T_CHECK(strcmp(p.addr, POD) == 0);
    T_CHECK(strcmp(p.name, "AirPods Pro") == 0);
    T_CHECK(strcmp(opened, POD) == 0);
    T_EQ_INT(opens, 1);
    T_CHECK(in_order("agent NoInputNoOutput", "pair " POD));     /* 대리인을 등록한 뒤에 짝짓는다 */
    T_CHECK(in_order("scan bredr", "scan off"));                 /* 찾기를 끄고 */
    T_CHECK(in_order("scan off", "pair " POD));                  /* 짝짓고 */
    T_CHECK(in_order("pair " POD, "trust " POD));                /* 믿는 기기로 둔다 */
    T_EQ_INT(drain_peer(), AIRPODS_START_STEPS);                 /* 센서를 켜는 패킷 다섯 */

    /* 표본이 오기 전에는 적어 두지 않는다(값이 안 오는 에어팟을 기억하면 다음에도 헛돈다) */
    T_CHECK(slurp(save_path)[0] == '\0');
    pods_setup_view(&p, now_ms(), &v);
    T_EQ_INT(v.mark[3], PODS_MARK_DOING);
    T_EQ_INT(v.fresh, 0);

    uint64_t t = 1000;
    spin(&t, 0.0, 0.02);
    spin(&t, 90.0, 1.0);                                 /* 오른쪽으로 90도 */
    run_for(&p, 50);
    pods_setup_view(&p, now_ms(), &v);
    T_CHECK(v.turned > 88.0 && v.turned < 92.0);
    T_EQ_INT(v.fresh, 1);
    T_CHECK(v.gain == PODS_GAIN_DEFAULT);
    T_CHECK(strcmp(slurp(save_path), POD " 3.0 AirPods Pro\n") == 0);      /* 주소, 배율, 이름 */

    /* 배율은 좌우 키로 바꾸고 바로 적어 둔다. 한도를 넘지 않는다 */
    T_EQ_INT(pods_setup_key(&p, IN_K_RIGHT, now_ms()), 0);
    T_CHECK(p.gain == 3.5);
    T_CHECK(strncmp(slurp(save_path), POD " 3.5", 21) == 0);
    for (int i = 0; i < 40; i++) pods_setup_key(&p, IN_K_LEFT, now_ms());
    T_CHECK(p.gain == PODS_GAIN_MIN);
    for (int i = 0; i < 40; i++) pods_setup_key(&p, IN_K_RIGHT, now_ms());
    T_CHECK(p.gain == PODS_GAIN_MAX);

    /* 끄덕임 맞추기: 똑바로 보고 멈춰 있으면 기준이 잡히고, 그 뒤 처음 숙인 쪽을 배운다 */
    pods_setup_view(&p, now_ms(), &v);
    T_EQ_INT(v.nod, PODS_NOD_WAIT);                      /* 방금까지 돌고 있었다 */
    T_EQ_INT(v.keys, HEADKEY_D);                         /* 오른쪽으로 90도 돌린 채다 */
    spin(&t, -90.0, 1.0);                                /* 정면으로 돌아와서 */
    spin(&t, 0.0, 2.0);                                  /* 가만히 */
    run_for(&p, 50);
    pods_setup_view(&p, now_ms(), &v);
    T_EQ_INT(v.nod, PODS_NOD_ASK);
    T_CHECK(strstr(v.say[2], "숙였다") != NULL);
    T_CHECK(strstr(slurp(save_path), "nod") == NULL);
    grav_y = 342; grav_z = -940; nodding = 1;            /* 20도 숙인다 */
    spin(&t, 0.0, 0.2);
    run_for(&p, 50);
    pods_setup_view(&p, now_ms(), &v);
    T_EQ_INT(v.nod, PODS_NOD_OK);
    T_CHECK(v.pitch > 18.0 && v.pitch < 22.0);
    T_EQ_INT(v.keys, HEADKEY_S);                         /* 미니게임에서는 S가 눌린다 */
    T_CHECK(strstr(slurp(save_path), "\nnod 0.0000 0.0000 -1.0000 0.0000 1.0000 0.0000\n") != NULL);    /* 배운 것도 적어 둔다 */
    grav_y = -259; grav_z = -966;                        /* 15도 든다 */
    spin(&t, 0.0, 0.1);
    run_for(&p, 50);
    pods_setup_view(&p, now_ms(), &v);
    T_CHECK(v.pitch < -13.0 && v.pitch > -17.0);
    T_EQ_INT(v.keys, HEADKEY_W);
    grav_y = 0; grav_z = -1000;
    spin(&t, 60.0, 0.5);                                 /* 똑바로 든 채 오른쪽으로 30도 */
    run_for(&p, 50);
    pods_setup_view(&p, now_ms(), &v);
    T_EQ_INT(v.keys, HEADKEY_D);
    /* N: 다시 배운다 */
    T_EQ_INT(pods_setup_key(&p, 'n', now_ms()), 0);
    pods_setup_view(&p, now_ms(), &v);
    T_EQ_INT(v.nod, PODS_NOD_ASK);
    T_CHECK(strstr(slurp(save_path), "nod") == NULL);
    nodding = 0;

    /* ENTER로 닫는다. 닫아도 연결은 그대로이고 bluetoothctl만 끝난다 */
    T_EQ_INT(pods_setup_key(&p, '\r', now_ms()), 1);
    pods_setup_hide(&p);
    T_EQ_INT(p.stage, PODS_LIVE);
    T_EQ_INT(p.bt_on, 0);
    T_EQ_INT(p.bt.pid, -1);

    /* 게임에 넘기면 그 뒤로는 손대지 않는다 */
    int fd = pods_setup_take(&p);
    T_CHECK(fd >= 0);
    T_EQ_INT(p.stage, PODS_IDLE);
    T_EQ_INT(pods_setup_take(&p), -1);
    pods_setup_end(&p);
    T_EQ_INT(drain_peer(), 0);                           /* 넘긴 통로에는 끄는 패킷을 보내지 않는다 */
    close(fd);
}

/* 다음 실행: 적어 둔 주소로 조용히 접속한다. bluetoothctl은 띄우지 않는다 */
static void test_remembered(void)
{
    pods_hooks_t h = scene("ok", open_ok);
    FILE *f = fopen(save_path, "w");
    fprintf(f, POD " 2.5 서진석의 AirPods Pro\nnod 0 0 -1 0 1 0\n");
    fclose(f);
    h.bluetoothctl = "tests/no_such_program";
    pods_setup_t p;
    pods_setup_init(&p, &h);
    T_CHECK(strcmp(p.saved, POD) == 0);
    T_CHECK(p.gain == 2.5);
    pods_setup_auto(&p, NULL, now_ms());
    T_EQ_INT(p.stage, PODS_CONNECT);
    T_CHECK(strcmp(p.name, "서진석의 AirPods Pro") == 0);         /* bluetoothctl 없이도 이름을 보여 준다 */
    T_EQ_INT(p.nod.have_down, 1);                                /* 배워 둔 끄덕임도 읽었다 */
    T_CHECK(p.nod.down[1] == 1.0 && p.nod.learned[2] == -1.0);
    T_EQ_INT(run_to(&p, PODS_LIVE, 3000), 1);
    T_CHECK(strcmp(opened, POD) == 0);
    T_EQ_INT(p.bt_on, 0);
    T_CHECK(slurp(log_path)[0] == '\0');                 /* 아무 명령도 보내지 않았다 */

    /* 도중에 끊기면(케이스에 넣음) 알아보고 통로를 닫는다. 화면이 닫혀 있으면 다시 찾지는 않는다 */
    close(peer);
    peer = -1;
    T_EQ_INT(run_to(&p, PODS_IDLE, 2000), 1);
    T_EQ_INT(p.fd, -1);
    T_CHECK(p.note[0] != '\0');
    pods_setup_end(&p);

    /* 옵션으로 준 주소가 적어 둔 것보다 먼저다 */
    pods_setup_init(&p, &h);
    pods_setup_auto(&p, "AA:BB:CC:DD:EE:FF", now_ms());
    T_CHECK(strcmp(opened, "AA:BB:CC:DD:EE:FF") == 0);
    pods_setup_end(&p);

    /* 잘못 적힌 파일은 없는 것으로 친다 */
    f = fopen(save_path, "w");
    fprintf(f, "에어팟 99\n");
    fclose(f);
    pods_setup_init(&p, &h);
    T_CHECK(p.saved[0] == '\0');
    T_CHECK(p.gain == PODS_GAIN_DEFAULT);
    pods_setup_auto(&p, NULL, now_ms());
    T_EQ_INT(p.stage, PODS_IDLE);
    pods_setup_end(&p);
}

/* 배율만 바꾸기(pods_setup_set_gain: 에어팟 화면의 좌우 키와 설정 화면이 같이 쓴다). 0.5 단위로 맞추고 한도에서 자른다.
 * 에어팟을 한 번도 연결하지 않아 적을 주소가 없어도 배율은 남긴다: 주소 자리에 "-"를 적는다. 그 줄은 주소로 읽지 않으며,
 * 나중에 에어팟이 연결되면 주소가 그 자리에 들어가고 배율은 그대로다 */
static void test_gain_alone(void)
{
    pods_hooks_t h = scene("ok", open_ok);
    h.bluetoothctl = "tests/no_such_program";
    pods_setup_t p;
    pods_setup_init(&p, &h);
    pods_setup_set_gain(&p, 4.2);
    T_CHECK(p.gain == 4.0);
    pods_setup_set_gain(&p, 4.3);
    T_CHECK(p.gain == 4.5);
    T_CHECK(strcmp(slurp(save_path), "- 4.5 \n") == 0);
    pods_setup_set_gain(&p, 100.0);
    T_CHECK(p.gain == PODS_GAIN_MAX);
    pods_setup_set_gain(&p, -3.0);
    T_CHECK(p.gain == PODS_GAIN_MIN);
    pods_setup_set_gain(&p, 4.5);

    /* 다시 켜면 배율만 읽고 주소는 없다. 조용히 다시 접속할 것도 없다 */
    pods_setup_init(&p, &h);
    T_CHECK(p.gain == 4.5);
    T_CHECK(p.saved[0] == '\0');
    pods_setup_auto(&p, NULL, now_ms());
    T_EQ_INT(p.stage, PODS_IDLE);
    T_EQ_INT(opens, 0);

    /* 처음 연결되면 주소가 들어가고 배율은 그대로다 */
    pods_setup_auto(&p, POD, now_ms());
    T_EQ_INT(run_to(&p, PODS_LIVE, 3000), 1);
    uint64_t t = 1000;
    spin(&t, 0.0, 0.04);
    run_for(&p, 50);
    T_CHECK(strcmp(slurp(save_path), POD " 4.5 에어팟\n") == 0);
    pods_setup_end(&p);
    pods_setup_init(&p, &h);
    T_CHECK(strcmp(p.saved, POD) == 0);
    T_CHECK(p.gain == 4.5);
    pods_setup_end(&p);

    /* 범위 밖의 배율이 적힌 줄은 배율을 읽지 않는다 */
    FILE *f = fopen(save_path, "w");
    fprintf(f, "- 99.0 \n");
    fclose(f);
    pods_setup_init(&p, &h);
    T_CHECK(p.gain == PODS_GAIN_DEFAULT);
    pods_setup_end(&p);
}

/* 조용한 접속이 안 되면 그냥 둔다. 화면을 열면 처음부터 찾는다 */
static void test_remembered_but_away(void)
{
    pods_hooks_t h = scene("ok", open_fail);
    FILE *f = fopen(save_path, "w");
    fprintf(f, POD " 3.0\n");
    fclose(f);
    pods_setup_t p;
    pods_setup_init(&p, &h);
    pods_setup_auto(&p, NULL, now_ms());
    T_EQ_INT(p.stage, PODS_IDLE);
    T_EQ_INT(opens, 1);
    T_EQ_INT(p.bt_on, 0);

    /* 방금 해 본 접속을 화면을 열자마자 또 하지는 않는다(안 닿는 에어팟은 몇 초씩 걸린다). 바로 찾기로 간다 */
    pods_setup_show(&p, now_ms());
    T_EQ_INT(run_to(&p, PODS_SCAN, 3000), 1);
    T_EQ_INT(opens, 1);
    pods_view_t v;
    pods_setup_view(&p, now_ms(), &v);
    T_EQ_INT(v.can_retry, 1);

    /* 찾아서 짝지었는데 통로가 안 열리면: 짝지은 것을 지우고(열쇠가 어긋났을 수 있다) 다시 찾는다 */
    run_for(&p, 1500);
    T_CHECK(opens >= 2);
    T_CHECK(in_order("pair " POD, "remove " POD));
    T_CHECK(p.stage == PODS_SCAN || p.stage == PODS_PAIR);
    T_CHECK(p.note[0] != '\0');
    pods_setup_hide(&p);
    T_EQ_INT(p.stage, PODS_IDLE);
    pods_setup_end(&p);
}

/* 리눅스가 이미 아는 에어팟(전에 bluetoothctl로 직접 짝지었다): 짝짓지 않고 바로 접속한다 */
static void test_known_to_linux(void)
{
    pods_hooks_t h = scene("known", open_ok);
    pods_setup_t p;
    pods_setup_init(&p, &h);
    pods_setup_show(&p, now_ms());
    T_EQ_INT(run_to(&p, PODS_LIVE, 4000), 1);
    T_CHECK(strcmp(opened, POD) == 0);
    T_CHECK(!logged("pair "));
    T_CHECK(!logged("scan "));

    /* R: 이 에어팟을 놓고 다른 에어팟을 찾는다. 놓은 것에 다시 붙지 않는다 */
    T_EQ_INT(drain_peer(), AIRPODS_START_STEPS);
    T_EQ_INT(pods_setup_key(&p, 'r', now_ms()), 0);
    T_CHECK(drain_peer() > 0);                           /* 센서를 끄는 패킷 */
    T_EQ_INT(run_to(&p, PODS_SCAN, 3000), 1);
    run_for(&p, 300);
    T_EQ_INT(p.stage, PODS_SCAN);
    T_EQ_INT(opens, 1);

    /* ENTER: 전에 쓰던 에어팟에 다시 접속해 본다 */
    T_EQ_INT(pods_setup_key(&p, '\r', now_ms()), 0);
    T_EQ_INT(run_to(&p, PODS_LIVE, 3000), 1);
    T_EQ_INT(opens, 2);
    T_EQ_INT(pods_setup_key(&p, 'q', now_ms()), 1);
    pods_setup_end(&p);
    T_EQ_INT(p.stage, PODS_IDLE);
    T_EQ_INT(p.bt_on, 0);
}

static void test_no_adapter(void)
{
    pods_hooks_t h = scene("noadapter", open_ok);
    pods_setup_t p;
    pods_view_t v;
    pods_setup_init(&p, &h);
    pods_setup_show(&p, now_ms());
    T_EQ_INT(run_to(&p, PODS_NO_ADAPTER, 3000), 1);
    pods_setup_view(&p, now_ms(), &v);
    T_EQ_INT(v.mark[0], PODS_MARK_BAD);
    T_CHECK(v.say[0][0] != '\0');
    T_CHECK(!logged("scan "));
    run_for(&p, 300);                                    /* 어댑터가 생기기를 기다린다(다시 물어본다) */
    T_EQ_INT(p.stage, PODS_NO_ADAPTER);
    T_EQ_INT(pods_setup_key(&p, 'q', now_ms()), 1);
    pods_setup_hide(&p);
    T_EQ_INT(p.stage, PODS_IDLE);
    pods_setup_end(&p);
}

/* 블루투스 데몬이 꺼져 있으면 bluetoothctl은 기다린다는 말만 한다. 어댑터가 있는지는 커널에 직접 물어 가른다 */
static void test_no_daemon(void)
{
    char dir[64], hci[80];
    snprintf(dir, sizeof dir, "/tmp/ssp_test_sysfs_%d", (int)getpid());
    snprintf(hci, sizeof hci, "%s/hci0", dir);
    mkdir(dir, 0700);
    rmdir(hci);

    pods_hooks_t h = scene("nodaemon", open_ok);
    h.sysfs = dir;
    pods_setup_t p;
    pods_view_t v;
    pods_setup_init(&p, &h);
    pods_setup_show(&p, now_ms());
    T_EQ_INT(run_to(&p, PODS_NO_ADAPTER, 3000), 1);      /* 어댑터가 없다(WSL에 넘기지 않았다) */
    pods_setup_view(&p, now_ms(), &v);
    T_EQ_INT(v.mark[0], PODS_MARK_BAD);

    mkdir(hci, 0700);                                    /* 어댑터가 생겼는데 데몬은 아직 꺼져 있다 */
    T_EQ_INT(run_to(&p, PODS_NO_DAEMON, 4000), 1);
    pods_setup_view(&p, now_ms(), &v);
    T_EQ_INT(v.mark[0], PODS_MARK_BAD);
    T_CHECK(strstr(v.say[1], "systemctl") != NULL);      /* 무엇을 쳐야 하는지 알려 준다 */
    pods_setup_end(&p);
    rmdir(hci);
    rmdir(dir);
}

static void test_no_tool(void)
{
    pods_hooks_t h = scene("ok", open_ok);
    h.bluetoothctl = "tests/no_such_program";
    pods_setup_t p;
    pods_view_t v;
    pods_setup_init(&p, &h);
    pods_setup_show(&p, now_ms());
    T_EQ_INT(run_to(&p, PODS_NO_TOOL, 3000), 1);
    T_EQ_INT(p.bt_on, 0);
    pods_setup_view(&p, now_ms(), &v);
    T_EQ_INT(v.mark[0], PODS_MARK_BAD);
    T_CHECK(strstr(v.say[1], "bluez") != NULL);          /* 무엇을 깔아야 하는지 알려 준다 */
    pods_setup_end(&p);
}

static void test_pair_fails(void)
{
    pods_hooks_t h = scene("pairfail", open_ok);
    pods_setup_t p;
    pods_setup_init(&p, &h);
    pods_setup_show(&p, now_ms());
    T_EQ_INT(run_to(&p, PODS_PAIR, 3000), 1);
    T_EQ_INT(run_to(&p, PODS_SCAN, 3000), 1);
    T_CHECK(p.note[0] != '\0');
    T_EQ_INT(opens, 0);                                  /* 짝짓지 못했으면 통로를 열어 보지 않는다 */
    T_CHECK(in_order("pair " POD, "remove " POD));
    pods_setup_end(&p);
}

/* ---- WSL: 어댑터가 없으면 윈도우에서 넘겨받는다(가짜 usbipd, powershell, wsl) ---- */
static char sys_dir[64], usb_state[64], wsl_log[64];

/* 어댑터의 상태를 state로 두고("Shared" 등) 커널에는 아직 없는 것으로 시작한다 */
static pods_hooks_t wsl_scene(const char *state, int (*open_begin)(const char *, char *, size_t))
{
    char hci[80];
    pods_hooks_t h = scene("handover", open_begin);
    snprintf(hci, sizeof hci, "%s/hci0", sys_dir);
    mkdir(sys_dir, 0700);
    rmdir(hci);
    unlink(wsl_log);
    FILE *f = fopen(usb_state, "w");
    fprintf(f, "%s\n", state);
    fclose(f);
    setenv("FAKE_SYSFS", sys_dir, 1);
    setenv("FAKE_USBIPD_STATE", usb_state, 1);
    setenv("FAKE_WSLBT_LOG", wsl_log, 1);
    setenv("FAKE_PS_MODE", "accept", 1);
    unsetenv("FAKE_USBIPD_ATTACH");
    unsetenv("FAKE_HANG");
    h.sysfs = sys_dir;
    h.handover = 1;
    h.wsl = (wslbt_hooks_t){ .usbipd = FAKE_DIR "/fake_usbipd", .powershell = FAKE_DIR "/fake_powershell", .wsl = FAKE_DIR "/fake_wsl",
                             .distro = "Test", .sysfs = sys_dir, .settle_ms = 50 };
    return h;
}

static int count_in(const char *path, const char *needle)
{
    int n = 0;
    for (const char *s = slurp(path); (s = strstr(s, needle)) != NULL; s += strlen(needle)) n++;
    return n;
}

static void test_handover(void)
{
    /* 화면을 열었는데 어댑터가 없다: 넘겨받으면 윈도우의 블루투스 소리가 끊기므로 먼저 안내하고 확인을 기다린다.
     * 확인하기 전에는 usbipd를 한 번도 부르지 않는다. ENTER로 확인하면 넘겨받고, 데몬을 켜고, 이어서 찾아 연결까지 간다 */
    pods_hooks_t h = wsl_scene("Shared", open_ok);
    pods_setup_t p;
    pods_view_t v;
    pods_setup_init(&p, &h);
    pods_setup_show(&p, now_ms());
    T_EQ_INT(run_to(&p, PODS_ASK, 3000), 1);
    run_for(&p, 300);
    T_EQ_INT(p.stage, PODS_ASK);
    T_CHECK(slurp(wsl_log)[0] == '\0');                     /* 확인 전: usbipd를 부르지 않았다 */
    pods_setup_view(&p, now_ms(), &v);
    T_CHECK(strstr(v.say[0], "블루투스 소리가 끊겨요") != NULL);
    T_CHECK(strstr(v.say[1], "스피커") != NULL);
    T_CHECK(strstr(v.say[2], "돌려줘요") != NULL);
    T_EQ_INT(pods_setup_key(&p, '\r', now_ms()), 0);
    T_EQ_INT(run_to(&p, PODS_HANDOVER, 3000), 1);
    pods_setup_view(&p, now_ms(), &v);
    T_EQ_INT(v.mark[0], PODS_MARK_DOING);
    T_CHECK(strstr(v.say[0], "넘겨받고") != NULL);
    T_EQ_INT(run_to(&p, PODS_LIVE, 8000), 1);
    T_EQ_INT(p.wsl.ours, 1);
    T_EQ_INT(count_in(wsl_log, "usbipd attach --wsl --busid 2-6"), 1);
    T_CHECK(strstr(slurp(wsl_log), "systemctl start bluetooth") != NULL);
    /* 화면을 닫고 게임으로 가도 어댑터는 그대로 둔다. 프로그램이 끝날 때 돌려준다 */
    pods_setup_hide(&p);
    int fd = pods_setup_take(&p);
    T_CHECK(fd >= 0);
    pods_setup_end(&p);
    T_EQ_INT(count_in(wsl_log, "usbipd detach"), 0);
    pods_setup_giveback(&p);
    T_EQ_INT(count_in(wsl_log, "usbipd detach --busid 2-6"), 1);
    T_EQ_INT(p.wsl.ours, 0);
    close(fd);

    /* 안내에서 취소하면(N, ESC, Q) 화면을 닫고 아무것도 건드리지 않는다 */
    static const int cancel[] = { 'n', 0x1b, 'q' };
    for (int k = 0; k < 3; k++) {
        h = wsl_scene("Shared", open_ok);
        pods_setup_init(&p, &h);
        pods_setup_show(&p, now_ms());
        T_EQ_INT(run_to(&p, PODS_ASK, 3000), 1);
        T_EQ_INT(pods_setup_key(&p, cancel[k], now_ms()), 1);
        pods_setup_hide(&p);
        run_for(&p, 300);
        T_EQ_INT(p.stage, PODS_IDLE);
        pods_setup_end(&p);
        pods_setup_giveback(&p);
        T_CHECK(slurp(wsl_log)[0] == '\0');                 /* list도 attach도 detach도 없다 */
    }

    /* 넘겨받지 못하면(이 컴퓨터에 블루투스가 없다) 까닭을 알리고 기다린다. 스스로 되풀이하지 않고, ENTER를 누르면 다시 해 본다
     * (한 번 확인했으면 다시 묻지 않는다) */
    h = wsl_scene("none", open_ok);
    pods_setup_init(&p, &h);
    pods_setup_show(&p, now_ms());
    T_EQ_INT(run_to(&p, PODS_ASK, 3000), 1);
    pods_setup_key(&p, '\r', now_ms());
    T_EQ_INT(run_to(&p, PODS_HANDOVER, 3000), 1);
    T_EQ_INT(run_to(&p, PODS_NO_ADAPTER, 5000), 1);
    pods_setup_view(&p, now_ms(), &v);
    T_EQ_INT(v.mark[0], PODS_MARK_BAD);
    T_CHECK(strstr(v.say[0], "블루투스 어댑터가 없어요") != NULL);
    run_for(&p, 400);
    T_EQ_INT(p.stage, PODS_NO_ADAPTER);
    T_EQ_INT(count_in(wsl_log, "usbipd list"), 1);
    T_EQ_INT(pods_setup_key(&p, '\r', now_ms()), 0);
    T_EQ_INT(run_to(&p, PODS_HANDOVER, 3000), 1);
    T_EQ_INT(run_to(&p, PODS_NO_ADAPTER, 5000), 1);
    T_EQ_INT(count_in(wsl_log, "usbipd list"), 2);
    pods_setup_end(&p);
    pods_setup_giveback(&p);
    T_EQ_INT(count_in(wsl_log, "usbipd detach"), 0);         /* 넘겨받은 적이 없으면 돌려줄 것도 없다 */

    /* 전에 연결한 에어팟이 있어도 게임을 켤 때 스스로 넘겨받지 않는다(헤드셋 소리가 끊긴다). 기다리는 상태만 알리고,
     * 사람이 에어팟 화면을 열어 안내를 보고 확인하면 넘겨받아 그 에어팟에 접속한다 */
    h = wsl_scene("Shared", open_ok);
    FILE *f = fopen(save_path, "w");
    fprintf(f, POD " 3.0 AirPods Pro\n");
    fclose(f);
    opens = 0;
    pods_setup_init(&p, &h);
    pods_setup_auto(&p, NULL, now_ms());
    T_EQ_INT(p.stage, PODS_IDLE);
    T_EQ_INT(pods_setup_waiting(&p), 1);
    run_for(&p, 500);
    T_EQ_INT(opens, 0);
    T_CHECK(slurp(wsl_log)[0] == '\0');                     /* usbipd를 한 번도 부르지 않았다 */
    pods_setup_end(&p);
    pods_setup_giveback(&p);
    T_CHECK(slurp(wsl_log)[0] == '\0');                     /* 넘겨받지 않았으면 돌려주지도 않는다 */
    pods_setup_show(&p, now_ms());
    T_EQ_INT(run_to(&p, PODS_ASK, 3000), 1);
    pods_setup_key(&p, '\r', now_ms());
    T_EQ_INT(run_to(&p, PODS_LIVE, 10000), 1);
    T_CHECK(strcmp(opened, POD) == 0);
    T_EQ_INT(pods_setup_waiting(&p), 0);
    pods_setup_end(&p);
    pods_setup_giveback(&p);
    T_EQ_INT(count_in(wsl_log, "usbipd detach --busid 2-6"), 1);

    /* 주소를 직접 준 것(--airpods=주소)은 사람이 고른 것이므로 묻지 않고 넘겨받아 조용히 접속한다. bluetoothctl은 띄우지 않는다 */
    h = wsl_scene("Shared", open_ok);
    unlink(log_path);
    pods_setup_init(&p, &h);
    pods_setup_auto(&p, POD, now_ms());
    T_EQ_INT(p.stage, PODS_HANDOVER);
    T_EQ_INT(run_to(&p, PODS_LIVE, 8000), 1);
    T_EQ_INT(p.bt_on, 0);
    T_CHECK(slurp(log_path)[0] == '\0');
    pods_setup_end(&p);
    pods_setup_giveback(&p);
    T_EQ_INT(count_in(wsl_log, "usbipd detach --busid 2-6"), 1);

    /* 어댑터가 이미 리눅스에 있으면 뺏을 것이 없으므로 적어 둔 에어팟에 묻지 않고 접속한다 */
    h = wsl_scene("Attached", open_ok);
    char hci0[80];
    snprintf(hci0, sizeof hci0, "%s/hci0", sys_dir);
    mkdir(hci0, 0700);
    f = fopen(save_path, "w");
    fprintf(f, POD " 3.0 AirPods Pro\n");
    fclose(f);
    pods_setup_init(&p, &h);
    pods_setup_auto(&p, NULL, now_ms());
    T_EQ_INT(p.stage, PODS_CONNECT);
    T_EQ_INT(pods_setup_waiting(&p), 0);
    pods_setup_end(&p);
    pods_setup_giveback(&p);
    T_CHECK(slurp(wsl_log)[0] == '\0');
    rmdir(hci0);

    /* 넘겨받는 도중(attach가 아직 끝나지 않았다)에 끝내도 돌려준다: attach는 윈도우 쪽에서 끝까지 갈 수 있다 */
    h = wsl_scene("Shared", open_ok);
    setenv("FAKE_HANG", "attach", 1);
    pods_setup_init(&p, &h);
    pods_setup_show(&p, now_ms());
    T_EQ_INT(run_to(&p, PODS_ASK, 3000), 1);
    pods_setup_key(&p, '\r', now_ms());
    for (int64_t until = now_ms() + 5000; p.wsl.step != WSLBT_ATTACH && now_ms() < until;) { pods_setup_tick(&p, now_ms()); usleep(10000); }
    T_EQ_INT(p.wsl.step, WSLBT_ATTACH);
    unsetenv("FAKE_HANG");
    pods_setup_end(&p);
    pods_setup_giveback(&p);
    T_EQ_INT(count_in(wsl_log, "usbipd detach --busid 2-6"), 1);

    /* 넘겨받기를 켜지 않았으면(WSL이 아니다) 전처럼 기다리기만 한다 */
    h = wsl_scene("Shared", open_ok);
    h.handover = 0;
    pods_setup_init(&p, &h);
    pods_setup_show(&p, now_ms());
    T_EQ_INT(run_to(&p, PODS_NO_ADAPTER, 3000), 1);
    run_for(&p, 300);
    T_EQ_INT(p.stage, PODS_NO_ADAPTER);
    T_CHECK(slurp(wsl_log)[0] == '\0');
    pods_setup_end(&p);

    char hci[80];
    snprintf(hci, sizeof hci, "%s/hci0", sys_dir);
    rmdir(hci);
    unlink(hci);
    rmdir(sys_dir);
    unlink(usb_state);
    unlink(wsl_log);
}

int main(void)
{
    signal(SIGPIPE, SIG_IGN);
    snprintf(save_path, sizeof save_path, "/tmp/ssp_test_pods_%d.txt", (int)getpid());
    snprintf(log_path, sizeof log_path, "/tmp/ssp_test_pods_%d.log", (int)getpid());
    snprintf(sys_dir, sizeof sys_dir, "/tmp/ssp_test_pods_sys_%d", (int)getpid());
    snprintf(usb_state, sizeof usb_state, "/tmp/ssp_test_pods_usb_%d.txt", (int)getpid());
    snprintf(wsl_log, sizeof wsl_log, "/tmp/ssp_test_pods_wsl_%d.log", (int)getpid());
    test_first_time();
    test_remembered();
    test_gain_alone();
    test_remembered_but_away();
    test_known_to_linux();
    test_no_adapter();
    test_no_daemon();
    test_no_tool();
    test_pair_fails();
    test_handover();
    unlink(save_path);
    unlink(log_path);
    if (peer >= 0) close(peer);
    T_DONE();
}
