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
 *       앞으로 올 길은 사람 아래의 짧은 띠라서, 내 차선을 막는 장애물은 머리 위의 행동 표시(화살표와 키, 줄어드는 고리)와
 *       발밑 판정선으로 다가오는 바닥 칸으로 미리 알린다(draw_cue, draw_marks).
 *       좌우는 화면 기준이다(A를 누르면 화면에서 왼쪽으로). 초파리가 가까워지면 가장자리가 붉어진다.
 *       배경은 판마다 씨앗으로 셋 중 하나(낮의 캠퍼스 길, IT대학 복도, 해 질 녘에서 밤)를 뽑는다.
 *       초파리 칸은 초파리의 자리에서 본 통로와 달아나는 참가자들이고,
 *       그 위에 겹눈의 벌집 무늬를 얹는다.
 *
 * 다른 스테이지와 다른 점: 초파리 한 마리가 모두를 쫓으므로 한 사람의 결과가 다른 사람의 입력에 따라 달라진다
 * (include/stage.h의 약속을 일부러 지키지 않는다). config.ini의 coop = 1로 tools/botcheck.c의 그 검사를 건너뛴다. */
#include "stage.h"
#include "brain.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define MAX_OBS   48
#define HUD_H     17
#define CX        (PANE_W / 2)
#define HOR       40                 /* 지평선의 줄 */
#define FOCAL     58.0f              /* 거리 1에서 길이 1이 차지하는 픽셀 수 */
#define HALF      1.6f               /* 통로의 반폭 */
#define VIEW_FAR  44.0f

enum { OB_PILLAR, OB_BAR, OB_BEAM, OB_GOO };
enum { MSG_NONE, MSG_HIT, MSG_GOO, MSG_TOUCH, MSG_AWAY };

typedef struct {
    float z, x;                  /* 달려온 거리, 옆 자리(-1 왼쪽 차선, 0 가운데, 1 오른쪽) */
    int   lane, from_lane, lane_at;      /* 가려는 차선, 떠난 차선, 옮기기 시작한 틱 */
    int   jump_at, slide_at;     /* 뛴 틱, 미끄러지기 시작한 틱 */
    int   stumble_until, goo_until;
    int   next_ob;               /* 아직 지나지 않은 첫 장애물 */
    int   alive, out_tick;
    int   msg, msg_until;
    int   q_key[3], q_at[3], nq; /* 바로 할 수 없어 기억해 둔 키(차례대로)와 누른 틱. KEEP_TICKS가 지나면 버린다 */
    int   jump_len, slide_len;   /* 이번 점프와 슬라이드의 틱 수(일찍 누르면 그만큼 길다). 0이면 jump_ticks, slide_ticks */
    int   streak, away_at;       /* 연달아 깨끗이 넘긴 수, "멀어졌다!"를 띄운 틱 */
    float boost;                 /* 깨끗이 넘겨 앞으로 더 갈 거리(gain_ticks에 걸쳐 고르게 준다) */
} runner_t;

static runner_t pl[STAGE_MAX_PLAYERS];
static struct { float z; int kind, lanes; } ob[MAX_OBS];     /* lanes: 막힌 차선(비트 0이 왼쪽) */
static int   n_ob;
static float fz, fx;                 /* 초파리가 온 거리, 옆 자리 */
static int   fly_side, fly_side_at = -1000, fly_target, fly_touch, fly_eat_until, fly_bites;
static int   fly_bit = -1;           /* 초파리가 마지막으로 문 사람(그리기에만 쓴다). 없으면 -1 */
static int   fly_touch_at = -1;      /* 지금 닿아 있는 사람에게 닿기 시작한 틱(그리기에만 쓴다). 안 닿아 있으면 -1 */
static int   fly_bit_touch = -1;     /* 물었을 때의 fly_touch_at(덮치기 직전 자세를 이어 그린다) */

/* 물리는 장면의 시간표(그리기와 그에 맞춘 화면 흔들림에만 쓴다. 판정과 점수는 그대로다) */
#define BITE_TICKS      6            /* 물린 화면부터 초파리가 덮쳐 내려앉기까지(0.3초) */
#define WATCH_TICKS     24           /* 물린 사람의 칸이 자기 자리를 보여 주는 화면 수(1.2초. 초파리가 먹는 eat_ticks와 같다) */
#define CHOMP_CYCLE     7            /* 내려앉은 뒤 "콱" 한 번의 박자(0.35초): 닿음 2, 들어올림 2, 뒤로 젖혀 입 벌림 2, 내리꽂음 1 */
#define CHOMPS          3            /* "콱"의 횟수. 그 뒤로는 천천히 끄덕이며 먹는다 */

/* 내려앉은 뒤 e번째 화면의 "콱" 박자 자리(0이 무는 순간). 다 물었으면 -1. 내려앉는 화면이 첫 번째 "콱"이다 */
static int chomp_phase(int e) { return e >= 0 && e < CHOMP_CYCLE * CHOMPS ? e % CHOMP_CYCLE : -1; }
static float feed_now, walk_now;
static int   n_players, n_ticks, tick_no;

static float run_speed, jump_height, stumble_keep, goo_keep, start_gap, gap_far;
static float fly_speed, fly_strafe, pursue_turn, see_level, center_band, contact_z, contact_x, sugar_level, feed_level;
static int   lane_ticks, jump_ticks, slide_ticks, stumble_ticks, goo_ticks, eat_ticks, side_hold_ticks;
static float speed_up, speed_ramp, min_gap_ticks, warn_gap;     /* 끝날 때 빠르기가 처음의 (1 + speed_up)배. 초파리가 warn_gap 안으로 오면 피하라고 알린다 */
static int   look;                   /* 이 판의 배경: 1 낮의 캠퍼스 길, 2 IT대학 복도, 3 해 질 녘에서 밤. 씨앗에서 뽑는다 */
static float front_warn;             /* 할 일 알림을 누를 때보다 몇 틱 앞서 띄우는가 */
static float seg_len;                /* 풍경 한 구간의 길이: 판 전체에서 달릴 거리의 1/3 */
static float pass_gain, streak_gain, gap_cap;   /* 깨끗이 넘기면 멀어지기(config.ini) */
static int   streak_n, gain_ticks;
static float hint_dist;              /* 장애물이 이 거리 안으로 오면 무엇을 할지 화면에 적는다. 0이면 적지 않는다 */

static const stage_info_t info = {
    .title    = "초파리 추격",
    .rule     = "+ 장애물 넘으면 [멀어진다]\n- [물리면] 3D 싸움 체력 -1\n! 모두 3D 싸움으로",
    .controls = "A D 차선 W 점프 S 슬라이드",
    .verb     = "달려!",
    .score_at_end = 1,      /* 판 도중의 점수는 지난 시간과 초파리와의 거리일 뿐이다(stage_result) */
};

const stage_info_t *stage_info(void) { return &info; }

static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }


static int load_art(void);
static float pace_at(int tk);

/* 처음 자리에서 z까지 빠르기 배율대로 달려 닿는 틱(비틀거림과 번 거리는 빼고 어림한다) */
static int tick_at_z(float z)
{
    float run = 0.0f;
    for (int t = 0; t < 100000; t++) {
        run += run_speed * pace_at(t);
        if (run >= z) return t;
    }
    return 100000;
}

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
    pass_gain     = cfg_get("pass_gain", 0.0f);
    streak_n      = (int)cfg_get("streak_n", 3.0f);
    streak_gain   = cfg_get("streak_gain", 0.0f);
    gain_ticks    = (int)cfg_get("gain_ticks", 10.0f);
    gap_cap       = cfg_get("gap_cap", 12.0f);
    speed_up      = cfg_get("speed_up", 0.0f);
    warn_gap      = cfg_get("warn_gap", 3.0f);
    speed_ramp    = clampf(cfg_get("speed_ramp", 1.0f), 0.1f, 1.0f);
    min_gap_ticks = cfg_get("min_gap_ticks", 0.0f);
    float first   = cfg_get("first_obstacle", 14.0f);
    float gap_min = cfg_get("gap_min", 8.0f), gap_max = cfg_get("gap_max", 13.0f);
    if (lane_ticks < 1) lane_ticks = 1;
    if (jump_ticks < 2) jump_ticks = 2;
    if (slide_ticks < 2) slide_ticks = 2;
    if (gap_far < 1.0f) gap_far = 1.0f;
    if (speed_up < 0.0f) speed_up = 0.0f;
    if (gap_min < 3.0f) gap_min = 3.0f;
    front_warn = cfg_get("front_warn", 30.0f);
    /* 배경은 씨앗을 섞은 값으로 셋 중 하나를 고른다. 장애물을 만드는 난수(아래 rng)와는 따로라서 판의 내용은 그대로다.
     * 모든 참가자의 칸과 초파리의 눈 칸이 같은 배경이다 */
    uint32_t mix = ctx->seed * 2654435761u;
    mix ^= mix >> 15;
    look = 1 + (int)(mix % 3u);
    load_art();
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
        /* 다음 장애물까지: 난수로 고른 거리, 다만 그 자리에 닿을 때의 빠르기(깨끗이 넘겨 번 거리를 더 달리는 것까지)로
         * min_gap_ticks틱보다 짧지 않게. 빨라진 뒤에도 연달아 오는 장애물 사이의 반응 시간이 줄지 않는다 */
        float gap = gap_min + (gap_max - gap_min) * stage_rng_float(&rng);
        float need = min_gap_ticks * (run_speed * pace_at(tick_at_z(z)) + (pass_gain + streak_gain) / (float)(gain_ticks > 0 ? gain_ticks : 1));
        z += gap > need ? gap : need;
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
    fly_touch_at = fly_bit_touch = -1;
}

static float jump_z(const runner_t *r)
{
    int t = tick_no - r->jump_at;
    int len = r->jump_len > 0 ? r->jump_len : jump_ticks;
    if (t < 0 || t >= len) return 0.0f;
    float u = (float)t / (float)(len - 1);                   /* 0 -> 1 */
    return jump_height * 4.0f * u * (1.0f - u);
}
static int sliding(const runner_t *r) { int t = tick_no - r->slide_at; return t >= 0 && t < (r->slide_len > 0 ? r->slide_len : slide_ticks); }
static int in_air(const runner_t *r)  { int t = tick_no - r->jump_at;  return t >= 0 && t < (r->jump_len > 0 ? r->jump_len : jump_ticks); }

static void say(runner_t *r, int m) { r->msg = m; r->msg_until = tick_no + 12; }

/* 지금의 빠르기 배율. 처음 1에서 끝날 때 1 + speed_up까지 고르게 오른다. 참가자와 초파리에 똑같이 곱한다 */
/* tk틱의 빠르기 배율: 처음 1에서 판의 speed_ramp 몫까지 고르게 1 + speed_up으로 오르고 그 뒤로는 그대로다 */
static float pace_at(int tk) { return 1.0f + speed_up * clampf((float)tk / ((float)(n_ticks > 0 ? n_ticks : 1) * speed_ramp), 0.0f, 1.0f); }
static float pace(void) { return pace_at(tick_no); }

/* 초파리가 이 참가자를 앞질러 갔는가. 그러면 초파리는 이 사람을 쫓지 않는다(fly_think가 고르는 기준과 같다) */
static int passed(const runner_t *r) { return r->z < fz - contact_z; }

/* 초파리가 참가자의 바로 뒤, 같은 차선에 붙었는가(이대로면 물린다) */
static int on_tail(const runner_t *r)
{
    return r->alive && !passed(r) && r->z - fz < warn_gap && fabsf(r->x - fx) <= contact_x;
}

/* ---- 할 일 알림의 때(그리기와 조금 일찍 누르기가 같이 쓴다) ----
 * 내 차선을 막는 가장 가까운 장애물마다 "누를 때"를 판정에서 거꾸로 셈한다(점프는 닿기 2~7틱 전에 누르면 넘는다).
 * 화면은 누를 때보다 CUE_LEAD틱 앞서 3, 2, 1을 CUE_BEAT틱씩 세고 누를 때에 "지금"이 된다(빨라져도 틱으로 같다). */
