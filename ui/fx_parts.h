/* fx_parts.h : 칸 안 손맛의 알갱이, 의성어, 자국 (코어 전용, ui/fx_parts.c)
 *
 *   알갱이   64칸짜리 고정 배열 하나. 틀 넷: 타격 불꽃(spark), 득점 팝(pop), 먼지(dust), 색종이(confetti).
 *            알갱이 하나는 태어난 틱, 처음 자리와 속도, 수명만 적고, 지금 모습은 나이로 다시 셈한다(같은 틱을 여러 번
 *            그려도, 틱을 건너뛰어도 같다). 이펙트 하나는 3~8틱 안에 "번쩍 -> 터짐 -> 치움"으로 끝나고, 가장 크고 밝은
 *            때는 수명의 앞 4분의 1 안이다. 순수한 흰색은 태어난 틱에만 쓰고, 틀마다 주된 색이 하나다.
 *            흩는 값은 사건마다 정한 씨앗의 난수다(게임의 난수와 따로다)
 *   의성어   큰 사건에 "탁!", "쾅!" 같은 짧은 글자를 판 없이 외곽선 글자로 4~6틱. 화면에 한 번에 하나만
 *   자국     맞은 자리 밑의 바닥에 남기는 금. 칸마다 10개까지(넘으면 오래된 것부터 지운다), 라운드가 바뀌면 지운다.
 *            찍을 때 그 자리의 바탕 색을 적어 두고, 그 색이 그대로인 칸에만 그린다(지나가는 것에 가려지고, 바닥이
 *            흘러가면 사라진다). 몇 틱 동안 바뀌지 않은 바닥에만 찍는다 */
#ifndef SSP_FX_PARTS_H
#define SSP_FX_PARTS_H

#include "ui/arcade.h"

/* ---- 알갱이 ---- */
enum { FXQ_SPARK, FXQ_POP, FXQ_DUST, FXQ_CONFETTI, FXQ_PRESETS };
#define FXQ_POOL     64
#define FXQ_MAX_LIFE 8
void fxq_reset(void);
/* 틀 하나를 (x, y)(칸 기준)에서 터뜨린다. tier는 세기(1~3): 알갱이 수, 크기, 수명이 늘어난다. pane은 칸 번호(그릴 때 고른다).
 * 넣은 알갱이 수를 돌려준다. 배열이 차면 오래된 것부터 덮는다 */
int  fxq_emit(int preset, int tier, int pane, float x, float y, int tick, uint32_t seed);
int  fxq_count(int preset, int tier);        /* 그 틀과 세기가 내는 알갱이 수 */
int  fxq_life(int preset, int tier);         /* 그 틀과 세기의 수명(틱) */
int  fxq_alive(int tick);                    /* 그 틱에 살아 있는 알갱이 수 */
/* 알갱이 i의 그 틱의 모습: 자리(칸 기준), 크기(칸), 색. 살아 있지 않으면 0 */
int  fxq_look(int i, int tick, int *x, int *y, int *w, int *h, rgb_t *c);
int  fxq_pane(int i);                        /* 알갱이 i가 속한 칸. 비어 있으면 -1 */
/* 그 칸의 알갱이를 그린다. (ox, oy)는 칸의 왼쪽 위(격자). 칸 밖은 자른다 */
void fxq_draw(px_t *p, int pane, int ox, int oy, int tick);

/* ---- 의성어 ---- */
enum { FXQ_W_TAK, FXQ_W_KWANG, FXQ_W_GULP, FXQ_W_YUCK, FXQ_WORDS };   /* 탁! 쾅! 꿀꺽! 웩! */
#define FXQ_WORD_LIFE 5
const char *fxq_word_text(int w);
/* 띄워도 되는가: 초파리 칸의 말은 뇌 칸 이름표(hud->fly_say)가 떠 있으면 띄우지 않는다(같은 순간 두 말이 뜨지 않게) */
int  fxq_word_ok(int pane_is_fly, const char *fly_say);
void fxq_word(int pane, int x, int y, int w, int tick);   /* (x, y)는 칸 기준, 글자의 오른쪽 아래(칸 안으로 당긴다) */
int  fxq_word_h(int w);                      /* 의성어 글자의 높이(떠오르는 칸까지, 격자 칸) */
/* 의성어가 쓰는 줄(아래 끝 y, 높이 th)이 금지 줄(도장의 띠, 부활 안내)과 겹치면 그 아래로, 아래에 자리가 없으면 위로
 * 옮긴 아래 끝을 돌려준다. 도장과 의성어가 서로 다른 줄을 쓴다 */
typedef struct { int y0, y1; } fxq_rows_t;
int  fxq_word_fit(int y, int th, const fxq_rows_t *ban, int n);
void fxq_word_draw(px_t *p, int pane, int ox, int oy, int tick);
int  fxq_word_live(int tick);                /* 그 틱에 떠 있는 의성어(없으면 -1) */

/* ---- 자국 ---- */
#define FXQ_DECALS 10                        /* 칸마다의 한도 */
#define FXQ_STILL  6                         /* 이만큼(틱) 바뀌지 않은 바닥에만 찍는다 */
void fxq_decal_reset(void);
/* 칸 그림 c를 틱마다 본다(바닥이 가만히 있는지 센다). slot은 0(내 칸) 또는 1(초파리 칸) */
void fxq_still_step(int slot, const canvas_t *c, int tick);
/* 대상의 발밑(cx, foot)부터 아래로 바닥을 찾아 자국을 찍는다. 찍었으면 1 */
int  fxq_decal_add(int slot, const canvas_t *c, int cx, int foot, int tick);
int  fxq_decal_count(int slot);
/* 그 칸의 자국을 (ox, oy)에 그린다. shown은 지금 보이는 칸 그림(바탕 색이 그대로인 곳에만 그린다) */
void fxq_decal_draw(px_t *p, int slot, int ox, int oy, const canvas_t *shown);
/* 자국 하나가 칸의 (x, y)를 덮는가(검사용): 덮으면 1과 색 */
int  fxq_decal_at(int slot, const canvas_t *shown, int x, int y, rgb_t *c);

#endif
