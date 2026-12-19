/* 미니게임 진행 화면의 뇌 연출(ui/brain_fx.c)에서 계산만 하는 곳을 본다.
 *   - 뇌 집단과 신호 종류: 신호로 보이는 집단만 종류가 있고(전진, 각성, 후진, 착지, 날며 꺾기는 없다), 감각과 명령이 갈린다
 *   - 색: 종류마다 서로 다르고, 어두운 뇌 칸 위의 이름표로 읽힌다(대비 4.5:1 이상). 감각은 차갑고 명령은 따뜻하다
 *   - 뇌 지도의 칸: 서버(brain/brain_real.c)와 같은 식이고, 자리 표(ui/brain_spots.h)의 칸이 모두 뇌의 윤곽 안에 있다
 *   - 초파리 찾기: 초파리 그림 네 장을 칸의 여러 자리에 놓으면 몸의 가운데를 찾고, 사람 그림, 붉은 먹이 하나, 높이가 다른
 *     붉은 덩어리 둘, 겹눈으로 가득 찬 1인칭 화면에서는 찾지 않는다
 *   - 발화 판정과 묶기: 값이 기준을 넘어선 틱이 발화이고, 이어지는 동안과 3틱 안에 다른 명령이 넘어선 것은 따로 치지 않는다.
 *     같은 틱을 다시 주면 아무것도 하지 않고, 틱이 되돌아가거나 라운드가 바뀌면 기록을 지운다. 건너뛴 틱은 앞 틱의 값으로 채운다
 *   - 카운트다운(판의 길이가 0인 화면): 지난 판의 기록을 지우고 선과 받아 둔 뇌 지도의 발화를 그리지 않는다
 *   - 행동의 원인 한 줄: 명령이 기준을 넘은 틱에 0.6초, 떠 있는 동안 다음 것은 기다리고 같은 행동은 1초에 한 번. 뉴런과 행동의 짝
 *   - 초당 발화: 받은 뇌 지도(절반씩 줄여 더한 값을 4배 해 버림)에서 이번 틱의 발화 수를 되찾아 초당으로(20배) 바꾼다.
 *     틱마다 바뀐다. 지난 틱을 받았으면 정확하고, 틱을 건너뛰어도 5% 안. 빨리 감는 동안은 화면의 1초(100배). 가짜 뇌와
 *     카운트다운에는 없다
 *   - 띠에 올릴 종류: 켜진 적 있는 것 가운데 최근에 많이 켜진 것, 감각은 둘까지(명령이 셋 이상이면 하나), 감각 다음 명령 */
#include "ui/brain_fx.h"
#include "brain.h"
#include "brain/brain_host.h"
#include "ui/brain_spots.h"
#include "t.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static void kinds(void)
{
    T_EQ_INT(brain_fx_kind(BR_LOOM_L), BFX_LOOM);
    T_EQ_INT(brain_fx_kind(BR_LOOM_R), BFX_LOOM);
    T_EQ_INT(brain_fx_kind(BR_OBJECT_L), BFX_OBJECT);
    T_EQ_INT(brain_fx_kind(BR_OBJECT_R), BFX_OBJECT);
    T_EQ_INT(brain_fx_kind(BR_SUGAR), BFX_TASTE);
    T_EQ_INT(brain_fx_kind(BR_BITTER), BFX_TASTE);
    T_EQ_INT(brain_fx_kind(BR_SALT), BFX_TASTE);
    T_EQ_INT(brain_fx_kind(BR_WATER), BFX_TASTE);
    T_EQ_INT(brain_fx_kind(BR_ESCAPE), BFX_ESCAPE);
    T_EQ_INT(brain_fx_kind(BR_TURN_L), BFX_TURN);
    T_EQ_INT(brain_fx_kind(BR_STEER_R), BFX_TURN);
    T_EQ_INT(brain_fx_kind(BR_WALK_L), BFX_WALK);
    T_EQ_INT(brain_fx_kind(BR_FEED), BFX_FEED);
    const int none[] = { BR_FORWARD, BR_AROUSAL, BR_BACKWARD, BR_LAND, BR_AIRTURN_L, BR_AIRTURN_R, BR_SURFACE_L,
                         BR_VALENCE, BR_ODOR_L, BR_REPEL_R, -1, BRAIN_GROUP_COUNT };
    for (size_t i = 0; i < sizeof none / sizeof none[0]; i++) T_EQ_INT(brain_fx_kind(none[i]), -1);
    /* 감각 종류는 자극 쪽 집단만, 명령 종류는 반응 쪽 집단만 */
    for (int g = 0; g < BRAIN_GROUP_COUNT; g++) {
        int k = brain_fx_kind(g);
        T_CHECK(k >= -1 && k < BFX_KINDS);
        int sense = g == BR_LOOM_L || g == BR_LOOM_R || g == BR_OBJECT_L || g == BR_OBJECT_R || g <= BR_WATER;
        if (k >= 0) T_EQ_INT(k < BFX_SENSES, sense);
    }
    for (int k = 0; k < BFX_KINDS; k++) T_CHECK(brain_fx_name(k) && brain_fx_name(k)[0]);
}

