/* 초파리 추격(stages/run)의 할 일 알림이 "이대로 하면 산다"인지 본다.
 * 알림만 보고 그대로 따라 하는 사람을 여러 판 돌린다: 알림이 보여 주는 키를 "지금"이 되는 틱에(반은 "1"이 뜨자마자 일찍)
 * 누르고 그 밖에는 아무것도 하지 않는다. 이 사람은 어떤 씨앗, 어떤 구간(빨라진 뒤), 어떤 차선에서도 장애물에 걸리면 안 된다.
 * 초파리는 늘 바로 뒤(거리 6)에서 같이 달린다고 두어 깨끗이 넘겨 멀어지기(pass_gain)도 함께 겪게 한다(물리는 것은 보지 않는다).
 * 걸린 경우는 장애물 종류와 누르는 방식으로 나누어 적는다 */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"     /* 스테이지 약속의 함수는 쓰지 않는 인자를 받는다 */
#include "stages/run/run.c"
#pragma GCC diagnostic pop
#include "core/cfg.h"
#include "t.h"

#define GAMES 400

int main(void)
{
    cfg_load("stages/run/config.ini");
    static const char *const KIND[4] = { "기둥(옆으로)", "가로대(점프)", "들보(숙이기)", "끈끈이" };
    int hits[4][2] = { { 0 } }, games_hit = 0, shown = 0;
    for (int g = 0; g < GAMES; g++) {
        int early = g & 1;                                   /* 0: "지금"에 누름, 1: "1"이 뜨자마자 누름 */
        stage_ctx_t ctx = { .n_players = 1, .seed = (uint32_t)(g / 2 + 1), .n_ticks = 600 };
        tick_no = 0;
        stage_start(&ctx);
        runner_t *r = &pl[0];
        int hit_here = 0, last_stumble = r->stumble_until;
        for (int t = 0; t < ctx.n_ticks && r->alive; t++) {
            cue_t q;
            int ph = cue_phase(r, &q);
            if (ph) shown++;
            int want = early ? (ph == 1 || ph == 4) : ph == 4;
            if (want && r->nq == 0) {
                int key = q.act == ACT_JUMP ? SK_UP : (q.act == ACT_SLIDE ? SK_DOWN : (q.left ? SK_LEFT : SK_RIGHT));
                stage_input(0, key, 0.0);
            }
            take_buffered(r);
            run_one(r, 0);
            fz = r->z - 6.0f;                                /* 초파리는 바로 뒤에서 같이 달린다 */
            if (r->stumble_until != last_stumble) {          /* 이번 틱에 걸렸다 */
                int k = r->next_ob - 1;
                hits[k >= 0 ? ob[k].kind : 0][early]++;
                if (!hit_here) printf("  씨앗 %u(%s): 틱 %d에 %s에 걸림(차선 %d, 막힌 차선 %d)\n", ctx.seed, early ? "일찍" : "지금", tick_no,
                                      KIND[k >= 0 ? ob[k].kind : 0], r->lane, k >= 0 ? ob[k].lanes : -1);
                hit_here = 1;
                last_stumble = r->stumble_until;
            }
            tick_no++;
        }
        games_hit += hit_here;
    }
    printf("  알림을 따라 한 %d판 가운데 걸린 판 %d. 걸린 수(지금/일찍): ", GAMES, games_hit);
    for (int k = 0; k < 4; k++) printf("%s %d/%d  ", KIND[k], hits[k][0], hits[k][1]);
    printf("\n");
    T_CHECK(shown > 0);
    T_EQ_INT(games_hit, 0);

    /* 머리 위 알림 한 덩이(숫자나 "지금!", 키, 동그라미)는 어느 차선에서도 칸 안, 가장자리 경보 테의 안쪽에 든다.
     * 머리의 가로 자리가 칸 밖까지 어디에 있든(모든 차선과 차선을 옮기는 중을 덮는다), 알림의 모든 꼴에 대해 본다 */
    {
        const cue_t kinds[5] = { { 0, ACT_JUMP, 0, 0, 0.0f, 0 }, { 0, ACT_SLIDE, 0, 0, 0.0f, 0 }, { 0, ACT_SIDE, 1, 0, 0.0f, 0 },
                                 { 0, ACT_SIDE, 0, 1, 0.0f, 0 }, { 0, ACT_SIDE, 1, 1, 0.0f, 0 } };
        int out = 0;
        for (int cx = -30; cx < PANE_W + 30; cx++)
            for (int k = 0; k < 5; k++)
                for (int now = 0; now < 2; now++)
                    for (int pop = 0; pop < 2; pop++) {
                        cue_geo_t gg = cue_geo(cx, &kinds[k], now, pop);
                        if (gg.x0 < CUE_MARGIN || gg.x1 > PANE_W - 1 - CUE_MARGIN) out++;
                        if (gg.text_x - 1 < CUE_MARGIN) out++;
                    }
        T_EQ_INT(out, 0);
        cue_geo_t mid = cue_geo(PANE_W / 2, &kinds[0], 1, 0);     /* 가운데 차선에서는 거의 옮기지 않는다 */
        T_CHECK(abs(mid.cx - PANE_W / 2) <= 3);
        mid = cue_geo(PANE_W / 2, &kinds[0], 0, 0);
        T_EQ_INT(mid.cx, PANE_W / 2);
    }
    T_DONE();
}
