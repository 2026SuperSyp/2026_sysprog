/* late.h : 마지막 10초 배율과 연장전의 규칙
 *
 * 마지막 10초: 미니게임의 남은 시간이 10초(LATE_TICKS틱) 아래로 내려간 뒤에 늘어난 점수에는 0.2배를 더 준다(1.2배).
 *  - 기준은 남은 시간이 정확히 10초일 때(그 틱을 돈 뒤)의 점수다. 그 뒤로 점수가 기준보다 높으면 그 차이의 0.2배를 더한다.
 *    기준보다 낮으면(막판에 점수를 잃었으면) 더하지도 빼지도 않는다. 잃은 점수를 키우지는 않는다.
 *  - 참가자와 초파리에 똑같이 붙인다. 앞서던 쪽의 우위를 지우지 않고, 막판에 따라붙는 쪽에 조금 더 기회를 준다.
 *  - 판이 10초 이하이면 처음부터가 마지막 10초이고 기준은 0점이다.
 *  - 스테이지 실행기(core/stage_host.c)가 틱마다 스테이지가 낸 점수에 붙여서 내보낸다. 그래서 진행 화면의 점수, 서버의
 *    콤보와 판정, 누적 점수, 랭킹 파일이 모두 같은 값을 본다. 소수점은 보낼 때 반올림한다(core/host_pipe.c의 lroundf,
 *    0.5는 0에서 먼 쪽으로).
 *  - 보이는 점수는 원래 점수가 1 늘면 늘 1 이상 는다(검사로 고정). 그래서 한 사람의 점수가 오르고 내린 순서는
 *    배율 때문에 바뀌지 않는다. 기준이 다른 두 쪽(사람과 초파리) 사이의 앞뒤는 바뀔 수 있다: 기준이 낮은 쪽이 막판에
 *    크게 오르면 그 몫에 0.2배가 더 붙는다.
 *  - 점수가 판이 끝날 때 정해지는 스테이지(stage_info_t의 score_at_end: 보트 탈출, 보스전 1페이즈의 추격)에는 붙이지 않는다.
 *    판 도중의 점수가 진짜 점수가 아니라 보여 주기용이기 때문이다. 거미줄 탈출도 이것을 켠다: 초파리보다 먼저 도착한
 *    쪽이 이기는 판인데, 배율은 늦게 도착할수록 더 붙어서 먼저 도착한 사람을 지게 만들었다.
 *  - 참가자가 모두 뛰지 않게 되어(탈락, 일찍 끝냄) 남은 시간을 빨리 감기 시작한 틱 뒤로 초파리가 얻은 점수에는 붙이지
 *    않는다(late_watch). 그때부터 사람은 점수를 더 얻을 수 없으니 배율의 혜택이 초파리에게만 갔다(파리채 피하기에서
 *    74 대 71로 이긴 판이 74 대 79로 졌다). 빨리 감기를 시작하는 때는 서버(core/server.c의 skip_check)와 같은 규칙이다:
 *    모두 더 할 일이 없거나 넘기기를 눌렀으면 그 틱, 넘길지 고르는 사람이 있으면 AUTO_SKIP_TICKS 뒤. 한 사람이라도 뛰고
 *    있으면 그대로다. 스테이지 실행기는 봇인지 모르므로 봇도 참가자로 센다(봇이 뛰는 동안은 그대로 붙는다).
 *
 * 연장전(core/server.c의 "연장전"): 미니게임 라운드가 끝났을 때 초파리와 점수가 같은 참가자는 판정 전에 같은 스테이지를
 * 처음부터 OT_TICKS(10초) 동안 다시 한다. 연장전에서 얻은 점수를 틱마다 견주어 한쪽이 1점이라도 앞서는 순간 정해진다
 * (ot_decide). 같은 틱에 같은 만큼 얻으면 계속한다. 시간이 다 되면 연장전의 끝 점수로 정하고, 그래도 같으면 지금까지의
 * 판정 규칙(같으면 사람이 이긴다)대로 사람이 이긴다(ot_final). */
