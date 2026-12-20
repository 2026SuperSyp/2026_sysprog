/* fx_big.h : 게임의 가장 큰 순간에 화면 전체를 쓰는 연출 (픽셀 그림, 코어 전용, ui/fx_big.c)
 *
 * 한 판에 몇 번 오지 않는 순간만 크게 만든다. 모두 클라이언트의 그림이고 서버의 점수와 통신 규격은 그대로다(서버의
 * 때는 랭킹 단계의 길이 FXB_RANK_MS만 1등 발표에 맞춘다).
 *   1. 미니게임을 이긴 판정(ui/result_hd.c)      예고 -> 뜸 -> 터짐 -> 쏟아짐 -> 여운
 *   2. 최종 랭킹의 1등 발표(art_champion)          랭킹 단계의 앞 FXB_CHAMP_TICKS틱. 그 뒤에 랭킹 표
 *   3. 숨은 보너스 공개의 "+20"(art_award_fx)      글자 칸으로 그린 공개 화면 위에 조명과 터짐을 얹는다
 *   4. 피버와 콤보 단계(ui/fx_hud.c, ui/play_hd.c) 하늘이 달아오르고 10, 20, 30콤보마다 바뀌며 큰 글자가 위 띠를 가로지른다
 *   5. 보스 격파(boss/boss_view_hd.c)              결정타 정지 뒤 큰 "격파!"와 터지는 고리, 금빛 쏟아짐
 * 구조는 대당첨 연출의 뼈대를 따른다(조사 노트 vfx_effect_design의 T4, staging_presentation의 1위 앞 뜸, reward_loops의
 * "결과 직전의 뜸이 공개만큼 중요하다"): 조명을 낮춘 뜸, 한 틱의 흰 화면(연출 하나에 한 번), 배경색이 단계적으로 바뀜,
 * 큰 글자가 두 틱에 한 글자씩 박힘(처음 한 틱은 한 배 더 크고 희다), 위에서 내려오는 빛 기둥, 무지개 고리의 색 순환
 * (4틱에 한 단계), 쏟아지는 별과 메달과 꽃가루, 점으로 터지는 불꽃 고리.
 * 빛은 세로 기둥(1등 발표는 살짝 기운 조명 줄기 셋), 가로 띠, 원 고리, 점 알갱이로만 그린다. 한 점에서 사방으로 뻗는 줄무늬(햇살)는 쓰지 않는다.
 * 밝기가 뒤집히는 것은 한 상태를 4틱 이상 둔다(1초에 3번 이하). 진 판은 조용하게 둔다(대비가 보상이다).
 * 계산(fxb_*)은 상태가 없고 검사(tests/test_fx_big.c)가 부른다. 그리는 함수는 그리는 스레드에서만 부른다. */
#ifndef SSP_FX_BIG_H
#define SSP_FX_BIG_H

#include "ui/arcade.h"
#include "ui/award_show.h"

/* ---- 큰 글자: 한 글자씩 박힌다 ---- */
#define FXB_LETTER_GAP 2             /* 글자 사이 틱 */
/* 시작 뒤 k틱에 i번째 글자가 박힌 뒤 지난 틱(아직이면 -1). 첫 글자는 k가 1일 때 박힌다(k 0은 흰 장의 자리) */
int fxb_letter_age(int k, int i);
int fxb_letters_shown(int k, int n);
/* 박힌 뒤 age틱의 배율: 처음 한 틱은 base + 1, 그 뒤 base */
int fxb_letter_scale(int age, int base);

/* 무지개 고리의 색이 돈 단계: 4틱에 하나, stop틱에서 멈춘다 */
#define FXB_CYCLE 4
int fxb_cycle(int k, int stop);
/* 빛 기둥 i(0부터)가 내려온 몫(0~1). i번째는 k가 1 + i일 때 내려오기 시작해 세 틱에 바닥에 닿는다 */
float fxb_pillar(int i, int k);

