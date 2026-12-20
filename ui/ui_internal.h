/* ui_internal.h : 화면 라이브러리의 안쪽 약속
 *
 * 코어만 쓴다. 스테이지와 화면 코드는 include/ui.h만 본다. */
#ifndef SSP_UI_INTERNAL_H
#define SSP_UI_INTERNAL_H

#include <stddef.h>
#include <stdint.h>
#include "ui.h"

/* 안내의 자판 그림이 빛나게 할 키(keycap.c). 비트마다 키 하나: A~Z 0~25, 0~9 26~35, 스페이스 36, 마우스 37, TAB 38 */
typedef struct { uint64_t down, tried; } keycap_press_t;     /* down: 지금 눌려 있다, tried: 이 화면에서 눌러 봤다 */

/* ---- 캔버스 (canvas.c) ---- */
struct canvas {
    int w, h;
    color_t *px;                 /* w * h개. px[y * w + x] */
};
canvas_t *canvas_new(int w, int h);
void canvas_free(canvas_t *c);
void canvas_blit(canvas_t *dst, int dx, int dy, const canvas_t *src);        /* C_NONE인 픽셀은 건너뛴다 */
void canvas_blit_half(canvas_t *dst, int dx, int dy, const canvas_t *src);   /* 가로세로 절반으로 줄여서 놓는다 */
void canvas_blit_scaled(canvas_t *dst, int dx, int dy, const canvas_t *src, int scale);   /* 가로세로 scale배로 키워서 놓는다. C_NONE은 건너뛴다 */

/* ---- 색 (palette.c) ---- */
/* 코어의 그림에만 쓰는 색. 스테이지가 쓰는 색(ui.h) 뒤에 이어 붙인다. */
#define CX_TAN    ((color_t)24)   /* 밝은 황토 */
#define CX_CLAY   ((color_t)25)   /* 황토 */
#define CX_MAROON ((color_t)26)   /* 어두운 빨강 */
#define CX_TEAL   ((color_t)27)   /* 어두운 청록 */
#define CX_SLATE  ((color_t)28)   /* 어두운 남회색 */
/* 보스전의 3D 화면에 쓰는 단계 색. 0이 가장 밝고(가깝고) 번호가 클수록 어둡다(멀다) */
#define CX_SHADES 7
#define CX_WALL0  ((color_t)29)   /* 바깥 벽: 29..35 */
#define CX_PILL0  ((color_t)36)   /* 기둥: 36..42 */
#define CX_FLOORS 5
#define CX_FLOOR0 ((color_t)43)   /* 바닥: 43..47. 0이 발밑이다 */
#define CX_CEILS  4
#define CX_CEIL0  ((color_t)48)   /* 천장: 48..51. 0이 머리 위다 */
void ui_palette_rgb(color_t c, uint8_t rgb[3]);

/* ---- 글자 (font.c, utf8.c) ---- */
#define UI_KFONT_LATIN_DY 3      /* 한글이 섞인 글자열에서 영문과 숫자를 이만큼 내려 그린다(ui_text) */
int    ui_text_h(const char *s);                             /* 한 줄의 높이. 한글이 섞였으면 12, 아니면 8 */
/* 받아 두기. 화면을 픽셀 그림으로 보낼 때(ui/hd.h) 글자와 몇 가지 그림은 캔버스에 그린 것을 키우지 않고 실제
 * 해상도로 다시 그린다(ui/hd_art.c). begin과 end 사이에 target 캔버스에 ui_text로 그리는 글자는 캔버스에 그려지지
 * 않고 목록에 쌓인다. 말풍선의 상자도 그린 쪽이 ui_capture_note로 알려 두고 캔버스에는 그리지 않는다.
 * 그림(.spr) 가운데 진행자 시프봇도 알려 두고 캔버스에는 그리지 않는다(같은 그림을 매끈하게 키워 그린다).
 * 다른 그림은 받아 두지 않는다(캔버스에 그대로 그린다).
 * end는 쌓인 개수를 돌려주고 목록을 items에 준다(다음 begin까지 유효하다).
 * 목록에는 그린 순서대로 쌓인다. 목록이 차면 그 뒤의 것은 그냥 캔버스에 그려진다. */
enum { UI_HD_TEXT = 0,           /* 글자: s를 (x, y)에 col로 */
       UI_HD_BUBBLE,             /* 말풍선 상자: (x, y)에 w x h. 꼬리의 자리가 a(없으면 -1) */
       UI_HD_SPRITE };           /* 그림: 이름이 s인 그림(w x h)의 a번째 장을 (x, y)에 */
