/* 초파리 추격: 3차선 통로를 달려 거대 초파리에게서 달아난다 (보스전 1페이즈)
 *
 * 참가자는 저절로 앞으로 달린다. A, D로 차선을 옮기고 W(또는 스페이스)로 뛰고 S로 미끄러진다.
 * 장애물은 넷이다. 기둥(차선을 옮겨 피한다), 가로대(뛰어넘는다), 들보(밑으로 미끄러진다), 끈끈이(밟으면 느려진다).
 * 부딪히면 잠깐 느려지고 그만큼 초파리가 다가온다. 초파리는 장애물에 걸리지 않는다.
 * 시간이 갈수록 참가자도 초파리도 빨라진다(speed_up). 장애물이 더 자주 오고 부딪혔을 때 잃는 거리도 커진다.
 * 초파리와 차선이 다르면 물리지 않는다. 화면 아래의 뒤 거울이 초파리의 차선과 거리를 보여 준다.
 *
 * 초파리는 한 마리이고 모두를 쫓는다. 뇌가 정하는 것은 둘이다.
 *  - 쫓기: 앞에 있는 가장 가까운 참가자를 물체 자극(BR_OBJECT_L/R)으로 준다. 걷기 반응(BR_WALK)이 빠르기이고
 *          방향 반응(BR_STEER)과 걷기의 좌우 차이로 그 참가자의 차선 쪽으로 옮겨 간다. 보스전과 같은 집단이다.
 *  - 물기: 초파리가 참가자에게 닿으면 단맛 자극(BR_SUGAR)을 준다. 먹기 반응(BR_FEED)이 feed_level 이상이면
 *          물린 것이고 그 참가자는 바로 탈락한다. 반응은 몇 틱 늦게 오므로 닿은 직후에 벌어지면 살 수 있다.
 *
 * 화면: 내 칸은 내 캐릭터의 뒤에서 본 통로다. 초파리가 가까워지면 가장자리가 붉어지고 바닥에 그림자가 드리운다.
 *       초파리 칸은 초파리의 자리에서 본 통로와 달아나는 참가자들이고,
 *       그 위에 겹눈의 벌집 무늬를 얹는다.
 *
 * 다른 스테이지와 다른 점: 초파리 한 마리가 모두를 쫓으므로 한 사람의 결과가 다른 사람의 입력에 따라 달라진다
 * (include/stage.h의 약속을 일부러 지키지 않는다). config.ini의 coop = 1로 tools/botcheck.c의 그 검사를 건너뛴다. */
#include "stage.h"
#include "brain.h"

#include <math.h>
#include <stdio.h>

#define MAX_OBS   48
#define HUD_H     17
#define CX        (PANE_W / 2)
#define HOR       40                 /* 지평선의 줄 */
#define FOCAL     58.0f              /* 거리 1에서 길이 1이 차지하는 픽셀 수 */
#define CAM_H     1.7f               /* 눈높이 */
#define CAM_BACK  3.2f               /* 카메라는 내 캐릭터의 이만큼 뒤에 있다 */
#define HALF      1.6f               /* 통로의 반폭 */
#define CEIL      3.2f               /* 천장 높이 */
#define VIEW_FAR  44.0f
#define MIR_H     12                 /* 뒤 거울의 높이(칸의 맨 아래) */

enum { OB_PILLAR, OB_BAR, OB_BEAM, OB_GOO };
enum { MSG_NONE, MSG_HIT, MSG_GOO, MSG_TOUCH };

typedef struct {
    float z, x;                  /* 달려온 거리, 옆 자리(-1 왼쪽 차선, 0 가운데, 1 오른쪽) */
    int   lane, from_lane, lane_at;      /* 가려는 차선, 떠난 차선, 옮기기 시작한 틱 */
    int   jump_at, slide_at;     /* 뛴 틱, 미끄러지기 시작한 틱 */
    int   stumble_until, goo_until;
    int   next_ob;               /* 아직 지나지 않은 첫 장애물 */
    int   alive, out_tick;
    int   msg, msg_until;
} runner_t;

static runner_t pl[STAGE_MAX_PLAYERS];
static struct { float z; int kind, lanes; } ob[MAX_OBS];     /* lanes: 막힌 차선(비트 0이 왼쪽) */
static int   n_ob;
static float fz, fx;                 /* 초파리가 온 거리, 옆 자리 */
static int   fly_side, fly_side_at = -1000, fly_target, fly_touch, fly_eat_until, fly_bites;
static int   fly_bit = -1;           /* 초파리가 마지막으로 문 사람(그리기에만 쓴다). 없으면 -1 */
static float feed_now, walk_now;
static int   n_players, n_ticks, tick_no;

static float run_speed, jump_height, stumble_keep, goo_keep, start_gap, gap_far;
static float fly_speed, fly_strafe, pursue_turn, see_level, center_band, contact_z, contact_x, sugar_level, feed_level;
static int   lane_ticks, jump_ticks, slide_ticks, stumble_ticks, goo_ticks, eat_ticks, side_hold_ticks;
static float speed_up, warn_gap;     /* 끝날 때 빠르기가 처음의 (1 + speed_up)배. 초파리가 warn_gap 안으로 오면 피하라고 알린다 */
static float hint_dist;              /* 장애물이 이 거리 안으로 오면 무엇을 할지 화면에 적는다. 0이면 적지 않는다 */

static const stage_info_t info = {
    .title    = "초파리 추격",
    .rule     = "+ 장애물 피해 [달리기]\n- [물리면] 3D 싸움 체력 -1\n! 모두 3D 싸움으로",
    .controls = "A D 차선 W 점프 S 슬라이드",
    .verb     = "달려!",
    .score_at_end = 1,      /* 판 도중의 점수는 지난 시간과 초파리와의 거리일 뿐이다(stage_result) */
};

const stage_info_t *stage_info(void) { return &info; }

static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

static const color_t BODY[3] = { C_GREEN, C_CYAN, C_ORANGE };

