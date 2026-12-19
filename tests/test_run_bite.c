/* 초파리 추격(stages/run)에서 물리는 장면을 본다. 그리기만 보고 판정과 점수는 보지 않는다.
 *   - 덮치는 초파리는 물린 화면부터 조금씩 다가가 BITE_TICKS째 화면에 올라탈 자리에 닿고, 그때 뛰어오른 높이는 0이다
 *   - 물린 사람의 칸은 WATCH_TICKS 동안 자기 자리를 보여 주고, 그 뒤에 살아 있는 사람을 따라간다(아무도 없으면 자기)
 *   - 물린 뒤에도 내 칸에 내 캐릭터(옷 색)와 초파리의 몸이 보인다(캐릭터가 사라지지 않는다). 배경 셋 모두
 *   - 정면 구도의 좌우는 화면 기준이다: 왼쪽 차선(A로 가는 쪽)의 장애물 표시는 화면 왼쪽에 칠해진다 */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"     /* 스테이지 약속의 함수는 쓰지 않는 인자를 받는다 */
#include "stages/run/run.c"
#pragma GCC diagnostic pop
#include "ui/ui_internal.h"
#include "t.h"

static int count(const canvas_t *cv, color_t a, color_t b)
{
    int n = 0;
    for (int i = 0; i < cv->w * cv->h; i++) n += cv->px[i] == a || cv->px[i] == b;
    return n;
}

