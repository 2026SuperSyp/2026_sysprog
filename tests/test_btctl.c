/* bluetoothctl 다루기(ui/btctl.c): 블루투스 없이 볼 수 있는 것만 본다.
 *   출력 읽기: 어댑터가 있는지와 켜졌는지, 찾기에서 보인 에어팟, 짝짓기의 결과를 맞게 읽어 내는가.
 *              색 코드와 프롬프트가 섞여 있어도, 줄이 중간에서 잘려 와도 같은가.
 *   프로세스:  자식을 띄워 명령을 보내고 출력을 받는가, 없는 프로그램이면 끝난 값 127로 알 수 있는가.
 * 출력의 글자열은 실제 bluetoothctl 5.72(Ubuntu 24.04)가 찍은 것을 옮겨 적었다 */
#include "ui/btctl.h"
#include "t.h"

#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void feed(btctl_t *b, const char *s) { btctl_feed(b, s, strlen(s)); }

static void test_adapter(void)
{
    btctl_t b;
    btctl_init(&b);
    T_EQ_INT(b.adapter, -1);
    T_EQ_INT(b.powered, -1);
    feed(&b, "No default controller available\n");
    T_EQ_INT(b.adapter, 0);

    /* 블루투스 데몬이 꺼져 있으면 붙기를 기다린다고만 하고 아무 답도 없다. 데몬이 뜨면 어댑터를 알려 온다 */
    T_EQ_INT(b.waiting, 0);
    feed(&b, "Waiting to connect to bluetoothd...\n");
    T_EQ_INT(b.waiting, 1);
    feed(&b, "[NEW] Controller EC:4C:8C:32:26:24 HENRY [default]\n");
    T_EQ_INT(b.waiting, 0);
    btctl_init(&b);

    /* 어댑터가 생기면 스스로 알린다. 프롬프트와 색 코드가 앞에 붙는다 */
    feed(&b, "\033[0;94m[bluetooth]\033[0m# [\033[0;92mNEW\033[0m] Controller EC:4C:8C:32:26:24 HENRY [default]\n");
    T_EQ_INT(b.adapter, 1);
    feed(&b, "Controller EC:4C:8C:32:26:24 (public)\n\tName: HENRY\n\tPowered: no\n\tDiscoverable: no\n");
    T_EQ_INT(b.powered, 0);
    feed(&b, "[\033[0;93mCHG\033[0m] Controller EC:4C:8C:32:26:24 Powered: yes\n");
    T_EQ_INT(b.powered, 1);
    feed(&b, "[\033[0;91mDEL\033[0m] Controller EC:4C:8C:32:26:24 HENRY [default]\n");
    T_EQ_INT(b.adapter, 0);
    T_EQ_INT(b.powered, -1);
}

static void test_devices(void)
{
    btctl_t b;
    btctl_init(&b);
    /* 리눅스가 전부터 알던 기기: 목록에는 오르지만 지금 보이는 것은 아니다. 에어팟이 아닌 것은 버린다 */
    feed(&b, "Device 00:C5:85:65:E1:EF AirPods Pro - Find My\nDevice D3:36:1F:39:EC:12 MX Anywhere 3S\n");
    T_EQ_INT(b.n_dev, 1);
    T_CHECK(strcmp(b.dev[0].addr, "00:C5:85:65:E1:EF") == 0);
    T_CHECK(strcmp(b.dev[0].name, "AirPods Pro - Find My") == 0);
    T_EQ_INT(b.dev[0].seen, 0);
    T_CHECK(btctl_seen(&b) == NULL);

    /* 찾기를 켠 뒤에 세기가 잡히면 지금 보이는 것이다 */
    feed(&b, "Discovery started\n[CHG] Controller EC:4C:8C:32:26:24 Discovering: yes\n");
    feed(&b, "[CHG] Device 00:C5:85:65:E1:EF RSSI: 0xffffffc4 (-60)\n");
    T_EQ_INT(b.dev[0].seen, 1);
    T_CHECK(btctl_seen(&b) == &b.dev[0]);
    feed(&b, "[CHG] Device 00:C5:85:65:E1:EF RSSI is nil\n");           /* 찾기가 끝나 세기가 지워진 것은 본 것이 아니다 */
    T_EQ_INT(b.n_dev, 1);

    /* 처음 보는 기기. 이름이 주소로만 왔다가 나중에 오기도 한다 */
    feed(&b, "[NEW] Device 11:22:33:44:55:66 11-22-33-44-55-66\n");
    T_EQ_INT(b.n_dev, 1);
    feed(&b, "[CHG] Device 11:22:33:44:55:66 Name: 서진석의 AirPods Pro\n");
    T_EQ_INT(b.n_dev, 2);
    T_CHECK(strcmp(b.dev[1].name, "서진석의 AirPods Pro") == 0);
    T_EQ_INT(b.dev[1].seen, 1);
    feed(&b, "[NEW] Device AA:BB:CC:DD:EE:FF airpods max\n");            /* 대소문자를 가리지 않는다 */
    T_EQ_INT(b.n_dev, 3);
    T_EQ_INT(b.dev[2].seen, 1);

    /* 지워진 기기는 목록에서 빠진다. 기기 정보의 첫 줄("Device 주소 (public)")은 이름이 아니다 */
    feed(&b, "[DEL] Device 11:22:33:44:55:66 서진석의 AirPods Pro\n");
    T_EQ_INT(b.n_dev, 2);
    T_CHECK(strcmp(b.dev[1].addr, "AA:BB:CC:DD:EE:FF") == 0);
    feed(&b, "Device 77:77:77:77:77:77 (public)\n");
    T_EQ_INT(b.n_dev, 2);

    /* 찾기를 켜기 전에 처음 줄줄이 나오는 [NEW]는 전부터 알던 기기다 */
    btctl_t c;
    btctl_init(&c);
    feed(&c, "[NEW] Device 00:C5:85:65:E1:EF AirPods Pro\n");
    T_EQ_INT(c.n_dev, 1);
    T_EQ_INT(c.dev[0].seen, 0);
}

