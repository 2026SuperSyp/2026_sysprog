/* 음식 골라 먹기 (담당: 김고은)
 *
 * 위에서 음식이 세 줄(왼쪽, 가운데, 오른쪽) 가운데 한 줄로 떨어진다.
 * A, D(또는 ←, →)로 움직인다. 머리에 닿은 것은 저절로 먹는다.
 * 단 음식은 받아먹고, 쓴 것, 짠 것, 썩은 것, 먹을 수 없는 것(의자, 돌 등)은 피해야 한다.
 * 먹은 음식은 발밑에 탑으로 쌓이고, 나쁜 음식을 먹으면 하트가 깎이고 탑이 무너진다.
 * 내 머리 쪽으로 오던 나쁜 음식을 피하면 점수를 조금 준다(다른 줄로 떨어진 것은 주지 않는다).
 * 하트를 다 잃으면 탈락해 그 자리에서 멈춘다(판은 끝까지 간다). 탈락한 사람은 R을 누르면 그 자리에서
 * 하트 1개로 되살아나고 revive_penalty점을 잃는다(몇 번이든). 되살아난 뒤 웩 하는 틱 수 동안은
 * 못 움직이고 닿은 것을 먹지 않는다(머리에 닿아 있던 나쁜 음식에 바로 다시 탈락하지 않게). 초파리는 되살아나지 않는다.
 *
 * 초파리
 *  - 이동은 규칙이다: 다음에 떨어지는 음식의 줄로 간다. (진짜 뇌에는 음식을 찾아가는
 *    감각인 냄새가 연결되어 있지 않다. docs/guide.md "진짜 뇌")
 *  - 먹을지 말지는 뇌가 정한다: 음식이 몸에 닿아 있는 동안 그 음식의 맛을 다리로 느끼게
 *    (자극) 하고, 뇌의 먹기 반응(BR_FEED)이 기준을 넘으면 먹는다. 사람은 닿으면 바로 먹지만
 *    초파리는 다리로 맛을 보고 거부할 수 있다(실제 초파리도 다리에 맛 감각 뉴런이 있다).
 *  - 함정: 단짠 캐러멜은 단맛이 세다. 진짜 뇌는 단맛이 1.0이면 짠맛을 줘도 먹는다
 *    (docs/guide.md "가짜 뇌와 진짜 뇌의 차이"). 그래서 초파리는 단짠에 속는다. */
#include "stage.h"
#include "brain.h"
#include "stages/phantom.h"

#include <math.h>
#include <stdio.h>

#define MAX_FOODS   64
#define MAX_LAYERS  64
#define HUD_H       12
#define N_LANES     3
#define LANE_W      30                 /* 줄 사이 거리 */
#define GROUND_Y    90                 /* 땅의 높이. 모두 같다 */
#define BODY_H      22                 /* 사람 그림의 키. 초파리는 이 높이에 떠서 난다 */
#define LAYER_H     4                  /* 탑 한 층의 높이 */
#define SPAWN_Y     (HUD_H + 16)        /* 음식의 아래쪽이 처음 나오는 높이(점수 줄과 겹치지 않게) */

/* 음식 종류. 맛의 세기는 뇌에 주는 자극이다(0.0~1.0). 그림은 assets/<sprite>.spr */
enum { F_DONUT, F_COOKIE, F_ICECREAM, F_MELON, F_CANDY, F_PUDDING, F_CAKE,   /* 단맛: 먹기 */
       F_COFFEE, F_PILL, F_BITTERMELON, F_BROCCOLI, F_GINSENG,                  /* 쓴맛: 피하기 */
       F_SALTSHAKER, F_SOYSAUCE, F_ANCHOVY, F_CHEESE, F_CANNEDHAM, F_STEAK,     /* 짠맛: 피하기 */
       F_CHAIR, F_ROCK, F_DUCK, F_DICE, F_BULB,                                 /* 못 먹는 것 */
       F_CAMPFIRE, F_CHEST, F_BONE, F_COIN,
       F_CARAMEL,                                                               /* 함정 */
       F_COUNT };
#define FIRST_GOOD F_DONUT
#define LAST_GOOD  F_CAKE
/* 나쁜 것은 쓴 것, 짠 것, 못 먹는 것 가운데 갈래를 먼저 고르고(같은 확률) 그 안에서 고른다 */
static const int BAD_RANGE[3][2] = { { F_COFFEE, F_GINSENG }, { F_SALTSHAKER, F_STEAK }, { F_CHAIR, F_COIN } };

typedef struct {
    const char *name;
    const char *sprite;
    float   sugar, bitter, salt;
    int     good;
    color_t layer;                     /* 탑에 쌓였을 때의 색 */
} food_kind_t;

/* 쓴 것과 짠 것은 "누가 봐도 그 맛"인 것만 둔다. 단맛은 섞지 않는다(단짠만 예외). */
static const food_kind_t KIND[F_COUNT] = {
    [F_DONUT]       = { "도넛",       "donut",       1.0f, 0.0f, 0.0f, 1, C_PINK   },
    [F_COOKIE]      = { "쿠키",       "cookie",      0.8f, 0.0f, 0.0f, 1, C_ORANGE },
    [F_ICECREAM]    = { "아이스크림", "icecream",    0.9f, 0.0f, 0.0f, 1, C_YELLOW },
    [F_MELON]       = { "수박",       "melon",       0.7f, 0.0f, 0.0f, 1, C_RED    },
    [F_CANDY]       = { "사탕",       "candy",       1.0f, 0.0f, 0.0f, 1, C_PURPLE },
    [F_PUDDING]     = { "푸딩",       "pudding",     1.0f, 0.0f, 0.0f, 1, C_YELLOW },
    [F_CAKE]        = { "케이크",     "cake",        1.0f, 0.0f, 0.0f, 1, C_PINK   },
    [F_COFFEE]      = { "커피",       "coffee",      0.0f, 1.0f, 0.0f, 0, C_BROWN  },
    [F_PILL]        = { "쓴약",       "pill",        0.0f, 1.0f, 0.0f, 0, C_WHITE  },
    [F_BITTERMELON] = { "여주",       "bittermelon", 0.0f, 0.9f, 0.0f, 0, C_GREEN  },
    [F_BROCCOLI]    = { "브로콜리",   "broccoli",    0.0f, 0.7f, 0.0f, 0, C_GREEN  },
    [F_GINSENG]     = { "홍삼",       "ginseng",     0.0f, 0.9f, 0.0f, 0, C_BROWN  },
    [F_SALTSHAKER]  = { "소금",       "saltshaker",  0.0f, 0.0f, 1.0f, 0, C_WHITE  },
    [F_SOYSAUCE]    = { "간장",       "soysauce",    0.0f, 0.0f, 0.9f, 0, C_BROWN  },
    [F_ANCHOVY]     = { "멸치",       "anchovy",     0.0f, 0.0f, 0.8f, 0, C_GRAY3  },
    [F_CHEESE]      = { "치즈",       "cheese",      0.0f, 0.0f, 0.7f, 0, C_YELLOW },
    [F_CANNEDHAM]   = { "통조림 햄",  "cannedham",   0.0f, 0.0f, 0.9f, 0, C_PINK   },
    [F_STEAK]       = { "스테이크",   "steak",       0.0f, 0.0f, 0.7f, 0, C_RED    },
    [F_CHAIR]       = { "의자",       "chair",       0.0f, 0.0f, 0.0f, 0, C_BROWN  },   /* 맛이 없다. 먹기 뉴런이 켜질 까닭이 없다 */
    [F_ROCK]        = { "돌",         "rock",        0.0f, 0.0f, 0.0f, 0, C_GRAY2  },
    [F_DUCK]        = { "고무 오리",  "duck",        0.0f, 0.0f, 0.0f, 0, C_YELLOW },
    [F_DICE]        = { "주사위",     "dice",        0.0f, 0.0f, 0.0f, 0, C_WHITE  },
    [F_BULB]        = { "전구",       "bulb",        0.0f, 0.0f, 0.0f, 0, C_YELLOW },
    [F_CAMPFIRE]    = { "모닥불",     "campfire",    0.0f, 0.0f, 0.0f, 0, C_ORANGE },
    [F_CHEST]       = { "보물상자",   "chest",       0.0f, 0.0f, 0.0f, 0, C_BROWN  },
    [F_BONE]        = { "뼈다귀",     "bone",        0.0f, 0.0f, 0.0f, 0, C_WHITE  },
    [F_COIN]        = { "동전",       "coin",        0.0f, 0.0f, 0.0f, 0, C_YELLOW },
    [F_CARAMEL]     = { "단짠",       "caramel",     1.0f, 0.0f, 0.8f, 0, C_ORANGE },   /* 함정: 사탕처럼 생겼고 단맛이 세다 */
};
static sprite_id_t spr_food[F_COUNT];