void stage_start(const stage_ctx_t *ctx)
{
    n_players = ctx->n_players;
    n_ticks   = ctx->n_ticks;

    run_speed     = cfg_get("run_speed", 0.5f);
    lane_ticks    = (int)cfg_get("lane_ticks", 3.0f);
    jump_ticks    = (int)cfg_get("jump_ticks", 10.0f);
    jump_height   = cfg_get("jump_height", 0.9f);
    slide_ticks   = (int)cfg_get("slide_ticks", 10.0f);
    stumble_ticks = (int)cfg_get("stumble_ticks", 12.0f);
    stumble_keep  = cfg_get("stumble_keep", 0.4f);
    goo_ticks     = (int)cfg_get("goo_ticks", 12.0f);
    goo_keep      = cfg_get("goo_keep", 0.6f);
    start_gap     = cfg_get("start_gap", 9.0f);
    gap_far       = cfg_get("gap_far", 20.0f);
    fly_speed     = cfg_get("fly_speed", 0.47f);
    fly_strafe    = cfg_get("fly_strafe", 0.07f);
    pursue_turn   = cfg_get("pursue_turn", 0.5f);
    see_level     = cfg_get("see_level", 1.0f);
    center_band   = cfg_get("center_band", 0.2f);
    contact_z     = cfg_get("contact_z", 0.9f);
    contact_x     = cfg_get("contact_x", 0.6f);
    sugar_level   = cfg_get("sugar_level", 1.0f);
    feed_level    = cfg_get("feed_level", 0.5f);
    eat_ticks     = (int)cfg_get("eat_ticks", 24.0f);
    side_hold_ticks = (int)cfg_get("side_hold_ticks", 12.0f);
    hint_dist     = cfg_get("hint_dist", 8.0f);
    speed_up      = cfg_get("speed_up", 0.0f);
    warn_gap      = cfg_get("warn_gap", 3.0f);
    float first   = cfg_get("first_obstacle", 14.0f);
    float gap_min = cfg_get("gap_min", 8.0f), gap_max = cfg_get("gap_max", 13.0f);
    if (lane_ticks < 1) lane_ticks = 1;
    if (jump_ticks < 2) jump_ticks = 2;
    if (slide_ticks < 2) slide_ticks = 2;
    if (gap_far < 1.0f) gap_far = 1.0f;
    if (speed_up < 0.0f) speed_up = 0.0f;
    if (gap_min < 3.0f) gap_min = 3.0f;
    if (gap_max < gap_min) gap_max = gap_min;

    /* 문제(장애물)는 씨앗에서만 만든다. */
    stage_rng_t rng;
    stage_rng_seed(&rng, ctx->seed);
    float z = first;
    for (n_ob = 0; n_ob < MAX_OBS; n_ob++) {
        int kind = stage_rng_range(&rng, 0, 9);
        ob[n_ob].z = z;
        if (kind < 4) {                              /* 기둥: 한 차선이나 두 차선을 막는다. 셋을 다 막지는 않는다 */
            ob[n_ob].kind = OB_PILLAR;
            int open = stage_rng_range(&rng, 0, 2);
            ob[n_ob].lanes = stage_rng_range(&rng, 0, 1) ? (7 & ~(1 << open)) : (1 << stage_rng_range(&rng, 0, 2));
        } else if (kind < 7) {                       /* 가로대: 통로를 가로지른다. 뛰어넘는다 */
            ob[n_ob].kind = OB_BAR;
            ob[n_ob].lanes = 7;
        } else if (kind < 9) {                       /* 들보: 통로를 가로지른다. 밑으로 미끄러진다 */
            ob[n_ob].kind = OB_BEAM;
            ob[n_ob].lanes = 7;
        } else {                                     /* 끈끈이: 한 차선 */
            ob[n_ob].kind = OB_GOO;
            ob[n_ob].lanes = 1 << stage_rng_range(&rng, 0, 2);
        }
        z += gap_min + (gap_max - gap_min) * stage_rng_float(&rng);
    }
    fly_side = (int)(stage_rng_u32(&rng) & 1u);

    for (int p = 0; p < STAGE_MAX_PLAYERS; p++) {
        int lane = p < 3 ? (p == 0 ? 0 : (p == 1 ? -1 : 1)) : 0;     /* 0번은 가운데, 1번은 왼쪽, 2번은 오른쪽에서 출발 */
        pl[p] = (runner_t){ .x = (float)lane, .lane = lane, .from_lane = lane, .lane_at = -1000,
                            .jump_at = -1000, .slide_at = -1000, .stumble_until = -1, .goo_until = -1, .alive = 1 };
    }
    fz = -start_gap;
    fx = 0.0f;
    fly_target = -1;
    fly_bit = -1;
}

static float jump_z(const runner_t *r)
{
    int t = tick_no - r->jump_at;
    if (t < 0 || t >= jump_ticks) return 0.0f;
    float u = (float)t / (float)(jump_ticks - 1);            /* 0 -> 1 */
    return jump_height * 4.0f * u * (1.0f - u);
}
static int sliding(const runner_t *r) { int t = tick_no - r->slide_at; return t >= 0 && t < slide_ticks; }
static int in_air(const runner_t *r)  { int t = tick_no - r->jump_at;  return t >= 0 && t < jump_ticks; }

static void say(runner_t *r, int m) { r->msg = m; r->msg_until = tick_no + 12; }

/* 지금의 빠르기 배율. 처음 1에서 끝날 때 1 + speed_up까지 고르게 오른다. 참가자와 초파리에 똑같이 곱한다 */
static float pace(void) { return 1.0f + speed_up * clampf((float)tick_no / (float)(n_ticks > 0 ? n_ticks : 1), 0.0f, 1.0f); }

/* 초파리가 이 참가자를 앞질러 갔는가. 그러면 초파리는 이 사람을 쫓지 않는다(fly_think가 고르는 기준과 같다) */
static int passed(const runner_t *r) { return r->z < fz - contact_z; }

/* 초파리가 참가자의 바로 뒤, 같은 차선에 붙었는가(이대로면 물린다) */
static int on_tail(const runner_t *r)
{
    return r->alive && !passed(r) && r->z - fz < warn_gap && fabsf(r->x - fx) <= contact_x;
}

void stage_input(int player, int key, double t)
{
    runner_t *r = &pl[player];
    if (!r->alive) return;
    if ((key == SK_LEFT || key == SK_RIGHT) && tick_no - r->lane_at >= lane_ticks) {
        int to = r->lane + (key == SK_LEFT ? -1 : 1);
        if (to < -1 || to > 1) return;
        r->from_lane = r->lane;
        r->lane = to;
        r->lane_at = tick_no;
    } else if ((key == SK_UP || key == SK_ACT) && !in_air(r)) {
        r->slide_at = -1000;                                 /* 미끄러지다가도 바로 뛴다 */
        r->jump_at = tick_no;
    } else if (key == SK_DOWN && !sliding(r)) {
        r->jump_at = -1000;                                  /* 공중에서 누르면 바로 내려와 미끄러진다 */
        r->slide_at = tick_no;
    }
}

/* 참가자 하나를 한 틱 달리게 한다. */
static void run_one(runner_t *r, int pane)
{
    float v = run_speed * pace();
    if (tick_no <= r->stumble_until) v *= stumble_keep;
    else if (tick_no <= r->goo_until) v *= goo_keep;
    float z0 = r->z;
    r->z += v;

    int t = tick_no - r->lane_at;                            /* 차선 옮기기: 고르게 미끄러진다 */
    float u = t >= lane_ticks ? 1.0f : (float)(t + 1) / (float)lane_ticks;
    r->x = (float)r->from_lane + ((float)r->lane - (float)r->from_lane) * u;

    /* 이번 틱에 지나간 장애물 */
    while (r->next_ob < n_ob && ob[r->next_ob].z <= r->z) {
        int k = r->next_ob++;
        if (ob[k].z < z0) continue;
        int lane = u >= 0.5f ? r->lane : r->from_lane;       /* 절반을 넘어갔으면 옮겨 간 차선에 있는 것이다 */
        if (!(ob[k].lanes & (1 << (lane + 1)))) continue;
        int hit = 0;
        if (ob[k].kind == OB_PILLAR) hit = 1;
        else if (ob[k].kind == OB_BAR)  hit = jump_z(r) < 0.4f;
        else if (ob[k].kind == OB_BEAM) hit = !sliding(r);
        else if (ob[k].kind == OB_GOO && !in_air(r)) {
            r->goo_until = tick_no + goo_ticks;
            say(r, MSG_GOO);
            fx_flash(pane, C_GREEN, 50);
        }
        if (hit) {
            r->stumble_until = tick_no + stumble_ticks;
            say(r, MSG_HIT);
            fx_shake(pane, 2, 150);
            fx_flash(pane, C_BAD, 50);
        }
    }
}

