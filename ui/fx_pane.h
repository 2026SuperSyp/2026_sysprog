/* fx_pane.h : 미니게임 진행 화면의 칸 안 손맛 (코어 전용, ui/fx_pane.c)
 *
 * 내 칸(지금 크게 보는 칸)과 초파리 칸에서 사건이 난 순간을 받은 것만으로 알아내고 그 칸 안에 연출을 얹는다.
 * 서버와 통신 규격은 그대로다. 스테이지가 보낸 칸 그림, 칸마다의 점수와 상태, 뇌 값만 본다.
 *
 *   사건      점수가 오름(판정 한 마디가 나온 틱), 점수가 내림, 스테이지가 칸 전체를 나쁜 색으로 번쩍임(맞음), 탈락,
 *             부활, 초파리가 맞은 모습(어두운 겹눈)이 됨. 세기는 1~3단계다
 *   번쩍임    사건이 난 틱에 그 대상(사람 그림, 초파리 그림)을 흰 실루엣으로 한 틱, 2단계 이상은 다음 틱에 흰 외곽선.
 *             대상을 못 찾으면 칸 안쪽 테두리를 한 틱 밝힌다
 *   도장      판정 한 마디를 칸 위쪽에 판 없이 글자로 찍는다. 글자 둘레의 어두운 윤곽선과 아래 그림자로 어떤 바탕에서도
 *             읽힌다. 세기와 좋고 나쁨은 글자색과 장식이 말한다: 좋은 일은 노랑(PERFECT는 노랑에서 주황)에 반짝임을
 *             달고 위로 떠오르며, 나쁜 일은 보라에 방울을 달고 아래로 처진다. 높이는 찍힐 때 정하고 사라질 때까지 둔다.
 *             플래핑 플라이(내 칸의 날개 단 사람)의 맞음에는 찍지 않는다(스테이지가 부딪힌 몸 옆에 "쿵!"을 쓴다)
 *   멈춤      맞은 칸의 그림만 2~5틱 사건 틱의 그림으로 둔다(다른 칸, 위 띠, 게임 진행은 그대로). 그동안 대상만 1~2칸
 *             흔들리며 잦아든다(땅 위는 좌우, 공중은 위아래)
 *   기호      초파리 머리 옆에 "!", 땀방울, 화남 표시, 어지러운 별. 역전, 초파리의 실수, 막판에만 띄운다
 *   알갱이, 의성어, 자국은 ui/fx_parts.h
 *
 * 상태는 하나뿐이다. 그리는 스레드에서만 부른다. 계산만 하는 함수(fxp_*)는 검사(tests/test_fx_pane.c)가 부른다. */
#ifndef SSP_FX_PANE_H
#define SSP_FX_PANE_H

#include "ui/arcade.h"

enum { FXP_ME, FXP_FLY, FXP_SUBJECTS };          /* 연출의 주인: 내 칸(크게 보는 칸)과 초파리 칸 */

/* ---- 사건 판정 ---- */
enum { FXP_NONE, FXP_GAIN, FXP_REVIVE, FXP_LOSS, FXP_HIT, FXP_DOWN };
/* 도장에 찍는 한 마디. 앞의 넷이 좋은 일, 뒤의 셋이 나쁜 일 */
enum { FXP_W_NONE, FXP_W_GOOD, FXP_W_CLOSE, FXP_W_PERFECT, FXP_W_REVIVE, FXP_W_OOPS, FXP_W_OUCH, FXP_W_DOWN, FXP_WORDS };
typedef struct {
    int kind;                    /* FXP_* */
    int tier;                    /* 세기 1~3. 사건이 없으면 0 */
    int good;                    /* 1이면 좋은 일 */
    int word;                    /* FXP_W_* */
} fxp_event_t;
const char *fxp_word_text(int word);

/* 한 틱에 본 것(주인 하나) */
typedef struct {
    int tick;
    int score, rival;            /* 주인의 점수와 상대의 점수(내 칸이면 초파리, 초파리 칸이면 나) */
    int state;                   /* STAGE_*. 초파리와 상태를 모르는 관전은 STAGE_PLAYING */
    int flash;                   /* 스테이지가 칸 전체에 입힌 번쩍임: -1 나쁜 색(C_BAD), 1 좋은 색(C_GOOD, C_GREEN), 0 없음 */
    int hurt;                    /* 초파리: 맞은 모습(어두운 겹눈)이 보인다 */
    int judge;                   /* 내 칸: 이 틱에 새로 나온 판정 한 마디(ui_internal.h의 JUDGE_*). 없으면 0 */
} fxp_obs_t;

