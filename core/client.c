/* 클라이언트. 서버에 접속해 화면을 그리고 입력을 올린다.
 *
 *   build/dev/client [--host=주소] [--port=N] [--name=이름] [--no-title] [--scale=N|auto]
 *       입장 화면(방 만들기, 방 참가, 에어팟 연결, 설정, 지난 랭킹 보기, 나가기)을 먼저 보여 준다. --no-title이면 바로 접속한다.
 *       방 만들기는 서버를 띄우고 다른 컴퓨터가 들어오게 포트를 열고 방 번호를 보여 준다. 방 참가는 같은 망의 방을
 *       늘어놓고 방 번호를 받아 접속한다(ui/room.c). 이름은 처음에 한 번 묻고 ~/.ssp_name 에 적어 둔다
 *       --scale=N(1~6)이면 화면을 N배로 키워 그린다. 터미널이 240N칸 67N줄 이상이어야 한다(글자를 더 줄인다).
 *       --scale=auto이면 시작할 때의 터미널 크기에 들어가는 가장 큰 배율을 고른다.
 *       보스전의 3D 화면은 그 크기에 맞춰 촘촘하게 그리고, 나머지 화면은 같은 그림을 크게만 보여 준다
 *       --no-sound이면 효과음을 내지 않는다(환경 변수 SSP_SOUND=0도 같다). 게임 중에는 M으로 켜고 끈다(ui/snd.h).
 *       화면마다 배경 음악이 난다(ui/bgm.h). 효과음과 함께 꺼지고 M을 따른다. 음악만 끄려면 --no-music(SSP_MUSIC=0도 같다)
 *       --no-voice이면 목소리("READY", "GO!", "이겼어요!" 등)만 내지 않는다(환경 변수 SSP_VOICE=0도 같다)
 *       --gfx=auto|sixel|cell: 화면을 픽셀 그림(Sixel)으로 보낼지 글자 칸으로 보낼지. auto(기본값)는 터미널에 물어서
 *       그림을 받으면 그림으로 보낸다. 그림은 창에 들어가는 가장 큰 배율로 그린다(10배 = 2400x1340까지).
 *       그때 --scale=N은 그 상한을 낮춘다
 *   build/dev/client --host=auto              같은 망에서 서버를 찾아(UDP 브로드캐스트) 접속한다
 *   build/dev/client --mouse-dev=/dev/input/eventN [--mouse-turn=N]   보스전의 시선을 마우스 장치에서 직접 읽는다
 *                    (리눅스로 부팅한 컴퓨터, 읽을 권한 필요. N은 한 바퀴 도는 데 드는 마우스 움직임, 기본 2400.
 *                    주면 설정 화면의 마우스 감도보다 이것이 먼저다)
 *   설정: 입장 화면의 "설정"에서 이름, 마우스 감도, 미니게임을 고개로 할지, 고개 감도를 바꾼다(ui/prefs.c, ~/.ssp_prefs)
 *   에어팟: 입장 화면의 "에어팟"에서 에어팟 프로를 찾아 연결하면 보스전의 시선이 고개를 따라 돈다(ui/pods_setup.c).
 *           한 번 연결한 에어팟은 ~/.ssp_airpods 에 적어 두고 다음부터는 실행할 때 스스로 다시 연결한다
 *   build/dev/client --airpods=블루투스주소 [--airpods-gain=N]   적어 둔 것 대신 이 주소의 에어팟에 연결한다
 *                    (리눅스에 짝지어 둔 에어팟. N은 고개가 돈 각도에 곱하는 배율, 기본 3, 음수면 반대로)
 *   build/dev/client --airpods=블루투스주소 --airpods-test       게임 없이 5초 동안 센서 값을 찍어 본다
 *   build/dev/client --bot [--wait=N] [...]   화면 없이 접속해 준비하고 무작위로 누른다(검사용).
 *                                             보트 탈출에서는 자기 차례에만 그 노를 젓는다(core/bot_boat.h).
 *                                             방장이면 참가자가 N명 이상일 때 시작한다
 *   build/dev/client --bot --bot-sec=초       봇이 스스로 끝나기까지의 시간(기본 120초). 시연처럼 한 판을 끝까지 같이 할 때 늘린다
 *
 * 스레드
 *   입력 스레드   키와 마우스를 읽어 서버로 올린다. 소켓에 쓰는 스레드는 이것 하나다
 *   수신 스레드   서버 메시지를 읽어 상태를 바꾼다
 *   렌더(main)    상태가 바뀌면 합성해서 내보낼 내용을 만든다
 *   내보내기      픽셀 그림으로 보낼 때, 만든 그림을 터미널에 쓴다(writer_main). 쓰는 동안 다음 장을 그릴 수 있다
 *   소리          효과음을 섞어 내보낸다(ui/snd.c). 다른 스레드는 낼 소리를 고리에 넣기만 하고 기다리지 않는다
 * 픽셀 그림은 그리기도 줄 단위로 잘라 일꾼 스레드들과 같이 한다(ui/par.c).
 * 수신, 입력, 렌더 세 스레드가 같이 보는 상태는 뮤텍스 하나로 지킨다.
 *
 * 보스전의 시선은 여기서 정한다. 마우스가 가로로 움직인 만큼 내 방향(S.look_ang)을 돌려 바로 그 방향으로 그리고,
 * 서버에는 결과인 방향만 알린다(INPUT_LOOK). 서버를 거쳐 돌아온 방향으로 그리면 한두 틱 늦어서 마우스가 무겁다.
 * 터미널은 마우스를 가둘 수 없어서 화면 끝에서 더 못 움직이므로, 마우스가 화면 양 끝에 있는 동안은 계속 돈다. */
#include "core/awards.h"
#include "core/bot_boat.h"
#include "core/chance.h"
#include "core/combo.h"
#include "core/frame.h"
#include "core/msg.h"
#include "core/scenes.h"
#include "core/toplist.h"
#include "boss/boss.h"
#include "boss/boss_view.h"
#include "boss/sneak_want.h"
#include "ui/fx_wipe.h"
#include "brain.h"
#include "protocol.h"
#include "screen.h"
#include "stage.h"
#include "ui/airpods.h"
#include "ui/award_show.h"
#include "ui/fx_big.h"
#include "ui/brain_fx.h"
#include "ui/fx_end.h"
#include "ui/hd.h"
#include "ui/pods_setup.h"
#include "ui/prefs.h"
#include "ui/room.h"
#include "ui/snd.h"
#include "ui/bgm.h"
#include "ui/fx_hud.h"
#include "ui/snd_cue.h"
#include "ui/ui_internal.h"

#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <math.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define OUT_CAP (1 << 20)
#define FRAME_MIN_MS   25            /* 화면을 다시 그리는 간격의 하한(1초에 40번까지). 마우스가 움직이면 사건이 아주 자주 온다 */
/* 보스전의 시선(각도는 65536이 한 바퀴) */
#define LOOK_SPAN      (65536.0 * 200.0 / 360.0)     /* 마우스가 화면 너비만큼 움직이면 도는 각도: 200도 */
#define LOOK_EDGE      0.04                          /* 마우스가 화면 양 끝의 이만큼(너비의 비율) 안에 있으면 계속 돈다 */
#define LOOK_EDGE_RATE (65536.0 * 150.0 / 360.0)     /* 그때 1초에 도는 각도: 150도 */
#define LOOK_SEND_MS   16            /* 시선을 서버에 알리는 간격의 하한 */
#define LOOK_KEY_STEP  (65536 / BOSS_DIRS)           /* 방향키 좌우로 한 번에 도는 각도 */
#define LOOK_SMOOTH_MS 45.0          /* 화면의 시선이 정한 방향을 따라가는 빠르기. 글자 칸이 크면 마우스가 뚝뚝 끊겨 온다 */
/* 미니게임의 안내 */
#define VERB_TICKS     20            /* 게임이 시작하고 할 일 한 마디를 내 칸에 크게 띄우는 틱 수(1초) */
#define IDLE_MS        3000          /* 게임 도중 이만큼 아무것도 누르지 않으면 할 일과 조작 키를 다시 띄운다 */
#define FLIP_LEAD      3             /* 점수가 이만큼 벌어져야 앞섰다고 본다(0점 근처에서 "역전!"이 깜빡이지 않게) */
#define FLIP_TICKS     14            /* "역전!", "추월당함!"을 띄워 두는 틱 수 */
#define FLIP_GAP       20            /* 그 알림 사이의 최소 틱 수 */
#define SAY_TICKS      15            /* 초파리의 한 마디를 띄워 두는 틱 수 */
#define SAY_GAP        20            /* 같은 말을 다시 띄우기까지의 틱 수 */

/* 끝내라는 신호(창을 닫음: SIGHUP, kill: SIGTERM, SIGINT)를 받았다. 핸들러는 표시만 세우고, 화면을 돌리는 루프가
 * 보고 보통의 끝내는 길로 나간다. 그래야 exit의 정리(띄운 서버 끄기, 연 포트 닫기, 넘겨받은 블루투스 어댑터 돌려주기)가
 * 돈다. 전에는 창을 닫으면 그 정리 없이 죽어서 포트가 열린 채, 어댑터가 WSL에 간 채로 남았다 */
static volatile sig_atomic_t stop_asked;

static void on_stop(int sig)
{
    (void)sig;
    stop_asked = 1;
}

static void stop_hook(void)
{
    struct sigaction sa = { .sa_handler = on_stop };
    sigemptyset(&sa.sa_mask);
    sigaction(SIGHUP, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);
}

static int sock = -1;
/* 재접속(아래 rejoin). 소켓은 수신 스레드만 바꾸고, 바꾸는 동안 입력 스레드가 쓰지 못하게 sock_mu로 지킨다 */
#define REJOIN_TRIES  16             /* 다시 붙어 보는 횟수 */
#define REJOIN_GAP_MS 500            /* 그 사이의 간격. 합쳐서 8초쯤: 서버가 자리를 남겨 두는 시간(10초)보다 짧다 */
static pthread_mutex_t sock_mu = PTHREAD_MUTEX_INITIALIZER;
static const char *srv_host = "127.0.0.1";
static int srv_port = PROTO_PORT;
static char my_name[PROTO_NAME_LEN];
static int my_bot;                       /* 사람이 아니다(--bot). 서버에 알려서 "남은 시간 넘기기"를 막지 않게 한다 */
static uint64_t my_token;            /* 서버가 준 세션 토큰. 다시 붙을 때 댄다 */
static int rejoin_count;
static int view_scale = 1;           /* --scale. 화면을 몇 배로 키워 터미널에 그리는가 */
/* 화면을 픽셀 그림(Sixel)으로 보내는가(--gfx). 터미널이 받아 주면 그렇게 하고, 아니면 글자 칸으로 보낸다.
 * 그림의 크기는 240x134의 hd_n배이고 창 크기에 맞춰 hd_cap 이하에서 고른다. 입력 스레드도 hd_n을 읽는다 */
static int gfx_sixel;
static int hd_cap = HD_MAX_SCALE;
static atomic_int hd_n = 1;
/* 마지막으로 보낸 그림이 미니게임 진행 화면의 픽셀 그림(ui/play_hd.c)인가. 그 배치는 캔버스 화면과 달라서 입력 스레드가
 * 마우스 좌표를 그쪽으로 바꾸고, Tab의 차례에 진행자 자리가 낀다 */
static atomic_int hd_play_art;

/* 스레드들이 같이 보는 상태 */
static struct {
    pthread_mutex_t mu;
    pthread_cond_t cv;
    phase_msg_t ph;
    int have_phase;
    int64_t phase_at;                /* 이 단계 메시지를 받은 시각(ms) */
    uint32_t phase_len;              /* 이 단계에 처음 들어왔을 때 남아 있던 시간(ms_left). 판정 화면이 움직임을 그 안에 끝낸다 */
    frame_head_t head;
    int have_frame;
    int frame_fast;                  /* 마지막 화면에 FRAME_FAST가 있었다: 서버가 남은 시간을 빨리 감는 중이다 */
    int frame_auto;                  /* 저절로 빨리 감기까지 남은 초(FRAME_AUTO_MASK). 세고 있지 않으면 0 */
    canvas_t *fly, *panes[PROTO_PANES];
    frame_map_t fm;
    top_msg_t top;                   /* 서버가 마지막으로 보낸 역대 순위 */
    awards_msg_t aw;                 /* 이번 판의 숨은 보너스(랭킹 앞에 공개한다). 로비와 새 판에서 지운다 */
    int have_aw;
    int overtime;                    /* 지금 카운트다운과 진행은 연장전이다(규칙 카드 없이 진행 다음에 카운트다운이 왔다) */
    boss_snap_t boss;                /* 보스전의 마지막 상태 */
    int have_boss, boss_watch;       /* boss_watch: 관전할 때 누구의 눈으로 볼지 */
    int boss_help;                   /* 보스전에서 H로 켠 키 안내 */
    int have_look;                   /* 보스전에서 내가 보는 방향을 정했다(처음 받은 상태의 방향에서 시작한다) */
    uint16_t look_ang;               /* 내가 보는 방향. 마우스와 방향키로 여기서 바꾸고 서버에 알린다 */
    int look_shown_ok;               /* 화면에 그리는 방향(look_shown)을 정했다. look_ang을 부드럽게 따라간다 */
    double look_shown;
    int64_t look_shown_at;
    int have_boss_brain;             /* 보스전의 뇌 표시를 받았다 */
    float boss_stim[BRAIN_GROUP_COUNT], boss_rate[BRAIN_GROUP_COUNT], boss_takeoff;
    frame_map_t boss_fm;
    int64_t boss_hit_at, boss_hurt_at, boss_wave_at;     /* 내 공격이 맞은 때, 내가 맞은 때, 날갯짓이 있던 때(ms) */
    int64_t boss_block_at, boss_dodge_at;        /* 내가 돌진을 막은 때, 뛰어넘은 때 */
    int64_t boss_end_at;                         /* 보스전의 승패가 난 것을 처음 본 때(끝 연출). 아직이면 0 */
    boss_juice_t boss_juice;                     /* 보스전 손맛 연출의 기억(피해 숫자, 팀 연타). 상태를 받을 때마다 먹인다 */
    /* 보스전 갈림길(protocol.h의 GATE_MS). gate: 0 없음, 1 보스전 앞(진출), 2 랭킹 앞(아무도 못 감).
     * 까닭을 말하려고 이번 판에서 자리마다 이긴 라운드 수와 본 판정 수를 센다(로비와 1라운드에서 0으로).
     * chase_seen: 이번 판에서 보스전 1페이즈(초파리 추격, PHASE_F_CHASE)를 보았다. 갈림길은 그 규칙 설명 앞에 띄웠으므로
     * 3D 싸움(boss_seen) 앞에는 띄우지 않는다 */
    int gate, boss_seen, chase_seen, wins[PROTO_SEATS], rounds_seen;
    int64_t jump_at, jump_done_at;   /* 내가 뛰어오른 때(뛰는 중이 아니면 0), 그 뜀이 화면에서 끝난 때 */
    int jump_queued;                 /* 내려서기 직전에 또 눌렀다: 내려서자마자 다시 뛴다 */
    int watch;                       /* 오른쪽 위에 볼 칸. WATCH_FLY이면 키보드 치는 초파리. 픽셀 그림에서 -1이면 진행자 */
    /* 판정 화면(픽셀 그림)의 바탕 차례를 정하는 열쇠(art_result_key). 네 라운드 묶음의 첫 라운드에 받은 단계 메시지의
     * 스테이지 이름과 참가자 이름으로 만든다. 모든 참가자가 같은 메시지를 받으므로 같은 차례가 된다. bg_block은 열쇠를
     * 만든 묶음(라운드 - 1을 4로 나눈 몫)이고 아직 없으면 -1 */
    uint32_t bg_key;
    int bg_block;
    int64_t input_at;                /* 게임 도중에 내가 마지막으로 키나 마우스를 쓴 때(ms). 게임이 시작할 때로 채운다 */
    /* 이 단계(규칙 설명, 보스전 안내)에서 눌러 본 키와 키마다 마지막으로 누른 때(ms). 안내의 자판 그림을 빛낸다.
     * 단계가 바뀌면 지운다 */
    uint64_t keys_tried, keys_held;                  /* 눌러 본 키, 지금 누르고 있는 키(뗀 것을 알려 주는 터미널만) */
    int64_t key_at[64];
    int dirty, quit;
    int rejoining;                   /* 접속이 끊겨 다시 붙는 중이다 */
    char why[96];                    /* 끝난 이유 */
} S = { .mu = PTHREAD_MUTEX_INITIALIZER, .cv = PTHREAD_COND_INITIALIZER, .watch = WATCH_FLY, .bg_block = -1 };

static int64_t now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static void quit_with(const char *why)
{
    pthread_mutex_lock(&S.mu);
    if (!S.quit) snprintf(S.why, sizeof S.why, "%s", why);
    S.quit = 1;
    pthread_cond_broadcast(&S.cv);
    pthread_mutex_unlock(&S.mu);
}

static int connect_to(const char *host, int port)
{
    char service[16];
    struct addrinfo hints = { .ai_family = AF_INET, .ai_socktype = SOCK_STREAM }, *res, *ai;
    snprintf(service, sizeof service, "%d", port);
    if (getaddrinfo(host, service, &hints, &res) != 0) return -1;
    int fd = -1;
    for (ai = res; ai; ai = ai->ai_next) {
        fd = socket(ai->ai_family, ai->ai_socktype | SOCK_CLOEXEC, ai->ai_protocol);
        if (fd < 0) continue;
        /* 그 주소에 아무도 없으면 connect는 2분쯤 기다린다(그동안 화면이 멈춘다). 4초까지만 기다린다:
         * TCP의 connect는 보내기 한도 시간(SO_SNDTIMEO)을 따른다. 붙은 뒤에는 한도를 없앤다 */
        struct timeval wait = { .tv_sec = 4 }, none = { 0 };
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &wait, sizeof wait);
        if (connect(fd, ai->ai_addr, ai->ai_addrlen) == 0) { setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &none, sizeof none); break; }
        close(fd);
        fd = -1;
    }
    freeaddrinfo(res);
    if (fd >= 0) {
        int one = 1;
        setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    }
    return fd;
}

/* 서버로 보낸다. 실패해도 0을 돌려준다: 접속이 끊긴 것은 수신 스레드가 알아채고 다시 붙인다(rejoin). 그동안의 입력은
 * 버려진다. 다시 붙지 못하면 수신 스레드가 프로그램을 끝낸다 */
static int net_send(uint8_t type, uint8_t flags, uint16_t slot, const void *body, uint32_t len)
{
    pthread_mutex_lock(&sock_mu);
    (void)msg_send(sock, type, flags, slot, body, len);
    pthread_mutex_unlock(&sock_mu);
    return 0;
}

/* 재접속. 게임 도중에 서버와의 접속이 끊겼을 때 수신 스레드가 부른다. 새 소켓으로 다시 붙어서 전에 받은 세션 토큰을
 * 댄다. 서버가 그 토큰의 자리를 아직 남겨 두고 있으면 점수와 기회를 그대로 이어받는다. 0이면 다시 붙었다 */
static int rejoin(void)
{
    if (my_token == 0) return -1;                    /* 자리를 받기도 전에 끊겼다 */
    pthread_mutex_lock(&S.mu);
    int quitting = S.quit;
    pthread_mutex_unlock(&S.mu);
    if (quitting) return -1;                         /* 끝내는 중이라 끊긴 것이다 */
    snd_cue_net(1);                                  /* 끊김(ui/snd_cue.h) */
    pthread_mutex_lock(&S.mu);
    S.rejoining = 1;
    S.dirty = 1;
    pthread_cond_broadcast(&S.cv);
    pthread_mutex_unlock(&S.mu);
    int ok = -1;
    for (int k = 0; k < REJOIN_TRIES && ok != 0; k++) {
        pthread_mutex_lock(&S.mu);
        int quit = S.quit;
        pthread_mutex_unlock(&S.mu);
        if (quit) break;
        int fd = connect_to(srv_host, srv_port);
        hello_msg_t hello = { .version = PROTO_VERSION, .bot = (uint8_t)my_bot, .token = my_token };
        memcpy(hello.name, my_name, sizeof hello.name);
        if (fd >= 0 && msg_send(fd, MSG_HELLO, 0, 0, &hello, sizeof hello) == 0) {
            pthread_mutex_lock(&sock_mu);
            int old = sock;
            sock = fd;
            pthread_mutex_unlock(&sock_mu);
            close(old);
            rejoin_count++;
            ok = 0;
        } else {
            if (fd >= 0) close(fd);
            usleep(REJOIN_GAP_MS * 1000);
        }
    }
    pthread_mutex_lock(&S.mu);
    S.rejoining = 0;
    S.dirty = 1;
    pthread_cond_broadcast(&S.cv);
    pthread_mutex_unlock(&S.mu);
    if (ok == 0) snd_cue_net(0);                     /* 다시 붙음 */
    return ok;
}

/* 내가 이번 라운드에 보는 칸. 뛰고 있으면 내 칸, 아니면 0번 칸을 본다. */
static int view_pane(const phase_msg_t *ph)
{
    int mine = (ph->me >= 0 && ph->me < PROTO_SEATS) ? ph->pane_of[ph->me] : -1;
    return mine >= 0 ? mine : 0;
}

/* 판정 화면의 바탕 열쇠에 쓸 것(스테이지 이름과 자리마다의 이름)을 단계 메시지에서 꺼낸다. 이름은 끝에 0이 없을 수도 있다 */
static uint32_t bg_key_of(const phase_msg_t *ph, int with_title)
{
    char title[sizeof ph->title + 1], name[PROTO_SEATS][PROTO_NAME_LEN + 1];
    const char *names[PROTO_SEATS];
    snprintf(title, sizeof title, "%.*s", (int)sizeof ph->title, with_title ? ph->title : "");
    for (int s = 0; s < PROTO_SEATS; s++) {
        snprintf(name[s], sizeof name[s], "%.*s", PROTO_NAME_LEN, ph->name[s]);
        names[s] = name[s];
    }
    return art_result_key(title, names, PROTO_SEATS);
}

/* 단계 메시지를 받을 때마다 부른다. 네 라운드 묶음의 첫 라운드이면 그 묶음의 열쇠를 만든다. 규칙 설명(라운드의 시작)에서는
 * 늘 새로 만들고(새 판), 묶음 도중에 들어온 사람은 그 라운드의 다른 단계에서 처음 만든다. 로비에서는 지운다.
 * 보스전(1페이즈 추격의 단계)에서는 만들지 않는다. S.mu를 잡은 채로 부른다 */
static void bg_key_note(void)
{
    const phase_msg_t *ph = &S.ph;
    if (ph->phase == PH_LOBBY) { S.bg_block = -1; return; }
    if (S.boss_seen || (ph->flags & PHASE_F_CHASE) || ph->round < 1 || (ph->round - 1) % ART_RESULT_BGS != 0) return;
    int block = (ph->round - 1) / ART_RESULT_BGS;
    if (ph->phase == PH_CARD || S.bg_block != block) {
        S.bg_key = bg_key_of(ph, 1);
        S.bg_block = block;
    }
}

static boss_cfg_t boss_cfg;          /* 보스전 규칙의 수치(boss/config.ini). 아래 "뛰어오르기"에서 읽는다 */