#ifndef SSP_LATE_H
#define SSP_LATE_H

#include <stdint.h>
#include "stage.h"

#define LATE_TICKS 200           /* 마지막 10초의 틱 수 */
#define LATE_EXTRA 0.2f          /* 마지막 10초에 늘어난 점수에 더 주는 몫(1.2배) */
#define OT_TICKS   200           /* 연장전의 길이(10초) */
#define AUTO_SKIP_TICKS 60       /* 참가자가 모두 탈락한 뒤 이만큼(3초) 아무도 되살아나지 않으면 저절로 빨리 감는다 */

enum { OT_NONE = 0,              /* 연장전에 가지 않았다 */
       OT_WAIT,                  /* 연장전에서 아직 정해지지 않았다 */
       OT_WON, OT_LOST };

/* tick은 0부터 센 틱 번호다. 그 틱을 돈 뒤 남은 틱이 LATE_TICKS보다 적으면 1(마지막 10초 안) */
static inline int late_window(int tick, int n_ticks)
{
    return n_ticks - tick - 1 < LATE_TICKS;
}

/* 블라인드 막판: 미니게임의 마지막 5초(BLIND_TICKS틱) 동안 진행 화면은 초파리의 점수와 점수 차이를 가린다(명찰은 "???",
 * 점수 차이 딱지와 "역전!", "추월당함!"은 쉬고, 글자 칸 화면의 줄다리기 막대는 가운데를 회색으로 덮는다). 내 점수와 다른
 * 참가자의 점수는 그대로 보인다. 누가 앞섰는지는 판정 화면에서 처음 드러난다. 점수 규칙은 바뀌지 않는다(보이기만 한다).
 *  - ticks_left는 그 틱을 돈 뒤 남은 틱(진행 화면의 hud_t와 같다). 남은 틱이 BLIND_TICKS보다 적으면 가린다.
 *  - 연장전(OT_TICKS 길이로 다시 띄운다)은 가리지 않는다: 두 점수가 크게 보여야 하는 판이다. 스테이지 프로세스는 연장전인지
 *    모르므로 판 길이로 가른다(보통 판은 400틱). 클라이언트는 연장전인지도 따로 본다.
 *  - 음식 골라 먹기와 플래핑 플라이는 칸 안에 점수를 직접 쓰므로 같은 조건으로 초파리 칸의 점수를 "?"로 쓴다. */
#define BLIND_TICKS 100          /* 블라인드 막판의 틱 수(5초) */

static inline int blind_window(int ticks_left, int n_ticks)
{
    return n_ticks > OT_TICKS && ticks_left >= 0 && ticks_left < BLIND_TICKS;
}

/* 골든 타임: 미니게임 라운드마다 한 번, 판 도중의 무작위 때에 3초(GOLD_TICKS틱) 동안 늘어난 점수를 두 배로 친다.
 *  - 참가자와 초파리에 똑같이 붙는다. 그 3초 동안 늘어난 만큼(창 바로 앞 틱의 점수가 기준)을 한 번 더 더한다. 줄었으면
 *    더하지도 빼지도 않는다(마지막 10초와 같은 규칙). 창이 끝나면 더한 몫은 그대로 남는다.
 *  - 때는 서버가 뽑는다: 보통 라운드의 스테이지를 띄울 때 그 라운드의 씨앗에서 뽑은 수를 --gold=로 넘기고, 스테이지 실행기가
 *    판 길이에 맞춰 시작 틱을 고른다(gold_pick). 창은 판의 GOLD_FROM_PCT% 뒤에 시작해 마지막 10초가 시작되기 전에 끝난다
 *    (20초 판이면 4.0~7.0초에 시작). 그래서 마지막 10초 배율과 블라인드 막판과 겹치지 않는다(검사로 고정).
 *  - 연장전, 보스전 1페이즈(추격), 판 길이를 정해 띄운 검사 판에는 없다(서버가 --gold를 넘기지 않는다). 점수가 판 끝에
 *    정해지는 스테이지(score_at_end)에도 붙이지 않는다. 남은 시간을 빨리 감기 시작한 뒤로 초파리가 얻은 점수에도 붙이지 않는다.
 *  - 스테이지 실행기(core/stage_host.c)가 마지막 10초 배율을 붙인 뒤에 더한다. 화면, 콤보, 판정, 누적 점수가 같은 값을 본다.
 *  - 진행 화면에는 화면 메시지의 머리(frame_head_t의 pad)로 알린다: 1초 전부터 FRAME_PAD_GOLD_SOON, 창 동안 FRAME_PAD_GOLD.
 *    1초 전에는 "?"가 뜨고, 창 동안 칸의 틀이 금빛이 되고 "골든 타임!"이 위 띠를 가로지른다(ui/play_hd.c, ui/fx_hud.c). */