/* 주인 하나의 기억 */
typedef struct {
    int have;
    fxp_obs_t last;
    unsigned rise;               /* 최근 틱마다 점수가 올랐는지(맨 아래 비트가 마지막 틱) */
    unsigned fall;               /* 최근 틱마다 점수가 내려갔는지 */
    int judge_tick;              /* 초파리: 마지막으로 판정을 고른 틱 */
    long gain_sum;               /* 초파리: 이번 판 득점의 합과 수(PERFECT를 가린다) */
    int gain_n;
    int hurt_tick;               /* 초파리: 마지막으로 맞은 것으로 친 틱 */
} fxp_track_t;
void fxp_track_reset(fxp_track_t *t);
/* 새 틱마다 부른다. 같은 틱이면 사건 없음. 틱이 되돌아가면 새 판으로 보고 기준만 잡는다 */
fxp_event_t fxp_classify(fxp_track_t *t, int subject, const fxp_obs_t *o);
int fxp_continuous(unsigned rise);           /* 점수가 쉴 새 없이 바뀌는 중이다(최근 10틱 가운데 5틱 이상) */
int fxp_steady(unsigned rise, int gain);     /* 꾸준히 조금씩 오르는 판의 작은 득점이다(최근 32틱에 6번 이상, 이번 득점 2점 이하) */

/* ---- 때 ---- */
#define FXP_SIL_GAP  8           /* 같은 칸의 흰 실루엣 사이 최소 틱(1초에 3번 이하) */
#define FXP_HOLD_GAP 6           /* 멈춤이 풀린 뒤 다음 멈춤까지 최소 틱 */
/* 사건 틱의 그림을 보여 주는 틱 수(1이면 멈추지 않는다). 참가자가 많으면 줄인다(3명 0.925배, 4명 0.862배) */
int  fxp_hold_ticks(int kind, int tier, int n_players);
/* 멈춤 동안 대상의 흔들림. hold는 멈춤 틱 수, age는 사건 뒤 지난 틱. 좋은 일은 흔들지 않는다 */
void fxp_shake(const fxp_event_t *e, int hold, int age, int air, int *dx, int *dy);

/* 도장의 모습. age는 찍은 뒤 지난 틱 */
typedef struct {
    int visible;
    int pop;                     /* 막 찍힌 틱: 크게, 밝게 */
    int dy;                      /* 위아래로 옮긴 칸(좋은 일은 위로 -, 나쁜 일은 아래로 +) */
    int fade;                    /* 사라지는 중: 색을 어둡게(깜빡이지 않는다) */
} fxp_look_t;
int  fxp_stamp_life(int tier, int good);
fxp_look_t fxp_stamp_look(int tier, int good, int age);

/* 도장의 띠: 칸 그림에서 비어 있는 줄을 찾는다. 스테이지가 칸에 쓰는 글(음식 골라 먹기의 "콤보!", 달리기의 "쿵!", 보트의
 * "지금!")과 붙지 않게 한다. 틱마다 칸 그림의 줄마다 글자처럼 바쁜지(가운데 넓이에서 색이 FXP_BUSY_EDGES번 넘게
 * 바뀌는지)를 적어 두고(hist, 줄마다 32틱. 맨 아래 비트가 이번 틱), 띠 후보 가운데 도장이 떠오르고 처지는 줄까지
 * 바쁜 줄이 가장 적은 곳을 고른다. 이번 틱에 바쁘거나 최근 32틱에 FXP_BUSY_TICKS번 넘게 바빴던 줄이 바쁜 줄이다
 * (깜빡이는 글은 잡고 지나가는 물건은 넘긴다. 물건 하나는 색이 FXP_BUSY_EDGES번까지 바뀌지 않는다). 바쁜 줄 하나는
 * 후보 세 칸 뒤로 가는 값이다: 지금까지의 자리(내 칸 38, 초파리 칸 24)에서 너무 멀리 가지 않는다. lo는 그보다
 * 위로 올리지 않는 줄(부활 안내, 마지막 3초의 큰 숫자 밑) */
#define FXP_BUSY_EDGES 8
#define FXP_BUSY_TICKS 4
int  fxp_row_busy(const canvas_t *c, int y);
void fxp_rows_note(uint32_t hist[], const canvas_t *c);    /* hist는 PANE_H줄 */
int  fxp_band_pick(const uint32_t hist[], int subject, int good, int lo);
/* 띠 band의 도장이 쓰는 줄(떠오르거나 처진 자리, 윤곽선, 그림자, 방울까지) */
void fxp_band_rows(int band, int good, int *y0, int *y1);

