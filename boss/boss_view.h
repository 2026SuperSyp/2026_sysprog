/* boss_view.h : 보스전 그리기 (클라이언트용)
 *
 * 서버가 보낸 상태(boss_snap_t) 하나로 1인칭 3D 화면을 그린다. 벽은 화면의 세로줄마다 광선을 하나씩
 * 쏘아 닿은 거리만큼의 높이로 세우고(레이캐스팅), 초파리와 다른 참가자는 세워 둔 그림처럼 거리에 맞춰 그린다.
 * 계산부(boss.c)의 상태를 바꾸지 않는다. 그림 파일을 쓰지 않고 전부 코드로 그린다. */
#ifndef SSP_BOSS_VIEW_H
#define SSP_BOSS_VIEW_H

#include "boss/boss.h"
#include "ui.h"
#include "ui/ui_internal.h"          /* keycap_press_t */

/* 방의 높이. 계산부는 평면에서만 계산하고(뛰어오른 높이만 따로 가진다), 벽이 얼마나 높은가는 그리는 쪽의 일이다 */
#define BOSS_VIEW_WALL_H   6.0f          /* 벽의 높이(칸). 천장이 이 높이에 있다. 방의 너비가 22칸이라 이보다 낮으면 납작해 보인다 */
#define BOSS_VIEW_EYE_H    0.5f          /* 서 있을 때의 눈높이(칸). 뛰어오르면 그만큼 높아진다 */
#define BOSS_VIEW_WARN_MS  2000          /* 보스전이 시작하기 전 등장 컷("WARNING")의 길이. 그 뒤에 키 안내를 띄운다 */

struct brain_map;                        /* brain/brain_host.h */
struct image;                            /* ui/hd.h */

typedef struct {
    int me;                              /* 내 참가자 번호. 관전자는 -1 */
    int watch;                           /* 내 눈으로 볼 수 없을 때(관전자, 쓰러짐) 누구의 눈으로 볼지. 쓰러진 사람이면 그다음 사람 */
    const char *name[BOSS_PLAYERS];      /* 참가자 이름. 없으면 NULL */
    int hit_ms, hurt_ms, wave_ms;        /* 내 공격이 맞은 뒤, 내가 맞은 뒤, 날갯짓 뒤로 지난 시간(ms). 없었으면 음수 */
    int block_ms;                        /* 내가 돌진을 막은 뒤로 지난 시간(ms). 없었으면 음수 */
    int dodge_ms;                        /* 내가 돌진을 뛰어넘은 뒤로 지난 시간(ms). 없었으면 음수 */
    /* 내 눈이 뛰어오른 높이. z_on이 1이면 상태에 든 내 높이 대신 z(칸)로 그린다. 뛰어오르기는 서버의 답을 기다리지
     * 않고 키를 누른 순간부터 보여야 하고, 상태가 오는 틱 사이에도 매끈하게 움직여야 해서 클라이언트가 따로 넘긴다.
     * 음수이면 내려선 뒤 살짝 주저앉은 것이다 */
    int z_on;
    float z;
    int help;                            /* 1이면 시프봇의 키 안내를 띄운다(H로 켜고 끈다). 시작하기 전에는 이것과 무관하게 띄운다 */
    keycap_press_t keys;                 /* 키 안내가 떠 있는 동안 누른 키. 안내의 자판 그림이 빛난다 */
    int age_ms;                          /* 맵 뽑기(BOSS_SLOT_MS)가 끝난 뒤 지난 시간(ms). 맵 뽑기 동안은 음수다(-BOSS_SLOT_MS부터).
                                          * 등장 컷과 시프봇이 움직이는 데 쓴다 */
    int phase2;                          /* 1페이즈(초파리 추격)를 거쳐 온 3D 싸움이다. 등장 컷에 "보스전 2페이즈"라고 적는다 */
    int end_ms;                          /* 승패가 난 뒤 지난 시간(ms). 아직이면 음수. 결정타 정지(BOSS_FINISH_MS)와 끝 연출
                                          * (폭죽, 진 화면)에 쓴다 */
    /* 내 눈의 방향. look_on이 1이면 상태에 든 내 방향 대신 look_ang(0..65535가 한 바퀴)으로 그린다.
     * 마우스로 돌린 방향은 서버를 거쳐 돌아오기 전에 화면에 먼저 보여야 해서 클라이언트가 따로 넘긴다 */
    int look_on;
    uint16_t look_ang;
    /* 초파리 뇌 표시(미니게임 화면의 것과 같은 그림). brain_rate가 NULL이면 그리지 않는다.
     * brain_map은 진짜 뇌일 때만 있다. takeoff는 초파리가 뛰어오르는 기준(달아남 반응, 0~1)이다 */
    const float *brain_stim, *brain_rate;
    const struct brain_map *brain_map;
    float takeoff;
    /* 참가자마다 로비에서 쓰는 색의 번호 + 1(자리 번호 + 1, ui/arcade.h의 ARCADE_SEAT). 0이면 참가자 번호를 쓴다.
     * 사람 모형의 옷, 작은 지도의 점, 이름 글자를 로비와 같은 색으로 그린다 */
    int color[BOSS_PLAYERS];
    /* 서버와 같은 보스전 수치(boss/config.ini). 돌진의 길이, 겨누는 시간, 날갯짓의 넓이를 그린다. NULL이면 기본값 */
    const boss_cfg_t *cfg;
    int pause_can;                       /* 혼자라서 ESC로 일시 정지할 수 있다(include/protocol.h의 PAUSE_CAN). 키 안내에 "ESC 일시 정지" */
    const struct boss_juice *juice;      /* 손맛 연출의 기억(아래 boss_juice_t). NULL이면 그 연출을 그리지 않는다(픽셀 그림만 쓴다) */
} boss_view_t;