static float lum1(int c)
{
    float v = (float)c / 255.0f;
    return v <= 0.03928f ? v / 12.92f : powf((v + 0.055f) / 1.055f, 2.4f);
}
static float lum(rgb_t c) { return 0.2126f * lum1(c.r) + 0.7152f * lum1(c.g) + 0.0722f * lum1(c.b); }

static void colors(void)
{
    const rgb_t panel = { 0x12, 0x14, 0x22 };                /* 뇌 칸의 바탕(ui/brain_fx.c) */
    for (int a = 0; a < BFX_KINDS; a++) {
        rgb_t c = brain_fx_color(a);
        T_CHECK((lum(c) + 0.05f) / (lum(panel) + 0.05f) >= 4.5f);
        if (a < BFX_SENSES) T_CHECK(c.b > c.r);
        else T_CHECK(c.r > c.b);
        for (int b = a + 1; b < BFX_KINDS; b++) {
            rgb_t d = brain_fx_color(b);
            int dist = abs(c.r - d.r) + abs(c.g - d.g) + abs(c.b - d.b);
            T_CHECK(dist >= 90);
        }
    }
}

static void cells(void)
{
    int x = -1, y = -1;
    T_CHECK(brain_fx_cell(0, 0, &x, &y)); T_EQ_INT(x, 0); T_EQ_INT(y, 0);
    T_CHECK(brain_fx_cell(255, 0, &x, &y)); T_EQ_INT(x, BRAIN_MAP_W - 1); T_EQ_INT(y, 0);
    T_CHECK(brain_fx_cell(128, 64, &x, &y)); T_EQ_INT(x, 128 * 46 / 255); T_EQ_INT(y, 64 * 46 / 255);
    T_CHECK(brain_fx_cell(10, 133, &x, &y)); T_EQ_INT(y, BRAIN_MAP_H - 1);   /* 133 * 46 / 255 = 23: 마지막 줄 */
    T_CHECK(!brain_fx_cell(10, 139, &x, &y));                                  /* 25줄: 지도 밖 */
    T_CHECK(!brain_fx_cell(10, 255, &x, &y));                                  /* 위치를 모르는 뉴런 */
    T_CHECK(!brain_fx_cell(-1, 10, &x, &y));
    /* 자리 표: 칸이 지도 안이고 뇌의 윤곽 안이다. 신호 종류마다 자리가 하나 이상 있다 */
    int has[BFX_KINDS] = { 0 }, outside = 0, n = (int)(sizeof BRAIN_SPOTS / sizeof BRAIN_SPOTS[0]);
    T_CHECK(n > 20);
    for (int i = 0; i < n; i++) {
        T_CHECK(BRAIN_SPOTS[i].group < BRAIN_GROUP_COUNT && BRAIN_SPOTS[i].n >= 1);
        T_CHECK(BRAIN_SPOTS[i].x < BRAIN_MAP_W && BRAIN_SPOTS[i].y < BRAIN_MAP_H);
        if (!brain_fx_inside(BRAIN_SPOTS[i].x, BRAIN_SPOTS[i].y)) outside++;
        int k = brain_fx_kind(BRAIN_SPOTS[i].group);
        if (k >= 0) has[k] = 1;
    }
    T_EQ_INT(outside, 0);
    for (int k = 0; k < BFX_KINDS; k++) T_CHECK(has[k]);
    /* 윤곽: 가운데는 안, 네 귀퉁이는 밖 */
    T_CHECK(brain_fx_inside(BRAIN_MAP_W / 2, 10));
    T_CHECK(!brain_fx_inside(0, 0) && !brain_fx_inside(BRAIN_MAP_W - 1, BRAIN_MAP_H - 1) && !brain_fx_inside(-1, 5));
}

/* 칸(94x108)을 바탕색으로 비우고 그림 한 장을 놓는다 */
static void put(canvas_t *c, const char *name, int frame, int x, int y)
{
    ui_clear(c, C_BG);
    ui_sprite(c, ui_sprite_load(name), x, y, frame);
}

