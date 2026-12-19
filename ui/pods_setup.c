/* 에어팟 설정의 순서. 단계와 쓰는 법은 pods_setup.h.
 *
 * 실물(에어팟 프로 2, 리눅스 6.18의 블루투스, bluez 5.72)에서 겪어 여기에 넣은 것
 *   - 짝짓는 동안 bluetoothctl이 떠 있어야 열쇠가 저장된다(btctl.h). 그래서 찾기부터 통로가 열릴 때까지 띄워 둔다
 *   - 짝지은 뒤 통로가 안 열리면 리눅스에 남은 열쇠와 에어팟의 열쇠가 어긋난 것이다(인증 실패). 그때는 리눅스 쪽 기록을
 *     지우고(remove) 처음부터 다시 짝지어야 한다. 에어팟도 흰 불이 깜빡이는 상태로 다시 넣어야 한다
 *   - 에어팟은 귀에 꽂지 않아도, 케이스 안에서도 표본을 보낸다. 그래서 표본이 오는지로 연결이 됐는지를 안다 */
#include "ui/pods_setup.h"
#include "ui/ui_internal.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define ASK_MS         1500          /* 어댑터가 생겼는지 다시 묻는 간격 */
#define KNOWN_GAP_MS   15000         /* 전에 쓰던 에어팟에 닿지 않았으면 이만큼은 스스로 다시 해 보지 않는다(한 번에 몇 초 걸린다) */
#define PAIR_LEAD_MS   700           /* 찾기를 끄고 짝짓기를 걸기까지. 찾는 중에 걸면 실패하기 쉽다 */
#define PAIR_MAX_MS    30000
#define CONNECT_MAX_MS 10000
#define RETRY_MS       3000          /* 실패한 뒤 같은 에어팟을 다시 잡기까지. 안내를 읽고 버튼을 누를 틈 */
#define FRESH_MS       1000          /* 표본이 이 안에 왔으면 "값이 온다"고 본다 */
#define SAMPLE_US      20000         /* 표본 사이의 간격: 1초에 50번 */
#define LEARN_DEG      15.0          /* 끄덕임을 배울 때: 고개가 이만큼 기울면 그쪽을 숙인 쪽으로 삼는다 */

const char *const pods_step_name[PODS_STEPS] = { "블루투스", "에어팟 찾기", "연결", "고개 돌려 보기" };

static void begin_check(pods_setup_t *p, int64_t now);

/* ---- 적어 두기 ---------------------------------------------------------------------------- */
static int addr_ok(const char *s)
{
    if (strlen(s) != BTCTL_ADDR - 1) return 0;
    for (int i = 0; i < BTCTL_ADDR - 1; i++)
        if (i % 3 == 2 ? s[i] != ':' : !isxdigit((unsigned char)s[i])) return 0;
    return 1;
}

/* 파일의 첫 줄은 "주소 배율 이름"이고, 끄덕임을 배웠으면 둘째 줄에 "nod"와 숫자 여섯(배울 때 똑바로 보던 방향,
 * 숙이는 쪽)이 있다. 에어팟을 연결한 적이 없는데 배율만 바꿨으면 주소 자리에 NO_ADDR("-")가 있다(배율만 읽는다).
 * 틀리게 적혀 있으면 없는 것으로 친다 */
#define NO_ADDR "-"
static void load(pods_setup_t *p)
{
    char addr[32] = "", name[BTCTL_NAME] = "";
    double gain = 0.0, v[6];
    FILE *f = p->hooks.save_path ? fopen(p->hooks.save_path, "r") : NULL;
    if (!f) return;
    int known = fscanf(f, "%31s %lf %47[^\n]", addr, &gain, name) >= 1 && addr_ok(addr);
    if ((known || strcmp(addr, NO_ADDR) == 0) && gain >= PODS_GAIN_MIN && gain <= PODS_GAIN_MAX) p->gain = gain;
    if (known) {
        memcpy(p->saved, addr, sizeof p->saved);                 /* addr_ok가 길이를 봤다 */
        memcpy(p->saved_name, name, sizeof p->saved_name);
        if (fscanf(f, " nod %lf %lf %lf %lf %lf %lf", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]) == 6) {
            memcpy(p->nod.learned, v, sizeof p->nod.learned);
            memcpy(p->nod.down, v + 3, sizeof p->nod.down);
            p->nod.have_down = 1;                                /* 기준(rest)은 표본이 와야 잡힌다 */
        }
    }
    fclose(f);
}

