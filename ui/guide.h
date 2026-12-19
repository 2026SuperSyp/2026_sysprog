/* 준비 안내: 지금 무엇을 누르면 다음으로 가는지 한 줄로 알린다. 규칙 카드(ui/card_hd.c), 로비(ui/art.c),
 * 글자 칸의 로비(core/default_screens.c)가 같이 쓴다. 문구만 고르고 그리지는 않는다(tests/test_guide.c가 본다).
 *
 * 키를 눌러야 하면 key에 키 이름("SPACE", "R")이 있고 say는 그 뒤에 이어 쓰는 말(조사부터: "를 눌러 준비해요!")이다.
 * 그림 화면은 키를 자판 그림으로, 글자 칸은 키 이름을 그대로 붙여 "SPACE를 눌러 준비해요!"로 쓴다. 키가 없으면
 * say만 쓴다. sub는 그 밑의 작은 한 줄이다(없으면 빈 글).
 *
 * 규칙(서버 core/server.c를 따른다)
 *   로비      SPACE가 준비(다시 누르면 취소), 방장의 R이 시작. 앉은 사람이 모두 준비해야 시작한다. 혼자여도 준비하고
 *             R을 누르면 시작한다
 *   규칙 카드 이번 판에 뛰는 사람이 모두 SPACE를 누르면 시작한다. 누르지 않은 사람이 있어도 60초가 지나면 시작한다 */
#ifndef SSP_UI_GUIDE_H
#define SSP_UI_GUIDE_H

enum {
    GUIDE_NONE,                      /* 보일 것이 없다 */
    GUIDE_PRESS,                     /* 내가 눌러야 한다: 눈에 띄게(밝기가 천천히 오르내린다) */
    GUIDE_DONE,                      /* 내 할 일은 끝났다(초록) */
    GUIDE_WAIT,                      /* 남을 기다린다(흐리게) */
};

typedef struct {
    int tone;                        /* GUIDE_* */
    const char *key;                 /* 자판 그림에 쓸 키 이름. 없으면 NULL */
    char say[64];
    char sub[96];
} guide_t;

/* 규칙 카드. playing: 이번 판에 내가 뛴다(아니면 관전), ready: 내가 SPACE를 눌렀다, n_done/n_play: 뛰는 사람 가운데 누른 수와
 * 모두의 수, auto_secs: 저절로 시작할 때까지 남은 초(모르면 0. 20초 이하일 때만 sub에 적는다) */
guide_t guide_card(int playing, int ready, int n_done, int n_play, int auto_secs);

/* 로비. seated: 내가 자리에 앉아 있다(관전자면 0), ready: 내가 준비했다, host: 내가 방장이다,
 * n_ready/n_seats: 앉은 사람 가운데 준비한 수와 모두의 수 */
guide_t guide_lobby(int seated, int ready, int host, int n_ready, int n_seats);

/* 글자 칸에 쓸 한 줄: 키 이름과 say를 붙인다("SPACE를 눌러 준비해요!") */
void guide_text(const guide_t *g, char *out, int cap);

/* 눌러야 할 때 눈길을 끄는 밝기(0~1). 1.6초에 한 번 천천히 오르내리고(빠른 깜빡임이 아니다), 다시 그릴 양이 적게
 * 다섯 단계로 끊는다 */
float guide_pulse(double t);

#endif
