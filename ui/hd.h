/* hd.h : 실제 픽셀로 그리는 화면 (코어 전용)
 *
 * 캔버스(canvas_t)는 색 번호 격자이고 터미널의 글자 칸으로 보낸다(present.c). 그 방식은 한 칸에 색을 둘밖에 못 써서
 * 부드러운 명암이나 무늬를 넣으면 내보내는 양이 감당이 안 된다. 터미널이 Sixel 그림을 받아 주면(term_caps) 화면을
 * 색이 자유로운 픽셀 그림(image_t)으로 만들어 통째로 보낸다(sixel.c). 여기에는 그 그림에 그리는 함수들이 있다.
 *
 *   - 도형은 가장자리를 픽셀이 덮이는 만큼만 칠해서 계단이 보이지 않는다(좌표는 소수여도 된다).
 *   - 글자는 윤곽선 글꼴(ui/assets/font_outline.fnt, 형식은 ui/hd.c)을 원하는 크기로 채워 그린다. 어떤 크기에서도
 *     또렷하다. 글자가 차지하는 칸의 비율은 12x12 글꼴과 같다. 한 칸의 크기(cell)가 12배율이면 ui_text와 같은 자리에 놓인다.
 *   - hd_upscale은 240x134 캔버스(지금까지의 화면)를 그대로 키워 놓는다(섞거나 깎지 않는다).
 * 그림은 화면의 실제 해상도까지 커진다(240x134의 HD_MAX_SCALE배). 그래서 줄 단위로 나눌 수 있는 일은 여러 스레드에
 * 나눠 준다(par_for, par.c). */
#ifndef SSP_HD_H
#define SSP_HD_H

#include <stddef.h>
#include <stdint.h>
#include "ui/ui_internal.h"
#include "ui/pods_setup.h"           /* pods_view_t (art_pods) */
#include "ui/prefs.h"                /* prefs_view_t (art_prefs) */
#include "ui/room.h"                 /* room_view_t (art_room) */
#include "screen.h"                  /* round_result_t (art_result) */

#define HD_MAX_SCALE 10          /* 그림의 배율(240x134의 몇 배)의 한도: 2400x1340 */

typedef struct image { int w, h; uint8_t *px; } image_t;    /* px는 w * h * 3바이트(R, G, B). px[(y * w + x) * 3] */
typedef struct { uint8_t r, g, b; } rgb_t;

image_t *image_new(int w, int h);
void     image_free(image_t *im);

rgb_t hd_color(color_t c);                              /* 색 번호의 색 */
rgb_t hd_mix(rgb_t a, rgb_t b, float t);                /* t가 0이면 a, 1이면 b */
static inline rgb_t hd_rgb(int r, int g, int b) { return (rgb_t){ (uint8_t)r, (uint8_t)g, (uint8_t)b }; }

/* 도형. a는 덮는 정도(0~1)다. 가장자리는 부드럽게 칠한다 */
void hd_fill(image_t *im, rgb_t c);
void hd_rrect(image_t *im, float x, float y, float w, float h, float radius, rgb_t c, float a);    /* 모서리가 둥근 네모 */
void hd_vgrad(image_t *im, float x, float y, float w, float h, float radius, rgb_t top, rgb_t bot, float a);
void hd_ellipse(image_t *im, float cx, float cy, float rx, float ry, rgb_t c, float a);
void hd_line(image_t *im, float x0, float y0, float x1, float y1, float thick, rgb_t c, float a);  /* 끝이 둥근 선 */
void hd_ring(image_t *im, float cx, float cy, float r, float thick, rgb_t c, float a);
static inline void hd_rect(image_t *im, float x, float y, float w, float h, rgb_t c, float a) { hd_rrect(im, x, y, w, h, 0.0f, c, a); }
/* 굵기가 바뀌는 막대(끝이 둥글다). 반지름이 (x0, y0)에서 r0, (x1, y1)에서 r1이다 */
void hd_capsule(image_t *im, float x0, float y0, float x1, float y1, float r0, float r1, rgb_t c, float a);
/* 꺾은선(이음매가 둥글다). pts는 x, y 순서로 n개다. 이음매를 두 번 칠하지 않아서 반투명이어도 고르다 */
void hd_polyline(image_t *im, const float *pts, int n, float thick, rgb_t c, float a);
/* 모서리가 둥근 네모의 테두리. 가장자리에서 안쪽으로 thick만큼 칠한다 */
void hd_rrect_stroke(image_t *im, float x, float y, float w, float h, float radius, float thick, rgb_t c, float a);

