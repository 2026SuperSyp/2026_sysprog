/* 보스전 그리기. 화면은 위에서부터 상태 줄(초파리 체력, 남은 시간), 3D 화면, 내 상태 줄이다.
 *
 * 벽: 세로줄마다 광선의 방향을 정하고, 격자의 칸 경계를 하나씩 건너가며 처음 만나는 벽을 찾는다.
 *     벽까지의 거리는 눈에서 화면에 수직으로 잰다(비스듬히 재면 벽이 둥글게 휜다). 줄의 높이는 거리에 반비례한다.
 *     세로줄마다 그 거리를 적어 두고(zbuf), 뒤에 그리는 것들이 벽에 가려지는지 판단하는 데 쓴다.
 * 초파리와 참가자: 눈을 기준으로 한 좌표로 옮겨 화면의 가로 위치와 크기를 정하고, 먼 것부터 그린다.
 *
 * 그리는 면은 둘이다.
 *   3D(벽, 바닥, 초파리, 참가자)는 받은 화면의 픽셀 그대로 그린다. 화면이 클수록(배율이 높을수록) 촘촘하다.
 *   그 위에 얹는 것(상태 줄, 글자, 지도, 뇌 표시, 무기)은 "얹는 면"에 그린다. 얹는 면의 픽셀 하나는 화면의
 *   hud x hud 픽셀이다(배율 3 이상이면 2, 아니면 1). 글자는 늘 얹는 면의 픽셀로 그리므로, 화면이 커지면 글자와
 *   상태 줄이 화면에 비해 작아지고 3D 화면이 넓어진다.
 * 얹는 면의 크기는 240x134(배율 1)부터 720x402(배율 6)까지 달라진다. 그래서 자리는 모두 가장자리에서 재고,
 * 그림(지도, 뇌 표시, 무기)은 면이 넓으면 2배로 그린다(BIG). */
#include "boss/boss_view.h"
#include "brain.h"
#include "ui/ui_internal.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define BAR_TOP     14               /* 위 상태 줄의 높이(얹는 면의 픽셀) */
#define BAR_BOT     16               /* 아래 상태 줄의 높이 */
#define PLANE       0.66f            /* 시야의 넓이(약 66도) */
#define TWO_PI      6.2831853f
#define UNIT_PER_W  (104.0f / 240.0f)    /* 거리 1에 있는 벽의 높이 = 화면 너비 x 이 값. 배율 1에서 104픽셀이다 */
#define SHADE_STEP  1.6f             /* 이만큼 멀어질 때마다 한 단계 어두워진다(칸) */

static uint8_t wall[BOSS_MAP][BOSS_MAP];
static int     have_map;
static float   zbuf[SCREEN_W * PRESENT_MAX_SCALE];
/* 지금 그리는 면: 크기(CW x CH), 그 안의 3D 화면 자리(위쪽 끝 VY, 너비 VW, 높이 VH), 거리 1에 있는 벽의 높이(UNIT),
 * 그림을 몇 배로 그리는가(BIG). set_view로 바꾼다 */
static int     CW = SCREEN_W, CH = SCREEN_H, VY = BAR_TOP, VW = SCREEN_W, VH = SCREEN_H - BAR_TOP - BAR_BOT, BIG = 1;
static float   UNIT = SCREEN_W * UNIT_PER_W;
static float   EZ = BOSS_VIEW_EYE_H;             /* 눈의 높이(칸). 뛰어오르면 높아진다 */

/* w x h인 면에 그린다. bar는 상태 줄을 그 면의 픽셀로 몇 배로 치는가(3D를 그릴 때는 hud, 얹는 면에서는 1) */
static void set_view(int w, int h, int bar)
{
    CW = w;
    CH = h;
    VY = BAR_TOP * bar;
    VW = w;
    VH = h - (BAR_TOP + BAR_BOT) * bar;
    UNIT = (float)w * UNIT_PER_W;
    BIG = w / bar >= 440 ? 2 : 1;
}
/* 참가자 색: 로비의 색 순서(자리 번호, ui/arcade.h의 ARCADE_SEAT 파랑, 초록, 분홍)에 가장 가까운 글자 칸 색 */
static const color_t SEAT_COL[3] = { C_BLUE, C_GREEN, C_PINK };
static const boss_view_t *seat_v;    /* 그리는 중인 화면의 것(참가자의 로비 색 번호). boss_view_draw가 적는다 */
static color_t pcol_of(int i)
{
    int k = seat_v && i >= 0 && i < BOSS_PLAYERS && seat_v->color[i] > 0 ? seat_v->color[i] - 1 : i;
    return SEAT_COL[(k % 3 + 3) % 3];
}

/* 벽의 배치는 계산부가 정한다. 한 번만 받아 온다 */
static void load_map(void)
{
    static boss_state_t tmp;
    boss_cfg_t c;
    boss_cfg_default(&c);
    boss_init(&tmp, &c, 0, 1, NULL);
    for (int y = 0; y < BOSS_MAP; y++)
        for (int x = 0; x < BOSS_MAP; x++) wall[y][x] = (uint8_t)boss_solid(&tmp, x, y);
    have_map = 1;
}

static int solid(int cx, int cy)
{
    return cx < 0 || cy < 0 || cx >= BOSS_MAP || cy >= BOSS_MAP || wall[cy][cx];
}

static void px_view(canvas_t *c, int x, int y, color_t col)
{
    if (x >= 0 && x < VW && y >= VY && y < VY + VH) ui_px(c, x, y, col);
}

static float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

/* 초파리가 떠 있는 높이(칸). 초파리는 평소에 땅에서 다리로 걷는다(boss/body.c). 계산부는 평면에서만 계산하므로
 * 높이는 그리는 쪽이 상태에서 정한다: 걷거나 서 있을 때는 바닥에 있고, 돌진할 때는 낮게 떠서 달려들고,
 * 달아날 때(도약)는 솟아서 날아가다가 바닥에 내려앉거나 벽에 붙는다(그 높이는 계산부가 보낸다). 틱이 바뀔 때마다 목표 높이를 조금씩 따라가서 뚝뚝 끊기지 않는다.
 * 떠 있는 동안은 위아래로 조금 흔들린다 */
float boss_view_fly_lift(const boss_snap_t *b)
{
    static float shown = 0.0f;
    static int last_tick = -1;
    int perch = b->fly.pose & BOSS_POSE_PERCH;
    float want = (float)b->fly.z / 100.0f;           /* 날 때와 벽에 붙었을 때의 높이는 계산부가 정한다 */
    if (b->fly.charging && want < 0.12f) want = 0.12f;
    if (b->fly.hp <= 0 || b->fly.feeding || (b->fly.stun && !perch)) want = 0.0f;   /* 먹을 때는 먹이에 내려앉는다 */
    if ((int)b->tick != last_tick) {
        shown = last_tick < 0 || (int)b->tick < last_tick ? want : shown + (want - shown) * 0.4f;     /* 새 판이면 바로 */
        last_tick = (int)b->tick;
    }
    return shown + (want > 0.2f && !perch ? 0.06f * sinf((float)b->tick * 0.45f) : 0.0f);
}

/* ---- 연출에서 계산만 하는 곳(boss_view.h) -------------------------------------------- */
static const boss_cfg_t *cfg_or_default(const boss_cfg_t *c)
{
    static boss_cfg_t def;
    static int have;
    if (c) return c;
    if (!have) { boss_cfg_default(&def); have = 1; }
    return &def;
}

int boss_view_charge(const boss_snap_t *b, const boss_cfg_t *c, boss_charge_fx_t *o)
{
    static boss_state_t map;                         /* 벽 배치만 쓴다(boss_charge_reach가 계산부와 같은 벽 판정을 한다) */
    static int have;
    memset(o, 0, sizeof *o);
    if (b->outcome != BOSS_GOING || b->fly.hp <= 0 || b->fly.stun || b->fly.air) return 0;
    if (!b->fly.windup && !b->fly.charging) return 0;
    c = cfg_or_default(c);
    if (!have) { boss_cfg_t d; boss_cfg_default(&d); boss_init(&map, &d, 0, 1, NULL); have = 1; }
    map.cfg = *c;
    map.cfg.fly_radius -= 0.01f;                     /* 받은 자리는 1/256칸 단위라 벽에 붙은 초파리가 벽 안으로 반올림될 수 있다 */
    float a = (float)b->fly.ang * TWO_PI / 65536.0f, x = (float)b->fly.x / BOSS_FIX, y = (float)b->fly.y / BOSS_FIX;
    int left = b->fly.windup ? c->charge_ticks : b->fly.charging;          /* 겨누는 중이면 다 달릴 길, 달리는 중이면 남은 길 */
    float reach = boss_charge_reach(&map, x, y, a, c->charge_speed * (float)left);
    o->x0 = x;
    o->y0 = y;
    o->x1 = x + cosf(a) * reach;
    o->y1 = y + sinf(a) * reach;
    o->half = c->fly_radius + c->player_radius;
    o->running = b->fly.windup == 0;
    o->ready = o->running ? 1.0f : clamp01(1.0f - (float)b->fly.windup / (float)(c->charge_windup > 0 ? c->charge_windup : 1));
    return 1;
}

/* 날갯짓까지의 시계(wave_in)는 초파리가 붙어 있거나 떠 있는 동안 서 있다. 그때는 예고하지 않는다 */
int boss_view_wave_warn(const boss_snap_t *b)
{
    if (b->outcome != BOSS_GOING || b->fly.hp <= 0 || b->fly.stun || b->fly.air || b->fly.wave_in > BOSS_VIEW_WAVE_WARN) return -1;
    return b->fly.wave_in;
}

int boss_view_finisher(const boss_snap_t *b)
{
    int alive = 0;
    if (b->outcome == BOSS_PLAYERS_WIN && b->fly.hp <= 0) return BOSS_FINISH_BLOW;
    if (b->outcome != BOSS_FLY_WINS) return BOSS_FINISH_NONE;
    for (int i = 0; i < b->n_players && i < BOSS_PLAYERS; i++) alive += b->p[i].alive != 0;
    return alive ? BOSS_FINISH_NONE : BOSS_FINISH_WIPE;
}

/* ---- 손맛 연출의 기억 ---- */
int boss_chain_next(int chain, int last_tick, int tick)
{
    return chain > 0 && tick - last_tick <= BOSS_CHAIN_GAP ? chain + 1 : 1;
}

int boss_juice_chain(const boss_juice_t *j, int tick)
{
    return j && j->have && j->chain > 0 && tick - j->chain_tick <= BOSS_CHAIN_GAP ? j->chain : 0;
}

void boss_juice_feed(boss_juice_t *j, const boss_snap_t *b)
{
    if (!j || !b) return;
    if (!j->have || b->tick < j->tick) {             /* 처음 봄, 새 싸움 */
        memset(j, 0, sizeof *j);
        j->have = 1;
        j->tick = b->tick;
        j->hp = b->fly.hp;
        j->esc = -1.0f;
        j->flee_tick = j->rage_tick = j->hold_tick = j->block_tick = j->last_tick = -100000;
        j->rage = boss_rage_hp(b->fly.hp, b->fly.hp_max);
        j->last = boss_last_hp(b->fly.hp, b->fly.hp_max);
        return;
    }
    if (!j->last && boss_last_hp(b->fly.hp, b->fly.hp_max)) {       /* 막타 찬스에 들었다 */
        j->last = 1;
        j->last_tick = b->tick;
    }
    if (!j->rage && boss_rage_hp(b->fly.hp, b->fly.hp_max) && b->fly.hp > 0) {   /* 화났다: 그 틱의 자세로 멈춘다 */
        j->rage = 1;
        j->rage_tick = j->hold_tick = b->tick;
        j->held = *b;
    }
    for (int k = 0; k < b->n_ev && k < BOSS_EVENTS; k++) {
        if (b->ev[k].kind == BOSS_EV_BLOCK) {        /* 막아 냈다: 그 틱의 자세로 멈춘다 */
            j->block_tick = j->hold_tick = b->tick;
            j->block_stun = 1;
            j->held = *b;
        } else if (b->ev[k].kind == BOSS_EV_STUCK) {
            j->block_stun = 0;
        }
    }
    if (!b->fly.stun && b->tick != j->block_tick) j->block_stun = 0;
    if (b->fly.hp < j->hp) {                         /* 맞았다: 준 만큼 숫자 하나, 맞힌 수만큼 연타 */
        int hits = 0;
        for (int k = 0; k < b->n_ev && k < BOSS_EVENTS; k++)
            hits += b->ev[k].kind == BOSS_EV_SWAT_HIT || b->ev[k].kind == BOSS_EV_SPRAY_HIT;
        if (hits < 1) hits = 1;
        for (int k = 0; k < hits; k++) {
            j->chain = boss_chain_next(j->chain, j->chain_tick, b->tick);
            j->chain_tick = b->tick;
        }
        j->pop[j->n_pop % BOSS_POPS] = (boss_pop_t){ b->tick, j->hp - b->fly.hp, j->chain };
        j->n_pop++;
    }
    j->tick = b->tick;
    j->hp = b->fly.hp;
}