/* 초파리: 앞에 있는 가장 가까운 참가자를 물체로 보고 쫓는다. 닿으면 맛을 본다. */
static void fly_think(void)
{
    /* 쫓을 사람: 초파리보다 앞에 있는(닿을 만큼 겹친 사람도 넣는다) 가장 가까운 사람 */
    int best = -1;
    for (int p = 0; p < n_players; p++) {
        if (!pl[p].alive || pl[p].z < fz - contact_z) continue;
        if (best < 0 || pl[p].z < pl[best].z) best = p;
    }
    fly_target = best;
    fly_touch = 0;
    feed_now = brain_rate(BR_FEED);
    float wl = brain_rate(BR_WALK_L), wr = brain_rate(BR_WALK_R);
    walk_now = wl > wr ? wl : wr;
    float turn = (brain_rate(BR_STEER_R) - brain_rate(BR_STEER_L)) + (wr - wl) * pursue_turn;
    if (best < 0) return;
    runner_t *r = &pl[best];

    /* 물체: 그 사람이 있는 쪽 한쪽에만 준다(양쪽에 같이 주면 진짜 뇌는 왼쪽 걷기만 켜진다. docs/brain-notes.md 6절).
     * 쪽을 바꾼 뒤 side_hold_ticks 동안은 다시 바꾸지 않는다. 진짜 뇌는 반응이 2~3틱 늦어서, 3틱마다 쪽을 바꾸면
     * 방향 반응이 엇박이 되어 반대쪽으로 돈다(재 본 값: 3틱마다 -0.38, 12틱마다 +0.38, 안 바꾸면 +0.69) */
    float off = r->x - fx;
    int want = off > center_band ? 1 : (off < -center_band ? 0 : fly_side);
    if (want != fly_side && tick_no - fly_side_at >= side_hold_ticks) { fly_side = want; fly_side_at = tick_no; }

    float dz = r->z - fz;
    fly_touch = fabsf(dz) <= contact_z && fabsf(off) <= contact_x && jump_z(r) < 0.5f;
    /* 닿아 있는 동안에는 물체 자극을 주지 않고 맛만 본다. 둘을 같이 주면 진짜 뇌의 먹기 반응이 기준 언저리에 머문다 */
    if (!fly_touch) brain_stimulate(fly_side ? BR_OBJECT_R : BR_OBJECT_L, see_level);
    if (fly_touch) {
        brain_stimulate(BR_SUGAR, sugar_level);
        if (feed_now >= feed_level) {                /* 물었다. 그 사람은 탈락이고 초파리는 잠깐 먹는다 */
            r->alive = 0;
            r->out_tick = tick_no;
            fly_bites++;
            fly_bit = best;
            fly_eat_until = tick_no + eat_ticks;
            fx_shake(best, 3, 300);
            fx_flash(best, C_BAD, 150);          /* 클라이언트는 이 번쩍임을 걷어 내고 "맞았다"는 신호로만 쓴다 */
            return;
        }
        say(r, MSG_TOUCH);
    }
    if (tick_no <= fly_eat_until) return;

    fx = clampf(fx + fly_strafe * clampf(turn, -1.0f, 1.0f), -1.2f, 1.2f);
    float step = fly_speed * walk_now * pace();
    /* 쫓는 사람을 뚫고 지나가지 않는다 */
    if (fabsf(r->x - fx) <= contact_x) {
        float room = dz - contact_z * 0.5f;
        if (room < 0.0f) room = 0.0f;
        if (step > room) step = room;
    }
    fz += step;
}

void stage_tick(double dt)
{
    for (int p = 0; p < n_players; p++)
        if (pl[p].alive) run_one(&pl[p], p);
    fly_think();
    for (int p = 0; p < n_players; p++)                      /* 초파리가 바로 뒤에 오면 날갯짓에 화면이 떨린다 */
        if (pl[p].alive && !passed(&pl[p]) && pl[p].z - fz < warn_gap && tick_no % 4 == 0) fx_shake(p, 1, 100);
    tick_no++;
}

/* ---- 그리기 ---------------------------------------------------------------
 * 카메라에서 앞으로 dz만큼 떨어진 (wx, wy)는 칸의 (CX + F(wx - camx)/dz, HOR + F(camh - wy)/dz)에 그린다. */
typedef struct { float x, z, h; } cam_t;

static int px_of(const cam_t *c, float wx, float dz) { return CX + (int)lroundf(FOCAL * (wx - c->x) / dz); }
static int py_of(const cam_t *c, float wy, float dz) { return HOR + (int)lroundf(FOCAL * (c->h - wy) / dz); }

static void box(canvas_t *cv, const cam_t *c, float x0, float x1, float y0, float y1, float dz, color_t col)
{
    if (dz < 0.5f) return;
    int ax = px_of(c, x0, dz), bx = px_of(c, x1, dz), ay = py_of(c, y1, dz), by = py_of(c, y0, dz);
    if (bx <= ax) bx = ax + 1;
    if (by <= ay) by = ay + 1;
    ui_rect(cv, ax, ay, bx - ax, by - ay, col);
}

static void draw_corridor(canvas_t *cv, const cam_t *c)
{
    ui_clear(cv, C_BROWN);                                   /* 벽 */
    for (int y = HOR + 1; y < PANE_H; y++) {                 /* 바닥: 줄마다 거리를 구해 띠를 칠한다 */
        float dz = FOCAL * c->h / (float)(y - HOR);
        int xl = px_of(c, -HALF, dz), xr = px_of(c, HALF, dz);
        int band = ((int)floorf((c->z + dz) / 2.0f)) & 1;
        ui_rect(cv, xl, y, xr - xl + 1, 1, band ? C_GRAY2 : C_GRAY1);
    }
    for (int y = HUD_H; y < HOR; y++) {                      /* 천장 */
        float dz = FOCAL * (CEIL - c->h) / (float)(HOR - y);
        int xl = px_of(c, -HALF, dz), xr = px_of(c, HALF, dz);
        ui_rect(cv, xl, y, xr - xl + 1, 1, C_BLACK);
    }
    box(cv, c, -HALF, HALF, 0.0f, CEIL, VIEW_FAR, C_BLACK);  /* 멀리는 어둡다 */
    /* 벽의 이음매: 달리면 뒤로 흘러서 빠르기가 보인다 */
    float first = ceilf((c->z + 1.2f) / 3.0f) * 3.0f;
    for (float wz = first; wz < c->z + VIEW_FAR; wz += 3.0f) {
        float dz = wz - c->z;
        for (int s = -1; s <= 1; s += 2) {
            int x = px_of(c, s * HALF, dz);
            ui_line(cv, x, py_of(c, CEIL, dz), x, py_of(c, 0.0f, dz), C_BLACK);
        }
    }
    for (int s = -1; s <= 1; s += 2)                         /* 차선 */
        ui_line(cv, px_of(c, s * 0.5f, 1.3f), py_of(c, 0.0f, 1.3f), px_of(c, s * 0.5f, VIEW_FAR), py_of(c, 0.0f, VIEW_FAR), C_GRAY3);
}

static void draw_obstacle(canvas_t *cv, const cam_t *c, int k)
{
    float dz = ob[k].z - c->z;
    if (dz < 0.6f || dz > VIEW_FAR) return;
    if (ob[k].kind == OB_BAR) {
        box(cv, c, -HALF, HALF, 0.0f, 0.42f, dz, C_RED);
        box(cv, c, -HALF, HALF, 0.3f, 0.42f, dz, C_YELLOW);
        return;
    }
    if (ob[k].kind == OB_BEAM) {
        box(cv, c, -HALF, HALF, 1.0f, 1.55f, dz, C_ORANGE);
        box(cv, c, -HALF, HALF, 1.0f, 1.12f, dz, C_YELLOW);
        return;
    }
    for (int lane = -1; lane <= 1; lane++) {
        if (!(ob[k].lanes & (1 << (lane + 1)))) continue;
        if (ob[k].kind == OB_PILLAR) {
            box(cv, c, lane - 0.45f, lane + 0.45f, 0.0f, 2.6f, dz, C_GRAY3);
            box(cv, c, lane + 0.25f, lane + 0.45f, 0.0f, 2.6f, dz, C_GRAY2);
        } else {                                             /* 끈끈이: 바닥에 깔린 얼룩 */
            int ya = py_of(c, 0.0f, dz + 0.9f), yb = py_of(c, 0.0f, dz > 1.0f ? dz - 0.4f : 0.6f);
            int xa = px_of(c, lane - 0.45f, dz), xb = px_of(c, lane + 0.45f, dz);
            ui_rect(cv, xa, ya, xb - xa + 1, yb - ya + 1, C_GREEN);
        }
    }
}