static void find_fly(void)
{
    canvas_t *c = canvas_new(PANE_W, PANE_H);
    int x, y, bad = 0, missed = 0;
    static const char *const fly[4] = { "fly_idle", "fly_eat", "fly_jump", "fly_hit" };
    for (int f = 0; f < 4; f++) {
        sprite_id_t id = ui_sprite_load(fly[f]);
        int w = ui_sprite_w(id), h = ui_sprite_h(id);
        T_EQ_INT(w, 16);
        for (int py = 0; py + h <= PANE_H; py += 13)
            for (int px = 0; px + w <= PANE_W; px += 11) {
                put(c, fly[f], 0, px, py);
                if (!brain_fx_find_fly(c, &x, &y)) { missed++; continue; }
                if (abs(x - (px + w / 2)) > 1 || abs(y - (py + 5)) > 2) bad++;   /* 몸의 가운데: 가로 가운데, 겹눈 조금 아래 */
            }
    }
    T_EQ_INT(missed, 0);
    T_EQ_INT(bad, 0);
    /* 먹이(붉은 덩어리 하나)가 옆에 있어도 초파리를 찾는다 */
    put(c, "fly_idle", 0, 40, 80);
    ui_rect(c, 20, 30, 5, 4, C_FLY_EYE);
    T_CHECK(brain_fx_find_fly(c, &x, &y));
    T_CHECK(abs(x - 48) <= 1 && abs(y - 85) <= 2);
    /* 사람 그림만 있으면 찾지 않는다(모든 프레임) */
    sprite_id_t person = ui_sprite_load("person");
    for (int f = 0; f < ui_sprite_frames(person); f++) {
        put(c, "person", f, 30, 40);
        T_CHECK(!brain_fx_find_fly(c, &x, &y));
    }
    /* 붉은 덩어리 하나, 높이가 다른 둘 */
    ui_clear(c, C_BG);
    ui_rect(c, 30, 30, 4, 4, C_FLY_EYE);
    T_CHECK(!brain_fx_find_fly(c, &x, &y));
    ui_rect(c, 36, 38, 4, 4, C_FLY_EYE);
    T_CHECK(!brain_fx_find_fly(c, &x, &y));
    /* 1인칭(초파리의 눈으로 보는 화면): 겹눈 색이 칸을 덮는다 */
    ui_clear(c, C_BG);
    for (int yy = 0; yy < PANE_H; yy += 6)
        for (int xx = (yy / 6) % 2 * 3; xx < PANE_W; xx += 6) ui_rect(c, xx, yy, 4, 4, C_FLY_EYE);
    T_CHECK(!brain_fx_find_fly(c, &x, &y));
    T_CHECK(!brain_fx_find_fly(NULL, &x, &y));
    canvas_free(c);
}

/* 한 틱: 자극과 반응을 주고 step */
static float stim[BRAIN_GROUP_COUNT], rate[BRAIN_GROUP_COUNT];
static void tick(int t, int round)
{
    hud_t h = { .ticks_left = 400 - t - 1, .n_ticks = 400, .round = round, .brain_stim = stim, .brain_rate = rate };
    brain_fx_step(&h, NULL);
}

