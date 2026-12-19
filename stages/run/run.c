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
 * 화면: 내 칸은 내 캐릭터의 앞에서 뒤를 돌아본 통로다(정면 구도). 사람은 화면 쪽으로 달려오고 큰 초파리가 뒤에서 날아온다.
 *       앞으로 올 길은 사람 아래의 짧은 띠라서, 다가오는 장애물은 그 차선의 바닥 칸에 미리 표시한다(front_warn).
 *       좌우는 화면 기준이다(A를 누르면 화면에서 왼쪽으로). 초파리가 가까워지면 가장자리가 붉어진다.
 *       배경은 셋(SSP_RUN_LOOK=a 낮의 캠퍼스 길(기본), b IT대학 복도, c 해 질 녘에서 밤). SSP_RUN_LOOK=0이거나 그림 파일이
 *       없으면 예전의 뒤에서 본 통로로 그린다.
 *       초파리 칸은 초파리의 자리에서 본 통로와 달아나는 참가자들이고,
 *       그 위에 겹눈의 벌집 무늬를 얹는다.
 *
 * 다른 스테이지와 다른 점: 초파리 한 마리가 모두를 쫓으므로 한 사람의 결과가 다른 사람의 입력에 따라 달라진다
 * (include/stage.h의 약속을 일부러 지키지 않는다). config.ini의 coop = 1로 tools/botcheck.c의 그 검사를 건너뛴다. */
#include "stage.h"
#include "brain.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
static int   look;                   /* 배경(SSP_RUN_LOOK=a|b|c, 기본 a). 0이면 뒤에서 보는 예전 모습(SSP_RUN_LOOK=0) */
static float front_warn;             /* 정면 구도에서 다가오는 장애물을 바닥에 미리 표시하는 거리(빨라지면 그만큼 늘린다) */
static float seg_len;                /* 풍경 한 구간의 길이: 판 전체에서 달릴 거리의 1/3 */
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

static const color_t BODY[3] = { C_BLUE, C_GREEN, C_PINK };     /* 로비의 참가자 색 순서(ui/play_hd.c ARCADE_SEAT) */

static int load_art(void);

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
    front_warn = cfg_get("front_warn", 18.0f);
    const char *lk = getenv("SSP_RUN_LOOK");
    look = lk && lk[0] == '0' ? 0 : (lk && lk[0] >= 'a' && lk[0] <= 'c' ? lk[0] - 'a' + 1 : 1);
    if (look && !load_art()) look = 0;                       /* 그림 파일이 없으면 예전 모습으로 */
    seg_len = run_speed * (float)(n_ticks > 0 ? n_ticks : 600) * (1.0f + speed_up * 0.5f) / 3.0f;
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
typedef struct { float x, z, h; int hor, back; } cam_t;    /* hor: 소실점의 줄(0이면 HOR), back: 1이면 뒤(-z)를 본다 */
#define HZ(c) ((c)->hor ? (c)->hor : HOR)

static int px_of(const cam_t *c, float wx, float dz) { return CX + (int)lroundf(FOCAL * (wx - c->x) / dz); }
static int py_of(const cam_t *c, float wy, float dz) { return HZ(c) + (int)lroundf(FOCAL * (c->h - wy) / dz); }
/* 카메라에서 본 앞쪽 거리(dep)와, 앞쪽 거리 d에 있는 곳의 z(wat) */
static float dep(const cam_t *c, float wz) { return c->back ? c->z - wz : wz - c->z; }
static float wat(const cam_t *c, float d) { return c->back ? c->z - d : c->z + d; }

static void box(canvas_t *cv, const cam_t *c, float x0, float x1, float y0, float y1, float dz, color_t col)
{
    if (dz < 0.5f) return;
    int ax = px_of(c, x0, dz), bx = px_of(c, x1, dz), ay = py_of(c, y1, dz), by = py_of(c, y0, dz);
    if (bx <= ax) bx = ax + 1;
    if (by <= ay) by = ay + 1;
    ui_rect(cv, ax, ay, bx - ax, by - ay, col);
}

/* ---- 모습 시안(SSP_RUN_LOOK) ------------------------------------------------
 * 배경 셋(사용자가 고르면 하나만 남긴다). 규칙, 장애물의 자리와 판정은 그대로이고 그림만 다르다.
 *   a: 낮의 캠퍼스 길(정문 -> 벚꽃 가로수길 -> 일청담 곁)
 *   b: IT대학 건물 안 복도(복도 -> 계단참 -> 실습실 앞)
 *   c: 해 질 녘에서 밤의 캠퍼스(노을 길 -> 석조 건물 앞 -> IT대학 건물 앞)
 * 풍경은 달려온 거리로 세 구간으로 나뉜다(seg_len: 판 전체에서 달릴 거리의 1/3). 바닥, 벽, 천장, 하늘은 픽셀마다
 * 광선을 쏘아 어느 면에 닿는지 구해 칠하고, 옆으로 지나가는 것(가로등, 나무, 분수...)은 그 위에 먼 것부터 그린다. */
enum { S_SKY, S_FLOOR, S_CEIL, S_WALL };

static uint32_t hsh(uint32_t x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }
static uint32_t hsh2(int a, int b) { return hsh((uint32_t)a * 73856093u ^ (uint32_t)b * 19349663u); }
static float fracf(float v) { return v - floorf(v); }
static int seg_raw(float z) { return z < seg_len ? 0 : (z < 2.0f * seg_len ? 1 : 2); }
/* 풍경의 구간. 정면 구도의 가(캠퍼스 길)는 일청담에서 출발해 벚꽃길을 지나 정문으로 나간다(뒤로 지나온 곳이 보인다) */
static int seg_at(float z) { int s = seg_raw(z); return look == 1 ? 2 - s : s; }
static int cur_hor = HOR;            /* 지금 그리는 카메라의 소실점 줄(하늘 그리기에 쓴다) */
static const uint8_t BAYER[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
static int dith(int x, int y, float a) { return (float)BAYER[(y & 3) * 4 + (x & 3)] + 0.5f < a * 16.0f; }   /* 비율 a만큼 켜진다 */

/* 벽: 구간과 쪽(-1 왼쪽, 1 오른쪽)마다 통로 가운데에서의 거리와 높이. 0이면 그 쪽에 벽이 없다 */
static float wall_x(int s, int side)
{
    if (look == 1) return s == 1 ? 0.0f : (s == 2 && side < 0 ? 0.0f : 9.0f);
    if (look == 2) return 2.7f;
    return s == 1 && side > 0 ? 0.0f : (s == 2 ? 6.5f : 7.0f);
}
static float wall_h(int s)
{
    if (look == 1) return s == 2 ? 6.0f : 5.0f;
    if (look == 2) return 3.6f;
    return s == 0 ? 4.0f : (s == 1 ? 5.5f : 7.0f);
}
#define LAB_CEIL 3.6f

/* 4x5 글자(표지용). 줄마다 4비트, 위가 첫 줄 */
static const uint8_t *glyph(char ch)
{
    static const uint8_t K[5] = { 9, 10, 12, 10, 9 }, N[5] = { 9, 13, 11, 9, 9 }, U[5] = { 9, 9, 9, 9, 6 }, I[5] = { 14, 4, 4, 4, 14 },
                         T[5] = { 14, 4, 4, 4, 4 }, E[5] = { 15, 8, 14, 8, 15 }, L[5] = { 8, 8, 8, 8, 15 }, C[5] = { 7, 8, 8, 8, 7 },
                         D4[5] = { 10, 10, 15, 2, 2 }, D6[5] = { 7, 8, 15, 9, 6 }, D2[5] = { 14, 1, 6, 8, 15 };
    switch (ch) {
    case 'K': return K; case 'N': return N; case 'U': return U; case 'I': return I; case 'T': return T; case 'E': return E;
    case 'L': return L; case 'C': return C; case '4': return D4; case '6': return D6; case '2': return D2; default: return NULL;
    }
}

/* 카메라를 바라보는 글자: (x, y)가 글자줄의 가운데 아래, p는 글자 한 점의 크기(월드) */
static void word3d(canvas_t *cv, const cam_t *c, const char *s, float x, float y, float dz, float p, color_t col, color_t shade)
{
    int n = (int)strlen(s);
    float x0 = x - (float)(n * 5 - 1) * p * 0.5f;
    for (int i = 0; i < n; i++) {
        const uint8_t *g = glyph(s[i]);
        if (!g) continue;
        for (int r = 0; r < 5; r++)
            for (int b = 0; b < 4; b++)
                if (g[r] & (8 >> b)) {
                    float gx = x0 + (float)(i * 5 + b) * p, gy = y + (float)(4 - r) * p;
                    box(cv, c, gx + p * 0.25f, gx + p * 1.25f, gy - p * 0.25f, gy + p * 0.75f, dz, shade);   /* 그림자 */
                    box(cv, c, gx, gx + p, gy, gy + p, dz, col);
                }
    }
}

/* x = xs 평면에 선 네모(z0..z1, y0..y1)를 칠한다. 상자의 옆면 */
static void side_quad(canvas_t *cv, const cam_t *c, float xs, float z0, float z1, float y0, float y1, color_t col)
{
    float d0 = dep(c, z0), d1 = dep(c, z1);
    if (d0 > d1) { float t = d0; d0 = d1; d1 = t; }
    if (d1 < 0.5f) return;
    if (d0 < 0.5f) d0 = 0.5f;
    int xa = px_of(c, xs, d0), xb = px_of(c, xs, d1);
    if (xa > xb) { int t = xa; xa = xb; xb = t; }
    if (xa < 0) xa = 0;
    if (xb > PANE_W - 1) xb = PANE_W - 1;
    for (int x = xa; x <= xb; x++) {
        if (x == CX) continue;
        float dz = clampf(FOCAL * (xs - c->x) / (float)(x - CX), d0, d1);
        int ya = py_of(c, y1, dz), yb = py_of(c, y0, dz);
        ui_rect(cv, x, ya, 1, yb - ya + 1, col);
    }
}

/* 상자의 앞면과 카메라 쪽 옆면. 앞면에는 검은 테를 두른다(멀면 생략) */
static void solid(canvas_t *cv, const cam_t *c, float x0, float x1, float y0, float y1, float z, float depth, color_t front, color_t side)
{
    float zf = c->back ? z + depth : z, dz = dep(c, zf);   /* 카메라 쪽 앞면 */
    if (dz < 0.5f) return;
    if (c->x < x0) side_quad(cv, c, x0, z, z + depth, y0, y1, side);
    else if (c->x > x1) side_quad(cv, c, x1, z, z + depth, y0, y1, side);
    if (dz < 26.0f) {
        int ax = px_of(c, x0, dz), bx = px_of(c, x1, dz), ay = py_of(c, y1, dz), by = py_of(c, y0, dz);
        ui_rect(cv, ax - 1, ay - 1, bx - ax + 2, by - ay + 2, C_BLACK);
    }
    box(cv, c, x0, x1, y0, y1, dz, front);
}

/* 화면에서 둥근 덩어리(나무 잎, 구름 같은 것). 무늬는 덩어리 안의 자리로 정해서 커져도 같다 */
static void blob(canvas_t *cv, const cam_t *c, float wx, float wy, float dz, float rx, float ry, color_t col, color_t speck, color_t speck2, uint32_t seed)
{
    if (dz < 0.5f) return;
    float cx = (float)CX + FOCAL * (wx - c->x) / dz, cy = (float)HZ(c) + FOCAL * (c->h - wy) / dz;
    float sx = FOCAL * rx / dz, sy = FOCAL * ry / dz;
    int y0 = (int)floorf(cy - sy), y1 = (int)ceilf(cy + sy), x0 = (int)floorf(cx - sx), x1 = (int)ceilf(cx + sx);
    if (y0 < HUD_H) y0 = HUD_H;
    if (y1 > PANE_H - MIR_H - 1) y1 = PANE_H - MIR_H - 1;
    if (x0 < 0) x0 = 0;
    if (x1 > PANE_W - 1) x1 = PANE_W - 1;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            float u = ((float)x + 0.5f - cx) / sx, v = ((float)y + 0.5f - cy) / sy;
            float bump = 0.12f * sinf(atan2f(v, u) * 5.0f + (float)(seed & 7));     /* 가장자리를 울퉁불퉁하게 */
            if (u * u + v * v > (1.0f + bump) * (1.0f + bump) * 0.92f) continue;
            uint32_t h = hsh2((int)floorf((u + 2.0f) * 5.0f), (int)floorf((v + 2.0f) * 5.0f) + (int)(seed % 997u) * 31);
            color_t k = col;
            if (v > 0.35f && (h & 1)) k = speck2;                /* 아래쪽은 그늘 */
            else if (speck && (h % 5) == 0) k = speck;
            ui_px(cv, x, y, k);
        }
}