/* ---- 수신 스레드 ------------------------------------------------------------- */
static void *recv_main(void *arg)
{
    static uint8_t body[PROTO_MAX_LEN];
    msg_hdr_t h;
    (void)arg;
    for (;;) {
        int r = msg_recv(sock, &h, body, sizeof body);
        if (r != 1) {
            if (rejoin() == 0) continue;                 /* 다시 붙었다. 서버가 지금 상태를 새로 보내 준다 */
            quit_with("서버와의 접속이 끊겼습니다");
            return NULL;
        }
        if (h.type == MSG_WELCOME && h.len == sizeof(welcome_msg_t)) {
            welcome_msg_t wm;
            memcpy(&wm, body, sizeof wm);
            my_token = wm.token;
            continue;
        }
        if (h.type == MSG_PHASE && h.len == sizeof(phase_msg_t)) {
            pthread_mutex_lock(&S.mu);
            int was = S.have_phase ? S.ph.phase : -1;
            memcpy(&S.ph, body, sizeof S.ph);
            S.have_phase = 1;
            if (S.ph.phase != was) {
                S.phase_at = now_ms();
                S.phase_len = S.ph.ms_left;
                if (S.ph.phase != PH_PLAY) S.have_frame = 0;
                if (S.ph.phase == PH_READY) S.overtime = was == PH_PLAY;   /* 연장전(core/late.h)만 진행 다음에 카운트다운이 온다 */
                else if (S.ph.phase != PH_PLAY) S.overtime = 0;
                if (S.ph.phase != PH_BOSS) {
                    S.have_boss = S.have_look = S.have_boss_brain = S.look_shown_ok = 0;
                    S.boss_hit_at = S.boss_hurt_at = S.boss_wave_at = S.boss_block_at = S.boss_dodge_at = S.boss_end_at = 0;
                    S.jump_at = S.jump_done_at = 0;
                    S.jump_queued = 0;
                    S.boss_juice.have = 0;                   /* 다음 보스전은 처음부터 센다 */
                }
                S.boss_help = 0;
                S.keys_tried = S.keys_held = 0;
                memset(S.key_at, 0, sizeof S.key_at);
                if (S.ph.phase == PH_CARD) S.watch = -1;         /* 새 라운드: 볼 칸을 다시 고른다 */
                int chase = (S.ph.flags & PHASE_F_CHASE) != 0;   /* 보스전 1페이즈(초파리 추격)의 단계 */
                if (S.ph.phase == PH_LOBBY || (S.ph.phase == PH_CARD && S.ph.round == 1 && !S.boss_seen && !chase)) {
                    memset(S.wins, 0, sizeof S.wins);
                    S.rounds_seen = S.boss_seen = S.chase_seen = 0;
                    S.have_aw = 0;
                }
                if (S.ph.phase == PH_VERDICT && !S.boss_seen && !chase) {   /* 미니게임 판정(보스전 1페이즈의 판정은 세지 않는다) */
                    for (int s = 0; s < PROTO_SEATS; s++) S.wins[s] += S.ph.passed[s] != 0;
                    S.rounds_seen++;
                }
                S.gate = 0;
                if (chase) {
                    if (S.ph.phase == PH_CARD && !S.chase_seen) S.gate = 1;    /* 보스전 1페이즈의 규칙 설명 앞에 갈림길 */
                    S.chase_seen = 1;
                } else if (S.ph.phase == PH_BOSS && !S.boss_seen) {
                    S.boss_seen = 1;
                    S.gate = S.chase_seen ? 0 : 1;                  /* 추격을 거쳐 왔으면 갈림길은 이미 보였다 */
                } else if (S.ph.phase == PH_RANK && was == PH_VERDICT && !S.boss_seen && !S.chase_seen &&
                           S.ph.round >= S.ph.n_rounds) {
                    int alive = 0;                               /* 기회가 남은 사람이 없어 보스전 없이 끝났다 */
                    for (int s = 0; s < PROTO_SEATS; s++) alive += S.ph.seated[s] && S.ph.lives[s] > 0;
                    if (!alive) S.gate = 2;
                }
                if (S.ph.phase == PH_PLAY) S.input_at = S.phase_at;
            }
            bg_key_note();
            S.dirty = 1;
            pthread_cond_broadcast(&S.cv);
            pthread_mutex_unlock(&S.mu);
        } else if (h.type == MSG_FRAME) {
            pthread_mutex_lock(&S.mu);
            if (frame_unpack(body, h.len, h.flags, &S.head, S.fly, S.panes, &S.fm) == 0) {
                S.have_frame = 1;
                S.frame_fast = (h.flags & FRAME_FAST) != 0;
                S.frame_auto = (h.flags & FRAME_AUTO_MASK) >> FRAME_AUTO_SHIFT;
            }
            S.dirty = 1;
            pthread_cond_broadcast(&S.cv);
            pthread_mutex_unlock(&S.mu);
        } else if (h.type == MSG_TOP && h.len == sizeof(top_msg_t)) {
            pthread_mutex_lock(&S.mu);
            memcpy(&S.top, body, sizeof S.top);
            S.dirty = 1;
            pthread_cond_broadcast(&S.cv);
            pthread_mutex_unlock(&S.mu);
        } else if (h.type == MSG_AWARDS && h.len == sizeof(awards_msg_t)) {
            pthread_mutex_lock(&S.mu);
            memcpy(&S.aw, body, sizeof S.aw);
            if (S.aw.n > AWARD_KINDS) S.aw.n = AWARD_KINDS;
            S.have_aw = 1;
            S.dirty = 1;
            pthread_cond_broadcast(&S.cv);
            pthread_mutex_unlock(&S.mu);
        } else if (h.type == MSG_BOSS && h.len >= sizeof(boss_snap_t)) {
            boss_brain_msg_t bb;
            pthread_mutex_lock(&S.mu);
            memcpy(&S.boss, body, sizeof S.boss);
            S.have_boss = 1;
            /* 상태 뒤에 이번 틱의 뇌가 붙어 온다 */
            if (boss_brain_unpack(body + sizeof S.boss, h.len - sizeof S.boss, h.flags, &bb, &S.boss_fm) == 0) {
                for (int g = 0; g < BRAIN_GROUP_COUNT; g++) {
                    S.boss_stim[g] = (float)bb.stim[g] / 255.0f;
                    S.boss_rate[g] = (float)bb.rate[g] / 255.0f;
                }
                S.boss_takeoff = (float)bb.takeoff / 255.0f;
                S.have_boss_brain = 1;
            }
            /* 사건은 그 틱의 상태에만 실려 온다. 화면에 잠깐 남기려고 본 시각을 적어 둔다 */
            int me = (S.ph.me >= 0 && S.ph.me < PROTO_SEATS) ? S.ph.pane_of[S.ph.me] : -1;
            if (!S.have_look && me >= 0 && me < S.boss.n_players && me < BOSS_PLAYERS) {
                S.look_ang = S.boss.p[me].ang;                   /* 내 시선은 서버가 세워 준 방향에서 시작한다 */
                S.have_look = 1;
            }
            for (int k = 0; k < S.boss.n_ev && k < BOSS_EVENTS; k++) {
                int kind = S.boss.ev[k].kind, who = S.boss.ev[k].who;
                if ((kind == BOSS_EV_SWAT_HIT || kind == BOSS_EV_SPRAY_HIT) && who == me) S.boss_hit_at = now_ms();
                if (kind == BOSS_EV_HIT_PLAYER && who == me) S.boss_hurt_at = now_ms();
                if (kind == BOSS_EV_BLOCK && who == me) S.boss_block_at = now_ms();
                if (kind == BOSS_EV_DODGE && who == me) S.boss_dodge_at = now_ms();
                if (kind == BOSS_EV_WAVE) S.boss_wave_at = now_ms();
            }
            boss_juice_feed(&S.boss_juice, &S.boss);         /* 피해 숫자와 팀 연타(boss/boss_view.h) */
            if (S.have_boss_brain)                           /* 망설임 게이지의 "도망!"(뇌의 달아남 반응이 기준을 넘은 틱) */
                boss_juice_brain(&S.boss_juice, S.boss.tick, S.boss_rate[BR_ESCAPE], S.boss_takeoff);
            snd_cue_boss(&S.boss, me, S.look_ang, boss_cfg.wave_radius);   /* 이 틱의 사건과 상태 변화, 승패의 효과음(ui/snd_cue.h) */
            S.dirty = 1;
            pthread_cond_broadcast(&S.cv);
            pthread_mutex_unlock(&S.mu);
        } else if (h.type == MSG_REJECT) {
            quit_with("서버가 접속을 거절했습니다(버전이 다릅니다)");
            return NULL;
        }
    }
}

/* ---- 미니게임 화면의 알림 ------------------------------------------------------
 * 받은 프레임의 점수와 뇌의 반응만으로 정한다(통신에 더 싣지 않는다). 그리기 스레드만 쓴다.
 *   앞뒤 바뀜: 점수가 FLIP_LEAD 이상 벌어진 쪽이 앞선 것이다. 앞선 쪽이 바뀌는 순간을 알린다.
 *   초파리의 한 마디: 뇌의 반응이 절반(128)을 막 넘는 순간, 그 반응의 뜻을 짧은 말로 띄운다. */
enum { SAY_ESCAPE, SAY_FEED, SAY_SPIT, SAY_LEFT, SAY_RIGHT, SAY_WALK, SAY_BACK, SAY_N };
static const char *const say_text[SAY_N] = { "도망!", "냠!", "퉤!", "왼쪽!", "오른쪽!", "가자!", "뒤로!" };
static struct {
    int tick;                        /* 마지막으로 본 프레임의 틱 */
    int lead, flip, flip_tick;       /* 앞선 쪽(1 나, -1 초파리, 0 아직 모름), 마지막으로 알린 바뀜과 그 틱 */
    int say, say_tick;               /* 띄운 말(없으면 -1)과 그 틱 */
    int said_at[SAY_N];              /* 말마다 마지막으로 띄운 틱 */
    uint8_t rate[PROTO_GROUPS];      /* 지난 프레임의 반응 */
} note = { .tick = 1 << 30 };        /* 첫 프레임에서 새 판으로 보고 채운다 */

static void note_reset(void)
{
    memset(&note, 0, sizeof note);
    note.tick = -1;
    note.say = -1;
    note.flip_tick = note.say_tick = -1000;
    for (int k = 0; k < SAY_N; k++) note.said_at[k] = -1000;
}

/* 프레임을 그릴 때마다 부른다. 새 프레임일 때만 일한다. my, fly는 지금 보는 칸의 점수와 초파리의 점수다 */
static void note_update(const frame_head_t *h, int my, int fly)
{
    if (h->tick < note.tick) note_reset();           /* 틱이 되돌아갔다: 새 판이다 */
    if (h->tick == note.tick) return;
    note.tick = h->tick;

    int lead = my - fly >= FLIP_LEAD ? 1 : (fly - my >= FLIP_LEAD ? -1 : note.lead);
    if (lead != note.lead && note.lead != 0 && h->tick - note.flip_tick >= FLIP_GAP) {
        note.flip = lead;
        note.flip_tick = h->tick;
    }
    note.lead = lead;

    #define ON(g)  (h->rate[g] >= 128 && note.rate[g] < 128)                 /* 방금 켜졌다 */
    #define OFF(g) (h->rate[g] < 128 && note.rate[g] >= 128)                 /* 방금 꺼졌다 */
    int say = -1;
    if (ON(BR_ESCAPE)) say = SAY_ESCAPE;
    else if (ON(BR_FEED)) say = SAY_FEED;
    else if (OFF(BR_FEED) && h->stim[BR_BITTER] > 0) say = SAY_SPIT;         /* 먹으려다 쓴맛에 그만뒀다 */
    else if (ON(BR_BACKWARD)) say = SAY_BACK;
    else if (ON(BR_TURN_L) || ON(BR_STEER_L)) say = SAY_LEFT;
    else if (ON(BR_TURN_R) || ON(BR_STEER_R)) say = SAY_RIGHT;
    else if (ON(BR_WALK_L) || ON(BR_WALK_R)) say = SAY_WALK;
    #undef ON
    #undef OFF
    /* 달아남, 먹기, 뱉기는 떠 있는 말을 밀어낸다. 다른 말은 앞의 말이 사라진 뒤에만 띄운다 */
    if (say >= 0 && h->tick - note.said_at[say] >= SAY_GAP &&
        (say <= SAY_SPIT || h->tick - note.say_tick >= SAY_TICKS)) {
        note.say = say;
        note.say_tick = note.said_at[say] = h->tick;
    }
    memcpy(note.rate, h->rate, sizeof note.rate);
}

/* ---- 입력 스레드 ------------------------------------------------------------- */
/* 게임 도중에 키나 마우스를 썼다. 가만히 있는 사람에게 띄운 안내를 거둔다 */
/* 키를 눌렀다: 안내의 자판 그림이 빛나게 적어 둔다. 방향키는 같은 일을 하는 W A S D로 친다 */
#define KEY_LIT_MS 220               /* 누른 자판이 눌린 모양으로 남아 있는 시간 */
static void keys_note(int bit, int held)
{
    if (bit < 0 || bit >= 64) return;
    pthread_mutex_lock(&S.mu);
    if (held < 0) { S.keys_held &= ~((uint64_t)1 << bit); goto done; }   /* 뗐다 */
    if (held) S.keys_held |= (uint64_t)1 << bit;
    S.keys_tried |= (uint64_t)1 << bit;
    S.key_at[bit] = now_ms();
done:
    S.dirty = 1;
    pthread_cond_broadcast(&S.cv);
    pthread_mutex_unlock(&S.mu);
}

static void keys_note_event(const in_event_t *ev)
{
    if (ev->kind == IN_POINTER) { if (ev->flags & IN_F_CLICK) keys_note(KEY_BIT_CLICK, 0); return; }
    if (ev->kind != IN_KEY && ev->kind != IN_KEY_UP) return;
    /* 되풀이(누르고 있음)도 받아서 눌린 모양을 이어 간다. 뗀 것을 알려 주는 터미널은 누르는 동안 내내 빛난다 */
    int held = ev->kind == IN_KEY_UP ? -1 : ((ev->flags & IN_F_HELD) != 0), code = ev->code;
    switch (code) {
    case IN_K_LEFT:  code = 'A'; break;
    case IN_K_RIGHT: code = 'D'; break;
    case IN_K_UP:    code = 'W'; break;
    case IN_K_DOWN:  code = 'S'; break;
    }
    keys_note(keycap_code_bit(code), held);
}

/* 지금 눌려 있는 것으로 그릴 키와 눌러 본 키. S.mu를 잡은 채로 부른다 */
static keycap_press_t keys_now(void)
{
    keycap_press_t p = { S.keys_held, S.keys_tried };
    int64_t now = now_ms();
    for (int b = 0; b < 64; b++)
        if (S.key_at[b] && now - S.key_at[b] < KEY_LIT_MS) p.down |= (uint64_t)1 << b;
    return p;
}

static void note_input(void)
{
    pthread_mutex_lock(&S.mu);
    if (S.have_phase && S.ph.phase == PH_PLAY) {
        int64_t now = now_ms();
        if (now - S.input_at >= IDLE_MS) {           /* 안내가 떠 있었다. 바로 지운다 */
            S.dirty = 1;
            pthread_cond_broadcast(&S.cv);
        }
        S.input_at = now;
    }
    pthread_mutex_unlock(&S.mu);
}

/* 보스전에서 H: 키 안내를 켜고 끈다. 보스전이 아니면 0을 돌려주고 아무것도 하지 않는다 */
static int toggle_boss_help(void)
{
    int boss;
    pthread_mutex_lock(&S.mu);
    boss = S.have_phase && S.ph.phase == PH_BOSS;
    if (boss) {
        S.boss_help = !S.boss_help;
        S.dirty = 1;
        pthread_cond_broadcast(&S.cv);
    }
    pthread_mutex_unlock(&S.mu);
    return boss;
}

#define WATCH_AUTO_MS 3000           /* 미니게임의 오른쪽 위 칸이 TAB 없이도 저절로 다음으로 넘어가는 간격 */
static int64_t watch_at;             /* 그 칸이 마지막으로 바뀐 때(S.mu로 지킨다) */

/* 미니게임의 오른쪽 위 칸을 다음 것으로 넘긴다. S.mu를 잡은 채로 부른다 */
static void watch_step(void)
{
    int n = S.have_frame ? S.head.n_panes : 0, view = view_pane(&S.ph), w = S.watch;
    /* 다른 칸들을 차례로 돌고, 마지막 다음은 키보드 치는 초파리다. 픽셀 그림의 진행 화면에서는 그다음이 진행자(-1)이고
     * 진행자 다음이 첫 칸이다 */
    int art = atomic_load(&hd_play_art);
    if (art && w == WATCH_FLY) {
        S.watch = -1;
    } else {
        int next = (w == WATCH_FLY || (art && w < 0)) ? 0 : w + 1;
        while (next < n && next == view) next++;
        S.watch = next < n ? next : WATCH_FLY;
    }
    watch_at = now_ms();
}

static void next_watch(void)
{
    pthread_mutex_lock(&S.mu);
    if (S.have_phase && S.ph.phase == PH_BOSS) {     /* 보스전: 누구의 눈으로 볼지 바꾼다(내가 살아 있으면 쓰이지 않는다) */
        S.boss_watch = (S.boss_watch + 1) % BOSS_PLAYERS;
        S.dirty = 1;
        pthread_cond_broadcast(&S.cv);
        pthread_mutex_unlock(&S.mu);
        return;
    }
    watch_step();
    S.dirty = 1;
    pthread_cond_broadcast(&S.cv);
    pthread_mutex_unlock(&S.mu);
}

/* 화면(그림)이 터미널에서 차지하는 칸 수(가로) */
static int picture_cols(void)
{
    if (!gfx_sixel) return SCREEN_W * view_scale;
    int cw = term_caps()->cell_w;
    return (SCREEN_W * atomic_load(&hd_n) + cw - 1) / cw;
}

/* 그림(240n x 134n)에서 캔버스 화면(240x134)을 놓는 자리. 그림을 꽉 채우면 글자와 그림이 너무 커서, 60%의 배율로
 * 가운데에 놓는다(2400x1340에서 글자 한 줄이 72픽셀). k는 캔버스의 픽셀 하나가 몇 픽셀인가 */
static void canvas_place(int n, int *k, int *ox, int *oy)
{
    *k = (n * 6 + 5) / 10 > 0 ? (n * 6 + 5) / 10 : 1;
    *ox = (SCREEN_W * n - SCREEN_W * *k) / 2;
    *oy = (SCREEN_H * n - SCREEN_H * *k) / 2;
}

/* 터미널 글자 칸을 전체 화면(240x134)의 픽셀로 바꾼다. 화면 밖이면 0 */
static int cell_to_screen(int cols, int rows, int cell_x, int cell_y, int *sx, int *sy)
{
    if (!gfx_sixel) return present_cell_to_screen_scaled(cols, rows, view_scale, cell_x, cell_y, sx, sy);
    int n = atomic_load(&hd_n), px, py;
    image_t size = { SCREEN_W * n, SCREEN_H * n, NULL };
    const term_caps_t *tc = term_caps();
    if (!sixel_cell_to_pixel(&size, cols, rows, tc->cell_w, tc->cell_h, cell_x, cell_y, &px, &py)) return 0;
    if (atomic_load(&hd_play_art)) {                 /* 진행 화면의 픽셀 그림: 내 칸의 자리가 다르다. 서버가 아는 자리로 바꾼다 */
        int x, y;
        return art_play_pane_xy(size.w, size.h, px, py, &x, &y) && compose_pane_to_screen(x, y, sx, sy);
    }
    int k, ox, oy;
    canvas_place(n, &k, &ox, &oy);
    if (px < ox || py < oy || px >= ox + SCREEN_W * k || py >= oy + SCREEN_H * k) return 0;
    *sx = (px - ox) / k;
    *sy = (py - oy) / k;
    return 1;
}

static void jump_predict(void);      /* 아래 "뛰어오르기"에 있다 */

/* 보스전의 시선. 입력 스레드만 쓴다(방향 자체인 S.look_ang은 S.mu로 지킨다) */
static struct {
    int last_cx;                 /* 마지막으로 본 마우스의 칸(가로). 모르면 -1 */
    int edge;                    /* 마우스가 화면의 왼쪽 끝에 있으면 -1, 오른쪽 끝이면 1, 아니면 0 */
    int64_t edge_at;             /* 끝에 있어서 도는 양을 마지막으로 더한 시각 */
    double frac;                 /* 방향에 아직 더하지 못한 1 미만의 나머지 */
    int unsent;                  /* 서버에 알리지 않은 변화가 있다 */
    int64_t sent_at;
} look = { .last_cx = -1 };
/* 설정 화면의 마우스 감도(ui/prefs.c)가 정한 배율. 터미널의 마우스가 움직인 만큼 도는 각도와 화면 끝에서 도는 빠르기에
 * 곱한다(마우스 장치는 mouse_gain에 곱한다). 입장 화면이 끝날 때 정하고 그 뒤로는 바뀌지 않는다 */
static double look_scale = 1.0;

static int paused_now(void);

/* 내 시선을 d만큼(65536이 한 바퀴, 양수가 오른쪽) 돌린다. 싸우는 중이고 내가 살아 있을 때만 돈다(키 안내가 떠 있을
 * 때는 돌지 않는다). 돌았으면 1을 돌려준다 */
static int look_turn(double d)
{
    int ok = 0;
    pthread_mutex_lock(&S.mu);
    int me = (S.ph.me >= 0 && S.ph.me < PROTO_SEATS) ? S.ph.pane_of[S.ph.me] : -1;
    if (S.have_phase && S.ph.phase == PH_BOSS && S.have_boss && S.have_look && !S.boss_help && S.boss.tick > 0 &&
        S.boss.outcome == BOSS_GOING && me >= 0 && me < S.boss.n_players && me < BOSS_PLAYERS && S.boss.p[me].alive &&
        !paused_now()) {
        double a = (double)S.look_ang + d + look.frac, whole = floor(a);
        look.frac = a - whole;
        S.look_ang = (uint16_t)((long long)whole & 0xffff);
        S.dirty = 1;
        pthread_cond_broadcast(&S.cv);
        look.unsent = 1;
        ok = 1;
    }
    pthread_mutex_unlock(&S.mu);
    return ok;
}

/* 바뀐 시선을 서버에 알린다. 너무 자주 보내지 않되, now가 1이면(키나 클릭을 보내기 직전) 바로 보낸다. 0이면 성공 */
static int look_send(int now)
{
    if (!look.unsent || (!now && now_ms() - look.sent_at < LOOK_SEND_MS)) return 0;
    pthread_mutex_lock(&S.mu);
    input_msg_t m = { .kind = INPUT_LOOK, .code = S.look_ang };
    pthread_mutex_unlock(&S.mu);
    look.unsent = 0;
    look.sent_at = now_ms();
    return net_send(MSG_INPUT, 0, 0, &m, sizeof m);
}

static int send_boss_key(uint16_t code)
{
    input_msg_t m = { .kind = IN_KEY, .code = code };
    if (look_send(1) != 0) return -1;                /* 무기는 지금 보는 방향으로 써야 한다 */
    return net_send(MSG_INPUT, 0, 0, &m, sizeof m);
}

/* ---- 누르고 있는 이동 키 ----------------------------------------------------------------
 * 터미널이 키의 누름과 뗌을 따로 알려 주면(Windows Terminal, ui/term.c가 켠다) 보스전의 이동 키는 여기서 직접
 * 되풀이한다: 눌려 있는 동안 HELD_MS마다 그 키를 서버에 보낸다. 그러면
 *   - 누르자마자 쉬지 않고 걷는다(터미널의 되풀이는 처음에 0.25~0.5초 쉬었다가 시작한다)
 *   - 다른 키를 눌러도 걷던 것이 끊기지 않는다(터미널은 마지막에 누른 키만 되풀이한다). W를 누른 채 스페이스로
 *     뛰고 내려서도 계속 걷는다
 *   - W와 D를 같이 누르면 비스듬히 간다
 * 알려 주지 않는 터미널에서는 이 표가 늘 비어 있고, 전처럼 터미널의 되풀이가 그대로 서버로 간다.
 * 창이 뒤로 가면 뗀 것을 받지 못하므로 그때는 모두 뗀 것으로 친다(IN_BLUR). 입력 스레드만 쓴다 */
#define HELD_MS 30
static struct { int on[4], shift; int64_t next_at; } held;      /* on: w, a, s, d */

/* 일시 정지 중인가(include/protocol.h의 PAUSE_*: 멈춰 있거나 곧 계속한다). 그동안은 조작음과 시선을 쓰지 않는다.
 * S.mu를 잡은 채로 부른다 */
static int paused_now(void)
{
    return S.have_phase && (S.ph.pause & (PAUSE_ON | PAUSE_RESUME)) != 0;
}