typedef struct { uint8_t kind; color_t col; int16_t x, y, w, h, a; char s[128]; } ui_text_item_t;
void   ui_text_capture_begin(const canvas_t *target);
int    ui_text_capture_end(const ui_text_item_t **items);
/* c가 받아 두는 캔버스이면 목록에 올리고 1을 돌려준다(그러면 부른 쪽은 캔버스에 그리지 않는다). 아니면 0 */
int    ui_capture_note(const canvas_t *c, int kind, int x, int y, int w, int h, int a, const char *s);
/* 그림 한 장의 픽셀(w x h개의 색 번호, 빈 곳은 C_NONE). 없는 그림이면 NULL */
const color_t *ui_sprite_pixels(sprite_id_t id, int frame, int *w, int *h);
int    ui_beat_read(const canvas_t *c);                  /* ui_beat_mark로 적은 값. 적힌 것이 아니면 0 */
int    utf8_next(const char **s);                            /* 글자 하나를 읽고 다음으로 넘어간다. 끝이면 0 */
size_t utf8_copy(char *dst, size_t cap, const char *src);    /* 넘치면 글자 경계에서 잘라 담는다 */

/* ---- 그림 (sprite.c) ---- */
void ui_set_stage_dir(const char *dir);      /* 예: "stages/example". NULL이면 스테이지 그림을 찾지 않는다 */

/* ---- 이펙트 (fx.c) ---- */
void fx_reset(void);
void fx_apply(int pane, canvas_t *c);        /* 그 칸에 걸린 이펙트를 그림 위에 입힌다 */
void fx_tick(void);                          /* 남은 시간을 한 틱 줄인다 */
int  fx_call_count(void);                    /* 지금까지 fx_*가 불린 횟수 */
void fx_set_in_draw(int on);                 /* 켜져 있는 동안 fx_*가 불리면 경고를 남긴다 */

/* ---- 키보드 치는 초파리 (flycam.c) ---- */
#define WATCH_FLY (-2)
/* (x, y)부터 47x54 크기로 그린다. rate는 뇌의 집단별 반응이고 없으면 NULL이다.
 * screen은 초파리 앞의 모니터에 띄울 그림(초파리 칸)이고 없으면 NULL이다. */
void flycam_draw(canvas_t *c, int x, int y, const float *rate, int frame, const canvas_t *screen);

/* ---- 콤보와 손맛 (juice.c) ---- */
/* 미니게임 화면에서 내 칸의 점수가 오르고 내리는 것을 보고 콤보와 효과의 때를 정한다. 규칙은 core/combo.h에 있다.
 * 그리는 쪽(core/client.c, core/host_local.c)이 새 틱마다 juice_step을 한 번 부르고, juice_view로 받은 것을
 * hud_t의 juice에 넣는다. 같은 틱을 다시 주면 아무것도 하지 않고, 틱이 되돌아가면 새 판으로 보고 처음부터 센다.
 * 상태는 하나뿐이다. 한 스레드(그리는 스레드)에서만 부른다. */
#define JUICE_NEVER (1 << 20)    /* 아직 없었던 사건까지 지난 틱 */
typedef struct {
    int on;                      /* 0이면 아무것도 그리지 않는다(아직 프레임을 받지 않았다) */
    int tick;                    /* 마지막으로 본 틱. 반짝임과 불꽃의 자리를 여기서 정한다 */
    int combo;                   /* 지금 콤보. 2 이상이면 글자를 띄운다 */
    int window;                  /* 콤보가 끊기기까지 남은 틱 */
    int fever;                   /* 피버 중이다 */
    int fever_age;               /* 피버가 시작된 뒤 지난 틱 */
    int gain_age, gain;          /* 콤보 숫자가 마지막으로 오른 뒤 지난 틱과 그때 오른 점수 */
    int loss_age;                /* 마지막 실점 뒤 지난 틱 */
    int break_age, broken;       /* 콤보가 실점으로 끊긴 뒤 지난 틱과 끊긴 숫자 */
    int fly_age;                 /* 초파리가 마지막으로 득점한(테두리를 깜빡인) 뒤 지난 틱 */
    int judge, judge_age;        /* 마지막 판정 한 마디(JUDGE_*, 없으면 0)와 그 뒤 지난 틱 */
} juice_view_t;
enum { JUDGE_NONE, JUDGE_PERFECT, JUDGE_GOOD, JUDGE_CLOSE };       /* PERFECT, 좋아!, 아슬! */
void juice_reset(void);
/* tick의 내 점수, 초파리 점수(반올림한 정수)와 내 상태(STAGE_*) */
void juice_step(int tick, int my_score, int fly_score, int state);
juice_view_t juice_view(void);