/* ---- 하늘(벽, 바닥, 천장에 닿지 않은 광선). 화면 자리로 칠한다 ---- */
static int sky_seg(const cam_t *c, int x, int y)
{
    float ahead = wat(c, 22.0f);                             /* 멀리 보이는 풍경이 먼저 바뀐다. 12만큼 섞어서 바꾼다 */
    int s = seg_raw(ahead);
    float b = s == 0 ? -1e9f : (float)s * seg_len;
    if (s > 0 && ahead < b + 12.0f && !dith(x, y, (ahead - b) / 12.0f)) s--;
    return look == 1 ? 2 - s : s;
}

static color_t cloud_at(int x, int y)
{
    static const int cl[3][3] = { { 10, 22, 9 }, { 52, 19, 12 }, { 88, 26, 8 } };
    for (int i = 0; i < 3; i++) {
        int cx = ((cl[i][0] + tick_no / 6) % 140) - 23;
        float dx = (float)(x - cx) / (float)cl[i][2], dy = (float)(y - cl[i][1]) / 3.2f;
        float dx2 = (float)(x - cx - cl[i][2] / 2) / (float)cl[i][2] * 1.6f, dy2 = (float)(y - cl[i][1] + 2) / 3.0f;
        if (dx * dx + dy * dy < 1.0f || dx2 * dx2 + dy2 * dy2 < 1.0f) return dy > 0.4f ? C_WEB : C_WHITE;
    }
    return C_NONE;
}

static color_t sky_a(int s, int x, int y)
{
    int up = cur_hor - y;                                    /* 지평선에서 위로 */
    int hx = (x + 1000) / (s == 1 ? 4 : 6);
    int hh = 2 + (int)(hsh2(hx, s) % (s == 1 ? 4u : 7u));    /* 먼 스카이라인 */
    if (up < hh) {
        if (s == 1) return up < hh - 1 || (x & 1) ? C_GREEN : C_GOOD;     /* 먼 나무 줄 */
        return (x % 6 == 2 && up % 2 == 1) ? C_WING : (hsh2(hx, 9) & 1 ? C_GRAY3 : C_WEB);
    }
    color_t cl = cloud_at(x, y);
    if (cl) return cl;
    if (up < 6) return C_WING;
    if (up < 12) return dith(x, y, (float)(up - 6) / 6.0f) ? C_CYAN : C_WING;
    return C_CYAN;
}

static color_t sky_c(int s, int x, int y)
{
    int up = cur_hor - y;
    int hx = (x + 1000) / 5;
    int hh = 3 + (int)(hsh2(hx, 77) % 6u);
    if (up < hh) {                                           /* 먼 건물의 실루엣과 몇 개의 불 켜진 창 */
        if (s > 0 && (x & 1) && up % 2 == 1 && (hsh2(x, up) % 4u) == 0) return s == 2 ? C_CYAN : C_WARN;
        return C_BG;
    }
    if (s == 0) {                                            /* 노을: 위에서부터 보라, 분홍, 주황, 노랑 */
        float sx = (float)(x - (CX - 18)), sy = (float)(y - cur_hor) * 1.3f;
        float d = sqrtf(sx * sx + sy * sy);
        if (d < 6.5f) return d < 4.0f ? C_WHITE : C_YELLOW;
        static const color_t band[5] = { C_YELLOW, C_ORANGE, C_PINK, C_PURPLE, C_BLUE };
        float f = (float)up / 5.0f;
        int i = (int)f;
        if (i > 3) return dith(x, y, clampf(f - 4.0f, 0.0f, 1.0f)) ? C_BLUE : C_PURPLE;
        return dith(x, y, f - (float)i) ? band[i + 1] : band[i];
    }
    /* 밤: 별, 달. 석조 건물 앞은 달이 크고, IT대학 앞은 지평선이 도시 불빛으로 푸르다 */
    if (s == 1) {
        float dx = (float)(x - (CX + 26)), dy = (float)(y - 25);
        if (dx * dx + dy * dy < 20.0f) return dx * dx + dy * dy < 9.0f || dx < 0.0f ? C_WHITE : C_WEB;
    }
    uint32_t h = hsh2(x, y * 3 + 1);
    if ((h % 61u) == 0 && up > 4) return ((h >> 8) + (uint32_t)tick_no / 6) % 5 ? C_WHITE : C_GRAY2;
    if (s == 2 && up < 9) return dith(x, y, 1.0f - (float)up / 9.0f) ? C_BLUE : C_BG;
    return C_BG;
}

/* 옆으로 지나가는 것들의 자리 번호 i(간격 S): 카메라가 보는 쪽으로 먼 것부터 */
#define FOR_SLOTS(c, i, S) for (int i##_b = (c)->back ? (int)floorf(((c)->z - 0.6f) / (S)) : (int)ceilf(((c)->z + 0.6f) / (S)), i = (c)->back ? (int)ceilf(((c)->z - VIEW_FAR) / (S)) : (int)floorf(((c)->z + VIEW_FAR) / (S)); (c)->back ? i <= i##_b : i >= i##_b; i += (c)->back ? 1 : -1)