static void bursts(void)
{
    brain_fx_reset();
    memset(stim, 0, sizeof stim); memset(rate, 0, sizeof rate);
    for (int k = 0; k < BFX_KINDS; k++) T_EQ_INT(brain_fx_burst_age(k), -1);
    tick(0, 1); tick(1, 1);
    rate[BR_ESCAPE] = 0.53f; tick(2, 1);                     /* 기준(0.49)을 넘었다: 발화 */
    T_EQ_INT(brain_fx_burst_age(BFX_ESCAPE), 0);
    tick(2, 1);                                              /* 같은 틱을 다시: 그대로 */
    T_EQ_INT(brain_fx_burst_age(BFX_ESCAPE), 0);
    rate[BR_ESCAPE] = 1.0f; rate[BR_TURN_R] = 0.5f; tick(3, 1);
    T_EQ_INT(brain_fx_burst_age(BFX_ESCAPE), 1);             /* 이어지는 동안은 새 발화가 아니다 */
    T_EQ_INT(brain_fx_burst_age(BFX_TURN), -1);              /* 달아남 바로 뒤의 방향 전환은 묶는다 */
    for (int t = 4; t < 20; t++) tick(t, 1);
    T_EQ_INT(brain_fx_burst_age(BFX_ESCAPE), 17);
    rate[BR_ESCAPE] = 0.0f; tick(20, 1);
    rate[BR_ESCAPE] = 0.9f; tick(21, 1);                     /* 내려갔다가 다시 넘었다: 새 발화 */
    T_EQ_INT(brain_fx_burst_age(BFX_ESCAPE), 0);
    rate[BR_ESCAPE] = 0.0f; tick(22, 1);
    rate[BR_ESCAPE] = 0.9f; tick(23, 1);                     /* 제 발화 뒤 4틱 안에 다시 넘은 것은 따로 치지 않는다 */
    T_EQ_INT(brain_fx_burst_age(BFX_ESCAPE), 2);
    rate[BR_ESCAPE] = 0.0f; rate[BR_TURN_R] = 0.0f;
    for (int t = 24; t < 30; t++) tick(t, 1);
    rate[BR_STEER_L] = 0.6f; tick(30, 1);                    /* 다른 명령이 없을 때의 방향 전환은 발화 */
    T_EQ_INT(brain_fx_burst_age(BFX_TURN), 0);
    rate[BR_ESCAPE] = 0.7f; tick(31, 1);                     /* 방향 바로 뒤의 달아남도 묶는다 */
    T_EQ_INT(brain_fx_burst_age(BFX_ESCAPE), 10);
    /* 감각은 낮은 기준(0.1)에서: 다가오는 것은 서서히 오른다 */
    stim[BR_LOOM_L] = 0.11f; tick(40, 1);
    T_EQ_INT(brain_fx_burst_age(BFX_LOOM), 0);
    stim[BR_SUGAR] = 0.05f; tick(41, 1);
    T_EQ_INT(brain_fx_burst_age(BFX_TASTE), -1);
    /* 신호가 아닌 집단은 아무것도 일으키지 않는다 */
    rate[BR_FORWARD] = 1.0f; rate[BR_AROUSAL] = 1.0f; rate[BR_BACKWARD] = 1.0f; tick(42, 1);
    T_EQ_INT(brain_fx_burst_age(BFX_WALK), -1);
    /* 틱이 되돌아가면(새 라운드) 지운다. 라운드 번호가 바뀌어도 */
    memset(stim, 0, sizeof stim); memset(rate, 0, sizeof rate);
    tick(5, 1);
    T_EQ_INT(brain_fx_burst_age(BFX_LOOM), -1);
    T_EQ_INT(brain_fx_burst_age(BFX_TURN), -1);
    tick(6, 1);
    stim[BR_LOOM_L] = 0.5f; tick(7, 1);
    T_EQ_INT(brain_fx_burst_age(BFX_LOOM), 0);
    stim[BR_LOOM_L] = 0.0f;
    tick(50, 2);
    T_EQ_INT(brain_fx_burst_age(BFX_LOOM), -1);
    tick(51, 2);
    brain_fx_reset();
    T_EQ_INT(brain_fx_burst_age(BFX_LOOM), -1);
    /* 화면이 틱을 건너뛰어도(그리는 쪽이 늦을 때) 건너뛴 틱은 앞 틱의 값으로 채운다: 옛 기록이 섞이지 않는다 */
    memset(stim, 0, sizeof stim); memset(rate, 0, sizeof rate);
    for (int t = 0; t < 200; t++) { rate[BR_ESCAPE] = t == 180 ? 0.9f : 0.0f; tick(t, 3); }
    rate[BR_ESCAPE] = 0.0f; tick(205, 3);
    tick(300, 3);                                            /* 95틱을 건너뛴다 */
    T_EQ_INT(brain_fx_burst_age(BFX_ESCAPE), 120);           /* 180틱의 발화는 그대로 */
    for (int t = 301; t < 345; t++) tick(t, 3);              /* 기록(160틱)에서 밀려나면 없다 */
    T_EQ_INT(brain_fx_burst_age(BFX_ESCAPE), -1);
    rate[BR_ESCAPE] = 0.9f; tick(390, 3);                    /* 건너뛴 틱이 0이었으니 넘어섰다 */
    T_EQ_INT(brain_fx_burst_age(BFX_ESCAPE), 0);
}

/* 카운트다운(판의 길이를 아직 몰라 n_ticks가 0인 화면): 지난 판의 기록을 지우고, 선은 그리지 않는다.
 * 전에는 둘째 판부터 카운트다운의 빈 초파리 칸에 지난 판의 선(초파리가 있던 자리까지)과 뇌 칸의 발화가 먼저 떴다 */