int boss_rage_hp(int hp, int hp_max)
{
    return hp_max > 0 && hp * 100 < hp_max * BOSS_RAGE_PCT;
}

int boss_last_hp(int hp, int hp_max)
{
    return hp > 0 && hp_max > 0 && hp * 100 <= hp_max * BOSS_LAST_PCT;
}

int boss_view_killer(const boss_snap_t *b)
{
    for (int k = 0; b && k < b->n_ev && k < BOSS_EVENTS; k++)
        if (b->ev[k].kind == BOSS_EV_FLY_DOWN && b->ev[k].who < b->n_players && b->ev[k].who < BOSS_PLAYERS) return b->ev[k].who;
    return -1;
}

int boss_juice_dazed(const boss_juice_t *j, const boss_snap_t *b)
{
    return j && j->have && b && j->block_stun && b->fly.stun > 0 && b->fly.hp > 0;
}

const boss_snap_t *boss_juice_held(const boss_juice_t *j, int tick)
{
    if (!j || !j->have || tick < j->hold_tick || tick - j->hold_tick >= BOSS_HOLD_TICKS) return NULL;
    return &j->held;
}

int boss_flee_level(float esc, float takeoff)
{
    if (takeoff <= 0.0f || esc < takeoff * BOSS_FLEE_SHOW) return BOSS_FLEE_CALM;
    if (esc >= takeoff) return BOSS_FLEE_OVER;
    return esc >= takeoff * BOSS_FLEE_NEAR ? BOSS_FLEE_EDGE : BOSS_FLEE_UP;
}

void boss_juice_brain(boss_juice_t *j, int tick, float esc, float takeoff)
{
    if (!j || !j->have) return;
    if (esc >= 0.0f && j->esc >= 0.0f && takeoff > 0.0f && j->esc < takeoff && esc >= takeoff) j->flee_tick = tick;
    j->esc = esc;
}

int boss_view_lose_rise(int ms)
{
    if (ms < BOSS_LOSE_WAIT) return -1;
    if (ms >= BOSS_LOSE_SETTLE) return 0;
    float q = 1.0f - (float)(ms - BOSS_LOSE_WAIT) / (float)(BOSS_LOSE_SETTLE - BOSS_LOSE_WAIT);   /* 남은 몫 */
    return (int)lroundf(1000.0f * q * q * q);
}

/* 휘두름의 열쇠 자세: -2틱부터 한 틱에 하나(머리의 가운데 x, y, 기울기, 크기). -2틱은 곡선의 처음 방향만 정한다.
 * -1 젖힘(오른쪽 위, 머리가 오른쪽으로 젖혀짐) → 0 때림(조준 표시 바로 아래) → 1, 2 왼쪽 아래로 빠져나가며 느려짐 →
 * 3~5 화면 아래로 내려가 오른쪽으로 → 6 올라옴 → 7 제자리. 크게 휘두르는 동안은 팔을 뻗어 채가 크게 보인다 */
#define SWING_REST 78.2f, 76.1f, 0.42f, 1.0f
static const float SWING_KEY[][4] = {
    { 300.0f, 60.0f, -0.50f, 1.45f },
    { 185.0f, 28.0f, -0.15f, 1.45f },
    { 0.0f, 38.0f, 0.35f, 1.45f },
    { -125.0f, 80.0f, 0.85f, 1.35f },
    { -162.0f, 102.0f, 1.05f, 1.25f },
    { -150.0f, 128.0f, 0.95f, 1.15f },
    { -70.0f, 142.0f, 0.60f, 1.05f },
    { 10.0f, 134.0f, 0.42f, 1.0f },
    { 62.0f, 104.0f, 0.42f, 1.0f },
    { SWING_REST },
    { SWING_REST },
};
#define SWING_FIRST (-2)
#define SWING_KEYS  ((int)(sizeof SWING_KEY / sizeof SWING_KEY[0]))

void boss_view_swing_pose(float t, boss_swing_pose_t *o)
{
    static const boss_swing_pose_t rest = { SWING_REST };
    if (t >= (float)BOSS_SWING_TICKS) { *o = rest; return; }
    if (t < -1.0f) t = -1.0f;
    /* 열쇠 자세 사이를 매끈한 곡선(Catmull-Rom)으로 잇는다 */
    float f = t - (float)SWING_FIRST;
    int i = (int)floorf(f);
    if (i > SWING_KEYS - 3) i = SWING_KEYS - 3;
    float u = f - (float)i, u2 = u * u, u3 = u2 * u, v[4];
    for (int q = 0; q < 4; q++) {
        float p0 = SWING_KEY[i - 1][q], p1 = SWING_KEY[i][q], p2 = SWING_KEY[i + 1][q], p3 = SWING_KEY[i + 2][q];
        v[q] = 0.5f * (2.0f * p1 + (p2 - p0) * u + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * u2 + (3.0f * p1 - p0 - 3.0f * p2 + p3) * u3);
    }
    *o = (boss_swing_pose_t){ v[0], v[1], v[2], v[3] };
}

void boss_view_swing(int k, boss_swing_t *o)
{
    memset(o, 0, sizeof *o);
    boss_view_swing_pose(k < 0 ? (float)BOSS_SWING_TICKS : (float)k, &o->at);
    /* 빨리 지나가는 틱에는 지나온 자리에 머리의 잔상을 둘 남긴다(멀수록 옅다) */
    static const float back[2] = { 0.67f, 0.33f }, alpha0[2] = { 0.20f, 0.36f }, alpha1[2] = { 0.13f, 0.24f };
    if (k == 0 || k == 1) {
        o->n_ghost = 2;
        for (int g = 0; g < 2; g++) {
            boss_view_swing_pose((float)k - back[g], &o->ghost[g]);
            o->ghost_a[g] = k == 0 ? alpha0[g] : alpha1[g];
        }
    }
}

void boss_view_swing_hand(const boss_swing_pose_t *p, float *x, float *y)
{
    *x = p->x + sinf(p->th) * BOSS_SWING_REACH * p->k;
    *y = p->y + cosf(p->th) * BOSS_SWING_REACH * p->k;
}

int boss_view_swing_tick(const boss_snap_t *b, int i, const boss_cfg_t *c, int end_ms)
{
    if (i < 0 || i >= BOSS_PLAYERS || !b->p[i].alive || b->p[i].item != BOSS_SWATTER || b->p[i].cool == 0) return -1;
    int cd = c ? c->swat_cooldown : 8, k = cd - (int)b->p[i].cool;
    if (k < 0) k = 0;
    if (b->outcome != BOSS_GOING && end_ms >= 0) {
        int hold = boss_view_finisher(b) != BOSS_FINISH_NONE ? BOSS_FINISH_MS : 0;
        if (end_ms > hold) k += (end_ms - hold) / 50;
        if (k >= BOSS_SWING_TICKS) return -1;
    }
    return k;
}

static float die_smooth(float a, float b, float v)
{
    float t = (v - a) / (b - a);
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    return t * t * (3.0f - 2.0f * t);
}

void boss_view_die(int ms, float h0, float jump, boss_die_t *o)
{
    const float PI = 3.14159265f, PUSH = 0.30f;
    memset(o, 0, sizeof *o);
    o->eye = 1.0f;
    o->fall = h0 > 0.0f ? h0 : 0.0f;
    if (ms < 0) return;                              /* 결정타 정지: 그 자리에 그대로 */
    float t = (float)ms;
    if (t >= (float)BOSS_DIE_MS) {                   /* 끝: 바닥 위에 배를 위로, 다리를 오므린 채 멈춤 */
        o->roll = PI; o->sink = 1.0f; o->push = PUSH; o->spread = 1.0f; o->curl = 1.0f; o->wing = 1.0f; o->eye = 0.0f;
        o->fall = 0.0f;
        return;
    }
    if (t < 100.0f) {                                /* 움찔: 몸이 눌린다 */
        o->squash = sinf(PI * t / 100.0f);
        o->pitch = -0.12f * o->squash;
        o->spread = 0.3f * o->squash;
    } else if (t < (float)BOSS_DIE_LAND_MS) {        /* 포물선으로 뛰어오르며 옆으로 반 바퀴 돈다 */
        float u = (t - 100.0f) / ((float)BOSS_DIE_LAND_MS - 100.0f);
        o->fall = o->fall * (1.0f - u) + 4.0f * jump * u * (1.0f - u);
        o->roll = PI * u * u * (3.0f - 2.0f * u);
        o->push = PUSH * u * (2.0f - u);
        o->pitch = -0.25f * sinf(PI * u);
        o->spread = die_smooth(100.0f, 300.0f, t);
        o->wing = die_smooth(100.0f, 350.0f, t);
        o->flap = 0.55f * sinf(2.0f * PI * (t - 100.0f) / 130.0f) * (1.0f - u);
    } else {                                         /* 등으로 떨어져 작게 튕기고, 다리를 오므리고, 바르르 떨고 멈춘다 */
        o->roll = PI; o->push = PUSH; o->spread = 1.0f; o->wing = 1.0f;
        float b = t - (float)BOSS_DIE_LAND_MS;
        if (b < 150.0f) {
            o->fall = 0.12f * jump * sinf(PI * b / 150.0f);
            o->dust = b / 150.0f > 0.0f ? b / 150.0f : 0.001f;
        } else {
            o->fall = 0.0f;
        }
        o->curl = die_smooth(750.0f, 1050.0f, t);
        o->eye = 1.0f - die_smooth(750.0f, 1050.0f, t);
        if (t >= 1050.0f) {
            float e = sinf(2.0f * PI * (t - 1050.0f) / 250.0f), tr = 0.07f * e * e * sinf(2.0f * PI * (t - 1050.0f) / 50.0f);
            o->curl -= fabsf(tr) * 1.5f;
            o->flap = tr * 2.0f;
        }
    }
    o->sink = t >= (float)BOSS_DIE_LAND_MS ? 1.0f : (1.0f - cosf(o->roll)) * 0.5f;
}

int boss_view_die_ms(const boss_snap_t *b, int end_ms)
{
    if (end_ms < 0 || boss_view_finisher(b) != BOSS_FINISH_BLOW) return -1;
    return end_ms - BOSS_FINISH_MS;
}

/* 뇌의 빛에 더하는 무리: 자극 넷(좌우)과 반응. 좌우가 있는 것은 [왼쪽, 오른쪽], 없는 것은 [가운데, -1] */
static const int GLOW_GROUPS[][2] = {
    { BR_LOOM_L, BR_LOOM_R }, { BR_OBJECT_L, BR_OBJECT_R }, { BR_SURFACE_L, BR_SURFACE_R }, { BR_SUGAR, -1 },
    { BR_WALK_L, BR_WALK_R }, { BR_STEER_L, BR_STEER_R }, { BR_TURN_L, BR_TURN_R }, { BR_AIRTURN_L, BR_AIRTURN_R },
    { BR_ESCAPE, -1 }, { BR_BACKWARD, -1 }, { BR_FEED, -1 }, { BR_LAND, -1 },
};