/* ---- 가: 낮의 캠퍼스 길 ---- */
static color_t floor_a(int s, float wx, float wz, float t, int x, int y)
{
    float ax = fabsf(wx);
    if (s == 2 && wx < -2.3f) {                              /* 일청담: 연못. 둘레는 돌 */
        if (wx > -2.6f) return C_GRAY3;
        float rp = sinf(wz * 2.1f + wx * 1.7f - (float)tick_no * 0.3f) + sinf(wz * 0.7f - wx * 2.3f + (float)tick_no * 0.17f);
        if (rp > 1.55f && t < 22.0f) return C_WHITE;
        return rp > 0.6f ? C_CYAN : (dith(x, y, 0.5f) ? C_CYAN : C_BLUE);
    }
    if (ax < 1.75f) {                                        /* 보도 블록 */
        if (t > 22.0f) return s == 2 ? C_WEB : C_GRAY3;
        if (fabsf(ax - 0.5f) < 0.035f && fracf(wz * 0.5f) < 0.5f) return C_WHITE;   /* 차선 */
        if (s == 2) {                                        /* 넓은 돌판 */
            if (fracf(wz / 0.9f) < 0.07f || fracf(wx / 0.9f + 0.5f) < 0.06f) return C_GRAY3;
            return (hsh2((int)floorf(wx / 0.9f), (int)floorf(wz / 0.9f)) & 3) ? C_TEXT : C_WEB;
        }
        int row = (int)floorf(wz / 0.36f);
        float bx = wx / 0.5f + ((row & 1) ? 0.5f : 0.0f);
        if (fracf(wz / 0.36f) < 0.13f || fracf(bx) < 0.09f) return C_GRAY2;
        if (s == 1 && (hsh2((int)floorf(wx * 9.0f), (int)floorf(wz * 9.0f)) % 7u) == 0) return (hsh2(row, 3) & 1) ? C_PINK : C_WHITE;
        return (hsh2((int)floorf(bx), row) % 5u) == 0 ? C_WEB : C_GRAY3;
    }
    if (ax < 1.95f) return C_WHITE;                          /* 연석 */
    if (s == 1 && t < 24.0f && (hsh2((int)floorf(wx * 7.0f), (int)floorf(wz * 7.0f)) % 6u) == 0) return C_PINK;   /* 꽃잎 */
    if (t > 26.0f) return C_GREEN;
    return (((int)floorf(wz / 1.6f) + (int)floorf(ax / 1.2f)) & 1) ? C_GREEN : C_GOOD;   /* 깎은 잔디의 줄무늬 */
}

static color_t wall_a(float v, float u)
{
    if (v < 0.5f) return C_GRAY2;
    if (v > wall_h(seg_at(u)) - 0.25f) return C_GRAY2;
    float fv = fracf((v - 0.5f) / 1.5f), fu = fracf(u / 1.6f);
    if (fv > 0.3f && fv < 0.8f && fu > 0.15f && fu < 0.85f) return fv < 0.4f && fu < 0.3f ? C_WHITE : C_WING;
    if (fu > 0.47f && fu < 0.53f) return C_WEB;
    return C_TEXT;
}

static void props_a(canvas_t *cv, const cam_t *c)
{
    /* 정문: 돌기둥 둘과 위의 보, 그 위에 선 붉은 글자 KNU */
    float gz = look == 1 ? 2.0f * seg_len + 30.0f : 30.0f, dz = dep(c, gz);   /* 정면 구도에서는 판의 끝 무렵에 정문을 나선다 */
    if (dz > 0.6f && dz < VIEW_FAR) {
        for (int s = -1; s <= 1; s += 2) {
            float x0 = s < 0 ? -3.7f : 2.5f;
            solid(cv, c, x0, x0 + 1.2f, 0.0f, 4.4f, gz, 1.0f, C_GRAY3, C_GRAY2);
            box(cv, c, x0 + 0.12f, x0 + 1.08f, 4.0f, 4.15f, dz, C_WEB);
            box(cv, c, x0 + 0.12f, x0 + 1.08f, 0.0f, 0.5f, dz, C_GRAY2);
        }
        solid(cv, c, -4.0f, 4.0f, 4.4f, 4.95f, gz, 1.0f, C_GRAY2, C_GRAY1);
        word3d(cv, c, "KNU", 0.0f, 5.1f, dz, 0.3f, C_RED, C_BLACK);
    }
    FOR_SLOTS(c, i, 2.6f) {
        float z = (float)i * 2.6f, d = dep(c, z);
        int s = seg_at(z);
        for (int side = -1; side <= 1; side += 2) {
            uint32_t h = hsh2(i, side);
            if (s == 1) {                                    /* 벚나무 가로수: 줄기와 분홍 잎. 위에서 서로 맞닿아 굴처럼 덮는다 */
                float tx = (float)side * (2.45f + (float)(h % 3u) * 0.12f);
                solid(cv, c, tx - 0.14f, tx + 0.14f, 0.0f, 2.3f, z, 0.25f, C_BROWN, C_FLY_BODY);
                blob(cv, c, tx - (float)side * 0.3f, 3.0f, d, 1.55f, 0.95f, C_PINK, C_WHITE, C_PURPLE, h);
                continue;
            }
            if (i % 3 == 0) {                                /* 가로등 */
                float lx = (float)side * 2.15f;
                solid(cv, c, lx - 0.06f, lx + 0.06f, 0.0f, 2.9f, z, 0.1f, C_GRAY1, C_BLACK);
                solid(cv, c, lx - 0.2f, lx + 0.2f, 2.9f, 3.15f, z, 0.2f, C_WHITE, C_GRAY3);
            }
            if (s == 2 && side < 0) continue;                /* 연못 쪽 */
            if (i % 3 == 1) {                                /* 둥근 나무 */
                float tx = (float)side * (3.8f + (float)(h % 4u) * 0.3f);
                solid(cv, c, tx - 0.15f, tx + 0.15f, 0.0f, 1.6f, z, 0.25f, C_BROWN, C_FLY_BODY);
                blob(cv, c, tx, 2.4f, d, 1.1f, 1.05f, C_GREEN, C_GOOD, C_GREEN, h);
            } else if (s == 0 && i % 3 == 2) {               /* 둥근 관목과 꽃 */
                blob(cv, c, (float)side * 2.7f, 0.35f, d, 0.55f, 0.38f, C_GOOD, (h & 1) ? C_YELLOW : C_PINK, C_GREEN, h);
            } else if (s == 2 && i % 3 == 2) {               /* 벤치 */
                float bx = 2.5f;
                solid(cv, c, bx - 0.1f, bx + 0.9f, 0.0f, 0.42f, z, 0.6f, C_BROWN, C_FLY_BODY);
                solid(cv, c, bx + 0.7f, bx + 0.9f, 0.42f, 0.95f, z, 0.6f, C_BROWN, C_FLY_BODY);
            }
        }
    }
    /* 일청담의 분수: 연못 가운데에서 물줄기가 솟고 물방울이 떨어진다 */
    FOR_SLOTS(c, i, 18.0f) {
        float z = (float)i * 18.0f + 6.0f, d = dep(c, z);
        if (seg_at(z) != 2 || seg_at(z - 6.0f) != 2 || d < 0.6f || d > VIEW_FAR) continue;
        float fxw = -5.0f;
        solid(cv, c, fxw - 1.5f, fxw + 1.5f, 0.0f, 0.4f, z, 1.6f, C_GRAY3, C_GRAY2);
        box(cv, c, fxw - 1.5f, fxw + 1.5f, 0.32f, 0.4f, d, C_WEB);
        float pulse = 0.3f * sinf((float)tick_no * 0.4f);
        for (int e = -1; e <= 1; e += 2)
            solid(cv, c, fxw + (float)e * 0.7f - 0.08f, fxw + (float)e * 0.7f + 0.08f, 0.4f, 2.3f - pulse, z + 0.6f, 0.1f, C_WING, C_CYAN);
        solid(cv, c, fxw - 0.15f, fxw + 0.15f, 0.4f, 4.2f + pulse, z + 0.8f, 0.1f, C_WHITE, C_WING);
        blob(cv, c, fxw, 4.25f + pulse, d + 0.8f, 0.45f, 0.3f, C_WHITE, C_WING, C_WING, 3);
        for (int j = 0; j < 20; j++) {                       /* 물방울: 포물선 */
            float a = (float)((tick_no + j * 3) % 14) / 14.0f, dir = (j & 1) ? 1.0f : -1.0f;
            float top = (j % 4 == 0 ? 4.0f : 2.2f) + pulse;
            float px = fxw + dir * (0.2f + a * (0.9f + (float)(j % 3) * 0.3f)), py = 0.4f + top * (1.0f - (2.0f * a - 0.3f) * (2.0f * a - 0.3f) / 0.49f * 0.5f);
            if (py < 0.4f) continue;
            box(cv, c, px - 0.07f, px + 0.07f, py - 0.07f, py + 0.07f, d + 0.8f, (j % 3) ? C_WING : C_WHITE);
        }
    }
    if (seg_at(wat(c, 4.0f)) == 1)                            /* 떨어지는 꽃잎(화면 자리) */
        for (int j = 0; j < 16; j++) {
            uint32_t h = hsh((uint32_t)j * 977u);
            int x = (int)((h % 140u + (uint32_t)tick_no * (1u + (uint32_t)j % 2u)) % 110u) - 8;
            int y = HUD_H + (int)((h >> 8) % 70u + (uint32_t)tick_no * 2u) % 72;
            ui_px(cv, x, y, j % 3 ? C_PINK : C_WHITE);
            if (j % 4 == 0) ui_px(cv, x + 1, y, C_PINK);
        }
}