/* ---- 합성 (compose.c) ---- */
struct brain_map;                /* brain/brain_host.h */
typedef struct {
    const char *title;           /* 위 띠: 게임 이름 */
    int ticks_left;              /* 위 띠: 남은 틱 */
    int round;                   /* 위 띠: 라운드 (1부터) */
    int my_score;                /* 아래 띠 */
    int fly_score;               /* 아래 띠 */
    int lives;                   /* 아래 띠: 남은 기회. 0이면 "부활전", 음수이면 쓰지 않는다(관전) */
    const char *controls;        /* 위 띠: 조작 키 한 줄. 있으면 게임 이름 자리에 판 내내 보여 준다. 없으면 NULL */
    const keycap_press_t *keys;  /* 있으면 위 띠의 조작 키를 낮은 자판 그림으로 그리고, 지금 누른 키를 눌린 모양으로 보인다 */
    int watch;                   /* 오른쪽 위에 보여 줄 다른 참가자. 없으면 -1, 키보드 치는 초파리는 WATCH_FLY */
    const float *brain_stim;     /* 오른쪽 아래 뇌 표시: 집단별 자극(BRAIN_GROUP_COUNT개). 없으면 NULL */
    const float *brain_rate;     /* 오른쪽 아래 뇌 표시: 집단별 반응 */
    const struct brain_map *brain_map;   /* 진짜 뇌일 때의 뇌 지도. 없으면 NULL이고 그때는 점 격자 그림을 쓴다 */
    const char *verb;            /* 할 일 한 마디(예: "피해!"). 없으면 NULL */
    int verb_big;                /* 1이면 내 칸 가운데에 할 일을 크게 띄운다(게임이 시작하고 1초) */
    int hint;                    /* 0보다 크면 가만히 있는 사람에게 내 칸 위쪽에 할 일과 조작 키를 작게 띄운다.
                                    값은 띄운 뒤 지난 틱 수 + 1이다(깜빡임에 쓴다) */
    int n_ticks;                 /* 위 띠의 심지: 판 전체의 틱 수. 0이면 심지를 그리지 않는다 */
    int flip;                    /* 방금 초파리와 앞뒤가 바뀌었다: 1이면 내가 앞질렀고(역전), -1이면 따라잡혔다. 아니면 0 */
    const char *fly_say;         /* 뇌 표시 위에 띄울 초파리의 한 마디(예: "도망!"). 없으면 NULL */
    int out;                     /* 내가 뛰는 중이 아니다: 0이면 뛰는 중, 1이면 더 할 일이 없다, 2이면 탈락했고 R로 되살아날 수
                                    있다(stage.h의 STAGE_*와 같은 값). 내 칸 아래쪽에 할 수 있는 일을 알린다 */
    int skip;                    /* 내가 "넘기기"(스페이스)를 이미 눌렀다. 다른 참가자를 기다리는 중이다 */
    int fast;                    /* 남은 시간을 빨리 감는 중이다 */
    int auto_secs;               /* 0보다 크면 이 초 뒤에 저절로 빨리 감기 시작한다(모두 탈락했고 아무도 되살아나지 않을 때) */
    juice_view_t juice;          /* 콤보와 손맛 효과(juice_view). on이 0이면 그리지 않는다 */
    /* 픽셀 그림(ui/play_hd.c)에서만 쓴다. 글자 칸 화면은 보지 않는다 */
    const char *host_say;        /* 진행자 시프봇의 말풍선에 점수 차이 대신 쓸 말(카운트다운의 "둘!", GO의 "시작!"). 없으면 NULL */
    int host_hide;               /* 1이면 진행자 시프봇과 말풍선, 그 열의 이름표를 그리지 않는다(카운트다운에서 시프봇이 뛰어오는 동안) */
    int time_hidden;             /* 1이면 남은 시간을 "--"로 쓰고 도화선은 가득(카운트다운: 이번 판의 길이를 아직 모른다) */
    int late_bonus;              /* 1이면 마지막 10초에 늘어난 점수가 1.2배다(core/late.h). 마지막 10초의 시간 판에 "x1.2"를 쓴다.
                                    점수가 판 끝에 정해지는 스테이지(INFO_SCORE_AT_END)는 0 */
    int overtime;                /* 1이면 연장전의 진행이다(core/late.h). 픽셀 그림은 바탕을 한 단계 어둡게 하고 두 점수를 위 띠에
                                    크게 쓴다(ui/play_hd.c) */
    int gold;                    /* 골든 타임(core/late.h, 화면 머리의 FRAME_PAD_GOLD*): 0 아님, 1 곧(1초 전, "?"),
                                    2 점수가 두 배인 3초(칸의 틀이 금빛, "골든 타임!"). 픽셀 그림만 본다 */
} hud_t;
/* 전체 화면에 위 띠, 초파리 칸, 내 칸, 다른 참가자 한 명(절반 크기), 뇌 표시, 아래 띠를 놓는다.
 * panes[i]는 참가자 i의 칸이고 me는 가운데에 크게 놓을 참가자다. */