/* 아래 줄에 세는 맛의 갈래: 단맛, 쓴맛, 짠맛, 못 먹는 것(맛이 없는 물건) */
enum { CAT_SWEET, CAT_BITTER, CAT_SALTY, CAT_JUNK, CAT_COUNT };
static const char   *CAT_LABEL[CAT_COUNT] = { "단", "쓴", "짠", NULL };   /* 못 먹는 것은 쓰레기통 그림 */
static const color_t CAT_COLOR[CAT_COUNT] = { C_PINK, C_PURPLE, C_CYAN, C_GRAY3 };

static int category(int kind)
{
    const food_kind_t *k = &KIND[kind];
    if (k->good) return CAT_SWEET;
    if (k->sugar == 0 && k->bitter == 0 && k->salt == 0) return CAT_JUNK;
    return k->bitter >= k->salt ? CAT_BITTER : CAT_SALTY;
}

/* 판 전체에서 같은 음식. 모두에게 같다. */
typedef struct {
    int   kind;
    int   lane;                        /* 0, 1, 2 */
    float y;                           /* 음식의 아래쪽 */
    int   alive;
} food_t;

enum { D_NONE = 0, D_EATEN, D_PASSED };

/* 한 명 몫의 상태. 초파리도 같은 모양을 쓴다. */
typedef struct {
    unsigned char dec[MAX_FOODS];      /* 음식마다 먹었는지, 보냈는지 */
    unsigned char tasted[MAX_FOODS];   /* 초파리: 다리로 맛을 봤는지 */
    unsigned char dodged[MAX_FOODS];   /* 초파리: 다가오는 물건을 보고 피했는지(그 물건 줄로는 다시 안 간다) */
    unsigned char came[MAX_FOODS];     /* 나쁜 음식이 내 머리 쪽으로 왔었는지(피하면 점수를 준다) */
    unsigned char hit[MAX_FOODS];      /* 먹지 않은 음식이 몸에 닿았었는지(지나간 뒤 머리에 맞고 튕기게 그린다) */
    int   spit_until;                  /* 초파리: 이 틱까지 "퉤!"(맛보고 거부함) */
    unsigned char layer[MAX_LAYERS];   /* 탑에 쌓인 음식 종류 */
    int   n_layers;
    int   lane;                        /* 가려는 줄 */
    float x;                           /* 지금 위치(줄 사이를 달려가는 중일 수 있다) */
    int   face_left;
    int   last_move;
    int   hearts;
    int   yuck_until;                  /* 이 틱까지 웩(못 먹음) */
    int   chew_until;                  /* 이 틱까지 씹는 모습 */
    int   combo_until;                 /* 이 틱까지 콤보 표시 */
    int   combo;
    int   eaten[CAT_COUNT];            /* 갈래마다 먹은 개수 */
    int   last_cat, last_until;        /* 방금 먹은 갈래를 이 틱까지 밝게 */
    int   last_kind;                   /* 마지막에 먹은 음식 종류(웩의 이유를 띄운다) */
    int   pop_pts, pop_until, pop_side;   /* 이 틱까지 머리 옆(pop_side: -1 왼쪽, +1 오른쪽)에 "+점수"를 띄운다 */
    int   solo_until;                  /* 사람: 이 틱까지 "이제 혼자서!"(정답 표시가 끝남). 0이면 아직 안 띄움 */
    float score;
} side_t;

static side_t pl[STAGE_MAX_PLAYERS];
static side_t fly;
static food_t foods[MAX_FOODS];
static int    n_foods, next_spawn, n_players, tick_no, total_ticks;

static int    kind_seq[MAX_FOODS], lane_seq[MAX_FOODS];   /* 씨앗에서 미리 만든 음식 순서와 줄 */
static float  fall_speed, eat_zone, touch_w, score_good, score_bad, score_skip_bad, feed_threshold, run_speed, revive_penalty;
static float  loom_px, escape_threshold, near_px;
static int    spit_ticks, gap_start, gap_end, yuck_ticks, max_hearts, crumble_layers, tower_max, move_gap, fly_notice_y;
static int    hint_foods, solo_ticks;
static sprite_id_t spr_person, spr_trash;

#define POP_TICKS   10                 /* "+점수" 글자가 떠 있는 틱 수 */
#define TASTE_HOLD  8                  /* 맛보기가 끝난 뒤에도 뇌 막대를 남겨 두는 틱 수(넘었는지 보이게) */
#define REACT_TICKS 6                  /* 반응 표시("!", "?")가 떠 있는 틱 수 */

/* 초파리 칸의 뇌 표시. fly_think(stage_tick 안)에서만 적고, 그리기는 읽기만 한다. */
static float  fly_loom_l, fly_loom_r;  /* 이번 틱에 준 다가옴 자극(왼쪽, 오른쪽) */
static float  fly_taste, fly_feed;     /* 맛을 보는 동안 준 맛 자극(가장 센 것)과 그때의 먹기 반응 */
static int    fly_taste_until;         /* 이 틱까지 맛 막대를 그린다 */
static int    fly_react_until, fly_react_ok;   /* 이 틱까지 "!"(반응해서 움직임) 또는 "?"(반응했지만 막힘) */