/* ---- 나: IT대학 건물 안 복도 ---- */
static color_t floor_b(int s, float wx, float wz, float t, int x, int y)
{
    if (t > 24.0f) return s == 1 ? C_GRAY3 : C_WEB;
    if (s == 1) {                                            /* 계단참: 화강암 판 */
        if (fracf(wz / 0.9f) < 0.06f || fracf(wx / 0.9f) < 0.05f) return C_GRAY2;
        return (hsh2((int)floorf(wx * 6.0f), (int)floorf(wz * 6.0f)) % 5u) == 0 ? C_WEB : C_GRAY3;
    }
    float lz = fracf(wz / 4.0f);                             /* 천장 등이 바닥에 비친다 */
    if (fabsf(wx) < 0.35f && lz < 0.2f && t < 16.0f && dith(x, y, 0.4f)) return C_WHITE;
    if (s == 2) {
        if (fabsf(fabsf(wx) - 1.75f) < 0.09f) return C_BLUE;                     /* 실습실 앞 안내선 */
        return ((int)floorf(wz / 0.8f) + (int)floorf(wx / 0.8f + 10.0f)) & 1 ? C_WING : C_WEB;
    }
    if (fracf(wz) < 0.05f || fracf(wx + 0.5f) < 0.04f) return C_GRAY3;
    return C_WEB;
}

static color_t ceil_b(int s, float wx, float wz, float t)
{
    if (t > 24.0f) return C_WEB;
    float lz = fracf(wz / 4.0f);
    if (s == 1) {                                            /* 계단참: 둥근 등 */
        float dx = wx, dzz = (lz - 0.15f) * 4.0f;
        if (dx * dx + dzz * dzz < 0.16f) return C_WHITE;
        return fracf(wz / 0.6f) < 0.06f ? C_GRAY3 : C_TEXT;
    }
    if (fabsf(wx) < 0.6f && lz < 0.28f) return lz < 0.03f || lz > 0.25f || fabsf(wx) > 0.52f ? C_WING : C_WHITE;
    if (fracf(wz / 0.6f) < 0.05f || fracf(wx / 0.6f) < 0.05f) return C_GRAY3;
    return C_TEXT;
}

static color_t wall_b(int s, int side, float v, float u, float t)
{
    if (v < 0.15f) return C_GRAY1;                           /* 걸레받이 */
    if (t > 24.0f) return C_WEB;
    if (s == 1) {
        if (side < 0) {                                      /* 계단참의 큰 창: 하늘과 나무 */
            float fu = fracf(u / 2.4f);
            if (v > 0.9f && v < 3.1f && fu > 0.05f && fu < 0.95f) {
                if (fabsf(fu - 0.5f) < 0.025f || fabsf(v - 2.0f) < 0.04f) return C_WHITE;
                if (v < 1.5f + 0.3f * sinf(u * 1.7f)) return (hsh2((int)(u * 5.0f), (int)(v * 5.0f)) & 3) ? C_GREEN : C_GOOD;
                return v > 2.5f ? C_CYAN : C_WING;
            }
            return v < 0.9f ? C_GRAY3 : C_WEB;
        }
        int n = (int)floorf(u / 0.45f);                      /* 위로 오르는 계단의 옆모습과 난간 */
        float top = (float)(n % 8) * 0.38f;
        if (v < top) return v > top - 0.06f ? C_WHITE : (fracf(u / 0.45f) < 0.12f ? C_GRAY2 : C_GRAY3);
        if (v > top + 0.85f && v < top + 0.95f) return C_GRAY1;
        if (v < top + 0.9f && fracf(u / 0.45f) < 0.08f && (n & 1)) return C_GRAY1;
        return C_WEB;
    }
    if (v > 1.0f && v < 1.1f) return C_RED;                  /* 벽을 따라 도는 붉은 띠 */
    if (s == 2) {                                            /* 실습실 창: 어두운 방, 줄지어 켜진 모니터 */
        float fu = fracf(u / 5.0f);
        if (v > 1.2f && v < 2.6f && fu > 0.06f && fu < 0.94f) {
            if (fabsf(v - 1.9f) < 0.03f) return C_GRAY1;
            float mv = fracf((v - 1.2f) / 0.7f), mu = fracf(u / 0.55f);
            if (mv > 0.25f && mv < 0.7f && mu > 0.12f && mu < 0.88f) {
                uint32_t h = hsh2((int)floorf(u / 0.55f), (int)floorf((v - 1.2f) / 0.7f) + side * 7);
                static const color_t scr[4] = { C_CYAN, C_GOOD, C_BLUE, C_PURPLE };
                if (mv > 0.35f && mv < 0.6f && fracf(mu * 3.0f + (float)(h % 5u) * 0.2f) < 0.5f && ((int)(mv * 12.0f) & 1)) return C_WHITE;
                return scr[h % 4u];
            }
            return C_BG;
        }
        return v < 1.0f ? C_GRAY3 : C_WEB;
    }
    /* 복도: 왼쪽은 강의실 문, 오른쪽은 게시판과 사물함 */
    float fu = fracf(u / 7.0f) * 7.0f;
    if (side < 0 && fu > 2.0f && fu < 3.2f && v < 2.35f) {
        if (fu < 2.07f || fu > 3.13f || v > 2.28f) return C_GRAY1;
        if (v > 1.35f && v < 1.95f && fu > 2.25f && fu < 2.95f) return C_WING;
        if (v > 0.95f && v < 1.05f && fu > 2.9f && fu < 3.05f) return C_YELLOW;
        return C_BROWN;
    }
    if (side > 0 && fu > 0.5f && fu < 2.6f && v > 1.25f && v < 2.25f) {           /* 게시판과 붙은 종이 */
        if (fu < 0.56f || fu > 2.54f || v < 1.31f || v > 2.19f) return C_GRAY1;
        uint32_t h = hsh2((int)floorf(u / 0.3f), (int)floorf(v / 0.25f));
        static const color_t note[6] = { C_PINK, C_YELLOW, C_WHITE, C_CYAN, C_BROWN, C_BROWN };
        if (fracf(u / 0.3f) > 0.15f && fracf(v / 0.25f) > 0.15f) return note[h % 6u];
        return C_BROWN;
    }
    if (side > 0 && fu > 3.4f && fu < 6.6f && v < 2.0f) {                         /* 사물함 */
        float lu = fracf((fu - 3.4f) / 0.53f);
        if (lu < 0.07f || v > 1.95f || fabsf(v - 1.0f) < 0.03f) return C_GRAY1;
        if (fabsf(v - 1.75f) < 0.04f || fabsf(v - 0.75f) < 0.04f) return C_GRAY2;
        if (lu > 0.75f && lu < 0.85f && (fabsf(v - 1.4f) < 0.07f || fabsf(v - 0.4f) < 0.07f)) return C_WHITE;
        return C_BLUE;
    }
    return v < 1.0f ? C_GRAY3 : C_WEB;
}

static void props_b(canvas_t *cv, const cam_t *c)
{
    /* 매달린 표지 글자: 처음의 IT, 실습실 구간 들머리의 ELEC462 */
    float zs[2] = { 30.0f, 2.0f * seg_len + 8.0f };
    const char *ws[2] = { "IT", "ELEC462" };
    for (int k = 0; k < 2; k++) {
        float dz = dep(c, zs[k]);
        if (dz < 0.6f || dz > VIEW_FAR) continue;
        float p = k ? 0.12f : 0.22f, w = (float)((int)strlen(ws[k]) * 5) * p;
        box(cv, c, -w * 0.4f, -w * 0.4f + 0.03f, 3.0f, LAB_CEIL, dz, C_GRAY1);      /* 매단 줄 */
        box(cv, c, w * 0.4f, w * 0.4f + 0.03f, 3.0f, LAB_CEIL, dz, C_GRAY1);
        word3d(cv, c, ws[k], 0.0f, 2.35f, dz, p, C_RED, C_GRAY1);
    }
    FOR_SLOTS(c, i, 4.0f) {
        float z = (float)i * 4.0f, d = dep(c, z);
        int s = seg_at(z);
        uint32_t h = hsh2(i, 5);
        if (s == 0 && i % 4 == 1) {                          /* 자판기: 오른쪽 벽에 붙어 통로 쪽으로 나와 있다 */
            float x0 = 2.0f;
            side_quad(cv, c, x0, z, z + 0.9f, 0.0f, 2.1f, C_RED);
            side_quad(cv, c, x0, z + 0.1f, z + 0.8f, 1.0f, 1.9f, C_WHITE);
            for (int j = 0; j < 3; j++) side_quad(cv, c, x0, z + 0.15f + 0.22f * (float)j, z + 0.27f + 0.22f * (float)j, 1.15f, 1.45f, (j + i) % 3 == 0 ? C_ORANGE : ((j + i) % 3 == 1 ? C_CYAN : C_GOOD));
            side_quad(cv, c, x0, z + 0.2f, z + 0.7f, 0.25f, 0.45f, C_BLACK);
            solid(cv, c, x0, 2.7f, 0.0f, 2.1f, z, 0.0f, C_RED, C_RED);
            box(cv, c, x0 + 0.08f, 2.62f, 1.9f, 2.02f, d, C_WHITE);
        } else if (i % 4 == 3) {                             /* 화분 */
            float px = (h & 1) ? 2.25f : -2.25f;
            solid(cv, c, px - 0.25f, px + 0.25f, 0.0f, 0.5f, z, 0.4f, s == 1 ? C_GRAY3 : C_BROWN, C_FLY_BODY);
            blob(cv, c, px, 0.95f, d, 0.42f, 0.5f, C_GREEN, C_GOOD, C_GREEN, h);
        } else if (s != 1 && i % 4 == 2) {                   /* 소화기 */
            float px = -2.6f;
            solid(cv, c, px, px + 0.18f, 0.25f, 0.75f, z, 0.18f, C_RED, C_RED);
        }
    }
}