/* ---- 1. 이긴 판정 (설계 초 te, ui/fx_end.h의 시간표 위) ----
 *  1.50~1.90  뜸: 바탕의 조명이 두 단계(4틱씩) 낮아진다. 단상은 그대로 밝다. 이기든 지든 같다(결과를 미리 알리지 않는다)
 *  1.90       터짐(이긴 판만): 한 틱 하얀 화면
 *  1.95~      금빛 바탕과 무지개 고리, 위에서 내려오는 빛 기둥 여섯(한 틱씩 늦게), 큰 "이겼어요!"가 두 틱에 한 글자씩,
 *             화면 위에서 별과 메달과 꽃가루가 쏟아지고 불꽃 고리 셋이 터진다. 이긴 사람이 단상에서 뛰고 시프봇이 환호한다
 *  2.90~3.00  여운: 모두 멈춘 채 남는다
 * 비긴 판(통과), 진 판, 관전자는 지금처럼 둔다 */
#define FXB_DIM1     1.50
#define FXB_DIM2     1.70
#define FXB_WIN_STOP 2.90
int fxb_win_on(const round_result_t *r);      /* 대당첨을 쓰는 판정인가: 보는 사람이 초파리를 이겼다 */
int fxb_dim_level(double te);                 /* 뜸의 어둡기(0, 1, 2). 공개 뒤에는 0 */
int fxb_win_k(double te);                     /* 공개 뒤 지난 틱(공개 전 -1) */
int fxb_win_flash(double te);                 /* 흰 장(공개 틱 하나) */
int fxb_win_motion(double te);                /* 움직임의 틱(FXB_WIN_STOP에서 멈춘다). 공개 전 -1 */

/* ---- 2. 1등 발표 (랭킹 단계의 처음, 숨은 보너스 공개 뒤) ----
 *  0~19틱    두구두구: 어두운 무대에 같은 높이의 단상(사람 수만큼)과 그 위의 사람, 머리 위에는 "?"(등수와 이름과 점수를
 *            숨긴다). 무대 앞 가운데의 북을 북채 둘이 번갈아 3틱마다 치고, "두구두구"가 한 타에 한 자씩 나온 뒤 친 차례의
 *            글자가 뛴다. 조명 둘이 양 끝에서 엇갈려 반대 끝까지 한 번 훑는다
 *  20~32틱   솟음: 단상이 함께 한 틱에 2칸씩 오르다 3등(24틱), 2등(27틱), 1등(31틱) 차례로 제 높이에서 멈추고 한 번
 *            튕긴다. 멈춘 단상에는 조명이 켜지고 제 빛깔과 등수, 사람 머리 위에 이름과 점수가 나온다. 북은 2틱마다, 26틱부터
 *            한 틱마다 치다가 1등이 멈추는 틱에 둘이 함께 치고 끝난다(fxb_drum_hit)
 *  33틱      쾅: 한 틱 하얀 화면
 *  34~      불이 들어온 밤 무대(이긴 판정의 금빛 바탕, 무지개 고리와 다른 장면): 남색에서 보라로 바뀌는 바탕, 양옆의 막,
 *            위에서 1등 단상으로 모이는 조명 줄기 셋(한 틱씩 늦게), 빛나는 1등 단상과 바닥. 1등이 두 배로 커져 뛴다,
 *            왕관, 큰 금빛 이름이 한 글자씩, 양옆의 트로피, 퍼지는 고리, 떨어지는 색종이와 불꽃 고리
 *  75틱      끝(3.75초). 그 뒤로는 랭킹 표. 서버의 랭킹 단계(FXB_RANK_MS, core/server.c가 쓴다)는 이 발표 뒤에도 표가
 *            3초 넘게 남는 길이다(숨은 보너스 공개가 있으면 서버가 그만큼 더 늘린다) */
#define FXB_CHAMP_TICKS 75
#define FXB_CHAMP_HIT   33
#define FXB_CHAMP_LEN   (FXB_CHAMP_TICKS * 0.05)
#define FXB_CHAMP_RISE  20                    /* 단상이 오르기 시작하는 틱(그 앞은 두구두구) */
#define FXB_RANK_MS     7150                  /* 서버의 랭킹 단계 길이(ms): 발표 3.75초 뒤 표가 3.4초 */
int   fxb_champ_tick(double t);               /* 장면이 뜬 뒤 t초의 틱. 장면 밖이면 -1 */
int   fxb_champ_flash(int c);
float fxb_slide(int c, int c0, int c1, float from, float to);   /* c0~c1틱에 from에서 to로 미끄러진다(앞뒤로 멈춤) */
float fxb_champ_sweep(int side, int c);       /* 북을 치는 동안 훑는 조명 side(0 왼쪽에서, 1 오른쪽에서)의 가로 자리 */
int   fxb_champ_stop(int place);              /* place등 단상이 다 올라 멈추는 틱 */
int   fxb_champ_step_top(int place, int c);   /* place등 단상의 위 끝(격자 줄, 작을수록 높다). c틱에 */
int   fxb_drum_hit(int c);                    /* c틱에 북채가 치는가: 0 아니다, 1 왼쪽, 2 오른쪽, 3 둘이 함께(마지막) */
int   fxb_drum_count(int c);                  /* 처음부터 c틱까지 친 수 */

