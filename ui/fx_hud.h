/* fx_hud.h : 미니게임 진행 화면(픽셀 그림)의 위 띠와 점수 명찰에 얹는 보상 연출 (코어 전용, ui/fx_hud.c)
 *
 * 받는 값은 진행 화면이 이미 가진 것뿐이다(칸마다의 점수, 초파리 점수, 내 콤보, 남은 틱, 앞뒤 바뀜). 서버와 통신 규약은
 * 그대로다. 사건은 직전에 본 틱과 지금 틱의 차이로만 가린다(fxh_step). 연출은 층을 나눠 아낀다:
 *   층 1  득점        점수가 오른 사람(또는 초파리)의 점수 옆(오른쪽 열의 작은 명찰은 위)에서 작은 "+N"이 떠올랐다가
 *                     사라진다(매 득점, 작게)
 *   층 2  콤보 마디    내 콤보가 3, 5, 10, 20, 30에 닿을 때만 위 띠의 알림 자리에 큰 픽셀 글자 "5콤보!"와 둘레 고리
 *   층 3  판세 변화    내가 초파리를 앞지른 순간 "역전!"(같은 표시는 FXH_FLIP_GAP틱 안에 다시 띄우지 않는다)
 *   판 전체의 알림     남은 시간이 10초에 들어선 순간 "마지막 10초!"를 화면 가운데쯤인 초파리 칸 위에 크게(나타날 때
 *                     한 번 커졌다 제 크기로, FXH_NOTICE_LIFE틱 머문다. 줄은 ui/fx_pane.h의 fx_pane_notice_pick)와
 *                     시간 판이 한 번 밝게 뒤집힘. 그 뒤로는 시간 판이 커지고 따뜻한 색이 된다. 도화선에는 10초 자리에
 *                     눈금이 있다. 모두에게 같은 알림이라 위 띠의 알림 자리와 따로 뜬다
 * 알림 자리(위 띠, 시간 판 오른쪽)에는 내 일에 대한 큰 글자(콤보 마디, 역전)가 한 번에 하나만 뜬다. 높은 층이 낮은 층을
 * 밀어낸다.
 * 깜빡임: 같은 자리의 밝기가 1초에 세 번 넘게 뒤집히지 않는다(한 상태를 4틱 이상 둔다). 화면 전체를 번쩍이지 않는다.
 *
 * 계산(fxh_*)은 상태를 인자로 받아 검사에서 부른다. 그리는 쪽(fx_hud_*)은 상태 하나를 쓰고 그리는 스레드에서만 부른다. */
#ifndef SSP_FX_HUD_H
#define SSP_FX_HUD_H

#include "ui/arcade.h"

#define FXH_PANES 8                  /* 칸 수의 한도(art_play_t의 name[8]과 같다) */
#define FXH_FLY   FXH_PANES          /* 점수 자리 번호: 칸은 0..FXH_PANES-1, 초파리는 FXH_FLY */
#define FXH_SLOTS (FXH_PANES + 1)

#define FXH_POP_LIFE   12            /* "+N"이 떠 있는 틱 */
#define FXH_POP_MERGE  8             /* "+N"이 뜬 뒤 이 틱이 지나기 전의 득점은 같은 "+N"에 더한다 */
#define FXH_POP_RISE   4             /* "+N"이 떠오르는 높이(격자 칸) */
#define FXH_FLIP_GAP   36            /* "역전!"을 다시 띄우기까지의 틱(1.8초) */
#define FXH_TEN        200           /* 마지막 10초(틱). 남은 틱이 이 값 이하가 되는 순간이 "10초 진입"이다 */
#define FXH_FLASH      2             /* 10초 진입 때 시간 판을 밝게 뒤집어 두는 틱 */
#define FXH_PULSE      4             /* 마지막 10초에 시간 판 테두리 색이 바뀌는 간격(틱). 4틱 이상이어야 1초에 세 번을 넘지 않는다 */
#define FXH_RING_LIFE  6             /* 콤보 마디 고리 하나가 퍼지는 틱 */

#define FXH_NOTICE_LIFE 40           /* "마지막 10초!"가 초파리 칸 위에 머무는 틱(2초) */