/* 보스전에서 내가 걸을 수 있는가(발소리를 낼까). *sneak은 살금살금을 켜 두었는가. S.mu를 잡지 않은 채로 부른다 */
static int boss_can_walk(int *sneak)
{
    pthread_mutex_lock(&S.mu);
    int me = (S.have_phase && S.ph.me >= 0 && S.ph.me < PROTO_SEATS) ? S.ph.pane_of[S.ph.me] : -1;
    int ok = S.have_phase && S.ph.phase == PH_BOSS && S.have_boss && !S.boss_help && S.boss.tick > 0 &&
             S.boss.outcome == BOSS_GOING && me >= 0 && me < S.boss.n_players && me < BOSS_PLAYERS &&
             S.boss.p[me].alive && !paused_now();
    *sneak = ok && S.boss.p[me].sneak;
    pthread_mutex_unlock(&S.mu);
    return ok;
}

/* 미니게임에서 내가 뛰는 중인가(조작음을 낼까). S.mu를 잡지 않은 채로 부른다 */
static int play_can_act(void)
{
    pthread_mutex_lock(&S.mu);
    int pane = (S.have_phase && S.ph.me >= 0 && S.ph.me < PROTO_SEATS) ? S.ph.pane_of[S.ph.me] : -1;
    int ok = S.have_phase && S.ph.phase == PH_PLAY && S.have_frame && pane >= 0 && pane < S.head.n_panes &&
             (S.head.state[pane] & FRAME_STATE_MASK) == STAGE_PLAYING && !S.frame_fast && !paused_now();
    pthread_mutex_unlock(&S.mu);
    return ok;
}

/* 이동 키이면 눌렸는지를 적고 1을 돌려준다 */
static int held_set(uint16_t code, int on, int shift)
{
    static const char keys[] = "wasd";
    for (int i = 0; i < 4; i++)
        if (code == (uint16_t)keys[i] || code == (uint16_t)(keys[i] - 32)) {
            held.on[i] = on;
            if (on) held.shift = shift;
            return 1;
        }
    return 0;
}

/* 눌려 있는 이동 키를 때가 되면 서버에 보낸다. 보내지 못하면 -1 */
static int held_send(void)
{
    static const char keys[] = "wasd";
    int64_t now = now_ms();
    if (now < held.next_at || !(held.on[0] | held.on[1] | held.on[2] | held.on[3])) return 0;
    held.next_at = now + HELD_MS;
    if (look_send(1) != 0) return -1;
    int sneak;
    if (boss_can_walk(&sneak)) snd_cue_boss_step(sneak || held.shift);   /* 걷는 발소리(걸음의 박자에 한 번) */
    for (int i = 0; i < 4; i++) {
        if (!held.on[i]) continue;
        input_msg_t m = { .kind = IN_KEY, .flags = (uint8_t)(held.shift ? IN_F_SHIFT : 0),
                          .code = (uint16_t)(held.shift ? keys[i] - 32 : keys[i]) };
        if (net_send(MSG_INPUT, 0, 0, &m, sizeof m) != 0) return -1;
    }
    return 0;
}

/* 살금살금은 Shift를 누른 채 움직이는 동안만이다(boss/sneak_want.h). 바라는 상태가 받은 상태와 다르면 서버의
 * 켜고 끄는 키('c')를 보내 맞춘다. 사람이 누른 C는 서버로 올리지 않는다. 입력 스레드만 쓴다. 보내지 못하면 -1 */
static sneak_want_t sneak_w;

static int sneak_send(void)
{
    int have, can = boss_can_walk(&have);
    int64_t now = now_ms();
    int want = sneak_want(&sneak_w, held.on[0] | held.on[1] | held.on[2] | held.on[3], held.shift, now);
    return sneak_want_sync(&sneak_w, want, can, have, now) ? send_boss_key('c') : 0;
}

/* ---- 마우스를 장치에서 직접 읽기(--mouse-dev=/dev/input/eventN) -------------------------------
 * 터미널이 알려 주는 마우스는 글자 칸 단위라서, 글자가 크면 시선이 뚝뚝 끊겨 돈다. 리눅스는 입력 장치를
 * /dev/input/event* 파일로 내놓는다. 그 파일을 읽으면 마우스가 보낸 그대로의 움직임(struct input_event:
 * 종류, 번호, 값)이 온다. 가로로 움직인 양(EV_REL, REL_X)을 보스전의 시선에 바로 쓴다. 왼쪽 버튼은 무기 쓰기,
 * 오른쪽 버튼은 막기, 휠은 다음 무기다.
 * 그 파일은 보통 root나 input 그룹만 읽을 수 있다(sudo usermod -aG input 사용자). WSL에는 이 장치가 없어서
 * 리눅스로 부팅한 컴퓨터에서만 된다. 열지 못하면 알리고 터미널의 마우스를 그대로 쓴다.
 * 입력 스레드가 터미널과 같이 poll로 지켜본다 */
static int mouse_fd = -1;
static double mouse_gain = 65536.0 / 2400.0;         /* 마우스가 2400만큼 움직이면 한 바퀴 돈다(--mouse-turn=N, 마우스 감도) */

static void mouse_open(const char *path)
{
    char name[96] = "?";
    unsigned long rel[(REL_MAX / (8 * sizeof(unsigned long))) + 1];
    mouse_fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (mouse_fd < 0) {
        fprintf(stderr, "마우스 장치 %s 을 열 수 없습니다(%s). 터미널의 마우스를 씁니다\n", path, strerror(errno));
        return;
    }
    /* 장치의 이름과, 가로 움직임을 보내는 장치인지 물어본다. 장치 파일이 아니면(검사용 파이프) 묻지 못하고 그대로 쓴다 */
    memset(rel, 0, sizeof rel);
    if (ioctl(mouse_fd, EVIOCGNAME(sizeof name - 1), name) >= 0 && ioctl(mouse_fd, EVIOCGBIT(EV_REL, sizeof rel), rel) >= 0 &&
        !(rel[REL_X / (8 * sizeof(unsigned long))] & (1UL << (REL_X % (8 * sizeof(unsigned long)))))) {
        fprintf(stderr, "장치 %s (%s)는 마우스가 아닙니다(가로 움직임을 보내지 않습니다). 터미널의 마우스를 씁니다\n", path, name);
        close(mouse_fd);
        mouse_fd = -1;
        return;
    }
    fprintf(stderr, "마우스 장치: %s (%s)\n", path, name);
}

/* 장치가 보낸 사건을 있는 대로 읽어 쓴다. 보스전일 때만 쓰고, 아닐 때는 읽어서 버린다(쌓이지 않게) */
static int mouse_read(int boss)
{
    struct input_event ev[32];
    int moved = 0, bad = 0;
    for (;;) {
        ssize_t n = read(mouse_fd, ev, sizeof ev);
        if (n < 0 && errno == EINTR) continue;
        if (n == 0 || (n < 0 && errno != EAGAIN)) {          /* 장치가 뽑혔다 */
            close(mouse_fd);
            mouse_fd = -1;
            break;
        }
        if (n < (ssize_t)sizeof ev[0]) break;
        for (int i = 0; boss && i < (int)(n / (ssize_t)sizeof ev[0]); i++) {
            if (ev[i].type == EV_REL && ev[i].code == REL_X) moved += ev[i].value;
            else if (ev[i].type == EV_REL && ev[i].code == REL_WHEEL && ev[i].value != 0) bad |= send_boss_key('f');
            else if (ev[i].type == EV_KEY && ev[i].code == BTN_LEFT && ev[i].value == 1) bad |= send_boss_key('e');
            else if (ev[i].type == EV_KEY && ev[i].code == BTN_RIGHT && ev[i].value == 1) bad |= send_boss_key('r');
        }
    }
    if (moved != 0) {
        look_turn((double)moved * mouse_gain);
        bad |= look_send(1);
    }
    return bad;
}

/* ---- 에어팟의 머리 움직임 ------------------------------------------------------------------
 * 에어팟 프로의 센서를 블루투스 소켓(L2CAP)으로 직접 읽어(ui/airpods.c), 고개를 좌우로 돌린 만큼 보스전의 시선을
 * 돌린다. 고개는 양쪽으로 60도쯤만 돌아가므로 배율을 곱한다(기본 3: 60도를 돌리면 반 바퀴. --airpods-gain=N으로
 * 음수를 주면 방향이 뒤집힌다). 마우스와 같이 쓸 수 있다. 입력 스레드가 터미널, 마우스 장치와 같이 poll로 지켜본다.
 * 귀에서 빼면 에어팟이 표본을 멈추고, 다시 꽂으면 이어서 온다.
 *
 * 연결은 입장 화면이 한다(pods: 찾기, 짝짓기, 통로 열기. ui/pods_setup.c). 입장할 때 열린 통로를 pods_fd로 넘겨받고
 * 그 뒤로는 입력 스레드만 읽는다. 입장 화면 없이 바로 접속할 때(--no-title)와 --airpods-test는 pods_open이 직접 연다 */
static int pods_fd = -1;
static double pods_gain = PODS_GAIN_DEFAULT;
static airpods_yaw_t pods_yaw;
static pods_setup_t pods;
static char pods_save[512];              /* 연결한 에어팟을 적어 두는 파일: ~/.ssp_airpods */
/* 미니게임에서는 고개 움직임을 키로 바꿔 올린다(ui/headkeys.c): 돌리면 A D, 숙이면 S, 들면 W. 스테이지는 키보드로 누른 것과
 * 구별하지 못한다. 숙인 각도를 재려면 숙이는 쪽을 한 번 배워야 하는데(pods_nod), 그것은 에어팟 화면에서 한다.
 * 설정 화면의 "고개로 움직이기"를 끄면 바꾸지 않는다(보스전에서 고개로 시선을 돌리는 것은 그대로다) */
static airpods_nod_t pods_nod;
static headkeys_t pods_keys;

/* ---- 설정(ui/prefs.c) ----------------------------------------------------------------------
 * 이름은 방 화면의 것(room), 고개 감도는 에어팟 화면의 배율(pods)을 그대로 쓰고, 마우스 감도와 고개로 움직이기만
 * ~/.ssp_prefs 에 따로 적는다 */
static prefs_t prefs;
static char prefs_path[512];

/* ---- 방 만들기와 방 참가(ui/room.c) ---------------------------------------------------------
 * 입장 화면에서 서버를 띄우고 방 번호로 찾아 들어간다. 띄운 서버와 연 포트는 프로그램이 끝날 때 정리한다 */
static room_t room;
static char room_server[4200];           /* 띄울 서버: 이 실행 파일 옆의 server */
static char room_name_path[512];         /* 이름을 적어 두는 파일: ~/.ssp_name */
static char room_host[64];               /* 화면에서 고른 서버의 주소 */

/* 고른 방에 붙어 본다. 붙으면 1, 못 붙으면 방 화면에 알리고 0: 프로그램을 끝내지 않고 그 화면에 그대로 있다(전에는
 * 여기서 못 붙으면 게임이 꺼졌다). 붙어 본 소켓은 바로 닫는다: 이 뒤에 에어팟을 기다리는 시간이 있을 수 있고, 서버는
 * 붙은 뒤 3초 안에 인사(HELLO)가 없으면 끊는다. 진짜 접속은 인사를 바로 보낼 수 있을 때 main이 새로 한다 */
static int room_enter(const char **host, int *port)
{
    snprintf(room_host, sizeof room_host, "%s", room.go_host);
    int fd = connect_to(room_host, room.go_port);
    if (fd < 0) {
        snprintf(room.note, sizeof room.note, "그 방에 들어가지 못했어요. 다시 해 봐요");
        return 0;
    }
    close(fd);
    *host = room_host;
    *port = room.go_port;
    return 1;
}

static void room_end(void)
{
    room_shutdown(&room);
}

/* 방을 만드는 컴퓨터에 진짜 뇌의 자료(data/brain.bin)가 없으면 뒤에서 받아 둔다(이 실행 파일 옆의 brain_data,
 * tools/brain_data.c. 모두 126MB쯤).
 * 몇 분 걸리므로 기다리지 않는다: 이번 방은 서버가 규칙으로 움직이는 뇌로 바꿔 띄우고, 다 받은 뒤에 만드는 방부터
 * 진짜 뇌가 돈다. 받는 프로세스는 이 프로그램과 떼어 놓아서(두 번 fork, setsid) 게임을 꺼도 끝까지 받고,
 * flock으로 한 번에 하나만 돌게 한다. 기록은 build/logs/brain_data.log */
static void brain_fetch_start(void)
{
    static int started;
    static char tool[4200];
    if (started || access("data/brain.bin", F_OK) == 0) return;
    ssize_t len = readlink("/proc/self/exe", tool, sizeof tool - 16);
    char *slash = len > 0 ? (tool[len] = '\0', strrchr(tool, '/')) : NULL;
    if (!slash) return;
    strcpy(slash + 1, "brain_data");
    if (access(tool, X_OK) != 0) return;
    started = 1;
    mkdir("data", 0755);
    pid_t pid = fork();
    if (pid < 0) return;
    if (pid > 0) { while (waitpid(pid, NULL, 0) < 0 && errno == EINTR) { } return; }
    if (fork() != 0) _exit(0);                       /* 손자만 남긴다: 이 프로그램이 거둘 자식이 아니게 된다 */
    setsid();
    int in = open("/dev/null", O_RDONLY), out = open("build/logs/brain_data.log", O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (in < 0 || out < 0) _exit(1);
    dup2(in, STDIN_FILENO);
    dup2(out, STDOUT_FILENO);
    dup2(out, STDERR_FILENO);
    for (int fd = 3; fd < 256; fd++) close(fd);      /* 터미널, 소켓을 물려받지 않게 */
    /* 한 번에 하나만: 잠금 파일에 flock을 건다. 이미 누가 잡고 있으면(받는 중) 그만둔다. 잡은 fd는 O_CLOEXEC 없이
     * 열어서 exec 뒤의 brain_data에 그대로 넘어간다: 잠금은 brain_data가 끝날 때 풀린다 */
    int lock = open("data/.brain_fetch.lock", O_RDONLY | O_CREAT, 0644);
    if (lock < 0 || flock(lock, LOCK_EX | LOCK_NB) != 0) _exit(1);
    execl(tool, tool, (char *)NULL);
    _exit(127);
}

/* 방 화면을 쓸 준비: 서버 실행 파일의 자리(이 실행 파일과 같은 폴더), 이름 파일, 옵션으로 받은 주소와 이름 */
static void room_setup(const char *host, int port, const char *name)
{
    ssize_t n = readlink("/proc/self/exe", room_server, sizeof room_server - 8);
    char *slash = n > 0 ? (room_server[n] = '\0', strrchr(room_server, '/')) : NULL;
    if (slash) strcpy(slash + 1, "server");
    else snprintf(room_server, sizeof room_server, "build/dev/server");
    const char *home = getenv("HOME");
    if (home && home[0]) snprintf(room_name_path, sizeof room_name_path, "%s/.ssp_name", home);
    mkdir("build", 0755);
    mkdir("build/logs", 0755);
    room_hooks_t hooks = { .server = room_server, .server_log = "build/logs/server.log",
                           .name_path = room_name_path[0] ? room_name_path : NULL,
                           .preset_host = strcmp(host, "127.0.0.1") != 0 ? host : NULL,
                           .wsl = wslbt_is_wsl(), .port = port };
    room_init(&room, &hooks);
    /* 옵션으로 받은 이름은 이번에만 쓰고 적어 두지는 않는다. PLAYER는 이름을 주지 않았을 때의 값이다 */
    if (name && strcmp(name, "PLAYER") != 0) utf8_copy(room.name, sizeof room.name, name);
    atexit(room_end);
}

static void pods_close(void)
{
    if (pods_fd < 0) return;
    airpods_stop(pods_fd);
    close(pods_fd);
    pods_fd = -1;
}

/* 윈도우에서 넘겨받은 블루투스 어댑터가 있으면 돌려준다(WSL). 끝날 때 한 번. 넘겨받지 않았으면 아무것도 하지 않는다
 * (남이 붙여 둔 것은 떼지 않는다). 끝내는 길은 모두 여기를 지난다: 보통의 끝과 Q, 나가기는 exit의 정리로, 창 닫힘(SIGHUP)과
 * kill(SIGTERM), Ctrl+C(SIGINT)는 stop_hook이 표시만 세우고 화면 루프가 보통의 길로 나가게 한다. 돌려준 뒤 터미널에 알린다 */
static void pods_giveback(void)
{
    int held = pods_setup_holding(&pods) || pods.wsl.step == WSLBT_ATTACH;
    pods_setup_giveback(&pods);
    if (held) {
        printf("블루투스 어댑터를 윈도우에 돌려줬습니다. 블루투스 헤드셋을 다시 연결할 수 있어요\n");
        fflush(stdout);
    }
}

/* 입장 화면에 보일 에어팟의 상태(ui/hd.h의 ART_PODS_*) */
static int title_pods(void)
{
    if (pods_setup_holding(&pods)) return ART_PODS_HOLD;
    if (pods.stage == PODS_LIVE) return ART_PODS_LIVE;
    return pods_setup_waiting(&pods) ? ART_PODS_WAIT : ART_PODS_NONE;
}

/* 통로를 열고 센서를 켠다. 터미널을 바꾸기 전에 불러서 안내가 보이게 한다. 못 열면 알리고 없는 채로 간다 */
static void pods_open(const char *addr)
{
    char err[200];
    printf("에어팟(%s)에 접속하는 중...\n", addr);
    pods_fd = airpods_open(addr, err, sizeof err);
    if (pods_fd >= 0 && airpods_start(pods_fd, 20000) != 0) {        /* 1초에 50번 */
        snprintf(err, sizeof err, "센서를 켜는 요청을 보내지 못했습니다");
        close(pods_fd);
        pods_fd = -1;
    }
    if (pods_fd < 0) { printf("에어팟을 쓸 수 없습니다: %s. 마우스와 키보드로 합니다\n", err); return; }
    printf("에어팟에 접속했습니다. 귀에 꽂고 고개를 돌리면 보스전의 시선이 돕니다\n");
    atexit(pods_close);
}

/* 와 있는 패킷을 모두 읽는다. 보스전(boss)이면 고개가 돈 만큼 시선을 돌리고, 미니게임을 하는 중(play)이면 고개 움직임을
 * 키로 바꿔 서버에 올린다(설정에서 고개로 움직이기를 껐으면 부르는 쪽이 play를 0으로 준다).
 * 둘 다 아닐 때도 읽는다(쌓이지 않게, 그리고 앞 표본의 시각을 알고 있어야 하므로).
 * 서버에 올리지 못했으면 0이 아닌 값을 돌려준다 */
static int pods_read(int boss, int play)
{
    uint8_t pkt[AIRPODS_MTU];
    double deg = 0.0;
    int bad = 0;
    if (!play) memset(&pods_keys, 0, sizeof pods_keys);  /* 게임이 시작할 때 보고 있는 쪽이 가운데다 */
    for (;;) {
        ssize_t n = recv(pods_fd, pkt, sizeof pkt, 0);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0 && errno == EAGAIN) break;
        if (n <= 0) {                                    /* 접속이 끊겼다(케이스에 넣음, 멀어짐) */
            close(pods_fd);
            pods_fd = -1;
            break;
        }
        airpods_sample_t s;
        if (!airpods_parse(pkt, (size_t)n, &s)) continue;
        double dt = pods_yaw.have ? (double)(int64_t)(s.t_ns - pods_yaw.last_ns) / 1e9 : 0.0, turn = airpods_yaw(&pods_yaw, &s);
        double pitch = airpods_nod(&pods_nod, &s);
        deg += turn;
        if (!play) continue;
        uint16_t keys[HEADKEYS_MAX];
        int n_keys = headkeys_step(&pods_keys, turn, pitch, dt > 0.0 && dt < 0.25 ? dt : 0.0, now_ms(), keys);
        for (int i = 0; i < n_keys; i++) {
            input_msg_t m = { .kind = IN_KEY, .code = keys[i] };
            bad |= net_send(MSG_INPUT, 0, 0, &m, sizeof m);
            note_input();
        }
    }
    if (boss && deg != 0.0) look_turn(deg * 65536.0 / 360.0 * pods_gain);
    return bad;
}

/* --airpods-test: 게임 없이 5초 동안 받은 것을 찍는다. 처음 연결했을 때 값이 오는지, 어느 쪽이 오른쪽인지 본다 */
static int pods_test(void)
{
    uint8_t pkt[AIRPODS_MTU];
    int packets = 0, samples = 0;
    double total = 0.0;
    if (pods_fd < 0) return 1;
    printf("5초 동안 받습니다. 고개를 오른쪽으로 돌려 보세요(오른쪽이 양수여야 합니다)\n");
    for (int64_t end = now_ms() + 5000; now_ms() < end;) {
        struct pollfd pf = { pods_fd, POLLIN, 0 };
        if (poll(&pf, 1, 100) <= 0) continue;
        ssize_t n = recv(pods_fd, pkt, sizeof pkt, 0);
        if (n < 0 && (errno == EINTR || errno == EAGAIN)) continue;
        if (n <= 0) { printf("접속이 끊겼습니다\n"); break; }
        packets++;
        airpods_sample_t s;
        if (!airpods_parse(pkt, (size_t)n, &s)) continue;
        total += airpods_yaw(&pods_yaw, &s);
        if (samples++ % 10 == 0)
            printf("회전 %6d %6d %6d  중력 %6d %6d %6d  자세 %6d %6d %6d  돈 각도 %+7.1f도\n", s.gyro[0], s.gyro[1], s.gyro[2],
                   s.grav[0], s.grav[1], s.grav[2], s.att[0], s.att[1], s.att[2], total);
    }
    printf("받은 패킷 %d개, 그중 움직임 표본 %d개, 오른쪽으로 돈 각도의 합 %+.1f도\n", packets, samples, total);
    if (samples == 0) printf("표본이 없습니다. 에어팟을 귀에 꽂았는지 확인하세요\n");
    return samples > 0 ? 0 : 1;
}

/* ESC 키(입력 스레드). 3D 싸움의 키 안내가 떠 있으면 닫는다. 미니게임과 추격의 진행, 3D 싸움에서는 일시 정지와 계속이다:
 * 서버에는 전처럼 P로 올린다(통신 규격은 그대로. 서버가 혼자인지, 진행 중인지 따진다). 그 밖의 단계에서는 쓰지 않는다.
 * 보내지 못하면 -1 */
static int esc_key(int boss, int play)
{
    pthread_mutex_lock(&S.mu);
    int help = boss && S.boss_help;
    pthread_mutex_unlock(&S.mu);
    if (help) { toggle_boss_help(); return 0; }
    if (!boss && !play) return 0;
    input_msg_t m = { .kind = IN_KEY, .code = 'p' };
    return net_send(MSG_INPUT, 0, 0, &m, sizeof m);
}