typedef struct {
    int n;                           /* 참가자 수(1~3) */
    const char *name[3];             /* 점수가 큰 차례 */
    int total[3];
    int color[3];                    /* 자리 색 번호(0~2) */
    int me;                          /* 내 차례(관전자 -1) */
} art_champ_t;
/* 순위(같은 점수는 같은 등수). place[i]에 1부터 */
void fxb_places(const art_champ_t *v, int place[3]);
/* 발표 뒤의 밤 무대(이긴 판정의 금빛과 무지개 고리와 다른 장면)
 *   바탕은 위(u 0)의 깊은 남색에서 무대 바닥(u 1)의 보라로 은은하게 바뀐다. 무대 바닥은 FXB_CHAMP_FLOOR 칸 아래
 *   조명 줄기 셋: 화면 위의 서로 떨어진 등 (top_x, 0)에서 1등 단상의 (bot_x, FXB_CHAMP_FLOOR)로 살짝 기울어 내려온다.
 *   한 점에서 사방으로 퍼지는 줄은 없다. 없는 번호면 0 */
#define FXB_CHAMP_FLOOR 150
#define FXB_CHAMP_SPOTS 3
rgb_t fxb_champ_sky(float u);
int   fxb_champ_spot(int i, int *top_x, int *bot_x);
/* 그림이 너무 작으면(가로 960 미만) 그리지 않고 0을 돌려준다 */
int  art_champion(image_t *im, const art_champ_t *v, double t);

/* ---- 3. 숨은 보너스 "+20" (상마다 상이 들어온 뒤의 틱 k, ui/award_show.h) ----
 *  4~28틱  뜸: 아래 띠(이름과 누적 점수)가 어두워지고 조명 하나가 이름들 위를 한 칸씩 오가며 느려진다(머무는 틱
 *          4 -> 6 -> 9, 받는 사람 옆의 버금 후보에서 6틱 멈춤. 길은 award_show_path가 받는 사람으로 정한다)
 *  29틱    터짐(AWARD_SHOW_REVEAL): 조명이 받는 사람에 닿고 그 자리가 한 틱 밝게, 고리 둘이 퍼지고, 큰 "+20" 둘레에 고리,
 *          누적 점수 위로 "+20"이 떠오르고, 금빛 별과 메달이 그 자리에 쏟아지며 위 양옆에서 불꽃 고리가 터진다 */
#define FXB_AW_SWEEP 4
float fxb_award_beam(int k, float from, float to);    /* 한 방향으로 훑는 조명의 자리(FXB_AW_SWEEP부터 공개 틱까지) */
int   fxb_award_burst(int k);                          /* 터진 뒤 지난 틱(아직 -1) */
/* 글자 칸으로 그린 공개 화면(award_show)이 놓인 그림 위에 얹는다. cs는 캔버스 한 픽셀의 크기, (ox, oy)는 캔버스의 자리 */
void art_award_fx(image_t *im, const award_view_t *v, double t, int cs, int ox, int oy);

/* ---- 5. 보스 격파 (결정타 정지가 끝난 뒤 지난 ms) ----
 *  0       한 틱 하얀 화면
 *  0~      초파리 자리에서 고리 셋이 퍼지고 점 알갱이가 터진다, 큰 "격파!"가 한 글자씩, 금빛 별과 메달이 쏟아진다
 *  FXB_KO_MS 뒤에 결과 띠("초파리를 잡았다!")와 불꽃이 이어진다(큰 "격파!"는 그 위에 남는다) */
#define FXB_KO_MS 900
int  fxb_ko_flash(int e_ms);
/* (fx, fy)는 초파리의 자리(그림 픽셀). 모르면 음수 */
void fxb_ko_draw(image_t *im, int e_ms, float fx, float fy);