/* ---- 도장 곁의 콤보 ----
 * 내 칸의 좋은 도장("좋아!", "PERFECT" 등)에는 지금 콤보(2 이상)를 "콤보 xN"으로 붙여 띄운다(눈이 위 띠의 딱지까지 가지 않게).
 * 도장보다 조금 작은 매끈한 윤곽선 글자로, 도장 바로 밑 가운데가 기본이고 밑의 줄이 바쁘면 도장 바로 오른쪽 옆이다(그때
 * 도장은 왼쪽으로 비켜 둘이 함께 칸 가운데에 선다). 도장의 띠를 고를 때 이 줄까지 합쳐 빈 자리를 찾는다(스테이지의 글과
 * 겹치지 않는다).
 * 도장과 같이 뜨고 같이 사라지고 도장을 따라 떠오른다. 숫자는 그 틱의 콤보(위 띠의 딱지와 같은 값)이고 오른 틱에는 한 칸
 * 튄다. 콤보가 2 밑으로 내려가면(끊김) 바로 거둔다. 초파리 칸의 도장에는 붙이지 않는다 */
#define FXP_COMBO_SIZE 8.0f      /* 매끈한 글자의 크기(격자 칸). 도장의 픽셀 글자(11칸)보다 조금 작다 */
#define FXP_COMBO_H    11        /* 콤보 줄이 쓰는 줄 수(윤곽선, 그림자, 튀는 한 칸까지) */
#define FXP_COMBO_GAP  5         /* 옆에 둘 때 도장 글자와의 사이(반짝임 몫 포함) */
enum { FXP_COMBO_OFF, FXP_COMBO_BELOW, FXP_COMBO_SIDE };
/* place에 둔 콤보 줄까지 넣은 줄(밑이면 도장의 줄 밑으로 FXP_COMBO_H줄 더, 옆이나 없으면 도장의 줄 그대로) */
void fxp_band_rows_combo(int band, int good, int place, int *y0, int *y1);
/* 내 칸의 도장과 콤보 줄의 자리를 함께 고른다. 후보와 값은 fxp_band_pick과 같다(옆은 두 칸 뒤로 가는 값. 콤보 줄은 둘레를
 * 두 줄 더 넓게 본다). side_ok가 0이면(도장이 넓어 옆에 나란히 들어가지 않는다) 옆은 보지 않는다. 나쁜 일이면 place는
 * FXP_COMBO_OFF이고 띠는 fxp_band_pick 그대로다 */
int  fxp_band_pick_combo(const uint32_t hist[], int good, int lo, int side_ok, int *place);
int  fxp_combo_side_ok(int tw, int cw);   /* 너비 tw의 도장과 너비 cw의 콤보 줄이 칸 안에 나란히 들어가나(반짝임까지) */
int  fxp_stamp_left(int tw, int cw, int place);           /* 도장 글자(윤곽선까지)의 왼쪽(칸 기준) */
/* 콤보 줄의 왼쪽 위(칸 기준). tx0, sy, tw는 도장 글자의 왼쪽, 위, 너비 */
void fxp_combo_xy(int tx0, int sy, int tw, int cw, int place, int *x, int *y);

/* ---- 판 전체의 알림을 초파리 칸에 ----
 * "마지막 10초!"처럼 모두에게 같은 알림은 화면의 가운데쯤인 초파리 칸 위에 띄운다(ui/fx_hud.c가 그린다). 줄은 뜰 때 한 번
 * 고른다: 후보(FXP_NOTICE_Y부터) 가운데 스테이지의 글이 있는 바쁜 줄과 ban(초파리와 그 머리 위 기호, 떠 있는 초파리 도장)을
 * 피한 첫 자리. h는 글의 높이(커지는 첫 틱까지). 언제나 칸 안의 줄을 준다 */
#define FXP_NOTICE_Y 34
int  fxp_notice_pick(const uint32_t hist[], int h, const int ban[][2], int nb);
int  fx_pane_notice_pick(int h);          /* 지금 초파리 칸으로 고른다 */
/* 이 장에 알림이 쓴 줄(초파리 칸 기준). 그 동안 새로 찍히는 초파리 도장은 이 줄을 피하고, 떠 있는 초파리 도장은 쉰다 */
void fx_pane_notice_rows(int y0, int y1);

/* 주인 하나의 연출 차례: 사건을 받아 실루엣, 멈춤, 도장을 언제 할지 정한다 */
typedef struct {
    fxp_event_t ev;
    int start;                   /* 지금 연출의 사건 틱 */
    int hold;                    /* 사건 틱의 그림을 보여 주는 틱 수 */
    int sil;                     /* 이 사건에 흰 실루엣을 쓴다 */
    int last_sil, hold_end;      /* 마지막 실루엣의 틱, 마지막 멈춤이 풀리는 틱 */
    int active;
} fxp_dir_t;
void fxp_dir_reset(fxp_dir_t *d);
/* 사건을 받는다. 받아들였으면 1. 같은 칸의 연출이 진행 중이면 세기가 같거나 높을 때만 바꾼다 */
int  fxp_direct(fxp_dir_t *d, int tick, const fxp_event_t *e, int n_players);
int  fxp_frozen(const fxp_dir_t *d, int tick);    /* 이 틱에 칸 그림을 사건 틱의 것으로 둔다 */