static const stage_info_t info = {
    .title    = "음식 골라 먹기",
    .rule     = "+ [반짝이는 단 것]만 먹기\n- [쓴 것, 짠 것, 물건] 피하기\n! 피해도 점수",   /* 통신 규격상 95바이트까지 */
    .controls = "A D",
    .verb     = "골라 먹어!",
};

const stage_info_t *stage_info(void) { return &info; }

static int lane_x(int lane) { return PANE_W / 2 + (lane - 1) * LANE_W; }
static phantom_t phantom;        /* 헛것 다가옴: 무작위한 때에 한쪽에서 무언가 다가오는 것으로 느낀다 */

void stage_start(const stage_ctx_t *ctx)
{
    n_players   = ctx->n_players;
    total_ticks = ctx->n_ticks;

    fall_speed     = cfg_get("fall_speed", 1.6f);
    gap_start      = (int)cfg_get("gap_start_ticks", 30.0f);
    gap_end        = (int)cfg_get("gap_end_ticks", 22.0f);
    next_spawn     = (int)cfg_get("first_food_ticks", 10.0f);
    eat_zone       = cfg_get("eat_zone", 10.0f);
    touch_w        = cfg_get("touch_w", 10.0f);
    score_good     = cfg_get("score_good", 8.0f);
    score_bad      = cfg_get("score_bad", 10.0f);
    score_skip_bad = cfg_get("score_skip_bad", 4.0f);
    yuck_ticks     = (int)cfg_get("yuck_ticks", 16.0f);
    spit_ticks     = (int)cfg_get("fly_spit_ticks", 20.0f);
    max_hearts     = (int)cfg_get("hearts", 3.0f);
    revive_penalty = cfg_get("revive_penalty", 5.0f);
    if (!(revive_penalty >= 0.0f)) revive_penalty = 0.0f;          /* 부활로 점수가 오르지 않게 */
    crumble_layers = (int)cfg_get("crumble_layers", 2.0f);
    tower_max      = (int)cfg_get("tower_max_layers", 4.0f);
    run_speed      = cfg_get("run_speed", 5.0f);
    move_gap       = (int)cfg_get("move_gap_ticks", 3.0f);
    fly_notice_y   = (int)cfg_get("fly_notice_y", 40.0f);
    feed_threshold = cfg_get("feed_threshold", 0.5f);
    loom_px        = cfg_get("fly_loom_px", 24.0f);
    escape_threshold = cfg_get("escape_threshold", 0.5f);
    /* 헛것 다가옴(stages/phantom.h). phantom_rate(초당 번 수)나 phantom_gain(세기)이 0이면 없다 */
    phantom_init(&phantom, cfg_get("phantom_rate", 0.0f), cfg_get("phantom_gain", 0.0f),
                 (int)cfg_get("phantom_ticks", 8.0f), ctx->seed);
    near_px          = cfg_get("dodge_near_px", 16.0f);
    hint_foods       = (int)cfg_get("hint_foods", 5.0f);
    solo_ticks       = (int)cfg_get("hint_solo_ticks", 30.0f);
    float bad_ratio  = cfg_get("bad_ratio", 0.45f);
    float trap_ratio = cfg_get("trap_ratio", 0.35f);
    int   max_traps  = (int)cfg_get("max_traps", 2.0f);

    /* 문제는 씨앗에서만 만든다. 같은 종류가 세 번 연달아 나오지 않게 한다. */
    stage_rng_t rng;
    stage_rng_seed(&rng, ctx->seed);
    int n_traps = 0;
    for (int i = 0; i < MAX_FOODS; i++) {
        int k;
        do {
            if (stage_rng_float(&rng) >= bad_ratio) {
                k = stage_rng_range(&rng, FIRST_GOOD, LAST_GOOD);
            } else if (stage_rng_float(&rng) < trap_ratio && n_traps < max_traps) {
                k = F_CARAMEL;
            } else {
                const int *r = BAD_RANGE[stage_rng_range(&rng, 0, 2)];
                k = stage_rng_range(&rng, r[0], r[1]);
            }
        } while (i >= 2 && kind_seq[i - 1] == k && kind_seq[i - 2] == k);
        kind_seq[i] = k;
        if (k == F_CARAMEL) n_traps++;
        lane_seq[i] = stage_rng_range(&rng, 0, N_LANES - 1);
    }

    spr_person = ui_sprite_load("person");
    spr_trash  = ui_sprite_load("trash");
    for (int k = 0; k < F_COUNT; k++) spr_food[k] = ui_sprite_load(KIND[k].sprite);
    for (int p = 0; p < STAGE_MAX_PLAYERS; p++)
        pl[p] = (side_t){ .hearts = max_hearts, .lane = 1, .x = lane_x(1), .last_move = -100 };
    fly = (side_t){ .hearts = max_hearts, .lane = 1, .x = lane_x(1), .last_move = -100 };
}

static int is_out(const side_t *s) { return s->hearts <= 0; }

/* 땅은 모두 같은 높이고 탑은 위로 자란다. 화면에 보이는 탑은 tower_max층까지다(층 수는 계속 센다). */
static int shown_layers(const side_t *s) { return s->n_layers < tower_max ? s->n_layers : tower_max; }
static int feet_y(const side_t *s)       { return GROUND_Y - shown_layers(s) * LAYER_H; }
static int head_y(const side_t *s)       { return feet_y(s) - BODY_H; }
static int running(const side_t *s)      { float d = s->x - lane_x(s->lane); return d > 0.5f || d < -0.5f; }

/* 음식이 몸에 닿았나: 가로로 touch_w 안이고, 음식의 아래쪽이 머리 근처다. 달리는 중에도 닿는다. */
static int in_mouth(const side_t *s, const food_t *f)
{
    float dx = lane_x(f->lane) - s->x;
    int h = head_y(s);
    return f->alive && dx < touch_w && dx > -touch_w && f->y >= h - eat_zone && f->y <= h + 4;
}

/* 몸에 닿아 있고 아직 정하지 않은 음식. 없으면 -1 */
static int food_at_mouth(const side_t *s)
{
    for (int i = 0; i < n_foods; i++)
        if (s->dec[i] == D_NONE && in_mouth(s, &foods[i])) return i;
    return -1;
}

static void eat(side_t *s, int i, int pane)
{
    int k = foods[i].kind;
    s->dec[i] = D_EATEN;
    s->chew_until = tick_no + 6;
    s->eaten[category(k)]++;
    s->last_cat = category(k);
    s->last_until = tick_no + 10;
    s->last_kind = k;
    if (KIND[k].good) {
        s->combo++;
        float gain = score_good + (s->combo >= 3 ? score_good * 0.5f : 0.0f);  /* 3연속부터 보너스 */
        s->score += gain;
        s->pop_pts = (int)(gain + 0.5f);
        s->pop_until = tick_no + POP_TICKS;
        s->pop_side = +1;
        if (s->n_layers < MAX_LAYERS) s->layer[s->n_layers++] = (unsigned char)k;  /* 탑이 한 층 오른다 */
        if (s->combo >= 3) {
            s->combo_until = tick_no + 12;
            fx_shockwave(pane, (int)s->x, head_y(s) - 6);
        }
        fx_trail(pane, (int)s->x, feet_y(s));
    } else {
        s->combo = 0;
        s->hearts--;
        s->score -= score_bad;
        if (s->score < 0) s->score = 0;
        s->n_layers -= crumble_layers;                                   /* 탑이 무너진다 */
        if (s->n_layers < 0) s->n_layers = 0;
        s->yuck_until = tick_no + yuck_ticks;
        fx_shake(pane, 2, 200);
        fx_flash(pane, C_BAD, 80);
    }
}