static void draw_runner(canvas_t *cv, const cam_t *c, const runner_t *r, int who)
{
    float dz = r->z - c->z;
    if (dz < 0.6f || dz > VIEW_FAR) return;
    /* 모든 게임이 같이 쓰는 사람을 뒤에서 본 모습: 회색 머리, 티(참가자 색), 파란 바지, 검은 신발 */
    float y0 = jump_z(r), x = r->x;
    color_t body = BODY[who % 3];
    int hurt = tick_no <= r->stumble_until;
    if (hurt && (tick_no / 2) % 2) body = C_BAD;                                 /* 비틀거리면 티가 깜빡인다 */
    box(cv, c, x - 0.3f, x + 0.3f, -0.02f, 0.02f, dz, C_BLACK);                  /* 그림자 */
    if (hurt) x += (tick_no / 2) % 2 ? 0.06f : -0.06f;                           /* 좌우로 휘청 */
    if (sliding(r)) {                                                            /* 미끄러지는 중: 납작하다 */
        box(cv, c, x - 0.22f, x + 0.22f, 0.04f, 0.16f, dz, C_BLUE);
        box(cv, c, x - 0.3f, x + 0.3f, 0.12f, 0.46f, dz, body);
        box(cv, c, x - 0.38f, x - 0.3f, 0.12f, 0.22f, dz, C_TEXT);              /* 바닥을 짚은 손 */
        box(cv, c, x + 0.3f, x + 0.38f, 0.12f, 0.22f, dz, C_TEXT);
        box(cv, c, x - 0.09f, x + 0.09f, 0.44f, 0.5f, dz, C_TEXT);
        box(cv, c, x - 0.22f, x + 0.22f, 0.5f, 0.8f, dz, C_GRAY2);
        box(cv, c, x + 0.14f, x + 0.22f, 0.5f, 0.8f, dz, C_GRAY1);
        return;
    }
    int step = (tick_no / 2) % 2;                                                /* 다리와 팔을 번갈아 든다 */
    float ll = step ? 0.12f : 0.0f, rl = step ? 0.0f : 0.12f;
    box(cv, c, x - 0.22f, x - 0.04f, y0 + ll, y0 + ll + 0.07f, dz, C_BLACK);     /* 신발 */
    box(cv, c, x + 0.04f, x + 0.22f, y0 + rl, y0 + rl + 0.07f, dz, C_BLACK);
    box(cv, c, x - 0.22f, x - 0.04f, y0 + ll + 0.07f, y0 + 0.48f, dz, C_BLUE);  /* 바지 */
    box(cv, c, x + 0.04f, x + 0.22f, y0 + rl + 0.07f, y0 + 0.48f, dz, C_BLUE);
    float la = hurt ? 0.25f : rl * 0.5f, ra = hurt ? 0.25f : ll * 0.5f;          /* 다리와 반대로 팔을 흔든다. 휘청이면 둘 다 든다 */
    box(cv, c, x - 0.38f, x - 0.3f, y0 + 0.62f + la, y0 + 0.94f + la, dz, body);  /* 소매 */
    box(cv, c, x + 0.3f, x + 0.38f, y0 + 0.62f + ra, y0 + 0.94f + ra, dz, body);
    box(cv, c, x - 0.38f, x - 0.3f, y0 + 0.52f + la, y0 + 0.62f + la, dz, C_TEXT); /* 손 */
    box(cv, c, x + 0.3f, x + 0.38f, y0 + 0.52f + ra, y0 + 0.62f + ra, dz, C_TEXT);
    box(cv, c, x - 0.3f, x + 0.3f, y0 + 0.46f, y0 + 0.98f, dz, body);            /* 티 */
    box(cv, c, x - 0.09f, x + 0.09f, y0 + 0.96f, y0 + 1.03f, dz, C_TEXT);        /* 목 */
    box(cv, c, x - 0.3f, x + 0.3f, y0 + 1.1f, y0 + 1.22f, dz, C_TEXT);           /* 귀 */
    box(cv, c, x - 0.26f, x + 0.26f, y0 + 1.02f, y0 + 1.5f, dz, C_GRAY2);        /* 뒤통수 */
    box(cv, c, x + 0.18f, x + 0.26f, y0 + 1.02f, y0 + 1.42f, dz, C_GRAY1);       /* 머리 그림자 */
}

/* 날개 자세: 날갯짓의 세 장과, 내려앉아 등 위에 접은 것 */
enum { WING_UP, WING_MID, WING_DOWN, WING_FOLD };

/* 날개 하나: 몸 옆(root_x)에서 끝(tip_x)까지, 높이는 뿌리 쪽 r0~r1에서 끝 쪽 t0~t1로 고르게 바뀐다.
 * 테두리는 흰색, 안은 한 칸 건너 하나씩 칠해 뒤가 비쳐 보인다(반투명) */
static void draw_wing(canvas_t *cv, const cam_t *c, float root_x, float tip_x, float r0, float r1, float t0, float t1, float dz)
{
    int ax = px_of(c, root_x, dz), bx = px_of(c, tip_x, dz), step = bx >= ax ? 1 : -1, n = (bx - ax) * step;
    for (int i = 0; i <= n; i++) {
        float u = n > 0 ? (float)i / (float)n : 0.0f;
        int x = ax + i * step, ya = py_of(c, r1 + (t1 - r1) * u, dz), yb = py_of(c, r0 + (t0 - r0) * u, dz);
        for (int y = ya; y <= yb; y++) {
            if (y == ya || y == yb || i == n) ui_px(cv, x, y, C_WHITE);
            else if ((x + y) & 1) ui_px(cv, x, y, C_WING);
        }
    }
}

/* 뒤에서 본 초파리의 몸과 날개. (x, z)에서 lift만큼 떠 있고, 바닥의 그림자는 몸이 뜬 만큼 떨어져 있다 */
static void draw_fly_body(canvas_t *cv, const cam_t *c, float x, float z, float lift, int wing)
{
    float dz = z - c->z;
    if (dz < 0.6f || dz > VIEW_FAR) return;
    box(cv, c, x - 0.55f, x + 0.55f, -0.02f, 0.02f, dz, C_BLACK);                /* 그림자 */
    static const float TIP[3][2] = { { 1.45f, 1.75f }, { 0.95f, 1.22f }, { 0.48f, 0.76f } };   /* 날개 끝의 높이(위, 가운데, 아래) */
    if (wing != WING_FOLD)
        for (int s = -1; s <= 1; s += 2)
            draw_wing(cv, c, x + s * 0.3f, x + s * 1.0f, lift + 0.92f, lift + 1.2f, lift + TIP[wing][0], lift + TIP[wing][1], dz);
    box(cv, c, x - 0.5f, x + 0.5f, lift + 0.15f, lift + 1.1f, dz, C_FLY_BODY);
    box(cv, c, x - 0.5f, x + 0.5f, lift + 0.35f, lift + 0.48f, dz, C_BLACK);
    box(cv, c, x - 0.5f, x + 0.5f, lift + 0.62f, lift + 0.75f, dz, C_BLACK);
    if (wing == WING_FOLD)                                   /* 접은 날개: 등 위에 겹쳐 비친다 */
        for (int s = -1; s <= 1; s += 2) draw_wing(cv, c, x + s * 0.06f, x + s * 0.46f, lift + 0.72f, lift + 1.06f, lift + 0.6f, lift + 0.96f, dz);
}