/* 픽셀 하나에 색을 섞는다(범위 밖이면 아무 일도 없다) */
static inline void hd_blend(image_t *im, int x, int y, rgb_t c, float a)
{
    if (x < 0 || y < 0 || x >= im->w || y >= im->h || a <= 0.0f) return;
    uint8_t *p = im->px + ((size_t)y * (size_t)im->w + (size_t)x) * 3;
    if (a >= 1.0f) { p[0] = c.r; p[1] = c.g; p[2] = c.b; return; }
    p[0] = (uint8_t)((float)p[0] + ((float)c.r - (float)p[0]) * a);
    p[1] = (uint8_t)((float)p[1] + ((float)c.g - (float)p[1]) * a);
    p[2] = (uint8_t)((float)p[2] + ((float)c.b - (float)p[2]) * a);
}

/* 글자. (x, y)는 왼쪽 위이고 cell은 한글 한 글자가 차지하는 칸의 크기(픽셀)다. 영문과 숫자는 그 절반 폭이다.
 * 놓는 규칙은 ui_text와 같다(한글이 섞인 줄에서는 영문을 조금 내려 그린다). 영문 소문자는 대문자 꼴로 그린다.
 * hd_text_keep은 같은 글꼴의 소문자 꼴로 그린다: 사용자가 그대로 쳐야 하는 명령과 프로그램 이름, 파일 이름이 든 안내에 쓴다
 * (글꼴 파일에 소문자가 없으면 대문자 꼴로). 폭은 같다(hd_text_w) */
void  hd_text(image_t *im, float x, float y, const char *s, rgb_t c, float cell, float a);
void  hd_text_keep(image_t *im, float x, float y, const char *s, rgb_t c, float cell, float a);
float hd_text_w(const char *s, float cell);

/* 입장 화면, 지난 랭킹, 에어팟 설정, 방 만들기와 방 참가, 설정, 로비를 글자로 찍은 그림으로 그린다(art.c): 화면마다 다른
 * 배경 장면 위에 시프봇이 서 있고 그 둘레를 초파리가 돈다. 오른쪽에 글자를 적는다. t는 그 화면이 뜬 뒤 흐른 초다.
 *   art_title     숲의 햇살. 고를 것 여섯(sel: 0 방 만들기, 1 방 참가, 2 에어팟, 3 설정, 4 지난 랭킹, 5 나가기).
 *                 pods_live는 ART_PODS_*: LIVE(에어팟이 연결돼 값이 온다)이면 에어팟 옆에 초록 점과 "연결됨",
 *                 HOLD(WSL에서 블루투스 어댑터를 넘겨받아 쓰는 중)이면 "고개 인식 켜짐"과 맨 아래 "블루투스 소리 꺼짐",
 *                 WAIT(적어 둔 에어팟이 있지만 넘겨받기를 확인받지 못했다)이면 "고개 인식: 3 연결".
 *                 name은 적어 둔 내 이름(없으면 "" 또는 NULL). 있으면 꼬리표 줄 아래에 "이름  홍길동"
 *   art_past      언 호수 위의 오로라. 역대 순위(top: 한 줄씩 다 만든 글자열). ok가 0이면 서버에 닿지 못했다
 *   art_pods      언 호수 위의 오로라. 에어팟 설정의 네 단계와 안내(v, ui/pods_setup.h). 연결되면 시선이 도는 각도를 바늘로,
 *                 고개가 누르고 있는 키를 W A S D 자판으로, 고개가 돈 각도와 숙인 각도와 배율을 적는다
 *   art_room      방 만들기(v->mode가 ROOM_HOST, 눈 오는 밤의 방): 지금 하는 일, 크게 쓴 방 번호와 주소, 다른 컴퓨터가
 *                 들어올 수 있는지. 방 참가(ROOM_JOIN, 숲의 햇살): 방 번호 칸과 찾은 방 목록. 둘 다 내 이름(고치는 중이면
 *                 깜빡이는 막대와 함께)과 안내(v, ui/room.h)
 *   art_prefs     언 호수 위의 오로라. 설정의 네 줄(v, ui/prefs.h): 이름(고치는 중이면 깜빡이는 막대와 함께), 마우스 감도와
 *                 고개 감도는 칸을 채운 막대와 숫자, 고개로 움직이기는 끔과 켬. 줄마다 한 줄 설명
 *   art_lobby     눈 오는 밤의 방. 참가자(seat)와 안내와 역대 순위
 *   art_backdrop  오로라만 화면 가득(랭킹의 배경. 글자는 부르는 쪽이 그 위에 그린다). 그림이 너무 작아 못 그리면 0 */