/* 한 줄 옮긴다. 걸음 사이에 최소 간격을 둔다. 웩이나 퉤 하는 동안은 못 움직인다. */
static void step(side_t *s, int dir)
{
    if (is_out(s) || tick_no - s->last_move < move_gap) return;
    if (tick_no < s->yuck_until || tick_no < s->spit_until) return;
    int to = s->lane + dir;
    if (to < 0 || to >= N_LANES) return;
    s->lane = to;
    s->face_left = dir < 0;
    s->last_move = tick_no;
}

/* 탈락한 사람이 R을 눌렀다: 그 자리에서 하트 1개로 되살아나고 점수를 revive_penalty만큼 잃는다.
 * 탈락한 동안 머리를 지나간 음식은 settle에서 이미 D_PASSED로 정리됐고 점수도 주지 않았다(그대로 둔다).
 * 웩 하는 틱 수를 다시 걸어, 지금 머리에 닿아 있거나 곧 닿을 음식은 먹지 않고 머리에 맞고 지나가게 한다.
 * 탈락하지 않았으면 아무것도 하지 않는다. */
static void revive(side_t *s, int pane)
{
    if (!is_out(s)) return;
    s->hearts = 1;
    s->score -= revive_penalty;
    if (s->score < 0) s->score = 0;
    s->yuck_until = tick_no + yuck_ticks;
    fx_flash(pane, C_GOOD, 80);
}

void stage_input(int player, int key, double t)
{
    (void)t;
    side_t *s = &pl[player];
    if (key == SK_REVIVE) revive(s, player);
    if (key == SK_LEFT)  step(s, -1);
    if (key == SK_RIGHT) step(s, +1);
}

/* 사람: 몸에 닿은 것은 저절로 먹는다. 웩 하는 동안에는 닿아도 그냥 떨어진다. */
static void catch_food(side_t *s, int pane)
{
    if (is_out(s) || tick_no < s->yuck_until) return;
    int i = food_at_mouth(s);
    if (i >= 0) eat(s, i, pane);
}

/* 머리에 맞고 지나간 음식이 튕겨 나가는 쪽(-1 왼쪽, +1 오른쪽). 가장자리 줄에서는 칸 밖으로 나간다 */
static int bounce_dir(int i)
{
    if (foods[i].lane == 0) return -1;
    if (foods[i].lane == N_LANES - 1) return +1;
    return i % 2 ? +1 : -1;
}

/* 나쁜 음식이 내 머리 쪽으로 오고 있나: 가로로 몸에 닿는 거리 안이고, 닿기 전 near_px 안이다.
 * 이렇게 한 번이라도 다가왔던 것을 먹지 않고 보내야 "잘 피함" 점수를 준다.
 * 이미 머리를 지나는 중인 것에 뛰어든 것은 치지 않는다.
 * 먹지 않았는데 몸에 닿아 있는 것(웩, 탈락, 초파리의 맛보기)은 머리에 맞은 것으로 적는다.
 * 이것은 피한 것이 아니므로 다가왔던 것도 지운다(초파리가 맛을 보고 거부한 것은 settle에서 따로 센다). */
static void watch(side_t *s, int i)
{
    const food_t *f = &foods[i];
    if (s->dec[i] != D_NONE) return;
    if (in_mouth(s, f)) { s->hit[i] = 1; s->came[i] = 0; return; }
    if (KIND[f->kind].good) return;
    float dx = lane_x(f->lane) - s->x, top = head_y(s) - eat_zone;
    if (dx < touch_w && dx > -touch_w && f->y >= top - near_px && f->y < top) s->came[i] = 1;
}

/* 머리를 지나간 음식을 정리한다. 내 쪽으로 오던 나쁜 음식을 피했으면 조금 준다. */
static void settle(side_t *s, int i)
{
    if (s->dec[i] != D_NONE || foods[i].y <= head_y(s) + 4) return;
    s->dec[i] = D_PASSED;
    if (s->tasted[i]) {                                /* 초파리가 맛을 보고 거부했다: 뱉느라 잠깐 멈춘다 */
        s->spit_until = tick_no + spit_ticks;
        fx_trail(PANE_FLY, (int)s->x, head_y(s));
    }
    if (is_out(s)) return;
    if (KIND[foods[i].kind].good) s->combo = 0;
    else if (s->came[i] || s->tasted[i]) {             /* 초파리가 맛을 보고 거부한 것도 피한 것이다 */
        s->score += score_skip_bad;
        s->pop_pts = (int)(score_skip_bad + 0.5f);
        s->pop_until = tick_no + POP_TICKS;
        s->pop_side = -bounce_dir(i);                  /* 머리에서 튕겨 나가는 음식과 반대쪽에 띄운다 */
    }
}

/* 달려가는 중이면 목표 줄 쪽으로 다가간다 */
static void run(side_t *s, int pane)
{
    float tx = lane_x(s->lane), d = tx - s->x;
    if (d > run_speed)       s->x += run_speed;
    else if (d < -run_speed) s->x -= run_speed;
    else                     s->x = tx;
    if (running(s)) fx_trail(pane, (int)s->x, feet_y(s) - 2);
}

/* 머리 위로 떨어지는 물건(맛이 없는 것). 가까울수록 크게 보인다: 0~1. 없으면 -1 */
static int looming_object(const side_t *s, float *closeness)
{
    int h = head_y(s);
    for (int i = 0; i < n_foods; i++) {
        const food_t *f = &foods[i];
        if (!f->alive || s->dec[i] != D_NONE || category(f->kind) != CAT_JUNK) continue;
        float dx = lane_x(f->lane) - s->x;
        if (dx >= touch_w + 4 || dx <= -touch_w - 4) continue;
        float above = (float)(h - eat_zone) - f->y;            /* 닿기까지 남은 높이 */
        if (above > loom_px || above < -eat_zone) continue;
        float c = 1.0f - above / loom_px;
        *closeness = c > 1.0f ? 1.0f : c;
        return i;
    }
    return -1;
}

/* 뇌의 반응이 기준을 넘었다. ok면 그대로 움직였고("!"), 아니면 막혀서 못 했다("?").
 * "?"는 떠 있는 "!"를 덮지 않는다. 그리기는 tick_no가 하나 오른 뒤이므로 +1 한다. */