static void save(const pods_setup_t *p)
{
    FILE *f = p->hooks.save_path ? fopen(p->hooks.save_path, "w") : NULL;
    if (!f) return;
    fprintf(f, "%s %.1f %s\n", p->saved[0] ? p->saved : NO_ADDR, p->gain, p->saved_name);
    if (p->nod.have_down)
        fprintf(f, "nod %.4f %.4f %.4f %.4f %.4f %.4f\n", p->nod.learned[0], p->nod.learned[1], p->nod.learned[2],
                p->nod.down[0], p->nod.down[1], p->nod.down[2]);
    fclose(f);
}

/* ---- 작은 일들 ---------------------------------------------------------------------------- */
static void say(pods_setup_t *p, const char *cmd)
{
    if (p->bt_on) btctl_send(&p->bt, cmd);
}

static void say_addr(pods_setup_t *p, const char *verb, const char *addr)
{
    char cmd[64];
    snprintf(cmd, sizeof cmd, "%s %s", verb, addr);
    say(p, cmd);
}

static void bt_stop(pods_setup_t *p)
{
    if (!p->bt_on) return;
    btctl_close(&p->bt);
    p->bt_on = 0;
}

/* 통로를 닫는다. stop이면 센서를 끄는 패킷을 먼저 보낸다 */
static void drop_fd(pods_setup_t *p, int stop)
{
    if (p->fd < 0) return;
    if (stop) airpods_stop(p->fd);
    close(p->fd);
    p->fd = -1;
}

/* 커널에 블루투스 어댑터(hci0 같은 것)가 하나라도 있는가 */
static int adapter_in_kernel(const pods_setup_t *p)
{
    DIR *d = opendir(p->hooks.sysfs ? p->hooks.sysfs : "/sys/class/bluetooth");
    int found = 0;
    if (!d) return 0;
    for (struct dirent *e; !found && (e = readdir(d)) != NULL;) found = strncmp(e->d_name, "hci", 3) == 0;
    closedir(d);
    return found;
}

/* 전에 쓰던 에어팟의 주소: 적어 둔 것, 없으면 리눅스가 알고 있는 것(지금 보이는 것은 새로 짝지을 것이라 뺀다). 없으면 NULL */
static const char *known(const pods_setup_t *p)
{
    if (p->saved[0]) return p->saved;
    for (int i = 0; i < p->bt.n_dev; i++)
        if (!p->bt.dev[i].seen) return p->bt.dev[i].addr;
    return NULL;
}

static void set_target(pods_setup_t *p, const char *addr)
{
    char a[BTCTL_ADDR];
    snprintf(a, sizeof a, "%s", addr);                           /* addr가 p->addr 자신일 수도 있다 */
    memcpy(p->addr, a, sizeof p->addr);
    snprintf(p->name, sizeof p->name, "%s", strcmp(a, p->saved) == 0 && p->saved_name[0] ? p->saved_name : "에어팟");
    for (int i = 0; i < p->bt.n_dev; i++)
        if (strcmp(p->bt.dev[i].addr, a) == 0) snprintf(p->name, sizeof p->name, "%s", p->bt.dev[i].name);
}

/* ---- 단계 사이를 옮기기 -------------------------------------------------------------------- */
/* 찾기를 켠다. hold까지는 보여도 잡지 않는다 */
static void start_scan(pods_setup_t *p, int64_t now, int64_t hold)
{
    p->stage = PODS_SCAN;
    p->at = now;
    p->next_at = hold;
    say(p, p->scan_plain ? "scan on" : "scan bredr");            /* 에어팟의 센서 통로는 보통의 블루투스(BR/EDR)다 */
}