/* ---- 다: 해 질 녘에서 밤의 캠퍼스 ---- */
static int lamp_lit(int s) { return s > 0 || tick_no % 40 < 38; }
static color_t floor_c(int s, float wx, float wz, float t, int x, int y)
{
    float ax = fabsf(wx);
    if (s > 0 && ax < 3.4f) {                                /* 가로등 불빛이 바닥에 고인다 */
        float lz = wz - (floorf(wz / 5.0f) * 5.0f + 2.5f);
        float dd = (ax - 2.1f) * (ax - 2.1f) * 0.7f + lz * lz;
        if (dd < 1.5f && dith(x, y, 0.62f - dd / 2.4f)) return dd < 0.4f ? C_YELLOW : C_WARN;
    }
    if (ax < 1.8f) {                                         /* 아스팔트와 차선 */
        if (fabsf(ax - 0.5f) < 0.045f && fracf(wz * 0.5f) < 0.5f && t < 30.0f) return s ? C_YELLOW : C_WHITE;
        if (t < 14.0f && (hsh2((int)floorf(wx * 10.0f), (int)floorf(wz * 10.0f)) % 9u) == 0) return s ? C_GRAY2 : C_GRAY3;
        if (s == 0) return t > 18.0f && dith(x, y, 0.5f) ? C_ORANGE : C_GRAY2;  /* 노을빛이 길에 비친다 */
        return C_GRAY1;
    }
    if (ax < 1.95f) return C_GRAY3;
    if (ax < 3.2f) {
        if (fracf(wz / 0.5f) < 0.12f || fracf(ax / 0.6f) < 0.1f) return s ? C_BG : C_GRAY1;
        return s ? C_GRAY1 : C_GRAY2;
    }
    if (s == 1 && t < 20.0f && (hsh2((int)floorf(wx * 3.0f), (int)floorf(wz * 3.0f)) % 23u) == 0 &&
        ((uint32_t)tick_no / 3 + (uint32_t)x) % 4u) return C_YELLOW;                 /* 반딧불 */
    if (s == 0) return dith(x, y, 0.25f) ? C_ORANGE : C_GREEN;
    return dith(x, y, 0.5f) ? C_GREEN : C_BG;
}

static color_t wall_c(int s, int side, float v, float u)
{
    if (s == 0) {                                            /* 노을 속 건물: 어두운 벽, 몇 개 켜진 창 */
        float fv = fracf(v / 1.2f), fu = fracf(u / 1.3f);
        if (fv > 0.35f && fv < 0.75f && fu > 0.25f && fu < 0.75f)
            return (hsh2((int)floorf(u / 1.3f), (int)floorf(v / 1.2f) + side) % 3u) == 0 ? C_ORANGE : C_GRAY1;
        return C_BG;
    }
    if (s == 1) {                                            /* 석조 건물: 돌 쌓기, 기둥, 따뜻하게 켜진 창 */
        float fu = fracf(u / 3.0f);
        if (fu < 0.12f) return fracf(v / 0.5f) < 0.08f ? C_GRAY2 : C_WEB;          /* 기둥 */
        float fv = fracf(v / 1.8f);
        if (v > 0.6f && fv > 0.25f && fv < 0.8f && fu > 0.3f && fu < 0.85f) {
            if (fabsf(fu - 0.575f) < 0.025f || fabsf(fv - 0.52f) < 0.03f) return C_GRAY1;
            return (hsh2((int)floorf(u / 3.0f), (int)floorf(v / 1.8f)) % 4u) ? C_WARN : C_YELLOW;
        }
        int row = (int)floorf(v / 0.3f);
        if (fracf(v / 0.3f) < 0.12f || fracf(u / 0.6f + ((row & 1) ? 0.5f : 0.0f)) < 0.06f) return C_GRAY1;
        return C_GRAY2;
    }
    /* IT대학 건물: 유리 칸, 켜진 방과 꺼진 방 */
    float fv = fracf(v / 1.1f), fu = fracf(u / 0.9f);
    if (fv < 0.12f || fu < 0.1f) return C_GRAY1;
    uint32_t h = hsh2((int)floorf(u / 0.9f), (int)floorf(v / 1.1f) * 3 + side);
    if (h % 5u < 2u) return fv > 0.7f ? C_WHITE : C_CYAN;
    return h % 5u == 2u ? C_BLUE : C_BG;
}

static void props_c(canvas_t *cv, const cam_t *c)
{
    FOR_SLOTS(c, i, 2.5f) {
        float z = (float)i * 2.5f, d = dep(c, z);
        int s = seg_at(z);
        for (int side = -1; side <= 1; side += 2) {
            uint32_t h = hsh2(i, side + 3);
            if (i & 1) {                                     /* 가로등(5마다): 기둥, 머리, 둘레의 빛 */
                float lx = (float)side * 2.1f;
                solid(cv, c, lx - 0.06f, lx + 0.06f, 0.0f, 2.8f, z, 0.1f, C_GRAY1, C_BLACK);
                solid(cv, c, lx - 0.22f, lx + 0.22f, 2.8f, 3.05f, z, 0.2f, C_GRAY1, C_BLACK);
                if (lamp_lit(s)) {
                    if (s > 0 && d < 30.0f) blob(cv, c, lx, 2.75f, d, 0.55f, 0.3f, C_WARN, C_NONE, C_WARN, h);
                    box(cv, c, lx - 0.17f, lx + 0.17f, 2.7f, 2.82f, d, C_YELLOW);
                    box(cv, c, lx - 0.08f, lx + 0.08f, 2.72f, 2.8f, d, C_WHITE);
                }
            } else if (s == 1 && side > 0) {                 /* 석조 건물 맞은편: 어두운 나무 */
                float tx = 4.2f + (float)(h % 3u) * 0.4f;
                solid(cv, c, tx - 0.14f, tx + 0.14f, 0.0f, 1.8f, z, 0.25f, C_FLY_BODY, C_BLACK);
                blob(cv, c, tx, 2.7f, d, 1.3f, 1.2f, C_GREEN, C_NONE, C_BG, h);
            } else if (s != 1 && (i % 4) == 2 && side < 0) { /* 벤치 */
                solid(cv, c, -3.0f, -2.3f, 0.0f, 0.42f, z, 0.6f, s ? C_BROWN : C_FLY_BODY, C_FLY_BODY);
            }
        }
    }
    /* IT대학 건물 지붕의 붉은 글자 */
    for (int k = 0; k < 4; k++) {
        float z = 2.0f * seg_len + 14.0f + (float)k * 36.0f, dz = dep(c, z);
        if (dz < 0.6f || dz > VIEW_FAR || seg_at(z) != 2) continue;
        word3d(cv, c, "IT", k ? 4.8f : -4.8f, 7.1f, dz, 0.3f, (tick_no / 10) % 6 ? C_RED : C_PINK, C_BG);
    }
}

/* 통로 전체: 픽셀마다 광선이 처음 닿는 면을 구해 칠한다 */
static void scene_draw(canvas_t *cv, const cam_t *c)
{
    cur_hor = HZ(c);
    for (int y = HUD_H; y < PANE_H - MIR_H; y++) {
        float ry = (float)(cur_hor - y) / FOCAL;
        for (int x = 0; x < PANE_W; x++) {
            float rx = (float)(x - CX) / FOCAL, t = 1e9f;
            int surf = S_SKY, side = 0;
            if (ry < 0.0f) { t = -c->h / ry; surf = S_FLOOR; }
            else if (look == 2 && ry > 0.0f) { t = (LAB_CEIL - c->h) / ry; surf = S_CEIL; }
            if (rx != 0.0f) {
                int sd = rx < 0.0f ? -1 : 1;
                for (int ps = 0; ps < 3; ps++) {             /* 구간마다 벽의 자리가 달라서 구간마다의 벽을 다 본다 */
                    float wxp = wall_x(ps, sd);
                    if (wxp == 0.0f) continue;
                    float tw = ((float)sd * wxp - c->x) / rx;
                    if (tw <= 0.0f || tw >= t) continue;
                    float wz = wat(c, tw), wy = c->h + ry * tw;
                    int s = seg_at(wz);
                    if (wall_x(s, sd) != wxp || wy < 0.0f || wy > wall_h(s)) continue;
                    t = tw; surf = S_WALL; side = sd;
                }
            }
            color_t col;
            float wx = c->x + rx * t, wy = c->h + ry * t, wz = wat(c, t);
            if (surf == S_SKY) {
                int s = sky_seg(c, x, y);
                col = look == 1 ? sky_a(s, x, y) : (look == 3 ? sky_c(s, x, y) : C_WEB);
            } else if (look == 2 && t > VIEW_FAR) {
                col = C_WHITE;                               /* 복도 끝은 밝다 */
            } else {
                int s = seg_at(wz);
                if (surf == S_FLOOR) col = look == 1 ? floor_a(s, wx, wz, t, x, y) : (look == 2 ? floor_b(s, wx, wz, t, x, y) : floor_c(s, wx, wz, t, x, y));
                else if (surf == S_CEIL) col = ceil_b(s, wx, wz, t);
                else col = look == 1 ? wall_a(wy, wz) : (look == 2 ? wall_b(s, side, wy, wz, t) : wall_c(s, side, wy, wz));
            }
            ui_px(cv, x, y, col);
        }
    }
    if (look == 1) props_a(cv, c);
    else if (look == 2) props_b(cv, c);
    else props_c(cv, c);
}