static float clamp_unit(float x) { return x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x); }

void boss_view_brain_glow(const float *stim, const float *rate, int since_fire, int tick, boss_glow_t *o)
{
    float sum = 0.0f, l = 0.0f, r = 0.0f;
    memset(o, 0, sizeof *o);
    o->left = o->right = 1.0f;
    o->pulse = 0.925f + 0.075f * sinf((float)tick * (6.2831853f / 20.0f));
    if (!rate) return;
    for (unsigned i = 0; i < sizeof GLOW_GROUPS / sizeof GLOW_GROUPS[0]; i++) {
        int a = GLOW_GROUPS[i][0], b = GLOW_GROUPS[i][1];
        int is_stim = a == BR_LOOM_L || a == BR_OBJECT_L || a == BR_SURFACE_L || a == BR_SUGAR;
        const float *src = is_stim ? stim : rate;
        if (!src) continue;
        float va = clamp_unit(src[a]), vb = b >= 0 ? clamp_unit(src[b]) : 0.0f;
        sum += va + vb;
        if (b >= 0) { l += va; r += vb; }
    }
    o->level = clamp_unit(sum / BOSS_GLOW_FULL);
    float bias = (r - l) / (r + l + 0.3f);           /* -1(왼쪽이 세다) ~ 1(오른쪽) */
    o->left = 1.0f - 0.45f * bias;
    o->right = 1.0f + 0.45f * bias;
    if (since_fire >= 0 && since_fire < BOSS_GLOW_FLASH) o->flash = 1.0f - (float)since_fire / (float)BOSS_GLOW_FLASH;
}

int boss_view_brain_fired(const float *rate, const float *prev, float takeoff)
{
    static const int cmd[] = { BR_WALK_L, BR_WALK_R, BR_STEER_L, BR_STEER_R, BR_BACKWARD, BR_FEED, BR_LAND, BR_AIRTURN_L, BR_AIRTURN_R };
    if (!rate || !prev) return 0;
    if (takeoff > 0.0f && rate[BR_ESCAPE] >= takeoff && prev[BR_ESCAPE] < takeoff) return 1;
    for (unsigned i = 0; i < sizeof cmd / sizeof cmd[0]; i++)
        if (rate[cmd[i]] >= 0.5f && prev[cmd[i]] < 0.5f) return 1;
    return 0;
}

int boss_view_eye(const boss_snap_t *b, const boss_view_t *v)
{
    int n = b->n_players < BOSS_PLAYERS ? b->n_players : BOSS_PLAYERS, watch;
    if (n <= 0) return -1;
    if (v->me >= 0 && v->me < n && b->p[v->me].alive) return v->me;
    watch = (v->watch % n + n) % n;
    for (int k = 0; k < n; k++)                      /* 고른 사람부터 차례로, 살아 있는 사람을 찾는다 */
        if (b->p[(watch + k) % n].alive) return (watch + k) % n;
    if (b->outcome == BOSS_GOING) return -1;
    if (v->me >= 0 && v->me < n) return v->me;      /* 모두 쓰러져 끝났다: 쓰러진 눈으로 마지막 순간을 본다 */
    int last = -1;
    for (int k = 0; k < b->n_ev && k < BOSS_EVENTS; k++)
        if (b->ev[k].kind == BOSS_EV_DEATH && b->ev[k].who < n) last = b->ev[k].who;
    return last >= 0 ? last : watch;
}

/* ---- 벽 ---------------------------------------------------------------------------- */
/* 거리에 따른 밝기 단계(0이 가장 밝다). 단계가 n개다 */
static int shade_of(float d, int n)
{
    int k = (int)(d / SHADE_STEP);
    return k < 0 ? 0 : (k >= n ? n - 1 : k);
}

/* 맵마다의 색(가까운 것부터 먼 것까지). 강의실은 밝은 벽과 나무 책장과 마루, 일청담 광장은 연못가의 숲과 벚나무, 회색 돌판과
 * 하늘, 밤의 실습실은 푸른 벽과 짙은 서버 랙과 밝은 바닥 */
static const color_t T_WALL[BOSS_ARENAS][CX_SHADES] = {
    { CX_WALL0, CX_WALL0 + 1, CX_WALL0 + 2, CX_WALL0 + 3, CX_WALL0 + 4, CX_WALL0 + 5, CX_WALL0 + 6 },
    { C_GREEN, C_GREEN, CX_TEAL, CX_TEAL, C_GRAY2, C_GRAY1, C_GRAY1 },
    { CX_FLOOR0, CX_FLOOR0 + 1, CX_FLOOR0 + 2, CX_FLOOR0 + 3, CX_FLOOR0 + 4, CX_CEIL0, CX_CEIL0 + 1 },
};
static const color_t T_PILL[BOSS_ARENAS][CX_SHADES] = {
    { CX_PILL0, CX_PILL0 + 1, CX_PILL0 + 2, CX_PILL0 + 3, CX_PILL0 + 4, CX_PILL0 + 5, CX_PILL0 + 6 },
    { C_PINK, C_PINK, C_GREEN, C_GREEN, CX_TEAL, CX_TEAL, C_GRAY1 },
    { C_GRAY2, C_GRAY2, C_GRAY1, C_GRAY1, CX_SLATE, CX_SLATE, CX_CEIL0 + 1 },
};
static const color_t T_FLOOR[BOSS_ARENAS][CX_FLOORS] = {
    { CX_PILL0 + 1, CX_PILL0 + 2, CX_PILL0 + 3, CX_PILL0 + 4, CX_PILL0 + 5 },
    { C_GRAY3, C_GRAY3, C_GRAY2, C_GRAY2, C_GRAY1 },
    { CX_WALL0 + 2, CX_WALL0 + 3, CX_WALL0 + 4, CX_WALL0 + 5, CX_WALL0 + 6 },
};
static const color_t T_CEIL[BOSS_ARENAS][CX_CEILS] = {
    { CX_WALL0, CX_WALL0 + 1, CX_WALL0 + 2, CX_WALL0 + 3 },
    { C_BLUE, C_BLUE, C_CYAN, C_CYAN },
    { CX_CEIL0, CX_CEIL0 + 1, CX_CEIL0 + 2, CX_CEIL0 + 3 },
};
static int arena_now;                                /* 지금 그리는 맵(boss_snap_t의 arena) */

static color_t wall_color(int pillar, int side, float d, int seam)
{
    int k = shade_of(d, CX_SHADES) + side + (seam ? 1 : 0);      /* 옆면과 칸의 이음매는 한 단계 어둡게 */
    if (k >= CX_SHADES) k = CX_SHADES - 1;
    return pillar ? T_PILL[arena_now][k] : T_WALL[arena_now][k];
}

static void draw_walls(canvas_t *c, float px, float py, float dx, float dy)
{
    float plx = -dy * PLANE, ply = dx * PLANE;
    /* 천장과 바닥은 화면의 줄마다 색이 정해진다(돌거나 걸어도 바뀌지 않는다). 지평선에 가까운 줄일수록 먼 곳이라
     * 어둡다. 지평선에서 r픽셀 아래의 줄은 눈높이 x UNIT / r, r픽셀 위의 줄은 (벽 높이 - 눈높이) x UNIT / r 만큼 먼 곳이다 */
    int mid = VY + VH / 2;
    for (int y = VY; y < VY + VH; y++) {
        float d = UNIT * (y < mid ? (BOSS_VIEW_WALL_H - EZ) / (float)(mid - y) : EZ / (float)(y - mid + 1));
        if (y < mid) ui_rect(c, 0, y, VW, 1, T_CEIL[arena_now][shade_of(d * 1.3f, CX_CEILS)]);
        else         ui_rect(c, 0, y, VW, 1, T_FLOOR[arena_now][shade_of(d, CX_FLOORS)]);
    }
    for (int x = 0; x < VW; x++) {
        float cam = 2.0f * (float)x / (float)VW - 1.0f;
        float rx = dx + plx * cam, ry = dy + ply * cam;
        int mx = (int)px, my = (int)py, sx, sy, side = 0;
        float ddx = fabsf(rx) < 1e-6f ? 1e6f : fabsf(1.0f / rx), ddy = fabsf(ry) < 1e-6f ? 1e6f : fabsf(1.0f / ry);
        float sdx, sdy;
        if (rx < 0) { sx = -1; sdx = (px - (float)mx) * ddx; } else { sx = 1; sdx = ((float)mx + 1.0f - px) * ddx; }
        if (ry < 0) { sy = -1; sdy = (py - (float)my) * ddy; } else { sy = 1; sdy = ((float)my + 1.0f - py) * ddy; }
        for (int k = 0; k < 2 * BOSS_MAP; k++) {
            if (sdx < sdy) { sdx += ddx; mx += sx; side = 0; }
            else           { sdy += ddy; my += sy; side = 1; }
            if (solid(mx, my)) break;
        }
        float d = side == 0 ? sdx - ddx : sdy - ddy;
        if (d < 0.05f) d = 0.05f;
        zbuf[x] = d;
        float at = side == 0 ? py + d * ry : px + d * rx;        /* 벽의 어디에 닿았는가(이음매를 긋는 데 쓴다) */
        at -= floorf(at);
        int y0 = mid - (int)((BOSS_VIEW_WALL_H - EZ) * UNIT / d), y1 = mid + (int)(EZ * UNIT / d);     /* 벽의 위 끝과 아래 끝 */
        if (y0 < VY) y0 = VY;
        if (y1 > VY + VH) y1 = VY + VH;
        int pillar = mx > 0 && my > 0 && mx < BOSS_MAP - 1 && my < BOSS_MAP - 1;
        ui_rect(c, x, y0, 1, y1 - y0, wall_color(pillar, side, d, at < 0.04f || at > 0.96f));
    }
}

/* ---- 세워 그리는 것들 ---------------------------------------------------------------- */
typedef struct { float x, y, depth, side; int kind, idx; } thing_t;   /* kind 0: 초파리, 1: 참가자, 2: 끈끈이 */

/* 초파리의 한 점. u, v는 -1~1(가운데가 0, v는 아래가 +). 색이 없으면 C_NONE.
 * face: 0 정면(눈 둘), 1 뒤(날개가 등을 덮음), 2 옆(turn이 -1이면 왼쪽을 본다) */
static color_t fly_pixel(float u, float v, int face, int turn, color_t body, int stuck)
{
    float au = fabsf(u);
    if (stuck && v > 0.62f && au < 0.7f && (u * u) / 0.49f + (v - 0.8f) * (v - 0.8f) / 0.04f < 1.0f) return C_ORANGE;
    if (face == 2) {                                  /* 옆모습: 머리가 한쪽 끝에 있다 */
        float hu = u - 0.55f * (float)turn, bu = u + 0.1f * (float)turn;
        if (hu * hu / 0.06f + (v + 0.1f) * (v + 0.1f) / 0.06f < 1.0f) {
            float eu = hu - 0.06f * (float)turn, gu = eu - 0.05f * (float)turn;      /* 눈과, 눈 위쪽의 반짝이는 점 */
            if (gu * gu + (v + 0.2f) * (v + 0.2f) < 0.0022f) return C_WHITE;
            return eu * eu + (v + 0.14f) * (v + 0.14f) < 0.026f ? C_FLY_EYE : C_BROWN;
        }
        if (bu * bu / 0.36f + (v - 0.12f) * (v - 0.12f) / 0.09f < 1.0f) return body;
        float wu = u + 0.25f * (float)turn;
        if (wu * wu / 0.3f + (v + 0.22f) * (v + 0.22f) / 0.03f < 1.0f) return C_WING;
        if (v > 0.35f && v < 0.75f && fabsf(fmodf(au * 5.0f, 1.0f) - 0.5f) < 0.08f && au < 0.55f) return C_BLACK;
        return C_NONE;
    }
    /* 정면과 뒤: 머리, 몸통, 날개, 다리 */
    if (face == 0) {
        /* 겹눈은 머리의 양옆으로 불룩하게 나온다. 바깥 위쪽에 반짝이는 점을 둔다 */
        float e = (au - 0.19f) * (au - 0.19f) + (v + 0.45f) * (v + 0.45f);
        if ((au - 0.24f) * (au - 0.24f) + (v + 0.51f) * (v + 0.51f) < 0.0022f) return C_WHITE;
        if (e < 0.024f) return C_FLY_EYE;
        if (u * u + (v + 0.42f) * (v + 0.42f) < 0.068f) return C_BROWN;
    }
    if (u * u / 0.14f + (v - 0.15f) * (v - 0.15f) / 0.25f < 1.0f) {
        if (face == 1 && u * u / 0.09f + (v - 0.1f) * (v - 0.1f) / 0.3f < 1.0f)
            return (((int)(u * 40.0f) + (int)(v * 40.0f)) & 1) ? C_WING : body;       /* 등을 덮은 날개 */
        if (v > 0.2f && fmodf(v * 6.0f, 1.0f) < 0.18f) return C_BLACK;              /* 배의 줄무늬 */
        return body;
    }
    if (face == 1 && u * u + (v + 0.42f) * (v + 0.42f) < 0.05f) return C_BROWN;
    if ((au - 0.55f) * (au - 0.55f) / 0.18f + (v + 0.15f) * (v + 0.15f) / 0.05f < 1.0f) return C_WING;
    if (au > 0.3f && au < 0.8f && fabsf(v - (0.3f + au * 0.45f)) < 0.035f) return C_BLACK;   /* 다리 */
    if (au > 0.3f && au < 0.7f && fabsf(v - (0.05f + au * 0.5f)) < 0.03f) return C_BLACK;
    return C_NONE;
}