typedef struct { const char *name; int ready, host, me; } art_seat_t;
enum { ART_PODS_NONE, ART_PODS_LIVE, ART_PODS_WAIT, ART_PODS_HOLD };   /* art_title, scene_title의 pods_live */
void art_title(image_t *im, int sel, int pods_live, const char *name, double t);
void art_past(image_t *im, const char *const top[], int n_top, int ok, double t);
void art_pods(image_t *im, const pods_view_t *v, double t);
void art_room(image_t *im, const room_view_t *v, double t);
void art_prefs(image_t *im, const prefs_view_t *v, double t);
void art_lobby(image_t *im, const art_seat_t *seat, int n_seats, const char *const top[], int n_top, double t);
int  art_backdrop(image_t *im, double t);

/* 미니게임 앞의 규칙 카드(card_hd.c, 12/18). 진행 화면과 같은 하늘 무대(픽셀 격자)에 그린다. 글자 칸으로 보낼 때는
 * scene_card와 scene_count가 그린다.
 *   왼쪽   진행 화면의 내 칸과 같은 자리, 같은 틀에 그 게임의 미리보기(실제 칸을 찍은 장면 2~4장을 되풀이하고 장면마다
 *          누르는 키를 키 묶음(card_key_layout)에서 눌린 모양으로. ui/preview.h). 미리보기 자료가 없으면 그 칸에 할 일 한마디와 키보드 모양의 큰 자판
 *   오른쪽 게임 이름(가장 크게), 몇째 판과 할 일, 시프봇의 흰 말풍선(규칙을 한 글자씩 말하고 맨 밑 줄에 누를 키),
 *          그 밑에 시프봇, 그 옆 땅 위에 참가자들과 초파리가 서 있다(준비하면 깡충 뛰고 머리 위에 체크)
 *   아래   내 칸 밑에 준비 안내 한 줄(ui/guide.h): 누르기 전이면 SPACE 자판과 "를 눌러 준비해요!", 누른 뒤에는 몇 명이
 *          눌렀는지, 저절로 시작까지 20초 이하이면 남은 초
 *   넘김  앞 화면(보통 판정 화면)이 아래로 떨어지며 카드가 드러난다(art_card_drop)
 * 그림이 너무 작으면(가로 960 미만, 진행 화면과 같은 한도) 그리지 않고 0을 돌려준다. t는 규칙 카드가 뜬 뒤 흐른 초다 */