/* ---- 연출에서 계산만 하는 곳(boss_view.c). 두 그리는 쪽이 같이 쓰고 tests/test_boss_fx.c가 본다 ----
 *
 * 돌진 예고. 초파리는 돌진하기 전에 멈춰서 겨눈다(계산부의 windup, charge_windup틱). 그 동안이 몸의 준비 동작이고,
 * 화면은 그것을 보이게 한다: 머리 위의 "!"와, 바닥에 초파리가 달려갈 길을 띠로 긋는다. 띠는 초파리의 자리에서 보는
 * 방향으로 돌진이 실제로 가는 길이(벽에 막히면 그 앞까지)이고, 너비는 부딪히는 거리(초파리와 참가자의 반지름의 합)다.
 * 겨누는 동안 초파리는 대상을 따라 돌므로 띠도 따라 돈다. 달리기 시작하면 방향이 정해지고 남은 길만 남는다 */
typedef struct {
    float x0, y0, x1, y1;            /* 길의 시작(지금 초파리의 자리)과 끝(칸) */
    float half;                      /* 띠의 반 너비(칸) */
    float ready;                     /* 겨누기가 지난 정도(0~1). 달리는 중이면 1 */
    int   running;                   /* 달리는 중이다 */
} boss_charge_fx_t;
int boss_view_charge(const boss_snap_t *b, const boss_cfg_t *c, boss_charge_fx_t *out);   /* 예고가 없으면 0 */

/* 날갯짓 예고: 날갯짓까지 이 틱 수 안으로 남았으면 바닥에 그 넓이의 고리를 긋고 날개를 들기 시작한다 */
#define BOSS_VIEW_WAVE_WARN 10
int boss_view_wave_warn(const boss_snap_t *b);         /* 남은 틱. 예고할 때가 아니면 -1 */

/* 결정타(boss.h의 BOSS_FINISH_MS): 승패가 일격으로 났는가. 시간이 다 되어 끝난 것은 아니다 */
enum { BOSS_FINISH_NONE = 0, BOSS_FINISH_BLOW, BOSS_FINISH_WIPE };   /* 초파리를 쓰러뜨렸다, 참가자가 모두 쓰러졌다 */
int boss_view_finisher(const boss_snap_t *b);

/* 누구의 눈으로 볼지: 내가 살아 있으면 나, 아니면 고른 사람(watch)부터 살아 있는 사람. 모두 쓰러져 끝났으면 마지막 순간을
 * 보여 주려고 쓰러진 사람의 눈을 쓴다(내가 참가자였으면 나, 관전자면 마지막에 쓰러진 사람). 볼 눈이 없으면 -1 */