int main(void)
{
    /* 덮치는 몫과 높이 */
    float prev = 0.0f;
    for (int t = 0; t < BITE_TICKS; t++) {
        float k = bite_reach(t);
        T_CHECK(k > prev);
        prev = k;
    }
    T_CHECK(bite_reach(BITE_TICKS - 1) == 1.0f);
    T_CHECK(bite_reach(BITE_TICKS + 30) == 1.0f);
    T_CHECK(bite_hop(BITE_TICKS / 2) > 0.3f);
    T_CHECK(bite_hop(BITE_TICKS - 1) == 0.0f);
    T_CHECK(bite_hop(BITE_TICKS + 30) == 0.0f);

    /* 누구를 보는가: 0번이 100틱에 물렸다. 물린 틱의 화면은 tick_no가 101일 때 그린다 */
    n_players = 2;
    n_ticks = 600;
    pl[0] = (runner_t){ .z = 50.0f, .alive = 0, .out_tick = 100 };
    pl[1] = (runner_t){ .z = 52.0f, .x = 1.0f, .lane = 1, .alive = 1 };
    tick_no = 101;
    T_EQ_INT(since_bite(&pl[0]), 0);
    T_EQ_INT(view_of(0), 0);
    T_EQ_INT(view_of(1), 1);
    tick_no = 101 + WATCH_TICKS - 1;
    T_EQ_INT(view_of(0), 0);
    tick_no = 101 + WATCH_TICKS;
    T_EQ_INT(view_of(0), 1);
    pl[1].alive = 0;
    pl[1].out_tick = 105;
    T_EQ_INT(view_of(0), 0);                     /* 아무도 없으면 자기 자리로 */

    /* 그림: 혼자 물렸다. 초파리는 물기 전 자리(0.7 뒤)에 있고 먹는 중이다 */
    n_players = 1;
    fz = 49.3f;
    fx = 0.0f;
    fly_bit = 0;
    fly_target = -1;
    fly_eat_until = 100 + 24;
    canvas_t *me = canvas_new(PANE_W, PANE_H), *eye = canvas_new(PANE_W, PANE_H);
    T_CHECK(me && eye);
    ui_set_stage_dir("stages/run");
    T_CHECK(load_art());
    int ticks[] = { 101, 102, 104, 106, 111, 121, 160 };
    for (look = 1; look <= 3; look++)                    /* 배경 셋 모두 */
        for (size_t i = 0; i < sizeof ticks / sizeof ticks[0]; i++) {
            tick_no = ticks[i];
            stage_draw(0, eye, me);
            color_t cloth = seat_col[0][1];
            int body = count(me, cloth, C_WHITE), fly = count(me, C_FLY_BODY, C_FLY_BODY);
            if (body < 20 || fly < 60) printf("  배경 %d 화면 %d: 캐릭터 %d칸, 초파리 몸 %d칸\n", look, tick_no - 101, body, fly);
            T_CHECK(body >= 20);
            T_CHECK(fly >= 60);
            T_CHECK(count(eye, cloth, cloth) >= 20);         /* 초파리의 눈에도 먹고 있는 사람이 보인다 */
        }

    /* 좌우: 왼쪽 차선을 달리는 사람 앞 6에 그 차선만 막는 기둥이 있으면 그 바닥 표시(빨강)는 화면 왼쪽 절반에 있다 */
    look = 1;
    n_players = 1;
    pl[0] = (runner_t){ .z = 50.0f, .x = -1.0f, .lane = -1, .from_lane = -1, .alive = 1, .lane_at = -1000, .jump_at = -1000, .slide_at = -1000, .stumble_until = -1, .goo_until = -1 };
    fz = 30.0f;
    front_warn = 18.0f;
    run_speed = 0.5f;                            /* 알림의 때는 달리는 빠르기로 셈한다 */
    lane_ticks = 3;
    n_ob = 1;
    ob[0].z = 56.0f; ob[0].kind = OB_PILLAR; ob[0].lanes = 1;   /* 비트 0이 왼쪽 차선(x = -1, SK_LEFT로 가는 쪽) */
    pl[0].next_ob = 0;
    tick_no = 200;
    stage_draw(0, eye, me);
    int reds = 0, sumx = 0;                                  /* 카메라가 내 차선 쪽으로 조금 따라가므로 빨간 칸의 가운데를 본다 */
    for (int y = PANE_H * 2 / 3; y < PANE_H; y++)              /* 발밑 아래(머리 위 알림은 빼고) */
        for (int x = 0; x < PANE_W; x++)
            if (me->px[y * PANE_W + x] == C_RED) { reds++; sumx += x; }
    int redx = reds ? sumx / reds : PANE_W;
    if (reds <= 10 || redx >= PANE_W / 2 - 2) printf("  왼쪽 차선 표시: 빨간 점 %d개, 가운데 x %d\n", reds, redx);
    T_CHECK(reds > 10 && redx < PANE_W / 2 - 2);
    /* 그 칸의 화살표는 열린 쪽(가운데 차선, 화면 오른쪽 = D로 가는 쪽)을 가리킨다: 칸 가운데보다 오른쪽에 흰 점이 더 많다 */
    int x0 = PANE_W, x1 = -1, y0 = PANE_H, y1 = -1, wl = 0, wr = 0;
    for (int y = PANE_H * 2 / 3; y < PANE_H; y++)            /* 발밑 아래 빨간 칸이 차지한 네모(머리 위 알림은 빼고) */
        for (int x = 0; x < PANE_W / 2; x++)
            if (me->px[y * PANE_W + x] == C_RED) {
                if (x < x0) x0 = x;
                if (x > x1) x1 = x;
                if (y < y0) y0 = y;
                if (y > y1) y1 = y;
            }
    int mid = (x0 + x1) / 2;
    for (int y = y0 - 3; y <= y1 + 3; y++)
        for (int x = x0 - 2; x <= x1 + 2; x++)
            if (x >= 0 && y >= 0 && me->px[y * PANE_W + x] == C_WHITE) { if (x > mid + 1) wr++; else if (x < mid - 1) wl++; }
    if (wr <= wl) printf("  화살표: 가운데 %d, 왼쪽 흰 점 %d, 오른쪽 %d\n", mid, wl, wr);
    T_CHECK(wr > wl);
    canvas_free(me);
    canvas_free(eye);

    /* 조금 일찍 누르기: 가로대 앞에서 알림이 "1"(누를 때까지 10틱 안)일 때 누른 점프는 알맞은 틱에 뛰어 넘는다.
     * "2"(누를 때까지 11틱 이상)일 때 누르면 지금처럼 바로 뛰어서 너무 일찍 내려와 걸린다. 매 틱 run_one만 돌린다 */
    jump_ticks = 10; jump_height = 0.9f; slide_ticks = 10; stumble_ticks = 10; stumble_keep = 0.5f; speed_up = 0.0f; n_ticks = 600;
    for (int early = 0; early <= 1; early++) {
        n_players = 1;
        n_ob = 1;
        ob[0].z = 60.0f; ob[0].kind = OB_BAR; ob[0].lanes = 7;
        pl[0] = (runner_t){ .z = 50.0f, .alive = 1, .lane_at = -1000, .jump_at = -1000, .slide_at = -1000, .stumble_until = -1, .goo_until = -1 };
        tick_no = 300;
        int pressed = 0;
        for (int i = 0; i < 40 && pl[0].next_ob == 0; i++) {
            cue_t q = cue_for(&pl[0]);
            float wait = q.t - (float)q.now_t;
            if (!pressed && wait <= (early ? 15.0f : 6.0f)) { stage_input(0, SK_UP, 0.0); pressed = 1; }
            take_buffered(&pl[0]);
            run_one(&pl[0], 0);
            tick_no++;
        }
        int hit = pl[0].stumble_until >= 0;
        if (hit != early) printf("  %s 누른 점프: %s\n", early ? "\"2\"에서" : "\"1\"에서", hit ? "걸림" : "넘음");
        T_EQ_INT(hit, early);
    }

    /* 깨끗이 넘기면 멀어진다: 가로대 셋을 제때 넘으면 그냥 달린 것보다 pass_gain x 3 + streak_gain만큼 더 간다.
     * 초파리와 이미 gap_cap 넘게 떨어져 있으면 더 멀어지지 않는다 */
    pass_gain = 0.5f; streak_n = 3; streak_gain = 1.0f; gain_ticks = 10; gap_cap = 12.0f;
    for (int capped = 0; capped <= 1; capped++) {
        n_players = 1;
        n_ob = 3;
        for (int k = 0; k < 3; k++) { ob[k].z = 56.0f + 9.0f * (float)k; ob[k].kind = OB_BAR; ob[k].lanes = 7; }
        pl[0] = (runner_t){ .z = 50.0f, .alive = 1, .lane_at = -1000, .jump_at = -1000, .slide_at = -1000, .stumble_until = -1, .goo_until = -1 };
        fz = capped ? 30.0f : 45.0f;                         /* 떨어진 거리 20(상한 밖) 또는 5 */
        tick_no = 500;
        int t0 = tick_no;
        while (pl[0].next_ob < 3 || tick_no - t0 < 80) {
            cue_t q = cue_for(&pl[0]);
            if (q.act == ACT_JUMP && q.t - (float)q.now_t <= 0.0f && !in_air(&pl[0])) stage_input(0, SK_UP, 0.0);
            take_buffered(&pl[0]);
            run_one(&pl[0], 0);
            fz += run_speed;                                 /* 초파리는 같은 빠르기로 따라온다(거리는 번 것만큼만 벌어진다) */
            tick_no++;
            if (tick_no - t0 > 400) break;
        }
        float plain = 50.0f + run_speed * (float)(tick_no - t0), extra = pl[0].z - plain;
        int hit = pl[0].stumble_until >= 0;
        float want = capped ? 0.0f : 3.0f * pass_gain + streak_gain;
        if (hit || fabsf(extra - want) > 0.05f) printf("  %s: 더 간 거리 %.2f(바란 것 %.2f), 걸림 %d\n", capped ? "상한 밖" : "상한 안", (double)extra, (double)want, hit);
        T_CHECK(!hit);
        T_CHECK(fabsf(extra - want) <= 0.05f);
    }
    T_DONE();
}