enum { ART_SEAT_EMPTY, ART_SEAT_WAIT, ART_SEAT_READY, ART_SEAT_OUT };   /* 빈 자리, 아직, 준비함, 이번 판은 뛰지 않음 */
typedef struct {
    const char *name;
    int state;                       /* ART_SEAT_* */
    int color;                       /* 참가자 색의 번호(0~2) */
    int me;                          /* 내 자리 */
    float fill;                      /* 준비한 뒤 흐른 정도(0~1, 0.35초에 1). 막 준비한 사람이 깡충 뛴다 */
} art_card_seat_t;
typedef struct {
    const char *title, *rule, *controls, *verb;     /* 스테이지가 정한 글(include/stage.h). rule은 "+ - !"로 시작하는 줄들 */
    int round, n_rounds;
    int phase2;                      /* 보스전 1페이즈(초파리 추격)의 규칙 설명이다(판 수 대신 "보스전 1페이즈"라고 쓴다) */
    int overtime;                    /* 연장전의 카운트다운이다(규칙 카드 없이 진행 화면 다음에 온다, core/late.h). 카운트다운의
                                        시프봇이 "연장전!"을 알린다 */
    art_card_seat_t seat[3];
    uint64_t keys_down;              /* 지금 눌려 있는 키(keycap_bit의 비트). 그 자판이 눌린 모양이 된다 */
    int auto_secs;                   /* 누르지 않은 사람이 있어도 저절로 시작할 때까지 남은 초. 모르면 0(적지 않는다) */
    int chance;                      /* 꼴찌 역전 찬스(core/chance.h)를 받은 자리 + 1. 0이면 없다. 카드에는 판 수 밑에 한 줄과
                                        그 사람 이름 밑에 "역전 찬스!", 카운트다운에는 내 칸 아래쪽에 한 줄 */
} art_card_t;
int art_card(image_t *im, const art_card_t *c, double t);
/* 넘김: 규칙 카드를 그린 im 위에 앞 화면 from(같은 크기)을 아래로 떨어뜨려 얹는다. t가 ART_CARD_DROP 이상이면 아무것도
 * 하지 않는다 */
#define ART_CARD_DROP 0.3
void art_card_drop(image_t *im, const image_t *from, double t);
/* 규칙 카드와 카운트다운의 때(계산만 한다. tests/test_card.c가 본다) */
#define CARD_TALK_AT  0.5            /* 말풍선이 말하기 시작하는 때(오른쪽이 들어온 뒤) */
#define CARD_TALK_CPS 22.0           /* 한 초에 말하는 글자 수 */
/* 다음 미니게임 돌림판: 미니게임의 규칙 카드(보스전 1페이즈가 아닌 것)를 픽셀 그림으로 그릴 때 처음 CARD_REEL_END초 동안
 * 내 칸에서 여섯 미니게임의 미리보기 첫 장면이 세로로 돌다가 느려져 이번 게임(서버가 정했다)에 멈춘다. 그동안 이름 자리에는
 * "다음 게임은?", 멈추면 이름이 위에서 내려오고 말풍선은 CARD_REEL_SHIFT초 늦게(멈추고 0.2초 뒤) 말하기 시작한다.
 * 시간만의 함수라 모든 클라이언트가 같게 본다. 준비(스페이스)는 돌림판과 상관없이 받는다(서버는 모두 눌러도
 * include/card_time.h의 CARD_HOLD_MS까지는 카드를 둔다) */
#include "card_time.h"
#define CARD_REEL_END   (CARD_REEL_MS / 1000.0)
#define CARD_REEL_SHIFT (CARD_REEL_END + 0.2 - CARD_TALK_AT)
#define CARD_REEL_STEPS 15                                /* 처음 카드에서 멈추는 카드까지 넘어가는 칸 수 */
double card_reel_pos(double t);      /* t초에 돌림판의 자리(카드 단위, 0에서 CARD_REEL_STEPS까지. 마지막에 조금 지나쳤다 앉는다) */
int    card_reel_step(double t);     /* 창 가운데에 가장 가까운 카드(0~CARD_REEL_STEPS). 바뀔 때마다 똑, 멈추면 카드 소리 */
int    card_reel_game(int step, int n, int target);       /* n개의 게임이 오른 돌림판에서 그 칸의 게임(멈추는 칸이 target) */
int    art_card_reel(const char *title, int phase2);      /* 이 카드에 돌림판을 띄우는가(미리보기가 둘 이상이고 이번 게임도 있다) */
int card_rule_chars(const char *rule);              /* 말풍선에 나오는 글자 수("+ ", "[", "]"와 줄바꿈은 세지 않는다) */
int card_reveal(double t, int total);               /* t초에 말풍선에 나와 있는 글자 수(0~total) */
float card_drop_at(double t);                       /* 넘김: 앞 화면이 떨어진 몫(0~1) */
typedef struct {
    int say;                         /* 1이면 카드 자리의 말풍선에 "다 준비됐죠? 셋 세면 시작!" */
    float right_out;                 /* 카드 오른쪽(이름, 규칙)이 오른쪽으로 빠진 격자 칸 수 */
    float slide;                     /* 진행 화면의 나머지가 들어온 몫(0~1) */
    int landed;                      /* 1이면 다 들어왔다: 진행 화면의 시프봇을 그대로 쓴다 */
    float sx, sy;                    /* landed가 아닐 때 시프봇의 자리(격자 칸, 그림의 왼쪽 위) */
    int digit;                       /* 내 칸에 띄울 숫자(3, 2, 1). GO이면 0 */
    int go;                          /* 1.5초부터 1: 진행 화면 그대로 */
} card_count_t;
card_count_t card_count_at(double t);
/* 카운트다운의 처음에 참가자 i(0~3, 3은 초파리)가 깡충 뛰어 아래로 빠질 때 올라간 높이(격자 칸, 아래가 +). 떨어지는
 * 동안 커진다. 0.6초가 지나면 화면 밖이다 */