int boss_view_eye(const boss_snap_t *b, const boss_view_t *v);

/* 졌을 때(시간이 다 됐거나 모두 쓰러졌을 때) 결과와 함께 뜨는 큰 글자("졌어요...")가 내려앉는 모습. 두 그리는 쪽이 같이 쓴다.
 * ms는 결과가 뜬 뒤 지난 시간이다. BOSS_LOSE_WAIT ms 동안은 화면만 어두워지고 글자가 없다(-1). 그 뒤 글자가 제자리보다
 * 조금 위에서 나타나 빨리 내려오다 천천히 앉고, BOSS_LOSE_SETTLE ms에 멈춘다. 돌려주는 값은 제자리보다 위에 있는 정도
 * (0~1000, 1000이 나타난 자리, 0이 제자리)다. 번쩍임과 흔들림은 없고, 멈춘 뒤로는 그림이 바뀌지 않는다 */
#define BOSS_LOSE_WAIT   250
#define BOSS_LOSE_SETTLE 1000
int boss_view_lose_rise(int ms);

/* 파리채 휘두름: 화면 오른쪽에서 왼쪽으로 크게 가로지르는 한 번. 1인칭(손의 파리채), 다른 참가자가 쥔 것, 글자 화면이
 * 같은 시간표를 쓴다. 서버는 휘두르는 키를 받은 그 틱에 맞힘을 정하고, 그 틱의 상태에 맞힘(빗나감) 사건과 cool =
 * swat_cooldown이 같이 온다. 그래서 그 틱을 0틱("때리는 순간")으로 두고 머리가 조준 표시 바로 아래를 지나게 한다.
 * 그 앞의 젖힌 자세(-1틱, 오른쪽 위)는 0틱 그림에 잔상으로 남는다. 1~2틱에 왼쪽 아래로 빠져나가며 느려지고(처음이
 * 빠르고 끝이 느리다), 그 뒤 화면 아래로 내려갔다가 오른쪽 아래의 제자리로 올라온다(조준 표시와 초파리를 다시 가리지
 * 않게). 자리는 화면 너비를 480으로 나눈 단위(G)로 조준 표시(화면 가운데)에서 잰다. 오른쪽과 아래가 +이고, 화면은
 * 가로 -240~240, 세로 -134~134다 */
#define BOSS_SWING_TICKS 7               /* 0틱부터 이 틱에 제자리다. swat_cooldown(8틱) 안이라 연달아 휘둘러도 이어진다 */
#define BOSS_SWING_REACH 76.0f           /* 크기 1에서 머리의 가운데부터 손잡이 끝까지(G) */
typedef struct { float x, y, th, k; } boss_swing_pose_t;   /* 머리의 가운데, 자루의 기울기(머리가 왼쪽으로 +, 라디안), 크기 */
typedef struct {
    boss_swing_pose_t at;
    int n_ghost;                         /* 잔상(같은 머리를 옅게). 빨리 지나가는 틱에만 있다 */
    boss_swing_pose_t ghost[2];
    float ghost_a[2];                    /* 잔상의 진하기(0~1) */
} boss_swing_t;
void boss_view_swing_pose(float t, boss_swing_pose_t *o);    /* t: 0틱부터 지난 틱(소수). -1이 젖힌 자세 */
void boss_view_swing(int k, boss_swing_t *o);                /* k틱째의 그림. k가 음수이거나 끝났으면 제자리 */
void boss_view_swing_hand(const boss_swing_pose_t *p, float *x, float *y);    /* 손잡이 끝의 자리 */
/* i번 참가자가 파리채를 휘두른 지 몇 틱째인가(상태의 cool로 센다). 휘두르는 중이 아니면 -1. c가 NULL이면 기본값.
 * 승패가 나면 서버는 마지막 상태를 더 보내지 않아 cool이 멈춘다. 그때는 end_ms(boss_view_t의 것)로 이어 센다:
 * 결정타 정지(BOSS_FINISH_MS) 동안은 때리는 순간에 멈춰 있고, 그 뒤 한 틱(50ms)에 하나씩 가서 제자리로 돌아온다
 * (끝 연출 내내 채가 조준점과 초파리를 가리지 않게). 아직 싸우는 중이면 end_ms는 음수다 */
