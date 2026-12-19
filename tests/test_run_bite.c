/* 초파리 추격(stages/run)에서 물리는 장면을 본다. 그리기만 보고 판정과 점수는 보지 않는다.
 *   - 덮치는 초파리는 물린 화면부터 조금씩 다가가 BITE_TICKS째 화면에 올라탈 자리에 닿고, 그때 뛰어오른 높이는 0이다
 *   - 물린 사람의 칸은 WATCH_TICKS 동안 자기 자리를 보여 주고, 그 뒤에 살아 있는 사람을 따라간다(아무도 없으면 자기)
 *   - 물린 뒤에도 내 칸에 내 캐릭터(티 색)와 초파리의 몸이 보인다(캐릭터가 사라지지 않는다) */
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
    int ticks[] = { 101, 102, 104, 106, 111, 121, 160 };
    for (size_t i = 0; i < sizeof ticks / sizeof ticks[0]; i++) {
        tick_no = ticks[i];
        stage_draw(0, eye, me);
        int body = count(me, C_GREEN, C_BAD), fly = count(me, C_FLY_BODY, C_FLY_BODY);
        if (body < 20 || fly < 60) printf("  화면 %d: 캐릭터 %d칸, 초파리 몸 %d칸\n", tick_no - 101, body, fly);
        T_CHECK(body >= 20);
        T_CHECK(fly >= 60);
        T_CHECK(count(eye, C_GREEN, C_GREEN) >= 20);     /* 초파리의 눈에도 먹고 있는 사람이 보인다 */
    }
    canvas_free(me);
    canvas_free(eye);
    T_DONE();
}