static int fly_die_ms = -1;          /* 결정타로 쓰러진 뒤 지난 시간(boss_view_die_ms). 그리기 전에 boss_view_draw가 적는다 */

static void draw_fly(canvas_t *c, const boss_snap_t *b, const thing_t *t, float eye_x, float eye_y)
{
    float scale = UNIT / t->depth;                                /* 한 칸이 화면에서 몇 픽셀인가 */
    int half = (int)(0.6f * scale), cx = (int)((float)VW / 2.0f * (1.0f + t->side / t->depth));
    int floor_y = VY + VH / 2 + (int)(EZ * scale), cy = floor_y - (int)(0.55f * scale);
    if (half < 2) half = 2;
    float lift = boss_view_fly_lift(b);
    /* 쓰러짐(HD 화면과 같은 시간표): 튀어 오른 만큼 올리고, 돈 만큼 그림을 돌리고, 누운 만큼 바닥으로 내린다. 끝에는 뒤집힌 채 멈춘다 */
    boss_die_t dd;
    float room = (float)(floor_y - VY) / scale - 1.2f - lift;          /* 뛰어도 화면 위로 잘리지 않게 */
    boss_view_die(fly_die_ms, lift, fminf(b->fly.stun ? 0.35f : 1.0f, fmaxf(room, 0.25f)), &dd);
    float rc = 1.0f, rs = 0.0f;
    if (fly_die_ms >= 0) {
        lift = dd.fall;
        rc = cosf(dd.roll); rs = sinf(dd.roll);
        cy = floor_y - (int)((0.55f - 0.22f * dd.sink) * scale);
    }
    if (lift > 0.08f) {                                           /* 떠 있다: 바닥에 그림자를 남기고 위로 올린다 */
        int thick = (int)(UNIT / 52.0f) > 1 ? (int)(UNIT / 52.0f) : 1;
        for (int x = cx - half * 2 / 3; x <= cx + half * 2 / 3; x++)
            if (x >= 0 && x < VW && t->depth < zbuf[x]) ui_rect(c, x, floor_y - 1 > VY ? floor_y - 1 : VY, 1, thick, C_BLACK);
        cy -= (int)(lift * scale);
    }
    /* 초파리가 나를 보고 있는가, 등을 돌렸는가, 옆을 보는가 */
    float fa = (float)b->fly.ang * TWO_PI / 65536.0f, hx = cosf(fa), hy = sinf(fa);
    float tx = eye_x - t->x, ty = eye_y - t->y, len = sqrtf(tx * tx + ty * ty);
    float front = len > 1e-4f ? (hx * tx + hy * ty) / len : 1.0f, cross = len > 1e-4f ? (hx * ty - hy * tx) / len : 0.0f;
    int face = front > 0.5f ? 0 : (front < -0.5f ? 1 : 2), turn = cross > 0.0f ? -1 : 1;
    color_t body = b->fly.stun ? C_GRAY2 : C_FLY_BODY;
    /* 돌진하려 한다: 4틱씩 붉어졌다 돌아온다(초당 2.5번. 그보다 자주 깜빡이면 눈에 해롭다) */
    if ((b->fly.windup || b->fly.charging) && (b->tick / 4) % 2) body = C_RED;
    for (int x = cx - half; x <= cx + half; x++) {
        if (x < 0 || x >= VW || t->depth >= zbuf[x]) continue;
        for (int y = cy - half; y <= cy + half; y++) {
            float u = (float)(x - cx) / (float)half, w = (float)(y - cy) / (float)half;
            color_t col = fly_pixel(rc * u + rs * w, -rs * u + rc * w, face, turn, body, b->fly.stun > 0);
            if (col != C_NONE) px_view(c, x, y, col);
        }
    }
}

/* ---- 다른 참가자 ---------------------------------------------------------------------- */
/* 모든 미니게임이 같이 쓰는 사람(ui/assets/person.spr)을 세운 모습이다. 갈색 머리, 살색 얼굴, 로비와 같은 참가자 색 티와 반바지, 맨살 다리, 흰 신발.
 * 보낸 것에는 맞았는지와 걷는지가 없어서, 사건과 자리의 변화로 짐작해 적어 둔다 */
#define OUCH_TICKS 16                /* 맞은 뒤 이만큼 찡그리고 깜빡인다(0.8초) */

static struct { int hit, moved; int16_t x, y; } memo[BOSS_PLAYERS];
static int memo_tick = -1;

static void remember_players(const boss_snap_t *b)
{
    int tick = (int)b->tick;
    if (tick == memo_tick) return;
    if (memo_tick < 0 || tick < memo_tick)           /* 새 판 */
        for (int i = 0; i < BOSS_PLAYERS; i++) { memo[i].hit = memo[i].moved = -1000; memo[i].x = b->p[i].x; memo[i].y = b->p[i].y; }
    for (int k = 0; k < b->n_ev && k < BOSS_EVENTS; k++)
        if (b->ev[k].kind == BOSS_EV_HIT_PLAYER && b->ev[k].who < BOSS_PLAYERS) memo[b->ev[k].who].hit = tick;
    for (int i = 0; i < BOSS_PLAYERS; i++) {
        if (b->p[i].x != memo[i].x || b->p[i].y != memo[i].y) memo[i].moved = tick;
        memo[i].x = b->p[i].x;
        memo[i].y = b->p[i].y;
    }
    memo_tick = tick;
}

/* 점과 선분 사이 거리의 제곱 */
static float seg_d2(float u, float w, float ax, float ay, float bx, float by)
{
    float vx = bx - ax, vy = by - ay, wx = u - ax, wy = w - ay, len2 = vx * vx + vy * vy;
    float k = len2 > 1e-9f ? clamp01((wx * vx + wy * vy) / len2) : 0.0f;
    float ex = wx - vx * k, ey = wy - vy * k;
    return ex * ex + ey * ey;
}

static int in_oval(float u, float w, float cx, float cy, float rx, float ry)
{
    float nx = (u - cx) / rx, ny = (w - cy) / ry;
    return nx * nx + ny * ny <= 1.0f;
}

/* 서 있는 사람의 한 점. u는 오른쪽, w는 아래가 +(칸, 발밑이 0). 색이 없으면 C_NONE.
 * fs, fc: 얼굴이 화면 오른쪽으로 돈 정도와 나를 향한 정도(-1~1). step: 든 발(-1 왼발, 1 오른발, 0 서 있음). ouch: 웩 */
static color_t person_pixel(float u, float w, float fs, float fc, int step, int ouch, color_t tee)
{
    if (in_oval(u, w, 0.0f, -0.92f, 0.17f, 0.16f)) {                             /* 머리 */
        if (fc > -0.3f) {
            for (int sd = -1; sd <= 1; sd += 2) {                                  /* 눈: 얼굴에서 양옆으로 비켜 있다 */
                float es = fs * 0.88f + (float)sd * fc * 0.48f, ec = fc * 0.88f - (float)sd * fs * 0.48f, eu = 0.155f * es;
                if (ec < 0.2f) continue;
                if (ouch ? fabsf(w + 0.9f) < 0.018f && fabsf(u - eu) < 0.035f : in_oval(u, w, eu, -0.9f, 0.026f, 0.03f)) return C_BLACK;
            }
            if (fc > 0.3f && (ouch ? in_oval(u, w, 0.15f * fs, -0.815f, 0.05f, 0.035f) : in_oval(u, w, 0.15f * fs, -0.815f, 0.04f, 0.02f)))
                return ouch ? C_GOOD : C_PINK;
            if (w > -0.93f && in_oval(u, w, 0.11f * fs, -0.865f, 0.13f * (0.6f + 0.4f * fabsf(fc)), 0.105f)) return CX_TAN;   /* 얼굴(이마 위는 앞머리) */
        }
        return C_BROWN;                                                            /* 갈색 머리카락(로비의 그 사람) */
    }
    if (seg_d2(u, w, 0.0f, -0.47f, 0.0f, -0.64f) <= 0.16f * 0.16f) return tee;    /* 몸통 */
    for (int sd = -1; sd <= 1; sd += 2)                                            /* 팔: 위는 소매, 아래는 맨팔 */
        if (seg_d2(u, w, (float)sd * 0.19f, -0.7f, (float)sd * 0.215f, -0.42f) <= 0.05f * 0.05f) return w < -0.5f ? tee : CX_TAN;
    for (int sd = -1; sd <= 1; sd += 2) {                                          /* 다리와 신발. 든 발은 짧다 */
        float lift = step == sd ? 0.07f : 0.0f;
        if (in_oval(u, w, (float)sd * 0.085f, -0.035f - lift, 0.075f, 0.04f)) return C_WHITE;                 /* 흰 신발 */
        if (seg_d2(u, w, (float)sd * 0.075f, -0.36f, (float)sd * 0.075f, -0.06f - lift) <= 0.06f * 0.06f) return w < -0.24f ? tee : CX_TAN;
    }
    if (seg_d2(u, w, -0.07f, -0.37f, 0.07f, -0.37f) <= 0.075f * 0.075f) return tee;                          /* 반바지 */
    return C_NONE;
}

/* 쓰러진 사람: 바닥에 누웠다. 머리가 왼쪽 */
static color_t down_pixel(float u, float w, color_t tee)
{
    if (in_oval(u, w, -0.34f, -0.075f, 0.12f, 0.075f)) return in_oval(u, w, -0.3f, -0.045f, 0.07f, 0.04f) ? CX_TAN : C_BROWN;
    if (seg_d2(u, w, -0.18f, -0.065f, 0.04f, -0.065f) <= 0.065f * 0.065f) return tee;
    if (in_oval(u, w, 0.39f, -0.06f, 0.045f, 0.055f)) return C_WHITE;
    if (seg_d2(u, w, 0.06f, -0.05f, 0.34f, -0.05f) <= 0.05f * 0.05f) return u < 0.14f ? tee : CX_TAN;
    return C_NONE;
}