#define CUE_LEAD   ((int)front_warn)     /* "지금"보다 이 틱 수 앞서 세기 시작한다(config.ini의 front_warn) */
#define CUE_BEAT   (CUE_LEAD / 3 > 0 ? CUE_LEAD / 3 : 1)   /* 숫자 하나의 길이 */
enum { ACT_NONE, ACT_JUMP, ACT_SLIDE, ACT_SIDE };

typedef struct { int k, act, left, right; float t; int now_t; } cue_t;   /* t: 닿기까지 남은 틱, now_t: 누를 때(닿기 몇 틱 전) */

/* 지금 달리는 빠르기로 닿기까지 남은 틱 */
/* z에 닿는 틱이 지금부터 몇 틱 뒤인가. run_one이 달리는 그대로(빨라짐, 비틀거림과 끈끈이의 느려짐, 깨끗이 넘겨 번 거리) 한 틱씩 셈한다.
 * 닿는 틱은 그 틱의 달리기로 z를 넘는 틱이고, 0이면 다음 stage_tick에서 닿는다. 이미 지났으면 음수 */
static float ticks_to(const runner_t *r, float z)
{
    float d = z - r->z, boost = r->z - fz >= gap_cap ? 0.0f : r->boost, run = 0.0f;
    if (d <= 0.0f) return d / (run_speed * pace());
    float rate = (pass_gain + streak_gain) / (float)(gain_ticks > 0 ? gain_ticks : 1);
    for (int t = 0; t < 200; t++) {
        int tk = tick_no + t;
        float v = run_speed * pace_at(tk);
        if (tk <= r->stumble_until) v *= stumble_keep;
        else if (tk <= r->goo_until) v *= goo_keep;
        if (boost > 0.0f) { float st = boost < rate ? boost : rate; v += st; boost -= st; }
        run += v;
        if (run >= d) return (float)t;
    }
    return 200.0f;
}

/* 내 차선을 막는 가장 가까운 장애물(앞의 둘 가운데). 없으면 act가 ACT_NONE */
static cue_t cue_for(const runner_t *r)
{
    cue_t q = { -1, ACT_NONE, 0, 0, 0.0f, 0 };
    for (int k = r->next_ob; k < n_ob && k < r->next_ob + 2; k++) {
        if (!(ob[k].lanes & (1 << (r->lane + 1)))) continue;
        q.k = k;
        q.t = ticks_to(r, ob[k].z);
        if (ob[k].kind == OB_PILLAR) {
            /* 옆으로: 열린 차선 가운데 가장 가까운 것(몇 칸 옮기는가). 같으면 그다음 장애물이 막지 않는 쪽만, 둘 다 같으면 양쪽.
             * 두 칸이면 한 번 옮긴 뒤 차선 옮기기가 끝나야 다시 누를 수 있으므로 그만큼 일찍 "지금"이 된다 */
            int best = 9, side[2] = { 0, 0 };
            for (int o = -1; o <= 1; o++) {
                if (ob[k].lanes & (1 << (o + 1))) continue;
                int steps = o > r->lane ? o - r->lane : r->lane - o;
                int next_blocks = k + 1 < n_ob && ob[k + 1].kind == OB_PILLAR && (ob[k + 1].lanes & (1 << (o + 1)));
                int cost = steps * 2 + next_blocks;
                if (cost < best) { best = cost; side[0] = side[1] = 0; }
                if (cost == best) side[o > r->lane] = 1;
            }
            q.act = ACT_SIDE;
            q.left = side[0];
            q.right = side[1];
            q.now_t = 4 + (best / 2 - 1) * lane_ticks;
        } else {
            q.act = ob[k].kind == OB_BEAM ? ACT_SLIDE : ACT_JUMP;
            q.now_t = ob[k].kind == OB_BEAM ? 5 : (jump_ticks + 1) / 2;
        }
        break;
    }
    return q;
}

/* 이 키가 알림의 할 일인가 */
static int key_fits(const cue_t *q, int key)
{
    if (q->act == ACT_JUMP) return key == SK_UP || key == SK_ACT;
    if (q->act == ACT_SLIDE) return key == SK_DOWN;
    if (q->act == ACT_SIDE) return (key == SK_LEFT && q->left) || (key == SK_RIGHT && q->right);
    return 0;
}

/* 키 하나를 지금 할 수 있으면 하고 1, 할 수 없으면(차선을 옮기는 중, 떠 있는 중, 미끄러지는 중) 0.
 * extra: 일찍 누른 점프와 슬라이드를 그만큼 길게(누른 틱에 바로 시작해도 알맞은 때에 장애물을 넘는다) */
static int do_input(runner_t *r, int key, int extra)
{
    if (key == SK_LEFT || key == SK_RIGHT) {
        int to = r->lane + (key == SK_LEFT ? -1 : 1);
        if (to < -1 || to > 1) return 1;                     /* 끝 차선에서 더 바깥: 할 일이 없다(기억하지 않는다) */
        if (tick_no - r->lane_at < lane_ticks) return 0;
        r->from_lane = r->lane;
        r->lane = to;
        r->lane_at = tick_no;
        return 1;
    }
    if (key == SK_UP || key == SK_ACT) {
        if (in_air(r)) return 0;
        r->slide_at = -1000;                                 /* 미끄러지다가도 바로 뛴다 */
        r->jump_at = tick_no;
        r->jump_len = jump_ticks + extra;
        return 1;
    }
    if (key == SK_DOWN) {
        if (sliding(r)) return 0;
        r->jump_at = -1000;                                  /* 공중에서 누르면 바로 내려와 미끄러진다 */
        r->slide_at = tick_no;
        r->slide_len = slide_ticks + extra;
        return 1;
    }
    return 1;
}

/* 기억해 둔 키를 차례대로, 할 수 있는 것은 이번 틱에 바로 한다. KEEP_TICKS가 지난 것은 버린다(늦게 튀어나오지 않게) */
#define KEEP_TICKS 8
static void take_buffered(runner_t *r)
{
    while (r->nq > 0) {
        if (tick_no - r->q_at[0] > KEEP_TICKS || !r->alive) {
            for (int i = 1; i < r->nq; i++) { r->q_key[i - 1] = r->q_key[i]; r->q_at[i - 1] = r->q_at[i]; }
            r->nq--;
            continue;
        }
        if (!do_input(r, r->q_key[0], 0)) break;              /* 앞의 것을 아직 못 하면 뒤의 것도 기다린다(차례를 지킨다) */
        for (int i = 1; i < r->nq; i++) { r->q_key[i - 1] = r->q_key[i]; r->q_at[i - 1] = r->q_at[i]; }
        r->nq--;
    }
}

/* 누른 키는 버리지 않는다: 지금 할 수 있으면 바로, 아니면 세 개까지 기억했다가 할 수 있게 되는 첫 틱에 한다.
 * 알림이 "1"일 때(누를 때까지 CUE_BEAT틱 안) 누른 점프와 슬라이드는 누른 틱에 바로 시작하되 남은 틱만큼 길게 해서
 * 알맞은 때에 누른 것과 똑같이 넘는다(조금 일찍 누르기). 그보다 이르면 보통 길이라 일찍 내려와 걸린다 */
void stage_input(int player, int key, double t)
{
    runner_t *r = &pl[player];
    if (!r->alive) return;
    int extra = 0;
    if (key == SK_UP || key == SK_ACT || key == SK_DOWN) {
        cue_t q = cue_for(r);
        float wait = q.t - (float)q.now_t;
        if (q.act != ACT_NONE && key_fits(&q, key) && wait > 0.0f && wait <= (float)CUE_BEAT) extra = (int)ceilf(wait);
    }
    if (r->nq == 0 && do_input(r, key, extra)) return;
    if (r->nq == 3) {                                        /* 가득 찼으면 가장 오래된 것을 버린다 */
        for (int i = 1; i < 3; i++) { r->q_key[i - 1] = r->q_key[i]; r->q_at[i - 1] = r->q_at[i]; }
        r->nq--;
    }
    r->q_key[r->nq] = key;
    r->q_at[r->nq] = tick_no;
    r->nq++;
}

