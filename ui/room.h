/* 방 만들기와 방 참가: 입장 화면에서 서버를 띄우고, 다른 컴퓨터가 들어오게 포트를 열고, 방 번호로 찾아 들어간다.
 *
 * 전에는 서버를 띄우는 사람이 터미널에서 포트를 여는 관리자 명령을 치고 주소를 알아내 불러 주고, 들어가는 사람은 그 주소를
 * 옵션으로 적어 실행해야 했다(README의 "여러 명이 같이 하기"). 여기서는 그 일을 화면이 대신 한다. 기다리는 일(서버가 뜨기,
 * 윈도우에 주소 묻기, 포트 열기, 방 찾기)은 전부 room_tick이 한 걸음씩 밟아서 화면이 멈추지 않는다.
 *
 * 방 만들기(ROOM_HOST)
 *   RH_SERVER  이 컴퓨터에 서버가 이미 떠 있으면(그 포트에 접속이 되면) 그것을 쓰고, 없으면 서버를 자식 프로세스로 띄워
 *              (fork, execv) 접속이 될 때까지 기다린다. 우리가 띄운 서버는 프로그램이 끝날 때 끝낸다(room_shutdown)
 *   RH_ADDR    다른 사람에게 불러 줄 이 컴퓨터의 주소를 알아낸다. 리눅스면 getifaddrs, WSL이면 윈도우에 묻는다
 *              (WSL 안의 주소는 윈도우 뒤에 숨은 주소라 밖에서 닿지 않는다)
 *   RH_PORT    WSL에서만: 윈도우가 받은 접속을 WSL로 넘기고(netsh portproxy) 방화벽을 연다. 관리자 권한이 필요해서
 *              윈도우가 허락을 묻는 창을 한 번 띄운다. 그 관리자 프로세스는 숨은 채로 남아 표시 파일이 사라질 때까지
 *              (게임이 끝나거나 WSL이 꺼질 때까지) 기다렸다가 연 것을 도로 닫는다. 그래서 묻는 창은 한 번뿐이다
 *   RH_READY   방 번호를 보여 준다. ENTER를 누르면 자기도 들어간다
 *
 * 방 번호: 같은 공유기에 붙은 컴퓨터들은 주소의 앞부분이 같다. 그래서 주소의 뒤 두 마디만 불러 준다
 * (192.168.0.12면 "0.12"). 들어가는 쪽은 "12", "0.12", "192.168.0.12" 가운데 무엇을 쳐도 되고, 빠진 앞부분은 자기 주소의
 * 것으로 채운다(room_resolve).
 *
 * 방 참가(ROOM_JOIN): 같은 망에 "서버 있나요"를 1초마다 묻고(UDP 브로드캐스트, protocol.h의 find_msg_t) 답한 방을
 * 늘어놓는다. 다른 컴퓨터의 WSL 안에 뜬 방은 이 물음이 닿지 않으므로 방 번호를 쳐서 들어간다.
 *
 * 이름: 처음에는 이름부터 묻는다. 파일에 적어 두고 다음부터는 그 이름을 쓴다(N으로 고친다).
 *
 * 검사에서는 띄울 프로그램과 파일 자리를 바꿔 끼운다(tests/test_room.c) */
#ifndef UI_ROOM_H
#define UI_ROOM_H

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

#define ROOM_NAME_CAP 16             /* protocol.h의 PROTO_NAME_LEN과 같다. 끝의 0까지 */
#define ROOM_IP_CAP   16             /* "255.255.255.255"와 끝의 0 */
#define ROOM_FOUND    5              /* 늘어놓는 방의 수 */
#define ROOM_TYPED    20

enum { ROOM_NONE, ROOM_HOST, ROOM_JOIN };
typedef enum { RH_IDLE, RH_SERVER, RH_ADDR, RH_PORT, RH_READY, RH_FAIL } room_host_step_t;
enum { ROOM_STAY, ROOM_BACK, ROOM_GO };              /* room_key가 돌려주는 값 */
enum { ROOM_PORT_NA = -1, ROOM_PORT_SHUT, ROOM_PORT_OPEN };

