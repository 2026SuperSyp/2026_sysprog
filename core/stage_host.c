/* 스테이지 실행기. 스테이지의 함수들을 부르는 루프는 여기 하나뿐이다. */
#include "core/host.h"
#include "core/cfg.h"
#include "core/late.h"
#include "core/log.h"
#include "protocol.h"
#include "ui/ui_internal.h"

#include <stdio.h>
#include <string.h>

#define MAX_INPUTS 64

/* 마우스를 쓰지 않는 스테이지는 stage_pointer를 만들지 않아도 된다. 그때는 이것이 쓰인다. */
__attribute__((weak)) void stage_pointer(int player, int x, int y, int pressed)
{
    (void)player; (void)x; (void)y; (void)pressed;
}

/* 탈락이 없는 스테이지는 stage_state를 만들지 않아도 된다. 그때는 모두가 판 내내 뛰는 중이다. */
__attribute__((weak)) int stage_state(int player)
{
    (void)player;
    return STAGE_PLAYING;
}

/* 스테이지가 엉뚱한 값을 돌려줘도 뛰는 중으로 친다(넘기기가 잘못 켜지지 않게) */
static int state_of(int player)
{
    int s = stage_state(player);
    return (s == STAGE_DONE || s == STAGE_DOWN) ? s : STAGE_PLAYING;
}

static int fly_mismatch;
int host_fly_mismatch(void) { return fly_mismatch; }

static float fly_raw_end;        /* 판 끝의 초파리 원래 점수(마지막 10초 배율과 골든 타임을 붙이기 전) */
float host_fly_raw(void) { return fly_raw_end; }

static int gold_bits;            /* 이 틱의 골든 타임 알림(FRAME_PAD_GOLD_*). 앞단이 화면 머리에 싣는다 */
int host_gold_bits(void) { return gold_bits; }

static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