/* WSL: 어댑터가 없거나 데몬이 꺼져 있다. 윈도우에서 넘겨받고 데몬을 켜 본다. 시작했으면(또는 확인을 묻기로 했으면) 1.
 * 어댑터가 리눅스에 없으면 넘겨받는 동안 윈도우의 블루투스가 꺼진다: 확인받지 않았으면 넘겨받지 않고, 화면이 열려 있으면
 * 안내(ASK)를 띄운다. 어댑터가 이미 리눅스에 있으면(데몬만 꺼져 있다) 뺏을 것이 없으므로 묻지 않는다 */
static int start_handover(pods_setup_t *p, int64_t now)
{
    if (!p->hooks.handover || p->wsl_tried) return 0;
    if (!p->consent && !adapter_in_kernel(p)) {
        if (!p->shown) return 0;
        p->stage = PODS_ASK;
        p->at = now;
        return 1;
    }
    p->wsl_tried = 1;
    p->waiting = 0;
    wslbt_begin(&p->wsl, now);
    p->stage = PODS_HANDOVER;
    p->at = now;
    return 1;
}

/* 통로를 열지 못했다(또는 열린 통로가 죽었다). 화면이 열려 있으면 다시 찾는다 */
static void connect_failed(pods_setup_t *p, int64_t now)
{
    drop_fd(p, 0);
    if (p->fresh) {
        say_addr(p, "remove", p->addr);
        btctl_forget(&p->bt, p->addr);
        snprintf(p->note, sizeof p->note, "연결 실패. 흰 불이 깜빡이게 다시 눌러요");
    } else if (p->shown) {
        snprintf(p->note, sizeof p->note, "전에 쓰던 에어팟에 닿지 않아요");
    }
    if (!p->shown) { p->stage = PODS_IDLE; return; }
    if (p->bt_on && p->bt.adapter == 1 && p->bt.powered == 1) start_scan(p, now, p->fresh ? now + RETRY_MS : now);
    else begin_check(p, now);
}

/* addr의 센서 통로를 열기 시작한다. fresh: 방금 짝지은 에어팟이다 */
static void start_connect(pods_setup_t *p, const char *addr, int fresh, int64_t now)
{
    char err[200];
    set_target(p, addr);
    p->fresh = fresh;
    if (!fresh) p->known_at = now;
    p->fd = (p->hooks.open_begin ? p->hooks.open_begin : airpods_open_begin)(p->addr, err, sizeof err);
    if (p->fd < 0) { connect_failed(p, now); return; }
    p->stage = PODS_CONNECT;
    p->at = now;
}

/* bluetoothctl을 띄우고(떠 있으면 그대로) 어댑터가 어떤지 묻는다 */
static void begin_check(pods_setup_t *p, int64_t now)
{
    if (!p->bt_on) {
        if (btctl_spawn(&p->bt, p->hooks.bluetoothctl) != 0) { p->stage = PODS_NO_TOOL; return; }
        p->bt_on = 1;
        p->scan_plain = 0;
        /* 짝짓기를 받아 줄 대리인. 에어팟은 번호를 보여 주지도 받지도 못하므로 묻지 않고 짝짓는 방식으로 둔다.
         * 그다음 알던 기기의 목록을 먼저 받고 어댑터를 묻는다: 답이 보낸 순서로 오므로, 어댑터의 답을 읽었을 때는
         * 목록을 다 읽은 뒤다 */
        say(p, "agent NoInputNoOutput");
        say(p, "default-agent");
        say(p, "devices");
    }
    say(p, "show");
    p->stage = PODS_CHECK;
    p->at = now;
    p->next_at = now + ASK_MS;
}

/* 어댑터가 켜져 있다. 전에 쓰던 에어팟이 있으면 그것부터 해 보고, 없거나 방금 해 봤으면 찾는다 */
static void after_check(pods_setup_t *p, int64_t now)
{
    const char *k = known(p);
    if (k && (p->known_at == 0 || now - p->known_at >= KNOWN_GAP_MS)) start_connect(p, k, 0, now);
    else start_scan(p, now, now);
}