/* 뒤에서 본 초파리(쫓아올 때와 내 앞으로 지나간 경우). 날갯짓을 하며 몸이 떠서 위아래로 흔들린다 */
static void draw_fly_back(canvas_t *cv, const cam_t *c)
{
    static const int FLAP[4] = { WING_UP, WING_MID, WING_DOWN, WING_MID };
    static const float BOB[4] = { 0.0f, 0.05f, 0.1f, 0.05f };
    draw_fly_body(cv, c, fx, fz, 0.06f + BOB[(tick_no / 2) % 4], FLAP[tick_no % 4]);
}

/* ---- 물리는 장면(그리기에만 쓴다. 판정과 점수는 그대로다) ----
 * 물린 화면부터 BITE_TICKS(0.3초) 동안 뒤에서 쫓던 초파리가 뛰어올라 내 캐릭터를 덮친다. 캐릭터는 놀라 팔을 들었다가
 * 앞으로 엎어지고, 초파리는 그 등에 올라탄 채 고개를 끄덕이며 먹는다. 화면 가장자리는 조금 어두워진다.
 * 살아 있는 사람이 있어도 WATCH_TICKS(0.5초) 동안은 내가 물린 자리를 보여 주고 그 뒤에 관전으로 넘어간다 */
#define BITE_TICKS      6
#define WATCH_TICKS     10
#define SURPRISE_TICKS  2            /* 놀라 팔을 든 화면 수. 그 뒤로는 엎어져 있다 */
#define RIDE_DZ         0.05f        /* 올라탄 초파리의 자리: 캐릭터 허리의 바로 앞 */
#define RIDE_LIFT       0.14f        /* 올라탄 초파리가 바닥에서 뜬 높이(몸 아래가 엎어진 캐릭터의 등에 닿는다) */

/* 물린 뒤 지난 화면 수. 물린 틱의 화면이 0이다(물기는 stage_tick 안에서 정해지고 그리기는 tick_no를 올린 뒤에 한다) */
static int since_bite(const runner_t *r) { return tick_no - 1 - r->out_tick; }

/* 물린 뒤 t번째 화면에서 초파리가 물기 전 자리에서 올라탈 자리까지 간 몫(0~1). 처음에 빠르고 내려앉으며 느려진다 */
static float bite_reach(int t)
{
    float u = clampf((float)(t + 1) / (float)BITE_TICKS, 0.0f, 1.0f);
    return 1.0f - (1.0f - u) * (1.0f - u);
}

/* 같은 때 초파리가 뛰어오른 높이. 덮치는 포물선이라 내려앉으면 0이다 */
static float bite_hop(int t)
{
    float u = clampf((float)(t + 1) / (float)BITE_TICKS, 0.0f, 1.0f);
    return 0.8f * 4.0f * u * (1.0f - u);
}

/* player의 칸이 따라가는 사람. 살아 있으면 자기, 물렸으면 WATCH_TICKS 동안 자기, 그 뒤로는 살아 있는 첫 사람(없으면 자기) */
static int view_of(int player)
{
    const runner_t *self = &pl[player];
    if (self->alive || since_bite(self) < WATCH_TICKS) return player;
    for (int p = 0; p < n_players; p++)
        if (pl[p].alive) return p;
    return player;
}

/* 초파리가 이 사람 위에 올라타 있는가: 마지막으로 문 사람이고, 아직 먹는 중이거나 쫓을 사람이 없어 그 자리에 머문다 */
static int fly_rides(int who) { return who == fly_bit && (tick_no <= fly_eat_until || fly_target < 0); }

/* 바닥에 누운 납작한 덩어리: 높이 h의 윗면(z0~z1, z0이 가깝다)과 가까운 쪽의 앞면 */
static void slab(canvas_t *cv, const cam_t *c, float x0, float x1, float h, float z0, float z1, color_t top, color_t front)
{
    float d0 = z0 - c->z, d1 = z1 - c->z;
    if (d0 < 0.6f || d1 > VIEW_FAR || h >= c->h) return;
    for (int y = py_of(c, h, d1); y <= py_of(c, h, d0); y++) {           /* 윗면: 줄마다 그 줄의 거리에서 폭을 구한다 */
        float dz = y > HOR ? clampf(FOCAL * (c->h - h) / (float)(y - HOR), d0, d1) : d1;
        int xl = px_of(c, x0, dz), xr = px_of(c, x1, dz);
        ui_rect(cv, xl, y, xr - xl + 1, 1, top);
    }
    box(cv, c, x0, x1, 0.0f, h, d0, front);
}

/* 앞으로 엎어진 사람(뒤에서 본다. 머리가 먼 쪽). 몸의 부분 가운데 가운데 자리가 (zmin, zmax] 안(캐릭터 z 기준)인 것만
 * 먼 것부터 그린다. 올라탄 초파리를 그 사이에 끼워 그릴 수 있다 */
static void draw_down(canvas_t *cv, const cam_t *c, float x, float z, color_t body, float zmin, float zmax)
{
    static const struct { float x0, x1, h, z0, z1; int part; } P[] = {
        { -0.22f,  0.22f, 0.30f,  0.42f, 0.78f, 0 },     /* 뒤통수 */
        { -0.78f, -0.62f, 0.10f,  0.56f, 0.72f, 1 },     /* 양옆으로 뻗은 손(만세 자세) */
        {  0.62f,  0.78f, 0.10f,  0.56f, 0.72f, 1 },
        { -0.64f, -0.30f, 0.14f,  0.22f, 0.56f, 2 },     /* 소매 */
        {  0.30f,  0.64f, 0.14f,  0.22f, 0.56f, 2 },
        { -0.30f,  0.30f, 0.26f, -0.05f, 0.45f, 2 },     /* 등(티) */
        { -0.24f, -0.03f, 0.16f, -0.50f, -0.05f, 3 },    /* 다리 */
        {  0.03f,  0.24f, 0.16f, -0.50f, -0.05f, 3 },
        { -0.24f, -0.03f, 0.22f, -0.62f, -0.50f, 4 },    /* 하늘을 본 신발 바닥 */
        {  0.03f,  0.24f, 0.22f, -0.62f, -0.50f, 4 },
    };
    box(cv, c, x - 0.5f, x + 0.5f, -0.02f, 0.02f, z - 0.3f - c->z, C_BLACK);  /* 그림자 */
    for (size_t i = 0; i < sizeof P / sizeof P[0]; i++) {
        float mid = (P[i].z0 + P[i].z1) * 0.5f;
        if (mid <= zmin || mid > zmax) continue;
        color_t top = P[i].part == 0 ? C_GRAY2 : P[i].part == 1 ? C_TEXT : P[i].part == 2 ? body : P[i].part == 3 ? C_BLUE : C_BLACK;
        color_t front = P[i].part == 0 ? C_GRAY1 : P[i].part == 4 ? C_GRAY1 : top;
        slab(cv, c, x + P[i].x0, x + P[i].x1, P[i].h, z + P[i].z0, z + P[i].z1, top, front);
    }
}

