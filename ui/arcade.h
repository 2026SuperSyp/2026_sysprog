/* arcade.h : 미니게임 진행 화면과 판정 화면의 픽셀 조각 (코어 전용)
 *
 * 두 화면(ui/play_hd.c, ui/result_hd.c)은 그림 전체를 게임 칸과 같은 크기의 픽셀 격자로 본다. 격자 한 칸이 그림의
 * s x s 픽셀이고(1440x804에서 5, 2400x1340에서 8), 격자는 언제나 288x160칸이다(남는 둘레는 바탕 무늬만 이어진다).
 * 판, 아이콘, 게임 칸이 이 격자에 놓인다. 게임 칸(94x108)은 격자에 1배로 놓인다.
 *
 * 글자는 두 가지다.
 *   - 픽셀 글자: 큰 숫자(손으로 찍은 9x13)와 큰 한마디("이겼어요!", "피해!", "PERFECT"). 격자에 찍는다. 한마디의 글꼴은
 *     Galmuri11 Bold(ui/assets/galmuri.fnt, 형식은 ui/pixfont.c)이고, 파일이 없거나 틀리면 12x12 글꼴(ui/font.c)로 찍는다.
 *   - 매끈한 글자: 이름, 안내, 말풍선, 쪽지처럼 읽어야 하는 모든 글. 윤곽선 글꼴(ui/hd.c의 hd_text, Freesentation)을
 *     실제 해상도로 그린다. 자리와 크기는 격자 칸으로 주고, 너비도 격자 칸으로 잰다(그림 크기와 무관하다).
 *     작은 픽셀 글자(Galmuri7)는 1440x804에서도 획이 뭉개져 2026-12-17에 이것으로 바꿨다.
 *
 * 그리는 함수는 한 스레드(그리는 스레드)에서만 부른다(글자를 꾸밀 때 쓰는 작업 판이 하나뿐이다). */
#ifndef SSP_ARCADE_H
#define SSP_ARCADE_H

#include "ui/hd.h"

#define PX_GW 288                /* 격자의 칸 수 */
#define PX_GH 160

typedef struct {
    image_t *im;
    int s;                       /* 격자 한 칸의 픽셀 수 */
    int ox, oy;                  /* 그림 안에서 격자 (0, 0)의 자리(픽셀) */
} px_t;

/* 격자 한 칸의 크기: 240x134의 n배인 그림에서 floor(5n/6), 1 이상 */
int  px_scale(int img_w);
px_t px_begin(image_t *im);
/* 그림 전체를 덮는 격자 범위(격자 밖 둘레까지). 바탕 무늬를 깔 때 쓴다 */
void px_bounds(const px_t *p, int *x0, int *y0, int *w, int *h);

void px_rect(px_t *p, int x, int y, int w, int h, rgb_t c);
static inline void px_dot(px_t *p, int x, int y, rgb_t c) { px_rect(p, x, y, 1, 1, c); }
void px_blend(px_t *p, int x, int y, int w, int h, rgb_t c, float a);    /* 반투명하게 덮는다(조명) */

extern const rgb_t ARCADE_SEAT[3];   /* 참가자 색(자리 번호 순서). 틀, 명찰, 단상에 쓴다 */

/* ---- 픽셀 글자 (ui/pixfont.c): 큰 한마디 ---- */
int  pf_cap(void);                         /* 대문자와 한글의 높이(Galmuri11 Bold는 11칸) */
/* 글자열을 a(aw x ah, 한 칸 1바이트)에 1로 찍는다. y는 글자 몸통의 위. 찍은 너비를 돌려준다. a가 NULL이면 재기만 한다.
 * 소문자는 대문자로 바꾼다(다른 화면과 같다). 글꼴에 없는 글자는 12x12 글꼴로 */
int  pf_mask(uint8_t *a, int aw, int ah, int x, int y, const char *s);

/* ---- 꾸민 픽셀 글자 (ui/arcade.c) ----
 * 윤곽선(칸), 아래로만 떨어진 그림자(칸), 위아래 두 색(위 절반이 fill, 아래 절반이 fill2). 획이 서로 붙지 않게 윤곽선은
 * 한 겹만 쓰고 굵게 덧칠하지 않는다(Galmuri11 Bold는 이미 굵다) */