/* 참가자 하나를 한 틱 달리게 한다. */
static void run_one(runner_t *r, int pane)
{
    float v = run_speed * pace();
    if (tick_no <= r->stumble_until) v *= stumble_keep;
    else if (tick_no <= r->goo_until) v *= goo_keep;
    /* 깨끗이 넘겨 번 거리를 gain_ticks에 걸쳐 조금씩 더 간다. 초파리와 gap_cap 넘게 떨어졌으면 더 벌리지 않는다(따돌리지 못한다) */
    if (r->boost > 0.0f) {
        if (passed(r) || r->z - fz >= gap_cap) r->boost = 0.0f;
        else {
            float rate = (pass_gain + streak_gain) / (float)(gain_ticks > 0 ? gain_ticks : 1);
            float step = r->boost < rate ? r->boost : rate;
            if (r->z + step - fz > gap_cap) step = gap_cap - (r->z - fz);
            if (step < 0.0f) step = 0.0f;
            v += step;
            r->boost -= step;
            if (step <= 0.0f) r->boost = 0.0f;
        }
    }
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
        /* 깨끗이 넘겼다(부딪히지 않았고 끈끈이를 밟지 않았다): 조금 멀어지고, streak_n번 연달아 넘기면 크게 멀어진다 */
        if (hit || tick_no <= r->goo_until) r->streak = 0;
        else {
            r->streak++;
            r->boost += pass_gain;
            if (streak_n > 0 && r->streak % streak_n == 0) {
                r->boost += streak_gain;
                say(r, MSG_AWAY);
                r->away_at = tick_no;
            }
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
    if (best < 0) { fly_touch_at = -1; return; }
    runner_t *r = &pl[best];

    /* 물체: 그 사람이 있는 쪽 한쪽에만 준다(양쪽에 같이 주면 진짜 뇌는 왼쪽 걷기만 켜진다. docs/brain-notes.md 6절).
     * 쪽을 바꾼 뒤 side_hold_ticks 동안은 다시 바꾸지 않는다. 진짜 뇌는 반응이 2~3틱 늦어서, 3틱마다 쪽을 바꾸면
     * 방향 반응이 엇박이 되어 반대쪽으로 돈다(재 본 값: 3틱마다 -0.38, 12틱마다 +0.38, 안 바꾸면 +0.69) */
    float off = r->x - fx;
    int want = off > center_band ? 1 : (off < -center_band ? 0 : fly_side);
    if (want != fly_side && tick_no - fly_side_at >= side_hold_ticks) { fly_side = want; fly_side_at = tick_no; }

    float dz = r->z - fz;
    fly_touch = fabsf(dz) <= contact_z && fabsf(off) <= contact_x && jump_z(r) < 0.5f;
    if (!fly_touch) fly_touch_at = -1;                       /* 그리기용: 닿은 동안 초파리가 덮칠 자세를 잡는다 */
    else if (fly_touch_at < 0) fly_touch_at = tick_no;
    /* 닿아 있는 동안에는 물체 자극을 주지 않고 맛만 본다. 둘을 같이 주면 진짜 뇌의 먹기 반응이 기준 언저리에 머문다 */
    if (!fly_touch) brain_stimulate(fly_side ? BR_OBJECT_R : BR_OBJECT_L, see_level);
    if (fly_touch) {
        brain_stimulate(BR_SUGAR, sugar_level);
        if (feed_now >= feed_level) {                /* 물었다. 그 사람은 탈락이고 초파리는 잠깐 먹는다 */
            r->alive = 0;
            r->out_tick = tick_no;
            fly_bites++;
            fly_bit = best;
            fly_bit_touch = fly_touch_at;
            fly_eat_until = tick_no + eat_ticks;
            fx_shake(best, 1, 100);                  /* 크게 흔드는 것은 초파리가 내려앉는 순간(stage_tick) */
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
        if (pl[p].alive) { take_buffered(&pl[p]); run_one(&pl[p], p); }
    fly_think();
    for (int p = 0; p < n_players; p++)                      /* 초파리가 바로 뒤에 오면 날갯짓에 화면이 떨린다 */
        if (pl[p].alive && !passed(&pl[p]) && pl[p].z - fz < warn_gap && tick_no % 4 == 0) fx_shake(p, 1, 100);
    for (int p = 0; p < n_players; p++)                      /* 초파리가 무는 순간마다(내려앉을 때부터 0.35초 간격, 세 번) 짧게 흔든다 */
        if (!pl[p].alive && p == fly_bit && chomp_phase(tick_no - (pl[p].out_tick + BITE_TICKS - 1)) == 0)
            fx_shake(p, tick_no == pl[p].out_tick + BITE_TICKS - 1 ? 3 : 2, 100);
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

/* ---- 배경 -----------------------------------------------------------------------
 * 배경 셋 중 하나를 판마다 뽑는다. 규칙, 장애물의 자리와 판정은 그대로이고 그림만 다르다.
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
    if (look == 1) return s == 1 || side < 0 ? 0.0f : 9.0f;       /* 왼쪽은 일청담과 본관이 보이게 비운다 */
    if (look == 2) return 2.7f;
    return s == 1 || (s == 0 && side < 0) ? 0.0f : (s == 2 ? 6.5f : 7.0f);   /* 밤의 본관 앞과 노을의 일청담 쪽은 비운다 */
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
    if (y1 > PANE_H - 1) y1 = PANE_H - 1;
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

/* ---- 경북대의 두 곳: 일청담과 본관(지나온 풍경으로 뒤에 보인다) ----
 * 일청담(사진으로 맞춤): 가장자리가 물결처럼 둥글게 굽이치는 넓은 연못과 옥빛 물, 굽이를 따라 두른 흰 울타리(기둥과 가로대 둘),
 *         그 바깥의 붉은 산책길, 가운데 받침 위의 검은 조각상과 그 둘레에서 안쪽으로 둥글게 솟는 물줄기, 곁의 벚나무와 벤치.
 * 본관: 회색 화강암, 가운데에 삼각 지붕과 높은 사각 기둥 여섯의 현관, 넓은 계단, 좌우로 긴 날개의 짙은 창, 지붕 뒤의
 *       청록 돔, 앞 잔디밭의 큰 글자 KNU. 둘 다 통로의 왼쪽에 앞면이 카메라를 보게 놓는다 */
#define POND_X  (-6.6f)
#define POND_RX 3.8f                 /* 연못의 옆 반지름 */
#define POND_RZ 5.6f                 /* 길을 따라가는 반지름 */

/* 일청담의 가운데 z들(배경마다). 없으면 0개 */
static int pond_list(float out[2])
{
    if (look == 1) { out[0] = 3.0f; out[1] = 60.0f; return 2; }    /* 가: 출발하는 자리 곁과 첫 구간 */
    if (look == 3) { out[0] = 50.0f; return 1; }                   /* 다: 노을 구간 */
    return 0;
}

/* 가운데에서 각도 a 쪽으로 가장자리까지의 몫(1 언저리). 여섯 굽이가 진 둥근 가장자리 */
static float pond_edge(float a) { return 1.0f + 0.08f * cosf(6.0f * a) + 0.05f * cosf(2.0f * a + 0.6f); }

/* 바닥의 이 자리가 일청담인가: 0 아님, 1 물, 2 둘레의 흰 돌, 3 바깥의 붉은 산책길. *ring에는 가운데에서의 몫을 넣는다 */
static int pond_floor(float wx, float wz, float *ring)
{
    float zs[2];
    int n = pond_list(zs);
    for (int i = 0; i < n; i++) {
        float u = (wx - POND_X) / POND_RX, v = (wz - zs[i]) / POND_RZ, rr = sqrtf(u * u + v * v);
        if (rr > 1.6f) continue;
        float e = pond_edge(atan2f(v, u));
        if (ring) *ring = rr / e;
        if (rr < e) return 1;
        if (rr < e + 0.05f) return 2;
        if (rr < e + 0.17f) return 3;
    }
    return 0;
}

/* 연못 둘레의 점(각도 a). 울타리는 가장자리에서 조금 바깥 */
static void pond_point(float cz, float a, float out, float *x, float *z)
{
    float e = pond_edge(a) + out;
    *x = POND_X + POND_RX * e * cosf(a);
    *z = cz + POND_RZ * e * sinf(a);
}

/* 흰 울타리의 반(far: 카메라에서 먼 쪽 반이면 1): 기둥과, 이웃한 기둥을 잇는 가로대 둘 */
static void pond_fence(canvas_t *cv, const cam_t *c, float cz, int far, int night)
{
    const int N = 40;
    color_t col = night ? C_GRAY3 : C_WHITE;
    for (int i = 0; i < N; i++) {
        float a0 = (float)i * 6.2831853f / (float)N, a1 = (float)(i + 1) * 6.2831853f / (float)N;
        float x0, z0, x1, z1;
        pond_point(cz, a0, 0.03f, &x0, &z0);
        pond_point(cz, a1, 0.03f, &x1, &z1);
        float d0 = dep(c, z0), d1 = dep(c, z1);
        int is_far = (d0 + d1) * 0.5f > dep(c, cz);
        if (is_far != far || d0 < 0.6f || d1 < 0.6f || d0 > VIEW_FAR || d1 > VIEW_FAR) continue;
        for (int k = 0; k < 2; k++) {                        /* 가로대: 위와 가운데 */
            float h = k ? 0.42f : 0.24f;
            ui_line(cv, px_of(c, x0, d0), py_of(c, h, d0), px_of(c, x1, d1), py_of(c, h, d1), col);
        }
        int px = px_of(c, x0, d0);
        ui_line(cv, px, py_of(c, 0.0f, d0), px, py_of(c, 0.48f, d0), col);   /* 기둥 */
    }
}

static void ilcheongdam(canvas_t *cv, const cam_t *c, float cz, int night)
{
    float base = dep(c, cz);
    if (base < -POND_RZ - 1.0f || base > VIEW_FAR + POND_RZ) return;
    for (int s = -1; s <= 1; s += 2) {                       /* 먼 쪽의 벚나무와 벤치(연못 뒤 바깥) */
        float tz = cz + (float)s * (POND_RZ + 1.4f), d = dep(c, tz);
        if ((c->back ? -s : s) < 0) continue;
        solid(cv, c, POND_X - 0.14f, POND_X + 0.14f, 0.0f, 2.0f, tz, 0.25f, C_BROWN, C_FLY_BODY);
        blob(cv, c, POND_X, 2.7f, d, 1.6f, 1.0f, night ? C_PURPLE : C_PINK, C_WHITE, night ? C_BG : C_PURPLE, (uint32_t)(s + 7));
        solid(cv, c, POND_X + 2.0f, POND_X + 3.2f, 0.0f, 0.42f, tz, 0.5f, C_BROWN, C_FLY_BODY);
    }
    pond_fence(cv, c, cz, 1, night);
    /* 가운데: 둥근 받침 위의 검은 조각상 */
    solid(cv, c, POND_X - 0.45f, POND_X + 0.45f, 0.0f, 0.45f, cz, 0.6f, C_GRAY3, C_GRAY2);
    solid(cv, c, POND_X - 0.14f, POND_X + 0.14f, 0.45f, 1.45f, cz, 0.2f, C_FLY_BODY, C_BLACK);
    blob(cv, c, POND_X, 1.58f, base, 0.17f, 0.17f, C_FLY_BODY, C_NONE, C_BLACK, 2);
    /* 물줄기: 조각상 둘레의 열네 곳에서 안쪽 위로 둥글게 솟아 왕관 모양이 된다 */
    for (int j = 0; j < 14; j++) {
        float a = (float)j * 6.2831853f / 14.0f, sx = POND_X + 1.5f * cosf(a), sz = cz + 1.5f * sinf(a);
        for (int q = 0; q < 7; q++) {
            float u = ((float)q + (float)((tick_no + j) % 3) / 3.0f) / 7.0f;
            float x = sx + (POND_X - sx) * u * 0.75f, z = sz + (cz - sz) * u * 0.75f, y = 0.1f + 1.7f * 4.0f * u * (1.0f - u);
            float d = dep(c, z);
            if (d > 0.6f) box(cv, c, x - 0.05f, x + 0.05f, y, y + 0.12f, d, q % 2 ? C_WING : C_WHITE);
        }
    }
    pond_fence(cv, c, cz, 0, night);
    for (int s = -1; s <= 1; s += 2) {                       /* 가까운 쪽의 벚나무와 벤치 */
        float tz = cz + (float)s * (POND_RZ + 1.4f), d = dep(c, tz);
        if ((c->back ? -s : s) >= 0) continue;
        solid(cv, c, POND_X - 0.14f, POND_X + 0.14f, 0.0f, 2.0f, tz, 0.25f, C_BROWN, C_FLY_BODY);
        blob(cv, c, POND_X, 2.7f, d, 1.6f, 1.0f, night ? C_PURPLE : C_PINK, C_WHITE, night ? C_BG : C_PURPLE, (uint32_t)(s + 7));
        solid(cv, c, POND_X + 2.0f, POND_X + 3.2f, 0.0f, 0.42f, tz, 0.5f, C_BROWN, C_FLY_BODY);
    }
}

/* 카메라 쪽 앞면이 zface인 상자(깊이 depth만큼 카메라 반대쪽으로) */
static void solid_f(canvas_t *cv, const cam_t *c, float x0, float x1, float y0, float y1, float zface, float depth, color_t front, color_t side)
{
    solid(cv, c, x0, x1, y0, y1, c->back ? zface - depth : zface, depth, front, side);
}

/* 본관(사진으로 맞춤): 회색~베이지의 거친 화강암. 가운데 현관이 가장 높고 앞으로 나와 있다: 넓은 돌계단 위에 3~4층 높이의 가늘고
 * 높은 네모 돌기둥 여섯(칸 다섯, 사이는 어두운 유리), 그 위에 낮고 넓은 삼각 지붕과 가운데 둥근 교표 자리. 현관 뒤에는 세로 창이
 * 촘촘한 둥근 원통 위에 낮고 넓은 녹청색 돔과 작은 꼭지. 양 날개는 3~4층, 짙은 남색 유리창이 세로 돌 띠 사이에 촘촘해 세로 줄무늬가
 * 강하고 옥상선이 평평하다. 앞에는 잿빛의 큰 입체 글자 KNU, 둥글게 다듬은 나무, 깃대 둘(양쪽 다 태극기). 통로의 왼쪽에 앞면이 카메라를 보게 놓는다 */
#define BONGWAN_Z (2.0f * seg_len + 4.0f)   /* 가: 정문 구간에 들어서자마자 왼쪽에 */
static void bongwan(canvas_t *cv, const cam_t *c, float z, int night)
{
    const float cxm = -9.0f, pw = 2.4f;                      /* 현관의 가운데와 반폭 */
    const float wing = 6.5f, wh = 2.4f, ph = 3.0f;           /* 날개의 길이와 높이, 현관 기둥의 높이 */
    float toward = c->back ? 1.0f : -1.0f;                   /* 카메라 쪽(앞)으로 */
    float d = dep(c, z);
    if (d < 0.6f || d > VIEW_FAR + 6.0f) return;
    color_t stone = night ? C_GRAY2 : C_GRAY3, light = night ? C_GRAY3 : C_WEB, dark = night ? C_GRAY1 : C_GRAY2;
    color_t glass = night ? C_BG : C_GRAY1;
    /* 돔: 현관 뒤의 원통(세로 창이 촘촘)과 그 위의 낮고 넓은 녹청 돔, 작은 꼭지 */
    float zd = z - toward * 3.0f, dd = dep(c, zd);
    if (dd > 0.6f) {
        box(cv, c, cxm - 1.7f, cxm + 1.7f, ph, ph + 1.1f, dd, stone);
        for (float x = cxm - 1.55f; x < cxm + 1.5f; x += 0.38f) box(cv, c, x, x + 0.2f, ph + 0.45f, ph + 0.95f, dd, night ? C_WARN : glass);
        blob(cv, c, cxm, ph + 1.15f, dd, 2.0f, 0.85f, C_GOOD, C_CYAN, C_GREEN, 13);
        box(cv, c, cxm - 2.0f, cxm + 2.0f, ph + 1.05f, ph + 1.15f, dd, C_GREEN);
        box(cv, c, cxm - 0.1f, cxm + 0.1f, ph + 1.95f, ph + 2.25f, dd, dark);   /* 꼭지 */
    }
    /* 양 날개: 세로 돌 띠 사이의 짙은 유리, 층마다 가로 띠, 평평한 옥상선 */
    for (int s = -1; s <= 1; s += 2) {
        float a = s < 0 ? cxm - pw - wing : cxm + pw, b = s < 0 ? cxm - pw : cxm + pw + wing * 0.55f;   /* 오른쪽 날개는 길 앞에서 끊는다 */
        solid_f(cv, c, a, b, 0.0f, wh, z, 2.5f, stone, dark);
        for (float x = a + 0.15f; x < b - 0.3f; x += 0.6f)
            box(cv, c, x, x + 0.36f, 0.3f, wh - 0.3f, d, night && (hsh2((int)(x * 10.0f), 1) % 3u) == 0 ? C_WARN : glass);
        for (int fl = 1; fl < 3; fl++) box(cv, c, a, b, 0.3f + (float)fl * 0.6f - 0.05f, 0.3f + (float)fl * 0.6f + 0.05f, d, stone);
        box(cv, c, a, b, wh - 0.2f, wh, d, light);
    }
    /* 현관: 앞으로 나온 몸체와 어두운 유리, 높은 네모 돌기둥 여섯, 가로대와 낮고 넓은 삼각 지붕, 교표 자리 */
    float zp = z + toward * 1.2f, dp = dep(c, zp);
    solid_f(cv, c, cxm - pw, cxm + pw, 0.0f, ph + 0.4f, z, 1.0f, dark, dark);
    box(cv, c, cxm - pw + 0.2f, cxm + pw - 0.2f, 0.7f, ph - 0.1f, d, night ? C_WARN : glass);
    for (int i = 0; i < 6; i++) {
        float px = cxm - pw + 0.1f + (float)i * ((2.0f * pw - 0.5f) / 5.0f);
        solid_f(cv, c, px, px + 0.32f, 0.7f, ph, zp, 0.35f, light, stone);
    }
    solid_f(cv, c, cxm - pw - 0.15f, cxm + pw + 0.15f, ph, ph + 0.4f, zp, 1.3f, light, stone);
    for (int k = 0; k < 6; k++) {                            /* 낮고 넓은 삼각 지붕 */
        float w = (pw + 0.15f) * (1.0f - (float)k / 6.0f), y = ph + 0.4f + (float)k * 0.12f;
        box(cv, c, cxm - w, cxm + w, y, y + 0.13f, dp, k == 0 ? stone : light);
    }
    blob(cv, c, cxm, ph + 0.62f, dp - 0.05f, 0.17f, 0.17f, dark, C_NONE, dark, 3);   /* 교표 자리(둥근 무늬) */
    for (int k = 0; k < 4; k++) {                            /* 넓은 돌계단 */
        float zs = zp + toward * 0.3f * (float)(k + 1);
        solid_f(cv, c, cxm - pw - 0.5f - 0.3f * (float)k, cxm + pw + 0.5f + 0.3f * (float)k, 0.0f, 0.7f - 0.17f * (float)k, zs, 0.3f,
                k % 2 ? stone : light, dark);
    }
    /* 앞: 깃대 둘, 둥글게 다듬은 나무, 잿빛의 큰 입체 글자 KNU */
    float zf = zp + toward * 2.4f, df = dep(c, zf);
    if (df > 0.6f)
        for (int s = -1; s <= 1; s += 2) {
            float fxp = cxm + (float)s * (pw + 1.0f);
            box(cv, c, fxp - 0.04f, fxp + 0.04f, 0.0f, 3.8f, df, C_WHITE);
            /* 양쪽 다 태극기: 흰 바탕, 가운데 태극(위 빨강, 아래 파랑), 네 귀의 괘 */
            float fl = fxp + 0.04f, fr = fxp + 0.79f, fb = 3.25f, ft = 3.75f, mx = (fl + fr) * 0.5f, my = (fb + ft) * 0.5f;
            box(cv, c, fl, fr, fb, ft, df, C_WHITE);
            box(cv, c, mx - 0.11f, mx + 0.11f, my, my + 0.11f, df - 0.01f, C_RED);
            box(cv, c, mx - 0.11f, mx + 0.11f, my - 0.11f, my, df - 0.01f, C_BLUE);
            for (int q = 0; q < 4; q++) {
                float gx = q & 1 ? fr - 0.17f : fl + 0.07f, gy = q & 2 ? ft - 0.15f : fb + 0.05f;
                box(cv, c, gx, gx + 0.1f, gy, gy + 0.1f, df - 0.01f, C_BLACK);
            }
        }
    for (int t = 0; t < 4; t++) {
        float tz = zp + toward * (1.6f + 0.9f * (float)(t & 1)), tx = cxm + (t < 2 ? -pw - 2.2f : pw + 2.0f) + (float)(t & 1) * 0.8f, td = dep(c, tz);
        if (td > 0.6f) blob(cv, c, tx, 0.55f, td, 0.6f, 0.55f, C_GREEN, C_GOOD, C_GREEN, (uint32_t)(t + 20));
    }
    float zl = zp + toward * 4.2f, dl = dep(c, zl);
    if (dl > 0.6f) {
        box(cv, c, cxm - 2.8f, cxm + 2.8f, 0.0f, 0.35f, dl, dark);   /* 글자 받침돌 */
        word3d(cv, c, "KNU", cxm, 0.35f, dl, 0.42f, night ? C_GRAY3 : C_WEB, C_GRAY1);
    }
}

/* ---- 가: 낮의 캠퍼스 길 ---- */
static color_t floor_a(int s, float wx, float wz, float t, int x, int y)
{
    float ax = fabsf(wx);
    float ring = 0.0f;
    int pf = pond_floor(wx, wz, &ring);
    if (pf == 2) return C_WHITE;                             /* 일청담의 둘레 돌 */
    if (pf == 3) return dith(x, y, 0.35f) ? C_ORANGE : C_BROWN;   /* 바깥의 붉은 산책길 */
    if (pf == 1) {                                           /* 일청담: 옥빛 물결, 가운데 물줄기 언저리는 희다 */
        float rp = sinf(wz * 2.1f + wx * 1.7f - (float)tick_no * 0.3f) + sinf(wz * 0.7f - wx * 2.3f + (float)tick_no * 0.17f);
        if ((rp > 1.55f && t < 22.0f) || (ring < 0.4f && ring > 0.28f && dith(x, y, 0.5f))) return C_WHITE;
        return rp > 0.6f ? C_GOOD : (dith(x, y, 0.5f) ? C_GREEN : C_CYAN);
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
    float gz = look == 1 ? 2.0f * seg_len + 40.0f : 30.0f, dz = dep(c, gz);   /* 정면 구도에서는 판의 끝 무렵에 정문을 나선다 */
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
            if (i % 3 == 1 && !(side < 0 && fabsf(z - BONGWAN_Z) < 12.0f)) {   /* 둥근 나무(본관 앞은 비운다) */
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
    {   /* 일청담과 본관(정문 구간에서 정문을 나서기 전) */
        float zs[2];
        for (int i = 0, n = pond_list(zs); i < n; i++) ilcheongdam(cv, c, zs[i], 0);
        bongwan(cv, c, BONGWAN_Z, 0);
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
    float zs[3] = { 30.0f, seg_len + 10.0f, 2.0f * seg_len + 8.0f };
    const char *ws[3] = { "IT", "KNU", "ELEC462" };
    for (int k = 0; k < 3; k++) {
        float dz = dep(c, zs[k]);
        if (dz < 0.6f || dz > VIEW_FAR) continue;
        float p = k == 2 ? 0.12f : 0.22f, w = (float)((int)strlen(ws[k]) * 5) * p;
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
    int pf = pond_floor(wx, wz, NULL);
    if (pf == 2) return s ? C_GRAY3 : C_WEB;
    if (pf == 3) return dith(x, y, 0.3f) ? C_BROWN : C_FLY_BODY;
    if (pf == 1) return sinf(wz * 2.3f + wx * 1.5f - (float)tick_no * 0.3f) > 0.7f ? C_ORANGE : (dith(x, y, 0.5f) ? C_BLUE : C_PURPLE);   /* 노을이 비친 물 */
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
    {   /* 노을 구간의 일청담과 밤 구간의 본관 */
        float zs[2];
        for (int i = 0, n = pond_list(zs); i < n; i++) ilcheongdam(cv, c, zs[i], 0);
        bongwan(cv, c, seg_len * 1.5f, 1);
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
    for (int y = HUD_H; y < PANE_H; y++) {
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
       RF_BACK = 13, RF_BACK_JUMP = 17, RF_BACK_SLIDE, RF_FALL1, RF_FALL2, RF_DOWN2 };
#define RUN_U    0.0586f                 /* 사람 그림 한 칸의 월드 크기(정면 카메라에서 내 캐릭터가 한 칸 = 한 점) */
static sprite_id_t spr_runner, spr_seat, spr_chaser;
static color_t seat_col[3][3];           /* 자리마다 빛, 몸, 그늘 */

/* 그림을 읽어 둔다. 하나라도 없으면 0(로그에 이유가 남고 그 그림은 빈칸으로 그린다) */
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
/* blit_spr에 더해: 높이만 ys배로 눌러 그리고(바닥은 그대로), keep이 있으면 그 칸(그림의 x, y)만 그린다 */
static void blit_ex(canvas_t *cv, const cam_t *c, sprite_id_t id, int frame, float unit, float x, float y0, float dz, int seat, int flash,
                    float ys, int (*keep)(int sx, int sy, int w, int h, color_t k))
{
    int w = 0, h = 0;
    const color_t *px = ui_sprite_pixels(id, frame, &w, &h);
    if (!px || dz < 0.5f) return;
    static const color_t CLOTH[3] = { C_WING, C_CYAN, C_BLUE };
    float hw = (float)w * 0.5f * unit;
    float l = (float)CX + FOCAL * (x - hw - c->x) / dz, r = (float)CX + FOCAL * (x + hw - c->x) / dz;
    float t = (float)HZ(c) + FOCAL * (c->h - (y0 + (float)(h - 1) * unit * ys)) / dz, b = (float)HZ(c) + FOCAL * (c->h - (y0 - unit * ys)) / dz;
    int xa = (int)floorf(l), xb = (int)ceilf(r), ya = (int)floorf(t), yb = (int)ceilf(b);
    if (xa < 0) xa = 0;
    if (xb > PANE_W) xb = PANE_W;
    if (ya < HUD_H) ya = HUD_H;
    if (yb > PANE_H) yb = PANE_H;
    for (int py = ya; py < yb; py++) {
        int sy = (int)(((float)py + 0.5f - t) / (b - t) * (float)h);
        if (sy < 0 || sy >= h) continue;
        for (int qx = xa; qx < xb; qx++) {
            int sx = (int)(((float)qx + 0.5f - l) / (r - l) * (float)w);
            if (sx < 0 || sx >= w) continue;
            color_t k = px[sy * w + sx];
            if (!k || (keep && !keep(sx, sy, w, h, k))) continue;
            if (seat >= 0)
                for (int j = 0; j < 3; j++)
                    if (k == CLOTH[j]) { k = seat_col[seat][j]; break; }
            ui_px(cv, qx, py, flash && k != C_BLACK ? C_WHITE : k);
        }
    }
}

static void blit_spr(canvas_t *cv, const cam_t *c, sprite_id_t id, int frame, float unit, float x, float y0, float dz, int seat, int flash)
{
    blit_ex(cv, c, id, frame, unit, x, y0, dz, seat, flash, 1.0f, NULL);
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
    int land = tick_no - (r->jump_at + (r->jump_len > 0 ? r->jump_len : jump_ticks));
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

static void draw_corridor(canvas_t *cv, const cam_t *c) { scene_draw(cv, c); }
static void draw_obstacle(canvas_t *cv, const cam_t *c, int k) { obstacle_look(cv, c, k); }
static void draw_runner(canvas_t *cv, const cam_t *c, const runner_t *r, int who) { runner_look(cv, c, r, who); }

/* ---- 물리는 장면(그리기에만 쓴다. 판정과 점수는 그대로다) ----
 * 닿아 있는 동안(fly_touch_at부터) 초파리는 날갯짓을 빨리 하며 몸을 들어 덮칠 자세를 잡는다(예비 동작).
 * 물린 화면부터 BITE_TICKS(0.3초) 동안 그 자세에서 끊김 없이 이어서 뒤 위쪽으로 포물선을 그리며 덮치고, 내려앉는 화면에
 * 칸이 짧게 흔들리며(stage_tick) 먼지가 인다. 캐릭터는 놀라 팔을 들었다가 화면 쪽으로 앞으로 고꾸라져(숙이며 낮아지는 두 장) 납작 엎드리고,
 * 초파리는 그 등 뒤에 올라타 다리로 붙잡고 CHOMPS번 "콱" 문다(CHOMP_CYCLE 박자: 입을 벌려 젖혔다 내리꽂아 이빨을 등에 맞물림.
 * 그때마다 칸이 흔들리고 별이 뜨며 사람은 움찔한다). 달리던 몸은 바로 서지 않고
 * SLIDE_TICKS(0.3초) 동안 미끄러지며 멈추고 카메라도 따라가므로 배경이 뚝 멈추지 않는다. 화면 가장자리는 조금 어두워진다.
 * 살아 있는 사람이 있어도 WATCH_TICKS(1.2초) 동안은 내가 물린 자리를 보여 주고 그 뒤에 관전으로 넘어간다.
 * 다른 사람의 칸에서도 같은 장면이 물린 사람의 자리에 보인다 */
#define SURPRISE_TICKS  3            /* 놀라 팔을 든 화면 수. 그 뒤 두 장에 걸쳐 엎어진다 */
#define SLIDE_TICKS     6            /* 물린 뒤 미끄러져 멈추기까지 */
#define LUNGE_TICKS     5            /* 닿은 뒤 덮칠 자세를 다 잡기까지 */
#define RIDE_LIFT       0.14f        /* 올라탄 초파리가 바닥에서 뜬 높이(몸 아래가 엎어진 캐릭터의 등에 닿는다) */
#define RIDE_BACK       0.35f        /* 올라탄 초파리의 자리: 엎어진 사람(머리가 화면 쪽)의 이만큼 뒤 */

/* 물린 뒤 지난 화면 수. 물린 틱의 화면이 0이다(물기는 stage_tick 안에서 정해지고 그리기는 tick_no를 올린 뒤에 한다) */
static int since_bite(const runner_t *r) { return tick_no - 1 - r->out_tick; }

/* 물린 뒤 t번째 화면에서 초파리가 덮치기 전 자세에서 올라탈 자리까지 간 몫(0~1). 천천히 떠나 빨라졌다 내려앉으며 느려진다 */
static float bite_reach(int t)
{
    float u = clampf((float)(t + 1) / (float)BITE_TICKS, 0.0f, 1.0f);
    return u * u * (3.0f - 2.0f * u);
}

/* 같은 때 초파리가 더 뛰어오른 높이. 덮치는 포물선이라 떠날 때와 내려앉을 때가 0이다 */
static float bite_hop(int t)
{
    float v = clampf((float)t / (float)(BITE_TICKS - 1), 0.0f, 1.0f);
    return 0.55f * 4.0f * v * (1.0f - v);
}

/* 물린 사람이 물린 뒤 t번째 화면까지 미끄러져 간 거리. 달리던 빠르기에서 SLIDE_TICKS 동안 고르게 줄어 멈춘다 */
static float bite_slide(const runner_t *r, int t)
{
    float v = run_speed * pace_at(r->out_tick);
    if (r->out_tick <= r->stumble_until) v *= stumble_keep;
    else if (r->out_tick <= r->goo_until) v *= goo_keep;
    float s = clampf((float)t, 0.0f, (float)SLIDE_TICKS);
    return v * (s - s * s / (2.0f * (float)SLIDE_TICKS));
}

/* 물린 사람을 그리는 자리(미끄러진 만큼 앞) */
static float down_z(const runner_t *r) { return r->z + bite_slide(r, since_bite(r)); }

/* 닿은 뒤 덮칠 자세를 잡은 정도(0~1). touch_at이 음수면 0 */
static float lunge_of(int touch_at, int tk) { return touch_at < 0 ? 0.0f : clampf((float)(tk - touch_at) / (float)LUNGE_TICKS, 0.0f, 1.0f); }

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

/* 물린 뒤 화면 가장자리를 조금 어둡게: 바깥은 반, 안쪽은 4분의 1만 검은 점을 찍는다 */
static void draw_dim(canvas_t *cv, float k)
{
    int w = (int)(k * 10.0f);
    for (int y = HUD_H; y < PANE_H; y++)
        for (int x = 0; x < PANE_W; x++) {
            int e = x < PANE_W - 1 - x ? x : PANE_W - 1 - x, ey = y - HUD_H < PANE_H - 1 - y ? y - HUD_H : PANE_H - 1 - y;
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

/* 가장자리의 붉은 기운: 가까울수록 넓고, 날갯짓에 맞춰 떨린다 */
static void draw_alarm(canvas_t *cv, const runner_t *r)
{
    float n = nearness(r);
    if (!r->alive || n <= 0.0f) return;
    int w = 1 + (int)(n * 9.0f) + (tick_no / 2) % 2;
    for (int y = HUD_H; y < PANE_H; y++)
        for (int i = 0; i < w; i++) {
            if (i > w / 3 && ((i + y + tick_no / 2) & 1)) continue;          /* 안쪽은 성기게 */
            ui_px(cv, i, y, C_RED);
            ui_px(cv, PANE_W - 1 - i, y, C_RED);
        }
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
    if (eat) blit_spr(cv, &c, spr_runner, RF_DOWN, RUN_U, c.x, 0.0f, 1.7f, fly_bit % 3, 0);   /* 올라탄 채 내려다보므로 눈 바로 앞 */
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

/* ---- 정면 구도: 카메라가 달리는 사람들의 앞쪽 위에서 뒤를 돌아본다 ----
 * 사람은 화면 쪽으로 달려오고, 길은 사람 뒤로 멀어지며, 초파리는 뒤에서 정면으로 날아온다. 좌우는 화면 기준이다
 * (월드의 왼쪽 차선이 화면 왼쪽: 그림만 좌우가 맞도록 그리므로 A를 누르면 화면에서 왼쪽으로 간다).
 * 앞으로 올 길은 사람 아래의 짧은 띠뿐이라, 다가오는 장애물은 그 차선의 바닥 칸에 미리 표시한다(draw_marks) */
#define CAM_FRONT  3.4f                  /* 카메라는 내 캐릭터의 이만큼 앞에 있다 */
#define CAM_FH     3.0f                  /* 그 높이 */
#define FRONT_HOR  26                    /* 소실점의 줄 */
#define CHASER_U   0.08f                 /* 초파리 그림 한 칸의 월드 크기(통로를 거의 막는 덩어리로 보이게 크게) */
#define CHASER_FAR 22.0f                 /* 초파리가 이보다 멀어도 이 거리에 그린다(늘 보이게) */
#define CHASER_BIG 16.0f                 /* 이보다 멀면 그만큼 키워 그린다(멀어도 통로 폭의 1/4~1/3은 되게. 보이는 크기만) */

static cam_t front_cam(const runner_t *r) { return (cam_t){ r->x * 0.6f, r->z + CAM_FRONT, CAM_FH, FRONT_HOR, 1 }; }

/* 쫓아오는 초파리(앞모습). 떠서 날갯짓하며 위아래로 흔들리고, 바닥에 그림자가 진다 */
static void draw_chaser(canvas_t *cv, const cam_t *c, float x, float z, float lift, int frame)
{
    float dz = dep(c, z);
    if (dz < 0.6f) return;
    if (dz > CHASER_FAR) dz = CHASER_FAR;
    box(cv, c, x - 0.9f, x + 0.9f, -0.02f, 0.02f, dz, C_BLACK);
    blit_spr(cv, c, spr_chaser, frame, CHASER_U * (dz > CHASER_BIG ? dz / CHASER_BIG : 1.0f), x, lift, dz, -1, 0);
}

/* 쫓는 초파리의 자세(tk번째 화면). 닿아 있으면(touch_at부터) 덮칠 자세를 잡는다: 날갯짓이 두 배로 빨라지고
 * 몸을 들어 그 사람 쪽으로 기운다. 물리는 장면은 물린 화면 바로 앞의 이 자세에서 이어서 그린다 */
typedef struct { float x, z, lift; int frame; } fly_pose_t;
static fly_pose_t chaser_pose(int tk, int touch_at, const runner_t *prey)
{
    static const int FLAP[4] = { 0, 1, 2, 1 };
    static const float BOB[4] = { 0.0f, 0.06f, 0.12f, 0.06f };
    float a = prey ? lunge_of(touch_at, tk) : 0.0f;
    fly_pose_t p = { fx, fz, 0.2f + BOB[(tk / 2) % 4] * (1.0f - a), FLAP[tk % 4] };
    if (a > 0.0f) {
        p.frame = tk % 2 ? 0 : 2;                            /* 위, 아래만: 날갯짓이 두 배 빠르다 */
        p.lift += 0.35f * a;
        p.z += 0.25f * a;
        p.x += (prey->x - fx) * 0.4f * a;
    }
    return p;
}

static void draw_chaser_flying(canvas_t *cv, const cam_t *c)
{
    fly_pose_t p = chaser_pose(tick_no, fly_touch_at, fly_touch_at >= 0 && fly_target >= 0 ? &pl[fly_target] : NULL);
    draw_chaser(cv, c, p.x, p.z, p.lift, p.frame);
}

/* 바닥 칸 하나: 차선의 x0..x1, z0..z1을 col로 칠하고 검은 테를 두른다. 칸 위의 흰 화살표가 할 일이다:
 * 노랑 위(점프), 주황 아래(슬라이드), 빨강 옆(열린 차선 쪽으로 비키기. 화면의 왼쪽이 A), 초록 위(끈끈이를 뛰어넘기) */
static void floor_tile(canvas_t *cv, const cam_t *c, float x0, float x1, float z0, float z1, color_t col)
{
    float d0 = dep(c, z1), d1 = dep(c, z0);                  /* 가까운 쪽, 먼 쪽 */
    if (d0 > d1) { float t = d0; d0 = d1; d1 = t; }
    if (d0 < 0.6f) d0 = 0.6f;
    int ya = py_of(c, 0.0f, d1), yb = py_of(c, 0.0f, d0);
    if (yb > PANE_H - 1) yb = PANE_H - 1;
    for (int y = ya; y <= yb; y++) {
        float dz = y > HZ(c) ? clampf(FOCAL * c->h / (float)(y - HZ(c)), d0, d1) : d1;
        int xl = px_of(c, x0, dz), xr = px_of(c, x1, dz);
        ui_rect(cv, xl, y, xr - xl + 1, 1, (y == ya || y == yb) ? C_BLACK : col);
        ui_px(cv, xl, y, C_BLACK);
        ui_px(cv, xr, y, C_BLACK);
    }
}

/* 바닥 표시 위의 굵은 화살표. (cx, cy)가 가운데, s가 가로 화살표의 반길이. dir: 0 왼쪽, 1 오른쪽, 3 위, 4 아래.
 * both면 좌우 양쪽을 가리킨다. 화살대는 두께 3, 화살촉은 길이 4의 삼각형. 위아래는 바닥이 눌려 보이므로 짧게 */
static void arrow_shape(canvas_t *cv, int cx, int cy, int s, int dir, int both, color_t col)
{
    const int H = 4;
    if (dir <= 1 || both) {
        ui_rect(cv, cx - s, cy - 1, 2 * s + 1, 3, col);
        for (int side = 0; side < 2; side++) {
            if (!both && side != dir) continue;
            int tip = side ? cx + s : cx - s, sg = side ? -1 : 1;
            for (int i = 0; i < H; i++) ui_rect(cv, tip + sg * i, cy - i, 1, 2 * i + 1, col);
        }
    } else {
        int v = s / 2 + 1, tip = dir == 3 ? cy - v : cy + v, sg = dir == 3 ? 1 : -1;
        ui_rect(cv, cx - 1, cy - v, 3, 2 * v + 1, col);
        for (int i = 0; i < H; i++) ui_rect(cv, cx - i, tip + sg * i, 2 * i + 1, 1, col);
    }
}

/* 검은 테를 두른 흰 화살표 */
static void mark_arrow(canvas_t *cv, int cx, int cy, int s, int dir, int both)
{
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++)
            if (dx || dy) arrow_shape(cv, cx + dx, cy + dy, s, dir, both, C_BLACK);
    arrow_shape(cv, cx, cy, s, dir, both, C_WHITE);
}

/* ---- 할 일 알림(그리기만. 판정의 때는 그대로다) ----
 * 무엇을: 내 차선을 막는 가장 가까운 장애물 하나에 대해, 내 캐릭터 머리 위에 큰 행동 표시(바닥 표시와 같은 색의 동그라미 안에
 *        흰 화살표)와 누를 키를 띄운다. 점프 W, 슬라이드 S, 옆으로 A 또는 D(열린 차선 쪽).
 * 언제: 그 차선의 바닥 칸이 리듬 게임의 노트처럼 내 발밑의 판정선으로 다가오고, 동그라미 둘레의 고리가 줄어든다.
 *       칸이 판정선에 닿고 고리가 동그라미에 붙는 때가 누를 때다(그때부터 동그라미가 희게 바뀌어 "지금"을 보인다. 깜빡이지 않는다).
 * 누를 때는 판정에서 거꾸로 셈한다: 점프는 장애물에 닿는 틱에 jump_z가 0.4 넘게 떠 있으려면 닿기 2~7틱 전에 누른다.
 * 슬라이드는 닿기 0~9틱 전, 옆으로는 닿기 1틱 전보다 앞서 누르면 된다. 알림의 "지금"은 그 가운데쯤(아래 CUE_*).
 * 제때 지나가면 머리 위에 작은 반짝임이 잠깐 오른다 */
static const color_t TILE[4] = { C_RED, C_YELLOW, C_ORANGE, C_GREEN };   /* 장애물 종류마다(기둥, 가로대, 들보, 끈끈이) */

/* 바닥 칸: 알림을 띄운 때부터 "지금"까지 화면 아래쪽에서 내 발밑의 판정선까지 다가온다 */
static void draw_marks(canvas_t *cv, const cam_t *c, const runner_t *r)
{
    cue_t q = cue_for(r);
    if (q.act == ACT_NONE || q.t - (float)q.now_t > (float)CUE_LEAD) return;
    float f = clampf((q.t - (float)q.now_t) / (float)CUE_LEAD, 0.0f, 1.0f);
    float line = r->z + 0.12f, zm = line + 0.16f + f * 0.5f;    /* 멀수록 화면 아래(맨 아래 안내 글의 위까지) */
    float dl = dep(c, line);                                  /* 판정선: 세 차선을 가로지르는 흰 점선 */
    int y = py_of(c, 0.0f, dl), xa = px_of(c, -HALF, dl), xb = px_of(c, HALF, dl);
    for (int x = xa; x <= xb; x++) {
        ui_px(cv, x, y + 1, C_BLACK);
        if ((x / 3) % 2 == 0) ui_px(cv, x, y, C_WHITE);
    }
    int k = q.k;
    for (int lane = -1; lane <= 1; lane++) {
        if (!(ob[k].lanes & (1 << (lane + 1)))) continue;
        floor_tile(cv, c, (float)lane - 0.44f, (float)lane + 0.44f, zm - 0.16f, zm + 0.16f, TILE[ob[k].kind]);
        float dz = dep(c, zm);
        int cx = px_of(c, (float)lane, dz), cy = py_of(c, 0.0f, dz), s = (int)(FOCAL * 0.34f / dz);
        if (s < 3) s = 3;
        if (ob[k].kind == OB_PILLAR) {                       /* 막힌 칸: 비켜야 할 쪽(열린 차선 쪽)을 가리킨다. 화면의 왼쪽이 A다 */
            int left = 0, right = 0;
            for (int o = -1; o <= 1; o++)
                if (!(ob[k].lanes & (1 << (o + 1)))) { if (o < lane) left = 1; else right = 1; }
            if (left && right) mark_arrow(cv, cx, cy, s, 2, 1);
            else mark_arrow(cv, cx, cy, s, right ? 1 : 0, 0);
        } else mark_arrow(cv, cx, cy, s, ob[k].kind == OB_BEAM ? 4 : 3, 0);
    }
}

/* 동그라미(안을 칠함) */
static void disk(canvas_t *cv, int cx, int cy, float rad, color_t col)
{
    int R = (int)ceilf(rad);
    for (int dy = -R; dy <= R; dy++)
        for (int dx = -R; dx <= R; dx++)
            if ((float)(dx * dx + dy * dy) <= rad * rad) ui_px(cv, cx + dx, cy + dy, col);
}

/* 알림의 단계: 0 없음, 3 2 1 세는 숫자, 4 "지금"(누를 때부터 닿을 때까지). 이미 했으면 0 */
static int cue_phase(const runner_t *r, cue_t *q)
{
    *q = cue_for(r);
    if (!r->alive || q->act == ACT_NONE) return 0;
    float wait = q->t - (float)q->now_t;
    if (wait > (float)CUE_LEAD || q->t < -0.5f) return 0;
    if (q->act == ACT_JUMP && in_air(r)) return 0;
    if (q->act == ACT_SLIDE && sliding(r)) return 0;
    if (q->act == ACT_SIDE && r->lane != r->from_lane && tick_no - r->lane_at <= lane_ticks) return 0;
    if (wait <= 0.0f) return 4;
    int d = (int)ceilf(wait / (float)CUE_BEAT);
    return d < 1 ? 1 : (d > 3 ? 3 : d);
}

/* 큰 숫자(3x5 점을 sc배로, 흰 속에 검은 테) */
static void big_digit(canvas_t *cv, int x, int y, int d, int sc)
{
    static const char *const G[4] = { "", ".#.##..#..#.###", "###..#####..###", "###..#.##..####" };
    const char *g = G[d];
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < 15; i++) {
            if (g[i] != '#') continue;
            int gx = x + (i % 3) * sc, gy = y + (i / 3) * sc;
            if (pass == 0) ui_rect(cv, gx - 1, gy - 1, sc + 2, sc + 2, C_BLACK);
            else ui_rect(cv, gx, gy, sc, sc, C_WHITE);
        }
}

/* 누를 키: 흰 키 모양 위의 검은 글자 */
static void keycap(canvas_t *cv, int x, int y, const char *k)
{
    ui_rect(cv, x - 1, y - 1, 10, 12, C_BLACK);
    ui_rect(cv, x, y, 8, 10, C_WHITE);
    ui_rect(cv, x, y + 8, 8, 2, C_GRAY3);
    ui_text(cv, x + 1, y + 1, k, C_BLACK);
}

/* 머리 위 알림 한 덩이(왼쪽부터 큰 숫자나 "지금!", A 키, 동그라미, 오른쪽 키)의 가로 자리. 덩이가 칸 밖으로 나가거나 칸
 * 가장자리의 붉은 경보 테(draw_alarm. 빽빽한 몫은 가장자리 네 칸)에 가리지 않게, 덩이 전체를 [CUE_MARGIN, PANE_W - CUE_MARGIN)
 * 안으로 옮긴다(맨 왼쪽 차선에서 "지금!"의 앞 글자가 테에 가려 "|금!"으로 보였다). 동그라미는 머리 위에서 조금 비켜도 된다 */
#define CUE_MARGIN 5
typedef struct {
    int cx;                          /* 옮긴 뒤 동그라미의 가운데 */
    float R;                         /* 동그라미의 반지름 */
    int text_x, digit_sc;            /* 큰 숫자나 "지금!"의 왼쪽 끝, 큰 숫자의 배율 */
    int key_l, key_r;                /* A 키, 오른쪽 키(W, S, D)의 왼쪽 끝(keycap의 x) */
    int x0, x1;                      /* 덩이 전체(검은 테까지)의 왼쪽 끝과 오른쪽 끝 */
} cue_geo_t;

static cue_geo_t cue_geo(int cx, const cue_t *q, int now, int pop)
{
    cue_geo_t g = { 0 };
    g.R = now && pop ? 10.5f : 8.5f;
    int Ri = (int)g.R, has_l = q->act == ACT_SIDE && q->left, has_r = q->act != ACT_SIDE || q->right;
    int left_edge = -Ri - 4 - (has_l ? 14 : 0), tl;
    if (!now) { g.digit_sc = pop ? 4 : 3; tl = left_edge - 3 * g.digit_sc - 1; }
    else tl = left_edge - ui_text_w("지금!") - 1;
    int lo = tl - 1;                                            /* 글자와 숫자의 검은 테 */
    int hi = has_r ? Ri + 4 + 8 : (int)ceilf(g.R + 1.5f);       /* 키의 검은 테 끝(keycap은 x - 1부터 10칸), 없으면 동그라미의 테 */
    if (cx + hi > PANE_W - 1 - CUE_MARGIN) cx = PANE_W - 1 - CUE_MARGIN - hi;
    if (cx + lo < CUE_MARGIN) cx = CUE_MARGIN - lo;             /* 둘 다 넘치면 왼쪽(읽기 시작하는 글자)을 먼저 지킨다 */
    g.cx = cx;
    g.text_x = cx + tl;
    g.key_l = cx - Ri - 13;
    g.key_r = cx + Ri + 4;
    g.x0 = cx + lo;
    g.x1 = cx + hi;
    return g;
}

/* 머리 위의 행동 표시, 줄어드는 고리, 누를 키. 그리고 제때 지나간 뒤의 반짝임 */
static void draw_cue(canvas_t *cv, const cam_t *c, const runner_t *r)
{
    float dz = dep(c, r->z);
    int cx = px_of(c, r->x, dz), head = py_of(c, jump_z(r) + 1.7f, dz), cy = head - 11;
    if (cy < HUD_H + 9) cy = HUD_H + 9;
    /* 반짝임: 바로 앞에 지난 장애물이 내 차선을 막았고 부딪히지 않았으면, 지난 뒤 8틱 동안 작은 마름모 셋이 오른다 */
    if (r->next_ob > 0) {
        int k = r->next_ob - 1;
        float since = -ticks_to(r, ob[k].z);
        if ((ob[k].lanes & (1 << (r->lane + 1))) && since >= 0.0f && since < 8.0f && tick_no > r->stumble_until && tick_no > r->goo_until) {
            int a = (int)since;
            for (int i = 0; i < 3; i++) {
                int sx = cx - 10 + i * 10, sy = head - 4 - a - (i == 1 ? 3 : 0);
                color_t col = a < 5 ? C_YELLOW : C_WHITE;
                ui_px(cv, sx, sy - 1, col); ui_px(cv, sx - 1, sy, col); ui_px(cv, sx, sy, C_WHITE); ui_px(cv, sx + 1, sy, col); ui_px(cv, sx, sy + 1, col);
            }
        }
    }
    cue_t q;
    int ph = cue_phase(r, &q);
    if (!ph) return;
    float wait = q.t - (float)q.now_t;
    color_t col = TILE[ob[q.k].kind];
    int now = ph == 4;
    /* "지금"이 된 뒤 3틱은 화살표가 크게 튄다. 숫자는 바뀐 뒤 2틱 동안 한 단계 크다(깜빡임 없음) */
    int pop = now ? wait > -3.0f : ((float)ph * (float)CUE_BEAT - wait < 2.0f);
    cue_geo_t g = cue_geo(cx, &q, now, pop);                /* 덩이 전체가 칸 안(경보 테 안쪽)에 들게 옮긴다 */
    cx = g.cx;
    const float R = g.R;
    disk(cv, cx, cy, R + 1.5f, C_BLACK);
    disk(cv, cx, cy, R, now ? C_WHITE : col);
    int dir = q.act == ACT_JUMP ? 3 : (q.act == ACT_SLIDE ? 4 : (q.right && !q.left ? 1 : 0));
    int both = q.act == ACT_SIDE && q.left && q.right, as = now && pop ? 7 : 5;
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++)
            if (dx || dy) arrow_shape(cv, cx + dx, cy + dy, as, dir, both, C_BLACK);
    arrow_shape(cv, cx, cy, as, dir, both, now ? col : C_WHITE);
    /* 누를 키(세는 동안에도 늘 보인다) */
    int kx = g.key_r;
    if (q.act == ACT_JUMP) keycap(cv, kx, cy - 5, "W");
    else if (q.act == ACT_SLIDE) keycap(cv, kx, cy - 5, "S");
    else {
        if (q.left) keycap(cv, g.key_l, cy - 5, "A");
        if (q.right) keycap(cv, kx, cy - 5, "D");
    }
    /* 큰 숫자 3, 2, 1(동그라미의 왼쪽), "지금"에는 그 자리에 "지금!" */
    if (!now) {
        int sc = g.digit_sc;
        big_digit(cv, g.text_x, cy - (5 * sc) / 2, ph, sc);
    } else {
        int x = g.text_x;
        for (int dy = -1; dy <= 1; dy++)
            for (int dx = -1; dx <= 1; dx++)
                if (dx || dy) ui_text(cv, x + dx, cy - 6 + dy, "지금!", C_BLACK);
        ui_text(cv, x, cy - 6, "지금!", C_YELLOW);
    }
}

/* 올라탄 초파리의 다리만: 아래쪽 줄의 다리(갈색, 검은 테) 가운데 몸통 둘레는 빼고. 엎어진 사람 위에 덧그려 붙잡게 한다 */
static int fly_legs(int sx, int sy, int w, int h, color_t k)
{
    return sy * 100 >= h * 74 && (sx * 100 < w * 36 || sx * 100 > w * 64) && (k == C_BROWN || k == C_BLACK);
}

/* 물린 사람이 엎어진 그림의 자리(물린 자리에서 미끄러진 만큼, 넘어지며 화면 쪽으로 나온 만큼 앞) */
#define DOWN_AHEAD 0.3f

/* 바닥에 깔린 그림자: x 둘레 hw, 깊이 z0(먼 쪽)~z1(가까운 쪽)의 바닥을 반만 검게 찍는다 */
static void ground_shadow(canvas_t *cv, const cam_t *c, float x, float hw, float z0, float z1, float k)
{
    float d0 = dep(c, z1), d1 = dep(c, z0);                  /* 가까운 쪽, 먼 쪽 */
    if (d0 > d1) { float t = d0; d0 = d1; d1 = t; }
    if (d1 < 0.6f) return;
    if (d0 < 0.6f) d0 = 0.6f;
    for (int y = py_of(c, 0.0f, d1); y <= py_of(c, 0.0f, d0) && y < PANE_H; y++) {
        float dz = y > HZ(c) ? clampf(FOCAL * c->h / (float)(y - HZ(c)), d0, d1) : d1;
        for (int px = px_of(c, x - hw, dz); px <= px_of(c, x + hw, dz); px++)
            if (dith(px, y, k)) ui_px(cv, px, y, C_BLACK);
    }
}

/* 엎드린 몸의 그림자가 깔리는 범위(엎드린 그림의 자리 기준): 발끝 쪽으로 뒤에, 정수리 바로 아래까지 */
#define DOWN_FEET 0.6f
#define DOWN_HEAD 0.06f

/* ---- 무는 입(만화처럼. 피나 상처는 그리지 않는다) ----
 * 초파리 그림(앞모습)의 입은 얼굴 아래 가운데에 있다. 칸의 점 크기로 그 자리에 그린다(s: 그림 한 칸이 칸의 몇 점인가).
 * 벌림: 검은 테의 큰 입 안이 짙은 붉은색이고 위아래 가장자리에 흰 톱니 이빨. 다묾: 입을 사람의 등까지 내리꽂아 위아래 이빨이
 * 맞물린 흰 지그재그로 사람 위에 겹쳐 그린다 */
enum { MOUTH_NONE, MOUTH_OPEN, MOUTH_HALF, MOUTH_CLAMP };

static void draw_mouth(canvas_t *cv, int mx, int my, float s, int kind)
{
    if (kind == MOUTH_NONE) return;
    /* 다문 입은 사람의 등보다 좁게(작게 볼 때도 사람이 가려지지 않게) */
    float hw = (kind == MOUTH_CLAMP ? 5.0f : 7.5f) * s, hh = kind == MOUTH_OPEN ? 5.0f * s : (kind == MOUTH_HALF ? 2.8f * s : 1.9f * s);
    if (hw < (kind == MOUTH_CLAMP ? 2.5f : 3.0f)) hw = kind == MOUTH_CLAMP ? 2.5f : 3.0f;
    if (hh < 1.2f) hh = 1.2f;
    float tw = s * 2.6f < 2.0f ? 2.0f : s * 2.6f;            /* 이빨 하나의 폭 */
    float th = kind == MOUTH_CLAMP ? hh : (s * 1.8f < 1.0f ? 1.0f : s * 1.8f);   /* 이빨의 길이 */
    int x0 = (int)floorf((float)mx - hw), x1 = (int)ceilf((float)mx + hw), y0 = (int)floorf((float)my - hh), y1 = (int)ceilf((float)my + hh);
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            float u = ((float)x + 0.5f - (float)mx) / hw, v = ((float)y + 0.5f - (float)my) / hh, q = u * u + v * v;
            if (q > 1.0f) continue;
            if (q > 0.62f) { ui_px(cv, x, y, C_BLACK); continue; }      /* 테 */
            float k = fmodf((float)(x - x0) + 0.5f, tw) / tw;        /* 0~1: 이빨 한 개 안의 자리 */
            float tooth = th * (1.0f - fabsf(2.0f * k - 1.0f));       /* 가운데가 뾰족한 삼각형 */
            float top = (float)y + 0.5f - ((float)my - hh), bot = ((float)my + hh) - ((float)y + 0.5f);
            if (kind == MOUTH_CLAMP) {                               /* 맞물린 이빨: 가운데 줄을 사이에 두고 위아래로 엇갈린다 */
                float mid = (float)y + 0.5f - (float)my, k2 = fmodf(k + 0.5f, 1.0f);
                float t2 = th * (1.0f - fabsf(2.0f * k2 - 1.0f));
                ui_px(cv, x, y, (mid <= 0.0f && -mid < tooth) || (mid > 0.0f && mid < t2) ? C_WHITE : C_BLACK);
            } else if (top < tooth + 0.6f || bot < tooth * 0.8f + 0.6f) {
                ui_px(cv, x, y, C_WHITE);                             /* 위아래 톱니 */
            } else {
                ui_px(cv, x, y, v > 0.3f && fabsf(u) < 0.45f ? C_PINK : C_BLACK);   /* 입 안은 어둡고 아래 가운데에 혀 */
            }
        }
}

/* 무는 순간의 짧은 충격 표시: 작은 별(가운데 흰 점과 노란 네 끝)과 꺾인 짧은 선. 한 점에서 사방으로 고르게 뻗는 무늬는 쓰지 않는다 */
static void spark(canvas_t *cv, int x, int y, int r)
{
    for (int i = 1; i <= r; i++) {
        ui_px(cv, x - i, y, C_YELLOW); ui_px(cv, x + i, y, C_YELLOW);
        ui_px(cv, x, y - i, C_YELLOW); ui_px(cv, x, y + i, C_YELLOW);
    }
    ui_px(cv, x, y, C_WHITE);
}

static void kink(canvas_t *cv, int x, int y, int dir)
{
    static const int DY[5] = { 0, -1, 0, -1, -2 };
    for (int i = 0; i < 5; i++) ui_px(cv, x + dir * i, y + DY[i], C_WHITE);
}

/* 물린 사람(정면)과 덮치는 초파리. 내 칸이든 남의 칸이든 물린 사람의 자리에 같은 장면을 그린다 */
static void draw_bitten_front(canvas_t *cv, const cam_t *c, const runner_t *r, int who)
{
    int t = since_bite(r), seat = who % 3;
    float zd = down_z(r), zb = zd + DOWN_AHEAD;
    if (!fly_rides(who)) {                                   /* 초파리가 다른 사람에게 갔다: 엎어진 몸만(초파리는 따로 그린다) */
        ground_shadow(cv, c, r->x, 0.72f, zb - DOWN_FEET, zb + DOWN_HEAD, 0.5f);
        blit_spr(cv, c, spr_runner, RF_DOWN, RUN_U, r->x, 0.0f, dep(c, zb), seat, 0);
        return;
    }
    if (t >= SURPRISE_TICKS)                                 /* 넘어지기 시작하면 바닥에 넓은 그림자가 깔린다 */
        ground_shadow(cv, c, r->x, 0.72f, zb - DOWN_FEET, zb + DOWN_HEAD, t < SURPRISE_TICKS + 2 ? 0.25f : 0.5f);
    /* 초파리: 물린 화면 바로 앞의 자세(덮칠 준비)에서 이어 뒤 위쪽으로 포물선을 그리며 엎어진 등 뒤에 내려앉는다 */
    fly_pose_t p0 = chaser_pose(r->out_tick, fly_bit_touch, r);
    float k = bite_reach(t), ride_z = zd + DOWN_AHEAD - RIDE_BACK;
    float x = p0.x + (r->x - p0.x) * k, z = p0.z + (ride_z - p0.z) * k, lift = p0.lift + (RIDE_LIFT - p0.lift) * k + bite_hop(t);
    int landed = t >= BITE_TICKS - 1, e = t - (BITE_TICKS - 1), frame, mouth = MOUTH_NONE;
    int cp = landed ? chomp_phase(e) : -1;
    if (!landed) {
        static const int GLIDE[BITE_TICKS - 1] = { 2, 0, 0, 0, 1 };   /* 박차고 날개를 펴 활공하다 내려앉기 직전에 접는다 */
        frame = GLIDE[t < 0 ? 0 : t];
        if (t >= BITE_TICKS - 3) mouth = MOUTH_OPEN;                  /* 내려앉기 직전: 입을 크게 벌린다 */
    } else if (cp >= 0) {
        /* "콱": 닿은 채 멈춤(0, 1) -> 들어올림(2, 3) -> 뒤로 젖혀 입을 벌림(4, 5) -> 내리꽂음(6, 날개가 파르르) -> 다시 닿음.
         * 머리와 몸이 함께 쏠린다. 멀리서(남의 칸) 볼수록 움직임을 크게 해 작은 그림에서도 읽히게 한다 */
        static const int CF[CHOMP_CYCLE] = { 4, 4, 3, 3, 3, 3, 2 };
        static const int CM[CHOMP_CYCLE] = { MOUTH_CLAMP, MOUTH_CLAMP, MOUTH_NONE, MOUTH_HALF, MOUTH_OPEN, MOUTH_OPEN, MOUTH_HALF };
        static const float CL[CHOMP_CYCLE] = { -0.12f, -0.10f, 0.03f, 0.10f, 0.18f, 0.20f, 0.0f };
        static const float CZ[CHOMP_CYCLE] = { 0.10f, 0.08f, 0.0f, -0.04f, -0.08f, -0.08f, 0.06f };
        float amp = clampf(dep(c, z) / 3.8f, 1.0f, 2.2f);
        frame = CF[cp];
        mouth = CM[cp];
        lift = RIDE_LIFT + CL[cp] * (CL[cp] > 0.0f ? amp : 1.0f);   /* 키우는 것은 젖히는 쪽만(내리꽂는 쪽을 키우면 작은 사람을 덮는다) */
        z += CZ[cp] * (CZ[cp] < 0.0f ? amp : 1.0f);
    } else {
        /* 다 문 뒤(혼자 남아 그 자리에 머물 때): 고개를 숙였다 들고(3, 4), 한 번씩 날개를 떤다(2) */
        static const int FR[10] = { 3, 3, 4, 4, 4, 4, 3, 2, 3, 3 };
        static const float LF[10] = { 0.02f, 0.01f, -0.04f, -0.07f, -0.07f, -0.05f, 0.0f, 0.04f, 0.02f, 0.01f };
        static const float SW[10] = { 0.0f, 0.02f, 0.03f, 0.02f, 0.0f, -0.02f, -0.03f, -0.02f, 0.0f, 0.0f };
        frame = FR[e % 10];
        lift = RIDE_LIFT + LF[e % 10];
        x += SW[e % 10];
    }
    draw_chaser(cv, c, x, z, lift, frame);
    /* 입의 자리: 초파리 그림의 얼굴 아래 가운데(고개를 숙인 그림 4는 두 줄 아래) */
    float dzm = dep(c, z) > CHASER_FAR ? CHASER_FAR : dep(c, z);
    float um = CHASER_U * (dzm > CHASER_BIG ? dzm / CHASER_BIG : 1.0f), sm = FOCAL * um / (dzm > 0.6f ? dzm : 0.6f);
    int mx = px_of(c, x, dzm), my = py_of(c, lift + (36.0f - 1.5f - (frame == 4 ? 23.0f : 21.0f)) * um, dzm);
    if (mouth != MOUTH_CLAMP) draw_mouth(cv, mx, my + (int)lroundf(4.0f * sm), sm, mouth);    /* 겹눈 바로 아래 */
    /* 사람: 놀라 팔을 들었다가(SURPRISE_TICKS) 화면 쪽으로 앞으로 고꾸라지며(두 장: 숙이며 낮아지고 넓어진다) 납작 엎드리고,
     * 엎드린 뒤에는 벌린 손과 발끝을 좌우로 까딱이며 버둥거린다(두 장을 0.15초마다 바꾼다) */
    if (t < SURPRISE_TICKS) {
        blit_spr(cv, c, spr_runner, RF_SURPRISED, RUN_U, r->x, 0.0f, dep(c, zd), seat, 0);
    } else if (t < SURPRISE_TICKS + 2) {
        float f = (float)(t - SURPRISE_TICKS + 1) / 3.0f;   /* 1/3, 2/3 */
        blit_spr(cv, c, spr_runner, t == SURPRISE_TICKS ? RF_FALL1 : RF_FALL2, RUN_U, r->x, 0.0f, dep(c, zd + DOWN_AHEAD * f), seat, 0);
    } else {
        /* 물리는 순간 움찔 눌렸다(0) 튀어 오르고(1) 팔다리를 쭉 편다(그림 21). 다 문 뒤에는 0.15초마다 까딱인다 */
        int s = t - (SURPRISE_TICKS + 2);
        int fr = cp == 0 || cp == 1 ? RF_DOWN2 : (cp >= 0 ? RF_DOWN : (landed && (s / 3) % 2 ? RF_DOWN2 : RF_DOWN));
        blit_ex(cv, c, spr_runner, fr, RUN_U, r->x, 0.0f, dep(c, zb), seat, 0, cp == 0 ? 0.8f : (cp == 1 ? 1.08f : 1.0f), NULL);
    }
    if (!landed) return;
    /* 다리로 붙잡는다: 초파리 다리를 사람 위에 덧그린다 */
    blit_ex(cv, c, spr_chaser, frame, um, x, lift, dzm, -1, 0, 1.0f, fly_legs);
    if (mouth == MOUTH_CLAMP) {                              /* 콱: 입을 사람의 등까지 내리꽂아 이빨이 맞물린 채 사람 위에 겹친다 */
        /* 이빨은 엎드린 사람의 등 윗가장자리를 물고 걸친다(그림 12의 몸은 위에서 15줄째부터). 몸 대부분은 그대로 보인다 */
        float dzb = dep(c, zb), top = (float)HZ(c) + FOCAL * (c->h - 27.0f * RUN_U) / dzb, bot = (float)HZ(c) + FOCAL * (c->h + RUN_U) / dzb;
        int back_y = (int)lroundf(top + (bot - top) * 15.0f / 28.0f - 1.2f * sm);
        int bite_y = back_y < my + (int)lroundf(2.0f * sm) ? my + (int)lroundf(2.0f * sm) : back_y;
        draw_mouth(cv, mx, bite_y, sm, MOUTH_CLAMP);
        int ox = (int)lroundf(8.5f * sm) + 2;
        if (cp == 0) {                                       /* 무는 순간: 양옆에 작은 별 둘과 꺾인 선, 셋째 별은 조금 아래 */
            spark(cv, mx - ox, bite_y - 1, sm > 1.2f ? 2 : 1);
            spark(cv, mx + ox, bite_y - 2, sm > 1.2f ? 2 : 1);
            spark(cv, mx + ox / 2, bite_y + (int)lroundf(3.0f * sm) + 1, 1);
            kink(cv, mx - ox - 3, bite_y + 2, -1);
            kink(cv, mx + ox + 3, bite_y + 1, 1);
        } else {                                             /* 그다음 화면: 별이 바깥으로 조금 밀려나고 작은 조각이 튄다 */
            spark(cv, mx - ox - 2, bite_y - 3, 1);
            spark(cv, mx + ox + 2, bite_y - 4, 1);
            ui_px(cv, mx - ox + 1, bite_y - 5, C_GRAY3);
            ui_px(cv, mx + ox - 1, bite_y - 6, C_WHITE);
            ui_px(cv, mx + 2, bite_y - (int)lroundf(4.0f * sm) - 2, C_GRAY3);
        }
    }
    if (e < 5)                                               /* 내려앉을 때 양옆으로 이는 먼지 */
        for (int s = -1; s <= 1; s += 2)
            for (int j = 0; j < 2; j++)
                puff(cv, c, r->x + (float)s * (0.5f + 0.16f * (float)e + 0.14f * (float)j), 0.02f + 0.05f * (float)e,
                     dep(c, zd + DOWN_AHEAD + 0.15f * (float)j), 0.08f + 0.03f * (float)e, e < 2 ? C_WHITE : C_GRAY3);
}

/* 내 칸의 그림(위 띠와 거울은 stage_draw가 그린다). 먼 것부터: 뒤로 지나간 장애물, 초파리, 사람들, 앞으로 올 장애물 */
static void draw_front(canvas_t *me, const runner_t *r, int view)
{
    runner_t rv = *r;                                        /* 물린 사람의 카메라는 미끄러지는 몸을 따라가 천천히 멈춘다 */
    if (!r->alive) rv.z = down_z(r);
    cam_t c = front_cam(&rv);
    draw_corridor(me, &c);
    if (r->alive) draw_marks(me, &c, r);
    struct { float z; int kind, idx; } item[MAX_OBS + STAGE_MAX_PLAYERS + 1];
    int n = 0;
    for (int k = 0; k < n_ob; k++) {
        float d = dep(&c, ob[k].z);
        if (d > 0.6f && d < VIEW_FAR) item[n++] = (typeof(item[0])){ ob[k].z, 0, k };
    }
    int ride = fly_bit >= 0 && fly_rides(fly_bit) ? fly_bit : -1;   /* 초파리가 올라탄 사람: 그 사람의 장면이 초파리도 그린다 */
    for (int p = 0; p < n_players; p++)
        if (pl[p].alive || p == view || p == ride) item[n++] = (typeof(item[0])){ pl[p].alive ? pl[p].z : down_z(&pl[p]), 1, p };
    if (ride < 0) item[n++] = (typeof(item[0])){ fz < c.z - CHASER_FAR ? c.z - CHASER_FAR : fz, 2, 0 };
    for (int i = 1; i < n; i++)                              /* 가까이 올수록 z가 크다: 작은 것부터 */
        for (int j = i; j > 0 && item[j].z < item[j - 1].z; j--) { typeof(item[0]) t = item[j]; item[j] = item[j - 1]; item[j - 1] = t; }
    for (int i = 0; i < n; i++) {
        if (item[i].kind == 0) draw_obstacle(me, &c, item[i].idx);
        else if (item[i].kind == 2) draw_chaser_flying(me, &c);
        else if (!pl[item[i].idx].alive) draw_bitten_front(me, &c, &pl[item[i].idx], item[i].idx);
        else draw_runner(me, &c, &pl[item[i].idx], item[i].idx);
    }
    if (r->alive) draw_cue(me, &c, r);                       /* 내 칸에서는 나의 할 일만 크게 */
}

/* 검은 테를 두른 글자(바탕 상자 없이) */
static void outline_text(canvas_t *cv, int x, int y, const char *s, color_t col)
{
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++)
            if (dx || dy) ui_text(cv, x + dx, y + dy, s, C_BLACK);
    ui_text(cv, x, y, s, col);
}

void stage_draw(int player, canvas_t *fly_canvas, canvas_t *me)
{
    char buf[24];
    const runner_t *self = &pl[player];
    /* 물린 사람은 물리는 장면을 0.5초 본 뒤 살아 있는 사람을 따라가며 본다(관전). 아무도 없으면 물린 자리에 머문다 */
    int view = view_of(player);
    const runner_t *r = &pl[view];

    draw_fly_eye(fly_canvas);
    draw_front(me, r, view);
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
        /* 칸의 맨 아래 한 줄(검은 테 글자): 방금 일어난 일(쿵, 끈적, 붙었다)을 6틱 보여 주고, 그 뒤로는 다가오는 장애물에
         * 할 일이 먼저다(안내가 없으면 일어난 일을 12틱까지 마저 보여 준다) */
        color_t col = C_BAD;
        const char *line = tick_no < r->msg_until - 6 ? NULL : hint_for(r, &col);
        if (!line && tick_no < r->msg_until) {
            static const char *const text[] = { "", "쿵!", "끈적!", "붙었다!", "멀어졌다!" };
            line = text[r->msg];
            col = r->msg == MSG_GOO ? C_GREEN : (r->msg == MSG_AWAY ? C_GOOD : C_BAD);
        }
        if (line) {
            int w = ui_text_w(line);                         /* 칸의 맨 아래(초파리의 얼굴과 바닥 표시를 가리지 않는다) */
            outline_text(me, (PANE_W - w) / 2, PANE_H - UI_KFONT_H - 1, line, col);
        }
    }
    /* 박자 소리와 바깥 바탕: 내 칸에 내 알림의 단계(3, 2, 1, 지금)와 초파리가 가까운 정도(0~7)를 적어 두면 클라이언트가 읽어
     * 삑 소리를 내고 진행 화면의 바깥 바탕을 붉게 한다(ui_beat_mark) */
    cue_t q;
    int near7 = r->alive ? (int)lroundf(nearness(r) * 7.0f) : 7;
    int beat = view == player ? (self->alive && tick_no - self->away_at < 3 && self->away_at > 0 ? 5 : cue_phase(self, &q)) : 0;
    if (view == player && !self->alive && player == fly_bit && fly_rides(player) && chomp_phase(since_bite(self) - (BITE_TICKS - 1)) == 0)
        beat = 6;                                            /* 6은 초파리가 무는 순간(콱) */
    ui_beat_mark(me, beat | (near7 << 3));                   /* 5는 "멀어졌다!"(띵 한 번) */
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