void compose_stage_frame(canvas_t *full, const canvas_t *fly, canvas_t *const panes[],
                         int n_players, int me, const hud_t *hud);
/* 전체 화면의 좌표가 me의 칸 안이면 1을 돌려주고 칸 기준 좌표를 채운다. */
int  compose_my_pane_xy(int screen_x, int screen_y, int *pane_x, int *pane_y);
/* 거꾸로: 내 칸 기준 좌표를 전체 화면의 좌표로 바꾼다. 칸 밖이면 0. 서버는 마우스를 전체 화면 좌표로 받아
 * compose_my_pane_xy로 칸 좌표를 얻으므로, 다른 배치로 그린 화면(ui/play_hd.c)은 이것으로 바꿔 보낸다 */
int  compose_pane_to_screen(int pane_x, int pane_y, int *screen_x, int *screen_y);
/* 초파리 뇌 표시 하나를 (x, y)부터 BRAIN_PANEL_W x BRAIN_PANEL_H 크기로 그린다(테두리는 그 바깥 한 픽셀).
 * 미니게임 화면의 오른쪽 아래에 놓는 것과 같은 그림이고, 보스전 화면도 이것을 쓴다.
 * map이 있으면 진짜 뇌의 지도를, 없으면 점 격자 그림을 그린다. stim, rate는 없으면 NULL이다. */
#define BRAIN_PANEL_W (PANE_W / 2)
#define BRAIN_PANEL_H (PANE_H / 2)
void compose_brain_panel(canvas_t *c, int x, int y, const float *stim, const float *rate,
                         const struct brain_map *map, int frame);
/* 그 뇌 표시의 바탕과 테두리, 아래쪽의 반응 막대 다섯(L E B F R)만. 위쪽 BRAIN_PANEL_GRAPH_H줄은 비워 둔다
 * (보스전 화면이 그 자리에 입체 뇌를 그린다, ui/brain3d.h) */
#define BRAIN_PANEL_GRAPH_H 26
void compose_brain_frame(canvas_t *c, int x, int y, const float *rate);
/* 글자열을 scale배로 키워 (x, y)에 놓는다. 둘레에 검은 테두리를 둘러 그림 위에서도 읽힌다. 작은 캔버스에 그려 키우므로
 * 픽셀 그림으로 보낼 때도 받아 두지 않고 키운 그대로 나온다. 차지하는 크기는 compose_big_w, compose_big_h로 얻는다 */
void compose_big_text(canvas_t *c, int x, int y, const char *s, color_t col, int scale);
int  compose_big_w(const char *s, int scale);
int  compose_big_h(const char *s, int scale);
/* 할 일 한 마디를 두 배로 키워 가로 가운데가 cx, 위가 y인 곳에 놓는다. 너비가 max_w를 넘으면 빈칸에서 두 줄로 나눈다.
 * 차지한 높이를 돌려준다. s가 없거나 비었으면 아무것도 그리지 않고 0 */
/* 글자열 s를 너비 max_w(픽셀) 안에 들 때까지 뒤에서부터 글자 단위로 줄인다(한글이 반쪽으로 잘리지 않는다). 끝의 빈칸도 뺀다 */
void compose_fit(char *s, int max_w);
/* 진행 화면 위 띠 오른쪽의 남은 시간이 가장 넓을 때("R9  TIME 99")의 왼쪽 끝. 위 띠에 덧그리는 것은 이 앞에서 멈춘다 */
int  compose_top_free_x(void);
int  compose_shout(canvas_t *c, int cx, int y, int max_w, const char *s, color_t col);