int boss_view_swing_tick(const boss_snap_t *b, int i, const boss_cfg_t *c, int end_ms);

/* 초파리가 쓰러지는 모션(그리기만). 결정타로 이겼을 때 결정타 정지(BOSS_FINISH_MS)가 풀린 순간부터 결과가 떠 있는
 * 동안: 맞은 충격에 몸이 튀어 오르고, 공중에서 반 바퀴 돌아 배를 위로 한 채 떨어진다. 뛰어오름과 뒤집힘은 결과 띠
 * (격파 연출 0.9초 뒤)가 덮기 전에 끝난다. 떠 있다가 맞았으면 그 높이에서 같은 식으로 튀어 오른다.
 *   0~100ms     움찔: 몸이 눌린다
 *   100~600ms   때린 사람의 반대쪽으로 조금 밀리며 포물선으로 뛰어오른다(꼭대기는 한 번). 오르는 동안 옆으로 돌기
 *               시작해 꼭대기에서 반쯤(옆으로 누움), 떨어질 때 반 바퀴(배가 위). 날개는 펼쳐진 채 펄럭이고 다리는 벌어진다
 *   600~750ms   등으로 바닥에 떨어져 한 번 작게 튕긴다(먼지가 조금 인다)
 *   750~1050ms  다리를 몸 쪽으로 오므린다. 눈의 빛(과 머리 속 뇌의 빛)이 꺼진다
 *   1050~BOSS_DIE_MS 바르르 두 번 떨고 멈춘다. 그 뒤로는 값이 바뀌지 않는다 */
#define BOSS_DIE_MS      1300
#define BOSS_DIE_LAND_MS 600
typedef struct {
    float roll;                          /* 옆으로 돈 각(라디안, 0~π, 줄지 않는다). π면 배가 위다. 도는 쪽은 그리는 쪽이 정한다 */
    float pitch;                         /* 머리를 든 각(라디안) */
    float fall;                          /* 바닥에서 들린 높이(칸, 0 이상): 뛰어오른 것, 튕긴 것 */
    float sink;                          /* 몸이 누운 정도(0~1). 1이면 서 있는 높이 대신 등이 바닥에 닿는 높이 */
    float squash;                        /* 맞은 충격에 몸이 눌린 정도(0~1) */
    float push;                          /* 때린 사람의 반대쪽으로 밀려난 거리(칸) */
    float dust;                          /* 떨어진 자리의 먼지(0이면 없고, 0~1은 일어난 뒤 지난 몫) */
    float spread;                        /* 다리가 힘이 풀려 벌어진 정도(0~1) */
    float curl;                          /* 다리를 몸 쪽으로 오므린 정도(0~1) */
    float wing;                          /* 날개를 펼친 정도(0~1) */
    float flap;                          /* 날개의 펄럭임(라디안, 들어 올리는 각에 더한다) */
    float eye;                           /* 눈의 빛(1이면 살아 있을 때 그대로, 0이면 꺼짐) */
} boss_die_t;
/* ms: 결정타 정지가 풀린 뒤 지난 시간(음수면 아직: 서 있는 그대로). h0: 죽을 때 떠 있던 높이(칸).
 * jump: 바닥에서 뛰어오르는 높이(칸). 끈끈이에 붙어 있었으면 낮게 준다 */
void boss_view_die(int ms, float h0, float jump, boss_die_t *o);
/* 이 상태와 결과가 뜬 뒤 지난 시간(boss_view_t의 end_ms)으로 본 쓰러짐의 ms. 결정타로 이긴 것이 아니면 -1 */
int boss_view_die_ms(const boss_snap_t *b, int end_ms);

/* 3D 초파리의 머리 속에서 빛나는 뇌. 진짜 뇌로 도는 판에서만 쓴다(뇌 지도가 온 판. 가짜 뇌는 빛내지 않는다).
 * 값은 왼쪽 위 뇌 표시와 같은 것(틱마다 받은 자극 stim과 반응 rate)이다:
 *   level   자극(다가옴, 물체, 단맛, 다가오는 벽)과 반응(도주, 걷기, 방향 전환, 후진, 먹기, 착지, 날며 꺾기)의 합을
 *           BOSS_GLOW_FULL로 나눈 것(0~1). 클수록 밝다
 *   left, right  좌우 반쪽의 밝기 배율. 왼쪽 자극과 반응의 합이 오른쪽보다 크면 왼쪽 반이 더 밝다(1 언저리)
 *   flash   명령 뉴런이 발화한 틱(boss_view_brain_fired)부터 BOSS_GLOW_FLASH틱 동안 1에서 0으로 줄어드는 번쩍임
 *   pulse   평소의 은은한 맥박(초당 1번, 0.85~1) */