/* 통로에 와 있는 패킷을 모두 읽어 고개가 돈 각도를 쌓는다 */
static void live_read(pods_setup_t *p, int64_t now)
{
    uint8_t pkt[AIRPODS_MTU];
    for (;;) {
        ssize_t n = recv(p->fd, pkt, sizeof pkt, 0);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0 && errno == EAGAIN) return;
        if (n <= 0) {                                            /* 끊겼다(케이스에 넣고 닫음, 멀어짐) */
            drop_fd(p, 0);
            snprintf(p->note, sizeof p->note, "에어팟과의 연결이 끊겼어요");
            p->known_at = now;                                   /* 곧바로 다시 붙어 보지는 않는다 */
            if (p->shown) begin_check(p, now);
            else p->stage = PODS_IDLE;
            return;
        }
        airpods_sample_t s;
        uint16_t out[HEADKEYS_MAX];
        if (!airpods_parse(pkt, (size_t)n, &s)) continue;
        double dt = p->yaw.have ? (double)(int64_t)(s.t_ns - p->yaw.last_ns) / 1e9 : 0.0, turn = airpods_yaw(&p->yaw, &s);
        p->turned += turn;
        p->pitch = airpods_nod(&p->nod, &s);
        p->sample_at = now;
        if (p->samples++ == 0) {                                 /* 값이 오는 것을 본 뒤에 기억한다 */
            memcpy(p->saved, p->addr, sizeof p->saved);
            memcpy(p->saved_name, p->name, sizeof p->saved_name);
            save(p);
        }
        /* 끄덕임 배우기: 기준이 잡힌 뒤 처음으로 크게 기울인 쪽이 숙인 쪽이다(화면이 숙여 보라고 하고 있다) */
        if (!p->nod.have_down && airpods_nod_ready(&p->nod) && p->nod.lean >= LEARN_DEG) {
            airpods_nod_learn(&p->nod);
            save(p);
        }
        headkeys_step(&p->keys, turn, p->pitch, dt > 0.0 && dt < 0.25 ? dt : 0.0, now, out);
    }
}

/* ---- 밖에서 부르는 것 ---------------------------------------------------------------------- */
void pods_setup_init(pods_setup_t *p, const pods_hooks_t *hooks)
{
    memset(p, 0, sizeof *p);
    if (hooks) p->hooks = *hooks;
    btctl_init(&p->bt);
    wslbt_init(&p->wsl, &p->hooks.wsl);
    p->fd = -1;
    p->gain = PODS_GAIN_DEFAULT;
    load(p);
}

void pods_setup_auto(pods_setup_t *p, const char *addr, int64_t now)
{
    if (p->stage != PODS_IDLE) return;
    if (addr) p->consent = 1;                                    /* --airpods=주소: 사람이 직접 고른 것이다 */
    if (!addr) addr = p->saved[0] ? p->saved : NULL;
    if (!addr || !addr_ok(addr)) return;
    /* WSL에서 어댑터가 아직 안 넘어와 있으면: 직접 고른 주소이면 먼저 넘겨받는다. 적어 둔 주소만 있으면 넘겨받지 않고
     * 기다린다(넘겨받으면 윈도우의 블루투스 헤드셋 소리가 끊긴다. 사람이 에어팟 화면에서 안내를 보고 확인해야 한다) */
    if (p->hooks.handover && !adapter_in_kernel(p)) {
        if (p->consent && start_handover(p, now)) memcpy(p->pending, addr, sizeof p->pending);
        else p->waiting = 1;
        return;
    }
    start_connect(p, addr, 0, now);
}

void pods_setup_show(pods_setup_t *p, int64_t now)
{
    p->shown = 1;
    p->note[0] = '\0';
    p->wsl_tried = 0;
    if (p->stage == PODS_IDLE) begin_check(p, now);              /* 접속하는 중이거나 연결돼 있으면 그대로 보여 준다 */
}

void pods_setup_hide(pods_setup_t *p)
{
    p->shown = 0;
    if (p->bt_on && p->bt.discovering) say(p, "scan off");
    bt_stop(p);
    /* 접속과 넘겨받기는 화면을 닫아도 이어진다 */
    if (p->stage != PODS_CONNECT && p->stage != PODS_START && p->stage != PODS_LIVE && p->stage != PODS_HANDOVER) p->stage = PODS_IDLE;
}