#define GOLD_TICKS    60         /* 골든 타임의 길이(3초) */
#define GOLD_SOON     20         /* 미리 알리는 틱 수(1초) */
#define GOLD_FROM_PCT 20         /* 판의 이 몫(%) 뒤에 시작한다 */

/* 판 길이 n_ticks에서 서버가 뽑은 수 r로 고른 시작 틱. 넣을 자리가 없으면(짧은 판) -1 */
static inline int gold_pick(uint32_t r, int n_ticks)
{
    int lo = n_ticks * GOLD_FROM_PCT / 100, hi = n_ticks - LATE_TICKS - GOLD_TICKS;   /* 창의 끝이 마지막 10초 앞이다 */
    if (lo < GOLD_SOON) lo = GOLD_SOON;
    if (hi < lo) return -1;
    return lo + (int)(r % (uint32_t)(hi - lo + 1));
}

typedef struct {
    int at;                                  /* 창의 첫 틱. 없으면 -1 */
    float base[STAGE_MAX_PLAYERS], fly_base; /* 창 바로 앞 틱의 원래 점수 */
    float extra[STAGE_MAX_PLAYERS], fly_extra;   /* 더 주는 몫 */
} gold_t;

static inline void gold_reset(gold_t *g, int at) { *g = (gold_t){ .at = at }; }

/* 그 틱이 창 안이면 1 */
static inline int gold_window(const gold_t *g, int tick) { return g->at >= 0 && tick >= g->at && tick < g->at + GOLD_TICKS; }

/* 그 틱이 창 바로 앞 GOLD_SOON틱 안이면 1 */
static inline int gold_soon(const gold_t *g, int tick) { return g->at >= 0 && tick >= g->at - GOLD_SOON && tick < g->at; }

/* 틱마다 그 틱을 돈 뒤의 원래 점수(raw)로 부른다. fly_stop이면 초파리의 몫은 더 늘리지 않는다(빨리 감기 시작 뒤) */
static inline void gold_note(gold_t *g, int tick, const stage_result_t *raw, int fly_stop)
{
    if (g->at < 0 || tick >= g->at + GOLD_TICKS) return;
    if (tick < g->at) {
        for (int p = 0; p < STAGE_MAX_PLAYERS; p++) g->base[p] = raw->score[p];
        g->fly_base = raw->fly_score;
        return;
    }
    for (int p = 0; p < STAGE_MAX_PLAYERS; p++) {
        float d = raw->score[p] - g->base[p];
        g->extra[p] = d > 0.0f ? d : 0.0f;
    }
    if (!fly_stop) { float d = raw->fly_score - g->fly_base; g->fly_extra = d > 0.0f ? d : 0.0f; }
}

/* 보내는 점수에 더 주는 몫을 더한다(마지막 10초 배율을 붙인 뒤에) */
static inline void gold_apply(const gold_t *g, stage_result_t *r)
{
    for (int p = 0; p < STAGE_MAX_PLAYERS; p++) r->score[p] += g->extra[p];
    r->fly_score += g->fly_extra;
}