/* ---- 장애물: 자리와 크기는 그대로, 구간에 맞는 모습. 무엇을 할지(옆으로, 점프, 숙이기)는 색으로도 같게 남긴다 ---- */
static void obstacle_look(canvas_t *cv, const cam_t *c, int k)
{
    float dz = dep(c, ob[k].z);
    if (dz < 0.6f || dz > VIEW_FAR) return;
    int s = seg_at(ob[k].z);
    if (ob[k].kind == OB_BAR) {                              /* 낮은 차단 막대: 빨강과 노랑 줄무늬. 뛰어넘는다 */
        for (int e = -1; e <= 1; e += 2) solid(cv, c, (float)e * HALF - 0.08f, (float)e * HALF + 0.08f, 0.0f, 0.5f, ob[k].z, 0.12f, C_GRAY1, C_BLACK);
        solid(cv, c, -HALF, HALF, 0.12f, 0.42f, ob[k].z, 0.12f, C_RED, C_RED);
        for (int i = 0; i < 8; i += 2) box(cv, c, -HALF + 0.4f * (float)i, -HALF + 0.4f * (float)(i + 1), 0.12f, 0.42f, dz, C_YELLOW);
        if (look == 3 && (tick_no / 4) % 2) for (int e = -1; e <= 1; e += 2) box(cv, c, (float)e * HALF - 0.06f, (float)e * HALF + 0.06f, 0.5f, 0.6f, dz, C_YELLOW);
        return;
    }
    if (ob[k].kind == OB_BEAM) {                             /* 머리 높이의 현수막: 밑으로 미끄러진다 */
        for (int e = -1; e <= 1; e += 2) solid(cv, c, (float)e * (HALF + 0.05f) - 0.06f, (float)e * (HALF + 0.05f) + 0.06f, 0.0f, 1.7f, ob[k].z, 0.1f, C_GRAY1, C_BLACK);
        solid(cv, c, -HALF, HALF, 1.0f, 1.55f, ob[k].z, 0.05f, C_ORANGE, C_ORANGE);
        box(cv, c, -HALF, HALF, 1.0f, 1.07f, dz, C_YELLOW);
        box(cv, c, -HALF, HALF, 1.48f, 1.55f, dz, C_YELLOW);
        for (int i = 0; i < 6; i++) {                        /* 삼각 깃 무늬 */
            float x0 = -HALF + 0.25f + 0.5f * (float)i;
            box(cv, c, x0, x0 + 0.2f, 1.2f, 1.35f, dz, look == 3 && (tick_no / 3 + i) % 2 ? C_WHITE : C_YELLOW);
        }
        return;
    }
    for (int lane = -1; lane <= 1; lane++) {
        if (!(ob[k].lanes & (1 << (lane + 1)))) continue;
        float x0 = (float)lane - 0.45f, x1 = (float)lane + 0.45f;
        if (ob[k].kind == OB_PILLAR) {
            if (look == 1) {                                 /* 화단: 돌 바탕 위의 덤불과 꽃 */
                solid(cv, c, x0, x1, 0.0f, 0.8f, ob[k].z, 0.6f, C_GRAY3, C_GRAY2);
                solid(cv, c, x0 + 0.04f, x1 - 0.04f, 0.8f, 2.6f, ob[k].z + 0.05f, 0.5f, s == 1 ? C_PINK : C_GREEN, s == 1 ? C_PURPLE : C_GOOD);
                for (int j = 0; j < 7; j++) {
                    uint32_t h = hsh2(k * 7 + j, lane);
                    float fx0 = x0 + 0.1f + (float)(h % 60u) * 0.012f, fy = 0.95f + (float)((h >> 8) % 140u) * 0.012f;
                    box(cv, c, fx0, fx0 + 0.1f, fy, fy + 0.1f, dz, s == 1 ? C_WHITE : (j & 1 ? C_YELLOW : C_PINK));
                }
            } else if (look == 2) {                          /* 바퀴 달린 화이트보드 */
                solid(cv, c, x0, x1, 0.25f, 2.6f, ob[k].z, 0.12f, C_GRAY2, C_GRAY1);
                box(cv, c, x0 + 0.06f, x1 - 0.06f, 0.55f, 2.52f, dz, C_WHITE);
                box(cv, c, x0 + 0.15f, x0 + 0.6f, 2.1f, 2.16f, dz, C_BLUE);
                box(cv, c, x0 + 0.15f, x0 + 0.45f, 1.85f, 1.91f, dz, C_BLUE);
                box(cv, c, x0 + 0.2f, x1 - 0.2f, 1.3f, 1.36f, dz, C_RED);
                box(cv, c, x0 + 0.3f, x1 - 0.15f, 1.05f, 1.11f, dz, C_GOOD);
                box(cv, c, x0, x1, 0.4f, 0.48f, dz, C_GRAY1);
                box(cv, c, x0 + 0.05f, x0 + 0.15f, 0.0f, 0.12f, dz, C_BLACK);
                box(cv, c, x1 - 0.15f, x1 - 0.05f, 0.0f, 0.12f, dz, C_BLACK);
            } else {                                         /* 불 켜진 안내 기둥 */
                solid(cv, c, x0, x1, 0.0f, 2.6f, ob[k].z, 0.5f, C_GRAY1, C_BLACK);
                box(cv, c, x0 + 0.1f, x1 - 0.1f, 0.6f, 2.35f, dz, s == 0 ? C_ORANGE : (s == 1 ? C_WARN : C_CYAN));
                box(cv, c, x0 + 0.2f, x1 - 0.2f, 1.9f, 2.2f, dz, C_WHITE);
                box(cv, c, x0 + 0.2f, x1 - 0.2f, 1.2f, 1.3f, dz, C_WHITE);
                box(cv, c, x0 + 0.2f, x1 - 0.35f, 0.9f, 1.0f, dz, C_WHITE);
            }
        } else {                                             /* 끈끈이: 바닥에 퍼진 초록 웅덩이와 거품 */
            float z0 = ob[k].z - 0.4f, z1 = ob[k].z + 0.9f;
            float g0 = dep(c, z0), g1 = dep(c, z1);
            if (g0 > g1) { float tg = g0; g0 = g1; g1 = tg; }
            int ya = py_of(c, 0.0f, g1), yb = py_of(c, 0.0f, g0 > 0.6f ? g0 : 0.6f);
            for (int y = ya; y <= yb && y < PANE_H; y++) {
                if (y <= HZ(c)) continue;
                float rz = FOCAL * c->h / (float)(y - HZ(c)), v = (wat(c, rz) - z0) / (z1 - z0);
                if (v < 0.0f || v > 1.0f) continue;
                float w = 0.47f * sqrtf(1.0f - (2.0f * v - 1.0f) * (2.0f * v - 1.0f)) * (1.0f + 0.08f * sinf(v * 19.0f));
                int xa = px_of(c, (float)lane - w, rz), xb = px_of(c, (float)lane + w, rz);
                ui_rect(cv, xa - 1, y, xb - xa + 3, 1, C_BLACK);
                ui_rect(cv, xa, y, xb - xa + 1, 1, C_GREEN);
                if (v > 0.55f && v < 0.75f) ui_rect(cv, xa + (xb - xa) / 4, y, (xb - xa) / 4 + 1, 1, C_GOOD);
            }
            for (int j = 0; j < 3; j++) {                    /* 거품이 솟았다 터진다 */
                int a = (tick_no + j * 4) % 12;
                float bx = (float)lane - 0.25f + 0.25f * (float)j, by = 0.03f * (float)a;
                if (a < 9) box(cv, c, bx - 0.05f, bx + 0.05f, by, by + 0.1f, dz + 0.2f * (float)j, a < 7 ? C_GOOD : C_WHITE);
            }
        }
    }
}

/* ---- 달리는 사람: 로비와 판정 화면의 사람(ui/assets/person.spr)과 같은 사람 ----
 * stages/run/assets/runner.spr(18x28칸)를 거리에 맞춰 키워 그린다. 정면 구도의 카메라에는 앞모습(달리기 4장, 겁먹고 달리기 2장,
 * 좌우 기울기, 점프, 슬라이드, 부딪힘, 물려 놀람, 엎어짐)을, 초파리의 눈(앞을 보는 카메라)에는 뒷모습을 보인다.
 * 옷의 세 색(C_WING 빛, C_CYAN 몸, C_BLUE 그늘)은 runner_seat.spr에 적은 참가자 색(로비의 순서)으로 바꿔 그린다 */