/* ---- 초파리의 기호 ---- */
enum { FXP_SYM_NONE, FXP_SYM_BANG, FXP_SYM_SWEAT, FXP_SYM_ANGER, FXP_SYM_STARS };
#define FXP_SYM_LIFE 20          /* 기호를 띄워 두는 틱 */
#define FXP_SYM_GAP  30          /* 기호 사이 최소 틱 */
typedef struct {
    int tick, ticks_left;
    int me, fly;                 /* 내 점수와 초파리 점수 */
    int flip;                    /* hud->flip: 1 내가 앞질렀다, -1 따라잡혔다, 0 아님 */
    int fly_hurt;                /* 이 틱에 초파리가 맞았다(사건 판정의 초파리 FXP_HIT) */
} fxp_sym_in_t;
typedef struct { int have, tick, sym, start, last_hurt, prev_flip, prev_left; } fxp_sym_t;
void fxp_sym_reset(fxp_sym_t *s);
/* 새 틱마다 부른다. 이 틱에 새로 띄울 기호(없으면 FXP_SYM_NONE) */
int  fxp_symbol(fxp_sym_t *s, const fxp_sym_in_t *in);

/* ---- 칸 그림 읽기 ---- */
/* 스테이지의 칸 번쩍임(ui/fx.c의 fx_flash: 한 칸 건너 한 칸을 한 색으로 덮는다)을 찾는다. 있으면 1과 그 색, 덮인 칸의
 * 짝수/홀수(x + y의 나머지) */
int  fxp_flash_find(const canvas_t *c, color_t *col, int *parity);
/* 덮인 칸을 되돌린다(멈춤 동안 스테이지의 번쩍임을 늘이지 않는다). prev(앞 틱의 그림, 없으면 NULL)에서 둘레가 그대로인
 * 칸은 그 색으로, 아니면 이웃 칸에 많은 색으로 */
void fxp_deflash(canvas_t *c, color_t col, int parity, const canvas_t *prev);

/* 칸 안의 대상(사람 또는 초파리 그림). 그림 한 장과 그 자리다 */
typedef struct {
    int found;
    int x, y, w, h;              /* 그림의 왼쪽 위와 크기(칸 기준) */
    const color_t *px;           /* 그림 한 장의 픽셀(w x h, 빈 곳은 C_NONE) */
    int air;                     /* 공중이다(날개 단 사람, 뛰어오르는 초파리): 위아래로 흔든다 */
    int hurt;                    /* 초파리: 맞은 모습 */
    int eat;                     /* 초파리: 먹는 모습 */
} fxp_target_t;
/* skip은 스테이지의 번쩍임이 덮은 짝(fxp_flash_find의 parity). 그 칸은 맞춰 보지 않는다. 번쩍임이 없으면 -1 */
int  fxp_find_person(const canvas_t *c, int skip, fxp_target_t *t);
int  fxp_find_fly(const canvas_t *c, int skip, fxp_target_t *t);

/* ---- 진행 화면에서 부르는 것(ui/play_hd.c) ---- */
/* 한 장에 한 번, 다른 것을 그리기 전에. me는 크게 보는 칸의 번호, n은 칸 수 */
void fx_pane_step(const hud_t *h, const canvas_t *mine, int me, int n, const canvas_t *fly);
void fx_pane_reset(void);
/* 이 칸에 지금 보일 그림(멈춤 중이면 사건 틱의 그림) */
const canvas_t *fx_pane_canvas(int subject, const canvas_t *live);
/* 칸 그림을 (x, y)에 놓는다: 멈춤, 대상의 흔들림, 흰 실루엣, 자국 */
void fx_pane_draw(px_t *p, int subject, int x, int y, const canvas_t *live);
/* 맨 위에: 도장, 알갱이, 의성어, 초파리의 기호. mx, fx는 내 칸과 초파리 칸의 왼쪽, py는 두 칸의 위 */
void fx_pane_overlay(px_t *p, const hud_t *h, int mx, int fx, int py);
/* 그 칸에 지금 떠 있는 도장 글자의 위(칸 기준, 떠오르거나 처진 칸까지 넣은 것). 도장이 없으면 -1 */
int  fx_pane_stamp_y(int subject);
/* 내 칸의 도장 곁에 지금 콤보 줄이 보이면 1과 그 왼쪽 위(칸 기준, 튀는 칸까지 넣은 것)와 숫자 */
int  fx_pane_combo_at(int *x, int *y, int *n);

#endif