/* 알림 자리의 큰 글자. 번호가 클수록 높은 층이다. FXH_STAMP_TEN은 알림 자리가 아니라 초파리 칸 위의 알림(fxh_notice_now) */
enum { FXH_STAMP_NONE, FXH_STAMP_MARK, FXH_STAMP_TEN, FXH_STAMP_FLIP };
/* fxh_step이 돌려주는 사건(여러 개가 함께 올 수 있다) */
enum { FXH_EV_RESET = 1, FXH_EV_GAIN = 2, FXH_EV_MARK = 4, FXH_EV_FLIP = 8, FXH_EV_TEN = 16, FXH_EV_BANNER = 32 };

/* 한 틱에 보는 것 */
typedef struct {
    int round, n_ticks, ticks_left;  /* 틱은 n_ticks - 1 - ticks_left */
    int phase2;                      /* 보스전 2페이즈 */
    int n, me;                       /* 칸 수와 크게 보이는 칸 */
    int score[FXH_PANES];            /* 칸마다의 점수 */
    int fly;                         /* 초파리 점수 */
    int combo;                       /* 크게 보이는 칸의 콤보(juice) */
    int flip;                        /* 앞뒤가 바뀐 알림(hud->flip): 1 내가 앞지름, -1 따라잡힘, 0 없음 */
    int quiet;                       /* 빨리 감는 중: 새 연출을 띄우지 않는다(값만 따라간다) */
    int fever;                       /* 크게 보이는 칸이 피버 중이다(juice) */
    int gold;                        /* 골든 타임(core/late.h, hud->gold): 0 아님, 1 곧(1초 전), 2 점수가 두 배인 3초 */
} fxh_in_t;

typedef struct { int amount, tick; } fxh_pop_t;   /* amount가 0이면 없다 */

typedef struct {
    int have;                        /* 기준을 잡았다 */
    int tick, round, n_ticks, phase2, n, me;
    int score[FXH_SLOTS];            /* 지난번에 본 점수 */
    int left, combo, flip;           /* 지난번에 본 남은 틱, 콤보, 앞뒤 바뀜 */
    int first_left;                  /* 이 라운드에서 처음 본 남은 틱(10초 진입은 그 전에 10초보다 많이 남았어야 한다) */
    fxh_pop_t pop[FXH_SLOTS];
    int stamp, stamp_tick, stamp_val;/* 알림 자리의 큰 글자(FXH_STAMP_*), 뜬 틱, 콤보 마디의 값 */
    int flip_tick;                   /* 마지막으로 "역전!"을 띄운 틱 */
    int ten_tick;                    /* 10초에 들어선 틱 */
    int fever, fever_n;              /* 지난번에 본 피버, 이 라운드에서 피버에 들어간 수 */
    int sky, sky_from, sky_tick;     /* 하늘(FXH_SKY_*), 바뀌기 전의 하늘, 바뀌기 시작한 틱 */
    int banner, banner_tick;         /* 위 띠를 가로지르는 큰 글자(FXH_BANNER_*)와 뜬 틱 */
    int gold;                        /* 지난번에 본 골든 타임(fxh_in_t의 gold) */
} fxh_state_t;

#define FXH_NEVER (-1000000)

void fxh_reset(fxh_state_t *s);
/* 그리는 장마다 부른다. 새 틱일 때만 일하고 FXH_EV_*를 돌려준다. 같은 틱을 다시 주면 아무것도 하지 않는다(0).
 * 라운드, 판 길이, 보스전 2페이즈, 칸 수가 바뀌거나 틱이 되돌아가면 새 라운드로 보고 기준만 잡는다(FXH_EV_RESET) */
int  fxh_step(fxh_state_t *s, const fxh_in_t *in);

/* 콤보가 prev에서 cur로 오를 때 닿은 마디(3, 5, 10, 20, 30 가운데 가장 큰 것). 없으면 0 */
int  fxh_mark(int prev, int cur);

/* "+N"의 때: 뜬 뒤 age틱에 떠오른 높이(격자 칸), 보이는지, 색의 단계(0 막 뜬 흰색, 1 보통, 2 사라지며 어두움) */
int  fxh_pop_rise(int age);
int  fxh_pop_on(int age);
int  fxh_pop_shade(int age);
/* 슬롯의 "+N"(없으면 0)과 뜬 뒤 지난 틱 */
int  fxh_pop_at(const fxh_state_t *s, int slot, int *age);