static void *input_main(void *arg)
{
    uint8_t buf[512];
    size_t len = 0;
    int64_t pinged = 0;
    in_esc_t esc = { 0 };                            /* 혼자 남은 0x1b가 ESC 키인지 시간으로 가른다(ui/input.c) */
    (void)arg;
    for (;;) {
        struct pollfd pf = { STDIN_FILENO, POLLIN, 0 };
        /* 가만히 있어도 서버가 끊지 않게 2초마다 알린다. 소켓에 쓰는 것은 이 스레드뿐이다 */
        if (now_ms() - pinged >= 2000) {
            pinged = now_ms();
            if (net_send(MSG_PING, 0, 0, NULL, 0) != 0) { quit_with("서버와의 접속이 끊겼습니다"); return NULL; }
        }
        pthread_mutex_lock(&S.mu);
        int quit = S.quit, boss = S.have_phase && S.ph.phase == PH_BOSS, play = S.have_phase && S.ph.phase == PH_PLAY;
        pthread_mutex_unlock(&S.mu);
        if (quit) return NULL;
        if (!boss) {
            look.last_cx = -1;
            look.edge = 0;
            memset(&held, 0, sizeof held);
            sneak_want_reset(&sneak_w);
        } else {
            if (held_send() != 0 || sneak_send() != 0) { quit_with("서버와의 접속이 끊겼습니다"); return NULL; }
            /* 마우스가 화면 끝에 있는 동안은 계속 돈다. 그리고 바뀐 시선을 서버에 알린다 */
            if (look.edge) {
                int64_t now = now_ms();
                double dt = (double)(now - look.edge_at) / 1000.0;
                look.edge_at = now;
                if (dt > 0.0) look_turn((double)look.edge * LOOK_EDGE_RATE * look_scale * (dt > 0.1 ? 0.1 : dt));
            }
            if (look_send(0) != 0) { quit_with("서버와의 접속이 끊겼습니다"); return NULL; }
        }
        /* 장치가 없으면 fd가 -1이라 poll이 건너뛴다 */
        struct pollfd pfs[3] = { pf, { mouse_fd, POLLIN, 0 }, { pods_fd, POLLIN, 0 } };
        int wait_ms = boss ? 15 : 100;
        if (len == 1 && buf[0] == 0x1b && wait_ms > IN_ESC_MS / 2) wait_ms = IN_ESC_MS / 2;   /* ESC 키인지 곧 가른다 */
        int ready = poll(pfs, 3, wait_ms);
        int esc_due = input_esc_alone(&esc, buf, len, now_ms());
        /* 표본이 오지 않아도 돌린 채로 있는 고개의 키는 되풀이돼야 하지만, 표본은 1초에 50번 오므로 따로 챙기지 않는다 */
        if (ready <= 0 && !esc_due) continue;
        if (ready > 0) {
            if (mouse_fd >= 0 && pfs[1].revents) mouse_read(boss);
            if (pods_fd >= 0 && pfs[2].revents && pods_read(boss, play && prefs.head_keys) != 0) { quit_with("서버와의 접속이 끊겼습니다"); return NULL; }
        }
        ssize_t r = ready > 0 && (pfs[0].revents & POLLIN) ? read(STDIN_FILENO, buf + len, sizeof buf - len) : 0;
        if (r > 0) { len += (size_t)r; esc_due = 0; }    /* 뒤따르는 바이트가 왔다: 제어 문자열의 앞이었다 */
        if (r <= 0 && !esc_due) continue;

        in_event_t ev;
        size_t used;
        int lone = esc_due && len == 1 && buf[0] == 0x1b;
        while (len > 0 && (lone || input_parse(buf, len, &ev, &used))) {
            if (lone) { ev = (in_event_t){ .kind = IN_KEY, .code = 0x1b }; used = 1; lone = 0; }
            memmove(buf, buf + used, len - used);
            len -= used;
            if (ev.kind == IN_BLUR) { memset(&held, 0, sizeof held); sneak_want_reset(&sneak_w); continue; }   /* 창이 뒤로 갔다: 모두 뗀 것으로 친다 */
            keys_note_event(&ev);
            if (ev.kind == IN_KEY_UP) { held_set(ev.code, 0, 0); continue; }
            if (ev.kind == IN_KEY && ev.code == 3) { quit_with(""); return NULL; }
            if (ev.kind == IN_KEY && (ev.code == 'q' || ev.code == 'Q')) {
                /* Q는 W, A의 바로 옆이라 게임을 하다가 잘못 누르기 쉽다. 미니게임과 보스전에서는 1.5초 안에 두 번 눌러야
                 * 나간다. 로비처럼 키를 급하게 누르지 않는 곳에서는 전처럼 한 번에 나간다 */
                static int64_t q_at;
                int64_t now = now_ms();
                if (!(boss || play) || (!(ev.flags & IN_F_REPEAT) && now - q_at <= 1500 && q_at != 0)) { quit_with(""); return NULL; }
                if (!(ev.flags & IN_F_REPEAT)) q_at = now;
                continue;
            }
            if (ev.kind == IN_KEY && ev.code == 0x1b) {     /* ESC: 키 안내 닫기, 아니면 일시 정지와 계속(esc_key) */
                if (!(ev.flags & IN_F_REPEAT) && esc_key(boss, play) != 0) { quit_with("서버와의 접속이 끊겼습니다"); return NULL; }
                continue;
            }
            if (ev.kind == IN_KEY && ev.code == '\t') { next_watch(); continue; }
            if (ev.kind == IN_KEY && (ev.code == 'm' || ev.code == 'M')) { snd_mute_toggle(); continue; }   /* 소리 켜고 끄기 */
            if (ev.kind == IN_KEY && (ev.code == 'h' || ev.code == 'H') && toggle_boss_help()) continue;
            if (boss && ev.kind == IN_POINTER) {
                /* 보스전의 마우스는 서버로 올리지 않고 여기서 쓴다. 가로로 움직인 칸 수가 시선이 도는 양이고,
                 * 왼쪽 버튼은 무기 쓰기(E), 오른쪽 버튼은 막기(R), 휠은 다음 무기(F)다 */
                int cols = 0, rows = 0;
                term_size(&cols, &rows);
                int cw = picture_cols(), x = ev.x - (cols - cw) / 2, zone = (int)((double)cw * LOOK_EDGE);
                if (zone < 2) zone = 2;
                if (look.last_cx >= 0 && ev.x != look.last_cx)
                    look_turn((double)(ev.x - look.last_cx) * LOOK_SPAN * look_scale / (double)cw);
                look.last_cx = ev.x;
                int edge = x < zone ? -1 : (x >= cw - zone ? 1 : 0);
                if (edge != look.edge) { look.edge = edge; look.edge_at = now_ms(); }
                int bad = 0;
                if (ev.flags & IN_F_CLICK) bad = send_boss_key('e');
                else if (ev.flags & IN_F_RCLICK) bad = send_boss_key('r');
                else if (ev.flags & (IN_F_WHEEL_UP | IN_F_WHEEL_DOWN)) bad = send_boss_key('f');
                if (bad != 0) { quit_with("서버와의 접속이 끊겼습니다"); return NULL; }
                continue;
            }
            if (boss && ev.kind == IN_KEY && (ev.code == IN_K_LEFT || ev.code == IN_K_RIGHT)) {
                /* 보스전의 방향키 좌우: 마우스 없이 시선을 한 칸씩 돌린다 */
                look_turn(ev.code == IN_K_LEFT ? -(double)LOOK_KEY_STEP : (double)LOOK_KEY_STEP);
                if (look_send(1) != 0) { quit_with("서버와의 접속이 끊겼습니다"); return NULL; }
                continue;
            }
            if (boss && ev.kind == IN_KEY && (ev.code == 'c' || ev.code == 'C')) continue;   /* 살금살금은 Shift로 한다(sneak_send) */
            if (boss && ev.kind == IN_KEY && !(ev.flags & IN_F_HELD)) sneak_want_key(&sneak_w, ev.code, now_ms());
            if (boss && ev.kind == IN_KEY && (ev.flags & IN_F_HELD) && held_set(ev.code, 1, (ev.flags & IN_F_SHIFT) != 0)) {
                if (ev.flags & IN_F_REPEAT) continue;        /* 눌려 있는 동안의 되풀이는 여기서 만든다(held_send) */
                held.next_at = now_ms() + HELD_MS;
            }
            if (boss && look_send(1) != 0) { quit_with("서버와의 접속이 끊겼습니다"); return NULL; }
            if (boss && ev.kind == IN_KEY && ev.code == ' ') jump_predict();     /* 뛰어오르기는 누른 순간부터 그린다 */
            int sneak;
            if (boss && ev.kind == IN_KEY && !(ev.flags & IN_F_HELD) && ev.code > 0 && ev.code < 128 && strchr("wasdWASD", ev.code) &&
                boss_can_walk(&sneak))
                snd_cue_boss_step(sneak || (ev.flags & IN_F_SHIFT));   /* 누름과 뗌을 알려 주지 않는 터미널의 걸음 */
            if (!boss && (ev.kind == IN_KEY || ev.kind == IN_POINTER)) note_input();
            if (play && ev.kind == IN_KEY && play_can_act()) {
                /* 내가 누른 키에 바로 그 게임의 동작 소리(ui/snd_cue.h). 방향키는 같은 일을 하는 W A S D로 친다 */
                int c = ev.code == IN_K_LEFT ? 'a' : ev.code == IN_K_RIGHT ? 'd' : ev.code == IN_K_UP ? 'w'
                      : ev.code == IN_K_DOWN ? 's' : (ev.code < 128 ? tolower(ev.code) : 0);
                if (c) snd_cue_key(c);
            }
            input_msg_t m = { .kind = ev.kind, .flags = (uint8_t)(ev.flags & 0x3f), .code = ev.code };
            if (ev.kind == IN_POINTER) {
                /* 터미널 글자 칸을 전체 화면의 픽셀로 바꿔서 올린다 */
                int cols = 0, rows = 0, sx, sy;
                term_size(&cols, &rows);
                if (!cell_to_screen(cols, rows, ev.x, ev.y, &sx, &sy)) continue;
                m.x = (int16_t)sx;
                m.y = (int16_t)sy;
            } else if (ev.kind != IN_KEY) {
                continue;
            }
            if (net_send(MSG_INPUT, 0, 0, &m, sizeof m) != 0) { quit_with("서버와의 접속이 끊겼습니다"); return NULL; }
        }
        if (len == sizeof buf) len = 0;              /* 해석할 수 없는 바이트가 가득 찼다 */
    }
}

/* ---- 그리기 ------------------------------------------------------------------ */
/* 보스전 화면. 그리는 일은 boss/boss_view.c가 한다. S.mu를 잡은 채로 부른다. */
static int ms_since(int64_t at) { return at ? (int)(now_ms() - at) : -1; }

/* ---- 뛰어오르기 --------------------------------------------------------------------- */
/* 뛰어오르기는 서버의 답을 기다리지 않고 키를 누른 순간부터 화면에 보인다. 서버는 다음 틱에야 뛰기 시작하고 그 상태가
 * 돌아오기까지 한두 틱이 더 걸려서, 기다렸다 그리면 누른 뒤 0.1초쯤 늦게 뛰는 것처럼 느껴진다. 높이도 상태가 오는
 * 1초에 20번이 아니라 프레임마다 시간에서 구해서 매끈하게 움직인다. 맞았는지의 판정은 서버가 한다.
 * 규칙의 수치(떠 있는 시간, 높이, 키를 기억하는 시간)는 서버와 같은 boss/config.ini에서 읽는다 */
#define LAND_MS   120                /* 내려선 뒤 눈이 살짝 주저앉았다 돌아오는 시간 */
#define LAND_DIP  0.06f              /* 주저앉는 깊이(칸) */

/* 뛰어오르는 키를 눌렀다. 서 있으면 바로 뛰고, 아직 떠 있으면 내려서기 직전일 때만 기억해 둔다(서버와 같은 규칙).
 * 입력 스레드가 부른다 */
static void jump_predict(void)
{
    pthread_mutex_lock(&S.mu);
    int me = (S.have_phase && S.ph.me >= 0 && S.ph.me < PROTO_SEATS) ? S.ph.pane_of[S.ph.me] : -1;
    int64_t now = now_ms(), dur = (int64_t)boss_cfg.jump_ticks * 50;
    if (S.have_boss && !S.boss_help && S.boss.tick > 0 && S.boss.outcome == BOSS_GOING && me >= 0 && me < S.boss.n_players &&
        me < BOSS_PLAYERS && S.boss.p[me].alive && dur > 0) {
        if (!S.jump_at) { S.jump_at = now; snd_cue_boss_jump(); }     /* 뛰어오름 소리도 누른 순간에 */
        else if (now - S.jump_at >= dur - (int64_t)boss_cfg.jump_buffer * 50) S.jump_queued = 1;
        S.dirty = 1;
        pthread_cond_broadcast(&S.cv);
    }
    pthread_mutex_unlock(&S.mu);
}

/* 화면에 그릴 내 눈의 높이(칸). 뛰는 중이면 누른 때부터 흐른 시간으로 구하고, 내려선 뒤 잠깐은 살짝 주저앉았다 돌아온다
 * (내려선 느낌). 그리는 동안은 *on이 1이다. 뛰는 중이 아니면 *on이 0이고 그리는 쪽이 서버가 알려 준 높이를 쓴다.
 * 다만 뛴 직후 잠깐은 *on을 1로 둔다: 서버는 한두 틱 늦게 뛰었으므로 그 상태에는 아직 떠 있는 것으로 온다.
 * S.mu를 잡은 채로 부른다 */
static float shown_jump(int *on)
{
    int64_t now = now_ms(), dur = (int64_t)boss_cfg.jump_ticks * 50;
    *on = 0;
    if (S.jump_at) {
        int64_t age = now - S.jump_at;
        *on = 1;
        S.dirty = 1;                                 /* 움직이는 중이다. 곧바로 다시 그린다 */
        if (age < dur) return boss_cfg.jump_height * boss_jump_curve((float)age / (float)dur);
        static int64_t landed_for;                   /* 내려섬 소리를 낸 뜀(S.jump_at) */
        if (landed_for != S.jump_at) { landed_for = S.jump_at; snd_cue_boss_land(); }
        if (S.jump_queued) { S.jump_queued = 0; S.jump_at = now; return 0.0f; }
        if (age < dur + LAND_MS) return -LAND_DIP * sinf(3.14159265f * (float)(age - dur) / (float)LAND_MS);
        S.jump_at = 0;
        S.jump_done_at = now;
        return 0.0f;
    }
    if (S.jump_done_at && now - S.jump_done_at < 250) *on = 1;
    return 0.0f;
}

/* 화면에 그릴 내 시선. 정한 방향(S.look_ang)을 조금 늦게 부드럽게 따라간다. 터미널은 마우스 자리를 글자 칸으로만
 * 알려 줘서, 칸이 크면 방향이 한 번에 1~2도씩 뛴다. 다 따라가지 못했으면 곧바로 다시 그리게 한다 */
static uint16_t shown_look(void)
{
    int64_t now = now_ms();
    if (!S.look_shown_ok) {
        S.look_shown = (double)S.look_ang;
        S.look_shown_ok = 1;
    } else {
        int diff = (int16_t)(uint16_t)(S.look_ang - (uint16_t)(long long)S.look_shown);
        if (diff > -24 && diff < 24) {
            S.look_shown = (double)S.look_ang;
        } else {
            S.look_shown += (double)diff * (1.0 - exp(-(double)(now - S.look_shown_at) / LOOK_SMOOTH_MS));
            S.look_shown = fmod(S.look_shown + 65536.0, 65536.0);
            S.dirty = 1;
        }
    }
    S.look_shown_at = now;
    return (uint16_t)(long long)S.look_shown;
}

static int gate_shift(void);

/* 보스전을 그릴 때 그리는 쪽에 넘길 것들을 채운다. S.mu를 잡은 채로 부른다 */
static boss_view_t boss_view(const phase_msg_t *ph)
{
    int z_on;
    float z = shown_jump(&z_on);
    boss_view_t v = { .me = (ph->me >= 0 && ph->me < PROTO_SEATS) ? ph->pane_of[ph->me] : -1,
                      .z_on = z_on, .z = z,
                      .hit_ms = ms_since(S.boss_hit_at), .hurt_ms = ms_since(S.boss_hurt_at),
                      .wave_ms = ms_since(S.boss_wave_at), .block_ms = ms_since(S.boss_block_at),
                      .dodge_ms = ms_since(S.boss_dodge_at),
                      .watch = S.boss_watch, .help = S.boss_help, .keys = keys_now(),
                      .age_ms = (int)(now_ms() - S.phase_at) - gate_shift() - BOSS_SLOT_MS,   /* 갈림길과 맵 뽑기 뒤부터 */
                      .phase2 = S.chase_seen,                                   /* 추격을 거쳐 온 3D 싸움 */
                      .pause_can = (ph->pause & PAUSE_CAN) != 0,                /* 키 안내의 "ESC 일시 정지" */
                      .look_on = S.have_look, .look_ang = S.have_look ? shown_look() : 0,
                      .cfg = &boss_cfg, .juice = &S.boss_juice };
    if (S.have_boss_brain) {
        v.brain_stim = S.boss_stim;
        v.brain_rate = S.boss_rate;
        v.brain_map = S.boss_fm.has_map ? &S.boss_fm.map : NULL;
        v.takeoff = S.boss_takeoff;
    }
    for (int s = 0; s < PROTO_SEATS; s++)
        if (ph->pane_of[s] >= 0 && ph->pane_of[s] < BOSS_PLAYERS) {
            v.name[ph->pane_of[s]] = ph->name[s];
            v.color[ph->pane_of[s]] = s + 1;                                 /* 로비의 색 순서(자리 번호) */
        }
    v.end_ms = -1;
    if (S.have_boss && S.boss.outcome != BOSS_GOING) {          /* 승패가 났다: 끝 연출의 시계 */
        if (!S.boss_end_at) S.boss_end_at = now_ms();
        v.end_ms = (int)(now_ms() - S.boss_end_at);
    }
    if (S.have_boss) snd_cue_fly(&S.boss, &v);                   /* 초파리 날갯소리: 화면의 눈에서 본 좌우와 거리 */
    return v;
}

static void draw_boss(canvas_t *full, const phase_msg_t *ph)
{
    if (!S.have_boss) { scene_message(full, "BOSS", C_YELLOW); return; }
    boss_view_t v = boss_view(ph);
    boss_view_draw(full, &S.boss, &v);
}

/* 보스전 갈림길을 띄울 때인가. 보스전 1페이즈의 규칙 설명 앞이면 그 단계의 처음 GATE_MS 동안이다. 추격 없이 바로 3D 싸움에
 * 가는 판이면 싸움이 시작되면(검사처럼 서버가 빨리 돌 때) 바로 그친다. S.mu를 잡은 채로 부른다 */
static int gate_on(void)
{
    if (!S.gate || S.rejoining || now_ms() - S.phase_at >= GATE_MS) return 0;
    return S.gate == 2 || !S.have_boss || (S.boss.tick == 0 && S.boss.outcome == BOSS_GOING);
}

/* 이 단계에서 갈림길이 차지한 시간(ms). 등장 컷과 키 안내(추격 없는 판), 1페이즈의 규칙 카드는 그 뒤부터 센다 */
static int gate_shift(void)
{
    return S.gate == 1 ? GATE_MS : 0;
}

/* 보스전 갈림길: 왜 보스전에 가는지(못 가는지) 시프봇이 말한다. S.mu를 잡은 채로 부른다 */
static void draw_gate(canvas_t *full, double t)
{
    const phase_msg_t *ph = &S.ph;
    int me = ph->me >= 0 && ph->me < PROTO_SEATS ? ph->me : -1, n = 0, row_me = -1, going = 0, go[PROTO_SEATS];
    const char *name[PROTO_SEATS];
    for (int s = 0; s < PROTO_SEATS; s++) {
        if (!ph->seated[s]) continue;
        if (s == me) row_me = n;
        name[n] = ph->name[s];
        go[n] = S.gate == 1 && ph->pane_of[s] >= 0;
        going += go[n++];
    }
    int rounds = S.rounds_seen > 0 ? S.rounds_seen : ph->n_rounds, won = me >= 0 ? S.wins[me] : 0;
    char say[192];
    const char *title;
    color_t col;
    int lost = rounds - won > 0 ? rounds - won : 0;
    if (S.gate == 2) {
        title = "보스전 실패";
        col = C_BAD;
        if (me >= 0)
            snprintf(say, sizeof say, "미니게임 %d개를 져서\n보스전에 갈 수 없어요\n보스전을 하려면 재시도해야 합니다", lost);
        else
            snprintf(say, sizeof say, "모두 미니게임에서 져서\n보스전에 갈 수 없어요\n보스전을 하려면 재시도해야 합니다");
    } else if (me >= 0 && ph->pane_of[me] >= 0) {
        title = "보스전 진출!";
        col = C_GOOD;
        snprintf(say, sizeof say, "미니게임 %d개 중 %d개에서 초파리를 이겨\n대왕 초파리와의 보스전으로\n이동합니다", rounds, won);
    } else if (me >= 0) {
        title = "보스전 탈락";
        col = C_BAD;
        snprintf(say, sizeof say, "미니게임 %d개를 져서\n이번 보스전은 관전해요\n보스전을 하려면 재시도해야 합니다", lost);
    } else {
        title = "보스전 진출!";
        col = C_GOOD;
        snprintf(say, sizeof say, "초파리를 이겨 낸 %d명이\n대왕 초파리와의 보스전으로\n이동합니다", going);
    }
    scene_gate(full, (int)(t * 20.0), title, col, say, name, go, n, row_me);
}

/* 미니게임 진행 화면의 띠와 효과에 쓸 것(hud)을 채운다. 글자 칸 화면(compose_stage_frame)과 픽셀 그림(art_play)이 같이
 * 쓴다. 알림과 콤보를 새 틱마다 센다(그리는 쪽이 한 장에 한 번 부른다). stim, rate(BRAIN_GROUP_COUNT개)와 keys는 hud가
 * 가리키는 곳이다. 크게 보는 칸을 돌려준다. S.mu를 잡은 채로 부른다 */
/* 미니게임 위 띠의 조작 키. 혼자라서 일시 정지를 할 수 있으면 끝에 "ESC 일시 정지"를 붙인다 */
static const char *play_controls(const phase_msg_t *ph)
{
    static char buf[sizeof ph->controls + 24];
    if (!(ph->pause & PAUSE_CAN)) return ph->controls;
    snprintf(buf, sizeof buf, "%.*s%sESC 일시 정지", (int)strnlen(ph->controls, sizeof ph->controls), ph->controls,
             ph->controls[0] ? " " : "");
    return buf;
}

static int play_hud(hud_t *hud, float *stim, float *rate, keycap_press_t *keys)
{
    const phase_msg_t *ph = &S.ph;
    int n = S.head.n_panes, view = view_pane(ph);
    if (view >= n) view = 0;
    for (int g = 0; g < BRAIN_GROUP_COUNT; g++) {
        stim[g] = (float)S.head.stim[g] / 255.0f;
        rate[g] = (float)S.head.rate[g] / 255.0f;
    }
    *keys = keys_now();                                          /* 위 띠의 자판: 지금 누른 키만 빛낸다 */
    keys->tried = 0;
    static int watch_tick = -1;
    if ((int)S.head.tick < watch_tick) watch_at = now_ms();      /* 새 판: 처음 3초는 진행자를 그대로 둔다 */
    watch_tick = (int)S.head.tick;
    if (now_ms() - watch_at >= WATCH_AUTO_MS) watch_step();      /* TAB을 누르지 않아도 3초마다 다음 칸(다른 사람, 초파리, 진행자)으로 */
    int playing = ph->me >= 0 && ph->pane_of[ph->me] >= 0;
    *hud = (hud_t){
        .title = ph->title,
        .keys = playing ? keys : NULL,
        .ticks_left = S.head.n_ticks - S.head.tick - 1,
        .round = ph->round,
        .my_score = S.head.score[view],
        .fly_score = S.head.fly_score,
        .lives = (ph->me >= 0 && ph->pane_of[ph->me] >= 0) ? ph->lives[ph->me] : -1,
        .controls = play_controls(ph),
        .watch = S.watch,
        .brain_stim = stim,
        .brain_rate = rate,
        .brain_map = S.fm.has_map ? &S.fm.map : NULL,
        .verb = ph->verb,
        .verb_big = S.head.tick < VERB_TICKS,
        .host_say = S.head.tick < VERB_TICKS ? "시작!" : NULL,   /* 픽셀 그림의 진행자: 카운트다운에서 이어지는 말 */
        .late_bonus = !(ph->flags & INFO_SCORE_AT_END),          /* 마지막 10초의 1.2배(core/late.h)를 시간 판에 알린다 */
        .n_ticks = S.head.n_ticks,
    };
    /* 새 라운드에 들어왔으면 지난 라운드의 알림과 콤보를 지운다. 틱이 되돌아가는 것만 보면, 라운드 도중에 끊겼다가
     * 다음 라운드 도중에 다시 들어온 사람은 지난 라운드의 점수와 견주게 된다 */
    static int64_t fed_at = -1;
    static int fed_round = -1;
    if (S.phase_at != fed_at || ph->round != fed_round) {
        fed_at = S.phase_at;
        fed_round = ph->round;
        note_reset();
        juice_reset();
        brain_fx_reset();                        /* 뇌 연출의 선과 띠의 기록 */
    }
    hud->overtime = S.overtime;
    hud->gold = (S.head.pad & FRAME_PAD_GOLD) ? 2 : ((S.head.pad & FRAME_PAD_GOLD_SOON) ? 1 : 0);   /* 골든 타임(core/late.h) */
    if (S.overtime) snd_cue_heart(S.head.tick, S.frame_fast);    /* 연장전: 고른 두근 소리 */
    note_update(&S.head, hud->my_score, hud->fly_score);
    /* 콤보와 손맛 효과: 지금 보는 칸의 점수와 상태로 센다(새 틱일 때만 일한다). 관전 중이면 보고 있는 칸의 것이다.
     * 그리는 스레드가 그린 화면만 세므로 화면을 건너뛰면 서버가 센 콤보(보너스는 이것으로 준다)와 조금 다를 수 있다 */
    /* 점수가 시간에 따라 저절로 오르는 판(INFO_SCORE_BY_TIME, 보트 탈출)은 세지 않는다. 라운드마다 지웠으므로 아무것도 없다 */
    if (!(ph->flags & INFO_SCORE_BY_TIME)) {
        juice_step(S.head.tick, hud->my_score, hud->fly_score, S.head.state[view] & FRAME_STATE_MASK);
    } else {                                         /* 효과음만: 물림, 탈락, 되살아남(ui/snd_cue.h) */
        snd_juice_t sj = { .tick = S.head.tick, .state = S.head.state[view] & FRAME_STATE_MASK, .score = hud->my_score };
        snd_cue_juice(&sj);
    }
    if (note.flip_tick == S.head.tick) snd_cue_flip(S.head.tick, note.flip);      /* 역전!, 추월당함 */
    hud->juice = juice_view();
    if (S.head.tick - note.flip_tick < FLIP_TICKS) hud->flip = note.flip;
    if (note.say >= 0 && S.head.tick - note.say_tick < SAY_TICKS) hud->fly_say = say_text[note.say];
    /* 뛰는 사람이 가만히 있으면 할 일과 조작 키를 다시 띄운다. 관전 중에는 띄우지 않는다.
     * 탈락했거나 더 할 일이 없는 사람에게는 그 대신 되살아나는 키와 남은 시간을 넘기는 키를 알린다 */
    int64_t idle = now_ms() - S.input_at;
    if (playing) {
        hud->out = S.head.state[view] & FRAME_STATE_MASK;
        hud->skip = (S.head.state[view] & FRAME_SKIP) != 0;
    }
    hud->fast = S.frame_fast;
    hud->auto_secs = S.frame_auto;
    snd_cue_clock(S.head.tick, hud->ticks_left, S.head.n_ticks, S.frame_fast);    /* 마지막 10초의 째깍 */
    if ((ph->flags & PHASE_F_CHASE) && playing && view == ph->pane_of[ph->me] && !S.frame_fast)
        snd_cue_beat(S.head.tick, ui_beat_read(S.panes[view]) & 7);    /* 추격의 할 일 알림 3, 2, 1, 지금 */
    if (playing && !hud->out && !hud->fast && idle >= IDLE_MS) hud->hint = (int)((idle - IDLE_MS) / 50) + 1;
    return view;
}

