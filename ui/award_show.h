/* award_show.h : 랭킹 앞의 숨은 보너스 공개(규칙은 core/awards.h)
 *
 * 받은 사람이 있는 상을 차례대로 하나씩 보여 준다. 상 하나는 AWARD_EACH_MS 동안이고, 그 앞에 AWARD_INTRO_MS의 머리가 있다.
 *   머리     "BONUS"가 내려오고 "숨겨 둔 보너스를 공개합니다". 아래 띠에 참가자마다 이름과 보너스 전의 누적 점수가 있다
 *   상마다   맨 위에 상 이름이 오른쪽에서 들어오고(처음 4틱은 흰색. 왼쪽 위에 작게 "BONUS 1/3") 받는 기준 한 줄이 뜬다.
 *            점 셋이 4틱마다 하나씩 늘며 뜸을 들인 뒤(AWARD_SHOW_REVEAL틱) 받은 사람의 이름이 크게, 그 옆에 근거
 *            ("최고 콤보 15")가, 상 이름 옆에 "+20"이 뜬다(이름은 처음 4틱 동안 노랑, "+20"은 처음 4틱 동안 더 크고 흰색).
 *            근거가 이름 옆에 들어가지 않으면(공동 수상) 아래 줄에 쓰고, 이름도 크게 들어가지 않으면 작은 글로 쓴다.
 *            아래 띠에서 받은 사람의 누적 점수가 6틱 동안 올라간다(처음 4틱은 흰색, 그 뒤 노랑)
 * 큰 글자(BONUS, 상 이름, 받은 사람, +20, 누적 점수)는 픽셀 글꼴로 캔버스에 그리고(compose_big_text), 읽는 글(기준, 근거,
 * 아래 띠의 이름)은 ui_text로 쓴다. 픽셀 그림으로 보낼 때 ui_text는 매끈한 글꼴로 다시 그려진다(ui_text_capture).
 * 글자 밑에 판을 깔지 않는다. 깜빡이는 것은 한 상태가 4틱 이상이다. 상태가 없다: 같은 v와 t면 같은 그림이다 */
#ifndef SSP_AWARD_SHOW_H
#define SSP_AWARD_SHOW_H

#include "ui.h"
#include "core/awards.h"

#define AWARD_SHOW_REVEAL 16     /* 상이 들어온 뒤 받은 사람을 보여 주기까지의 틱 */
#define AWARD_SHOW_WHO_Y  58     /* 받은 사람 줄의 위. 그 아래 28픽셀(큰 한글 한 줄)까지가 그 줄이다 */

typedef struct {
    int n;                                   /* 공개할 상의 수(0~AWARD_KINDS) */
    award_t a[AWARD_KINDS];                  /* 공개하는 차례대로. winners는 아래 줄 번호의 비트다 */
    int rows;                                /* 참가자 줄 수(AWARD_SEATS까지) */
    const char *name[AWARD_SEATS];
    int before[AWARD_SEATS];                 /* 보너스를 더하기 전의 누적 점수 */
    int me;                                  /* 내 줄. 관전자이면 -1 */
} award_view_t;

/* 전체 화면(240x134)에 그린다. 바탕은 지우지 않는다(부르는 쪽이 C_BG로 지운다). t는 공개가 시작된 뒤 흐른 초다 */
void award_show(canvas_t *full, const award_view_t *v, double t);

/* 지금 보이는 상과 그 자리(글자 칸 화면의 픽셀). 픽셀 그림에서 이 위에 조명과 터짐을 얹는 쪽(ui/fx_big.c)이 쓴다 */
typedef struct {
    int cur;                         /* 지금 상(머리이면 -1) */
    int k;                           /* 그 상이 들어온 뒤의 틱 */
    int rows;
    int col_x[AWARD_SEATS];          /* 아래 띠의 줄마다 가운데 */
    int winners;                     /* 지금 상을 받은 줄의 비트 */
    int line_y, name_y, sum_y, sum_h;          /* 아래 띠의 위 선, 이름 줄, 누적 점수 줄과 그 높이 */
    int plus_x, plus_y, plus_w, plus_h;        /* 상 이름 옆 "+20"(제 크기일 때) */
} award_spot_t;
void award_show_spot(const award_view_t *v, double t, award_spot_t *o);

#endif