/* 알림 자리의 큰 글자가 떠 있는 틱 수와 지금 떠 있는 것(없으면 FXH_STAMP_NONE). age에 뜬 뒤 지난 틱 */
int  fxh_stamp_life(int stamp, int val);
int  fxh_stamp_now(const fxh_state_t *s, int *age);
/* 초파리 칸 위의 판 전체 알림: 지금 떠 있으면 FXH_STAMP_TEN과 뜬 뒤 지난 틱. 없으면 FXH_STAMP_NONE */
int   fxh_notice_now(const fxh_state_t *s, int *age);
float fxh_notice_scale(int age);              /* 뜬 뒤 age틱의 크기(첫 틱이 가장 크고 몇 틱 안에 1배) */
/* 콤보 마디 고리: 마디가 뜬 뒤 age틱에 k번째 고리(0부터)가 퍼진 정도(1부터, 없으면 0). 마디가 클수록 고리가 많다 */
int  fxh_ring(int val, int k, int age);

/* 시간 판의 모양 */
typedef struct {
    int last10;                      /* 마지막 10초(판이 10초보다 길 때만): 시간 판이 커지고 따뜻한 색이 된다 */
    int flash;                       /* 10초에 막 들어섰다: 판을 밝게 뒤집는다(FXH_FLASH틱, 한 번) */
    int pulse;                       /* 테두리 색의 단계(0 또는 1). FXH_PULSE틱마다 바뀐다 */
    int beat;                        /* 초 숫자가 바뀐 뒤 첫 틱이다(숫자가 한 칸 뛴다) */
} fxh_timer_t;
/* ten_age는 10초에 들어선 뒤 지난 틱(못 봤으면 음수) */
fxh_timer_t fxh_timer(int n_ticks, int ticks_left, int ten_age);

/* 피버(ui/fx_big.h의 4). 피버에 들어가면 하늘이 아래에서 위로 세 걸음에 달아오르고(FXH_SKY_FEVER), 콤보 단계가 오르면
 * 다음 하늘이 같은 걸음으로 차오른다: 10콤보 속도선(FXH_SKY_SPEED), 20콤보 밤하늘과 별똥별(FXH_SKY_NIGHT), 30콤보 네온
 * 전광판(FXH_SKY_NEON). 하늘은 피버 여부와 콤보로만 정해진다. 피버가 끊기면 바로 보통 하늘이다(빨리 감기에는 걸음 없이
 * 바로 바꾼다). 큰 글자는 위 띠를 오른쪽 밖에서 왼쪽 밖으로 가로지르며 남은 시간 숫자의 오른쪽(판 수와 알림 자리)에서
 * 머문다: 라운드의 첫 피버에 "FEVER!", 20콤보에 "20콤보!", 30콤보에 "30콤보!"(10콤보는 알림 자리의 "10콤보!").
 * 지나갈 때는 시간 판의 초시계와 숫자, 시프봇 열(말풍선) 뒤로 지나간다(남은 시간과 말풍선은 언제나 보인다). 나가면서 시간 판
 * 뒤로 들어가기 시작하면 앞의 숫자는 통째로 빠진다("20콤보!"가 "0콤보!"로 읽히지 않게, fxh_banner_text). 떠 있는 동안
 * 알림 자리의 작은 글자와 두 딱지, 시간 판의 판 수는 쉬고, 같은 때의 콤보 마디 글자는 띄우지 않는다(큰 글자가 대신한다) */
enum { FXH_SKY_PLAIN, FXH_SKY_FEVER, FXH_SKY_SPEED, FXH_SKY_NIGHT, FXH_SKY_NEON, FXH_SKY_N };
/* FXH_BANNER_GOLD: 골든 타임(core/late.h)이 시작한 틱에 "골든 타임!"이 같은 길로 가로지른다(글자와 꼬리는 금빛 두 색) */
enum { FXH_BANNER_NONE, FXH_BANNER_FEVER, FXH_BANNER_20, FXH_BANNER_30, FXH_BANNER_GOLD };
#define FXH_BANNER_LIFE 28           /* 큰 글자가 가로지르는 틱 */
#define FXH_SKY_STEP    2            /* 하늘이 바뀌는 한 걸음(틱). 세 걸음이다 */
int   fxh_banner_now(const fxh_state_t *s, int *age);
/* 너비 w(격자 칸)인 큰 글자의 가운데 자리. 머무는 곳은 [lo, hi)(진행 화면에서는 시간 판의 초시계와 숫자 오른쪽부터 시프봇
 * 열 앞까지: 머무는 동안 남은 시간과 말풍선을 가리지 않는다). fxh_banner_cx는 화면 전체를 머무는 곳으로 본다 */