/* 판정 화면에 쓸 것을 채운다. 글자 칸 화면(screen_result)과 픽셀 그림(art_result)이 같이 쓴다. S.mu를 잡은 채로 부른다 */
static void result_fill(round_result_t *rr, double t)
{
    const phase_msg_t *ph = &S.ph;
    *rr = (round_result_t){ .fly_score = (float)ph->fly_score, .stage_name = ph->title, .me = -1, .t = t,
                            .dur = S.phase_len / 1000.0 };
    /* 마지막 라운드 뒤에 보스전이 오는가: 없는 판(서버 --boss=0)이거나, 기회가 남은 사람이 없으면(서버가 보스전 없이
     * 랭킹으로 간다) 오지 않는다. 보스전 1페이즈(추격)의 판정이면 다음은 3D 싸움이다. lives[]는 3D 싸움에 들고 갈 체력이다 */
    int alive = 0, chase = (ph->flags & PHASE_F_CHASE) != 0;
    for (int s = 0; s < PROTO_SEATS; s++) alive += ph->seated[s] && ph->lives[s] > 0;
    int boss_next = !S.boss_seen && !(ph->flags & PHASE_F_NO_BOSS) && alive > 0;
    for (int pane = 0; pane < PROTO_SEATS; pane++) {
        for (int s = 0; s < PROTO_SEATS; s++) {
            if (ph->pane_of[s] != pane) continue;
            if (s == ph->me) rr->me = rr->n;
            snprintf(rr->name[rr->n], sizeof rr->name[rr->n], "%s", ph->name[s]);
            rr->score[rr->n] = (float)ph->score[s];
            rr->passed[rr->n] = ph->passed[s];
            rr->lives[rr->n] = ph->lives[s];
            rr->revived[rr->n] = ph->revived[s];
            /* 보너스는 가지(bonus_flags)와 최고 콤보, 연승만 온다. 가지마다의 값은 서버와 같은 규칙(core/combo.h)으로 다시 센다.
             * 그 합이 서버가 누적 점수에 더한 bonus다 */
            int f = ph->bonus_flags[s];
            rr->max_combo[rr->n] = ph->max_combo[s];
            rr->streak[rr->n] = ph->streak[s];
            rr->bonus_comeback[rr->n] = (f & BONUS_F_COMEBACK) ? BONUS_COMEBACK : 0;
            rr->bonus_perfect[rr->n] = (f & BONUS_F_PERFECT) ? BONUS_PERFECT : 0;
            rr->bonus_fever[rr->n] = (f & BONUS_F_FEVER) ? combo_fever_bonus(ph->max_combo[s]) : 0;
            rr->bonus_streak[rr->n] = (f & BONUS_F_STREAK) ? combo_streak_bonus(ph->streak[s]) : 0;
            /* 기회가 0이어도 다음 라운드를 뛴다(부활전). 마지막 라운드 뒤에는 기회가 남은 사람만 보스전에 간다. 보스전이 오지
             * 않으면 랭킹으로 끝난다 */
            rr->next[rr->n] = chase ? NEXT_FIGHT
                            : ph->round < ph->n_rounds ? NEXT_ROUND
                            : !boss_next ? NEXT_END : (ph->lives[s] > 0 ? NEXT_BOSS : NEXT_SPECTATE);
            rr->n++;
        }
    }
}

/* 효과음의 때(ui/snd_cue.h): 단계의 시작(시간 끝, 시작), 카운트다운, 준비 완료, 판정의 보너스 줄과 승자 공개.
 * 글자 칸 화면과 픽셀 그림이 같은 시간 함수를 쓰므로 어느 쪽으로 그리든 같은 때에 난다. 그리는 장마다 부른다.
 * S.mu를 잡은 채로 부른다 */
static int card_reel_live(void);

/* 다음 미니게임 돌림판의 소리(ui/hd.h의 card_reel_step): 가운데의 카드가 바뀔 때마다 똑(빠를 때는 장마다 한 번, 느려지면
 * 똑... 똑), 멈추면 규칙 카드가 뜰 때의 소리. 도중에 봤으면(1초 넘어) 똑은 내지 않는다 */
static void card_reel_sound(int64_t at, double tc)
{
    static int64_t for_at = -1;
    static int last = -1, done;
    if (at != for_at) { for_at = at; last = -1; done = tc >= 1.0; }   /* 도중에 봤으면 내지 않는다 */
    if (tc < 0.0 || done) return;
    if (tc >= CARD_REEL_END) {
        snd_play(SND_CARD_IN, 0.0f, 0.8f);
        done = 1;
        return;
    }
    int step = card_reel_step(tc);
    if (step != last) snd_play(SND_MENU, 0.0f, step >= CARD_REEL_STEPS - 3 ? 0.75f : 0.45f);   /* 느려진 마지막 세 칸은 또렷이 */
    last = step;
}

static void sound_cues(void)
{
    if (snd_on() && S.have_phase) snd_cue_ambience(S.ph.phase, S.frame_fast, S.rejoining || paused_now());   /* 보트 탈출의 강물: 일시 정지(판이 그려지는 조건과 같다) 동안 잦아든다 */
    if (!snd_on() || !S.have_phase || S.rejoining || paused_now()) return;     /* 일시 정지 중에는 효과음을 내지 않는다 */
    const phase_msg_t *ph = &S.ph;
    double t = (double)(now_ms() - S.phase_at) / 1000.0;
    int me = ph->me >= 0 && ph->me < PROTO_SEATS ? ph->me : -1;
    snd_cue_stage(ph->title, (ph->flags & PHASE_F_CHASE) != 0);   /* 이번 스테이지의 소리 묶음 */
    snd_cue_watching(me < 0 || ((ph->phase == PH_PLAY || ph->phase == PH_BOSS) && ph->pane_of[me] < 0));   /* 관전 중이면 작게 */
    snd_cue_fly_pan(atomic_load(&hd_play_art) ? 0.16f : -0.6f);   /* 초파리 칸의 자리(ui/play_hd.c, ui/compose.c) */
    snd_cue_seats(ph);                                           /* 로비: 들어옴, 다른 사람의 준비 */
    if (gate_on()) snd_cue_gate(S.phase_at, S.gate == 2 || (me >= 0 && ph->pane_of[me] < 0));
    if (ph->phase == PH_CARD && !gate_on()) {
        double tc = (double)(now_ms() - S.phase_at - gate_shift()) / 1000.0;
        if (card_reel_live()) card_reel_sound(S.phase_at, tc);   /* 돌림판: 카드 소리는 멈출 때 */
        else snd_cue_card(S.phase_at, tc);
    }
    if (ph->phase == PH_READY && S.overtime) snd_cue_overtime(S.phase_at);
    if (ph->phase == PH_BOSS && !gate_on() && S.have_boss && S.boss.outcome == BOSS_GOING && S.boss.tick == 0 && !S.boss_help) {
        int64_t age = now_ms() - S.phase_at - gate_shift();     /* 등장 컷(boss/boss_intro_hd.c)의 시간 */
        if (age >= 0 && age < BOSS_VIEW_WARN_MS) snd_cue_warning(S.phase_at, (int)age);
    }
    snd_cue_phase(ph->phase, S.phase_at, t, me >= 0 ? ph->ready[me] != 0 : -1);
    if (ph->phase == PH_VERDICT) {
        /* 끝의 한마디(draw_result의 fx_end_word와 같은 규칙): 빨리 감았거나 시간이 남았는데 끝났으면 FINISH!, 아니면 TIME UP! */
        int early = S.have_frame && S.head.n_ticks - 1 - S.head.tick > 1;
        snd_cue_endword(S.phase_at, t, fx_end_word(S.frame_fast || early) == FX_END_FINISH);
        round_result_t rr;
        result_fill(&rr, t);
        snd_cue_verdict(&rr);
    }
}

/* 랭킹 단계의 픽셀 그림 연출(ui/fx_big.h). 그리는 스레드만 쓴다.
 * champ_hd: 이번 장의 랭킹을 픽셀 그림으로 보낸다(창이 넉넉하다). 그러면 숨은 보너스 공개 뒤 FXB_CHAMP_LEN초는 1등 발표이고
 *           랭킹 표는 그 뒤에 들어온다(글자 칸 화면은 그대로). aw_fx: 방금 그린 숨은 보너스 공개(그 위에 조명과 터짐을 얹는다) */
static int champ_hd, aw_fx_on;
static award_view_t aw_fx;
static double aw_fx_t;

/* 배경 음악(ui/bgm.h): 지금 화면에 맞는 곡을 골라 알린다. 그리는 장마다 부른다(같은 곡이면 연주기가 그대로 잇는다).
 * 화면을 가르는 조건은 그리는 쪽(draw, run_screen)과 같다: 갈림길, 숨은 보너스 공개, 1등 발표, 등장 컷.
 * 판정의 점수 세기, 1등 발표의 북과 쾅, 보스 격파의 순간에는 끄지 않고 낮춘다(bgm_pick). S.mu를 잡은 채로 부른다 */
static void music_cues(void)
{
    if (!snd_on() || !bgm_enabled() || !S.have_phase || S.rejoining) return;
    const phase_msg_t *ph = &S.ph;
    int64_t now = now_ms();
    double t = (double)(now - S.phase_at) / 1000.0;
    char title[sizeof ph->title + 1];
    snprintf(title, sizeof title, "%.*s", (int)sizeof ph->title, ph->title);
    bgm_scene_t sc = { .screen = BGM_S_LOBBY, .title = title, .chase = (ph->flags & PHASE_F_CHASE) != 0, .fly_hp = 1.0f };
    if (gate_on()) {
        sc.screen = S.gate == 2 ? BGM_S_GATE_FAIL : BGM_S_GATE_GO;
    } else if (ph->phase == PH_CARD) {
        sc.screen = BGM_S_CARD;
    } else if (ph->phase == PH_READY) {
        sc.screen = BGM_S_READY;
    } else if (ph->phase == PH_PLAY) {
        sc.screen = BGM_S_PLAY;
        sc.last10 = S.have_frame && S.head.n_ticks > FXH_TEN && S.head.n_ticks - S.head.tick <= FXH_TEN;
        sc.fever = S.have_frame && juice_view().fever;
    } else if (ph->phase == PH_VERDICT) {
        round_result_t rr;
        result_fill(&rr, t);
        double te = fx_end_time(rr.t, rr.dur);
        sc.screen = BGM_S_VERDICT;
        if (te >= FX_END_REVEAL) {                   /* 승자 공개(이김, 짐 효과음) 뒤 */
            int me = rr.me >= 0 && rr.me < rr.n ? rr.me : -1;
            sc.result = me < 0 ? 3 : (fxb_win_on(&rr) || rr.passed[me]) ? 1 : 2;
            sc.since = te - FX_END_REVEAL;
        }
    } else if (ph->phase == PH_RANK) {
        double rt = t - (S.gate == 2 ? GATE_MS / 1000.0 : 0.0);
        double reveal = S.have_aw ? awards_reveal_ms(S.aw.n) / 1000.0 : 0.0;
        int c = champ_hd && rt >= reveal ? fxb_champ_tick(rt - reveal) : -1;
        sc.screen = rt < reveal ? BGM_S_AWARD : c >= 0 ? BGM_S_CHAMP : BGM_S_RANK;
        sc.since = (c - FXB_CHAMP_HIT) * 0.05;       /* 1등 발표: 쾅까지 남은(음수) 또는 지난 초 */
    } else if (ph->phase == PH_BOSS) {
        int warn_age = (int)(now - S.phase_at) - gate_shift();
        if (S.have_boss && S.boss.outcome != BOSS_GOING) {
            sc.screen = BGM_S_FIGHT;
            sc.outcome = S.boss.outcome == BOSS_PLAYERS_WIN ? 1 : 2;
            sc.since = S.boss_end_at ? (double)(now - S.boss_end_at) / 1000.0 : 0.0;
        } else if (!S.have_boss || (S.boss.tick == 0 && warn_age < BOSS_VIEW_WARN_MS)) {
            sc.screen = BGM_S_WARN;
        } else if (S.boss.tick == 0) {
            sc.screen = BGM_S_BOSS_HELP;             /* 싸움이 시작하기 전의 키 안내 */
        } else {
            sc.screen = BGM_S_FIGHT;
            sc.fly_hp = S.boss.fly.hp_max > 0 ? (float)S.boss.fly.hp / (float)S.boss.fly.hp_max : 1.0f;
        }
    }
    bgm_cmd_t c = bgm_pick(&sc);
    if (ph->pause & PAUSE_ON) c.gain *= 0.3f;        /* 일시 정지: 음악을 낮춘다 */
    bgm_play(c.track, c.var, c.level, c.gain);
}

/* 지금 상태를 전체 화면에 그린다. S.mu를 잡은 채로 부른다. */
static void draw(canvas_t *full)
{
    const phase_msg_t *ph = &S.ph;
    double t = (double)(now_ms() - S.phase_at) / 1000.0;
    if (!S.have_phase) { scene_message(full, "CONNECTING...", C_TEXT); return; }
    if (S.rejoining) { scene_message(full, "RECONNECTING...", C_YELLOW); return; }
    if (gate_on()) { draw_gate(full, t); return; }

    switch (ph->phase) {
    case PH_LOBBY: {
        lobby_state_t ls = { .me = -1, .t = t };
        for (int s = 0; s < PROTO_SEATS; s++) {
            if (!ph->seated[s]) continue;
            if (s == ph->me) ls.me = ls.n;
            snprintf(ls.p[ls.n].name, sizeof ls.p[ls.n].name, "%s", ph->name[s]);
            ls.p[ls.n].ready = ph->ready[s];
            ls.p[ls.n].is_host = (s == ph->host);
            ls.n++;
        }
        ui_clear(full, C_BG);
        default_screen_drew();
        screen_lobby(full, &ls);
        /* 역대 순위는 코어의 기본 화면일 때만 덧그린다. 팀원이 만든 화면이면 그 배치를 모른다 */
        if (default_screen_drew()) toplist_draw(full, &S.top, TOPLIST_LOBBY_Y0, TOPLIST_LOBBY_Y1, 0);
        break;
    }
    case PH_CARD: {
        keycap_press_t press = keys_now();
        /* 맨 아래 띠: 뛰는 사람이 모두 스페이스를 눌러야 게임이 시작한다(서버의 start_card). 몇 명이 눌렀는지 보여 준다.
         * 이 단계에서 ready[]는 "다 읽었다"이다 */
        int n_play = 0, n_done = 0, mine = ph->me >= 0 && ph->pane_of[ph->me] >= 0;
        for (int s = 0; s < PROTO_SEATS; s++)
            if (ph->seated[s] && ph->pane_of[s] >= 0) { n_play++; n_done += ph->ready[s] != 0; }
        char prompt[96];
        color_t pcol;
        if (mine && !ph->ready[ph->me]) {
            snprintf(prompt, sizeof prompt, "준비되면 SPACE를 눌러 주세요");
            pcol = ((int)(t * 2.0) & 1) ? C_WHITE : C_YELLOW;
        } else if (mine) {
            snprintf(prompt, sizeof prompt, "준비 완료! 다른 사람을 기다려요 %d/%d", n_done, n_play);
            pcol = C_GOOD;
        } else {
            snprintf(prompt, sizeof prompt, "참가자가 읽는 중 %d/%d", n_done, n_play);
            pcol = C_GRAY3;
        }
        scene_card(full, ph->title, ph->rule, ph->controls, ph->verb, (int)(t * 20.0), &press, prompt, pcol);
        break;
    }
    case PH_READY:
        scene_count(full, (int)(t * 20.0), ph->verb);
        break;
    case PH_PLAY: {
        if (!S.have_frame) { scene_count(full, 39, ph->verb); break; }
        int n = S.head.n_panes, view = view_pane(ph);
        if (view >= n) view = 0;
        if (S.watch != WATCH_FLY && (S.watch < 0 || S.watch >= n || S.watch == view)) {
            S.watch = WATCH_FLY;                                     /* 볼 칸을 처음 고른다 */
            for (int p = 0; p < n; p++) if (p != view) { S.watch = p; break; }
        }
        float stim[BRAIN_GROUP_COUNT], rate[BRAIN_GROUP_COUNT];
        keycap_press_t play_keys;
        hud_t hud;
        view = play_hud(&hud, stim, rate, &play_keys);
        compose_stage_frame(full, S.fly, S.panes, n, view, &hud);
        if (ph->me < 0 || ph->pane_of[ph->me] < 0) {                 /* 관전 중 */
            spectate_state_t sp = { .t = t };
            for (int s = 0; s < PROTO_SEATS; s++)
                if (ph->pane_of[s] == view) snprintf(sp.watching, sizeof sp.watching, "%s", ph->name[s]);
            screen_spectate(full, &sp);
        }
        break;
    }
    case PH_VERDICT: {
        round_result_t rr;
        result_fill(&rr, t);
        ui_clear(full, C_BG);
        screen_result(full, &rr);
        break;
    }
    case PH_RANK: {
        ranking_t rk = { .me = -1, .t = S.gate == 2 ? (t - GATE_MS / 1000.0 > 0.0 ? t - GATE_MS / 1000.0 : 0.0) : t };   /* 갈림길 뒤부터 */
        /* 숨은 보너스가 있으면 순위보다 먼저 하나씩 공개한다(ui/award_show.c). 서버가 그만큼 랭킹을 늘려 두었다 */
        double reveal = S.have_aw ? awards_reveal_ms(S.aw.n) / 1000.0 : 0.0;
        aw_fx_on = 0;
        if (rk.t < reveal) {
            award_view_t av = { .n = S.aw.n, .me = -1 };
            int row_of[PROTO_SEATS];
            static char nm[PROTO_SEATS][PROTO_NAME_LEN + 1];         /* 이름은 끝에 0이 없을 수도 있다 */
            for (int s = 0; s < PROTO_SEATS; s++) {                  /* 줄은 이름이 있는 자리의 차례다 */
                row_of[s] = -1;
                if (!ph->name[s][0]) continue;
                if (s == ph->me) av.me = av.rows;
                snprintf(nm[s], sizeof nm[s], "%.*s", PROTO_NAME_LEN, ph->name[s]);
                av.name[av.rows] = nm[s];
                av.before[av.rows] = S.aw.before[s];
                row_of[s] = av.rows++;
            }
            for (int k = 0; k < av.n; k++) {
                av.a[k] = (award_t){ S.aw.award[k].kind, 0, S.aw.award[k].stat, S.aw.award[k].points };
                for (int s = 0; s < PROTO_SEATS; s++)
                    if (((S.aw.award[k].winners >> s) & 1) && row_of[s] >= 0) av.a[k].winners |= 1 << row_of[s];
            }
            ui_clear(full, C_BG);
            award_show(full, &av, rk.t);
            aw_fx = av;                                              /* 픽셀 그림이면 이 위에 조명과 터짐을 얹는다(ui/fx_big.c) */
            aw_fx_t = rk.t;
            aw_fx_on = 1;
            break;
        }
        rk.t -= reveal;
        /* 1등 발표(픽셀 그림)가 먼저다. 순위는 이미 발표했으므로 표는 줄이 다 들어온 모습(세 줄이 1.35초에 자리를 잡는다)에서
         * 시작해 남은 3초 넘게 그대로 읽힌다 */
        if (champ_hd) rk.t = (rk.t > FXB_CHAMP_LEN ? rk.t - FXB_CHAMP_LEN : 0.0) + 1.4;
        int order[PROTO_SEATS], n = 0;
        for (int s = 0; s < PROTO_SEATS; s++) if (ph->name[s][0]) order[n++] = s;
        for (int i = 1; i < n; i++)                                  /* 점수가 큰 순서로 */
            for (int j = i; j > 0 && ph->total[order[j]] > ph->total[order[j - 1]]; j--) {
                int tmp = order[j]; order[j] = order[j - 1]; order[j - 1] = tmp;
            }
        for (int i = 0; i < n; i++) {
            if (order[i] == ph->me) rk.me = i;
            snprintf(rk.name[i], sizeof rk.name[i], "%s", ph->name[order[i]]);
            rk.total[i] = ph->total[order[i]];
        }
        rk.n = n;
        int record = 0;                                              /* 새 기록에 내 이름이 있다 */
        for (int i = 0; i < S.top.n && i < PROTO_TOP_N && ph->me >= 0; i++)
            record |= S.top.fresh[i] && strncmp(S.top.name[i], ph->name[ph->me], PROTO_NAME_LEN) == 0;
        snd_cue_rank(S.phase_at, rk.t, n, record);                   /* 줄이 들어올 때와 새 기록(ui/snd_cue.h) */
        ui_clear(full, C_BG);
        default_screen_drew();
        screen_ranking(full, &rk);
        if (default_screen_drew()) {                                 /* 새 기록 줄은 맨 아래에서 제자리로 오른다(core/toplist.h) */
            toplist_draw_at(full, &S.top, TOPLIST_RANK_Y0, TOPLIST_RANK_Y1, 1, rk.t);
            snd_cue_top_climb(S.phase_at, toplist_climb_started(&S.top, rk.t));
        }
        break;
    }
    case PH_BOSS:
        draw_boss(full, ph);
        break;
    default:
        scene_message(full, "...", C_YELLOW);
        break;
    }
}

static void write_all(const char *buf, size_t n)
{
    while (n > 0) {
        ssize_t w = write(STDOUT_FILENO, buf, n);
        if (w <= 0) return;
        buf += w;
        n -= (size_t)w;
    }
}

/* 터미널에 그리는 데 쓰는 것들. 입장 화면과 게임 화면이 같이 쓴다 */
static canvas_t *full_canvas;
static canvas_t *big_canvas;         /* --scale이 2 이상일 때 터미널에 보내는 화면(240N x 134N). 아니면 NULL */
static present_state_t *ps;
static char *out;
static size_t out_cap;
static int notice;