/* 기준(base)보다 늘어난 만큼에 LATE_EXTRA배를 더한 점수 */
static inline float late_score(float score, float base)
{
    return score > base ? score + LATE_EXTRA * (score - base) : score;
}

typedef struct {
    int on;                              /* 0이면 붙이지 않는다(점수가 판 끝에 정해지는 스테이지) */
    float base[STAGE_MAX_PLAYERS];       /* 참가자마다의 기준 */
    float fly_base;
    int out_since;                       /* 모두 뛰지 않게 된 첫 틱. 뛰는 사람이 있으면 -1 */
    int cut_tick;                        /* 빨리 감기를 시작한 틱(그 틱까지는 평소대로). 아직이면 -1 */
    float fly_cut;                       /* 그 틱의 초파리 원래 점수 */
} late_t;

static inline void late_reset(late_t *l, int on)
{
    *l = (late_t){ .on = on, .out_since = -1, .cut_tick = -1 };
}

/* 틱마다 부른다. playing: 그 틱을 돈 뒤 뛰는 중(STAGE_PLAYING)인 참가자 수. undecided: 탈락(STAGE_DOWN)해 넘기기를
 * 아직 누르지 않은 참가자 수. fly_raw: 그 틱의 초파리 원래 점수. 빨리 감기를 시작하는 틱이면 적는다(되돌리지 않는다) */
static inline void late_watch(late_t *l, int tick, int playing, int undecided, float fly_raw)
{
    if (l->cut_tick >= 0) return;
    if (playing > 0) { l->out_since = -1; return; }
    if (l->out_since < 0) l->out_since = tick;
    if (undecided > 0 && tick - l->out_since < AUTO_SKIP_TICKS) return;
    l->cut_tick = tick;
    l->fly_cut = fly_raw;
}

/* 틱마다 부른다. 마지막 10초 전의 틱이면 그 틱의 원래 점수를 기준으로 적는다. 창 안에서는 아무것도 하지 않는다 */
static inline void late_note(late_t *l, int tick, int n_ticks, const stage_result_t *raw)
{
    if (late_window(tick, n_ticks)) return;
    for (int p = 0; p < STAGE_MAX_PLAYERS; p++) l->base[p] = raw->score[p];
    l->fly_base = raw->fly_score;
}

/* 그 틱이 마지막 10초 안이면 r의 점수(참가자와 초파리 모두)에 배율을 붙인다 */
static inline void late_apply(const late_t *l, int tick, int n_ticks, stage_result_t *r)
{
    if (!l->on || !late_window(tick, n_ticks)) return;
    for (int p = 0; p < STAGE_MAX_PLAYERS; p++) r->score[p] = late_score(r->score[p], l->base[p]);
    float fly = r->fly_score;
    if (l->cut_tick < 0 || tick <= l->cut_tick) {
        r->fly_score = late_score(fly, l->fly_base);
    } else if (late_window(l->cut_tick, n_ticks)) {
        /* 마지막 10초 안에서 빨리 감기 시작: 그 틱까지 는 몫에만 붙이고, 그 뒤에 는 몫은 그대로 더한다 */
        float c = l->fly_cut;
        r->fly_score = late_score(fly < c ? fly : c, l->fly_base) + (fly > c ? fly - c : 0.0f);
    }
    /* 마지막 10초 전에 빨리 감기 시작: 초파리에는 붙이지 않는다 */
}

/* 연장전의 한 틱: 연장전에서 얻은 점수(my_gain, fly_gain)로 정한다. 정해지지 않았으면 OT_WAIT */
static inline int ot_decide(int my_gain, int fly_gain)
{
    return my_gain > fly_gain ? OT_WON : (my_gain < fly_gain ? OT_LOST : OT_WAIT);
}

/* 연장전이 끝날 때까지 정해지지 않았다: 끝 점수로 정하고, 같으면 사람이 이긴다 */
static inline int ot_final(int my_gain, int fly_gain)
{
    return my_gain >= fly_gain ? OT_WON : OT_LOST;
}

#endif