#define BOSS_GLOW_FULL  2.5f
#define BOSS_GLOW_FLASH 6
#define BOSS_GLOW_GAP   7                /* 번쩍임 사이의 가장 짧은 틱(초당 3번 넘게 번쩍이지 않게) */
typedef struct { float level, left, right, flash, pulse; } boss_glow_t;
/* since_fire: 마지막으로 발화한 틱부터 지난 틱(없었으면 큰 값) */
void boss_view_brain_glow(const float *stim, const float *rate, int since_fire, int tick, boss_glow_t *o);
/* 이번 틱에 명령 뉴런이 새로 발화했는가: 도주(DNp01)가 뛰는 기준(takeoff)을 넘거나, 걷기, 방향 전환, 후진, 먹기, 착지,
 * 날며 꺾기 명령이 0.5를 넘어선 틱(지난 틱 prev에는 밑이었다) */
int boss_view_brain_fired(const float *rate, const float *prev, float takeoff);

/* ---- 손맛 연출의 기억(boss_view.c의 boss_juice_*). 클라이언트가 상태를 받을 때마다 먹이고, 3D 화면이 읽는다 ----
 * 받는 상태는 틱을 건너뛸 수 있다(서버가 최신 것만 보내는 칸에 둔다). 그래서 맞힘은 사건이 아니라 초파리 체력이 준 것으로
 * 센다(그 틱의 맞힘 사건이 있으면 그 수만큼, 없으면 하나).
 *   피해 숫자  체력이 준 틱부터 BOSS_POP_TICKS틱 동안 초파리 머리 위에서 준 만큼의 "-10"이 떠오른다
 *   팀 연타    누가 때렸든 다음 맞힘이 BOSS_CHAIN_GAP틱 안에 오면 연타 수가 하나 는다(2부터 "연타 x2"). 늦으면 1부터 */
#define BOSS_POP_TICKS  12
#define BOSS_POPS       4
#define BOSS_CHAIN_GAP  40
typedef struct { int tick, dmg, chain; } boss_pop_t;
typedef struct boss_juice {
    int have;                            /* 한 번이라도 먹였다 */
    int tick, hp;                        /* 마지막으로 먹인 상태의 틱과 초파리 체력 */
    boss_pop_t pop[BOSS_POPS];           /* 피해 숫자(돌려 쓴다) */
    int n_pop;                           /* 지금까지 띄운 수(다음 칸은 n_pop % BOSS_POPS) */
    int chain, chain_tick;               /* 팀 연타 수와 마지막 맞힘의 틱 */
    float esc;                           /* 마지막으로 먹인 뇌의 달아남 반응(모르면 -1) */
    int flee_tick;                       /* 달아남 반응이 뛰는 기준을 넘어선 틱(없었으면 아주 작은 값) */
    int rage, rage_tick;                 /* 화났다(이번 싸움에서 한 번), 화가 난 틱(처음 볼 때 이미 화나 있었으면 아주 작은 값) */
    int block_tick, block_stun;          /* 누군가 돌진을 막아 낸 틱, 지금의 멈춤이 막기 때문인가(끈끈이에 붙으면 0) */
    int last, last_tick;                 /* 막타 찬스에 들었다(한 싸움에 한 번), 든 틱(처음 볼 때 이미 들어 있었으면 아주 작은 값) */
    int hold_tick;                       /* 초파리의 자세를 멈춰 그리기 시작한 틱(BOSS_HOLD_TICKS 동안) */
    boss_snap_t held;                    /* 멈춰 그릴 자세(그 틱의 상태) */
} boss_juice_t;
/* 새 상태 하나. 틱이 거꾸로 가면 새 싸움으로 보고 처음부터 센다(그 상태에서 이미 준 체력은 숫자로 띄우지 않는다) */
void boss_juice_feed(boss_juice_t *j, const boss_snap_t *b);
int  boss_chain_next(int chain, int last_tick, int tick);   /* last_tick에 chain이었고 tick에 맞혔을 때의 연타 수 */
int  boss_juice_chain(const boss_juice_t *j, int tick);     /* tick에 이어지고 있는 연타 수. 끊겼으면 0 */