float card_exit_dy(int i, double t);
#define CARD_HOST_X 117              /* 카드에서 시프봇이 서는 자리(격자 칸) */
#define CARD_HOST_Y 113
/* 키 묶음: 게임이 쓰는 키(controls)를 키보드에 놓인 모양대로 늘어놓는다. W는 위 줄 가운데, A S D는 아래 줄(F를 쓰면 D 옆),
 * 스페이스를 쓰면 그 밑에 세 칸 너비. W A S D는 쓰지 않아도 자리를 알게 빈 키로 둔다(used가 0). 미리보기 위와
 * 미리보기가 없을 때의 큰 자판이 같이 쓴다. 키의 수를 돌려준다(쓰는 키가 하나도 없으면 0) */
#define CARD_KEYS_MAX 6
typedef struct {
    char label[8];                   /* "W", "A", "S", "D", "F", "SPACE" */
    int col, row, w;                 /* 키 칸 단위의 자리와 너비(스페이스는 3) */
    int used;                        /* 이 게임이 쓰는 키 */
} card_key_t;
int card_key_layout(const char *controls, const char *verb, card_key_t out[CARD_KEYS_MAX]);
int card_key_is(const card_key_t *k, const char *label);    /* 장면의 키 이름("A", "SPACE", "스페이스")이 이 키인가 */

/* 미니게임 진행 화면(play_hd.c)과 판정 화면(result_hd.c)을 픽셀 격자 그림으로 그린다. 글자 칸으로 보낼 때는
 * compose_stage_frame과 screen_result가 그린다. 그림이 너무 작으면(가로 960 미만) 부르는 쪽이 캔버스를 키운다.
 *
 * 진행 화면: 하늘 무대에 내 칸과 초파리 칸을 굵은 색 틀로 나란히, 틀 밑에 큰 명찰, 위 가운데에 남은 시간과 라운드,
 * 두 틀의 윗변에 도화선, 오른쪽 열에 진행자 시프봇과 다른 사람의 명찰과 초파리 뇌. 글자 칸 화면이 보이는 것(할 일 한 마디,
 * 마지막 3초, 판정 한 마디, 콤보와 피버, 득점과 실점의 효과, 가만히 있을 때의 안내, 부활과 넘기기, 빨리 감기, 관전)을
 * 모두 같은 때에 보인다. hud->watch가 다른 칸이나 WATCH_FLY이면 시프봇 자리에 그것을 보인다(-1이면 시프봇).
 * 내 칸은 그림에서 격자 (ART_PLAY_ME_X, ART_PLAY_ME_Y)부터 PANE_W x PANE_H칸이다 */