static void countdown(void)
{
    brain_fx_reset();
    memset(stim, 0, sizeof stim); memset(rate, 0, sizeof rate);
    for (int t = 0; t < 30; t++) { rate[BR_ESCAPE] = t == 25 ? 0.9f : 0.0f; tick(t, 1); }
    T_EQ_INT(brain_fx_burst_age(BFX_ESCAPE), 4);
    hud_t h = { .n_ticks = 0, .round = 2, .brain_stim = stim, .brain_rate = rate };
    brain_fx_step(&h, NULL);
    T_EQ_INT(brain_fx_burst_age(BFX_ESCAPE), -1);
    image_t *im = image_new(1440, 804);
    T_CHECK(im != NULL);
    if (!im) return;
    memset(im->px, 0x5a, (size_t)im->w * (size_t)im->h * 3);
    px_t p = px_begin(im);
    brain_fx_geo_t g = { .fx = 120, .fy = 30, .fw = PANE_W, .fh = PANE_H, .t = 5, .bx = 231, .by = 104, .bw = 47, .bh = 54,
                         .lane_x = 222 };
    brain_fx_wire(&p, &g);
    size_t changed = 0, n = (size_t)im->w * (size_t)im->h * 3;
    for (size_t i = 0; i < n; i++) changed += im->px[i] != 0x5a;
    T_EQ_INT((int)changed, 0);
    /* 뇌 칸: 받아 둔 뇌 지도(지난 판의 마지막 것)의 발화는 그리지 않는다. 지도가 없을 때와 같다 */
    static uint16_t dens[BRAIN_MAP_W * BRAIN_MAP_H];
    static float heat[BRAIN_MAP_W * BRAIN_MAP_H];
    static uint8_t mark[BRAIN_MAP_W * BRAIN_MAP_H];
    for (int i = 0; i < BRAIN_MAP_W * BRAIN_MAP_H; i++) { dens[i] = 9; heat[i] = 50.0f; }
    brain_map_t map = { BRAIN_MAP_W, BRAIN_MAP_H, dens, heat, mark };
    uint8_t *a = malloc(n);
    T_CHECK(a != NULL);
    if (a) {
        h.brain_map = &map;
        brain_fx_panel(&p, &g, &h);
        memcpy(a, im->px, n);
        h.brain_map = NULL;
        brain_fx_panel(&p, &g, &h);
        T_CHECK(memcmp(a, im->px, n) == 0);
        free(a);
    }
    image_free(im);
}

/* 행동의 원인 한 줄: 명령 뉴런이 기준을 넘어 행동이 일어난 틱에 띄우고 12틱(0.6초) 둔다. 같은 행동은 20틱(1초)에 한 번,
 * 한 줄이 떠 있는 동안은 다른 행동도 띄우지 않는다(번쩍임이 초당 2번을 넘지 않는다). 뉴런과 행동의 짝은 brain/brain_groups.h */
static void cause(void)
{
    int age = 99;
    brain_fx_reset();
    T_EQ_INT(brain_fx_cause(&age), -1);
    memset(stim, 0, sizeof stim); memset(rate, 0, sizeof rate);
    tick(0, 1); tick(1, 1);
    stim[BR_LOOM_L] = 0.8f; tick(2, 1);                      /* 감각은 원인 줄을 띄우지 않는다 */
    T_EQ_INT(brain_fx_cause(&age), -1);
    rate[BR_ESCAPE] = 0.9f; tick(3, 1);                      /* 도약 */
    T_EQ_INT(brain_fx_cause(&age), BFX_ESCAPE); T_EQ_INT(age, 0);
    rate[BR_ESCAPE] = 0.0f; stim[BR_LOOM_L] = 0.0f;
    for (int t = 4; t <= 14; t++) tick(t, 1);
    T_EQ_INT(brain_fx_cause(&age), BFX_ESCAPE); T_EQ_INT(age, 11);
    tick(15, 1);
    T_EQ_INT(brain_fx_cause(&age), -1);                      /* 12틱이 지나면 없다 */
    for (int t = 16; t < 18; t++) tick(t, 1);
    rate[BR_ESCAPE] = 0.9f; tick(18, 1);                     /* 앞의 도약(3틱) 뒤 1초가 안 됐다: 띄우지 않는다 */
    T_EQ_INT(brain_fx_burst_age(BFX_ESCAPE), 0);
    T_EQ_INT(brain_fx_cause(&age), -1);
    rate[BR_ESCAPE] = 0.0f;
    for (int t = 19; t < 23; t++) tick(t, 1);
    rate[BR_STEER_L] = 0.7f; tick(23, 1);                    /* 다른 행동은 바로 띄운다 */
    T_EQ_INT(brain_fx_cause(&age), BFX_TURN); T_EQ_INT(age, 0);
    rate[BR_STEER_L] = 0.0f;
    for (int t = 24; t < 40; t++) tick(t, 1);
    rate[BR_ESCAPE] = 0.9f; tick(40, 1);                     /* 앞의 도약 뒤 1초가 지났다 */
    T_EQ_INT(brain_fx_cause(&age), BFX_ESCAPE); T_EQ_INT(age, 0);
    rate[BR_ESCAPE] = 0.0f;
    for (int t = 41; t < 45; t++) tick(t, 1);
    rate[BR_FEED] = 0.9f; tick(45, 1);                       /* 한 줄이 떠 있는 동안: 다른 행동도 기다린다 */
    T_EQ_INT(brain_fx_burst_age(BFX_FEED), 0);
    T_EQ_INT(brain_fx_cause(&age), BFX_ESCAPE); T_EQ_INT(age, 5);
    rate[BR_FEED] = 0.0f;
    /* 새 판(틱이 되돌아감)이면 지운다 */
    tick(5, 1);
    T_EQ_INT(brain_fx_cause(&age), -1);
    /* 이름: 명령 뉴런과 행동. 감각에는 없다 */
    T_CHECK(strcmp(brain_fx_neuron(BFX_ESCAPE), "DNp01") == 0 && strcmp(brain_fx_act(BFX_ESCAPE), "도약") == 0);
    T_CHECK(strcmp(brain_fx_neuron(BFX_TURN), "DNa02") == 0 && strcmp(brain_fx_act(BFX_TURN), "방향 전환") == 0);
    T_CHECK(strcmp(brain_fx_neuron(BFX_WALK), "DNp09") == 0 && strcmp(brain_fx_act(BFX_WALK), "걷기") == 0);
    T_CHECK(strcmp(brain_fx_neuron(BFX_FEED), "MN9") == 0 && strcmp(brain_fx_act(BFX_FEED), "먹기") == 0);
    T_CHECK(brain_fx_neuron(BFX_LOOM)[0] == 0 && brain_fx_act(BFX_LOOM)[0] == 0);
}