/* 초파리 망설임 게이지: 머리 위의 짧은 막대가 뇌의 달아남 반응(도약, 왼쪽 위 뇌 표시의 그 값)을 뛰는 기준(takeoff)과 견준다.
 * 막대의 BOSS_FLEE_MARK 자리에 기준선이 있다. 돌진을 겨누는 동안과, 반응이 기준의 BOSS_FLEE_SHOW배를 넘은 동안 보인다.
 * 기준의 BOSS_FLEE_NEAR배를 넘으면(아슬아슬) 막대가 1픽셀씩 떨리고 땀방울이 맺힌다. 기준을 넘어서는 틱에 "도망!"이
 * BOSS_FLEE_TICKS틱 동안 찍힌다(그 틱에 초파리가 실제로 뛰어오른다). 값은 서버가 그 틱에 보낸 뇌의 반응 그대로다 */
#define BOSS_FLEE_MARK  0.8f
#define BOSS_FLEE_SHOW  0.6f
#define BOSS_FLEE_NEAR  0.85f
#define BOSS_FLEE_TICKS 16
enum { BOSS_FLEE_CALM = 0, BOSS_FLEE_UP, BOSS_FLEE_EDGE, BOSS_FLEE_OVER };
int  boss_flee_level(float esc, float takeoff);             /* BOSS_FLEE_*. takeoff가 0 이하면 CALM */
/* 뇌의 값을 받을 때마다(boss_juice_feed 뒤에). esc가 음수면 모른다 */
void boss_juice_brain(boss_juice_t *j, int tick, float esc, float takeoff);

/* 분노 전환: 초파리 체력이 BOSS_RAGE_PCT% 밑으로 내려가면(배경 음악이 한 단계 거세지는 때와 같다, ui/bgm.c) 한 싸움에 한 번
 * 초파리의 자세가 BOSS_HOLD_TICKS틱 멈춰 그려지고(boss_juice_held), 그 뒤로 겹눈이 짙은 빨강이 되며, "초파리가 화났다!"가
 * BOSS_RAGE_TICKS틱 뜬다. 처음 본 상태가 이미 그 밑이면 겹눈만 짙고 멈춤과 글은 없다 */
#define BOSS_RAGE_PCT   40
#define BOSS_HOLD_TICKS 4
#define BOSS_RAGE_TICKS 30
int  boss_rage_hp(int hp, int hp_max);                      /* 그 체력이 화난 체력인가 */
/* 막기 성공: 누군가 돌진을 막아 내면(BOSS_EV_BLOCK) 그 틱의 자세로 BOSS_HOLD_TICKS틱 멈춰 그리고, 막혀서 멈춘 동안 머리 둘레를
 * 작은 별이 돌며, "지금 때려!"가 BOSS_BLOCK_TICKS틱 뜬다(막은 사람만이 아니라 모두에게). 막는 소리는 한 음 높다 */
#define BOSS_BLOCK_TICKS 24
int  boss_juice_dazed(const boss_juice_t *j, const boss_snap_t *b);   /* 막혀서 멈춰 있다(별이 돈다) */
/* 막타 찬스: 초파리 체력이 BOSS_LAST_PCT% 이하가 되면 위 체력 막대가 8틱마다 금빛과 흰빛 사이를 숨쉬듯 오가고, 한 싸움에 한 번
 * "막타 찬스!"가 BOSS_LAST_TICKS틱 뜬다. 쓰러뜨린 사람은 점수 BOSS_LAST_BONUS(boss.h)를 더 받고, 격파 화면의 결과 상자에
 * "막타 +30 · 이름"이 붙는다(boss_view_killer) */
