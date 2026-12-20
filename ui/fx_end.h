/* fx_end.h : 미니게임 한 판이 끝나는 순간과 판정 화면의 순서 (픽셀 그림, 코어 전용)
 *
 * 서버가 주는 판정 단계(3초)의 처음을 클라이언트가 이렇게 쓴다. 서버의 단계 시간은 그대로다.
 *   0.00~0.40초  마지막 진행 화면을 그대로 멈추고 "FINISH!"(빨리 감아 끝났으면) 또는 "TIME UP!"(시간이 다 됐으면)을
 *                도장처럼 찍는다. 처음 두 장은 크고 하얗고, 그다음 제 크기와 색으로 앉는다
 *  0.40~0.85초  원이 닫혔다(0.15초) 다 닫힌 채 한 장(0.05초) 있다가 열린다(0.25초). 원이 작을 때(네 장) "ROUND 2/4" 한 줄
 *  0.60~1.60초  판정 화면: 점수를 센다(단상이 자라고 숫자가 오른다). 보너스가 있으면 본 점수를 다 센 뒤 하나씩 더한다
 *  1.60~1.90초  뜸(점수는 그대로. 1.5초부터 바탕의 조명만 두 단계 낮아진다: ui/fx_big.h)
 *  1.90초       승자 공개: 결과 한 마디, 순위, 왕관, X, 도장, 바탕의 불이 켜짐(통과했거나 관전), 진 사람의 단상은 어둡게.
 *               내가 이긴 판은 이 틱이 한 장 하얀 화면이고 그 뒤로 대당첨(ui/fx_big.h의 1)
 *  1.95초       왜 이겼는지/졌는지 숫자 한 줄. 여기서부터 끝(3초)까지 1초 넘게 모든 것이 보인 채 남는다
 *  1.90~2.50초  색종이와 전구만 움직이고 멈춘다
 * 판정 단계를 짧게 받으면(다시 붙은 사람, --fast) 같은 비로 줄인다(fx_end_time).
 * 시각은 모두 "설계 초"(te, 0~3)이고 틱(50ms)으로 끊어 본다: 같은 틱 안에서 다시 그리면 같은 장이라 터미널로 보낼 것이 없다.
 * 무작위로 고르는 것이 없다: 같은 단계 메시지를 받은 사람은 같은 것을 본다(이유 한 줄은 보는 사람의 결과다). */
#ifndef SSP_FX_END_H
#define SSP_FX_END_H

#include <stddef.h>
#include "ui/hd.h"

#define FX_END_DESIGN     3.0
#define FX_END_STAMP_END  0.40      /* 멈춘 화면과 도장 */
#define FX_END_IRIS_SHUT  0.55      /* 원이 다 닫힌 때 */
#define FX_END_IRIS_OPEN  0.60      /* 원이 열리기 시작하는 때 */
#define FX_END_IRIS_END   0.85      /* 원이 다 열린 때 */
#define FX_END_COUNT_AT   0.60      /* 점수 세기 */
#define FX_END_COUNT_END  1.60
#define FX_END_BONUS_LEN  0.30      /* 보너스가 있으면 세기의 끝 이만큼에 하나씩 더한다(본 점수는 그 앞에 다 센다) */
#define FX_END_REVEAL     1.90      /* 승자 공개 */
#define FX_END_REASON     1.95      /* 이유 한 줄. 여기서 끝까지 1.05초(공개 장은 크고 그리는 박자가 50ms라 한 틱쯤 늦게 보인다) */
#define FX_END_SETTLE     2.50      /* 움직이는 것(색종이, 전구)이 멈추는 때 */
#define FX_END_REASON_TS  7.5f      /* 이유 한 줄의 글자 크기(격자 칸) */