/* 발화 줄의 흐름: 가장 새 칸이 오른쪽 끝이고, 세 틱마다 한 칸씩 왼쪽으로 간다. 칸의 값은 그 세 틱 가운데 큰 반응 */
static void strip(void)
{
    float v;
    int b, cols = 30;
    brain_fx_reset();
    memset(stim, 0, sizeof stim); memset(rate, 0, sizeof rate);
    T_CHECK(!brain_fx_strip_at(BFX_ESCAPE, cols - 1, cols, &v, &b));      /* 기록이 없다 */
    for (int t = 0; t < 9; t++) { rate[BR_ESCAPE] = t == 7 ? 0.9f : (t == 4 ? 0.3f : 0.0f); tick(t, 1); }
    /* 틱 0~8: 칸 0(0~2), 칸 1(3~5, 0.3), 칸 2(6~8, 발화 0.9). 칸 2가 오른쪽 끝 */
    T_CHECK(brain_fx_strip_at(BFX_ESCAPE, cols - 1, cols, &v, &b)); T_CHECK(fabsf(v - 0.9f) < 1e-6f); T_EQ_INT(b, 1);
    T_CHECK(brain_fx_strip_at(BFX_ESCAPE, cols - 2, cols, &v, &b)); T_CHECK(fabsf(v - 0.3f) < 1e-6f); T_EQ_INT(b, 0);
    T_CHECK(brain_fx_strip_at(BFX_ESCAPE, cols - 3, cols, &v, &b)); T_CHECK(v == 0.0f); T_EQ_INT(b, 0);
    T_CHECK(!brain_fx_strip_at(BFX_ESCAPE, cols - 4, cols, &v, &b));      /* 그 앞은 기록 전 */
    rate[BR_ESCAPE] = 0.0f;
    tick(9, 1); tick(10, 1);                                 /* 칸 3이 아직 다 차지 않았다: 그대로 */
    T_CHECK(brain_fx_strip_at(BFX_ESCAPE, cols - 1, cols, &v, &b)); T_EQ_INT(b, 1);
    tick(11, 1);                                             /* 칸 3이 찼다: 한 칸 흐른다 */
    T_CHECK(brain_fx_strip_at(BFX_ESCAPE, cols - 1, cols, &v, &b)); T_EQ_INT(b, 0); T_CHECK(v == 0.0f);
    T_CHECK(brain_fx_strip_at(BFX_ESCAPE, cols - 2, cols, &v, &b)); T_EQ_INT(b, 1);
    for (int t = 12; t < 12 + 3 * 10; t++) tick(t, 1);      /* 열 칸 더 */
    T_CHECK(brain_fx_strip_at(BFX_ESCAPE, cols - 12, cols, &v, &b)); T_EQ_INT(b, 1);
    T_CHECK(!brain_fx_strip_at(BFX_ESCAPE, cols, cols, &v, &b) && !brain_fx_strip_at(BFX_ESCAPE, -1, cols, &v, &b));
}

/* 초당 발화: 서버의 뇌 지도는 칸마다 "지난 값의 절반 + 이번 틱의 발화 수"이고 화면 메시지에는 4배 해서 0~255로 버림해
 * 실려 온다(core/frame.c). 칸마다 지난 값을 들고 있으면 이번 틱에 더해진 정수가 하나로 정해진다: 지난 틱을 받았으면 정확.
 * 초당으로 바꾼다(한 틱이 뇌의 50ms라 20배). 틱마다 바뀐다. 빨리 감는 동안은 한 틱이 화면의 10ms라 100배다 */