/* ---- 키보드 자판 그림 (keycap.c) ---- */
/* 규칙 설명과 보스전 안내에서 키를 자판 모양으로 그린다. 그 화면에서 지금 누른 키는 눌린 모양(노랑)으로, 한 번이라도
 * 눌러 본 키는 초록으로 칠해 미리 손에 익히게 한다. 키마다 비트 하나다: A~Z 0~25, 0~9 26~35, 그리고 아래 셋 */
#define KEY_BIT_SPACE 36
#define KEY_BIT_CLICK 37             /* 마우스 왼쪽 버튼 */
#define KEY_BIT_TAB   38
#define KEYCAP_H      17             /* 자판 한 줄의 높이(옆면 포함). 영문 자판은 이 안에서 아래에 맞춘다 */
/* keycap_press_t는 이 파일 위쪽(합성의 hud_t도 쓴다) */
int keycap_bit(const char *label);   /* 자판 글자("A", "7", "SPACE", "스페이스", "클릭", "마우스", "TAB")의 비트. 모르면 -1 */
int keycap_code_bit(int code);       /* 입력 코드(글자, ' ', '\t')의 비트. 모르면 -1 */
int ui_keycap_w(const char *label);
/* (x, y)에 자판 하나를 그리고 너비를 돌려준다. press가 NULL이면 늘 눌리지 않은 모양이다 */
int ui_keycap(canvas_t *c, int x, int y, const char *label, const keycap_press_t *press);
/* 낮은 자판(높이 KEYCAP_MINI_H, 영문 글자만). 게임 화면의 위 띠에 놓는다. 눌린 동안 노랗게 내려앉는다 */
#define KEYCAP_MINI_H 11
int ui_keycap_mini_w(const char *label);
int ui_keycap_mini(canvas_t *c, int x, int y, const char *label, const keycap_press_t *press);
/* 조작 글("A D 젓기 W 물튀김", "스페이스 또는 W")을 묶음(키 몇 개와 하는 일)으로 나눈다. 묶음 수를 돌려준다.
 * 하는 일이 없는 묶음은 키를 보고 채우고(A D는 "좌우 이동", W A S D는 "이동"), 그 밖에는 verb에서 느낌표를 뗀 것 */
#define KEYCAP_GROUPS     4
#define KEYCAP_GROUP_KEYS 5
typedef struct { int n; char key[KEYCAP_GROUP_KEYS][16]; char what[40]; } keycap_group_t;
int keycap_parse(const char *controls, const char *verb, keycap_group_t g[KEYCAP_GROUPS]);

/* ---- 표시 (present.c) ---- */
typedef struct present_state present_state_t;
present_state_t *present_new(void);
void present_free(present_state_t *st);
void present_invalidate(present_state_t *st);    /* 다음 번에 전부 다시 그리게 한다 */
#define PRESENT_MAX_SCALE 6      /* 화면을 키우는 배율의 한도. 배율 N의 화면은 240N x 134N 픽셀, 터미널 240N칸 67N줄이다 */
/* 전체 화면을 터미널에 보낼 글자열로 바꾼다. 지난번과 달라진 칸만 담는다.
 * full은 240x134이거나 그것을 배율 N으로 키운 크기다. 터미널이 그보다 작으면(배율 1이면 240x67칸)
 * 0을 돌려준다. 돌려주는 값은 out에 쓴 바이트 수다. */
size_t present_encode(present_state_t *st, const canvas_t *full, int cols, int rows,
                      char *out, size_t cap);
/* 터미널 글자 칸(0부터)을 전체 화면(240x134) 픽셀로 바꾼다. 화면은 터미널 가운데에 놓인다.
 * 화면 밖이면 0을 돌려준다. 글자 한 칸은 가로 1픽셀, 세로 2픽셀이고 위쪽 픽셀을 준다. */
int  present_cell_to_screen(int cols, int rows, int cell_x, int cell_y, int *sx, int *sy);
/* 배율 scale로 키운 화면을 그리고 있을 때 쓴다. 돌려주는 좌표는 키우기 전(240x134)의 픽셀이다. */
int  present_cell_to_screen_scaled(int cols, int rows, int scale, int cell_x, int cell_y, int *sx, int *sy);