static void draw_player(canvas_t *c, const boss_snap_t *b, const thing_t *t, float eye_x, float eye_y)
{
    float scale = UNIT / t->depth;
    int i = t->idx, alive = b->p[i].alive, tick = (int)b->tick;
    int cx = (int)((float)VW / 2.0f * (1.0f + t->side / t->depth)), floor_y = VY + VH / 2 + (int)(EZ * scale);
    if (alive) floor_y -= (int)((float)b->p[i].z / 100.0f * scale);                /* 뛰어올랐으면 그만큼 위에 */
    color_t tee = pcol_of(i);
    /* 얼굴이 어느 쪽을 보는가: 나에게서 그 사람으로 가는 방향에 견준다 */
    float pa = (float)b->p[i].ang * TWO_PI / 65536.0f, hx = cosf(pa), hy = sinf(pa);
    float vx = t->x - eye_x, vy = t->y - eye_y, len = sqrtf(vx * vx + vy * vy);
    float fs = len > 1e-4f ? (vx * hy - vy * hx) / len : 0.0f, fc = len > 1e-4f ? -(vx * hx + vy * hy) / len : 1.0f;
    int ago = tick - memo[i].hit, ouch = alive && ago >= 0 && ago < OUCH_TICKS, blink = ouch && (ago / 2) % 2;
    int step = alive && tick - memo[i].moved < 4 ? ((tick / 3) % 2 ? 1 : -1) : 0;
    int half = (int)(0.5f * scale) + 1, top = (int)(1.12f * scale) + 1;
    for (int x = cx - half; x <= cx + half; x++) {
        if (x < 0 || x >= VW || t->depth >= zbuf[x]) continue;
        float u = ((float)x + 0.5f - (float)cx) / scale;
        for (int y = floor_y - top; y < floor_y; y++) {
            if (blink && ((x + y) & 1)) continue;                                  /* 맞았다: 반쯤 비친다 */
            float w = ((float)y + 0.5f - (float)floor_y) / scale;
            color_t col = alive ? person_pixel(u, w, fs, fc, step, ouch, tee) : down_pixel(u, w, tee);
            if (col != C_NONE) px_view(c, x, y, col);
        }
    }
}