void pods_setup_tick(pods_setup_t *p, int64_t now)
{
    if (p->bt_on) {
        if (btctl_read(&p->bt) < 0) {                            /* bluetoothctl이 끝났다(없는 프로그램이면 뜨자마자) */
            bt_stop(p);
            if (p->stage == PODS_CHECK || p->stage == PODS_NO_DAEMON || p->stage == PODS_NO_ADAPTER || p->stage == PODS_SCAN ||
                p->stage == PODS_PAIR) p->stage = PODS_NO_TOOL;
        } else if (p->bt.ask) {
            p->bt.ask = 0;
            say(p, "yes");
        }
    }
    switch (p->stage) {
    case PODS_IDLE:
    case PODS_NO_TOOL:
    case PODS_ASK:
        break;
    case PODS_CHECK:
    case PODS_NO_DAEMON:
    case PODS_NO_ADAPTER:
        /* 데몬이 꺼져 있으면 bluetoothctl은 어댑터에 대해 아무 말도 못 한다. 그때는 커널에 직접 물어 가른다.
         * 어느 쪽이든 풀리면(어댑터를 넘김, 데몬을 켬) bluetoothctl이 스스로 알려 오므로 기다리면 넘어간다 */
        if (p->bt.adapter == 1 && p->bt.powered == 1) { after_check(p, now); break; }
        if (p->bt.waiting) p->stage = adapter_in_kernel(p) ? PODS_NO_DAEMON : PODS_NO_ADAPTER;
        else if (p->bt.adapter == 0) p->stage = PODS_NO_ADAPTER;
        else p->stage = PODS_CHECK;
        if (p->stage != PODS_CHECK && start_handover(p, now)) break;     /* WSL이면 스스로 고쳐 본다 */
        if (now >= p->next_at) {
            if (p->bt.adapter == 1 && p->bt.powered == 0) say(p, "power on");
            say(p, "show");
            p->next_at = now + ASK_MS;
        }
        break;
    case PODS_HANDOVER:
        wslbt_tick(&p->wsl, now);
        if (p->wsl.step == WSLBT_DONE) {
            /* 어댑터가 왔고 데몬이 켜졌다. 조용히 접속하려던 것이 있으면 그것부터, 화면이 열려 있으면 처음부터 다시 본다 */
            if (p->pending[0]) {
                char addr[BTCTL_ADDR];
                memcpy(addr, p->pending, sizeof addr);
                p->pending[0] = '\0';
                start_connect(p, addr, 0, now);
            } else if (p->shown) {
                bt_stop(p);                                      /* 데몬이 없을 때 띄운 bluetoothctl은 새로 띄운다 */
                begin_check(p, now);
            } else {
                p->stage = PODS_IDLE;
            }
        } else if (p->wsl.step == WSLBT_FAIL) {
            p->pending[0] = '\0';
            p->stage = p->shown ? PODS_NO_ADAPTER : PODS_IDLE;
            p->next_at = now + ASK_MS;
        }
        break;
    case PODS_SCAN: {
        if (p->bt.adapter != 1) { begin_check(p, now); break; }  /* 어댑터가 뽑혔다 */
        if (p->bt.bad_arg && !p->scan_plain) {                   /* 옛 bluetoothctl은 "scan bredr"를 모른다 */
            p->bt.bad_arg = 0;
            p->scan_plain = 1;
            say(p, "scan on");
        }
        const btctl_dev_t *d = btctl_seen(&p->bt);
        if (!d || now < p->next_at) break;
        set_target(p, d->addr);
        say(p, "scan off");
        p->stage = PODS_PAIR;
        p->step = 0;
        p->at = now;
        p->next_at = now + PAIR_LEAD_MS;
        break;
    }
    case PODS_PAIR:
        if (p->step == 0) {
            if (now < p->next_at) break;
            p->bt.pair = 0;
            say_addr(p, "pair", p->addr);
            p->step = 1;
            p->at = now;
        } else if (p->bt.pair == 1) {
            say_addr(p, "trust", p->addr);                       /* 다음부터 에어팟이 먼저 붙어 와도 받아 준다 */
            start_connect(p, p->addr, 1, now);
        } else if (p->bt.pair == -1 || now - p->at > PAIR_MAX_MS) {
            say_addr(p, "remove", p->addr);
            btctl_forget(&p->bt, p->addr);
            snprintf(p->note, sizeof p->note, "연결 실패. 흰 불이 깜빡이는지 봐 주세요");
            start_scan(p, now, now + RETRY_MS);
        }
        break;
    case PODS_CONNECT: {
        char err[200];
        int r = airpods_open_poll(p->fd, err, sizeof err);
        if (r > 0) {
            p->stage = PODS_START;
            p->step = 0;
            p->next_at = now;
        } else if (r < 0 || now - p->at > CONNECT_MAX_MS) {
            connect_failed(p, now);
        }
        break;
    }
    case PODS_START: {
        if (now < p->next_at) break;
        int wait = airpods_start_step(p->fd, p->step, SAMPLE_US);
        if (wait < 0) { connect_failed(p, now); break; }
        p->next_at = now + wait;
        if (++p->step < AIRPODS_START_STEPS) break;
        p->stage = PODS_LIVE;
        p->at = now;
        p->note[0] = '\0';
        memset(&p->yaw, 0, sizeof p->yaw);
        memset(&p->keys, 0, sizeof p->keys);
        p->nod.have_rest = 0;                                    /* 배운 쪽(down)은 두고 기준만 새로 잡는다 */
        p->nod.still_s = 0.0;
        p->nod.last_ns = 0;
        p->pitch = 0.0;
        p->turned = 0.0;
        p->samples = 0;
        p->sample_at = 0;
        break;
    }
    case PODS_LIVE:
        live_read(p, now);
        break;
    }
}