/* ---- 터미널 (term.c) ---- */
int  term_enter(void);           /* 원시 입력, 대체 화면, 커서 숨김, 마우스 보고를 켠다. 0이면 성공 */
void term_leave(void);           /* 전부 되돌린다. 여러 번 불러도 된다 */
int  term_size(int *cols, int *rows);   /* 터미널의 칸 수. 크기가 바뀌었을 때(SIGWINCH)만 커널에 다시 묻는다. 터미널이 아니면 -1 */
int  term_size_asked(void);             /* 커널에 물은 횟수(검사용) */
/* 터미널이 할 수 있는 것. term_enter가 터미널에 물어서 채운다(답이 없으면 sixel은 0이고 칸은 10x20으로 둔다) */
typedef struct {
    int sixel;                   /* Sixel 그림을 받는다 */
    int cell_w, cell_h;          /* 그림을 놓을 때 글자 한 칸으로 치는 픽셀 수 */
} term_caps_t;
const term_caps_t *term_caps(void);

/* ---- 입력 해석 (input.c) ---- */
/* IN_KEY_UP: 누르고 있던 키를 뗐다. 터미널이 누름과 뗌을 따로 알려 줄 때만 온다(IN_F_HELD).
 * IN_BLUR: 창이 뒤로 갔다(이 뒤로는 뗀 것을 받지 못한다). 3은 프로토콜의 INPUT_LOOK이 쓴다 */
enum { IN_KEY = 1, IN_POINTER = 2, IN_KEY_UP = 4, IN_BLUR = 5 };
enum { IN_F_PRESSED = 1,         /* 포인터: 왼쪽 버튼이 눌려 있다 */
       IN_F_SHIFT = 2,           /* 키: Shift와 함께 눌렀다(대문자, Shift+방향키). 보스전에서 그 걸음을 살금살금 걷는 데 쓴다 */
       IN_F_CLICK = 4,           /* 포인터: 왼쪽 버튼을 방금 눌렀다(누른 채 움직이는 동안에는 없다) */
       IN_F_WHEEL_UP = 8,        /* 포인터: 휠을 위로 굴렸다. 버튼이 눌린 것으로 치지 않는다 */
       IN_F_WHEEL_DOWN = 16,
       IN_F_RCLICK = 32,         /* 포인터: 오른쪽 버튼을 방금 눌렀다 */
       IN_F_REPEAT = 64,         /* 키: 누르고 있어서 되풀이된 것이다(IN_F_HELD일 때만 가려낸다) */
       IN_F_HELD = 128 };        /* 키: 터미널이 누름과 뗌을 따로 알려 준다. 이 키를 떼면 IN_KEY_UP이 온다 */
enum { IN_K_UP = 0x101, IN_K_DOWN, IN_K_RIGHT, IN_K_LEFT };   /* 그 밖의 키는 글자 코드 그대로 */
typedef struct {
    uint8_t  kind;               /* IN_KEY 또는 IN_POINTER */
    uint8_t  flags;
    uint16_t code;               /* IN_KEY: 글자 코드 또는 IN_K_* */
    int16_t  x, y;               /* IN_POINTER: 터미널 글자 칸(0부터). 화면 픽셀로는 present_cell_to_screen으로 바꾼다 */
} in_event_t;
/* buf에서 사건 하나를 꺼낸다. 1: 꺼냈다(used에 쓴 바이트 수), 0: 바이트가 더 필요하다.
 * 모르는 바이트는 사건 없이 건너뛴다(used만 늘고 kind는 0). */
int  input_parse(const uint8_t *buf, size_t n, in_event_t *ev, size_t *used);
int  input_stage_key(const in_event_t *ev);      /* SK_* 또는 SK_NONE */
/* ESC 키. 보통의 터미널에서 ESC 키는 0x1b 한 바이트로 오는데, 방향키나 마우스 보고 같은 제어 문자열도 0x1b로 시작한다.
 * 그래서 input_parse는 0x1b 하나만 와서는 키를 내지 않고 뒤를 기다린다. 버퍼에 남은 것이 0x1b 한 바이트뿐이고 그것을
 * 처음 본 뒤 IN_ESC_MS가 지나도록 뒤따르는 바이트가 없으면 ESC 키로 친다(1을 돌려준다. 부르는 쪽이 그 바이트를 먹고
 * 0x1b 키 사건으로 쓴다). 터미널은 제어 문자열을 한 번에 쓰므로 쪼개져 와도 뒤따르는 바이트는 곧 온다.
 * Windows Terminal의 키 모드(win32-input-mode)에서는 ESC 키가 사건으로 따로 오므로 이것이 필요 없다 */
#define IN_ESC_MS 40
typedef struct { int64_t at; } in_esc_t;        /* 혼자 남은 0x1b를 처음 본 때(ms). 없으면 0 */
int  input_esc_alone(in_esc_t *e, const uint8_t *buf, size_t len, int64_t now_ms);

#endif