float fxh_banner_cx_in(int age, int w, int lo, int hi);
float fxh_banner_cx(int age, int w);
/* 큰 글자 s의 왼쪽 끝 left가 머무는 곳의 왼쪽 lo보다 두 칸 넘게 왼쪽이면(나가면서 시간 판 뒤로 들어가기 시작했다. 두 칸은
 * 머무는 동안의 반올림과 글자의 테두리 몫) 앞의 숫자를 뺀 글을
 * 준다: "20콤보!"의 "2"만 가려져 "0콤보!"로 읽히는 장이 없게 숫자는 통째로 사라진다. 아니면 s 그대로 */
const char *fxh_banner_text(const char *s, int left, int lo);
/* 지금 하늘. 바뀌는 중이면 from에 앞의 하늘, fill에 아래부터 바뀐 몫(0~1). 다 바뀌었으면 fill이 1 */
int   fxh_sky_now(const fxh_state_t *s, int *from, float *fill);

/* ---- 진행 화면(ui/play_hd.c)이 부르는 것. 그리는 스레드에서만 ---- */
void fx_hud_reset(void);
void fx_hud_step(const art_play_t *v);       /* 장마다 한 번, 그리기 전에 */
/* 점수를 그린 자리를 알린다: 점수 숫자의 왼쪽 끝 x0, 오른쪽 끝 x1, 위 y(격자 칸). small은 오른쪽 열의 작은 명찰.
 * 그 장에만 쓴다(알리지 않은 자리, 예를 들어 보이지 않는 명찰에는 "+N"을 그리지 않는다) */
void fx_hud_anchor(int slot, int x0, int x1, int y, int small);
int  fx_hud_busy(void);                      /* 알림 자리를 큰 글자가 쓰고 있다(점수 차이 딱지와 콤보 딱지를 쉰다) */
fxh_timer_t fx_hud_timer(void);              /* 지금 장의 시간 판 모양 */
/* 도화선(px_fuse와 같은 x, y, w)에 마지막 10초의 눈금. 도화선이 그 자리까지 타면 사라진다 */
void fx_hud_fuse_mark(px_t *p, int x, int y, int w);
/* 다른 것을 다 그린 뒤 맨 위에: "+N"들과 알림 자리의 큰 글자. 알림 자리는 (x, y)부터 너비 w */
void fx_hud_draw(px_t *p, int x, int y, int w);
/* 초파리 칸(왼쪽 fx, 위 py)을 그린 뒤에: 판 전체의 알림("마지막 10초!"). 칸의 가로 가운데, 줄은 뜰 때 한 번 고른다
 * (ui/fx_pane.h의 fx_pane_notice_pick: 스테이지의 글, 초파리, 초파리 도장을 피한다). 언제나 칸 안쪽이라 위 띠(남은 시간,
 * 가로지르는 큰 글자의 길)와 시프봇 열(말풍선)에 닿지 않는다 */
void fx_hud_notice(px_t *p, int fx, int py);
/* 이 장에 그린 판 전체 알림이 덮은 네모(격자 칸, 윤곽선과 그림자까지). 없으면 0 */
int  fx_hud_notice_box(int *x0, int *y0, int *x1, int *y1);
/* 지금 장의 하늘(fxh_sky_now) */
int  fx_hud_sky(int *from, float *fill);
int  fx_hud_sky_age(void);                   /* 지금 하늘로 바뀐 뒤 지난 틱(바뀌는 걸음을 보지 못했으면 지금 틱) */
/* 가로지르는 큰 글자. [lo, hi)에서 머문다(fxh_banner_cx_in). 그린 글자의 왼쪽 끝(격자 칸)을 돌려준다(없으면 PX_GW).
 * 부르는 쪽이 그 위에 시간 판의 초시계와 숫자, 시프봇 열을 그린다 */
int  fx_hud_banner(px_t *p, int lo, int hi);
/* 큰 글자가 떠 있으면 1과 이 장에 그릴 글자의 왼쪽 끝 x0, 오른쪽 끝 다음 칸 x1(격자 칸). 시간 판의 판 수는 그 아래에서 쉰다 */
int  fx_hud_banner_span(int lo, int hi, int *x0, int *x1);

#endif