static void test_pair(void)
{
    btctl_t b;
    btctl_init(&b);
    T_EQ_INT(b.pair, 0);
    /* 실제 순서: 속성이 바뀌는 줄들 뒤에 결과 한 줄. 프롬프트가 기기 이름으로 바뀌어 앞에 붙는다 */
    feed(&b, "Attempting to pair with 00:C5:85:65:E1:EF\n[CHG] Device 00:C5:85:65:E1:EF Connected: yes\n");
    T_EQ_INT(b.pair, 0);
    feed(&b, "\033[0;94m[AirPods Pro - Find My]\033[0m# [CHG] Device 00:C5:85:65:E1:EF Paired: yes\nPairing successful\n");
    T_EQ_INT(b.pair, 1);

    btctl_init(&b);
    feed(&b, "[AirPods Pro - Find My]# Failed to pair: org.bluez.Error.AuthenticationFailed\n");
    T_EQ_INT(b.pair, -1);
    T_CHECK(strcmp(b.pair_why, "AuthenticationFailed") == 0);

    btctl_init(&b);                                                      /* 이미 짝지어 있으면 된 것으로 친다 */
    feed(&b, "Failed to pair: org.bluez.Error.AlreadyExists\n");
    T_EQ_INT(b.pair, 1);

    btctl_init(&b);
    feed(&b, "Device 00:C5:85:65:E1:EF not available\n");
    T_EQ_INT(b.pair, -1);
    T_EQ_INT(b.n_dev, 0);

    /* 묻는 말(yes/no)이 오면 알린다. 답은 부르는 쪽이 한다 */
    btctl_init(&b);
    T_EQ_INT(b.ask, 0);
    feed(&b, "[agent] Accept pairing (yes/no): ");
    T_EQ_INT(b.ask, 1);

    btctl_init(&b);
    T_EQ_INT(b.bad_arg, 0);
    feed(&b, "Invalid argument bredr\n");
    T_EQ_INT(b.bad_arg, 1);
}

/* 줄이 어디에서 잘려 와도 한 번에 온 것과 같다 */
static void test_split(void)
{
    static const char all[] = "\033[0;94m[bluetooth]\033[0m# Controller EC:4C:8C:32:26:24 (public)\n\tPowered: yes\n"
                              "Discovery started\n[\033[0;92mNEW\033[0m] Device 00:C5:85:65:E1:EF AirPods Pro\r\n"
                              "Pairing successful\n";
    for (size_t cut = 1; cut < sizeof all - 1; cut++) {
        btctl_t b;
        btctl_init(&b);
        btctl_feed(&b, all, cut);
        btctl_feed(&b, all + cut, sizeof all - 1 - cut);
        if (b.adapter != 1 || b.powered != 1 || b.n_dev != 1 || !b.dev[0].seen || b.pair != 1 ||
            strcmp(b.dev[0].name, "AirPods Pro") != 0) {
            T_EQ_INT(cut, -1);
            break;
        }
    }
    /* 아주 긴 줄이 와도 넘치지 않고 그 뒤의 줄을 읽는다 */
    btctl_t b;
    btctl_init(&b);
    for (int i = 0; i < 100; i++) feed(&b, "UUID: 0000110b-0000-1000-8000-00805f9b34fb ");
    feed(&b, "\nNo default controller available\n");
    T_EQ_INT(b.adapter, 0);
}

/* 출력이 올 때까지 기다리며 읽는다. 자식이 끝났으면 -1 */
static int read_until(btctl_t *b, int *flag, int want, int ms)
{
    for (int waited = 0; waited < ms; waited += 10) {
        struct pollfd pf = { b->out_fd, POLLIN, 0 };
        poll(&pf, 1, 10);
        if (btctl_read(b) < 0) return -1;
        if (*flag == want) return 1;
    }
    return 0;
}

static void test_spawn(void)
{
    btctl_t b;
    setenv("FAKE_BT_MODE", "ok", 1);
    unsetenv("FAKE_BT_LOG");
    T_EQ_INT(btctl_spawn(&b, FAKE_DIR "/fake_bluetoothctl"), 0);
    T_CHECK(b.pid > 0);
    T_EQ_INT(btctl_send(&b, "show"), 0);
    T_EQ_INT(read_until(&b, &b.powered, 1, 3000), 1);
    T_EQ_INT(b.adapter, 1);
    T_EQ_INT(btctl_send(&b, "scan bredr"), 0);
    T_EQ_INT(read_until(&b, &b.n_dev, 1, 3000), 1);
    T_CHECK(btctl_seen(&b) != NULL);
    btctl_close(&b);
    T_EQ_INT(b.pid, -1);
    T_EQ_INT(btctl_send(&b, "show"), -1);                                /* 닫은 뒤에는 보내지 못한다 */

    /* 없는 프로그램: 자식이 곧 끝나고, 끝난 값이 127이다 */
    T_EQ_INT(btctl_spawn(&b, "tests/no_such_program"), 0);
    T_EQ_INT(read_until(&b, &b.adapter, 1, 3000), -1);
    T_EQ_INT(btctl_close(&b), 127);
}

int main(void)
{
    signal(SIGPIPE, SIG_IGN);
    test_adapter();
    test_devices();
    test_pair();
    test_split();
    test_spawn();
    T_DONE();
}