int pods_setup_key(pods_setup_t *p, int code, int64_t now)
{
    int enter = code == '\r' || code == '\n' || code == ' ';
    if (code == 'q' || code == 'Q') return 1;
    switch (p->stage) {
    case PODS_ASK:
        if (enter || code == 'y' || code == 'Y') {               /* 안내를 읽고 넘겨받기로 했다 */
            p->consent = 1;
            p->wsl_tried = 0;
            start_handover(p, now);
        } else if (code == 'n' || code == 'N' || code == 0x1b) {
            return 1;                                            /* 취소: 아무것도 건드리지 않고 닫는다 */
        }
        break;
    case PODS_LIVE:
        if (enter) return 1;
        if (code == IN_K_LEFT || code == IN_K_RIGHT || code == 'a' || code == 'A' || code == 'd' || code == 'D') {
            pods_setup_set_gain(p, p->gain + ((code == IN_K_RIGHT || code == 'd' || code == 'D') ? 0.5 : -0.5));
        } else if (code == 'n' || code == 'N') {                 /* 끄덕임을 다시 배운다(반대로 배웠거나 에어팟을 고쳐 꽂았다) */
            p->nod.have_down = 0;
            p->pitch = 0.0;
            save(p);
        } else if (code == 'r' || code == 'R') {                 /* 이 에어팟을 놓고 다른 것을 찾는다 */
            drop_fd(p, 1);
            p->note[0] = '\0';
            p->known_at = now;                                   /* 놓은 것에 곧바로 다시 붙지 않게 */
            p->shown = 1;
            begin_check(p, now);
        }
        break;
    case PODS_SCAN:
        if (enter && known(p)) {                                 /* 전에 쓰던 에어팟에 다시 접속해 본다 */
            say(p, "scan off");
            p->note[0] = '\0';
            start_connect(p, known(p), 0, now);
        }
        break;
    case PODS_NO_TOOL:
    case PODS_NO_DAEMON:
    case PODS_NO_ADAPTER:
        if (enter) {                                             /* 고쳤으니 처음부터 다시 본다 */
            bt_stop(p);
            p->wsl_tried = 0;
            begin_check(p, now);
        }
        break;
    default:
        break;
    }
    return 0;
}