/* ---- 4. 콤보 단계의 하늘(언제 바뀌는지는 ui/fx_hud.h의 피버) ----
 * 10콤보 속도선(짙은 파랑, 흰 가로줄과 작은 구름이 오른쪽에서 왼쪽으로), 20콤보 밤하늘과 별똥별(달, 잔별, 반짝이는 큰 별,
 * 오른쪽 위에서 왼쪽 아래로 지나가는 별똥별), 30콤보 네온 전광판(짙은 보라, 화면 가장자리와 두 칸 둘레의 전구가 돈다).
 * 어두운 두 하늘(밤, 네온)에는 두 칸과 뇌 칸의 틀 바깥에 밝은 테 한 줄을 둘러 틀이 하늘에 묻히지 않게 한다 */
enum { FXB_SKY_SPEED = 1, FXB_SKY_NIGHT, FXB_SKY_NEON };
#define FXB_TWINKLE 8                /* 밤하늘의 큰 별이 반짝임을 바꾸는 틱 */
#define FXB_CHASE   4                /* 전광판의 전구가 한 칸 옮겨 가는 틱 */
int  fxb_twinkle(int i, int k);      /* i번째 큰 별이 하늘이 바뀐 뒤 k틱에 십자로 빛나는가 */
int  fxb_bulb(int i, int k);         /* i번째 전구가 k틱에 켜졌는가: 셋에 하나, FXB_CHASE틱마다 한 칸씩 돈다 */
/* 바탕(그림 크기가 바뀔 때만 그린다). frames는 밝은 테를 두를 틀의 바깥(x, y, w, h) n개(어두운 하늘에만). 모르는 하늘이면 0 */
int  fxb_combo_sky_base(px_t *p, int kind, const int (*frames)[4], int n);
/* 보스전 1페이즈(초파리 추격)의 바깥 바탕. 진행 화면, 규칙 카드와 카운트다운, 추격 판정이 같이 쓴다.
 * 위는 어두운 남보라, 아래는 검붉은 띠 위에 옅은 경고 빗금이 천천히 흐른다(tick마다, 깜빡임 없음).
 * danger(0~1)가 클수록(초파리가 내게 가까울수록) 붉고 짙어진다. frames가 있으면 그 틀들에 옅은 테를 두른다 */
void fxb_chase_backdrop(px_t *p, float danger, int tick, const int (*frames)[4], int n);
/* 바탕 위, 칸들 아래에 장마다. k는 하늘이 다 바뀐 뒤 지난 틱, panes는 두 칸 틀의 바깥(x, y, w, h) */
void fxb_combo_sky_fx(px_t *p, int kind, int k, const int panes[2][4]);

/* ---- 그리는 조각(격자 칸) ---- */
/* 큰 글자(픽셀 글꼴)를 가운데 cx, 위 y에 scale배로. k가 0 이상이면 두 틱에 한 글자씩 박힌다(fxb_letter_age).
 * 윤곽선 한 칸, 아래 그림자. 너비를 돌려준다(p가 NULL이면 재기만) */
int  fxb_word(px_t *p, int cx, int y, const char *s, int scale, int k, rgb_t top, rgb_t bot);
/* 글자마다 아래 절반이 무지개 색(shift만큼 돈다). k는 fxb_word와 같다(음수이면 한꺼번에 보인다) */
int  fxb_word_rainbow(px_t *p, int cx, int y, const char *s, int scale, int k, int shift);
void fxb_gold(px_t *p, float a);                                      /* 금빛 바탕 */
void fxb_arch(px_t *p, int cx, int cy, int r, int band, int cycle, float a);   /* 무지개 고리(띠 일곱) */
void fxb_beam(px_t *p, int cx, int w, int y0, int y1, rgb_t c, float a);       /* 세로 빛 기둥(가장자리가 흐리다) */
/* 쏟아지는 별, 메달, 꽃가루 n개. x0~x1에서, k틱 동안 떨어졌다(음수이면 그리지 않는다) */
void fxb_shower(px_t *p, int x0, int x1, int n, uint32_t seed, int k);
void fxb_burst(px_t *p, int cx, int cy, int age, rgb_t c);           /* 점 열둘의 불꽃 고리(8틱) */
void fxb_ring(px_t *p, int cx, int cy, int r, rgb_t c);              /* 굵기 한 칸의 원 고리 */
void fxb_trophy(px_t *p, int x, int y);                              /* 트로피 16x18 */

#endif