int host_play(const host_opts_t *o, host_frontend_t *fe, stage_result_t *final)
{
    static stage_ctx_t ctx;            /* 스테이지가 포인터를 들고 있어도 되게 static으로 둔다 */
    int n = clampi(o->n_players, 1, STAGE_MAX_PLAYERS);
    char path[300];

    snprintf(path, sizeof path, "%s/config.ini", o->stage_dir);
    cfg_load(path);
    ui_set_stage_dir(o->stage_dir);
    brain_host_wander(cfg_get_opt("brain_wander", 0.0f));   /* 자발적 좌우 움직임(진짜 뇌). 게임의 config.ini에서 */
    brain_host_reset(o->seed, o->brain);
    fx_reset();
    fly_mismatch = 0;
    fly_raw_end = 0.0f;

    canvas_t *fly = canvas_new(PANE_W, PANE_H);
    canvas_t *fly_check = canvas_new(PANE_W, PANE_H);
    canvas_t *panes[STAGE_MAX_PLAYERS] = {0};
    for (int p = 0; p < n; p++) panes[p] = canvas_new(PANE_W, PANE_H);

    ctx.n_players = n;
    ctx.seed = o->seed;
    ctx.n_ticks = o->n_ticks;
    ctx.duration = (float)(o->n_ticks * STAGE_TICK_DT);
    ctx.speed = 1.0f;
    stage_start(&ctx);

    stage_result_t res;
    /* 마지막 10초 배율(core/late.h): 스테이지가 낸 점수에 여기서 붙인다. 앞단(서버로 가는 화면과 결과, 터미널, 봇)이
     * 모두 붙인 점수를 받는다. 점수가 판 끝에 정해지는 스테이지에는 붙이지 않는다 */
    late_t late;
    late_reset(&late, !stage_info()->score_at_end);
    /* 골든 타임(core/late.h): 서버가 --gold=로 뽑은 수를 넘긴 보통 라운드에만. 점수가 판 끝에 정해지는 스테이지에는 없다 */
    gold_t gold;
    gold_reset(&gold, o->gold_on && !stage_info()->score_at_end ? gold_pick(o->gold_r, o->n_ticks) : -1);
    gold_bits = 0;
    uint8_t skip[STAGE_MAX_PLAYERS] = {0};       /* 뛰는 중이 아닌 참가자가 "넘기기"(스페이스)를 눌렀다 */
    uint8_t state[STAGE_MAX_PLAYERS] = {0};
    for (int tick = 0; tick < o->n_ticks; tick++) {
        /* 1. 입력. 같은 참가자의 같은 키는 한 틱에 한 번만 넘긴다. */
        host_input_t in[MAX_INPUTS];
        int n_in = fe->inputs ? fe->inputs(fe, tick, in, MAX_INPUTS) : 0;
        unsigned seen[STAGE_MAX_PLAYERS] = {0};
        double t = tick * STAGE_TICK_DT;
        for (int i = 0; i < n_in; i++) {
            int p = in[i].player;
            if (p < 0 || p >= n) continue;
            if (in[i].is_pointer) {
                stage_pointer(p, clampi(in[i].x, 0, PANE_W - 1), clampi(in[i].y, 0, PANE_H - 1),
                              in[i].pressed ? 1 : 0);
            } else if (in[i].key > SK_NONE && in[i].key <= SK_REVIVE) {
                if (seen[p] & (1u << in[i].key)) continue;
                seen[p] |= 1u << in[i].key;
                /* 뛰는 중이 아닌 참가자의 스페이스는 스테이지로 가지 않는다. "남은 시간 넘기기"다 */
                if (in[i].key == SK_ACT && state_of(p) != STAGE_PLAYING) { skip[p] = 1; continue; }
                stage_input(p, in[i].key, t);
            }
        }

        /* 2~4. 뇌 값을 고정하고, 한 틱을 돌리고, 자극을 확정해 뇌를 전진시킨다. */
        brain_host_begin_tick();
        stage_tick(STAGE_TICK_DT);
        brain_host_end_tick();

        /* 이 틱의 원래 점수. 아래의 그리기 횟수(0일 수도 있다)와 무관하게 한 번 읽어 배율과 골든 타임의 기준으로 쓴다 */
        stage_result_t raw;
        memset(&raw, 0, sizeof raw);
        stage_result(&raw);
        late_note(&late, tick, o->n_ticks, &raw);   /* 마지막 10초 전의 틱에서만 적는다 */

        /* 5~6. 점수를 읽고 그린다. */
        memset(&res, 0, sizeof res);
        for (int d = 0; d < o->draws_per_tick; d++) {
            memset(&res, 0, sizeof res);
            stage_result(&res);
            fx_set_in_draw(1);
            for (int p = 0; p < n; p++) {
                canvas_t *f = (p == 0) ? fly : fly_check;
                ui_clear(f, C_BG);
                ui_clear(panes[p], C_BG);
                stage_draw(p, f, panes[p]);
                if (p > 0 && memcmp(fly->px, fly_check->px, (size_t)PANE_W * PANE_H) != 0) {
                    fly_mismatch = 1;
                    log_warn_once("fly-mismatch", "초파리 칸의 그림이 참가자마다 다릅니다. fly에는 모두에게 같은 그림을 그려야 합니다");
                }
            }
            fx_set_in_draw(0);
        }
        float fly_raw = raw.fly_score;
        if (gold.at >= 0)                       /* 골든 타임의 몫을 센다. 빨리 감기 시작 뒤로 초파리가 얻은 것은 세지 않는다 */
            gold_note(&gold, tick, &raw, late.cut_tick >= 0 && tick > late.cut_tick);
        late_apply(&late, tick, o->n_ticks, &res);
        gold_apply(&gold, &res);                /* 마지막 10초 배율을 붙인 뒤에 더한다(창은 그보다 앞에서 끝난다) */
        gold_bits = (gold_soon(&gold, tick) ? FRAME_PAD_GOLD_SOON : 0) | (gold_window(&gold, tick) ? FRAME_PAD_GOLD : 0);
        if (o->draws_per_tick > 0) {
            fx_apply(PANE_FLY, fly);
            for (int p = 0; p < n; p++) fx_apply(p, panes[p]);
        }

        /* 참가자의 상태. 되살아나 다시 뛰는 사람의 "넘기기"는 지운다 */
        int playing = 0, undecided = 0;
        for (int p = 0; p < n; p++) {
            int s = state_of(p);
            if (s == STAGE_PLAYING) skip[p] = 0;
            state[p] = (uint8_t)(s | (skip[p] ? HOST_SKIP : 0));
            playing += s == STAGE_PLAYING;
            undecided += s == STAGE_DOWN && !skip[p];
        }
        /* 모두 뛰지 않게 되어 남은 시간을 빨리 감기 시작하면 그 뒤로 초파리가 얻은 점수에는 배율을 붙이지 않는다(core/late.h) */
        late_watch(&late, tick, playing, undecided, fly_raw);

        /* 7. 앞단으로 넘긴다. 8. 이펙트의 남은 시간을 줄인다. */
        if (fe->frame) fe->frame(fe, tick, fly, panes, &res, state);
        fx_tick();
    }

    memset(final, 0, sizeof *final);
    stage_result(final);
    fly_raw_end = final->fly_score;
    late_apply(&late, o->n_ticks - 1, o->n_ticks, final);       /* 마지막 틱은 늘 마지막 10초 안이다 */
    gold_apply(&gold, final);
    gold_bits = 0;

    canvas_free(fly);
    canvas_free(fly_check);
    for (int p = 0; p < n; p++) canvas_free(panes[p]);
    return 0;
}