#define MAPN (BRAIN_MAP_W * BRAIN_MAP_H)
static float heat_true[MAPN], heat_q[MAPN];
static uint16_t dens_r[MAPN];
static uint8_t mark_r[MAPN];
static unsigned lcg = 12345u;
static unsigned rnd(unsigned n) { lcg = lcg * 1103515245u + 12345u; return (lcg >> 8) % n; }
/* 한 틱: spikes번 발화를 무작위 칸에 뿌리고(한 칸에 몰린 것도 섞는다) 지도를 서버처럼 고치고 받은 모양으로 줄인다 */
static void map_tick(int spikes)
{
    for (int c = 0; c < MAPN; c++) heat_true[c] *= 0.5f;
    for (int k = 0; k < spikes; k++) heat_true[k % 7 == 0 ? 600 + (int)rnd(40) : (int)rnd(MAPN)] += 1.0f;
    for (int c = 0; c < MAPN; c++) {
        float h = heat_true[c] * 4.0f;
        heat_q[c] = (float)(h > 255.0f ? 255 : (uint8_t)h) / 4.0f;
    }
}
/* 서버처럼 각성에 이번 틱의 발화 수 s를 s / (s + 1000)으로 담고 0~255로 버림해 보낸다 */
static void set_arousal(int spikes)
{
    float f = (float)spikes / ((float)spikes + 1000.0f);
    rate[BR_AROUSAL] = (float)(uint8_t)(f * 255.0f) / 255.0f;
}
static void rate_tick(int t, int spikes, int fast)
{
    map_tick(spikes);
    set_arousal(spikes);
    brain_map_t map = { BRAIN_MAP_W, BRAIN_MAP_H, dens_r, heat_q, mark_r };
    hud_t h = { .ticks_left = 400 - t - 1, .n_ticks = 400, .round = 1, .brain_stim = stim, .brain_rate = rate, .brain_map = &map,
                .fast = fast };
    brain_fx_step(&h, NULL);
}

static void fire_rate(void)
{
    float r = -1.0f;
    brain_fx_reset();
    memset(heat_true, 0, sizeof heat_true);
    memset(stim, 0, sizeof stim); memset(rate, 0, sizeof rate);
    T_CHECK(!brain_fx_fire_rate(&r));                        /* 받은 지도가 없다 */
    tick(0, 1);                                              /* 가짜 뇌: 지도가 없다 */
    T_CHECK(!brain_fx_fire_rate(&r));
    brain_fx_reset();
    rate_tick(0, 2000, 0);                                   /* 첫 틱: 지난 지도가 없어도 그 틱의 발화다(판의 처음은 0에서 시작) */
    T_CHECK(brain_fx_fire_rate(&r));
    T_CHECK(fabsf(r - 40000.0f) < 0.5f);
    int bad = 0;
    for (int t = 1; t < 30; t++) {                           /* 틱마다 2000번: 초당 40,000번 */
        rate_tick(t, 2000, 0);
        if (!brain_fx_fire_rate(&r) || fabsf(r - 40000.0f) > 0.5f) bad++;   /* 지난 틱을 받았으면 정확하다 */
    }
    T_EQ_INT(bad, 0);
    rate_tick(30, 200, 0);                                   /* 다음 틱에 바로 그 틱의 값: 초당 4,000번 */
    T_CHECK(brain_fx_fire_rate(&r));
    T_CHECK(fabsf(r - 4000.0f) < 0.5f);
    rate_tick(31, 3000, 0);
    T_CHECK(brain_fx_fire_rate(&r));
    T_CHECK(fabsf(r - 60000.0f) < 0.5f);
    for (int t = 32; t < 50; t++) rate_tick(t, 0, 0);       /* 조용하면 0 */
    T_CHECK(brain_fx_fire_rate(&r)); T_CHECK(r < 1.0f);
    /* 틱을 건너뛰어도(그리는 쪽이 늦을 때) 크게 틀리지 않는다: 2틱에 한 번만 받는다 */
    bad = 0;
    for (int t = 50; t < 90; t++) {
        map_tick(1000);
        set_arousal(1000);
        if (t % 2) continue;
        brain_map_t map = { BRAIN_MAP_W, BRAIN_MAP_H, dens_r, heat_q, mark_r };
        hud_t h = { .ticks_left = 400 - t - 1, .n_ticks = 400, .round = 1, .brain_stim = stim, .brain_rate = rate, .brain_map = &map };
        brain_fx_step(&h, NULL);
        if (t > 52 && (!brain_fx_fire_rate(&r) || fabsf(r - 20000.0f) > 20000.0f * 0.05f)) bad++;
    }
    T_EQ_INT(bad, 0);
    /* 칸이 넘쳐도(한 칸에 몰린 발화) 각성의 범위 안: 틱마다 3000번 가운데 1000번이 한 칸에 */
    bad = 0;
    for (int t = 90; t < 110; t++) {
        for (int c = 0; c < MAPN; c++) heat_true[c] *= 0.5f;
        heat_true[300] += 1000.0f;
        for (int k = 0; k < 2000; k++) heat_true[rnd(MAPN)] += 1.0f;
        for (int c = 0; c < MAPN; c++) { float hq = heat_true[c] * 4.0f; heat_q[c] = (float)(hq > 255.0f ? 255 : (uint8_t)hq) / 4.0f; }
        set_arousal(3000);
        brain_map_t map = { BRAIN_MAP_W, BRAIN_MAP_H, dens_r, heat_q, mark_r };
        hud_t h = { .ticks_left = 400 - t - 1, .n_ticks = 400, .round = 1, .brain_stim = stim, .brain_rate = rate, .brain_map = &map };
        brain_fx_step(&h, NULL);
        if (!brain_fx_fire_rate(&r) || fabsf(r - 60000.0f) > 60000.0f * 0.03f) bad++;
    }
    T_EQ_INT(bad, 0);
    memset(heat_true, 0, sizeof heat_true);
    /* 빨리 감는 동안: 한 틱이 화면의 10ms */
    for (int t = 110; t < 120; t++) rate_tick(t, 1000, 1);
    T_CHECK(brain_fx_fire_rate(&r));
    T_CHECK(fabsf(r - 100000.0f) < 0.5f);
    /* 카운트다운(새 판 전)에는 없다 */
    hud_t cd = { .n_ticks = 0, .round = 2 };
    brain_fx_step(&cd, NULL);
    T_CHECK(!brain_fx_fire_rate(&r));
}