typedef struct {
    const char *server;              /* 서버 실행 파일의 경로. 방 만들기에 꼭 있어야 한다 */
    const char *server_log;          /* 띄운 서버의 출력을 붙여 쓸 파일. NULL이면 버린다 */
    const char *name_path;           /* 이름을 적어 두는 파일. NULL이면 적지 않는다 */
    const char *preset_host;         /* 옵션으로 받은 서버 주소(없으면 NULL). 방 참가의 맨 위에 늘어놓는다 */
    const char *powershell;          /* 띄울 윈도우 프로그램. NULL이면 "powershell.exe", "netsh.exe" */
    const char *netsh;
    const char *marker_dir;          /* 포트를 열어 둔 동안 표시 파일을 둘 폴더. NULL이면 /tmp */
    const char *distro;              /* 그 폴더를 윈도우에서 볼 때 쓰는 WSL 이름. NULL이면 환경 변수 WSL_DISTRO_NAME */
    int wsl;                         /* WSL 안이다: 주소는 윈도우에 묻고, 방을 만들면 포트를 연다 */
    int port;                        /* 서버의 포트. 0이면 4620(PROTO_PORT) */
    int find_port;                   /* 방을 찾는 물음을 보낼 포트. 0이면 port와 같다 */
} room_hooks_t;

typedef struct {
    char ip[ROOM_IP_CAP];
    int port;
    char host[32];                   /* 그 컴퓨터의 이름 */
    int n_seats;                     /* 들어와 있는 사람 수 */
    int lobby;                       /* 로비다(아직 시작하지 않았다) */
    int ok;                          /* 버전이 같아 들어갈 수 있다 */
    int64_t seen_at;                 /* 마지막으로 답한 때 */
} room_found_t;

typedef struct {
    room_hooks_t hooks;
    int mode;                        /* ROOM_NONE, ROOM_HOST, ROOM_JOIN */
    char name[ROOM_NAME_CAP];        /* 내 이름(없으면 "") */
    int editing;                     /* 이름을 고치는 중이다 */
    char edit[ROOM_NAME_CAP];
    /* 방 만들기 */
    room_host_step_t step;
    pid_t server_pid;                /* 우리가 띄운 서버. 없으면 -1 */
    char ip[ROOM_IP_CAP];            /* 다른 사람이 접속할 이 컴퓨터의 주소 */
    int open;                        /* ROOM_PORT_* */
    char marker[128];                /* 포트를 열어 둔 동안 있는 표시 파일(없으면 "") */
    /* 방 참가 */
    char my_ip[ROOM_IP_CAP];         /* 내 주소(방 번호의 빠진 앞부분을 채운다). 아직 모르면 "" */
    room_found_t found[ROOM_FOUND];
    int n_found, sel;
    char typed[ROOM_TYPED];          /* 치고 있는 방 번호 */
    int find_fd;                     /* 방을 찾는 UDP 소켓. 없으면 -1 */
    int probe_fd;                    /* 친 방 번호의 주소에 서버가 있는지 접속해 보는 소켓(논블로킹). 없으면 -1 */
    int64_t probe_at;                /* 그 접속을 건 때 */
    int go;                          /* 접속해 보니 방이 있다: 부른 쪽이 ROOM_GO를 받은 것처럼 go_host, go_port로 들어가고 0으로 되돌린다 */
    /* 도는 자식(윈도우 프로그램)과 그 출력 */
    pid_t pid;
    int out_fd;
    char out[1024];
    size_t len;
    int64_t at, next_at;             /* 이 걸음에 들어온 때, 다음 일을 할 때(ms) */
    char note[96];                   /* 직전에 안 된 일(없으면 "") */
    /* 들어갈 곳(room_key가 ROOM_GO를 돌려줬을 때) */
    char go_host[64];
    int go_port;
} room_t;

/* ---- 방 번호 ---- */
/* 주소("192.168.0.12")의 뒤 두 마디("0.12")를 out에 적는다. 주소가 틀리면 0 */
int room_code(const char *ip, char *out, size_t cap);
/* 친 방 번호(1~4마디)의 빠진 앞부분을 my_ip에서 채워 주소를 만든다. 틀리게 쳤거나(마디가 0~255가 아님, 다섯 마디 이상,
 * 숫자와 점이 아닌 글자) 앞부분이 필요한데 my_ip를 모르면 0 */
int room_resolve(const char *typed, const char *my_ip, char *out, size_t cap);

/* 이 컴퓨터의 주소 후보(addr: 호스트 바이트 순서, flags: 그 인터페이스의 IFF_*) 가운데 다른 컴퓨터가 닿을 만한 것의 차례.
 * 켜져 있고 선이 이어져 있고 루프백이 아닌 것만, 그 가운데 사설 주소 먼저, 같으면 먼저 온 것. 없으면 -1.
 * 보통은 기본 경로가 걸린 인터페이스의 주소를 쓰고(연결한 UDP 소켓의 getsockname), 경로가 없을 때만 이것으로 고른다 */