static void draw_trap(canvas_t *c, const thing_t *t)
{
    float scale = UNIT / t->depth;
    int cx = (int)((float)VW / 2.0f * (1.0f + t->side / t->depth)), cy = VY + VH / 2 + (int)((EZ - 0.4f) * scale);
    int r = (int)(0.12f * scale) + 1;
    for (int x = cx - r; x <= cx + r; x++) {
        if (x < 0 || x >= VW || t->depth >= zbuf[x]) continue;
        for (int y = cy - r; y <= cy + r; y++)
            if ((x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r) px_view(c, x, y, C_ORANGE);
    }
}

/* 먹이: 바닥에 놓인 노란 덩이 */
static void draw_bait(canvas_t *c, const thing_t *t)
{
    float scale = UNIT / t->depth;
    int cx = (int)((float)VW / 2.0f * (1.0f + t->side / t->depth)), cy = VY + VH / 2 + (int)((EZ - 0.1f) * scale);
    int r = (int)(0.16f * scale) + 1;
    for (int x = cx - r; x <= cx + r; x++) {
        if (x < 0 || x >= VW || t->depth >= zbuf[x]) continue;
        for (int y = cy - r * 2 / 3; y <= cy + r * 2 / 3; y++)
            if ((x - cx) * (x - cx) * 4 + (y - cy) * (y - cy) * 9 <= r * r * 4) px_view(c, x, y, C_YELLOW);
    }
}

static void draw_things(canvas_t *c, const boss_snap_t *b, int eye, float px, float py, float dx, float dy)
{
    thing_t list[1 + BOSS_PLAYERS + BOSS_PROJ + BOSS_BAITS];
    float plx = -dy * PLANE, ply = dx * PLANE, inv = 1.0f / (plx * dy - dx * ply);
    int n = 0;
    list[n++] = (thing_t){ (float)b->fly.x / BOSS_FIX, (float)b->fly.y / BOSS_FIX, 0, 0, 0, 0 };
    for (int i = 0; i < b->n_players && i < BOSS_PLAYERS; i++)
        if (i != eye) list[n++] = (thing_t){ (float)b->p[i].x / BOSS_FIX, (float)b->p[i].y / BOSS_FIX, 0, 0, 1, i };
    for (int k = 0; k < b->n_proj && k < BOSS_PROJ; k++)
        list[n++] = (thing_t){ (float)b->proj[k].x / BOSS_FIX, (float)b->proj[k].y / BOSS_FIX, 0, 0, 2, k };
    for (int k = 0; k < b->n_bait && k < BOSS_BAITS; k++)
        list[n++] = (thing_t){ (float)b->bait[k].x / BOSS_FIX, (float)b->bait[k].y / BOSS_FIX, 0, 0, 3, k };
    for (int i = 0; i < n; i++) {                    /* 눈 기준 좌표: side는 오른쪽으로, depth는 앞으로 */
        float rx = list[i].x - px, ry = list[i].y - py;
        list[i].side = inv * (dy * rx - dx * ry);
        list[i].depth = inv * (-ply * rx + plx * ry);
    }
    for (int i = 1; i < n; i++)                      /* 먼 것부터 */
        for (int j = i; j > 0 && list[j].depth > list[j - 1].depth; j--) {
            thing_t tmp = list[j]; list[j] = list[j - 1]; list[j - 1] = tmp;
        }
    remember_players(b);
    for (int i = 0; i < n; i++) {
        if (list[i].depth < 0.2f) continue;          /* 등 뒤에 있다 */
        if (list[i].kind == 0) draw_fly(c, b, &list[i], px, py);
        else if (list[i].kind == 1) draw_player(c, b, &list[i], px, py);
        else if (list[i].kind == 2) draw_trap(c, &list[i]);
        else draw_bait(c, &list[i]);
    }
}

/* ---- 손에 든 무기, 작은 지도 ---------------------------------------------------------- */
static void draw_weapon(canvas_t *c, const boss_snap_t *b, const boss_view_t *v, int me)
{
    const int k = BIG;
    int item = b->p[me].item, used = b->p[me].cool >= 6;         /* 방금 썼다 */
    int bx = VW / 2 + 50 * k, by = VY + VH - (used ? 44 : 30) * k;
    if (item == BOSS_SWATTER) {
        /* 파리채(HD 화면과 같은 색): 빨간 머리는 끝 쪽이 넓고 모서리가 둥글며, 테두리 안쪽에 구멍이 촘촘해서 뒤가 비친다.
         * 그 밑에 두 갈래의 목, 가는 연두색 자루, 가로 홈이 있는 굵은 손잡이. 화면 밖으로 나가는 곳은 그리지 않는다.
         * 휘두르면 HD 화면과 같은 시간표(boss_view_swing)로 오른쪽에서 왼쪽으로 지나간다: 머리가 가로로 옮겨 간 만큼
         * 옮기고(0틱에 조준 표시), 자루가 기운 만큼 줄마다 옆으로 민다(머리의 가운데 줄이 축). 왼쪽 아래에는 늘 키 안내가
         * 있으므로 휘두르는 틱(0~2)에는 머리를 그 위로 올리고, 그 뒤로는 내려갔다가 제자리로 올라온다 */
        boss_swing_t sw, rest;
        int st = boss_view_swing_tick(b, me, v->cfg, v->end_ms);
        boss_view_swing(st, &sw);
        boss_view_swing(-1, &rest);
        float f = 60.0f * (float)k / rest.at.x, lean = tanf(sw.at.th - rest.at.th);
        int hx = VW / 2 + 60 * k + (int)lroundf((sw.at.x - rest.at.x) * f);
        bx = (hx < 12 * k ? 12 * k : hx) - 10 * k;
        by = VY + VH - 30 * k + (st >= 0 && st <= 2 ? -26 * k : (int)lroundf((sw.at.y - rest.at.y) * 0.4f * (float)k));
        for (int y = 0; y < 40 * k; y++)
            for (int x0 = 0; x0 < 20 * k; x0++) {
                int x = x0 + (int)lroundf((float)(y - 9 * k) * lean);
                int gy = y / k, gx = x0 / k, dx = gx - 10, ax = dx < 0 ? -dx - 1 : dx;   /* 가운데에서 몇째 칸 */
                color_t col = C_NONE;
                if (gy < 18) {                                   /* 머리: 반너비가 끝 10칸, 밑 8칸. 네 귀는 깎는다 */
                    int half = 10 - gy * 3 / 18;
                    int cut = (gy == 0 || gy == 17) ? 2 : ((gy == 1 || gy == 16) ? 1 : 0);
                    if (ax >= half - cut) continue;
                    int rim = gy == 0 || gy == 17 || ax >= half - 1 - cut;
                    if (!rim && (gy % 3 == 1) && ((gx + (gy / 3 % 2) * 2) % 3 == 0)) continue;     /* 구멍 */
                    col = C_RED;
                } else if (gy < 21) {                            /* 두 갈래의 목 */
                    if (ax != 3 - (gy - 18)) continue;
                    col = C_GOOD;
                } else if (gy < 25) {                            /* 자루 */
                    if (dx != 0 && dx != -1) continue;
                    col = C_GOOD;
                } else {                                         /* 손잡이: 가로 홈 */
                    if (ax > 1) continue;
                    col = gy % 2 ? C_GREEN : C_GOOD;
                }
                px_view(c, bx + x, by + y, col);
            }
    } else if (item == BOSS_SPRAY) {
        ui_rect(c, bx + 4 * k, by + 8 * k, 12 * k, 30 * k, C_CYAN);
        ui_rect(c, bx + 7 * k, by + 2 * k, 6 * k, 6 * k, C_WHITE);
        if (used) for (int i = 0; i < 14; i++) ui_rect(c, bx + (6 - i * 3) * k, by + (4 - i) * k, k, k, (i & 1) ? C_WHITE : C_CYAN);
    } else {
        for (int y = -7 * k; y <= 7 * k; y++)
            for (int x = -9 * k; x <= 9 * k; x++)
                if (x * x * 49 + y * y * 81 <= 49 * 81 * k * k) px_view(c, bx + 10 * k + x, by + 14 * k + y, C_ORANGE);
    }
}

/* 오른쪽 위의 작은 지도. my_ang은 내가 보는 방향이다(me가 0 이상일 때) */
static void draw_minimap(canvas_t *c, const boss_snap_t *b, const boss_view_t *v, int me, float my_ang)
{
    const int cell = 2 * BIG, dot = BIG, ox = VW - BOSS_MAP * cell - 2, oy = VY + 2;
    boss_charge_fx_t lane;
    ui_rect(c, ox - 1, oy - 1, BOSS_MAP * cell + 2, BOSS_MAP * cell + 2, C_BLACK);
    for (int y = 0; y < BOSS_MAP; y++)
        for (int x = 0; x < BOSS_MAP; x++)
            if (wall[y][x]) ui_rect(c, ox + x * cell, oy + y * cell, cell, cell, C_GRAY2);
    if (boss_view_charge(b, v->cfg, &lane))          /* 돌진이 달려갈 길 */
        ui_line(c, ox + (int)(lane.x0 * (float)cell), oy + (int)(lane.y0 * (float)cell),
                ox + (int)(lane.x1 * (float)cell), oy + (int)(lane.y1 * (float)cell), C_ORANGE);
    ui_rect(c, ox + b->fly.x * cell / BOSS_FIX - dot, oy + b->fly.y * cell / BOSS_FIX - dot, 3 * dot, 3 * dot,
            b->fly.stun ? C_ORANGE : (b->fly.air ? C_YELLOW : C_RED));
    for (int i = 0; i < b->n_players && i < BOSS_PLAYERS; i++) {
        int x = ox + b->p[i].x * cell / BOSS_FIX, y = oy + b->p[i].y * cell / BOSS_FIX;
        float a = i == me ? my_ang : (float)b->p[i].ang * TWO_PI / 65536.0f;
        if (!b->p[i].alive) continue;
        ui_rect(c, x - dot, y - dot, 2 * dot, 2 * dot, i == me ? C_WHITE : pcol_of(i));
        ui_rect(c, x + (int)(cosf(a) * 3.0f * (float)dot), y + (int)(sinf(a) * 3.0f * (float)dot), dot, dot,
                i == me ? C_WHITE : pcol_of(i));
    }
}

/* ---- 글자 ------------------------------------------------------------------------- */
/* 글자열 하나를 한글 줄의 높이에 맞춰 놓는다. 영문만 있는 조각은 한글이 섞인 조각 안의 영문과 같은 높이로
 * 내려서 놓는다. 그린 폭을 돌려준다 */
static int put_text(canvas_t *c, int x, int y, const char *s, color_t col)
{
    ui_text(c, x, ui_text_h(s) > UI_FONT_H ? y : y + UI_KFONT_LATIN_DY, s, col);
    return ui_text_w(s);
}

typedef struct { const char *key, *what; } key_hint_t;

/* 키는 노랗게, 설명은 흰색으로 한 줄에 이어 놓는다. key가 NULL인 항목에서 끝난다. gap은 항목 사이의 간격이고,
 * hi번째 항목(0부터, 없으면 -1)의 설명은 켜져 있다는 뜻으로 하늘색으로 그린다 */
static void put_hints(canvas_t *c, int x, int y, const key_hint_t *h, int gap, int hi)
{
    for (int i = 0; h->key; h++, i++) {
        x += put_text(c, x, y, h->key, C_YELLOW) + 4;
        x += put_text(c, x, y, h->what, i == hi ? C_CYAN : C_TEXT) + gap;
    }
}

/* ---- 초파리 뇌 표시 ------------------------------------------------------------------ */
/* 이름과 막대 하나. 값(0~1)만큼 차고, mark가 0보다 크면 그 자리에 세로줄(기준)을 긋는다 */
static void gauge(canvas_t *c, int x, int y, int w, const char *label, float v, float mark, color_t col)
{
    int lw = put_text(c, x, y, label, C_GRAY3) + 4, bw = w - lw;
    if (bw < 8) return;
    ui_rect(c, x + lw, y + 3, bw, 7, C_GRAY1);
    ui_rect(c, x + lw + 1, y + 4, (int)(clamp01(v) * (float)(bw - 2) + 0.5f), 5, col);
    if (mark > 0.0f) ui_rect(c, x + lw + 1 + (int)(clamp01(mark) * (float)(bw - 3)), y + 2, 1, 9, C_WHITE);
}

/* 3D 화면의 왼쪽 위에 초파리 뇌를 보여 준다. 그림은 미니게임 화면의 뇌 표시와 같다(진짜 뇌이면 뇌 지도).
 * 그 아래의 막대는 보스전에서 뇌가 하는 일을 읽는 법이다.
 *   자극: 참가자가 다가가서 초파리의 눈에 들어가는 다가옴 자극(좌우 가운데 큰 쪽)
 *   도약: 뇌의 달아남 반응. 세로줄(뛰는 기준)을 넘으면 초파리가 뛰어올라 달아난다
 * 자리가 좁으면(배율 1) 이름과 자극 막대를 빼고 도약 막대만 둔다. 차지한 자리의 오른쪽 끝을 돌려준다 */
static int draw_brain_box(canvas_t *c, const boss_snap_t *b, const boss_view_t *v)
{
    static canvas_t *panel;
    static const float zero[BRAIN_GROUP_COUNT];
    const int k = BIG, roomy = VH >= 150, x = 3, w = (BRAIN_PANEL_W + 2) * k, ph = (BRAIN_PANEL_H + 2) * k;
    const float *stim = v->brain_stim ? v->brain_stim : zero, *rate = v->brain_rate;
    int y = VY + 3;
    if (!rate) return 0;
    if (!panel) panel = canvas_new(BRAIN_PANEL_W + 2, BRAIN_PANEL_H + 2);
    if (!panel) return 0;

    ui_rect(c, x - 2, y - 2, w + 4, ph + (roomy ? 13 + 26 : 13) + 4, C_BLACK);
    if (roomy) { put_text(c, x, y, "초파리 뇌", C_CYAN); y += 13; }
    ui_clear(panel, C_BLACK);
    compose_brain_panel(panel, 1, 1, stim, rate, v->brain_map, b->tick / 2);
    canvas_blit_scaled(c, x, y, panel, k);
    y += ph + 1;
    if (roomy) {
        float loom = stim[BR_LOOM_L] > stim[BR_LOOM_R] ? stim[BR_LOOM_L] : stim[BR_LOOM_R];
        gauge(c, x, y, w, "자극", loom, 0.0f, C_CYAN);
        y += 13;
    }
    gauge(c, x, y, w, "도약", rate[BR_ESCAPE], v->takeoff, v->takeoff > 0.0f && rate[BR_ESCAPE] >= v->takeoff ? C_WARN : C_CYAN);
    return x + w + 2;
}

/* ---- 키 안내 ---------------------------------------------------------------------- */
/* 말풍선 상자. core/scenes.c의 말풍선과 같은 모양이다(모서리를 한 픽셀 깎은 검은 상자에 흰 테두리,
 * 아래로 내려오는 꼬리). boss/는 core/를 쓰지 않으므로 여기서 따로 그린다 */
static void speech_box(canvas_t *c, int x, int y, int w, int h, int tail_x)
{
    /* 픽셀 그림으로 보낼 때도 캔버스에 그린다(실제 해상도로 다시 그리는 말풍선은 안에 그린 자판 그림을 덮는다) */
    ui_rect(c, x + 1, y, w - 2, h, C_BLACK);
    ui_rect(c, x, y + 1, w, h - 2, C_BLACK);
    ui_line(c, x + 2, y, x + w - 3, y, C_WHITE);
    ui_line(c, x + 2, y + h - 1, x + w - 3, y + h - 1, C_WHITE);
    ui_line(c, x, y + 2, x, y + h - 3, C_WHITE);
    ui_line(c, x + w - 1, y + 2, x + w - 1, y + h - 3, C_WHITE);
    ui_px(c, x + 1, y + 1, C_WHITE);
    ui_px(c, x + w - 2, y + 1, C_WHITE);
    ui_px(c, x + 1, y + h - 2, C_WHITE);
    ui_px(c, x + w - 2, y + h - 2, C_WHITE);
    for (int k = 0; k < 5; k++) {
        ui_line(c, tail_x + k / 2, y + h - 1 + k, tail_x + 4 - (k + 1) / 2, y + h - 1 + k, C_BLACK);
        ui_px(c, tail_x + k / 2, y + h - 1 + k, C_WHITE);
        ui_px(c, tail_x + 4 - (k + 1) / 2, y + h - 1 + k, C_WHITE);
    }
}

/* 시프봇의 키 안내. 240x134 한 장을 다 쓴다. 보스전이 시작하기 전(서버가 잠깐 기다려 준다)과 H를 눌렀을 때 띄운다.
 * 키를 하는 일에 따라 세 묶음(이동, 공격, 피하기)으로 나눠 키보드 자판 그림으로 보여 주고, 자주 쓰지 않는 키는 아래에
 * 따로 둔다. 안내가 떠 있는 동안 누른 키는 자판이 빛난다(ui/keycap.c). 시프봇이 옆에서 가장 중요한 한마디를 한다.
 * 조작이 바뀌면 여기와 draw_legend, 상태 줄의 숫자, docs/guide.md의 "보스전 조작"을 같이 고친다 */
typedef struct { const char *keys[4]; const char *what; } guide_item_t;

/* 자판들과 그 오른쪽에 하는 일. 오른쪽 끝을 돌려준다 */
static int guide_item(canvas_t *c, int x, int y, const guide_item_t *it, color_t ink, const keycap_press_t *p)
{
    for (int k = 0; k < 4 && it->keys[k]; k++) x += ui_keycap(c, x, y, it->keys[k], p) + 2;
    return x + 1 + put_text(c, x + 1, y + KEYCAP_H - UI_KFONT_H - 1, it->what ? it->what : "", ink);
}

static void draw_guide(canvas_t *c, int intro, int age_ms, const keycap_press_t *p, int pause_can)
{
    static sprite_id_t cat = SPR_MISSING;
    static const char *const head[3] = { "이동", "공격", "피하기" };
    static const int col_x[3] = { 9, 80, 165 };
    /* 이동의 첫 줄은 W 하나를 S 위에 둔다(자판의 생김새대로) */
    static const guide_item_t items[3][3] = {
        { { { "W" }, NULL }, { { "A", "S", "D" }, "걷기" }, { { "마우스" }, "시선" } },
        { { { "클릭" }, "쓰기" }, { { "1", "2", "3", "4" }, "무기" }, { { "F" }, "다음 무기" } },
        { { { "SPACE" }, "점프" }, { { "R" }, "막기" }, { { "SHIFT" }, "살금" } },
    };
    /* 혼자이면(일시 정지를 할 수 있으면) 볼 다른 사람이 없으므로 TAB 관전 자리에 ESC 일시 정지를 둔다. 자리가 좁아
     * 할 일은 "정지"로 줄여 쓴다(ESC 자판이 P보다 넓다. 줄 끝이 말풍선의 오른쪽 236픽셀 안에 들어야 한다) */
    static const guide_item_t misc_all[2][3] = { { { { "H" }, "안내" }, { { "TAB" }, "관전" }, { { "Q" }, "나가기" } },
                                                 { { { "H" }, "안내" }, { { "ESC" }, "정지" }, { { "Q" }, "나가기" } } };
    const guide_item_t *misc = misc_all[pause_can ? 1 : 0];
    const int bx = 4, by = 14, bw = SCREEN_W - 8, bh = 77, row0 = by + 16, pitch = KEYCAP_H + 2;
    const char *right = intro ? "M 소리   곧 시작해요" : "M 소리   H 닫기";      /* M: 효과음을 켜고 끈다 */
    if (cat == SPR_MISSING) cat = ui_sprite_load("sipbot_guide");

    ui_rect(c, 0, 0, SCREEN_W, SCREEN_H, C_BG);
    put_text(c, 8, 1, "보스전 조작", C_YELLOW);
    put_text(c, SCREEN_W - 8 - ui_text_w(right), 1, right, C_CYAN);

    speech_box(c, bx, by, bw, bh, 30);
    for (int g = 0; g < 3; g++) {
        put_text(c, col_x[g], by + 3, head[g], C_YELLOW);
        for (int r = 0; r < 3; r++) {
            int x = col_x[g];
            if (g == 0 && r == 0) x += ui_keycap_w("A") + 2;
            guide_item(c, x, row0 + r * pitch, &items[g][r], C_TEXT, p);
        }
    }

    /* 시프봇은 말풍선 아래 왼쪽에 서고, 그 옆에 덜 쓰는 키와 가장 중요한 한마디를 둔다 */
    int cy = SCREEN_H - ui_sprite_h(cat), frames = ui_sprite_frames(cat), x = 64, ty = by + bh + 1;
    ui_sprite(c, cat, 10, cy, frames > 0 ? (age_ms < 0 ? 0 : age_ms / 300) % frames : 0);
    for (int i = 0; i < 3; i++) x = guide_item(c, x, ty, &misc[i], C_GRAY3, p) + 10;
    put_text(c, 64, ty + KEYCAP_H + 1, "SHIFT 누르는 동안만 살금살금", C_CYAN);
    put_text(c, 64, ty + KEYCAP_H + 13, "Caps Lock은 꺼 두세요", C_TEXT);   /* 켜져 있으면 대소문자가 뒤집혀 거꾸로 된다 */
}

/* 싸우는 동안 3D 화면의 왼쪽 아래에 늘 보이는 짧은 안내. 무기를 고르는 숫자 키는 아래 상태 줄에 적혀 있다.
 * 살금살금(SHIFT를 누른 채 걷는 동안)이면 그 글자가 하늘색이 된다. 오른쪽 끝(166)은 손에 든 무기의 왼쪽 끝보다 안쪽이어야 한다 */
static void draw_legend(canvas_t *c, int sneak)
{
    static const key_hint_t a[] = { { "클릭", "쓰기" }, { "SPACE", "점프" }, { "R", "막기" }, { NULL, NULL } };
    static const key_hint_t b[] = { { "WASD", "이동" }, { "SHIFT", "살금" }, { "H", "안내" }, { NULL, NULL } };     /* 166픽셀 안에 들게 줄였다 */
    ui_rect(c, 0, VY + VH - 29, 166, 29, C_BLACK);
    put_hints(c, 3, VY + VH - 27, a, 8, -1);
    put_hints(c, 3, VY + VH - 14, b, 8, sneak ? 1 : -1);     /* 살금살금이 둘째다 */
}

/* ---- 상태 줄, 결과 ------------------------------------------------------------------- */
static void draw_bars(canvas_t *c, const boss_snap_t *b, const boss_view_t *v, int eye)
{
    static const char *item_name[BOSS_ITEMS] = { "파리채", "스프레이", "끈끈이", "먹이" };
    char line[64];
    int bar_w = CW - 42 - 76;                                    /* 초파리 체력 막대. 화면이 넓으면 길어진다 */
    ui_rect(c, 0, 0, CW, VY, C_BLACK);
    ui_rect(c, 0, VY + VH, CW, CH - VY - VH, C_BLACK);
    ui_text(c, 2, 1, "초파리", C_TEXT);
    ui_rect(c, 42, 4, bar_w, 6, C_GRAY1);
    ui_rect(c, 43, 5, b->fly.hp_max > 0 ? (bar_w - 2) * b->fly.hp / b->fly.hp_max : 0, 4, C_RED);
    snprintf(line, sizeof line, "%d/%d", b->fly.hp, b->fly.hp_max);
    ui_text(c, 42 + bar_w + 4, 3, line, C_TEXT);
    snprintf(line, sizeof line, "%d", b->ticks_left / 20);
    ui_text(c, CW - 2 - ui_text_w(line), 3, line, b->ticks_left < 600 ? C_WARN : C_TEXT);

    int y = VY + VH + 2;
    if (eye < 0 || !b->p[eye].alive) { ui_text(c, 2, y, "모두 쓰러졌어요", C_GRAY3); return; }
    if (eye != v->me) {
        snprintf(line, sizeof line, "관전 %.10s   Tab 다른 사람", v->name[eye] ? v->name[eye] : "");
        ui_text(c, 2, y, line, pcol_of(eye));
        return;
    }
    /* 체력(빨간 칸), 그리고 무기 셋. 이름 앞의 숫자가 그 무기를 고르는 키다 */
    int hp = b->p[eye].hp < 5 ? b->p[eye].hp : 5;
    for (int k = 0; k < hp; k++) ui_rect(c, 2 + k * 8, y + 3, 6, 6, C_BAD);
    int x = 2 + (hp > 3 ? hp : 3) * 8 + 4;
    for (int k = 0; k < BOSS_ITEMS; k++) {
        const char key[2] = { (char)('1' + k), '\0' };               /* 무기 k를 고르는 키는 SK_1 + k다 */
        int on = k == b->p[eye].item;
        /* 남은 수는 고른 무기에만 적는다(넷을 다 적으면 좁은 화면에서 넘친다) */
        int left = k == BOSS_SPRAY ? b->p[eye].ammo : (k == BOSS_TRAP ? b->p[eye].traps : b->p[eye].baits);
        if (on && k != BOSS_SWATTER) snprintf(line, sizeof line, "%s %d", item_name[k], left);
        else snprintf(line, sizeof line, "%s", item_name[k]);
        x += put_text(c, x, y, key, on ? C_WHITE : C_GRAY3) + 2;
        x += put_text(c, x, y, line, on ? C_YELLOW : C_GRAY2) + 4;
    }
}


#define TWO_PI_F 6.2831853f

/* ---- 끝 연출의 공용 수 ----
 * 폭죽: FW_BURSTS발이 FW_GAP초 간격으로 터진다. 한 발은 FW_PARTS개의 불티가 둥글게 퍼지며 떨어지고 FW_LIFE초에 꺼진다.
 * 자리와 색은 발 번호로 정한다(그릴 때마다 같다).
 * 졌을 때: 화면이 가라앉고 "졌어요..."가 위에서 조용히 내려앉는다(boss_view_lose_rise). 픽셀 그림(boss_view_hd.c)과 같은 때를 쓴다 */
#define FW_BURSTS 9
#define FW_GAP    0.32f
#define FW_PARTS  28
#define FW_LIFE   1.1f
#define LOSE_WORD "졌어요..."

static float fx_hash(int a, int b)
{
    uint32_t h = (uint32_t)a * 374761393u + (uint32_t)b * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 0xffffu) / 65535.0f;
}