/* 화면을 터미널에 보낸다. 터미널이 작으면 안내만 보인다.
 * c가 240x134이고 배율이 2 이상이면 그대로 키워서 보낸다. 이미 키운 화면(big_canvas)이면 그대로 보낸다. */
static void show(canvas_t *c)
{
    int cols = 0, rows = 0;
    if (big_canvas && c != big_canvas) {
        canvas_blit_scaled(big_canvas, 0, 0, c, view_scale);
        c = big_canvas;
    }
    int need_cols = ui_width(c), need_rows = ui_height(c) / 2;
    term_size(&cols, &rows);
    size_t n = present_encode(ps, c, cols, rows, out, out_cap);
    if (n > 0) {
        write_all(out, n);
        notice = 0;
    } else if ((cols < need_cols || rows < need_rows) && !notice) {
        char msg[256];
        int m = snprintf(msg, sizeof msg,
            "\033[0m\033[2J\033[H지금 %d칸 %d줄입니다. %d칸 %d줄 이상이 필요합니다.\r\n"
            "Ctrl 과 - 를 눌러 글자를 줄이거나 창을 키워 주세요. (q: 나가기)\r\n", cols, rows, need_cols, need_rows);
        write_all(msg, (size_t)m);
        present_invalidate(ps);
        notice = 1;
    }
}

/* ---- 픽셀 그림으로 보내기 (Sixel) ------------------------------------------------ */
/* 그림 한 장은 2MB를 넘기도 해서 터미널이 받는 데 수십 ms가 걸린다. 그동안 다음 장을 그릴 수 있게 쓰는 일은
 * 쓰기 스레드에 맡긴다. 맡길 자리는 한 장뿐이다. 앞의 장을 아직 쓰고 있으면 다 쓸 때까지 기다린다(장을 버리면
 * "바뀐 줄만 보내기"가 어긋난다). 그래서 한 장에 걸리는 시간은 그리는 시간과 쓰는 시간 가운데 긴 쪽이 된다. */
static struct {
    pthread_mutex_t mu;
    pthread_cond_t cv;
    pthread_t th;
    char *buf;
    size_t len, cap;
    int started, busy, stop;
} W = { .mu = PTHREAD_MUTEX_INITIALIZER, .cv = PTHREAD_COND_INITIALIZER };

static void *writer_main(void *arg)
{
    (void)arg;
    pthread_mutex_lock(&W.mu);
    for (;;) {
        while (!W.busy && !W.stop) pthread_cond_wait(&W.cv, &W.mu);
        if (!W.busy) break;
        pthread_mutex_unlock(&W.mu);
        write_all(W.buf, W.len);
        pthread_mutex_lock(&W.mu);
        W.busy = 0;
        pthread_cond_broadcast(&W.cv);
    }
    pthread_mutex_unlock(&W.mu);
    return NULL;
}

/* 맡긴 것을 다 쓸 때까지 기다린다. 이 스레드가 터미널에 직접 쓰기 전과 끝낼 때 부른다 */
static void write_wait(void)
{
    pthread_mutex_lock(&W.mu);
    while (W.busy) pthread_cond_wait(&W.cv, &W.mu);
    pthread_mutex_unlock(&W.mu);
}

/* 글자열을 쓰기 스레드에 맡긴다. 스레드를 못 만들었으면 여기서 쓴다 */
static void write_later(const char *p, size_t n)
{
    if (!W.started && pthread_create(&W.th, NULL, writer_main, NULL) == 0) W.started = 1;
    if (!W.started) { write_all(p, n); return; }
    pthread_mutex_lock(&W.mu);
    while (W.busy) pthread_cond_wait(&W.cv, &W.mu);
    if (W.cap < n) {
        char *nb = realloc(W.buf, n * 2);
        if (!nb) { pthread_mutex_unlock(&W.mu); write_all(p, n); return; }
        W.buf = nb;
        W.cap = n * 2;
    }
    memcpy(W.buf, p, n);
    W.len = n;
    W.busy = 1;
    pthread_cond_broadcast(&W.cv);
    pthread_mutex_unlock(&W.mu);
}

static image_t *hd_img;              /* 터미널에 보내는 그림(240n x 134n) */
static int hd_shown;                 /* hd_img에 마지막으로 보낸 그림이 그대로 들어 있다(새로 만들면 0) */
static sixel_state_t *sx;

/* 지금 창에 들어가는 가장 큰 그림을 마련한다. 창 크기가 바뀌면 다시 만든다. 못 만들면 0 */
static int hd_prepare(void)
{
    const term_caps_t *tc = term_caps();
    int cols = 0, rows = 0;
    term_size(&cols, &rows);
    int n = cols * tc->cell_w / SCREEN_W, m = rows * tc->cell_h / SCREEN_H;
    if (m < n) n = m;
    if (n > hd_cap) n = hd_cap;
    if (n < 1) n = 1;
    if (!hd_img || hd_img->w != SCREEN_W * n) {
        image_free(hd_img);
        hd_img = image_new(SCREEN_W * n, SCREEN_H * n);
        hd_shown = 0;
        if (!hd_img) return 0;
    }
    atomic_store(&hd_n, n);
    return 1;
}

/* 240x134 캔버스에 그린 화면을 그림으로 옮긴다. 캔버스는 그대로 키우고, 받아 둔 것(글자, 말풍선 상자)은 실제
 * 해상도로 다시 그린다 */
static void hd_from_canvas(const canvas_t *full, const ui_text_item_t *items, int n_items)
{
    int k, ox, oy;
    canvas_place(hd_img->w / SCREEN_W, &k, &ox, &oy);
    hd_fill(hd_img, hd_color(C_BG));
    hd_canvas(hd_img, ox, oy, full, k);
    hd_items(hd_img, items, n_items, k, ox, oy);
}

/* 랭킹: 오로라(ui/art.c)를 화면 가득 깔고 그 위에 캔버스를 얹는다. 캔버스에서 바탕색인 픽셀은 건너뛰어 오로라가
 * 비치고, 글자가 읽히게 캔버스가 놓이는 자리는 어둡게 누른다. 그림이 작아 오로라를 그리지 못하면 다른 화면과 같다.
 * t는 랭킹이 뜬 뒤 흐른 초다 */
static void hd_rank_from_canvas(const canvas_t *full, const ui_text_item_t *items, int n_items, double t)
{
    int k, ox, oy;
    if (!art_backdrop(hd_img, t)) { hd_from_canvas(full, items, n_items); return; }
    canvas_place(hd_img->w / SCREEN_W, &k, &ox, &oy);
    float pad = 6.0f * (float)k;
    hd_rrect(hd_img, (float)ox - pad, (float)oy - pad, (float)(SCREEN_W * k) + 2.0f * pad, (float)(SCREEN_H * k) + 2.0f * pad,
             5.0f * (float)k, hd_rgb(5, 8, 18), 0.66f);
    hd_canvas_over(hd_img, ox, oy, full, k, C_BG);
    hd_items(hd_img, items, n_items, k, ox, oy);
}

/* 라운드 사이의 넘김 효과: 규칙 설명, 판정, 랭킹이 뜰 때 WIPE_MS 동안 화면이 왼쪽부터 드러나고, 드러나는 경계에
 * 노란 선이 지나간다. 아직 덮인 곳은 검다. 효과가 없으면 -1, 있으면 0~1(드러난 몫)을 돌려준다. S.mu를 잡은 채로 부른다.
 * 규칙 카드를 픽셀 그림(art_card)으로 그릴 때는 이 대신 앞 화면이 아래로 떨어진다(art_card_drop) */
#define WIPE_MS 320
static double wipe_progress(void)
{
    if (!S.have_phase || S.rejoining) return -1.0;
    int ph = S.ph.phase;
    if (ph != PH_CARD && ph != PH_VERDICT && ph != PH_RANK) return -1.0;
    double a = (double)(now_ms() - S.phase_at) / WIPE_MS;
    if (a < 0.0 || a >= 1.0) return -1.0;
    return 1.0 - (1.0 - a) * (1.0 - a);              /* 처음에 빠르고 끝에 느리게 */
}

/* 캔버스(240x134)에 넘김 효과를 덮는다 */
static void wipe_canvas(canvas_t *c, double p)
{
    int x = (int)(p * SCREEN_W);
    if (x < SCREEN_W) ui_rect(c, x, 0, SCREEN_W - x, SCREEN_H, C_BLACK);
    ui_rect(c, x - 2 < 0 ? 0 : x - 2, 0, 3, SCREEN_H, C_YELLOW);
}

/* 픽셀 그림에 넘김 효과를 덮는다 */
static void wipe_image(image_t *im, double p)
{
    float x = (float)(p * im->w), edge = (float)im->w / 120.0f;
    hd_rect(im, x, 0.0f, (float)im->w - x, (float)im->h, hd_rgb(0, 0, 0), 1.0f);
    hd_rect(im, x - edge, 0.0f, edge, (float)im->h, hd_rgb(250, 215, 70), 1.0f);
    hd_rect(im, x - 4.0f * edge, 0.0f, 3.0f * edge, (float)im->h, hd_rgb(250, 215, 70), 0.25f);
}

/* 역대 순위를 한 줄씩 글자열로 만든다(픽셀 그림의 입장 화면과 로비에 적는다). 만든 줄 수를 돌려준다 */
static int top_lines(const top_msg_t *m, const char *out[], int max)
{
    static char line[PROTO_TOP_N][PROTO_NAME_LEN + 24];
    int n = 0;
    for (int i = 0; i < m->n && i < max && i < PROTO_TOP_N; i++) {
        snprintf(line[i], sizeof line[i], "%d   %.*s   %d", i + 1, PROTO_NAME_LEN, m->name[i], (int)m->score[i]);
        out[n++] = line[i];
    }
    return n;
}

/* 로비를 픽셀 그림에 바로 그린다(ui/art.c). 글자 칸으로 보낼 때는 screen_lobby가 캔버스에 그린다.
 * S.mu를 잡은 채로 부른다 */
static void draw_lobby_hd(void)
{
    const phase_msg_t *ph = &S.ph;
    art_seat_t seat[PROTO_SEATS];
    const char *top[PROTO_TOP_N];
    int n = 0;
    for (int s = 0; s < PROTO_SEATS; s++)
        if (ph->seated[s]) seat[n++] = (art_seat_t){ ph->name[s], ph->ready[s], s == ph->host, s == ph->me };
    art_lobby(hd_img, seat, n, top, top_lines(&S.top, top, 6), (double)(now_ms() - S.phase_at) / 1000.0);
    if (pods_setup_holding(&pods)) {                 /* 소리가 안 나는 까닭: 고개 인식 때문에 블루투스를 넘겨받아 쓰는 중이다 */
        const char *note = "고개 인식 켜짐 · 블루투스 소리 꺼짐";
        float k = (float)hd_img->h * 0.032f;          /* 로비의 다른 글자보다 한 단계 크게 */
        hd_text(hd_img, (float)hd_img->w - hd_text_w(note, k) - k, k * 0.8f, note, hd_rgb(85, 200, 120), k, 1.0f);
    }
}

/* 규칙 카드(ui/card_hd.c)에 쓸 것을 채운다. 규칙 카드와 카운트다운이 같이 쓴다. 뛰는 사람이 모두 스페이스를 눌러야
 * 게임이 시작하므로(서버의 start_card) 자리마다 눌렀는지 보여 준다. 이 단계에서 ready[]는 "다 읽었다"이다. 자리에 있지만
 * 뛰지 않는 사람(기회가 없어 보스전을 관전하는 사람)은 관전으로 둔다. counting이면 카운트다운이다(뛰는 사람은 모두 준비했다).
 * S.mu를 잡은 채로 부른다 */
/* 꼴찌 역전 찬스(core/chance.h)를 받은 자리. 서버와 같은 규칙으로, 이 라운드의 규칙 카드가 뜰 때 받은 단계 메시지(앉은 자리,
 * 칸, 누적 점수)로 한 번 골라 두고 그 라운드의 카드, 카운트다운, 진행 동안 돌려준다. 없으면 -1. S.mu를 잡은 채로 부른다 */
static int chance_now(void)
{
    static int64_t card_at = -1;
    static int seat = -1, round = -1;
    const phase_msg_t *ph = &S.ph;
    if (!S.have_phase || (ph->flags & PHASE_F_CHASE)) return -1;
    if (ph->phase == PH_CARD && card_at != S.phase_at) {
        int in[PROTO_SEATS], tot[PROTO_SEATS];
        for (int s = 0; s < PROTO_SEATS; s++) {
            in[s] = ph->seated[s] && ph->pane_of[s] >= 0;
            tot[s] = ph->total[s];
        }
        seat = chance_pick(PROTO_SEATS, in, tot, ph->round == ph->n_rounds);
        card_at = S.phase_at;
        round = ph->round;
    }
    if (ph->phase != PH_CARD && ph->phase != PH_READY && ph->phase != PH_PLAY) return -1;
    return ph->round == round ? seat : -1;
}

static void card_fill(art_card_t *c, int counting)
{
    const phase_msg_t *ph = &S.ph;
    static int64_t ready_at[PROTO_SEATS], seen_at = -1;  /* 자리마다 준비한 것을 처음 본 때. 그때부터 0.35초 동안 깡충 뛴다 */
    int64_t now = now_ms();
    if (!counting && seen_at != S.phase_at) { memset(ready_at, 0, sizeof ready_at); seen_at = S.phase_at; }
    keycap_press_t press = keys_now();
    *c = (art_card_t){
        .title = ph->title, .rule = ph->rule, .controls = ph->controls, .verb = ph->verb,
        .round = ph->round, .n_rounds = ph->n_rounds, .phase2 = (ph->flags & PHASE_F_CHASE) != 0, .keys_down = press.down,
        .overtime = counting && S.overtime, .chance = chance_now() + 1,
    };
    if (!counting) {                                     /* 누르지 않은 사람이 있어도 저절로 시작할 때까지 남은 초(ui/guide.c가 적는다) */
        int64_t left = (int64_t)S.phase_len - (now - S.phase_at);
        c->auto_secs = left > 0 ? (int)((left + 999) / 1000) : 0;
    }
    for (int s = 0; s < PROTO_SEATS && s < (int)(sizeof c->seat / sizeof c->seat[0]); s++) {
        art_card_seat_t *st = &c->seat[s];
        st->name = ph->name[s];
        st->color = s;
        st->me = s == ph->me;
        if (!ph->seated[s]) st->state = ART_SEAT_EMPTY;
        else if (ph->pane_of[s] < 0) st->state = ART_SEAT_OUT;
        else if (counting) { st->state = ART_SEAT_READY; st->fill = 1.0f; }
        else if (!ph->ready[s]) { st->state = ART_SEAT_WAIT; ready_at[s] = 0; }
        else {
            if (!ready_at[s]) ready_at[s] = now;
            float k = (float)(now - ready_at[s]) / 350.0f;
            st->state = ART_SEAT_READY;
            st->fill = k >= 1.0f ? 1.0f : k;
        }
    }
}

/* 규칙 카드를 큰 그림에 바로 그린다. 그림이 너무 작아 못 그렸으면 0이다(그때는 캔버스에 그린 scene_card를 키운다).
 * 처음 ART_CARD_DROP초 동안은 카드가 뜨기 직전에 보이던 그림(보통 판정 화면)을 아래로 떨어뜨린다 */
static image_t *drop_from;           /* 규칙 카드가 뜨기 직전에 보이던 그림 */
static int64_t drop_for = -1;        /* 그 그림을 받아 둔 규칙 카드(S.phase_at). 받아 두지 못했으면 drop_ok가 0 */
static int drop_ok;
static int draw_card_hd(void)
{
    if (drop_for != S.phase_at) {                        /* 이 카드의 첫 장: hd_img에는 아직 앞 화면이 들어 있다 */
        drop_for = S.phase_at;
        drop_ok = 0;
        if (hd_shown && hd_img) {
            if (!drop_from || drop_from->w != hd_img->w || drop_from->h != hd_img->h) {
                image_free(drop_from);
                drop_from = image_new(hd_img->w, hd_img->h);
            }
            if (drop_from) {
                memcpy(drop_from->px, hd_img->px, (size_t)hd_img->w * (size_t)hd_img->h * 3);
                drop_ok = 1;
            }
        }
    }
    art_card_t c;
    card_fill(&c, 0);
    double t = (double)(now_ms() - S.phase_at - gate_shift()) / 1000.0;     /* 앞에 갈림길이 있었으면 그것이 끝난 때부터 */
    if (t < 0.0) t = 0.0;
    if (!art_card(hd_img, &c, t)) return 0;
    if (drop_ok) art_card_drop(hd_img, drop_from, t);
    return 1;
}

/* 진행 화면과 판정 화면의 픽셀 그림은 격자 한 칸이 그림의 3픽셀은 되어야 작은 글자가 읽힌다(ui/arcade.h. 한글 한 칸이
 * 21픽셀). 그보다 작은 창(가로 960 미만)에서는 캔버스 화면을 키운다 */
#define ART_MIN_W (SCREEN_W * 4)

/* 지금 규칙 카드에 돌림판이 돈다(픽셀 그림으로 카드를 그리고, 미니게임 카드다. ui/hd.h의 art_card_reel). S.mu를 잡은 채로 */
static int card_reel_live(void)
{
    return gfx_sixel && hd_img && hd_img->w >= ART_MIN_W && S.have_phase && S.ph.phase == PH_CARD &&
           art_card_reel(S.ph.title, (S.ph.flags & PHASE_F_CHASE) != 0);
}

/* 카운트다운(READY)을 큰 그림에 바로 그린다: 규칙 카드에서 진행 화면으로 이어진다(ui/card_hd.c의 art_count). 이 라운드의
 * 화면은 아직 오지 않았으므로 칸은 비워 그리고, 이번 판의 길이도 아직 모르므로 남은 시간은 "--"로 둔다(첫 화면이 오면 숫자).
 * t는 카운트다운이 뜬 뒤 흐른 초다(진행 단계인데 아직 화면이 오지 않았으면 GO 자리). S.mu를 잡은 채로 부른다 */
static void draw_count_hd(double t)
{
    const phase_msg_t *ph = &S.ph;
    static canvas_t *blank;
    if (!blank && (blank = canvas_new(PANE_W, PANE_H))) ui_clear(blank, C_BG);
    if (!blank) return;
    art_card_t c;
    card_fill(&c, 1);
    canvas_t *panes[PROTO_PANES];
    int n = 0;
    for (int s = 0; s < PROTO_SEATS; s++) if (ph->pane_of[s] >= n) n = ph->pane_of[s] + 1;
    if (n < 1) n = 1;
    if (n > PROTO_PANES) n = PROTO_PANES;
    for (int p = 0; p < PROTO_PANES; p++) panes[p] = blank;
    int view = view_pane(ph), playing = ph->me >= 0 && ph->pane_of[ph->me] >= 0;
    if (view < 0 || view >= n) view = 0;
    static float stim[BRAIN_GROUP_COUNT], rate[BRAIN_GROUP_COUNT];
    static keycap_press_t keys;
    keys = keys_now();
    keys.tried = 0;
    hud_t hud = { .title = ph->title, .keys = playing ? &keys : NULL, .time_hidden = 1, .round = ph->round,
                  .lives = playing ? ph->lives[ph->me] : -1, .controls = ph->controls, .watch = -1, .brain_stim = stim,
                  .brain_rate = rate, .brain_map = S.fm.has_map ? &S.fm.map : NULL, .verb = ph->verb };
    hud.juice.loss_age = hud.juice.break_age = hud.juice.fly_age = hud.juice.fever_age = hud.juice.gain_age = JUICE_NEVER;
    art_play_t v = { .hud = &hud, .n = n, .me = view, .panes = panes, .fly = blank, .n_rounds = ph->n_rounds,
                     .phase2 = (ph->flags & PHASE_F_CHASE) != 0, .t = t };
    static char names[PROTO_SEATS][PROTO_NAME_LEN + 1];
    for (int p = 0; p < n; p++) { v.name[p] = ""; v.color[p] = p % PROTO_SEATS; v.lives[p] = -1; }
    for (int s = 0; s < PROTO_SEATS; s++) {
        int p = ph->pane_of[s];
        if (p < 0 || p >= n) continue;
        snprintf(names[s], sizeof names[s], "%.*s", PROTO_NAME_LEN, ph->name[s]);
        v.name[p] = names[s];
        v.color[p] = s;
        v.lives[p] = ph->lives[s];
    }
    if (!playing) v.watching = v.name[view];
    art_count(hd_img, &c, &v, t);
}

/* 미니게임 진행 화면을 큰 그림에 바로 그린다(ui/play_hd.c). 글자 칸으로 보낼 때와 같은 hud를 쓴다.
 * 오른쪽 열에 볼 것(S.watch)은 진행자(-1)에서 시작한다. S.mu를 잡은 채로 부른다 */
static void draw_play_hd(void)
{
    const phase_msg_t *ph = &S.ph;
    int n = S.head.n_panes < PROTO_PANES ? S.head.n_panes : PROTO_PANES, view = view_pane(ph);
    if (view >= n) view = 0;
    if (S.watch != WATCH_FLY && (S.watch >= n || S.watch == view)) S.watch = -1;   /* 볼 칸이 없어졌다: 진행자로 */
    float stim[BRAIN_GROUP_COUNT], rate[BRAIN_GROUP_COUNT];
    keycap_press_t keys;
    hud_t hud;
    view = play_hud(&hud, stim, rate, &keys);
    art_play_t v = { .hud = &hud, .n = n, .me = view, .panes = S.panes, .fly = S.fly, .n_rounds = ph->n_rounds,
                     .phase2 = (ph->flags & PHASE_F_CHASE) != 0, .t = (double)(now_ms() - S.phase_at) / 1000.0 };
    for (int p = 0; p < n && p < (int)(sizeof v.name / sizeof v.name[0]); p++) {
        v.name[p] = "";
        v.color[p] = p % PROTO_SEATS;
        v.score[p] = S.head.score[p];
        v.lives[p] = -1;
    }
    static char names[PROTO_SEATS][PROTO_NAME_LEN + 1];
    for (int s = 0; s < PROTO_SEATS; s++) {
        int p = ph->pane_of[s];
        if (p < 0 || p >= n || p >= (int)(sizeof v.name / sizeof v.name[0])) continue;
        snprintf(names[s], sizeof names[s], "%.*s", PROTO_NAME_LEN, ph->name[s]);
        v.name[p] = names[s];
        v.color[p] = s;
        v.lives[p] = ph->lives[s];
    }
    if (ph->me < 0 || ph->pane_of[ph->me] < 0) v.watching = v.name[view];     /* 관전 중 */
    art_play(hd_img, &v);
}

/* 판정 화면을 큰 그림에 바로 그린다(ui/result_hd.c). 바탕은 네 라운드 묶음마다 넷이 한 번씩, 판마다 다른 차례로 나온다.
 * 묶음의 첫 라운드를 보지 못했으면(도중에 들어왔다) 이름과 판 수로 만든 열쇠를 쓴다. 보스전 1페이즈(추격)의 판정은 마지막
 * 라운드의 다음 차례를 쓰고 판 수를 적지 않는다(0). 앞부분은 멈춘 진행 화면과 "FINISH!", 원 넘김이다(ui/fx_end.h).
 * S.mu를 잡은 채로 부른다 */
static void draw_result_hd(void)
{
    const phase_msg_t *ph = &S.ph;
    round_result_t rr;
    result_fill(&rr, (double)(now_ms() - S.phase_at) / 1000.0);
    double te = fx_end_time(rr.t, rr.dur);
    int boss = S.boss_seen || (ph->flags & PHASE_F_CHASE), shown_round = boss ? 0 : ph->round;
    if (fx_end_cover(hd_img, te, shown_round, ph->n_rounds)) return;
    int round = boss ? ph->n_rounds + 1 : ph->round;
    uint32_t key = S.bg_block == (round - 1) / ART_RESULT_BGS ? S.bg_key
                                                              : bg_key_of(ph, 0) ^ (uint32_t)ph->n_rounds * 0x9e3779b9u;
    art_result(hd_img, &rr, art_result_bg(key, round), shown_round, ph->n_rounds);
    for (int s = 0; s < PROTO_SEATS; s++)                /* 꼴찌 역전 찬스를 받고 이긴 사람(core/chance.h). 모두에게 보인다 */
        if (ph->bonus_flags[s] & BONUS_F_CHANCE) {
            char nm[PROTO_NAME_LEN + 1];
            snprintf(nm, sizeof nm, "%.*s", PROTO_NAME_LEN, ph->name[s]);
            fx_end_chance(hd_img, te, nm);
        }
    fx_end_open(hd_img, te, shown_round, ph->n_rounds);
}