int room_pick_ip(const uint32_t *addr, const unsigned *flags, int n);

/* ---- 순서 ---- */
/* 처음 상태로 만들고 적어 둔 이름이 있으면 읽는다 */
void room_init(room_t *r, const room_hooks_t *hooks);
/* 이름을 정하고 적어 둔다(옵션으로 이름을 받았을 때) */
void room_set_name(room_t *r, const char *name);
/* 이름 고치기를 방 화면 밖(설정 화면, ui/prefs.c)에서 쓴다. room_name_edit는 지금 이름을 채워 고치기를 시작하고, 그 뒤의
 * 키는 room_key로 보낸다(아래 "이름을 고치는 중"과 같다. ENTER로 정하면 editing이 0이 된다). room_name_cancel은 고친 것을
 * 버리고 그만둔다(이름도 파일도 그대로다) */
void room_name_edit(room_t *r);
void room_name_cancel(room_t *r);

/* 방 만들기 화면, 방 참가 화면을 열었다. 이름이 없으면 이름부터 묻는다(editing) */
void room_host_begin(room_t *r, int64_t now_ms);
void room_join_begin(room_t *r, int64_t now_ms);

/* 한 걸음. 기다리지 않는다 */
void room_tick(room_t *r, int64_t now_ms);

/* 누른 키(글자 코드 또는 IN_K_*. 한글은 UTF-8의 바이트가 하나씩 온다: 0x80 이상의 코드).
 *   이름을 고치는 중: 글자는 이름에 붙고, 백스페이스(0x7f, 8)는 한 글자를 지우고, ENTER로 정한다(빈 채로는 못 정한다)
 *   방 만들기: READY에서 ENTER → ROOM_GO(127.0.0.1). FAIL에서 ENTER → 다시. N 이름 고치기. Q → ROOM_BACK
 *   방 참가: 숫자와 점은 방 번호에 붙는다. 백스페이스. 위아래로 찾은 방을 고른다. ENTER → 친 번호가 없으면 고른 방으로
 *            ROOM_GO. 친 번호가 있으면 그 주소에 정말 방이 있는지부터 본다: 접속을 걸어 두고 ROOM_STAY를 돌려주며,
 *            room_tick이 지켜보다가 2.5초 안에 접속되면 go를 1로 하고(부른 쪽이 그때 들어간다) 안 되면 note에
 *            적는다. 없는 번호로 그냥 들어가면 접속이 실패할 때까지(2분쯤) 화면이 멈춘다(실제로 그랬다).
 *            N 이름 고치기. Q → ROOM_BACK
 * ROOM_BACK을 돌려준 뒤에는 부른 쪽이 room_leave를 부른다 */
int room_key(room_t *r, int code, int64_t now_ms);

/* 화면을 나갔다(들어가지 않고). 방을 만들던 중이었으면 띄운 서버를 끝내고 연 포트를 닫는다. 방 찾기를 멈춘다 */
void room_leave(room_t *r);

/* 프로그램이 끝난다: 띄운 서버를 끝내고(SIGTERM, 3초 뒤 SIGKILL) 연 포트를 닫는다(표시 파일을 지운다) */
void room_shutdown(room_t *r);

/* ---- 화면에 보일 것 ---- */
typedef struct {
    int mode;                        /* ROOM_HOST, ROOM_JOIN */
    char name[ROOM_NAME_CAP];
    int editing;                     /* 이름을 고치는 중이다: edit를 깜빡이는 막대와 함께 보여 준다 */
    char edit[ROOM_NAME_CAP];
    /* 방 만들기 */
    room_host_step_t step;
    char code[ROOM_IP_CAP];          /* 방 번호("0.12"). 아직 모르면 "" */
    char ip[ROOM_IP_CAP];            /* 전체 주소 */
    int open;                        /* ROOM_PORT_NA(열 필요가 없다), ROOM_PORT_SHUT(못 열었다: 이 컴퓨터에서만 들어온다), ROOM_PORT_OPEN */
    /* 방 참가 */
    room_found_t found[ROOM_FOUND];
    int n_found, sel;
    char typed[ROOM_TYPED];
    /* 둘 다 */
    char say[3][96];                 /* 안내 세 줄. 없는 줄은 "". 한 줄은 글자 칸 화면(240픽셀: 한글 12, 영문 6)에 들어가게 236픽셀 이하 */
    char note[96];
} room_view_t;

void room_view(const room_t *r, int64_t now_ms, room_view_t *v);

#endif