/* 폭죽(이겼을 때). 불티를 점으로 찍는다 */
static void draw_fireworks(canvas_t *c, float t)
{
    static const color_t pal[5] = { C_YELLOW, C_PINK, C_CYAN, C_GOOD, C_WHITE };
    for (int k = 0; k < FW_BURSTS; k++) {
        float tau = t - (float)k * FW_GAP;
        if (tau < 0.0f || tau > FW_LIFE) continue;
        float cx = (float)VW * (0.12f + 0.76f * fx_hash(k, 1)), cy = (float)VY + (float)VH * (0.08f + 0.36f * fx_hash(k, 2));
        float sp = (float)VW * (0.16f + 0.10f * fx_hash(k, 3));
        color_t col = tau > FW_LIFE * 0.7f ? C_GRAY3 : pal[(int)(fx_hash(k, 4) * 4.99f)];
        for (int i = 0; i < FW_PARTS; i++) {
            float a = TWO_PI_F * (float)i / FW_PARTS, v = sp * (0.75f + 0.25f * fx_hash(k, i + 50));
            float d = v * tau * (1.0f - 0.35f * tau);
            int x = (int)(cx + cosf(a) * d), y = (int)(cy + sinf(a) * d + (float)VH * 0.15f * tau * tau);
            if (y >= VY && y < VY + VH) ui_rect(c, x, y, BIG, BIG, col);
        }
    }
}

/* 졌을 때: 화면을 한 칸 건너 하나씩 검게 칠해 가라앉히고(아래가 비친다), "졌어요..."를 윤곽선 큰 글자로 위에서 내려앉힌다.
 * 글자는 작은 캔버스에 윤곽선과 함께 그린 뒤 키워 놓는다. 아래쪽의 결과 상자(높이 44) 위에 들어간다 */
static void draw_lose(canvas_t *c, int ms)
{
    for (int y = VY; y < VY + VH; y++)
        for (int x = (y & 1); x < VW; x += 2) ui_px(c, x, y, C_BLACK);
    int rise = boss_view_lose_rise(ms);
    if (rise < 0) return;
    int tw = ui_text_w(LOSE_WORD), th = ui_text_h(LOSE_WORD);
    canvas_t *w = canvas_new(tw + 2, th + 2);
    if (!w) return;
    ui_clear(w, C_NONE);                             /* 글자 밖은 비워 둔다(아래가 비친다) */
    for (int dy = -1; dy <= 1; dy++)                 /* 윤곽선: 검은 글자를 여덟 방향으로 한 칸씩 */
        for (int dx = -1; dx <= 1; dx++)
            if (dx || dy) ui_text(w, 1 + dx, 1 + dy, LOSE_WORD, C_BLACK);
    ui_text(w, 1, 1, LOSE_WORD, C_GRAY3);
    int k = 2 * BIG, gh = (th + 2) * k, room = VH - 52;
    int y = VY + (room - gh) / 2 - rise * (gh / 2) / 1000;
    if (y < VY) y = VY;                              /* 위 상태 줄을 덮지 않는다 */
    canvas_blit_scaled(c, (VW - (tw + 2) * k) / 2, y, w, k);
    canvas_free(w);
}

/* 보스전이 끝났으면 결과를 알린다: 이기면 폭죽, 지면 가라앉은 화면과 "졌어요...". 서버는 끝난 상태를 잠깐 그대로 둔 뒤 랭킹으로 넘어간다 */
static void draw_outcome(canvas_t *c, const boss_snap_t *b, int end_ms)
{
    if (b->outcome == BOSS_GOING) return;
    if (boss_view_finisher(b) != BOSS_FINISH_NONE) end_ms -= BOSS_FINISH_MS;      /* 결정타: 멈춘 장면을 먼저 */
    if (end_ms < 0) return;
    float t = (float)end_ms / 1000.0f;
    int win = b->outcome == BOSS_PLAYERS_WIN, alive = 0;
    if (win) draw_fireworks(c, t);
    else draw_lose(c, end_ms);
    for (int i = 0; i < b->n_players && i < BOSS_PLAYERS; i++) alive += b->p[i].alive;
    const char *head = win ? "초파리를 잡았어요!" : (alive ? "시간이 다 됐어요" : "모두 쓰러졌어요");
    const char *sub  = win ? "살아남은 사람은 점수를 더 받아요" : "초파리가 이겼어요";
    color_t col = win ? C_GOOD : C_BAD;
    int hw = ui_text_w(head), sw = ui_text_w(sub);
    /* 위쪽의 작은 지도와 뇌 표시를 가리지 않게 화면의 아래쪽 절반에 놓는다 */
    int bw = (hw > sw ? hw : sw) + 24, bh = 44, bx = (VW - bw) / 2, by = win ? VY + VH / 2 + 2 : VY + VH - bh - 4;
    ui_rect(c, bx - 1, by - 1, bw + 2, bh + 2, col);
    ui_rect(c, bx, by, bw, bh, C_BLACK);
    ui_text(c, (VW - hw) / 2, by + 8, head, col);
    ui_text(c, (VW - sw) / 2, by + 26, sub, C_TEXT);
}

/* 3D 화면 위에 얹는 것: 손에 든 무기, 가운데 표시, 작은 지도, 뇌 표시, 짧은 키 안내, 알림, 상태 줄, 결과.
 * 얹는 면의 좌표로 그린다(set_view를 얹는 면의 크기로 부른 뒤). eye_ang은 지금 보는 눈의 방향이다 */
static void draw_overlay(canvas_t *c, const boss_snap_t *b, const boss_view_t *v, int eye, float eye_ang)
{
    if (eye < 0) {                                   /* 볼 사람이 없다: 지도와 뇌만 */
        ui_rect(c, 0, VY, VW, VH, C_BG);
        draw_minimap(c, b, v, -1, 0.0f);
        draw_brain_box(c, b, v);
        draw_bars(c, b, v, eye);
        draw_outcome(c, b, v->end_ms);
        return;
    }
    if (eye == v->me && b->p[eye].alive) {
        /* 가운데 표시. 방금 맞혔으면 빨갛고, 살금살금이 켜져 있으면 하늘색이다 */
        const int a = 3 * BIG, cx = VW / 2, cy = VY + VH / 2;
        color_t col = v->hit_ms >= 0 && v->hit_ms < 250 ? C_RED : (b->p[eye].sneak ? C_CYAN : C_WHITE);
        draw_weapon(c, b, v, eye);
        ui_rect(c, cx - a, cy, 2 * a + BIG, BIG, col);
        ui_rect(c, cx, cy - a, BIG, 2 * a + BIG, col);
    }
    draw_minimap(c, b, v, eye, eye_ang);
    int left = draw_brain_box(c, b, v), right = VW - BOSS_MAP * 2 * BIG - 6;
    if (eye == v->me && b->p[eye].alive && b->outcome == BOSS_GOING) draw_legend(c, b->p[eye].sneak);

    /* 알림: 내가 맞았다(테두리), 돌진이 나를 겨눈다, 날갯짓, 끈끈이에 붙었다 */
    if (v->hurt_ms >= 0 && v->hurt_ms < 300) {
        const int t = 3 * BIG;
        ui_rect(c, 0, VY, VW, t, C_RED); ui_rect(c, 0, VY + VH - t, VW, t, C_RED);
        ui_rect(c, 0, VY, t, VH, C_RED); ui_rect(c, VW - t, VY, t, VH, C_RED);
    }
    const char *note = NULL;
    color_t note_col = C_WARN;
    if (b->fly.windup && b->fly.target == eye) { note = "돌진! R 막기 SPACE 점프"; note_col = C_RED; }
    else if (v->block_ms >= 0 && v->block_ms < 700) { note = "막았다!"; note_col = C_GOOD; }
    else if (v->dodge_ms >= 0 && v->dodge_ms < 700) { note = "뛰어넘었다!"; note_col = C_GOOD; }
    else if (v->wave_ms >= 0 && v->wave_ms < 500) note = "날갯짓!";
    else if (b->fly.feeding) { note = "먹고 있다! SHIFT 살금살금"; note_col = C_GOOD; }
    else if (b->fly.stun) note = "붙었다! 지금이다";
    else if (b->fly.air) note = "달아났다! SHIFT 살금살금";
    if (note && b->outcome == BOSS_GOING) {             /* 가운데에 놓되, 왼쪽의 뇌 표시와 오른쪽의 작은 지도를 피한다 */
        int w = ui_text_w(note), x = (VW - w) / 2;
        if (x + w > right) x = right - w;
        if (x < left + 2) x = left + 2;
        ui_rect(c, x - 2, VY + 3, w + 4, 14, C_BLACK);
        ui_text(c, x, VY + 4, note, note_col);
    }
    draw_bars(c, b, v, eye);
    draw_outcome(c, b, v->end_ms);
}