/* 1등 발표(ui/fx_big.c의 art_champion)를 큰 그림에 바로 그린다. tc는 발표가 시작된 뒤 흐른 초다(숨은 보너스 공개 뒤).
 * 그리지 못했으면 0. S.mu를 잡은 채로 부른다 */
static int draw_champ_hd(double tc)
{
    const phase_msg_t *ph = &S.ph;
    int order[PROTO_SEATS], n = 0;
    for (int s = 0; s < PROTO_SEATS; s++) if (ph->name[s][0]) order[n++] = s;
    if (n == 0) return 0;
    for (int i = 1; i < n; i++)                                      /* 점수가 큰 순서로(랭킹 표와 같다) */
        for (int j = i; j > 0 && ph->total[order[j]] > ph->total[order[j - 1]]; j--) {
            int tmp = order[j]; order[j] = order[j - 1]; order[j - 1] = tmp;
        }
    static char names[PROTO_SEATS][PROTO_NAME_LEN + 1];
    art_champ_t v = { .n = n > 3 ? 3 : n, .me = -1 };
    for (int i = 0; i < v.n; i++) {
        snprintf(names[i], sizeof names[i], "%.*s", PROTO_NAME_LEN, ph->name[order[i]]);
        v.name[i] = names[i];
        v.total[i] = ph->total[order[i]];
        v.color[i] = order[i] % 3;
        if (order[i] == ph->me) v.me = i;
    }
    return art_champion(hd_img, &v, tc);
}

/* 일시 정지 화면: 그림을 어둡게 하고 가운데에 "일시 정지"와 "ESC 계속"(곧 계속하면 "곧 계속해요")을 쓴다 */
static void pause_overlay_hd(image_t *im, int state)
{
    if (!im || !state) return;
    size_t n = (size_t)im->w * (size_t)im->h * 3;
    for (size_t i = 0; i < n; i++) im->px[i] = (uint8_t)(im->px[i] * 2 / 5);
    const char *big = "일시 정지", *sub = (state & PAUSE_RESUME) ? "곧 계속해요" : "ESC 계속";
    float k1 = (float)im->h * 0.09f, k2 = (float)im->h * 0.04f;
    float y = (float)im->h * 0.5f - k1, bw = hd_text_w(big, k1) + k1 * 1.6f, bh = k1 * 2.5f;
    hd_rrect(im, ((float)im->w - bw) * 0.5f, y - k1 * 0.45f, bw, bh, k1 * 0.25f, hd_rgb(8, 10, 18), 0.85f);
    hd_text(im, ((float)im->w - hd_text_w(big, k1)) * 0.5f, y, big, hd_rgb(255, 255, 255), k1, 1.0f);
    hd_text(im, ((float)im->w - hd_text_w(sub, k2)) * 0.5f, y + k1 * 1.35f, sub, hd_rgb(250, 220, 70), k2, 1.0f);
}

static void pause_overlay_canvas(canvas_t *c, int state)
{
    if (!c || !state) return;
    const char *big = "일시 정지", *sub = (state & PAUSE_RESUME) ? "곧 계속해요" : "ESC 계속";
    int w = (ui_text_w(big) > ui_text_w(sub) ? ui_text_w(big) : ui_text_w(sub)) + 16, h = 34;
    int x = (c->w - w) / 2, y = (c->h - h) / 2;
    ui_rect(c, x, y, w, h, C_BLACK);
    ui_text(c, (c->w - ui_text_w(big)) / 2, y + 4, big, C_WHITE);
    ui_text(c, (c->w - ui_text_w(sub)) / 2, y + 19, sub, C_YELLOW);
}

static void show_hd(void)
{
    const term_caps_t *tc = term_caps();
    int cols = 0, rows = 0;
    size_t len = 0;
    term_size(&cols, &rows);
    const char *p = sixel_encode(sx, hd_img, cols, rows, tc->cell_w, tc->cell_h, &len);
    if (p) {
        if (len > 0) write_later(p, len);
        notice = 0;
    } else if (!notice) {
        static const char msg[] = "\033[0m\033[2J\033[H창이 너무 작습니다. 창을 키워 주세요. (q: 나가기)\r\n";
        write_wait();
        write_all(msg, sizeof msg - 1);
        notice = 1;
    }
}

/* ---- 입장 화면 ---------------------------------------------------------------- */
/* 서버에 잠깐 붙어 역대 순위만 받아 온다. 로비에는 나타나지 않는다. 1이면 받았다. */
static int peek_top(const char *host, int port, top_msg_t *top)
{
    static uint8_t body[PROTO_MAX_LEN];
    int fd = connect_to(host, port), got = 0;
    if (fd < 0) return 0;
    struct timeval tv = { 2, 0 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    hello_msg_t hello = { .version = PROTO_VERSION, .peek = 1 };
    msg_hdr_t h;
    if (msg_send(fd, MSG_HELLO, 0, 0, &hello, sizeof hello) == 0) {
        while (!got && msg_recv(fd, &h, body, sizeof body) == 1) {
            if (h.type == MSG_TOP && h.len == sizeof *top) {
                memcpy(top, body, sizeof *top);
                got = 1;
            }
        }
    }
    close(fd);
    return got;
}

/* 입장 화면을 돌린다. 1: 들어갈 방이 정해졌다(host와 port에 적는다), 0: 나가기를 골랐다. 아직 서버에는 붙지 않은 상태다.
 * 방 만들기와 방 참가(room), 에어팟 설정(pods)의 걸음도 여기서 밟는다: 실행하자마자 건 에어팟의 조용한 접속이 메뉴를
 * 보는 동안 이어지고, 메뉴에서 고르면 그 화면에서 나머지를 한다. 설정(prefs)은 기다리는 일이 없어 키만 넘긴다 */
enum { MENU_HOST, MENU_JOIN, MENU_PODS, MENU_PREFS, MENU_PAST, MENU_QUIT, MENU_N };   /* 메뉴의 차례. 숫자 키는 이것에 1을 더한 것 */
static int run_title(const char **host, int *port)
{
    canvas_t *full = full_canvas;
    static top_msg_t top;
    uint8_t buf[256];
    size_t len = 0;
    int sel = MENU_HOST, past = 0, past_ok = 0, pods_on = 0, room_on = 0, prefs_on = 0;
    int64_t began = now_ms();
    bgm_play(BGM_TITLE, BGM_V_FULL, 0, 1.0f);       /* 배경 음악(ui/bgm.h): 입장 화면과 로비의 곡 */

    for (int tick = 0; ; tick++) {
        if (stop_asked) return 0;                    /* 창이 닫혔다: 나가기를 고른 것과 같은 길로 끝낸다 */
        int hd = gfx_sixel && hd_prepare();
        pods_view_t pv;
        room_view_t rv;
        prefs_view_t fv;
        pods_setup_tick(&pods, now_ms());
        room_tick(&room, now_ms());
        if (room_on && room.go) {                    /* 친 방 번호의 주소에 방이 있는 것을 확인했다: 들어간다 */
            room.go = 0;
            if (room_enter(host, port)) return 1;
        }
        if (pods_on) pods_setup_view(&pods, now_ms(), &pv);
        if (room_on) room_view(&room, now_ms(), &rv);
        if (prefs_on) prefs_view(&prefs, &fv);
        if (hd) {                                    /* 픽셀 그림: 로비와 같은 그림 옆에 적는다(ui/art.c) */
            const char *lines[PROTO_TOP_N];
            double t = (double)(now_ms() - began) / 1000.0;
            if (past) art_past(hd_img, lines, past_ok ? top_lines(&top, lines, 10) : 0, past_ok, t);
            else if (pods_on) art_pods(hd_img, &pv, t);
            else if (room_on) art_room(hd_img, &rv, t);
            else if (prefs_on) art_prefs(hd_img, &fv, t);
            else art_title(hd_img, sel, title_pods(), room.name, t);
            show_hd();
        } else if (pods_on) {
            scene_pods(full, tick, &pv);
        } else if (room_on) {
            scene_room(full, tick, &rv);
        } else if (prefs_on) {
            scene_prefs(full, tick, &fv);
        } else if (past) {
            /* 지난 랭킹 */
            ui_clear(full, C_BG);
            const char *head = "지난 랭킹", *foot = "아무 키나 누르면 돌아가요";
            ui_text(full, (SCREEN_W - ui_text_w(head)) / 2, 8, head, C_YELLOW);
            if (past_ok) toplist_draw(full, &top, 26, 112, 0);
            else scene_bubble(full, 60, 50, "서버에 닿지 않아요\n서버가 켜져 있는지 봐 주세요", C_TEXT, -1);
            ui_text(full, (SCREEN_W - ui_text_w(foot)) / 2, 119, foot, C_CYAN);
        } else {
            scene_title(full, tick, sel, title_pods(), room.name);
        }
        if (!hd) show(full);

        struct pollfd pf = { STDIN_FILENO, POLLIN, 0 };
        int got = 0;
        if (poll(&pf, 1, pods_on || room_on ? 30 : 50) > 0) {    /* 에어팟 화면은 고개를 따라 바늘이 돌므로 조금 더 자주 그린다 */
            ssize_t r = read(STDIN_FILENO, buf + len, sizeof buf - len);
            if (r > 0) { len += (size_t)r; got = 1; }
        }
        /* ESC 키: 방향키 같은 키도 ESC로 시작하므로 input_parse는 ESC 하나만 와서는 키를 내지 않고 뒤를 기다린다. 그래서
         * ESC 하나만 온 뒤로 한 번 기다리는 동안(30~50ms) 아무것도 더 오지 않았으면 여기서 ESC 키로 친다.
         * Windows Terminal의 키 모드에서는 ESC 키가 따로 알려져 와서 input_parse가 낸다 */
        int lone_esc = !got && len == 1 && buf[0] == 0x1b;
        in_event_t ev;
        size_t used;
        while (len > 0 && (lone_esc || input_parse(buf, len, &ev, &used))) {
            if (lone_esc) { ev = (in_event_t){ .kind = IN_KEY, .code = 0x1b }; used = 1; lone_esc = 0; }
            memmove(buf, buf + used, len - used);
            len -= used;
            if (ev.kind != IN_KEY) continue;
            if (ev.code == 3) return 0;
            if (pods_on) {                           /* 에어팟 화면의 키는 그쪽이 받는다. Q는 나가기가 아니라 돌아가기다 */
                if (pods_setup_key(&pods, ev.code, now_ms())) { pods_setup_hide(&pods); pods_on = 0; }
                continue;
            }
            if (room_on) {                           /* 방 화면도 같다. 들어갈 방이 정해지면 입장 화면이 끝난다 */
                int r = room_key(&room, ev.code, now_ms());
                if (r == ROOM_BACK) { room_leave(&room); room_on = 0; }
                if (r == ROOM_GO && room_enter(host, port)) return 1;
                continue;
            }
            if (prefs_on) {                          /* 설정 화면도 같다. Q와 ESC는 돌아가기(이름을 고치는 중에는 Q도 글자다) */
                if (prefs_key(&prefs, ev.code, now_ms())) prefs_on = 0;
                continue;
            }
            /* 입장 화면에서는 Q로 나가지 않는다: 글자를 치다가 잘못 눌러 게임이 꺼지는 일이 있었다. "6 나가기"로 나간다 */
            if (past) { past = 0; continue; }
            int go = 0, was = sel;
            if (ev.code == IN_K_UP || ev.code == IN_K_LEFT) sel = (sel + MENU_N - 1) % MENU_N;
            else if (ev.code == IN_K_DOWN || ev.code == IN_K_RIGHT) sel = (sel + 1) % MENU_N;
            else if (ev.code >= '1' && ev.code < '1' + MENU_N) { sel = ev.code - '1'; go = 1; }
            else if (ev.code == ' ' || ev.code == '\r' || ev.code == '\n') go = 1;
            else if (ev.code == 'm' || ev.code == 'M') snd_mute_toggle();
            if (go) snd_play(SND_SELECT, 0.0f, 0.8f);                       /* 고름 */
            else if (sel != was) snd_play(SND_MENU, 0.0f, 0.8f);            /* 고르는 자리를 옮김 */
            if (!go) continue;
            if (sel == MENU_QUIT) return 0;
            if (sel == MENU_HOST) { brain_fetch_start(); room_host_begin(&room, now_ms()); room_on = 1; continue; }
            if (sel == MENU_JOIN) { room_join_begin(&room, now_ms()); room_on = 1; continue; }
            if (sel == MENU_PODS) { pods_setup_show(&pods, now_ms()); pods_on = 1; continue; }
            if (sel == MENU_PREFS) { prefs_show(&prefs); prefs_on = 1; continue; }
            past_ok = peek_top(*host, *port, &top);
            past = 1;
        }
        if (len == sizeof buf) len = 0;
    }
}

/* 맵 뽑기의 소리(boss_view.h의 boss_view_slot): 가운데의 카드가 바뀔 때마다 북 한 타(좌우를 번갈아), 멈출 때 쾅.
 * 그리는 장은 50ms쯤마다라 그 사이에 여러 장이 지나가도 북은 한 번만 친다(처음엔 두구두구, 느려지면 둥 둥) */
static void slot_sound(int ms, int arena)
{
    static int last_card = -1, stopped = 1, side;
    static int64_t at;
    if (!snd_on()) return;
    int64_t now = now_ms();
    if (now - at > 400 || ms < 100) { last_card = -1; stopped = 0; }   /* 새 연출 */
    at = now;
    int card = (int)floorf(boss_view_slot(ms, arena) + 0.5f);
    if (ms >= BOSS_VIEW_SLOT_STOP_MS) {
        if (!stopped) snd_play(SND_CRASH, 0.0f, 1.0f);
        stopped = 1;
    } else if (card != last_card) {
        snd_play(SND_DRUM, (side ^= 1) ? -0.3f : 0.3f, 0.8f);
    }
    last_card = card;
}

static int run_screen(void)
{
    canvas_t *full = full_canvas;
    pthread_t t_recv, t_input;
    pthread_create(&t_recv, NULL, recv_main, NULL);
    pthread_create(&t_input, NULL, input_main, NULL);

    int64_t shown_at = 0, fin_at = -1;               /* fin_at: 멈춘 화면을 잡은 판정(그 단계의 phase_at) */
    int fin_play_w = 0;                              /* 지난 장이 진행 화면이었으면 그 그림의 가로, 아니면 0 */
    for (;;) {
        /* 방금 그렸으면 조금 쉰다. 마우스가 움직이는 동안은 상태가 쉬지 않고 바뀌어서, 그때마다 그리면 터미널이 밀린다 */
        int64_t rest = shown_at + FRAME_MIN_MS - now_ms();
        if (rest > 0) usleep((useconds_t)rest * 1000);
        shown_at = now_ms();
        /* 상태가 바뀌거나 50ms가 지나면 다시 그린다(카운트다운처럼 시간으로 움직이는 화면이 있다) */
        struct timespec until;
        clock_gettime(CLOCK_REALTIME, &until);
        until.tv_nsec += 50 * 1000000L;
        if (until.tv_nsec >= 1000000000L) { until.tv_nsec -= 1000000000L; until.tv_sec++; }
        if (stop_asked) quit_with("");               /* 창이 닫혔다: Q를 누른 것과 같은 길로 끝낸다 */
        pthread_mutex_lock(&S.mu);
        if (!S.dirty && !S.quit) pthread_cond_timedwait(&S.cv, &S.mu, &until);
        if (S.quit) { pthread_mutex_unlock(&S.mu); break; }
        S.dirty = 0;
        sound_cues();
        music_cues();
        canvas_t *shown = full;
        const ui_text_item_t *items = NULL;
        int hd = gfx_sixel && hd_prepare(), n_items = 0, boss = S.have_phase && S.ph.phase == PH_BOSS && S.have_boss;
        /* 보스전에서 싸우는 화면인가(시프봇의 키 안내가 떠 있지 않다). 그 화면은 큰 그림에 바로 그린다 */
        int gate = gate_on();                                    /* 보스전 갈림길은 캔버스에 그려 키운다 */
        int fight = boss && !gate && !(S.boss.outcome == BOSS_GOING && (S.boss_help || S.boss.tick == 0));
        int lobby = S.have_phase && S.ph.phase == PH_LOBBY;      /* 로비도 큰 그림에 바로 그린다 */
        /* 보스전이 시작하기 전(갈림길 뒤): 맵 뽑기(BOSS_SLOT_MS)와 그 뒤 2초의 등장 컷도 큰 그림에 바로 그린다 */
        int warn_age = (int)(now_ms() - S.phase_at) - gate_shift() - BOSS_SLOT_MS;
        int intro = boss && !gate && S.boss.outcome == BOSS_GOING && S.boss.tick == 0 && !S.boss_help;
        int slot = intro && warn_age >= -BOSS_SLOT_MS && warn_age < 0;
        int warn = intro && warn_age >= 0 && warn_age < BOSS_VIEW_WARN_MS;
        if (slot) slot_sound(warn_age + BOSS_SLOT_MS, S.boss.arena);
        int rank = S.have_phase && S.ph.phase == PH_RANK && !S.rejoining && !gate;    /* 랭킹은 오로라 위에 얹는다 */
        int card = S.have_phase && S.ph.phase == PH_CARD && !S.rejoining && !gate, card_hd = 0;   /* 규칙 설명도 바로 그린다 */
        /* 미니게임 진행 화면과 판정 화면도 바로 그린다(창이 너무 작으면 캔버스를 키운다) */
        int art_ok = hd && hd_img->w >= ART_MIN_W && S.have_phase && !S.rejoining && !gate;
        int play_art = art_ok && S.ph.phase == PH_PLAY && S.have_frame;
        int result_art = art_ok && S.ph.phase == PH_VERDICT;
        /* 카운트다운도 바로 그린다: 규칙 카드에서 진행 화면으로 이어진다. 진행 단계인데 첫 화면이 아직 안 왔으면 그 끝(GO) */
        int count_art = art_ok && (S.ph.phase == PH_READY || (S.ph.phase == PH_PLAY && !S.have_frame));
        atomic_store(&hd_play_art, play_art);
        double rank_t = (double)(now_ms() - S.phase_at - (S.gate == 2 ? GATE_MS : 0)) / 1000.0, wipe = wipe_progress();
        /* 보스전 갈림길의 마지막 FX_SHRINK_MS: 화면이 가운데로 줄어들며 닫히고, 검은 화면에서 등장 컷이 시작된다(ui/fx_wipe.c) */
        float shrink = gate && S.gate == 1 ? fx_shrink_scale((int)(now_ms() - S.phase_at) - (GATE_MS - FX_SHRINK_MS)) : -1.0f;
        if (rank_t < 0.0) rank_t = 0.0;
        /* 랭킹: 픽셀 그림이면 숨은 보너스 공개 뒤에 1등 발표(ui/fx_big.c)를 먼저 하고 랭킹 표는 그 뒤에 들어온다 */
        champ_hd = art_ok && S.ph.phase == PH_RANK;
        double champ_t = rank_t - (S.have_aw ? awards_reveal_ms(S.aw.n) / 1000.0 : 0.0);
        int champ_art = champ_hd && champ_t >= 0.0 && fxb_champ_tick(champ_t) >= 0, champ_drawn = 0;
        aw_fx_on = 0;
        /* 판정의 첫 장: 지난 장이 진행 화면이었으면 그 그림을 그대로 잡아 둔다(멈춘 화면과 "FINISH!", ui/fx_end.h).
         * 판정으로 들어가는 넘김은 그쪽의 원 넘김이 맡는다 */
        if (result_art && fin_at != S.phase_at) {
            fin_at = S.phase_at;
            /* 끝의 한마디: 남은 시간을 빨리 감았거나, 시간이 남았는데 끝났으면(연장전은 먼저 1점이 나면 바로 끝난다)
             * FINISH!, 시간이 다 됐으면 TIME UP!. 판정 메시지가 마지막 화면보다 한 틱 먼저 닿을 수 있어 한 틱은 봐준다 */
            int early = S.have_frame && S.head.n_ticks - 1 - S.head.tick > 1;
            if (fin_play_w == hd_img->w) fx_end_capture(hd_img, fx_end_word(S.frame_fast || early));
            else fx_end_drop();
        }
        if (result_art) wipe = -1.0;
        if (hd && slot) {
            boss_view_slot_hd(hd_img, warn_age + BOSS_SLOT_MS, S.boss.arena);
        } else if (hd && warn) {
            boss_view_warning_hd(hd_img, warn_age, S.boss.fly.hp, S.chase_seen);
        } else if (hd && fight) {
            boss_view_t v = boss_view(&S.ph);
            boss_view_draw_hd(hd_img, &S.boss, &v);
        } else if (hd && lobby) {
            draw_lobby_hd();
        } else if (hd && card && (card_hd = draw_card_hd())) {
            /* 그렸다. 처음 0.3초는 앞 화면이 아래로 떨어진다(draw_card_hd 안에서) */
        } else if (count_art) {
            draw_count_hd(S.ph.phase == PH_READY ? (double)(now_ms() - S.phase_at) / 1000.0 : 1.9);
        } else if (play_art) {
            draw_play_hd();
        } else if (result_art) {
            draw_result_hd();
        } else if (champ_art && (champ_drawn = draw_champ_hd(champ_t))) {
            /* 그렸다 */
        } else if (hd) {
            ui_text_capture_begin(full);
            draw(full);
            n_items = ui_text_capture_end(&items);
        } else if (big_canvas && boss) {
            draw_boss(big_canvas, &S.ph);            /* 보스전의 3D 화면은 키운 화면에 바로 그린다 */
            shown = big_canvas;
        } else {
            draw(full);
            if (wipe >= 0.0) wipe_canvas(full, wipe);
            if (shrink >= 0.0f) fx_shrink_canvas(full, shrink);
        }
        fin_play_w = play_art ? hd_img->w : 0;           /* 이번 장이 진행 화면이면 다음 장이 판정일 때 잡는다 */
        int pause_state = S.have_phase && !S.rejoining ? S.ph.pause & (PAUSE_ON | PAUSE_RESUME) : 0;
        pthread_mutex_unlock(&S.mu);

        if (hd) {
            if (champ_drawn) {
                /* 1등 발표는 큰 그림에 다 그렸다 */
            } else if (rank && !fight) {
                hd_rank_from_canvas(full, items, n_items, rank_t);
                if (aw_fx_on && art_ok) {                /* 숨은 보너스 공개: 조명이 이름을 훑고 받는 사람에서 터진다 */
                    int k, ox, oy;
                    canvas_place(hd_img->w / SCREEN_W, &k, &ox, &oy);
                    art_award_fx(hd_img, &aw_fx, aw_fx_t, k, ox, oy);
                }
            } else if (!slot && !fight && !lobby && !warn && !card_hd && !count_art && !play_art && !result_art) {
                hd_from_canvas(full, items, n_items);        /* 맵 뽑기(slot)는 큰 그림에 다 그렸다: 캔버스로 덮지 않는다 */
            }
            if (wipe >= 0.0 && !slot && !fight && !lobby && !warn && !card_hd) wipe_image(hd_img, wipe);
            if (shrink >= 0.0f) fx_shrink_image(hd_img, shrink);
            pause_overlay_hd(hd_img, pause_state);
            show_hd();
            hd_shown = 1;
        } else {
            pause_overlay_canvas(shown, pause_state);
            show(shown);
        }
    }

    write_wait();                                    /* 쓰기 스레드에 맡긴 마지막 장까지 나간 뒤에 터미널을 되돌린다 */
    shutdown(sock, SHUT_RDWR);                       /* 수신 스레드를 깨운다 */
    pthread_join(t_input, NULL);
    pthread_join(t_recv, NULL);
    term_leave();
    if (S.why[0]) printf("%s\n", S.why);
    canvas_free(full);
    canvas_free(big_canvas);
    present_free(ps);
    free(out);
    return 0;
}

/* ---- 봇: 화면 없이 한 판을 끝까지 간다 ----------------------------------------- */
static void send_key(uint16_t code)
{
    input_msg_t m = { .kind = IN_KEY, .code = code };
    net_send(MSG_INPUT, 0, 0, &m, sizeof m);
}

static int bot_sec = 120;            /* --bot-sec: 봇이 스스로 끝나기까지의 초 */

/* 봇의 보트 탈출: 받은 화면을 풀어 내 칸 그림을 보고 저을 노를 고른다(core/bot_boat.h). 풀지 못하면 누르지 않는다 */
static int bot_boat_frame(const uint8_t *body, uint32_t len, uint8_t flags, int pane, int frame, boat_bot_t *b)
{
    static canvas_t *fly, *panes[PROTO_PANES];
    static frame_map_t fm;
    static frame_head_t head;
    if (!fly) {
        fly = canvas_new(PANE_W, PANE_H);
        for (int p = 0; p < PROTO_PANES; p++) panes[p] = canvas_new(PANE_W, PANE_H);
    }
    if (!fly || !panes[PROTO_PANES - 1] || pane < 0 || pane >= PROTO_PANES) return BOAT_BOT_NONE;
    if (frame_unpack(body, len, flags, &head, fly, panes, &fm) != 0 || pane >= head.n_panes) return BOAT_BOT_NONE;
    return boat_bot_key(b, frame, panes[pane]);
}

static int run_bot(int wait_players, int drop_at)
{
    static uint8_t body[PROTO_MAX_LEN];
    msg_hdr_t h;
    static const uint16_t boss_keys[] = { 'w', IN_K_LEFT, 'e', 'w', '2', 'e', IN_K_RIGHT, 'W', '3', 'e', '1', ' ', 's', 'r' };
    int frames = 0, sent_ready = 0, sent_start = 0, rounds = 0, last_phase = -1, top_n = -1, boss_seen = 0, boss_n = 0, chase_hp = 0;
    int arena = -1;                                  /* 마지막으로 받은 3D 싸움의 맵 */
    unsigned arenas = 0;                             /* 받은 맵 번호들(비트) */
    int bonus = 0;                                   /* 판정마다 받은 보너스의 합(누적 점수에 이미 들어 있다) */
    int boat = 0, my_pane = -1;                      /* 지금 판이 보트 탈출인가, 내 칸 */
    boat_bot_t boat_bot;
    boat_bot_reset(&boat_bot);
    int last_total = 0, chase_gain = 0;              /* 마지막 미니게임 판정의 누적 점수와, 추격 판정에서 누적이 그보다 는 만큼 */
    awards_msg_t aw = { .n = 0 };                    /* 판 끝의 숨은 보너스(누적 점수에 이미 들어 있다) */
    int64_t verdict_at = 0;                          /* 판정 화면이 뜬 때. 가장 짧았던 판정을 적어 둔다(검사가 본다) */
    int verdict_min = -1;
    alarm((unsigned)bot_sec);                        /* 멈춰 버리면 검사가 끝나지 않으므로(--bot-sec, 기본 120초) */
    for (;;) {
        /* 올 것이 없으면 1초마다 PING을 보낸다(서버가 말 없는 접속을 끊는다) */
        struct pollfd pf = { sock, POLLIN, 0 };
        if (poll(&pf, 1, 1000) == 0) { net_send(MSG_PING, 0, 0, NULL, 0); continue; }
        if (msg_recv(sock, &h, body, sizeof body) != 1) {
            if (rejoin() == 0) { printf("BOT 다시 접속했습니다\n"); continue; }
            printf("BOT 접속이 끊겼습니다\n");
            return 1;
        }
        if (h.type == MSG_WELCOME && h.len == sizeof(welcome_msg_t)) {
            welcome_msg_t wm;
            memcpy(&wm, body, sizeof wm);
            my_token = wm.token;
            continue;
        }
        /* 검사용(--drop-at=N): 화면을 N장 받았을 때 접속을 일부러 끊는다. 위의 재접속이 자리를 되찾아야 한다 */
        if (drop_at > 0 && (h.type == MSG_FRAME || h.type == MSG_BOSS) && frames + boss_n == drop_at && rejoin_count == 0)
            shutdown(sock, SHUT_RDWR);
        if (h.type == MSG_TOP && h.len == sizeof(top_msg_t)) top_n = body[offsetof(top_msg_t, n)];
        if (h.type == MSG_AWARDS && h.len == sizeof aw) memcpy(&aw, body, sizeof aw);
        if (h.type == MSG_FRAME) {
            ++frames;
            if (boat) {                              /* 보트 탈출: 내 차례에만 그 노를 젓는다(차례가 아닐 때 누르면 보트가 느려진다) */
                int k = bot_boat_frame(body, h.len, h.flags, my_pane, frames, &boat_bot);
                if (k != BOAT_BOT_NONE) send_key(k == BOAT_BOT_LEFT ? IN_K_LEFT : IN_K_RIGHT);
            } else if (frames % 4 == 0) {
                send_key(frames % 8 == 0 ? IN_K_LEFT : IN_K_RIGHT);
            }
            continue;
        }
        if (h.type == MSG_BOSS) {                    /* 보스전: 받은 상태 3개마다 키를 하나 누른다 */
            if (h.len >= sizeof(boss_snap_t)) {      /* 받은 맵 번호들(검사가 재접속한 사람도 같은 맵인지 본다) */
                boss_snap_t bs;
                memcpy(&bs, body, sizeof bs);
                if (bs.arena < 8) arenas |= 1u << bs.arena;
                arena = bs.arena;
            }
            if (++boss_n % 3 == 0) send_key(boss_keys[(boss_n / 3) % (int)(sizeof boss_keys / sizeof boss_keys[0])]);
            continue;
        }
        if (h.type != MSG_PHASE || h.len != sizeof(phase_msg_t)) continue;
        phase_msg_t ph;
        memcpy(&ph, body, sizeof ph);
        ph.title[sizeof ph.title - 1] = '\0';
        boat = !(ph.flags & PHASE_F_CHASE) && strcmp(ph.title, BOAT_BOT_TITLE) == 0;
        my_pane = ph.me >= 0 && ph.me < PROTO_SEATS ? ph.pane_of[ph.me] : -1;
        if (ph.phase != last_phase) {
            if (last_phase == PH_VERDICT && verdict_at) {    /* 판정 화면이 얼마나 떠 있었나 */
                int shown = (int)(now_ms() - verdict_at);
                if (verdict_min < 0 || shown < verdict_min) verdict_min = shown;
            }
            if (ph.phase == PH_VERDICT) verdict_at = now_ms();
            if (ph.phase == PH_LOBBY) sent_ready = sent_start = 0;
            if (ph.phase == PH_CARD) send_key(' ');          /* 봇은 규칙 설명을 기다리지 않는다(모두 누르면 건너뛴다) */
            if (ph.phase == PH_VERDICT && (ph.flags & PHASE_F_CHASE)) {     /* 보스전 1페이즈의 판정: 3D 싸움에 들고 갈 체력 */
                if (ph.me >= 0 && ph.me < PROTO_SEATS) {
                    chase_hp = ph.lives[ph.me];
                    chase_gain = ph.total[ph.me] - last_total;      /* 추격의 점수는 누적에 들어가지 않는다: 0이어야 한다 */
                }
            } else if (ph.phase == PH_VERDICT) {
                rounds++;
                if (ph.me >= 0 && ph.me < PROTO_SEATS) {
                    bonus += ph.bonus[ph.me];
                    last_total = ph.total[ph.me];
                }
            }
            if (ph.phase == PH_BOSS) boss_seen = 1;
            last_phase = ph.phase;
        }
        if (ph.phase == PH_LOBBY && ph.me >= 0) {
            if (!ph.ready[ph.me] && !sent_ready) { send_key(' '); sent_ready = 1; }
            int all = 1;
            for (int s = 0; s < PROTO_SEATS; s++) if (ph.seated[s] && !ph.ready[s]) all = 0;
            if (ph.me == ph.host && all && ph.n_seats >= wait_players && !sent_start) { send_key('r'); sent_start = 1; }
        } else if (ph.phase == PH_RANK) {
            int award = 0;                           /* 내가 받은 숨은 보너스. award= 칸은 top= 앞에 둔다(검사가 줄 끝을 본다) */
            for (int k = 0; k < aw.n && k < AWARD_KINDS; k++)
                if (ph.me >= 0 && ph.me < PROTO_SEATS && ((aw.award[k].winners >> ph.me) & 1)) award += aw.award[k].points;
            /* rounds는 미니게임 판정 수다(보스전 1페이즈의 판정은 세지 않는다). chase_hp는 1페이즈의 판정에서 받은 3D 싸움의
             * 체력(1페이즈를 하지 않았으면 0) */
            if (arena >= 0) printf("BOT arena=%d arenas=%d\n", arena, __builtin_popcount(arenas));
            printf("BOT rounds=%d frames=%d verdict=%d me=%d total=%d bonus=%d award=%d chase_gain=%d chase_hp=%d top=%d boss=%d\n",
                   rounds, frames, verdict_min, ph.me, ph.me >= 0 ? ph.total[ph.me] : 0, bonus, award, chase_gain, chase_hp, top_n,
                   boss_seen);
            return (rounds > 0 && frames > 0) ? 0 : 1;
        }
    }
}

/* ---- 서버 찾기(--host=auto) -------------------------------------------------------------
 * 같은 망 전체에 UDP로 "서버 있나요"를 보내고(브로드캐스트) 1초 동안 답을 모은다. 답이 온 주소가 서버다.
 * 여러 개가 답하면 목록을 찍고 먼저 답한 것을 쓴다. 이 컴퓨터에 떠 있는 서버도 찾도록 127.0.0.1에도 묻는다 */
static int find_server(int port, char *host_out, size_t cap, int *port_out)
{
    int fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0), one = 1, found = 0;
    if (fd < 0) return 0;
    setsockopt(fd, SOL_SOCKET, SO_BROADCAST, &one, sizeof one);      /* 이것 없이는 브로드캐스트 주소로 보낼 수 없다 */
    find_msg_t q = { .magic = FIND_MAGIC, .version = PROTO_VERSION };
    static const char *to[] = { "255.255.255.255", "127.0.0.1" };
    for (int k = 0; k < 2; k++) {
        struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons((uint16_t)port) };
        inet_pton(AF_INET, to[k], &a.sin_addr);
        sendto(fd, &q, sizeof q, 0, (struct sockaddr *)&a, sizeof a);
    }
    int64_t until = now_ms() + 1000;
    for (;;) {
        int64_t left = until - now_ms();
        struct pollfd pf = { fd, POLLIN, 0 };
        if (left <= 0 || poll(&pf, 1, (int)left) <= 0) break;
        find_msg_t r;
        struct sockaddr_in from;
        socklen_t flen = sizeof from;
        if (recvfrom(fd, &r, sizeof r, 0, (struct sockaddr *)&from, &flen) != (ssize_t)sizeof r || r.magic != FIND_MAGIC) continue;
        char ip[INET_ADDRSTRLEN] = "";
        inet_ntop(AF_INET, &from.sin_addr, ip, sizeof ip);
        r.host[sizeof r.host - 1] = '\0';
        printf("찾은 서버: %s:%d (%s, %d명%s)%s\n", ip, r.port, r.host, r.n_seats, r.phase == PH_LOBBY ? ", 로비" : ", 게임 중",
               r.version == PROTO_VERSION ? "" : "  버전이 달라 접속할 수 없습니다");
        if (!found && r.version == PROTO_VERSION) {
            snprintf(host_out, cap, "%s", ip);
            *port_out = r.port;
            found = 1;
        }
    }
    close(fd);
    return found;
}