static void fly_react(int ok)
{
    if (!ok && fly_react_ok && tick_no + 1 < fly_react_until) return;
    fly_react_ok = ok;
    fly_react_until = tick_no + 1 + REACT_TICKS;
}

/* 초파리: 다음 음식의 줄로 날아가고(규칙), 머리 위 음식의 맛을 느껴 뇌가 먹자고 하면 먹는다.
 * 맛이 없는 물건은 다가오는 그림자(looming)로 뇌에 준다. 도망 뉴런이 켜지면 옆 줄로 피하고,
 * 못 피하면 머리에 맞아 하트를 잃는다. */
static void fly_think(void)
{
    fly_loom_l = fly_loom_r = 0.0f;
    if (is_out(&fly)) return;

    float close = 0.0f;
    int obj = looming_object(&fly, &close);
    /* 헛것 다가옴: 진짜로 다가오는 물건이 없는 틱에만, 진짜 것과 같은 다가옴 자극으로 넣고 그 자극에 대한 뇌의 반응(도망,
     * 방향)대로 옆 줄로 옮긴다. 가장자리 줄에서는 진짜 것처럼 열린 쪽으로 돌도록 준다 */
    int pside = 0;
    int busy = obj >= 0;                                        /* 음식을 먹으러 가는 중에는 쉰다(헛것에 비켜 음식을 놓치지 않게) */
    for (int i = 0; i < n_foods && !busy; i++)
        busy = foods[i].alive && fly.dec[i] == D_NONE && !fly.dodged[i] && foods[i].y >= fly_notice_y;
    float plv = phantom_step(&phantom, busy, &pside);
    if (obj < 0 && plv > 0.0f) {
        int from_left = fly.lane == 0 ? 1 : (fly.lane == N_LANES - 1 ? 0 : pside < 0);
        brain_stimulate(from_left ? BR_LOOM_L : BR_LOOM_R, plv);
        if (from_left) fly_loom_l = plv;
        else           fly_loom_r = plv;
        if (brain_rate(BR_ESCAPE) >= escape_threshold) {
            int dir = brain_rate(BR_TURN_R) >= brain_rate(BR_TURN_L) ? +1 : -1;
            if (fly.lane + dir < 0 || fly.lane + dir >= N_LANES) dir = -dir;
            int before = fly.lane;
            step(&fly, dir);
            if (fly.lane != before) fly_react(1);
        }
    }
    if (obj >= 0) {
        /* 가장자리 줄에서는 열린 쪽으로 돌도록 반대편에서 다가오는 것으로 준다(L을 주면 오른쪽으로 돈다) */
        int from_left = fly.lane == 0 ? 1 : (fly.lane == N_LANES - 1 ? 0 : (obj % 2));
        brain_stimulate(from_left ? BR_LOOM_L : BR_LOOM_R, close);
        if (from_left) fly_loom_l = close;
        else           fly_loom_r = close;
        if (brain_rate(BR_ESCAPE) >= escape_threshold) {
            int dir = brain_rate(BR_TURN_R) >= brain_rate(BR_TURN_L) ? +1 : -1;
            if (fly.lane + dir < 0 || fly.lane + dir >= N_LANES) dir = -dir;
            int before = fly.lane;
            step(&fly, dir);
            if (fly.lane != before)      { fly.dodged[obj] = 1; fly_react(1); }
            else if (!fly.dodged[obj])   fly_react(0);            /* 걸음 간격이나 웩, 퉤에 막혔다 */
        }
    }

    for (int i = 0; i < n_foods; i++) {                         /* 아직 머리를 지나지 않은 첫 음식 */
        if (!foods[i].alive || fly.dec[i] != D_NONE || fly.dodged[i]) continue;
        /* 음식이 fly_notice_y보다 내려와야 알아차린다(사람이 이길 틈을 두는 난이도 숫자) */
        if (foods[i].y >= fly_notice_y && foods[i].lane != fly.lane)
            step(&fly, foods[i].lane > fly.lane ? +1 : -1);
        break;
    }

    int i = food_at_mouth(&fly);
    if (i < 0) return;
    if (category(foods[i].kind) == CAT_JUNK) {                  /* 못 피한 물건에 맞았다 */
        if (tick_no >= fly.yuck_until) eat(&fly, i, PANE_FLY);
        return;
    }
    const food_kind_t *k = &KIND[foods[i].kind];
    fly.tasted[i] = 1;
    /* 맛은 음식이 머리 위에 머무는 동안 매 틱 준다. 진짜 뇌는 반응이 2~3틱 늦다. */
    if (k->sugar  > 0) brain_stimulate(BR_SUGAR,  k->sugar);
    if (k->bitter > 0) brain_stimulate(BR_BITTER, k->bitter);
    if (k->salt   > 0) brain_stimulate(BR_SALT,   k->salt);

    /* 그리기용으로 이번 틱의 맛 자극과 먹기 반응을 적어 둔다(뇌 값은 읽기만 한다) */
    fly_taste = k->sugar > k->bitter ? k->sugar : k->bitter;
    if (k->salt > fly_taste) fly_taste = k->salt;
    fly_feed = brain_rate(BR_FEED);
    fly_taste_until = tick_no + 1 + TASTE_HOLD;

    if (fly_feed >= feed_threshold) {
        if (tick_no >= fly.yuck_until) { eat(&fly, i, PANE_FLY); fly_react(1); }
        else                            fly_react(0);           /* 먹고 싶지만 웩 하는 중이라 못 먹는다 */
    }
}

void stage_tick(double dt)
{
    (void)dt;
    /* 새 음식. 갈수록 자주 떨어진다 */
    if (tick_no >= next_spawn && n_foods < MAX_FOODS) {
        foods[n_foods] = (food_t){ .kind = kind_seq[n_foods], .lane = lane_seq[n_foods],
                                   .y = SPAWN_Y, .alive = 1 };
        n_foods++;
        float p = total_ticks > 0 ? (float)tick_no / total_ticks : 0.0f;
        next_spawn = tick_no + gap_start + (int)((gap_end - gap_start) * p);
    }

    fly_think();
    run(&fly, PANE_FLY);
    for (int p = 0; p < n_players; p++) { run(&pl[p], p); catch_food(&pl[p], p); }

    /* 내 쪽으로 오는 나쁜 음식을 적고, 음식을 떨어뜨리고, 머리를 지나간 음식을 모두에게 정리한다 */
    for (int i = 0; i < n_foods; i++) {
        if (!foods[i].alive) continue;
        watch(&fly, i);
        for (int p = 0; p < n_players; p++) watch(&pl[p], i);
        foods[i].y += fall_speed;
        settle(&fly, i);
        for (int p = 0; p < n_players; p++) settle(&pl[p], i);
        if (foods[i].y > PANE_H + 12) foods[i].alive = 0;
    }

    /* 정답 표시가 붙은 마지막 음식이 내 머리를 지나면 "이제 혼자서!"를 잠깐 띄운다.
     * 그리기는 tick_no가 하나 오른 뒤이므로 +1 한다. */
    if (hint_foods > 0 && hint_foods <= n_foods)
        for (int p = 0; p < n_players; p++)
            if (pl[p].solo_until == 0 && pl[p].dec[hint_foods - 1] != D_NONE)
                pl[p].solo_until = tick_no + 1 + solo_ticks;
    tick_no++;
}

