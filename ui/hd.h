/* hd.h : 실제 픽셀로 그리는 화면 (코어 전용)
 *
 * 캔버스(canvas_t)는 색 번호 격자이고 터미널의 글자 칸으로 보낸다(present.c). 그 방식은 한 칸에 색을 둘밖에 못 써서
 * 부드러운 명암이나 무늬를 넣으면 내보내는 양이 감당이 안 된다. 터미널이 Sixel 그림을 받아 주면(term_caps) 화면을
 * 색이 자유로운 픽셀 그림(image_t)으로 만들어 통째로 보낸다(sixel.c). 여기에는 그 그림에 그리는 함수들이 있다.
 *
 *   - 도형은 가장자리를 픽셀이 덮이는 만큼만 칠해서 계단이 보이지 않는다(좌표는 소수여도 된다).
 *   - 글자는 윤곽선 글꼴(ui/assets/font_outline.fnt, tools/font_hd.py)을 원하는 크기로 채워 그린다. 어떤 크기에서도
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
#include "ui/room.h"                 /* room_view_t (art_room) */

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
 * 놓는 규칙은 ui_text와 같다(한글이 섞인 줄에서는 영문을 조금 내려 그린다). */
void  hd_text(image_t *im, float x, float y, const char *s, rgb_t c, float cell, float a);
float hd_text_w(const char *s, float cell);

/* 입장 화면, 지난 랭킹, 에어팟 설정, 방 만들기와 방 참가, 로비를 글자로 찍은 그림으로 그린다(art.c): 화면마다 다른 배경
 * 장면 위에 시프봇이 서 있고 그 둘레를 초파리가 돈다. 오른쪽에 글자를 적는다. t는 그 화면이 뜬 뒤 흐른 초다.
 *   art_title     숲의 햇살. 고를 것 다섯(sel: 0 방 만들기, 1 방 참가, 2 에어팟, 3 지난 랭킹, 4 나가기).
 *                 pods_live가 1이면(에어팟이 연결돼 값이 오고 있다) 에어팟 옆에 초록 점과 "연결됨".
 *                 name은 적어 둔 내 이름(없으면 "" 또는 NULL). 있으면 꼬리표 줄 아래에 "이름  홍길동"
 *   art_past      언 호수 위의 오로라. 역대 순위(top: 한 줄씩 다 만든 글자열). ok가 0이면 서버에 닿지 못했다
 *   art_pods      언 호수 위의 오로라. 에어팟 설정의 네 단계와 안내(v, ui/pods_setup.h). 연결되면 시선이 도는 각도를 바늘로,
 *                 고개가 누르고 있는 키를 W A S D 자판으로, 고개가 돈 각도와 숙인 각도와 배율을 적는다
 *   art_room      방 만들기(v->mode가 ROOM_HOST, 눈 오는 밤의 방): 지금 하는 일, 크게 쓴 방 번호와 주소, 다른 컴퓨터가
 *                 들어올 수 있는지. 방 참가(ROOM_JOIN, 숲의 햇살): 방 번호 칸과 찾은 방 목록. 둘 다 내 이름(고치는 중이면
 *                 깜빡이는 막대와 함께)과 안내(v, ui/room.h)
 *   art_lobby     눈 오는 밤의 방. 참가자(seat)와 안내와 역대 순위
 *   art_backdrop  오로라만 화면 가득(랭킹의 배경. 글자는 부르는 쪽이 그 위에 그린다). 그림이 너무 작아 못 그리면 0 */
typedef struct { const char *name; int ready, host, me; } art_seat_t;
void art_title(image_t *im, int sel, int pods_live, const char *name, double t);
void art_past(image_t *im, const char *const top[], int n_top, int ok, double t);
void art_pods(image_t *im, const pods_view_t *v, double t);
void art_room(image_t *im, const room_view_t *v, double t);
void art_lobby(image_t *im, const art_seat_t *seat, int n_seats, const char *const top[], int n_top, double t);
int  art_backdrop(image_t *im, double t);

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