#define ART_PLAY_ME_X 10
#define ART_PLAY_ME_Y 26
typedef struct {
    const hud_t *hud;
    int n, me;                       /* 칸 수와 크게 보이는 칸 */
    canvas_t *const *panes;          /* 칸마다의 그림(n개) */
    const canvas_t *fly;
    const char *name[8];             /* 칸마다 그 사람의 이름 */
    int color[8];                    /* 칸마다 그 사람 색의 번호(자리 번호, 0~2) */
    int score[8];
    int lives[8];                    /* 칸마다 남은 기회. 모르면 -1 */
    int n_rounds;
    int phase2;                      /* 보스전 1페이즈(초파리 추격)다(라운드 대신 "보스전"이라 적는다) */
    const char *watching;            /* 관전 중이면 보고 있는 사람의 이름, 아니면 NULL */
    double t;                        /* 이 화면이 뜬 뒤 흐른 초(관전 띠의 깜빡임) */
} art_play_t;
void art_play(image_t *im, const art_play_t *v);
/* 그림(img_w x img_h)의 픽셀 (px, py)가 내 칸 안이면 1을 돌려주고 칸 기준 좌표를 채운다(마우스) */
int  art_play_pane_xy(int img_w, int img_h, int px, int py, int *x, int *y);
/* 진행 화면에서 진행자 시프봇(sipbot_face)이 서는 자리(격자 칸, 그림의 왼쪽 위). 규칙 카드의 카운트다운이 이리로 뛴다 */
void art_play_host_xy(int *x, int *y);
/* 위 가운데 판에 쓰는 남은 시간("20.0"). hud->time_hidden이면 "--" */
void art_play_time_text(const hud_t *h, char *buf, size_t n);

/* 카운트다운(READY 2초)을 규칙 카드에서 진행 화면으로 이어 그린다(card_hd.c). t는 카운트다운이 뜬 뒤 흐른 초다.
 *   0~0.35초    시프봇의 말풍선에 "다 준비됐죠? 셋 세면 시작!". 게임 이름과 규칙은 오른쪽으로 빠지고 참가자들은 깡충 뛰어
 *               아래로 빠진다
 *   0.30~0.55초 시프봇이 빈 하늘을 건너 진행 화면에서 서는 자리(art_play_host_xy)로 뛴다
 *   0.45~0.75초 진행 화면의 나머지가 들어온다: 위 띠는 위에서, 초파리 칸은 아래에서, 오른쪽 열은 오른쪽에서, 내 명찰은
 *               아래에서. 다 들어오면 시프봇의 말풍선에 "둘!", "하나!"
 *   내 칸        카드의 칸을 어둡게 하고 3, 2, 1(0.5초씩). 1.5초부터는 진행 화면 그대로(시프봇 "시작!")
 * play는 진행 화면을 그릴 것(art_play와 같다. 칸은 비어 있어도 된다. play->hud는 바꾸지 않는다) */
void art_count(image_t *im, const art_card_t *c, const art_play_t *play, double t);

/* 판정 화면: 참가자마다 단상(높이 = 점수), 초파리 점수의 선, 결과 한 마디와 딱지, 시프봇의 말, 내 보너스 영수증.
 * screen_result가 보이는 것을 모두 같은 때에 보인다. bg는 바탕(0 하늘과 색종이, 1 평행 줄무늬와 깃발 줄, 2 무대 커튼과
 * 조명, 3 전구 테두리). round, n_rounds는 위에 "2/4판 끝"으로 적는다(0이면 적지 않는다).
 * 바탕의 차례: art_result_key로 그 판의 열쇠를 만들고(1라운드의 스테이지 이름과 참가자 이름. 모든 참가자가 받는 같은 값)
 * art_result_bg가 라운드마다 바탕을 고른다. 네 라운드마다 넷이 한 번씩 나오고 판마다 차례가 다르다 */
#define ART_RESULT_BGS 4
void     art_result(image_t *im, const round_result_t *r, int bg, int round, int n_rounds);
uint32_t art_result_key(const char *title, const char *const *names, int n);
int      art_result_bg(uint32_t key, int round);