typedef struct {
    rgb_t fill, fill2, line, shadow;
    int outline, sdy;
} pf_ink_t;
int  px_text(px_t *p, int x, int y, const char *s, const pf_ink_t *k);    /* 너비(윤곽선 포함). p가 NULL이면 재기만 */
int  px_text_c(px_t *p, int cx, int y, const char *s, const pf_ink_t *k);
/* 큰 숫자: 손으로 찍은 9x13 숫자(획 3칸, 모서리 1칸 깎기)와 + - / : . 높이 13 */
#define PX_NUM_H 13
int  px_num(px_t *p, int x, int y, const char *s, const pf_ink_t *k);
int  px_num_r(px_t *p, int xr, int y, const char *s, const pf_ink_t *k);
int  px_num_c(px_t *p, int cx, int y, const char *s, const pf_ink_t *k);
/* 두 배로 키운 글자와 큰 숫자. 가로 가운데가 cx다(할 일 한 마디, 마지막 3초처럼 칸 가운데에 크게 띄우는 것) */
int  px_text_x2(px_t *p, int cx, int y, const char *s, const pf_ink_t *k);
int  px_num_x2(px_t *p, int cx, int y, const char *s, const pf_ink_t *k);
/* 글자를 scale배(1~3, 소수여도 된다)로 가장 가까운 칸을 옮겨 키운다. 나타날 때 잠깐 커졌다 줄어드는 글자에 쓴다(1배면
 * px_text_c와 같다). 가로 가운데 cx, 위 y. 너비를 돌려준다 */
int  px_text_scaled(px_t *p, int cx, int y, const char *s, float scale, const pf_ink_t *k);
/* 큰 숫자를 scale배로(규칙 카드의 카운트다운 3, 2, 1). 윤곽선과 그림자는 격자 칸 단위로 키우지 않는다. 너비를 돌려준다 */
int  px_num_big(px_t *p, int cx, int y, const char *s, int scale, const pf_ink_t *k);

/* ---- 매끈한 글자 (ui/arcade.c): 읽어야 하는 글 ----
 * size는 한글 한 글자 칸의 높이(격자 칸, 소수여도 된다). x, y는 그 칸의 왼쪽 위다. 영문과 숫자 조각은 칸을 1.38배로 키워
 * 한글의 가운데 높이에 맞춘다(규칙 카드와 같은 규칙. 윤곽선 글꼴의 영문 대문자는 칸의 55% 높이라 그대로면 작아 보인다).
 * bold는 가로로 조금 밀어 한 번 더 칠한다. outline은 글자 둘레에 line 색의 테를 한 겹 두른다(두께는 칸의 7%쯤).
 * shadow는 그 테를 아래로 한 번 더 밀어 깐다. 판 없이 무늬 위에 쓰는 글은 outline과 shadow로 대비를 얻는다.
 * 너비는 격자 칸이다. 한 번 그린 글자는 크기와 꾸밈별로 적어 두었다가 다시 쓴다 */
typedef struct { rgb_t fill, line; int bold, outline, shadow; } tx_ink_t;
float tx_w(float size, const char *s);
float tx(px_t *p, float x, float y, float size, const char *s, const tx_ink_t *k);
float tx_c(px_t *p, float cx, float y, float size, const char *s, const tx_ink_t *k);
float tx_r(px_t *p, float xr, float y, float size, const char *s, const tx_ink_t *k);
/* 너비 max_w(격자 칸) 안에 들어가도록 줄인다(넘치면 끝을 "…"로). out은 cap바이트 */
void  tx_fit(float size, const char *s, float max_w, char *out, size_t cap);
/* 판 위의 글: (x, y)에 높이 h칸의 판을 놓고 글을 가운데 높이에. 판의 너비(격자 칸)를 돌려준다. p가 NULL이면 재기만 */
int   px_tag(px_t *p, int x, int y, int h, float size, const char *s, rgb_t plate, rgb_t ink, int bold);