/* ---- 그리기 ---- */

/* 단 음식의 표시: 그림 둘레를 도는 분홍 점선 고리와 반짝이는 별 둘. 음식이 28가지라 그림만으로는 떨어지는 동안
 * 알아보기 어려워서, 먹어도 되는 7가지에만 같은 표시를 붙여 "반짝이면 먹는다"로 한눈에 고르게 한다.
 * 그리는 것만 바뀐다(초파리는 여전히 다리로 맛을 보고 정한다). 그림 바로 뒤에 그린다 */
#define GLOW_DOTS 20
static void draw_glow_ring(canvas_t *c, int cx, int cy)
{
    for (int k = 0; k < GLOW_DOTS; k++) {
        if ((k + tick_no / 2) % 3 == 0) continue;            /* 빈 점이 돌아서 고리가 도는 것처럼 보인다 */
        float a = 6.2831853f * (float)k / GLOW_DOTS;
        ui_px(c, cx + (int)lroundf(cosf(a) * 11.0f), cy + (int)lroundf(sinf(a) * 8.0f), C_PINK);
    }
}

static void draw_sparkles(canvas_t *c, int cx, int cy)
{
    for (int s = 0; s < 2; s++) {
        float a = (float)tick_no * 0.12f + 3.14159f * (float)s;
        int sx = cx + (int)lroundf(cosf(a) * 10.0f), sy = cy + (int)lroundf(sinf(a) * 7.0f);
        int big = ((tick_no / 3) + s) % 2;                   /* 번갈아 커졌다 작아진다 */
        ui_px(c, sx, sy, C_WHITE);
        ui_px(c, sx - 1, sy, C_YELLOW); ui_px(c, sx + 1, sy, C_YELLOW);
        ui_px(c, sx, sy - 1, C_YELLOW); ui_px(c, sx, sy + 1, C_YELLOW);
        if (big) { ui_px(c, sx - 2, sy, C_PINK); ui_px(c, sx + 2, sy, C_PINK); ui_px(c, sx, sy - 2, C_PINK); ui_px(c, sx, sy + 2, C_PINK); }
    }
}

static void draw_food(canvas_t *c, int kind, int x, int y)   /* (x, y): 그림의 아래 가운데 */
{
    sprite_id_t id = spr_food[kind];
    int cy = y - 5;                                          /* 음식 그림은 16x16의 아래쪽 10줄에 있다 */
    if (KIND[kind].good) draw_glow_ring(c, x, cy);
    ui_sprite(c, id, x - ui_sprite_w(id) / 2, y - ui_sprite_h(id), 0);
    if (KIND[kind].good) draw_sparkles(c, x, cy);
    if (kind == F_CARAMEL) {                                 /* 단짠: 사탕처럼 생겼지만 짠맛 색(하늘색)의 소금 알갱이가 박혀 있다 */
        ui_px(c, x - 2, y - 8, C_CYAN); ui_px(c, x + 1, y - 6, C_CYAN);
        ui_px(c, x - 1, y - 4, C_CYAN); ui_px(c, x + 2, y - 9, C_CYAN);
    }
}

/* 배경과 바닥. 예제(돌 피하기)와 같은 어두운 톤 */
static void draw_backdrop(canvas_t *c)
{
    ui_clear(c, C_BG);
    ui_rect(c, 0, GROUND_Y, PANE_W, 2, C_GRAY2);
}

/* 발밑의 탑. 땅에서 위로 쌓이고, 맨 위층이 발에 닿는다. 사람이 달리면 탑도 같이 미끄러진다. */
static void draw_tower(canvas_t *c, const side_t *s)
{
    int x = (int)s->x;
    for (int l = s->n_layers - 1, y = feet_y(s); l >= 0 && y < GROUND_Y; l--, y += LAYER_H) {
        int w = 16 - ((s->n_layers - 1 - l) % 2) * 2;          /* 층마다 폭을 살짝 달리 */
        ui_rect(c, x - w / 2, y, w, LAYER_H - 1, KIND[s->layer[l]].layer);
        ui_rect(c, x - w / 2, y + LAYER_H - 1, w, 1, C_BLACK);
    }
}

static void draw_heart(canvas_t *c, int x, int y, color_t col)   /* 7x6 픽셀 하트 */
{
    ui_rect(c, x + 1, y, 2, 1, col);
    ui_rect(c, x + 4, y, 2, 1, col);
    ui_rect(c, x, y + 1, 7, 2, col);
    ui_rect(c, x + 1, y + 3, 5, 1, col);
    ui_rect(c, x + 2, y + 4, 3, 1, col);
    ui_px(c, x + 3, y + 5, col);
}

/* 블라인드 막판: 판의 마지막 5초(100틱)에는 초파리 칸의 점수, 먹은 개수, "+점수"를 "?"로 쓴다. 진행 화면이 초파리의 점수를
 * 가리는 때와 같다(core/late.h의 blind_window). 연장전(200틱으로 다시 띄운다)은 가리지 않는다. 그리기만 바뀐다 */
static int fly_blind(int is_fly)
{
    return is_fly && total_ticks > 200 && total_ticks - tick_no < 100;
}

static void draw_hud(canvas_t *c, const side_t *s, int hide)
{
    char buf[32];
    ui_rect(c, 2, 2, 8, 8, C_YELLOW);                           /* 코인 */
    ui_rect(c, 4, 4, 4, 4, C_ORANGE);
    if (hide) snprintf(buf, sizeof buf, "???");
    else snprintf(buf, sizeof buf, "%d", (int)s->score);
    ui_text(c, 12, 2, buf, hide ? C_GRAY3 : C_TEXT);

    snprintf(buf, sizeof buf, "%d층", s->n_layers);
    ui_text(c, PANE_W / 2 - ui_text_w(buf) / 2, 0, buf, C_TEXT);

    for (int h = 0; h < max_hearts; h++)                        /* 하트 */
        draw_heart(c, PANE_W - 9 * (max_hearts - h) - 1, 3, h < s->hearts ? C_RED : C_GRAY1);
}

/* 칸 맨 아래: 갈래마다 먹은 개수. 사람과 초파리 칸에 똑같이 그린다 */
static void draw_tally(canvas_t *c, const side_t *s, int hide)
{
    char buf[16];
    int y = GROUND_Y + 5;
    for (int k = 0; k < CAT_COUNT; k++) {
        int x = 2 + k * 23;
        int lit = tick_no < s->last_until && s->last_cat == k;
        if (lit) ui_rect(c, x - 1, y - 1, 22, 14, C_GRAY1);
        if (CAT_LABEL[k]) ui_text(c, x, y, CAT_LABEL[k], CAT_COLOR[k]);
        else              ui_sprite(c, spr_trash, x + 1, y, 0);
        snprintf(buf, sizeof buf, "%d", s->eaten[k] > 9 ? 9 : s->eaten[k]);
        if (hide) snprintf(buf, sizeof buf, "?");
        ui_text(c, x + 14, y, buf, hide ? C_GRAY3 : (lit ? C_WHITE : C_TEXT));
    }
}