/* 초파리의 뇌를 앞에서 본 모습을 글자로 찍는다(brain_art.c, 보스전의 등장 컷이 쓴다). 진짜 뉴런의 자리
 * (ui/assets/brain_front.bin)를 글자 칸마다 세어 빽빽한 곳일수록 획이 많은 글자를 찍는다. 파일이
 * 없거나 틀리면 같은 모양을 식으로 만든다. (cx, cy)는 가운데, w는 너비(픽셀). boot는 뇌가 깨어나기 시작한 뒤 흐른 초
 * (음수이면 그리지 않는다): 바깥의 시신경엽부터 안쪽으로 물결처럼 켜지고, 그 뒤로는 숨 쉬듯 밝아졌다 어두워지며 가끔
 * 몇 칸이 번쩍인다. t는 컷이 시작된 뒤 흐른 초다 */
void brain_art(image_t *im, float cx, float cy, float w, float boot, double t);
int  brain_art_real(void);                   /* 진짜 위치 파일을 읽었으면 1, 식으로 만든 모양이면 0 */
const uint8_t *brain_art_front(int *h);     /* 위치 칸(가로 256)마다의 뉴런 수와 세로 칸 수(ui/brain_fx.c가 쓴다) */

/* 받아 둔 것들(ui_text_capture_end가 준 목록: 글자, 말풍선 상자, 시프봇)을 실제 해상도로 그린다(hd_art.c).
 * 캔버스를 n배로 키워 (ox, oy)에 놓았을 때의 자리에 그린다. 받아 둔 순서대로 그린다 */
void hd_items(image_t *im, const ui_text_item_t *items, int n_items, int n, int ox, int oy);

/* 캔버스를 n배로 키워 (dx, dy)에 놓는다. 픽셀 하나가 n x n이 된다. 그림 밖은 잘라낸다 */
void hd_canvas(image_t *im, int dx, int dy, const canvas_t *src, int n);
/* hd_canvas와 같되 색이 clear인 픽셀은 건너뛴다(그 자리에 먼저 그린 것이 비친다) */
void hd_canvas_over(image_t *im, int dx, int dy, const canvas_t *src, int n, color_t clear);
/* 캔버스를 그림 전체에 키워 놓는다. 그림의 크기는 캔버스의 정수배여야 한다(아니면 아무것도 하지 않는다) */
void hd_upscale(image_t *im, const canvas_t *src);

/* ---- 일을 여러 스레드에 나눠 주기 (par.c) ---- */
typedef void (*par_fn)(int from, int to, void *arg);
/* 0부터 n-1까지를 chunk개씩 잘라 fn(처음, 끝, arg)을 여러 스레드에서 부른다. 전부 끝난 뒤에 돌아온다.
 * fn은 자기 구간만 건드려야 한다. 한 번에 한 곳에서만 부른다 */
void par_for(int n, int chunk, par_fn fn, void *arg);
int  par_threads(void);

/* ---- Sixel로 보내기 (sixel.c) ---- */
typedef struct sixel_state sixel_state_t;
sixel_state_t *sixel_new(void);
void sixel_free(sixel_state_t *st);
void sixel_invalidate(sixel_state_t *st);        /* 다음 번에 전부 다시 보내게 한다 */
/* 그림이 차지하는 글자 칸 수. cell_w, cell_h는 터미널이 글자 한 칸으로 치는 픽셀 수다(term_caps) */
void sixel_cells(const image_t *im, int cell_w, int cell_h, int *cols, int *rows);
/* 그림을 터미널 가운데에 놓고 보낼 글자열을 만든다. 지난번과 달라진 줄만 담는다. 글자열은 다음에 부를 때까지 유효하고
 * 길이는 len에 온다(바뀐 것이 없으면 0). 터미널이 그림보다 작으면 NULL을 돌려준다. */
const char *sixel_encode(sixel_state_t *st, const image_t *im, int cols, int rows, int cell_w, int cell_h, size_t *len);
/* 터미널 글자 칸(0부터)을 그림의 픽셀로 바꾼다(그 칸의 가운데). 그림 밖이면 0을 돌려준다 */
int  sixel_cell_to_pixel(const image_t *im, int cols, int rows, int cell_w, int cell_h, int cell_x, int cell_y, int *px, int *py);

#endif