/* ---- 판과 무늬 ---- */
void px_plate(px_t *p, int x, int y, int w, int h, rgb_t fill, rgb_t line, int lip);   /* 모서리 1칸 깎은 두꺼운 판 */
/* 그림 (x, y, w, h)를 둘러싼 t칸 굵은 틀: 바깥 선, 밝은 윗줄과 왼줄, 아래 턱, 흰 안쪽 테 */
void px_frame(px_t *p, int x, int y, int w, int h, int t, rgb_t body, rgb_t line, rgb_t inner);
void px_spiky(px_t *p, int x, int y, int w, int h, rgb_t fill, rgb_t line, int tooth);  /* 위아래가 톱니인 판(악역) */
/* 대화 상자: 흰 판 + 왼쪽 위 이름 꼬리표. tail_x가 0보다 크면 아래로 꼬리 */
void px_dialog(px_t *p, int x, int y, int w, int h, const char *who, rgb_t tab, rgb_t paper, rgb_t line, int tail_x);
void px_disc(px_t *p, int cx, int cy, int r, rgb_t fill, rgb_t line);
void px_checker(px_t *p, int x, int y, int w, int h, rgb_t a, rgb_t b, int cell);
void px_stripes(px_t *p, int x, int y, int w, int h, rgb_t a, rgb_t b, int period);   /* 한 방향으로 기운 평행 줄무늬 */
void px_bands(px_t *p, int x, int y, int w, int h, const rgb_t *c, int n);           /* 위에서 아래로 띠 n개 */
void px_cloud(px_t *p, int x, int y, int w, rgb_t c, rgb_t shade, rgb_t line);
/* 색종이 n조각. at은 떨어지기 시작한 뒤 흐른 초(음수이면 멈춘 자리), seed로 자리를 정한다 */
void px_confetti(px_t *p, int x, int y, int w, int h, int n, const rgb_t *cols, int n_cols, uint32_t seed, double at);

/* ---- 아이콘 ---- */
void px_heart(px_t *p, int x, int y, int full, rgb_t fill, rgb_t line, rgb_t empty);   /* 9x8 */
void px_heart_small(px_t *p, int x, int y, rgb_t c);                                   /* 7x6 */
void px_crown(px_t *p, int x, int y, rgb_t fill, rgb_t line);                          /* 14x12 */
void px_xmark(px_t *p, int cx, int cy, int r, rgb_t fill, rgb_t line);
void px_watch(px_t *p, int x, int y, rgb_t face, rgb_t line);                         /* 초시계 9x11 */
/* 자판 하나(작은 판에 글자). down이면 눌려 노랗게 내려앉는다. 너비를 돌려준다(p가 NULL이면 재기만) */
int  px_keycap(px_t *p, int x, int y, const char *label, int down, rgb_t face, rgb_t ink, rgb_t on);
/* 도화선: (x, y)부터 w칸, 높이 3칸. frac은 남은 몫. 남은 줄은 a/b 두 색이 꼬이고 탄 자리는 그리지 않는다(밑의 것이 보인다).
 * 끝에 불꽃 알맹이와 흩어진 점. spark가 불꽃 점의 자리를 정한다(2틱마다 바뀌게 부르는 쪽이 준다).
 * 한 점에서 줄이 사방으로 뻗는 모양은 쓰지 않는다 */
void px_fuse(px_t *p, int x, int y, int w, float frac, rgb_t a, rgb_t b, rgb_t hot, rgb_t hot2, int spark);
/* 그림(.spr) 한 장을 1배로. 바깥과 이어지지 않은 투명한 속은 body로 채우고 둘레에 line을 두른다(밝은 바탕에서도 보이게).
 * 크기를 w, h에 돌려준다(NULL이면 돌려주지 않는다) */
void px_sprite(px_t *p, const char *name, int frame, int x, int y, rgb_t body, rgb_t line, int *w, int *h);
void px_sprite_size(const char *name, int *w, int *h);
/* 캔버스(게임 칸)를 격자에 1배로. half면 가로세로 반으로 줄여서 */
void px_canvas(px_t *p, int x, int y, const canvas_t *c, int half);

#endif