#define BOSS_LAST_PCT   10
#define BOSS_LAST_TICKS 30
int  boss_last_hp(int hp, int hp_max);                      /* 막타 찬스의 체력인가(0은 아니다) */
int  boss_view_killer(const boss_snap_t *b);                /* 쓰러뜨림 사건의 막타 주인(참가자 번호). 모르면 -1 */
/* tick에 초파리를 멈춘 자세로 그려야 하면 그 자세의 상태, 아니면 NULL */
const boss_snap_t *boss_juice_held(const boss_juice_t *j, int tick);

/* full은 240x134이거나 그것을 배율 N으로 키운 크기(240N x 134N)다. 키운 화면이면 3D는 그 크기에 맞춰
 * 촘촘하게 그리고, 글자와 상태 줄은 화면에 비해 작게 그려서 3D 화면이 넓어진다. */
void boss_view_draw(canvas_t *full, const boss_snap_t *b, const boss_view_t *v);

/* 초파리가 지금 떠 있는 높이(칸). 두 그리는 쪽이 같이 쓴다. 한 프레임에 한 번 부른다 */
float boss_view_fly_lift(const boss_snap_t *b);

/* 같은 화면을 픽셀 그림에 그린다(boss_view_hd.c). 화면을 Sixel 그림으로 보낼 때 쓴다. 색을 마음대로 쓸 수 있어서
 * 벽과 바닥에 무늬와 명암을 넣고 가장자리를 부드럽게 그린다. 그림의 크기는 240x134의 정수배여야 한다.
 * 시프봇의 키 안내는 그리지 않는다(그때는 boss_view_draw로 240x134에 그린 것을 키워 쓴다). */
void boss_view_draw_hd(struct image *im, const boss_snap_t *b, const boss_view_t *v);

/* 보스전이 시작하기 전의 등장 컷(BOSS_VIEW_WARN_MS)을 픽셀 그림에 그린다(boss_intro_hd.c): 아래위의 검은 띠, 어둠 속의
 * 두 눈, "WARNING"과 경고 띠, 빛이 쓸고 지나가며 드러나는 글자로 찍은 거대 초파리, 그 옆에서 물결처럼 켜지는 초파리의
 * 뇌(뉴런의 실제 자리), 이름과 뉴런 수, 차오르는 체력 막대. age_ms는 보스전 단계에 들어온 뒤 지난 시간, hp는 초파리의
 * 체력이다. phase2가 1이면(1페이즈 추격을 거쳐 왔다) WARNING 밑의 한 줄을 "보스전 2페이즈"로 쓴다.
 * 글자 칸으로 보낼 때는 boss_view_draw가 따로 만든 컷(draw_warning)을 240x134에 그린다 */
void boss_view_warning_hd(struct image *im, int age_ms, int hp, int phase2);

/* ---- 맵 뽑기(boss.h의 BOSS_SLOT_MS). 등장 컷 앞에 "결전 장소는?" ----
 * 세 맵의 카드가 돌림판처럼 세로로 돌다가 점점 느려져 서버가 정한 맵(boss_snap_t의 arena)에 "팡" 하고 멈추고, 맵 이름이
 * 크게 뜬다. boss_view_slot은 연출이 시작된 뒤 ms에서 돌림판의 자리(카드 단위. 정수이면 그 카드가 가운데에 섰다)다.
 * 처음엔 빠르고(초당 약 20장) 점점 느려져 BOSS_VIEW_SLOT_STOP_MS에 arena에 멈춘 뒤로는 그대로다(순수 함수).
 * 가운데의 카드가 바뀔 때마다 북, 멈출 때 쾅(클라이언트). 글자 칸으로 보낼 때는 boss_view_draw가 age_ms < 0일 때 그린다 */
#define BOSS_VIEW_SLOT_STOP_MS 1900
#define BOSS_VIEW_SLOT_TURNS   4         /* 멈추기 전에 세 맵을 도는 바퀴 수 */
float boss_view_slot(int ms, int arena);
int   boss_view_slot_card(float pos);    /* 가운데에 가장 가까운 카드의 맵(0..BOSS_ARENAS-1) */
const char *boss_view_arena_name(int arena);
/* 픽셀 그림에 그린다(boss_view_hd.c). 카드마다 그 맵을 그리는 함수로 작게 그린 한 장을 처음 한 번 만들어 둔다 */
void boss_view_slot_hd(struct image *im, int ms, int arena);

#endif