double fx_end_time(double t, double dur);     /* 판정이 뜬 뒤 흐른 초 -> 설계 초. dur은 받은 단계 길이(초, 0이면 3초로 본다) */
int    fx_end_tick(double te);                /* 설계 초의 틱(50ms). 음수는 0 */
double fx_end_iris(double te);                /* 원의 반지름(1이면 화면을 다 덮지 않는 크기, 0이면 다 닫힘). 넘김 밖이면 -1 */
int    fx_end_round_on(double te);            /* 판 수 한 줄을 보이나 */
int    fx_end_stamp_big(double te);           /* 도장의 처음 두 장(크고 하얗다) */
double fx_end_count(double te, int n_bonus);  /* 본 점수를 센 몫(0~1, 끝에 느려진다). n_bonus는 보너스 줄의 가장 많은 수 */
int    fx_end_bonus_shown(double te, int n_bonus);   /* 지금까지 더한 보너스 수 */
int    fx_end_revealed(double te);
int    fx_end_reason_on(double te);
double fx_end_motion(double te);              /* 공개 뒤 움직인 초(멈추면 그대로). 공개 전에는 -1 */
int    fx_end_blink(double te);               /* 공개 뒤 켜졌다 꺼지는 것의 상태(0, 1). 한 상태를 4틱 이상 유지한다 */

/* ---- 사진 판정: 초파리와 3점 이하로 붙은 판 ----
 * 누군가의 점수가 초파리와 FX_END_CLOSE점 이하로 다르면(같은 점수 포함. 추격 판정은 빼고) 시간표가 이렇게 바뀐다.
 *   0.60~1.50초  점수를 센다. 붙은 사람의 단상과 숫자는 초파리 선과 같은 높이, 같은 숫자로 함께 오르고(둘 가운데 낮은 쪽의
 *                점수까지), 세기의 마지막 10틱(1.00~1.50초)에만 제 점수로 갈라진다. 보너스는 세기의 끝 0.3초에 하나씩
 *  1.50~1.90초  8틱 동안 점수는 멈추고, 붙은 사람의 단상 꼭대기와 초파리 선에 돋보기를 댄다(테 안이 두 배로 보인다)
 *  1.90초~      공개부터는 그대로다
 * 두구두구는 돋보기 앞에서 멈추고 마지막 한 번이 한 박 늦게 공개 순간에 친다(ui/snd_cue.c). 서버의 단계 시간은 그대로다.
 * 차이가 그보다 크면 위의 시간표 그대로다(photo가 0인 함수는 원래 함수와 같다) */
#define FX_END_CLOSE        3        /* 이만큼 이하의 점수 차(반올림한 점수) */
#define FX_END_PHOTO_HOLD   8        /* 돋보기 틱 수(공개 바로 앞) */
#define FX_END_PHOTO_SPLIT  10       /* 갈라지는 틱 수(세기의 끝) */
#define FX_END_PHOTO_END    (FX_END_REVEAL - FX_END_PHOTO_HOLD * 0.05)   /* 사진 판정의 세기가 끝나는 때(1.50초) */
int    fx_end_close_i(const round_result_t *r, int i);   /* i번째 사람이 초파리와 붙었다 */
int    fx_end_photo(const round_result_t *r);            /* 사진 판정인가(붙은 사람이 하나라도) */
double fx_end_count_p(double te, int n_bonus, int photo);
int    fx_end_bonus_shown_p(double te, int n_bonus, int photo);
double fx_end_split(double te, int photo);    /* 붙은 사람과 초파리가 갈라진 몫(0 같은 높이 ~ 1 제 점수). photo가 0이면 1 */
int    fx_end_lens(double te, int photo);     /* 돋보기를 댄 지 몇 틱(0~7). 돋보기 때가 아니면 -1 */
/* 판정 화면 단상 위의 순위(공개 뒤). 1 + 나보다 (반올림한) 점수가 높은 사람 수라서 같은 점수는 같은 순위다(1, 1, 3).
 * 아무도 초파리를 넘지 못한 판(모두 X)은 순위를 매길 뜻이 없어 모두 0(순위를 쓰지 않는다)이다 */
int fx_end_rank(const round_result_t *r, int i);
/* 붙은 사람과 초파리가 보일 점수(세기 몫을 곱하기 전). v는 제 점수, lo는 붙은 사람들과 초파리 가운데 가장 낮은 점수 */
double fx_end_photo_value(double v, double lo, double split);

/* 끝의 한마디. fast는 마지막 화면 메시지에 FRAME_FAST가 있었나(모두 탈락했거나 끝내 남은 시간을 빨리 감았다) */
enum { FX_END_TIME_UP = 0, FX_END_FINISH = 1 };
int         fx_end_word(int fast);
const char *fx_end_word_text(int word);