enum { RF_RUN = 0, RF_SCARED = 4, RF_LEAN_L = 6, RF_LEAN_R, RF_JUMP, RF_SLIDE, RF_HIT, RF_SURPRISED, RF_DOWN,
       RF_BACK = 13, RF_BACK_JUMP = 17, RF_BACK_SLIDE };
#define RUN_U    0.0586f                 /* 사람 그림 한 칸의 월드 크기(정면 카메라에서 내 캐릭터가 한 칸 = 한 점) */
static sprite_id_t spr_runner, spr_seat, spr_chaser;
static color_t seat_col[3][3];           /* 자리마다 빛, 몸, 그늘 */

/* 그림을 읽어 둔다. 하나라도 없으면 0을 돌려준다(그러면 뒤에서 보는 지금 모습으로 그린다) */
static int load_art(void)
{
    spr_runner = ui_sprite_load("runner");
    spr_seat   = ui_sprite_load("runner_seat");
    spr_chaser = ui_sprite_load("chaser");
    int w = 0, h = 0;
    const color_t *px = ui_sprite_pixels(spr_seat, 0, &w, &h);
    if (spr_runner == SPR_MISSING || spr_seat == SPR_MISSING || spr_chaser == SPR_MISSING || !px || w < 3 || h < 3) return 0;
    for (int s = 0; s < 3; s++)
        for (int j = 0; j < 3; j++) seat_col[s][j] = px[s * w + j];
    return 1;
}

/* 그림 하나를 (x, 바닥 높이 y0, 거리 dz)에 unit 크기로 키워 그린다. 아래에서 둘째 줄의 아래가 y0이다(맨 아래 줄은 테두리).
 * seat가 0 이상이면 옷의 세 색을 그 자리의 색으로 바꾸고, flash면 테두리 밖을 희게 칠한다 */
static void blit_spr(canvas_t *cv, const cam_t *c, sprite_id_t id, int frame, float unit, float x, float y0, float dz, int seat, int flash)
{
    int w = 0, h = 0;
    const color_t *px = ui_sprite_pixels(id, frame, &w, &h);
    if (!px || dz < 0.5f) return;
    static const color_t CLOTH[3] = { C_WING, C_CYAN, C_BLUE };
    float hw = (float)w * 0.5f * unit;
    float l = (float)CX + FOCAL * (x - hw - c->x) / dz, r = (float)CX + FOCAL * (x + hw - c->x) / dz;
    float t = (float)HZ(c) + FOCAL * (c->h - (y0 + (float)(h - 1) * unit)) / dz, b = (float)HZ(c) + FOCAL * (c->h - (y0 - unit)) / dz;
    int xa = (int)floorf(l), xb = (int)ceilf(r), ya = (int)floorf(t), yb = (int)ceilf(b);
    if (xa < 0) xa = 0;
    if (xb > PANE_W) xb = PANE_W;
    if (ya < HUD_H) ya = HUD_H;
    if (yb > PANE_H - MIR_H) yb = PANE_H - MIR_H;
    for (int py = ya; py < yb; py++) {
        int sy = (int)(((float)py + 0.5f - t) / (b - t) * (float)h);
        if (sy < 0 || sy >= h) continue;
        for (int qx = xa; qx < xb; qx++) {
            int sx = (int)(((float)qx + 0.5f - l) / (r - l) * (float)w);
            if (sx < 0 || sx >= w) continue;
            color_t k = px[sy * w + sx];
            if (!k) continue;
            if (seat >= 0)
                for (int j = 0; j < 3; j++)
                    if (k == CLOTH[j]) { k = seat_col[seat][j]; break; }
            ui_px(cv, qx, py, flash && k != C_BLACK ? C_WHITE : k);
        }
    }
}

static float nearness(const runner_t *r);

static void puff(canvas_t *cv, const cam_t *c, float x, float y, float dz, float s, color_t col)
{
    box(cv, c, x - s, x + s, y, y + s * 1.4f, dz, col);
}

static void runner_look(canvas_t *cv, const cam_t *c, const runner_t *r, int who)
{
    float dz = dep(c, r->z);
    if (dz < 0.6f || dz > VIEW_FAR) return;
    float y0 = jump_z(r), x = r->x, behind = c->back ? 1.0f : -1.0f;   /* 사람의 뒤(먼지가 남는 쪽)는 정면 카메라에서 멀다 */
    int hurt = tick_no <= r->stumble_until;
    box(cv, c, x - 0.34f, x + 0.34f, -0.02f, 0.02f, dz, C_BLACK);                 /* 발밑 그림자 */
    if (hurt) x += (tick_no / 2) % 2 ? 0.06f : -0.06f;
    int k = (tick_no / 2 + who) % 4, frame;
    if (c->back) {
        if (sliding(r)) frame = RF_SLIDE;
        else if (in_air(r)) frame = RF_JUMP;
        else if (hurt) frame = RF_HIT;
        else if (r->lane != r->from_lane && tick_no - r->lane_at <= lane_ticks) frame = r->lane < r->from_lane ? RF_LEAN_L : RF_LEAN_R;
        else if (r->alive && nearness(r) > 0.5f) frame = RF_SCARED + (tick_no / 2) % 2;
        else frame = RF_RUN + k;
    } else {
        frame = sliding(r) ? RF_BACK_SLIDE : (in_air(r) ? RF_BACK_JUMP : RF_BACK + k);
    }
    blit_spr(cv, c, spr_runner, frame, RUN_U, x, y0, dz, who % 3, hurt && (tick_no / 2) % 2 == 0 && tick_no > r->stumble_until - 4);
    /* 발밑 먼지: 발이 닿을 때마다 작은 먼지, 내려앉을 때 큰 먼지, 미끄러지는 동안 계속 */
    if (!sliding(r) && !in_air(r) && !hurt) {
        int a = tick_no % 4;
        float fx0 = x + ((tick_no / 4 + who) % 2 ? 0.16f : -0.16f);
        puff(cv, c, fx0, 0.02f + 0.05f * (float)a, dz + behind * (0.15f + 0.12f * (float)a), 0.05f + 0.025f * (float)a, a < 2 ? C_WHITE : C_GRAY3);
    }
    int land = tick_no - (r->jump_at + jump_ticks);
    if (land >= 0 && land < 5)
        for (int e = -1; e <= 1; e += 2)
            for (int j = 0; j < 2; j++)
                puff(cv, c, x + (float)e * (0.32f + 0.12f * (float)land + 0.12f * (float)j), 0.02f + 0.04f * (float)land, dz + behind * 0.1f * (float)j,
                     0.07f + 0.02f * (float)land, land < 3 ? C_WHITE : C_GRAY3);
    if (sliding(r))
        for (int e = -1; e <= 1; e += 2) {
            int a = (tick_no + (e > 0)) % 3;
            puff(cv, c, x + (float)e * (0.45f + 0.06f * (float)a), 0.02f + 0.06f * (float)a, dz + behind * 0.2f * (float)a, 0.06f + 0.02f * (float)a, a ? C_GRAY3 : C_WHITE);
        }
}