static void pick(void)
{
    float busy[BFX_KINDS] = { 0 };
    int seen[BFX_KINDS] = { 0 }, out[BFX_KINDS];
    T_EQ_INT(brain_fx_pick(busy, seen, 4, out), 0);
    /* 파리채 피하기: 다가옴, 달아남, 방향 */
    seen[BFX_LOOM] = seen[BFX_ESCAPE] = seen[BFX_TURN] = 1;
    busy[BFX_LOOM] = 3; busy[BFX_ESCAPE] = 4; busy[BFX_TURN] = 2;
    T_EQ_INT(brain_fx_pick(busy, seen, 4, out), 3);
    T_EQ_INT(out[0], BFX_LOOM); T_EQ_INT(out[1], BFX_ESCAPE); T_EQ_INT(out[2], BFX_TURN);
    /* 음식 골라 먹기: 감각이 둘이고 명령이 셋이면 감각은 하나(더 많이 켜진 맛), 명령 셋 */
    memset(seen, 0, sizeof seen); memset(busy, 0, sizeof busy);
    seen[BFX_LOOM] = seen[BFX_TASTE] = seen[BFX_ESCAPE] = seen[BFX_TURN] = seen[BFX_FEED] = 1;
    busy[BFX_LOOM] = 3; busy[BFX_TASTE] = 9; busy[BFX_ESCAPE] = 4; busy[BFX_TURN] = 5; busy[BFX_FEED] = 8;
    T_EQ_INT(brain_fx_pick(busy, seen, 4, out), 4);
    T_EQ_INT(out[0], BFX_TASTE); T_EQ_INT(out[1], BFX_ESCAPE); T_EQ_INT(out[2], BFX_TURN); T_EQ_INT(out[3], BFX_FEED);
    /* 줄이 셋뿐이면 감각 하나, 명령은 많이 켜진 둘 */
    T_EQ_INT(brain_fx_pick(busy, seen, 3, out), 3);
    T_EQ_INT(out[0], BFX_TASTE); T_EQ_INT(out[1], BFX_TURN); T_EQ_INT(out[2], BFX_FEED);
    /* 명령이 하나면 감각 둘까지 */
    memset(seen, 0, sizeof seen);
    seen[BFX_OBJECT] = seen[BFX_TASTE] = seen[BFX_LOOM] = seen[BFX_WALK] = 1;
    busy[BFX_OBJECT] = 7; busy[BFX_WALK] = 6;
    T_EQ_INT(brain_fx_pick(busy, seen, 4, out), 3);
    T_EQ_INT(out[0], BFX_OBJECT); T_EQ_INT(out[1], BFX_TASTE); T_EQ_INT(out[2], BFX_WALK);
    /* 켜진 적 없는 것은 busy가 커도 올리지 않는다. max가 1이면 명령 하나 */
    seen[BFX_TASTE] = seen[BFX_LOOM] = 0; busy[BFX_FEED] = 50;
    T_EQ_INT(brain_fx_pick(busy, seen, 4, out), 2);
    T_EQ_INT(brain_fx_pick(busy, seen, 1, out), 1);
    T_EQ_INT(out[0], BFX_WALK);
}

int main(void)
{
    kinds();
    colors();
    cells();
    find_fly();
    bursts();
    countdown();
    cause();
    strip();
    fire_rate();
    pick();
    T_DONE();
}