/* 나쁜 것을 먹었을 때 띄우는 이유. 단짠은 짠맛이지만 따로 알린다(단맛에 속았다) */
static const char *bad_reason(int kind)
{
    if (kind == F_CARAMEL) return "단짠!";
    switch (category(kind)) {
    case CAT_BITTER: return "쓴맛!";
    case CAT_SALTY:  return "짠맛!";
    default:         return "못 먹음!";
    }
}

/* 가운데를 x에 맞춘 글자의 왼쪽 끝. 칸 밖으로 나가지 않게 한다 */
static int msg_x(int x, const char *msg)
{
    int w = ui_text_w(msg), tx = x - w / 2;
    if (tx > PANE_W - 1 - w) tx = PANE_W - 1 - w;
    if (tx < 1) tx = 1;
    return tx;
}

static void draw_msg(canvas_t *c, int x, int y, const char *msg, color_t col)
{
    ui_text(c, msg_x(x, msg), y, msg, col);
}

/* 떨어지는 음식 그림의 아래 가운데. 몸 위로 떨어졌는데 못 먹은 것(웩, 탈락 중)은
 * 머리에 맞고 옆으로 튕겨 나간다 */
static void food_pos(const side_t *s, int i, int *x, int *y)
{
    *x = lane_x(foods[i].lane);
    *y = (int)foods[i].y;
    if (s->dec[i] == D_PASSED && s->hit[i]) {
        float d = foods[i].y - (head_y(s) + 4);
        *x += (int)(bounce_dir(i) * d * 3.0f);
        *y = head_y(s) + 4 - (int)(d * 0.4f);
    }
}

/* 콤보 글자의 가운데(cx)와 글자 줄의 위(cy). 다른 글은 가로 cx-22~cx+21, 세로 cy-3~cy+16을 비켜 간다(글자와 테는 그 안이다) */
static void combo_pos(const side_t *s, int *cx, int *cy)
{
    int x = (int)s->x, hy = head_y(s);
    *cy = hy - 30 < HUD_H + 4 ? HUD_H + 4 : hy - 30;
    *cx = x < 30 ? 30 : (x > PANE_W - 30 ? PANE_W - 30 : x);
}

/* 머리 위 글자: 웩의 이유, 또는 초파리가 맛보고 거부함. 없으면 NULL */
static const char *head_msg(const side_t *s, color_t *col)
{
    if (tick_no < s->yuck_until && !is_out(s)) { *col = C_BAD;   return bad_reason(s->last_kind); }
    if (tick_no < s->spit_until)               { *col = C_GRAY3; return "퉤!"; }
    return NULL;
}

/* 머리 옆 "+점수" 글자를 buf에 쓰고 왼쪽 위를 (tx, ty)에 준다. 떠 있지 않으면 0 */
static int pop_pos(const side_t *s, char *buf, size_t n, int *tx, int *ty)
{
    if (tick_no >= s->pop_until) return 0;
    snprintf(buf, n, "+%d", s->pop_pts);
    int x = (int)s->x, w = ui_text_w(buf), right = s->pop_side >= 0;
    if (right && x + 9 + w > PANE_W - 1) right = 0;               /* 칸 밖으로 나가면 반대쪽에 쓴다 */
    if (!right && x - 9 - w < 1)         right = 1;
    *tx = right ? x + 9 : x - 9 - w;
    *ty = head_y(s) - 2 - (POP_TICKS - (s->pop_until - tick_no)) / 2;
    return 1;
}