/* 덮치거나 올라탄 초파리(쫓아오던 그 초파리): 몸과 날개에 머리(먼 쪽, 고개를 끄덕인다)를 더하고, 내려앉았으면 다리로 바닥을 짚는다 */
static void draw_fly_riding(canvas_t *cv, const cam_t *c, float x, float z, float lift, float nod, int landed)
{
    float dz = z - c->z, hz = z + 0.45f - c->z;
    if (dz < 0.6f || dz > VIEW_FAR) return;
    box(cv, c, x - 0.34f, x + 0.34f, lift + 1.0f - nod, lift + 1.42f - nod, hz, C_FLY_BODY);    /* 머리(몸 위로 조금 보인다) */
    box(cv, c, x - 0.42f, x - 0.30f, lift + 1.1f - nod, lift + 1.34f - nod, hz, C_FLY_EYE);     /* 겹눈의 뒤 가장자리 */
    box(cv, c, x + 0.30f, x + 0.42f, lift + 1.1f - nod, lift + 1.34f - nod, hz, C_FLY_EYE);
    if (landed)
        for (int s = -1; s <= 1; s += 2) {                   /* 다리 넷: 몸 옆에서 바닥까지 */
            box(cv, c, x + s * 0.50f - 0.04f, x + s * 0.50f + 0.04f, 0.0f, lift + 0.4f, dz + 0.25f, C_BLACK);
            box(cv, c, x + s * 0.62f - 0.04f, x + s * 0.62f + 0.04f, 0.0f, lift + 0.3f, dz - 0.25f, C_BLACK);
        }
    /* 덮치는 동안은 쫓을 때의 반 빠르기로 날갯짓하고, 내려앉으면 날개를 등 위에 접는다 */
    static const int SLOW[4] = { WING_UP, WING_MID, WING_DOWN, WING_MID };
    draw_fly_body(cv, c, x, z, lift, landed ? WING_FOLD : SLOW[(tick_no / 2) % 4]);
}

/* 물린 사람의 칸(관전으로 넘어가기 전, 또는 살아 있는 사람이 없을 때) */
static void draw_bitten(canvas_t *cv, const cam_t *c, const runner_t *r, int who)
{
    int t = since_bite(r);
    color_t body = BODY[who % 3];
    if (!fly_rides(who)) {                                   /* 초파리가 다른 사람에게 갔다: 엎어진 나와 초파리를 먼 것부터 */
        if (fz > r->z) draw_fly_back(cv, c);
        draw_down(cv, c, r->x, r->z, body, -9.0f, 9.0f);
        if (fz <= r->z) draw_fly_back(cv, c);
        return;
    }
    int landed = t >= BITE_TICKS - 1;
    float k = bite_reach(t), lift = bite_hop(t) + k * RIDE_LIFT;
    float nod = landed && (tick_no / 3) % 2 ? 0.14f : 0.0f; /* 먹는 동안 고개를 끄덕인다 */
    float x = fx + (r->x - fx) * k, z = fz + (r->z + RIDE_DZ - fz) * k;
    if (t < SURPRISE_TICKS) {    /* 장애물에 부딪힌 것과 같은 맞은 모습(팔을 들고 휘청). 쫓을 때처럼 나를 초파리 위에 그린다 */
        runner_t hit = *r;
        hit.stumble_until = tick_no;
        hit.slide_at = -1000;
        hit.jump_at = -1000;
        draw_fly_riding(cv, c, x, z, lift, 0.0f, 0);
        draw_runner(cv, c, &hit, who);
        return;
    }
    draw_down(cv, c, r->x, r->z, body, z - r->z, 9.0f);      /* 초파리보다 먼 부분(머리, 팔, 등) */
    draw_fly_riding(cv, c, x, z, lift + nod * 0.3f, nod, landed);
    draw_down(cv, c, r->x, r->z, body, -9.0f, z - r->z);     /* 가까운 부분(다리, 신발) */
}

/* 물린 뒤 화면 가장자리를 조금 어둡게: 바깥은 반, 안쪽은 4분의 1만 검은 점을 찍는다 */
static void draw_dim(canvas_t *cv, float k)
{
    int w = (int)(k * 10.0f);
    for (int y = HUD_H; y < PANE_H - MIR_H; y++)
        for (int x = 0; x < PANE_W; x++) {
            int e = x < PANE_W - 1 - x ? x : PANE_W - 1 - x, ey = y - HUD_H < PANE_H - MIR_H - 1 - y ? y - HUD_H : PANE_H - MIR_H - 1 - y;
            if (ey * 2 < e) e = ey * 2;                      /* 위아래는 좌우의 절반 폭 */
            if (e >= w) continue;
            if (e < w / 2 ? ((x + y) & 1) == 0 : ((x & 1) && (y & 1))) ui_px(cv, x, y, C_BLACK);
        }
}

/* 초파리가 가까운 정도. 0이면 멀고(gap_far의 0.4배 밖) 1이면 닿았다. 앞질러 간 초파리는 위협이 아니다 */
static float nearness(const runner_t *r)
{
    return passed(r) ? 0.0f : clampf(1.0f - (r->z - fz) / (gap_far * 0.4f), 0.0f, 1.0f);
}

/* 뒤에서 드리우는 초파리의 그림자: 가까울수록 바닥을 타고 올라온다. 초파리가 있는 쪽으로 치우친다 */
static void draw_shadow(canvas_t *cv, const cam_t *c, const runner_t *r)
{
    float n = nearness(r);
    int ry = (int)(n * 30.0f), base = PANE_H - MIR_H, cxs = CX + (int)lroundf((fx - c->x) * 26.0f);
    if (!r->alive || ry < 2) return;
    for (int y = base - ry; y < base; y++)
        for (int x = 0; x < PANE_W; x++) {
            float dx = (float)(x - cxs) / 36.0f, dy = (float)(base - y) / (float)ry;
            if (((x + y) & 1) && dx * dx + dy * dy < 1.0f) ui_px(cv, x, y, C_BLACK);
        }
}

/* 가장자리의 붉은 기운: 가까울수록 넓고, 날갯짓에 맞춰 떨린다 */
static void draw_alarm(canvas_t *cv, const runner_t *r)
{
    float n = nearness(r);
    if (!r->alive || n <= 0.0f) return;
    int w = 1 + (int)(n * 9.0f) + (tick_no / 2) % 2;
    for (int y = HUD_H; y < PANE_H - MIR_H; y++)
        for (int i = 0; i < w; i++) {
            if (i > w / 3 && ((i + y + tick_no / 2) & 1)) continue;          /* 안쪽은 성기게 */
            ui_px(cv, i, y, C_RED);
            ui_px(cv, PANE_W - 1 - i, y, C_RED);
        }
}

/* 뒤 거울: 위에서 내려다본 띠. 윗줄이 참가자들이고 그 아래가 초파리다(다가올수록 위로 올라온다).
 * 초파리가 내 차선에 바짝 붙으면 테두리가 붉게 깜빡인다. 차선을 바꾸면 물리지 않는다 */
static int mir_x(float w) { return CX + (int)lroundf(clampf(w, -1.2f, 1.2f) * 24.0f); }
static void draw_mirror(canvas_t *cv, const runner_t *r, int who)
{
    int y0 = PANE_H - MIR_H;
    ui_rect(cv, 0, y0, PANE_W, MIR_H, C_BLACK);
    ui_rect(cv, 0, y0, PANE_W, 1, on_tail(r) && (tick_no / 2) % 2 ? C_RED : C_GRAY2);
    for (int s = -1; s <= 1; s += 2)                         /* 차선의 경계 */
        for (int y = y0 + 2; y < PANE_H; y += 2) ui_px(cv, mir_x((float)s * 0.5f), y, C_GRAY1);
    for (int p = 0; p < n_players; p++)
        if (pl[p].alive && p != who) ui_rect(cv, mir_x(pl[p].x) - 1, y0 + 2, 3, 2, BODY[p % 3]);
    if (r->alive) ui_rect(cv, mir_x(r->x) - 2, y0 + 2, 5, 2, BODY[who % 3]);
    if (passed(r)) return;                                   /* 앞질러 간 초파리는 거울에 없다(앞에 보인다) */
    float gap = r->z - fz;
    int fy = y0 + 5 + (int)(clampf(gap / gap_far, 0.0f, 1.0f) * 4.0f), m = mir_x(fx);
    ui_rect(cv, m - 1, fy, 3, 2, C_GRAY3);                   /* 초파리: 몸, 붉은 눈 둘, 날개 */
    ui_px(cv, m - 2, fy, C_FLY_EYE);
    ui_px(cv, m + 2, fy, C_FLY_EYE);
    ui_rect(cv, m - 4, fy + 1, 2, 1, C_WING);
    ui_rect(cv, m + 3, fy + 1, 2, 1, C_WING);
}