/* 이유 한 줄(판정 화면 위쪽 가운데). 서버가 보내는 값(점수, 보너스의 가지, 최고 콤보)으로만 만든다. 고른 가지를 돌려준다 */
enum {
    FX_END_WHY_WIN,          /* 내 12점 · 초파리 9점 */
    FX_END_WHY_COMEBACK,     /* 5점 이상 뒤처져 역전 · 12 대 9 */
    FX_END_WHY_PERFECT,      /* 실점 없이 이겼어요 · 12 대 9 */
    FX_END_WHY_COMBO,        /* 최고 콤보 7번 · 12 대 9 */
    FX_END_WHY_DRAW,         /* 10 대 10 동점 · 같으면 통과 */
    FX_END_WHY_CLOSE,        /* 딱 2점 모자랐어요 · 10 대 12 */
    FX_END_WHY_LOSE,         /* 내 3점 · 초파리 22점 */
    FX_END_WHY_LOSE_COMBO,   /* 최고 콤보 6번 · 3 대 22 */
    FX_END_WHY_WATCH,        /* 3명 중 2명 통과 · 초파리 9점 */
    FX_END_WHY_OT_LOSE,      /* 10 대 10 동점 · 연장전 패 */
    FX_END_WHY_CHASE_SAFE,   /* 보스전 1페이즈(추격), 안 물림: 이제 3D 싸움! */
    FX_END_WHY_CHASE_BIT,    /* 물림: 체력 하나 잃고 · 이제 3D 싸움! */
    FX_END_WHY_CHASE_WATCH   /* 관전자: 3명 중 2명 안 물림 · 이제 3D 싸움! */
};
int fx_end_reason(const round_result_t *r, char *out, size_t cap);
/* 보스전 1페이즈(초파리 추격)의 판정인가(r->next가 NEXT_FIGHT). 이 판정은 물렸는가와 3D 싸움에 들고 갈 체력(lives)만
 * 정한다: 점수 견주기, 순위, 통과, 초파리 선을 보이지 않는다 */
int fx_end_chase(const round_result_t *r);
#define FX_END_CHASE_SUB "보스전 1페이즈 · 초파리 추격"   /* 추격 판정의 부제(스테이지 줄 자리) */
#define FX_END_CHASE_HP  "3D 싸움 체력"                   /* 하트 줄의 이름 */
/* 결과 한 마디(판정 화면 맨 위): 이겼어요! / 비겼어요! / 아쉬워요... / 관전자는 결과. 추격은 안 물렸어요! / 물렸어요... */
const char *fx_end_head(const round_result_t *r);
int fx_end_draw(const round_result_t *r);     /* 보는 사람이 초파리와 같은 점수다(통과지만 따로 보인다) */
/* 보는 사람이 초파리와 같은 점수인데 졌다: 비긴 뒤 연장전(core/late.h)에서 초파리가 먼저 1점을 냈다. 판정의 점수에는 연장전의
 * 점수가 들어가지 않으므로(이긴 쪽만 1점을 더한다) 진 사람은 같은 점수로 보인다 */
int fx_end_ot_lost(const round_result_t *r);

/* ---- 그리기. 그리는 스레드에서만 부른다 ---- */
/* 진행 화면의 마지막 장(지금 im에 있는 그림)을 잡아 둔다. word는 끝의 한마디. 잡을 수 없으면 fx_end_drop */
void fx_end_capture(const image_t *im, int word);
void fx_end_drop(void);
/* 판정 화면을 그리기 전에 부른다. te가 원이 열리기 전이면 멈춘 화면, 도장, 닫히는 원(다 닫혔으면 검은 화면), 판 수 한 줄을
 * im에 그리고 1을 돌려준다(판정 화면은 그리지 않는다). 잡아 둔 장이 없거나 크기가 다르면 다 닫힌 원(검은 화면)으로 시작한다.
 * round가 0이면(보스전 2페이즈) 판 수 한 줄을 쓰지 않는다 */
int  fx_end_cover(image_t *im, double te, int round, int n_rounds);
/* 판정 화면을 그린 뒤 부른다. 원이 열리는 중이면 원 밖을 덮고 판 수 한 줄을 얹는다 */
void fx_end_open(image_t *im, double te, int round, int n_rounds);
/* 꼴찌 역전 찬스(core/chance.h)를 받고 이긴 사람이 있으면 판정 화면을 그린 뒤 부른다: 이유 한 줄과 같은 때부터 딱지 줄 밑에
 * "역전 찬스 +30 · 이름" */
void fx_end_chance(image_t *im, double te, const char *name);

#endif