void pods_setup_set_gain(pods_setup_t *p, double gain)
{
    gain = round(gain * 2.0) / 2.0;
    p->gain = gain < PODS_GAIN_MIN ? PODS_GAIN_MIN : (gain > PODS_GAIN_MAX ? PODS_GAIN_MAX : gain);
    save(p);
}

int pods_setup_take(pods_setup_t *p)
{
    if (p->stage != PODS_LIVE) return -1;
    int fd = p->fd;
    p->fd = -1;
    p->stage = PODS_IDLE;
    return fd;
}

void pods_setup_end(pods_setup_t *p)
{
    drop_fd(p, 1);
    bt_stop(p);
    p->shown = 0;
    p->stage = PODS_IDLE;
}

void pods_setup_giveback(pods_setup_t *p)
{
    wslbt_return(&p->wsl);
}

int pods_setup_waiting(const pods_setup_t *p)
{
    return p->waiting && !p->wsl.ours && p->stage == PODS_IDLE;
}

int pods_setup_holding(const pods_setup_t *p)
{
    return p->wsl.ours;
}

/* ---- 화면에 보일 것 ------------------------------------------------------------------------ */
void pods_setup_view(const pods_setup_t *p, int64_t now, pods_view_t *v)
{
    /* 단계마다 네 칸의 표시: 블루투스, 에어팟 찾기, 연결, 고개 돌려 보기 */
    enum { T = PODS_MARK_TODO, G = PODS_MARK_DOING, D = PODS_MARK_DONE, B = PODS_MARK_BAD };
    static const int mark[][PODS_STEPS] = {
        [PODS_IDLE] = { G, T, T, T },      [PODS_CHECK] = { G, T, T, T },      [PODS_NO_TOOL] = { B, T, T, T },
        [PODS_NO_DAEMON] = { B, T, T, T }, [PODS_NO_ADAPTER] = { B, T, T, T }, [PODS_SCAN] = { D, G, T, T },
        [PODS_HANDOVER] = { G, T, T, T },
        [PODS_PAIR] = { D, D, G, T },      [PODS_CONNECT] = { D, D, G, T },    [PODS_START] = { D, D, G, T },
        [PODS_LIVE] = { D, D, D, G },      [PODS_ASK] = { G, T, T, T },
    };
    /* 안내와 알림은 한 줄이 글자 칸 화면의 너비(240픽셀: 한글 12, 영문 6)에 들어가게 쓴다. 236픽셀이 한도다 */
    const char *l0 = "", *l1 = "", *l2 = "";
    memset(v, 0, sizeof *v);
    v->stage = p->stage;
    memcpy(v->mark, mark[p->stage], sizeof v->mark);
    snprintf(v->note, sizeof v->note, "%s", p->note);
    v->turned = p->turned;
    v->gain = p->gain;
    v->fresh = p->stage == PODS_LIVE && p->sample_at != 0 && now - p->sample_at < FRESH_MS;
    v->can_retry = p->stage == PODS_SCAN && known(p) != NULL;
    v->nod = airpods_nod_ok(&p->nod) ? PODS_NOD_OK : !airpods_nod_ready(&p->nod) ? PODS_NOD_WAIT : p->nod.have_down ? PODS_NOD_OFF : PODS_NOD_ASK;
    v->pitch = p->pitch;
    v->keys = v->fresh ? headkeys_held(&p->keys) : 0;

    switch (p->stage) {
    case PODS_IDLE:
    case PODS_CHECK:
        l0 = "블루투스를 확인하고 있어요";
        break;
    case PODS_NO_TOOL:
        l0 = "bluetoothctl을 쓸 수 없어요";
        l1 = "sudo apt install bluez 로 깔아 주세요";
        break;
    case PODS_NO_DAEMON:
        l0 = "블루투스 서비스가 꺼져 있어요";
        l1 = "sudo systemctl start bluetooth";
        l2 = "다른 창에서 위 명령을 쳐 주세요";
        break;
    case PODS_NO_ADAPTER:
        /* 윈도우에서 넘겨받아 봤는데 안 됐으면 그 까닭을 말한다 */
        if (p->wsl.step == WSLBT_FAIL && p->wsl.why == WSLBT_WHY_NO_USBIPD) {
            l0 = "윈도우에 usbipd를 깔지 못했어요";
            l1 = "윈도우 터미널에서 winget install usbipd";
            l2 = "깔고 나서 ENTER";
        } else if (p->wsl.step == WSLBT_FAIL && p->wsl.why == WSLBT_WHY_NO_DEVICE) {
            l0 = "이 컴퓨터에 블루투스 어댑터가 없어요";
        } else if (p->wsl.step == WSLBT_FAIL && p->wsl.why == WSLBT_WHY_REFUSED) {
            l0 = "어댑터를 넘겨받지 못했어요";
            l1 = "윈도우에 뜬 창에서 '예'를 눌러야 해요";
            l2 = "ENTER로 다시";
        } else if (p->wsl.step == WSLBT_FAIL && p->wsl.why == WSLBT_WHY_ATTACH) {
            l0 = "어댑터를 넘겨받지 못했어요";
            l1 = "다른 프로그램이 쓰는 중일 수 있어요";
            l2 = "ENTER로 다시";
        } else {
            l0 = "블루투스 어댑터가 보이지 않아요";
            l1 = "WSL이면 윈도우에서 어댑터를 넘겨요";
            l2 = "방법: docs/guide.md의 에어팟 항목";
        }
        break;
    case PODS_ASK:
        /* 넘겨받기 전의 안내. 한 줄이 236픽셀 안에 들어간다 */
        l0 = "켜면 PC의 블루투스 소리가 끊겨요";
        l1 = "소리는 PC 스피커나 유선 이어폰으로";
        l2 = "게임을 끄면 블루투스를 돌려줘요";
        break;
    case PODS_HANDOVER:
        if (p->wsl.step == WSLBT_INSTALL) {                      /* 컴퓨터마다 처음 한 번 */
            l0 = "윈도우에 usbipd를 깔고 있어요";
            l1 = "윈도우에 뜬 창에서 '예'를 눌러 주세요";
            l2 = "1~2분 걸릴 수 있어요";
            break;
        }
        l0 = p->wsl.step == WSLBT_BIND ? "윈도우에 뜬 창에서 '예'를 눌러 주세요" : "윈도우에서 블루투스를 넘겨받고 있어요";
        l1 = "그동안 윈도우의 블루투스 기기는 끊겨요";
        l2 = "게임이 끝나면 돌려줘요";
        break;
    case PODS_SCAN:
        l0 = "에어팟을 케이스에 넣고 뚜껑을 열어요";
        l1 = "뒷면 버튼을 흰 불이 깜빡일 때까지 꾹";
        if (v->can_retry) l2 = "전에 쓰던 에어팟은 뚜껑만 열고 ENTER";
        break;
    case PODS_PAIR:
        l0 = p->name;
        l1 = "찾았어요! 연결을 준비하고 있어요";
        break;
    case PODS_CONNECT:
    case PODS_START:
        l0 = p->name;
        l1 = "연결하고 있어요";
        break;
    case PODS_LIVE:
        l0 = p->name;
        if (!v->fresh) { l1 = p->samples ? "값이 멈췄어요. 케이스에서 꺼내 주세요" : "값을 기다리고 있어요"; break; }
        l1 = "연결됐어요! 고개를 좌우로 돌려 보세요";
        l2 = v->nod == PODS_NOD_OK ? "돌리면 A D, 숙이면 S, 들면 W" : v->nod == PODS_NOD_ASK ? "이제 고개를 한 번 숙였다 들어요"
           : v->nod == PODS_NOD_OFF ? "끄덕임이 안 맞아요. N으로 다시" : "귀에 꽂고 똑바로 본 채 잠깐 멈춰요";
        break;
    }
    snprintf(v->say[0], sizeof v->say[0], "%s", l0);
    snprintf(v->say[1], sizeof v->say[1], "%s", l1);
    snprintf(v->say[2], sizeof v->say[2], "%s", l2);
}