static void draw_corridor(canvas_t *cv, const cam_t *c)
{
    if (look) { scene_draw(cv, c); return; }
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
    if (look) { obstacle_look(cv, c, k); return; }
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
    if (look) { runner_look(cv, c, r, who); return; }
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
    cam_t c = { fx, fz + 0.3f, 0.8f, 0, 0 };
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

/* ---- 정면 구도(기본): 카메라가 달리는 사람들의 앞쪽 위에서 뒤를 돌아본다 ----
 * 사람은 화면 쪽으로 달려오고, 길은 사람 뒤로 멀어지며, 초파리는 뒤에서 정면으로 날아온다. 좌우는 화면 기준이다
 * (월드의 왼쪽 차선이 화면 왼쪽: 그림만 좌우가 맞도록 그리므로 A를 누르면 화면에서 왼쪽으로 간다).
 * 앞으로 올 길은 사람 아래의 짧은 띠뿐이라, 다가오는 장애물은 그 차선의 바닥 칸에 미리 표시한다(draw_marks) */
#define CAM_FRONT  3.4f                  /* 카메라는 내 캐릭터의 이만큼 앞에 있다 */
#define CAM_FH     3.0f                  /* 그 높이 */
#define FRONT_HOR  26                    /* 소실점의 줄 */
#define CHASER_U   0.08f                 /* 초파리 그림 한 칸의 월드 크기(통로를 거의 막는 덩어리로 보이게 크게) */
#define CHASER_FAR 30.0f                 /* 초파리가 이보다 멀어도 이 거리에 그린다(늘 보이게) */

static cam_t front_cam(const runner_t *r) { return (cam_t){ r->x * 0.6f, r->z + CAM_FRONT, CAM_FH, FRONT_HOR, 1 }; }

/* 쫓아오는 초파리(앞모습). 떠서 날갯짓하며 위아래로 흔들리고, 바닥에 그림자가 진다 */
static void draw_chaser(canvas_t *cv, const cam_t *c, float x, float z, float lift, int frame)
{
    float dz = dep(c, z);
    if (dz < 0.6f) return;
    if (dz > CHASER_FAR) dz = CHASER_FAR;
    box(cv, c, x - 0.9f, x + 0.9f, -0.02f, 0.02f, dz, C_BLACK);
    blit_spr(cv, c, spr_chaser, frame, CHASER_U, x, lift, dz, -1, 0);
}

static void draw_chaser_flying(canvas_t *cv, const cam_t *c)
{
    static const int FLAP[4] = { 0, 1, 2, 1 };
    static const float BOB[4] = { 0.0f, 0.06f, 0.12f, 0.06f };
    draw_chaser(cv, c, fx, fz, 0.2f + BOB[(tick_no / 2) % 4], FLAP[tick_no % 4]);
}

/* 다가오는 장애물의 바닥 표시: 내 앞 front_warn 거리 안의 장애물(둘까지)을 그 차선의 바닥 칸에 칠한다.
 * 멀면 화면 아래 가장자리에 있고, 다가올수록 내 발밑으로 올라온다. 칸 위의 그림이 할 일이다:
 * 낮은 막대(뛰어넘기), 높은 막대(슬라이드), 막힌 칸(옆으로), 초록 얼룩(끈끈이) */
static void floor_tile(canvas_t *cv, const cam_t *c, float x0, float x1, float z0, float z1, color_t col)
{
    float d0 = dep(c, z1), d1 = dep(c, z0);                  /* 가까운 쪽, 먼 쪽 */
    if (d0 > d1) { float t = d0; d0 = d1; d1 = t; }
    if (d0 < 0.6f) d0 = 0.6f;
    int ya = py_of(c, 0.0f, d1), yb = py_of(c, 0.0f, d0);
    if (yb > PANE_H - MIR_H - 1) yb = PANE_H - MIR_H - 1;
    for (int y = ya; y <= yb; y++) {
        float dz = y > HZ(c) ? clampf(FOCAL * c->h / (float)(y - HZ(c)), d0, d1) : d1;
        int xl = px_of(c, x0, dz), xr = px_of(c, x1, dz);
        ui_rect(cv, xl, y, xr - xl + 1, 1, (y == ya || y == yb) ? C_BLACK : col);
        ui_px(cv, xl, y, C_BLACK);
        ui_px(cv, xr, y, C_BLACK);
    }
}

static void draw_marks(canvas_t *cv, const cam_t *c, const runner_t *r)
{
    float reach = front_warn * pace();
    for (int k = r->next_ob, n = 0; k < n_ob && n < 2; k++, n++) {
        float d = ob[k].z - r->z;
        if (d > reach) break;
        float f = clampf(d / reach, 0.0f, 1.0f), zm = r->z + 0.25f + f * 0.45f;   /* 멀수록 화면 아래 */
        static const color_t TILE[4] = { C_RED, C_YELLOW, C_ORANGE, C_GREEN };
        for (int lane = -1; lane <= 1; lane++) {
            if (!(ob[k].lanes & (1 << (lane + 1)))) continue;
            floor_tile(cv, c, (float)lane - 0.44f, (float)lane + 0.44f, zm - 0.16f, zm + 0.16f, TILE[ob[k].kind]);
            float dz = dep(c, zm);
            int cx = px_of(c, (float)lane, dz), cy = py_of(c, 0.0f, dz), s = (int)(FOCAL * 0.2f / dz);
            if (s < 2) s = 2;
            switch (ob[k].kind) {
            case OB_PILLAR:                                  /* 막힌 칸: 흰 X */
                for (int i = -s; i <= s; i++) { ui_px(cv, cx + i, cy + i / 2, C_WHITE); ui_px(cv, cx + i, cy - i / 2, C_WHITE); }
                break;
            case OB_BAR:                                     /* 낮은 막대와 위로 꺾쇠 */
                ui_rect(cv, cx - s - 1, cy, 2 * s + 3, 1, C_RED);
                for (int i = 0; i <= s / 2 + 1; i++) { ui_px(cv, cx - i, cy - 2 + i, C_BLACK); ui_px(cv, cx + i, cy - 2 + i, C_BLACK); }
                break;
            case OB_BEAM:                                    /* 높은 막대와 아래로 꺾쇠 */
                ui_rect(cv, cx - s - 1, cy - 2, 2 * s + 3, 1, C_BLACK);
                for (int i = 0; i <= s / 2 + 1; i++) { ui_px(cv, cx - i, cy + 1 - i, C_WHITE); ui_px(cv, cx + i, cy + 1 - i, C_WHITE); }
                break;
            default:                                         /* 끈끈이: 흰 점 셋 */
                ui_px(cv, cx - s / 2, cy, C_WHITE); ui_px(cv, cx + s / 2, cy, C_WHITE); ui_px(cv, cx, cy - 1, C_WHITE);
                break;
            }
        }
    }
}

/* 물린 사람(정면): 같은 시간표로 초파리가 뒤에서 뛰어올라 덮치고(놀란 얼굴), 엎어진 등 뒤에 내려앉아 고개를 숙여 먹는다 */
static void draw_bitten_front(canvas_t *cv, const cam_t *c, const runner_t *r, int who)
{
    int t = since_bite(r);
    float dz = dep(c, r->z);
    if (!fly_rides(who)) {                                   /* 초파리가 다른 사람에게 갔다 */
        if (fz <= r->z) draw_chaser_flying(cv, c);
        blit_spr(cv, c, spr_runner, RF_DOWN, RUN_U, r->x, 0.0f, dz, who % 3, 0);
        if (fz > r->z) draw_chaser_flying(cv, c);
        return;
    }
    int landed = t >= BITE_TICKS - 1;
    float k = bite_reach(t), lift = 0.2f + bite_hop(t) + k * RIDE_LIFT;
    float x = fx + (r->x - fx) * k, z = fz + (r->z - 0.5f - fz) * k;   /* 엎어진 사람의 바로 뒤에 내려앉는다 */
    if (landed) draw_chaser(cv, c, x, z, RIDE_LIFT, (tick_no / 3) % 2 ? 4 : 3);
    else draw_chaser(cv, c, x, z, lift, (tick_no / 2) % 3);
    if (t < SURPRISE_TICKS) blit_spr(cv, c, spr_runner, RF_SURPRISED, RUN_U, r->x, 0.0f, dz, who % 3, 0);
    else {
        box(cv, c, r->x - 0.5f, r->x + 0.5f, -0.02f, 0.02f, dz, C_BLACK);
        blit_spr(cv, c, spr_runner, RF_DOWN, RUN_U, r->x, 0.0f, dz, who % 3, 0);
    }
}

/* 내 칸의 그림(위 띠와 거울은 stage_draw가 그린다). 먼 것부터: 뒤로 지나간 장애물, 초파리, 사람들, 앞으로 올 장애물 */
static void draw_front(canvas_t *me, const runner_t *r, int view)
{
    cam_t c = front_cam(r);
    draw_corridor(me, &c);
    if (r->alive) draw_marks(me, &c, r);
    struct { float z; int kind, idx; } item[MAX_OBS + STAGE_MAX_PLAYERS + 1];
    int n = 0;
    for (int k = 0; k < n_ob; k++) {
        float d = dep(&c, ob[k].z);
        if (d > 0.6f && d < VIEW_FAR) item[n++] = (typeof(item[0])){ ob[k].z, 0, k };
    }
    for (int p = 0; p < n_players; p++)
        if (pl[p].alive || p == view) item[n++] = (typeof(item[0])){ pl[p].z, 1, p };
    if (r->alive || !fly_rides(view)) item[n++] = (typeof(item[0])){ fz < c.z - CHASER_FAR ? c.z - CHASER_FAR : fz, 2, 0 };
    for (int i = 1; i < n; i++)                              /* 가까이 올수록 z가 크다: 작은 것부터 */
        for (int j = i; j > 0 && item[j].z < item[j - 1].z; j--) { typeof(item[0]) t = item[j]; item[j] = item[j - 1]; item[j - 1] = t; }
    for (int i = 0; i < n; i++) {
        if (item[i].kind == 0) draw_obstacle(me, &c, item[i].idx);
        else if (item[i].kind == 2) { if (r->alive) draw_chaser_flying(me, &c); }
        else if (item[i].idx == view && !r->alive) draw_bitten_front(me, &c, r, view);
        else if (pl[item[i].idx].alive) draw_runner(me, &c, &pl[item[i].idx], item[i].idx);
    }
}

void stage_draw(int player, canvas_t *fly_canvas, canvas_t *me)
{
    char buf[24];
    const runner_t *self = &pl[player];
    /* 물린 사람은 물리는 장면을 0.5초 본 뒤 살아 있는 사람을 따라가며 본다(관전). 아무도 없으면 물린 자리에 머문다 */
    int view = view_of(player);
    const runner_t *r = &pl[view];
    cam_t c = { r->x * 0.6f, r->z - CAM_BACK, CAM_H, 0, 0 };

    draw_fly_eye(fly_canvas);

    if (look) draw_front(me, r, view);
    else {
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
    }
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