/* 겹눈의 벌집 무늬. (x, y)에서 가장 가까운 낱눈의 가운데와 둘째로 가까운 가운데까지의 거리 차를 돌려준다.
 * 0에 가까우면 두 낱눈의 경계 위에 있다. (*hx, *hy)에는 그 픽셀이 든 낱눈의 가운데를 넣는다 */
#define HEX 5.2f                     /* 낱눈의 크기(가운데에서 꼭짓점까지, 픽셀) */
static float hex_edge(int x, int y, float *hx, float *hy)
{
    const float w = 1.7320508f * HEX, h = 1.5f * HEX;
    int r0 = (int)floorf((float)y / h);
    float d1 = 1e9f, d2 = 1e9f;
    for (int r = r0 - 1; r <= r0 + 2; r++) {
        float off = (r & 1) ? 0.5f * w : 0.0f;               /* 줄마다 반 칸씩 어긋난다 */
        int q0 = (int)floorf(((float)x - off) / w);
        for (int q = q0; q <= q0 + 1; q++) {
            float cx = (float)q * w + off, cy = (float)r * h;
            float dx = (float)x - cx, dy = (float)y - cy, d = dx * dx + dy * dy;
            if (d < d1) { d2 = d1; d1 = d; *hx = cx; *hy = cy; }
            else if (d < d2) d2 = d;
        }
    }
    return sqrtf(d2) - sqrtf(d1);
}

/* 초파리의 눈: 초파리의 자리에서 앞을 본 통로와 달아나는 참가자들을 그리고, 그 위에 겹눈의 벌집 무늬를 얹는다.
 * 가운데는 또렷하고 가장자리로 갈수록 낱눈의 경계가 짙어지며, 눈 밖(네 귀퉁이)은 붉은 낱눈으로 덮인다.
 * 쫓고 있는 참가자에게는 표시를 한다. 문 사람은 먹는 동안 눈앞 바닥에 엎어져 있고, 눈은 덮칠 때 솟았다가 먹으며 끄덕인다. */
static void draw_fly_eye(canvas_t *cv)
{
    cam_t c = { fx, fz + 0.3f, 0.8f };
    int eat = fly_bit >= 0 && fly_rides(fly_bit);
    if (eat) {
        int t = since_bite(&pl[fly_bit]);
        c.h += bite_hop(t) * 0.5f - (t >= BITE_TICKS - 1 && (tick_no / 3) % 2 ? 0.12f : 0.0f);
    }
    int drawn[STAGE_MAX_PLAYERS] = { 0 };
    float nearest = 1e9f;                                    /* 가장 가까운 참가자까지. 그보다 가까운 장애물은 그리지 않는다 */
    for (int p = 0; p < n_players; p++)
        if (pl[p].alive && pl[p].z < nearest) nearest = pl[p].z;
    draw_corridor(cv, &c);
    /* 먼 것부터: 장애물을 하나 그리기 전에 그보다 먼 참가자를 먼저 그린다. 초파리는 장애물에 걸리지 않으므로
     * 참가자를 가리는 장애물(참가자보다 가까운 것)은 그리지 않는다. 아주 가까운 참가자는 화면에서 사라지지 않게
     * 눈앞에 붙여 그린다(닿았을 때 화면을 가득 채운다) */
    for (int k = n_ob; k >= 0; k--) {
        float limit = k > 0 ? ob[k - 1].z : -1e9f;           /* 이보다 먼 참가자를 지금 그린다 */
        if (k < n_ob && ob[k].z > nearest) draw_obstacle(cv, &c, k);
        for (;;) {
            int far = -1;
            for (int p = 0; p < n_players; p++)
                if (!drawn[p] && pl[p].alive && pl[p].z > limit && pl[p].z > c.z - 0.5f && (far < 0 || pl[p].z > pl[far].z)) far = p;
            if (far < 0) break;
            drawn[far] = 1;
            runner_t r = pl[far];
            if (r.z < c.z + 0.62f) r.z = c.z + 0.62f;
            draw_runner(cv, &c, &r, far);
            if (far == fly_target) {                         /* 쫓는 참가자: 네 귀에 꺾쇠 */
                float dz = r.z - c.z;
                int x0 = px_of(&c, r.x - 0.45f, dz) - 1, x1 = px_of(&c, r.x + 0.45f, dz) + 1;
                int y0 = py_of(&c, jump_z(&r) + 1.6f, dz) - 1, y1 = py_of(&c, jump_z(&r), dz) + 1;
                int len = (x1 - x0) / 4 + 1;
                color_t col = fly_touch && (tick_no / 2) % 2 ? C_WARN : C_RED;
                for (int s = 0; s < 4; s++) {
                    int cx = (s & 1) ? x1 : x0, cy = (s & 2) ? y1 : y0;
                    ui_rect(cv, (s & 1) ? cx - len + 1 : cx, cy, len, 1, col);
                    ui_rect(cv, cx, (s & 2) ? cy - len + 1 : cy, 1, len, col);
                }
            }
        }
    }
    if (eat) draw_down(cv, &c, c.x, c.z + 1.7f, BODY[fly_bit % 3], -9.0f, 9.0f);     /* 올라탄 채 내려다보므로 눈 바로 앞 */
    /* 겹눈의 무늬 */
    const float ecx = (float)PANE_W * 0.5f, ecy = (float)(HUD_H + PANE_H) * 0.5f;
    for (int y = HUD_H; y < PANE_H; y++) {
        for (int x = 0; x < PANE_W; x++) {
            float ux = ((float)x + 0.5f - ecx) / 49.0f, uy = ((float)y + 0.5f - ecy) / 48.0f, rr = ux * ux + uy * uy;
            if (rr <= 0.34f) continue;                       /* 가운데는 그대로 둔다 */
            float hx = 0.0f, hy = 0.0f, e = hex_edge(x, y, &hx, &hy);
            float vx = (hx - ecx) / 49.0f, vy = (hy - ecy) / 48.0f;          /* 낱눈 하나는 통째로 눈 안이거나 밖이다 */
            if (vx * vx + vy * vy >= 0.98f) ui_px(cv, x, y, e < 1.5f ? C_BLACK : C_FLY_EYE);
            else if (e < 1.2f && (rr > 0.72f || ((x + y) & 1))) ui_px(cv, x, y, C_BLACK);
        }
    }
    ui_rect(cv, 0, 0, PANE_W, HUD_H, C_BLACK);
    if (tick_no <= fly_eat_until)  ui_text(cv, 2, 1, "냠냠!", C_GOOD);
    else if (fly_touch)            ui_text(cv, 2, 1, "먹을까?", C_WARN);
    else                           ui_text(cv, 2, 1, "초파리의 눈", C_TEXT);
    if (fly_touch || tick_no <= fly_eat_until) {             /* 닿으면 뇌의 먹기 반응. 세로줄(기준)을 넘으면 문다 */
        ui_bar(cv, 2, HUD_H - 4, PANE_W - 4, clampf(feed_now, 0.0f, 1.0f), C_ORANGE);
        ui_rect(cv, 2 + (int)((PANE_W - 4) * feed_level), HUD_H - 5, 1, 5, C_WHITE);
    } else {                                                 /* 평소에는 걷기 반응 */
        ui_bar(cv, 2, HUD_H - 4, PANE_W - 4, clampf(walk_now, 0.0f, 1.0f), C_CYAN);
    }
}