/* --help, -h: 이 프로그램이 받는 옵션(아래 main의 해석과 같은 것) */
static void usage(const char *prog)
{
    printf("쓰는 법: %s [옵션]\n", prog);
    printf("  --host=주소        접속할 서버(기본 127.0.0.1). auto면 같은 망에서 찾는다\n");
    printf("  --port=N           서버의 포트(기본 %d)\n", PROTO_PORT);
    printf("  --name=이름        내 이름\n");
    printf("  --no-title         입장 화면 없이 바로 접속\n");
    printf("  --scale=N|auto     화면 배율(1~%d) 또는 창에 맞춤\n", PRESENT_MAX_SCALE);
    printf("  --gfx=auto|sixel|cell  픽셀 그림(Sixel)으로 보낼지 글자 칸으로 보낼지(기본 auto)\n");
    printf("  --no-sound         소리를 끔(SSP_SOUND=0과 같다)\n");
    printf("  --no-music         배경 음악만 끔\n");
    printf("  --no-voice         목소리만 끔\n");
    printf("  --mouse-dev=경로   보스전의 시선을 이 마우스 장치에서 읽음(/dev/input/eventN)\n");
    printf("  --mouse-turn=N     한 바퀴 도는 데 드는 마우스 움직임(기본 2400)\n");
    printf("  --airpods=주소     이 블루투스 주소의 에어팟에 연결\n");
    printf("  --airpods-gain=N   고개 각도에 곱하는 배율(기본 3)\n");
    printf("  --airpods-test     게임 없이 에어팟 센서 값을 5초 찍어 봄\n");
    printf("  --bot              화면 없이 접속해 무작위로 누르는 봇(검사용)\n");
    printf("  --wait=N           봇이 방장이면 N명이 모일 때 시작\n");
    printf("  --bot-sec=초       봇이 스스로 끝나기까지(기본 120초)\n");
    printf("  --drop-at=N        검사용: 봇이 화면을 N장 받으면 접속을 한 번 끊음(다시 붙는지 본다)\n");
    printf("  -h, --help         이 안내\n");
    printf("자세히: make help, README의 F. 사용 설명\n");
}

int main(int argc, char **argv)
{
    const char *host = "127.0.0.1", *name = "PLAYER";
    int port = PROTO_PORT, bot = 0, wait_players = 1, no_title = 0, auto_scale = 0, scale_given = 0, drop_at = 0;
    const char *gfx = "auto", *mouse_dev = NULL, *pods_addr = NULL;
    int pods_try = 0, gain_given = 0, turn_given = 0, no_sound = 0, no_music = 0;
    setvbuf(stdout, NULL, _IOLBF, 0);
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (strncmp(a, "--host=", 7) == 0)        host = a + 7;
        else if (strncmp(a, "--port=", 7) == 0)   port = atoi(a + 7);
        else if (strncmp(a, "--name=", 7) == 0)   name = a + 7;
        else if (strncmp(a, "--wait=", 7) == 0)   wait_players = atoi(a + 7);
        else if (strncmp(a, "--bot-sec=", 10) == 0) bot_sec = atoi(a + 10) > 0 ? atoi(a + 10) : 120;
        else if (strcmp(a, "--bot") == 0)         bot = 1;
        else if (strncmp(a, "--drop-at=", 10) == 0) drop_at = atoi(a + 10);
        else if (strncmp(a, "--mouse-dev=", 12) == 0) mouse_dev = a + 12;
        else if (strncmp(a, "--mouse-turn=", 13) == 0 && atof(a + 13) > 0.0) { mouse_gain = 65536.0 / atof(a + 13); turn_given = 1; }
        else if (strncmp(a, "--airpods=", 10) == 0) pods_addr = a + 10;
        else if (strncmp(a, "--airpods-gain=", 15) == 0 && atof(a + 15) != 0.0) { pods_gain = atof(a + 15); gain_given = 1; }
        else if (strcmp(a, "--airpods-test") == 0) pods_try = 1;
        else if (strcmp(a, "--no-title") == 0)    no_title = 1;
        else if (strcmp(a, "--no-sound") == 0)    no_sound = 1;
        else if (strcmp(a, "--no-music") == 0)    no_music = 1;
        else if (strcmp(a, "--no-voice") == 0)    snd_voice_enable(0);
        else if (strcmp(a, "--scale=auto") == 0)  auto_scale = 1;
        else if (strncmp(a, "--scale=", 8) == 0)  { view_scale = atoi(a + 8); scale_given = 1; }
        else if (strcmp(a, "--gfx=auto") == 0 || strcmp(a, "--gfx=cell") == 0 || strcmp(a, "--gfx=sixel") == 0) gfx = a + 6;
        else if (strcmp(a, "--help") == 0 || strcmp(a, "-h") == 0) { usage(argv[0]); return 0; }
        else { printf("모르는 옵션: %s (--help로 옵션 보기)\n", a); return 2; }
    }
    static char found_host[64];
    if (strcmp(host, "auto") == 0) {
        if (!find_server(port, found_host, sizeof found_host, &port)) { printf("같은 망에서 서버를 찾지 못했습니다. --host=주소 로 직접 알려 주세요\n"); return 1; }
        host = found_host;
    }
    if (view_scale < 1 || view_scale > PRESENT_MAX_SCALE) {
        printf("--scale은 1부터 %d까지, 또는 auto입니다\n", PRESENT_MAX_SCALE);
        return 2;
    }
    signal(SIGPIPE, SIG_IGN);
    if (!bot) {
        /* 적어 둔 에어팟(주소, 배율, 배워 둔 끄덕임)을 읽는다 */
        const char *home = getenv("HOME");
        if (home && home[0]) snprintf(pods_save, sizeof pods_save, "%s/.ssp_airpods", home);
        /* WSL이면 블루투스 어댑터를 윈도우에서 넘겨받는 것도 스스로 하고(ui/wslbt.c), 끝날 때 돌려준다 */
        pods_hooks_t hooks = { .save_path = pods_save[0] ? pods_save : NULL, .handover = wslbt_is_wsl() };
        pods_setup_init(&pods, &hooks);
        pods_nod = pods.nod;
        if (hooks.handover) atexit(pods_giveback);
        /* --airpods=주소 는 사람이 고른 것이라 묻지 않고 넘겨받는다. 그래도 같은 안내를 한 줄 남긴다 */
        if (hooks.handover && pods_addr && !no_title)
            printf("에어팟 고개 인식을 켭니다: 그동안 이 PC의 블루투스 소리가 끊깁니다. 소리는 PC 스피커나 유선 이어폰으로 "
                   "들으세요. 게임을 끄면 블루투스를 돌려줍니다\n");
        /* 설정(마우스 감도, 고개로 움직이기)을 읽는다. 이름과 고개 감도는 room과 pods가 가진 것을 그대로 쓴다 */
        if (home && home[0]) snprintf(prefs_path, sizeof prefs_path, "%s/.ssp_prefs", home);
        prefs_hooks_t ph = { .path = prefs_path[0] ? prefs_path : NULL, .room = &room, .pods = &pods };
        prefs_init(&prefs, &ph);
    }
    /* 입장 화면이 있으면 에어팟은 그 화면이 연결한다(아래). 없을 때와 --airpods-test는 여기서 기다리며 연다 */
    if (pods_addr && !bot && (no_title || pods_try)) pods_open(pods_addr);
    if (pods_try) return pods_addr ? pods_test() : (printf("--airpods=주소 를 같이 주세요\n"), 2);

    if (!bot) {
        /* 입장 화면부터 보여 준다. 여기서는 아직 서버에 붙지 않는다 */
        if (term_enter() != 0) {
            printf("터미널에서 실행해 주세요\n");
            return 2;
        }
        stop_hook();                                 /* term_enter가 건 "터미널만 되돌리고 죽기"를 "정리하고 끝내기"로 바꾼다 */
        /* 효과음(ui/snd.h): 소리 스레드가 따로 붙고 섞는다. 끝낼 때 그 스레드와 띄운 플레이어를 거둔다 */
        snd_init(!no_sound);
        bgm_setup(!no_music);                        /* 배경 음악(ui/bgm.h). 효과음을 끄면 음악도 나지 않는다 */
        atexit(snd_shutdown);
        /* 터미널이 그림을 받아 주면 화면을 픽셀 그림으로 보낸다. 그때 --scale은 그림 배율의 상한이다 */
        gfx_sixel = strcmp(gfx, "sixel") == 0 || (strcmp(gfx, "auto") == 0 && term_caps()->sixel);
        if (gfx_sixel) {
            if (scale_given && view_scale < hd_cap) hd_cap = view_scale;
            view_scale = 1;
            auto_scale = 0;
            sx = sixel_new();
            if (!sx) gfx_sixel = 0;
        }
        if (auto_scale) {
            /* 지금 터미널에 들어가는 가장 큰 배율. 글자가 작을수록(칸이 많을수록) 높아진다 */
            int cols = 0, rows = 0;
            term_size(&cols, &rows);
            view_scale = cols / SCREEN_W < rows / (SCREEN_H / 2) ? cols / SCREEN_W : rows / (SCREEN_H / 2);
            if (view_scale < 1) view_scale = 1;
            if (view_scale > PRESENT_MAX_SCALE) view_scale = PRESENT_MAX_SCALE;
        }
        full_canvas = canvas_new(SCREEN_W, SCREEN_H);
        if (view_scale > 1) big_canvas = canvas_new(SCREEN_W * view_scale, SCREEN_H * view_scale);
        ps = present_new();
        out_cap = (size_t)OUT_CAP * (size_t)view_scale * (size_t)view_scale;     /* 칸 수가 배율의 제곱으로 는다 */
        out = malloc(out_cap);
        if (!full_canvas || !ps || !out || (view_scale > 1 && !big_canvas)) {
            term_leave();
            printf("메모리가 모자랍니다\n");
            return 1;
        }
        if (!no_title) {
            /* 적어 둔(또는 옵션으로 준) 에어팟에 조용히 접속을 걸어 두고 입장 화면으로 간다. 입장을 고르면, 걸려 있던
             * 접속이 끝나기를 잠깐 기다린 뒤 열린 통로를 넘겨받는다. 배율은 화면에서 맞춘 것을 쓴다(옵션으로 줬으면 그것) */
            pods_setup_auto(&pods, pods_addr, now_ms());
            room_setup(host, port, name);
            int enter = run_title(&host, &port);
            if (room.name[0]) name = room.name;      /* 화면에서 정한(또는 적어 둔) 이름 */
            /* 통로를 여는 중이면 2.5초까지만 기다린다. 어댑터를 넘겨받는 중이면(더 오래 걸린다) 기다리지 않고 이번 판은
             * 에어팟 없이 간다: 기다리는 동안 화면이 멈춰 보인다 */
            for (int64_t until = now_ms() + 2500;
                 enter && (pods.stage == PODS_CONNECT || pods.stage == PODS_START) && now_ms() < until;) {
                pods_setup_tick(&pods, now_ms());
                usleep(20000);
            }
            pods_fd = enter ? pods_setup_take(&pods) : -1;
            if (pods_fd >= 0) {
                if (!gain_given) pods_gain = pods.gain;
                pods_nod = pods.nod;                 /* 화면에서 배운 끄덕임 */
                atexit(pods_close);
            }
            pods_setup_end(&pods);
            if (!enter) { write_wait(); term_leave(); return 0; }
        }
        /* 설정 화면의 마우스 감도. 마우스 장치는 --mouse-turn을 줬으면 그 값을 그대로 쓴다 */
        look_scale = prefs_mouse_scale(prefs.mouse);
        if (!turn_given) mouse_gain *= look_scale;
    }

    sock = connect_to(host, port);
    if (sock < 0) {
        if (!bot) term_leave();
        printf("%s:%d 에 접속할 수 없습니다\n", host, port);
        return 1;
    }
    boss_cfg_load(&boss_cfg, "boss/config.ini");     /* 뛰어오르기를 서버와 같은 수치로 그린다 */
    my_bot = bot;
    hello_msg_t hello = { .version = PROTO_VERSION, .bot = (uint8_t)bot };
    utf8_copy(hello.name, sizeof hello.name, name);
    srv_host = host;
    srv_port = port;
    memcpy(my_name, hello.name, sizeof my_name);
    if (msg_send(sock, MSG_HELLO, 0, 0, &hello, sizeof hello) != 0) { if (!bot) term_leave(); return 1; }

    if (bot) return run_bot(wait_players, drop_at);
    if (mouse_dev) mouse_open(mouse_dev);

    S.fly = canvas_new(PANE_W, PANE_H);
    for (int p = 0; p < PROTO_PANES; p++) S.panes[p] = canvas_new(PANE_W, PANE_H);
    return run_screen();
}