/* 채운 타원 */
static void fill_oval(canvas_t *c, float cx, float cy, float rx, float ry, color_t col)
{
    for (int y = (int)(cy - ry); y <= (int)(cy + ry); y++)
        for (int x = (int)(cx - rx); x <= (int)(cx + rx); x++) {
            float dx = ((float)x - cx) / rx, dy = ((float)y - cy) / ry;
            if (dx * dx + dy * dy <= 1.0f) ui_px(c, x, y, col);
        }
}

/* 보스전이 시작하기 전의 등장 컷(240x134). 픽셀 그림으로 보낼 때는 boss_view_warning_hd(boss_intro_hd.c)가 따로 그린다 */
static void draw_warning(canvas_t *c, int age_ms, int hp, int phase2)
{
    float t = (float)age_ms / 1000.0f, s = 0.35f + 0.65f * (t < 1.6f ? t / 1.6f : 1.0f), cx = SCREEN_W * 0.5f, cy = SCREEN_H * 0.60f;
    int blink = (int)(t * 5.0f) & 1, off = (int)(t * 40.0f);
    ui_rect(c, 0, 0, SCREEN_W, SCREEN_H, blink ? CX_MAROON : C_BLACK);
    for (int side = -1; side <= 1; side += 2) {      /* 날개와 다리 */
        fill_oval(c, cx + (float)side * 22.0f * s, cy - 9.0f * s, 24.0f * s, 9.0f * s, C_GRAY1);
        for (int k = 0; k < 3; k++)
            ui_line(c, (int)cx, (int)(cy + (float)(k * 5 - 2) * s), (int)(cx + (float)side * (18.0f + 3.0f * (float)k) * s),
                    (int)(cy + (float)(k * 8 + 9) * s), C_BLACK);
    }
    fill_oval(c, cx, cy + 4.0f * s, 13.0f * s, 18.0f * s, CX_SLATE);         /* 검은 바탕에서도 보이게 어두운 남회색 */
    fill_oval(c, cx, cy - 17.0f * s, 11.0f * s, 8.0f * s, CX_SLATE);
    fill_oval(c, cx - 8.0f * s, cy - 19.0f * s, 5.0f * s, 6.0f * s, C_RED);
    fill_oval(c, cx + 8.0f * s, cy - 19.0f * s, 5.0f * s, 6.0f * s, C_RED);
    for (int band = 0; band < 2; band++) {           /* 위아래의 경고 띠: 노랑과 검정 사선이 흐른다 */
        int y0 = band ? SCREEN_H - 14 : 4;
        for (int y = y0; y < y0 + 9; y++)
            for (int x = 0; x < SCREEN_W; x++) ui_px(c, x, y, ((x + y + (band ? -off : off)) / 5) & 1 ? C_YELLOW : C_BLACK);
    }
    compose_shout(c, SCREEN_W / 2, 16, SCREEN_W - 8, "WARNING", blink ? C_WHITE : C_RED);
    const char *sub = phase2 ? "보스전 2페이즈: 3D 싸움" : "거대 초파리 출현!";
    ui_text(c, (SCREEN_W - ui_text_w(sub)) / 2, 42, sub, C_TEXT);
    float fill = t < 0.5f ? 0.0f : (t > 1.7f ? 1.0f : (t - 0.5f) / 1.2f);   /* 초파리 체력 막대가 차오른다 */
    char line[32];
    snprintf(line, sizeof line, "HP %d", (int)((float)hp * fill + 0.5f));
    ui_rect(c, 60, SCREEN_H - 26, 120, 6, C_GRAY1);
    ui_rect(c, 60, SCREEN_H - 26, (int)(120.0f * fill), 6, C_RED);
    ui_text(c, 184, SCREEN_H - 28, line, C_TEXT);
}

/* ---- 맵 뽑기 ---- */
float boss_view_slot(int ms, int arena)
{
    float total = (float)(BOSS_VIEW_SLOT_TURNS * BOSS_ARENAS + ((arena % BOSS_ARENAS) + BOSS_ARENAS) % BOSS_ARENAS);
    float u = ms <= 0 ? 0.0f : (ms >= BOSS_VIEW_SLOT_STOP_MS ? 1.0f : (float)ms / (float)BOSS_VIEW_SLOT_STOP_MS);
    float k = 1.0f - u;
    return total * (1.0f - k * k * k);               /* 처음 빠르기가 끝까지의 세 배인 셈이다(점점 느려진다) */
}

int boss_view_slot_card(float pos)
{
    int i = (int)floorf(pos + 0.5f) % BOSS_ARENAS;
    return i < 0 ? i + BOSS_ARENAS : i;
}

const char *boss_view_arena_name(int arena)
{
    static const char *const name[BOSS_ARENAS] = { "IT대학 강의실", "일청담 광장", "밤의 실습실" };
    return name[((arena % BOSS_ARENAS) + BOSS_ARENAS) % BOSS_ARENAS];
}

/* 글자 칸의 맵 뽑기(240x134): 가운데 칸에 맵 이름이 돌다가 멈춘다. 칸의 색은 그 맵의 대표 색 */
static void draw_slot(canvas_t *c, int ms, int arena)
{
    static const color_t card_col[BOSS_ARENAS] = { CX_CLAY, C_GREEN, C_BLUE };
    float pos = boss_view_slot(ms, arena);
    int stop = ms >= BOSS_VIEW_SLOT_STOP_MS, ch = 30, cy = SCREEN_H / 2 - ch / 2 + 6;
    ui_rect(c, 0, 0, SCREEN_W, SCREEN_H, C_BG);
    const char *title = "결전 장소는?";
    ui_text(c, (SCREEN_W - ui_text_w(title)) / 2, 14, title, C_YELLOW);
    for (int k = -1; k <= 1; k++) {                  /* 가운데 카드와 위아래 이웃 */
        int i = (int)floorf(pos) + k, card = ((i % BOSS_ARENAS) + BOSS_ARENAS) % BOSS_ARENAS;
        int y = cy + (int)lroundf(((float)i - pos) * (float)(ch + 6));
        if (y + ch < cy - ch / 2 || y > cy + ch + ch / 2) continue;
        ui_rect(c, 50, y, SCREEN_W - 100, ch, card_col[card]);
        const char *nm = boss_view_arena_name(card);
        ui_text(c, (SCREEN_W - ui_text_w(nm)) / 2, y + ch / 2 - 6, nm, C_WHITE);
    }
    ui_rect(c, 0, 0, SCREEN_W, cy - ch / 2 - 4, C_BG);   /* 돌림판의 창 밖은 가린다 */
    ui_rect(c, 0, cy + ch + ch / 2 + 4, SCREEN_W, SCREEN_H - (cy + ch + ch / 2 + 4), C_BG);
    ui_text(c, (SCREEN_W - ui_text_w(title)) / 2, 14, title, C_YELLOW);
    for (int k = 0; k < 2; k++) ui_rect(c, 44, cy - 2 + k * (ch + 2), SCREEN_W - 88, 2, stop ? C_YELLOW : C_GRAY3);
    if (stop) {
        const char *nm = boss_view_arena_name(arena);
        ui_text(c, (SCREEN_W - ui_text_w(nm)) / 2, SCREEN_H - 30, nm, C_YELLOW);
    }
}

void boss_view_draw(canvas_t *full, const boss_snap_t *b, const boss_view_t *v)
{
    static canvas_t *card;                           /* 시프봇의 키 안내를 그리는 240x134 */
    static canvas_t *over;                           /* 얹는 면. 화면과 크기가 다를 때(hud가 2일 때)만 쓴다 */
    int W = ui_width(full), H = ui_height(full), eye = -1, scale = W / SCREEN_W;
    if (scale < 1) scale = 1;
    if (scale > PRESENT_MAX_SCALE) scale = PRESENT_MAX_SCALE;
    int hud = scale >= 3 ? 2 : 1;
    if (!have_map) load_map();
    fly_die_ms = boss_view_die_ms(b, v->end_ms);
    seat_v = v;
    arena_now = b->arena % BOSS_ARENAS;

    /* 시프봇의 키 안내는 다른 장면들처럼 240x134 한 장을 화면 크기로 키워 보여 준다. tick 0: 아직 시작하지 않았다 */
    if (b->outcome == BOSS_GOING && (v->help || b->tick == 0)) {
        int warn = b->tick == 0 && !v->help && v->age_ms < BOSS_VIEW_WARN_MS;     /* 처음 2초는 등장 컷 */
        int slot = warn && v->age_ms < 0;                                           /* 그 앞은 맵 뽑기 */
        if (scale == 1) {
            if (slot) draw_slot(full, v->age_ms + BOSS_SLOT_MS, b->arena);
            else if (warn) draw_warning(full, v->age_ms, b->fly.hp, v->phase2);
            else draw_guide(full, b->tick == 0, v->age_ms, &v->keys, v->pause_can);
            return;
        }
        if (!card) card = canvas_new(SCREEN_W, SCREEN_H);
        if (!card) return;
        if (slot) draw_slot(card, v->age_ms + BOSS_SLOT_MS, b->arena);
        else if (warn) draw_warning(card, v->age_ms, b->fly.hp, v->phase2);
        else draw_guide(card, b->tick == 0, v->age_ms, &v->keys, v->pause_can);
        canvas_blit_scaled(full, 0, 0, card, scale);
        return;
    }

    eye = boss_view_eye(b, v);
    int fin = v->end_ms >= 0 ? boss_view_finisher(b) : BOSS_FINISH_NONE;

    float eye_ang = 0.0f;
    ui_clear(full, C_BLACK);
    if (eye >= 0) {
        float px = (float)b->p[eye].x / BOSS_FIX, py = (float)b->p[eye].y / BOSS_FIX;
        /* 내 눈이면 마우스로 돌린 방향을 쓴다. 서버가 알려 준 방향은 한두 틱 늦다 */
        eye_ang = (float)(eye == v->me && v->look_on ? v->look_ang : b->p[eye].ang) * TWO_PI / 65536.0f;
        EZ = BOSS_VIEW_EYE_H + (eye == v->me && v->z_on ? v->z : (float)b->p[eye].z / 100.0f);      /* 뛰어오른 만큼 올라간다 */
        set_view(W, H, hud);
        if (fin != BOSS_FINISH_NONE) {               /* 결정타: 벽과 바닥을 단색으로 바꿔 초파리와 사람만 남긴다 */
            ui_rect(full, 0, VY, VW, VH, fin == BOSS_FINISH_BLOW ? CX_SLATE : CX_MAROON);
            for (int x = 0; x < VW; x++) zbuf[x] = 1e9f;
        } else {
            draw_walls(full, px, py, cosf(eye_ang), sinf(eye_ang));
        }
        draw_things(full, b, eye, px, py, cosf(eye_ang), sinf(eye_ang));
    }
    if (hud == 1) {
        set_view(W, H, 1);
        draw_overlay(full, b, v, eye, eye_ang);
        return;
    }
    int ow = W / hud, oh = H / hud;
    if (over && (ui_width(over) != ow || ui_height(over) != oh)) { canvas_free(over); over = NULL; }
    if (!over) over = canvas_new(ow, oh);
    if (!over) return;
    ui_clear(over, C_NONE);
    set_view(ow, oh, 1);
    draw_overlay(over, b, v, eye, eye_ang);
    canvas_blit_scaled(full, 0, 0, over, hud);
}