/* 다가오는 장애물에 무엇을 해야 하는지. 내 차선에서 걸리는 것만 알려 준다. 없으면 NULL */
static const char *hint_for(const runner_t *r, color_t *col)
{
    if (hint_dist <= 0.0f || r->next_ob >= n_ob) return NULL;
    int k = r->next_ob;
    if (ob[k].z - r->z > hint_dist * pace()) return NULL;    /* 빨라져도 안내 뒤에 남는 틱 수는 같다 */
    if (!(ob[k].lanes & (1 << (r->lane + 1)))) return NULL;          /* 내 차선은 비어 있다 */
    switch (ob[k].kind) {
    case OB_BAR:  *col = C_YELLOW; return in_air(r) ? NULL : "점프!";
    case OB_BEAM: *col = C_ORANGE; return sliding(r) ? NULL : "숙여!";
    case OB_GOO:  *col = C_GREEN;  return in_air(r) ? NULL : "끈끈이!";
    default: {                                                        /* 기둥: 가까운 빈 차선 쪽을 알려 준다 */
        *col = C_WHITE;
        int left_open  = r->lane > -1 && !(ob[k].lanes & (1 << r->lane));
        int right_open = r->lane < 1  && !(ob[k].lanes & (1 << (r->lane + 2)));
        if (left_open && right_open) return "옆으로!";
        if (left_open)  return "왼쪽으로!";
        if (right_open) return "오른쪽으로!";
        return r->lane > 0 ? "왼쪽 끝으로!" : "오른쪽 끝으로!";       /* 두 칸을 가야 한다 */
    }
    }
}

void stage_draw(int player, canvas_t *fly_canvas, canvas_t *me)
{
    char buf[24];
    const runner_t *self = &pl[player];
    /* 물린 사람은 물리는 장면을 0.5초 본 뒤 살아 있는 사람을 따라가며 본다(관전). 아무도 없으면 물린 자리에 머문다 */
    int view = view_of(player);
    const runner_t *r = &pl[view];
    cam_t c = { r->x * 0.6f, r->z - CAM_BACK, CAM_H };

    draw_fly_eye(fly_canvas);

    draw_corridor(me, &c);
    /* 먼 것부터 그린다. 이미 지나친 장애물은 그리지 않는다(카메라와 나 사이에 있어서 화면을 가린다).
     * 바로 뒤까지 온 초파리는 카메라 앞에 들어오므로 보인다. 그 위에 나를 그려서 내 자리가 가려지지 않게 한다 */
    for (int k = n_ob - 1; k >= 0; k--)
        if (ob[k].z > r->z + 0.2f) draw_obstacle(me, &c, k);
    for (int p = 0; p < n_players; p++)
        if (p != view && pl[p].alive && pl[p].z > r->z) draw_runner(me, &c, &pl[p], p);
    draw_shadow(me, &c, r);
    if (r->alive) {
        draw_fly_back(me, &c);
        draw_runner(me, &c, r, view);
    } else {
        draw_bitten(me, &c, r, view);                        /* 덮치는 초파리와 엎어진 나(초파리는 한 마리만 그린다) */
    }
    for (int p = 0; p < n_players; p++)
        if (p != view && pl[p].alive && pl[p].z <= r->z) draw_runner(me, &c, &pl[p], p);
    draw_alarm(me, r);
    if (!r->alive) draw_dim(me, bite_reach(since_bite(r)));

    /* 위 띠: 초파리와의 거리. 막대가 찰수록 가깝다 */
    float gap = r->z - fz;
    int danger = gap < gap_far * 0.25f;
    ui_rect(me, 0, 0, PANE_W, HUD_H, C_BLACK);
    if (!self->alive) {
        if (view != player) {                                /* "물렸어요 · 관전". 글꼴에 가운뎃점이 없어 점을 찍는다 */
            int w = ui_text_w("물렸어요");
            ui_text(me, 2, 1, "물렸어요", C_BAD);
            ui_rect(me, 2 + w + 3, 6, 2, 2, C_BAD);
            ui_text(me, 2 + w + 8, 1, "관전", C_BAD);
        } else {
            ui_text(me, 2, 1, "물렸어요!", C_BAD);
        }
    } else {
        /* 같은 차선으로 바짝 붙었으면 피하라고 알린다. 차선을 바꾸거나 뛰어 있는 동안에는 물리지 않는다 */
        const char *head = on_tail(self) ? "옆으로 피해!" : (danger ? "뒤에 있다!" : "달려!");
        ui_text(me, 2, 1, head, danger && (tick_no / 3) % 2 ? C_BAD : C_TEXT);
        snprintf(buf, sizeof buf, "%d", gap > 0.0f ? (int)gap : 0);
        ui_text(me, PANE_W - 2 - ui_text_w(buf), 3, buf, danger ? C_BAD : C_GRAY3);
    }
    if (r->alive)
        ui_bar(me, 2, HUD_H - 4, PANE_W - 4, clampf(1.0f - gap / gap_far, 0.0f, 1.0f), danger ? C_RED : C_ORANGE);
    if (self->alive) {
        /* 띠 바로 아래 한 줄: 방금 일어난 일(쿵, 끈적, 붙었다)을 6틱 보여 주고, 그 뒤로는 다가오는 장애물에
         * 할 일이 먼저다(안내가 없으면 일어난 일을 12틱까지 마저 보여 준다) */
        color_t col = C_BAD;
        const char *line = tick_no < r->msg_until - 6 ? NULL : hint_for(r, &col);
        if (!line && tick_no < r->msg_until) {
            static const char *const text[] = { "", "쿵!", "끈적!", "붙었다!" };
            line = text[r->msg];
            col = r->msg == MSG_GOO ? C_GREEN : C_BAD;
        }
        if (line) {
            int w = ui_text_w(line);
            ui_rect(me, (PANE_W - w) / 2 - 2, HUD_H + 1, w + 4, 14, C_BLACK);
            ui_text(me, (PANE_W - w) / 2, HUD_H + 2, line, col);
        }
    }
    draw_mirror(me, r, view);
}

/* 물린 사람은 더 할 일이 없다(되살아나지 않는다). 사람 참가자가 모두 물리면 코어가 남은 시간을 빨리 돌린다 */
int stage_state(int player)
{
    return pl[player].alive ? STAGE_PLAYING : STAGE_DONE;
}

void stage_result(stage_result_t *out)
{
    /* 끝까지 달아나면 100, 물리면 버틴 시간만큼(99 이하). 초파리는 한 명이라도 물었으면 100, 아니면 가장 가까이
     * 간 정도(99 이하). 그래서 살아남으면 이기고 물리면 진다. */
    float total = (float)(n_ticks > 0 ? n_ticks : 1);
    float nearest = gap_far;
    for (int p = 0; p < n_players; p++) {
        out->score[p] = pl[p].alive ? 100.0f * (float)tick_no / total : 99.0f * (float)pl[p].out_tick / total;
        if (out->score[p] > 100.0f) out->score[p] = 100.0f;
        if (pl[p].alive && !passed(&pl[p]) && pl[p].z - fz < nearest) nearest = pl[p].z - fz;
    }
    out->fly_score = fly_bites > 0 ? 100.0f : 99.0f * clampf(1.0f - nearest / gap_far, 0.0f, 1.0f);
}