static int overlap(int ax, int ay, int aw, int ah, int bx, int by, int bw, int bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

/* 네모 (x, y, w, h)가 사람 그림이나 머리 근처 글자(콤보, 웩의 이유, 퉤, "+점수")와 겹치나 */
static int busy(const side_t *s, int x, int y, int w, int h)
{
    int cx, cy, tx, ty, pw = ui_sprite_w(spr_person), ph = ui_sprite_h(spr_person);
    char buf[8];
    color_t col;
    const char *m = head_msg(s, &col);
    if (overlap(x, y, w, h, (int)s->x - pw / 2, feet_y(s) - ph, pw, ph)) return 1;
    if (tick_no < s->combo_until) {
        combo_pos(s, &cx, &cy);
        if (overlap(x, y, w, h, cx - 22, cy - 3, 44, 20)) return 1;
    }
    if (m && overlap(x, y, w, h, msg_x((int)s->x, m), head_y(s) - 27, ui_text_w(m), UI_KFONT_H)) return 1;
    if (pop_pos(s, buf, sizeof buf, &tx, &ty) && overlap(x, y, w, h, tx, ty, ui_text_w(buf), UI_FONT_H)) return 1;
    return 0;
}

/* 처음 하는 사람을 위한 정답 표시(사람 칸에만 그린다. 초파리는 맛을 보고 스스로 정한다)
 *  - 처음 hint_foods개의 음식 오른쪽에 먹어도 되면 초록 O, 피해야 하면 빨간 X를 붙인다.
 *    먹거나 머리 높이를 지나기 전까지만 붙이고, 사람 그림이나 머리 근처 글자와 겹치는 틱에는 그리지 않는다.
 *  - 마지막 표시가 지나가면 칸 위쪽에 "이제 혼자서!"를 잠깐 띄운다. 음식이나 글자와 겹치면 감춘다. */
static void draw_hints(canvas_t *c, const side_t *s)
{
    if (is_out(s)) return;
    for (int i = 0; i < n_foods && i < hint_foods; i++) {
        if (!foods[i].alive || s->dec[i] != D_NONE) continue;
        int good = KIND[foods[i].kind].good;
        const char *mk = good ? "O" : "X";
        int mx = lane_x(foods[i].lane) + 10, my = (int)foods[i].y - 13;  /* 그림 오른쪽 끝에서 2픽셀 띄운다 */
        int bw = ui_text_w(mk) + 3, bh = UI_FONT_H + 2;                  /* 색 바탕에 흰 글자로 써서 멀리서도 보인다 */
        if (mx + bw > PANE_W) mx = PANE_W - bw;
        if (busy(s, mx, my, bw, bh)) continue;
        ui_rect(c, mx, my, bw, bh, good ? C_GOOD : C_BAD);
        ui_text(c, mx + 2, my + 1, mk, C_WHITE);
    }

    if (tick_no >= s->solo_until) return;
    const char *msg = "이제 혼자서!";
    int w = ui_text_w(msg), x = PANE_W / 2 - w / 2, y = HUD_H + 1;
    if (busy(s, x, y, w, UI_KFONT_H)) return;
    for (int i = 0; i < n_foods; i++) {
        if (!foods[i].alive || s->dec[i] == D_EATEN) continue;
        int fx, fy;
        sprite_id_t id = spr_food[foods[i].kind];
        food_pos(s, i, &fx, &fy);
        if (overlap(x, y, w, UI_KFONT_H, fx - ui_sprite_w(id) / 2, fy - ui_sprite_h(id), ui_sprite_w(id), ui_sprite_h(id)))
            return;
    }
    ui_text(c, x, y, msg, C_WARN);
}

/* 초파리 칸의 뇌 표시(stage_tick에서 적어 둔 값을 읽기만 한다)
 *  - 다가옴 자극: 그 쪽 옆에 세로 막대(높이 = 세기 x 12)
 *  - 맛을 보는 동안: 머리 위에 맛 자극 막대(위)와 먹기 반응 막대(아래). 흰 선이 먹는 기준이다
 *  - 반응해서 움직이면 "!", 반응했는데 막혀서 못 하면 "?" */
static void draw_brain(canvas_t *c, const side_t *s)
{
    int x = (int)s->x, hy = head_y(s);
    if (fly_loom_l > 0.0f) { int h = (int)(fly_loom_l * 12); if (h < 1) h = 1; ui_rect(c, x - 11, hy + 12 - h, 2, h, C_WARN); }
    if (fly_loom_r > 0.0f) { int h = (int)(fly_loom_r * 12); if (h < 1) h = 1; ui_rect(c, x + 10, hy + 12 - h, 2, h, C_WARN); }

    /* 맛 막대는 맛보는 음식보다 위에 둔다. 콤보 글자가 떠 있으면 그것을 가리지 않게 감춘다 */
    if (tick_no < fly_taste_until && tick_no >= s->combo_until) {
        int bx = x - 10 < 1 ? 1 : (x + 10 > PANE_W - 1 ? PANE_W - 21 : x - 10);
        ui_bar(c, bx, hy - 38, 20, fly_taste, C_WARN);
        ui_bar(c, bx, hy - 33, 20, fly_feed, fly_feed >= feed_threshold ? C_GOOD : C_GRAY3);
        ui_rect(c, bx + (int)(20 * feed_threshold + 0.5f), hy - 34, 1, 6, C_WHITE);
    }
    if (tick_no < fly_react_until)
        ui_text(c, x - ui_text_w("!") / 2, hy - 10, fly_react_ok ? "!" : "?", fly_react_ok ? C_WARN : C_GRAY3);
}

static void draw_side(canvas_t *c, const side_t *s, int is_fly)
{
    int hy = head_y(s), fy = feet_y(s), x = (int)s->x;
    draw_backdrop(c);
    draw_tower(c, s);

    /* 떨어지는 음식. 먹은 것은 안 보이고, 지나간 것은 옆으로 튕겨 나간다 */
    for (int i = 0; i < n_foods; i++) {
        if (!foods[i].alive || s->dec[i] == D_EATEN || foods[i].y > GROUND_Y) continue;
        int fx, y;
        food_pos(s, i, &fx, &y);
        draw_food(c, foods[i].kind, fx, y);
    }

    int yuck = tick_no < s->yuck_until;
    int chew = tick_no < s->chew_until;
    if (is_fly) {
        /* 초파리는 자기 탑 위에 떠서 난다(사람의 머리 높이) */
        sprite_id_t id = (yuck || is_out(s)) ? SPR_FLY_HIT
                       : (chew ? SPR_FLY_EAT : (running(s) ? SPR_FLY_JUMP : SPR_FLY_IDLE));
        int bob = (tick_no / 4) % 2;
        ui_sprite(c, id, x - ui_sprite_w(id) / 2, hy + bob, tick_no / 3);
        ui_rect(c, x - 4, fy - 2, 8, 1, C_GRAY1);              /* 그림자 */
        if (phantom.age >= 0 && phantom.age < 6)                /* 헛것 다가옴이 온 때: 그쪽에서 바람 줄 셋이 밀려온다 */
            for (int k = 0; k < 3; k++) {
                int len = 7 - 2 * (k % 2), y = hy + 2 + 5 * k;
                int gx = phantom.side < 0 ? x - 30 + 4 * phantom.age + 3 * (k % 2) : x + 23 - 4 * phantom.age - 3 * (k % 2);
                ui_rect(c, gx, y, len, 1, phantom.age < 4 ? C_WHITE : C_GRAY2);
            }
    } else {                                                    /* 사람 (ui/assets/person.spr, 모든 미니게임이 같이 쓴다) */
        int frame = (yuck || is_out(s)) ? 2 : (chew ? 1 : (running(s) ? 3 + (tick_no / 2) % 2 : 0));
        if (s->face_left) frame += 5;
        ui_sprite(c, spr_person, x - ui_sprite_w(spr_person) / 2, fy - ui_sprite_h(spr_person), frame);
    }

    if (tick_no < s->combo_until) {                             /* 콤보: 판 없이 검은 테와 아래 그림자를 두른 노란 글자 */
        int cx, cy, tx;
        combo_pos(s, &cx, &cy);
        tx = cx - ui_text_w("콤보!") / 2;
        for (int dy = -1; dy <= 2; dy++)
            for (int dx = -1; dx <= 1; dx++)
                if (dx || dy) ui_text(c, tx + dx, cy + 1 + dy, "콤보!", C_BLACK);
        ui_text(c, tx, cy + 1, "콤보!", C_YELLOW);
    }
    /* 머리 위: 웩의 이유, 또는 초파리가 맛보고 거부함. 머리에서 튕겨 나가는 음식보다 조금 위에 쓴다 */
    color_t mcol;
    const char *m = head_msg(s, &mcol);
    if (m) draw_msg(c, x, hy - 27, m, mcol);

    char buf[8];
    int tx, ty;
    int hide = fly_blind(is_fly);
    if (!hide && pop_pos(s, buf, sizeof buf, &tx, &ty))         /* 머리 옆에 "+점수"가 떠오른다 */
        ui_text(c, tx, ty, buf, C_YELLOW);
    if (is_fly) draw_brain(c, s);
    else        draw_hints(c, s);

    draw_tally(c, s, hide);
    draw_hud(c, s, hide);
    if (is_out(s)) {
        ui_rect(c, 10, 46, PANE_W - 20, 16, C_GRAY1);
        ui_text(c, PANE_W / 2 - ui_text_w("탈락") / 2, 48, "탈락", C_BAD);
    }
}

void stage_draw(int player, canvas_t *fly_canvas, canvas_t *me)
{
    draw_side(fly_canvas, &fly, 1);
    draw_side(me, &pl[player], 0);
}

/* 하트를 다 잃으면 R을 누를 때까지 탈락이다. 읽기만 한다 */
int stage_state(int player)
{
    if (player < 0 || player >= n_players) return STAGE_PLAYING;
    return is_out(&pl[player]) ? STAGE_DOWN : STAGE_PLAYING;
}

void stage_result(stage_result_t *out)
{
    for (int p = 0; p < n_players; p++)
        out->score[p] = pl[p].score;
    out->fly_score = fly.score;
}
