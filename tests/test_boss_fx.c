/* 보스전 연출에서 계산만 하는 곳을 본다(boss/boss_view.c의 boss_view_* 와 ui/fx_wipe.c).
 *   - 돌진 예고: 겨누는 동안과 달리는 동안에만 있다. 띠는 초파리의 자리에서 보는 방향으로 돌진이 실제로 가는 길이
 *     (boss_charge_reach)만큼이고, 너비는 부딪히는 거리다. 겨누기가 지난 정도는 처음 0, 절반이면 0.5, 달리면 1이다
 *   - 날갯짓 예고: 날갯짓까지 BOSS_VIEW_WAVE_WARN틱 안이고 초파리가 붙거나 떠 있지 않을 때만 남은 틱을 준다
 *   - 등장 컷: 1페이즈(추격)를 거쳐 온 3D 싸움이면 WARNING 밑의 한 줄만 다르다("보스전 2페이즈")
 *   - 결정타: 초파리를 쓰러뜨린 것과 모두 쓰러진 것만이다(시간이 다 된 것, 아직 싸우는 것은 아니다)
 *   - 모두 쓰러졌을 때 볼 눈: 내가 참가자였으면 내 눈, 관전자면 마지막에 쓰러진 사람의 눈
 *   - 졌을 때의 큰 글자: 처음 잠깐은 화면만 어두워지고, 그 뒤 위에서 내려와 제자리에 앉는다(빨리 내려오다 천천히,
 *     되튀지 않는다). 앉은 뒤에는 그림이 바뀌지 않는다(시간 초과와 모두 쓰러짐 둘 다)
 *   - 보스전에 들어갈 때의 넘김: 단계마다 화면이 가운데로 줄어들고 끝에는 다 검다. 바깥은 검고 가운데는 원래 그림이다
 *   - 파리채 휘두름: 오른쪽 위에서 시작해 왼쪽으로만 가며 왼쪽 아래를 지난 뒤 제자리로 돌아온다. 가운데를 지나는 틱은
 *     서버가 맞힘을 정해 보내는 틱(0틱) 하나이고, 전체가 쿨다운 안이며, 손잡이 끝은 화면 밖에 있다
 *   - 초파리가 쓰러지는 모션: 처음엔 서 있고, 한 번 높이 뛰어올라 도는 각도가 한 방향으로만 늘어 반 바퀴에서 멈추고,
 *     끝엔 바닥 위에 배를 위로 한 채 다리를 오므리고 멈춘다. 끝난 뒤로는 값이 그대로이고, 높이는 바닥 아래로
 *     내려가지 않는다. 끈끈이에 붙어 있었으면 낮게 뛴다. 결정타로 이겼을 때만 있다(지면 없다)
 *   - 머리 속 뇌의 빛: 자극과 반응이 클수록 밝고, 센 쪽 반이 더 밝고, 명령 뉴런이 새로 발화한 틱에만 번쩍인다 */
#include "boss/boss_view.h"
#include "ui/fx_wipe.h"
#include "ui/hd.h"
#include "t.h"

#include <math.h>
#include <string.h>

static boss_state_t S;
static boss_cfg_t C;

static void fresh(boss_snap_t *b, int n)
{
    int lives[3] = { 3, 3, 3 };
    boss_cfg_default(&C);
    boss_init(&S, &C, 7, n, lives);
    boss_snapshot(&S, b);
}

static void place_fly(boss_snap_t *b, float x, float y, float ang)
{
    b->fly.x = (int16_t)(x * BOSS_FIX);
    b->fly.y = (int16_t)(y * BOSS_FIX);
    b->fly.ang = (uint16_t)((int)(ang / 6.2831853f * 65536.0f) & 0xffff);
}

static void charge(void)
{
    boss_snap_t b;
    boss_charge_fx_t fx;
    fresh(&b, 1);
    place_fly(&b, 8.5f, 4.0f, 1.5707963f);                       /* 아래(+y)를 본다 */
    T_EQ_INT(boss_view_charge(&b, &C, &fx), 0);                  /* 겨누지도 달리지도 않는다 */

    b.fly.windup = (uint8_t)C.charge_windup;                     /* 겨누기 시작 */
    b.fly.target = 0;
    T_EQ_INT(boss_view_charge(&b, &C, &fx), 1);
    T_EQ_INT(fx.running, 0);
    T_CHECK(fabsf(fx.ready) < 1e-4f);
    T_CHECK(fabsf(fx.x0 - 8.5f) < 0.01f && fabsf(fx.y0 - 4.0f) < 0.01f);
    float full = C.charge_speed * (float)C.charge_ticks;
    float want = boss_charge_reach(&S, 8.5f, 4.0f, 1.5707963f, full);
    T_CHECK(fabsf(fx.x1 - 8.5f) < 0.02f && fabsf(fx.y1 - (4.0f + want)) < 0.02f);
    T_CHECK(fabsf(fx.half - (C.fly_radius + C.player_radius)) < 1e-4f);

    b.fly.windup = (uint8_t)(C.charge_windup / 2);
    boss_view_charge(&b, &C, &fx);
    T_CHECK(fabsf(fx.ready - 0.5f) < 0.01f);

    /* 달리는 중: 남은 틱만큼만 간다. 벽 가까이면 벽 앞에서 끝난다 */
    b.fly.windup = 0;
    b.fly.charging = 4;
    T_EQ_INT(boss_view_charge(&b, &C, &fx), 1);
    T_EQ_INT(fx.running, 1);
    T_CHECK(fabsf(fx.ready - 1.0f) < 1e-4f);
    T_CHECK(fabsf(fx.y1 - (4.0f + 4.0f * C.charge_speed)) < 0.02f);
    place_fly(&b, 8.5f, 15.0f, 1.5707963f);
    b.fly.charging = (uint8_t)C.charge_ticks;
    boss_view_charge(&b, &C, &fx);
    T_CHECK(fx.y1 < 16.45f && fx.y1 > 15.9f);                    /* 아래 벽(y 17)에 몸(0.6)이 닿기 전 */

    /* 끈끈이에 붙었거나 쓰러졌으면 예고가 없다 */
    b.fly.stun = 30;
    T_EQ_INT(boss_view_charge(&b, &C, &fx), 0);
    b.fly.stun = 0;
    b.fly.hp = 0;
    T_EQ_INT(boss_view_charge(&b, &C, &fx), 0);
    /* 설정이 없으면 기본값으로 센다 */
    b.fly.hp = 10;
    T_EQ_INT(boss_view_charge(&b, NULL, &fx), 1);
}

static void wave(void)
{
    boss_snap_t b;
    fresh(&b, 1);
    b.fly.wave_in = 200;
    T_EQ_INT(boss_view_wave_warn(&b), -1);
    b.fly.wave_in = BOSS_VIEW_WAVE_WARN;
    T_EQ_INT(boss_view_wave_warn(&b), BOSS_VIEW_WAVE_WARN);
    b.fly.wave_in = 3;
    T_EQ_INT(boss_view_wave_warn(&b), 3);
    b.fly.stun = 10;                                              /* 붙어 있으면 날갯짓까지의 시계가 서 있다 */
    T_EQ_INT(boss_view_wave_warn(&b), -1);
    b.fly.stun = 0;
    b.fly.air = 5;                                                /* 떠 있어도 */
    T_EQ_INT(boss_view_wave_warn(&b), -1);
}

/* 등장 컷: 1페이즈(추격)를 거쳐 왔으면 WARNING 밑의 한 줄만 다르다("보스전 2페이즈"). 그 줄이 뜨기 전에는 같은 그림이다 */
static void warning_phase2(void)
{
    const int w = 240 * 4, h = 134 * 4;
    image_t *a = image_new(w, h), *p = image_new(w, h);
    T_CHECK(a != NULL && p != NULL);
    if (!a || !p) { image_free(a); image_free(p); return; }
    boss_view_warning_hd(a, 100, 60, 0);
    boss_view_warning_hd(p, 100, 60, 1);
    T_CHECK(memcmp(a->px, p->px, (size_t)w * h * 3) == 0);       /* 0.1초: 아직 글자가 없다 */
    boss_view_warning_hd(a, 1500, 60, 0);
    boss_view_warning_hd(p, 1500, 60, 1);
    T_CHECK(memcmp(a->px, p->px, (size_t)w * h * 3) != 0);       /* 1.5초: 한 줄이 다르다 */
    image_free(a);
    image_free(p);
}

static void finisher(void)
{
    boss_snap_t b;
    fresh(&b, 2);
    T_EQ_INT(boss_view_finisher(&b), BOSS_FINISH_NONE);
    b.outcome = BOSS_PLAYERS_WIN;
    b.fly.hp = 0;
    T_EQ_INT(boss_view_finisher(&b), BOSS_FINISH_BLOW);
    b.outcome = BOSS_FLY_WINS;                                    /* 시간이 다 됐다: 살아 있는 사람이 있다 */
    b.fly.hp = 30;
    T_EQ_INT(boss_view_finisher(&b), BOSS_FINISH_NONE);
    b.p[0].alive = b.p[1].alive = 0;                              /* 모두 쓰러졌다 */
    T_EQ_INT(boss_view_finisher(&b), BOSS_FINISH_WIPE);
}

static void eye(void)
{
    boss_snap_t b;
    boss_view_t v;
    fresh(&b, 3);
    memset(&v, 0, sizeof v);
    v.me = 1;
    T_EQ_INT(boss_view_eye(&b, &v), 1);                           /* 살아 있으면 내 눈 */
    b.p[1].alive = 0;
    v.watch = 2;
    T_EQ_INT(boss_view_eye(&b, &v), 2);                           /* 쓰러졌으면 고른 사람부터 살아 있는 사람 */
    b.p[0].alive = b.p[2].alive = 0;
    b.outcome = BOSS_FLY_WINS;
    T_EQ_INT(boss_view_eye(&b, &v), 1);                           /* 모두 쓰러졌다: 내 눈으로 마지막 순간을 본다 */
    v.me = -1;                                                    /* 관전자: 마지막에 쓰러진 사람 */
    b.n_ev = 1;
    b.ev[0] = (boss_event_t){ BOSS_EV_DEATH, 2, 0, 0 };
    T_EQ_INT(boss_view_eye(&b, &v), 2);
    b.n_ev = 0;                                                   /* 사건을 놓쳤으면 고른 사람 */
    v.watch = 0;
    T_EQ_INT(boss_view_eye(&b, &v), 0);
    b.outcome = BOSS_GOING;                                       /* 아직 끝나지 않았는데 아무도 없다: 볼 눈이 없다 */
    T_EQ_INT(boss_view_eye(&b, &v), -1);
}

/* 진 화면을 그림으로 그린다. wipe면 모두 쓰러졌다(결정타 정지 뒤로 ms), 아니면 시간이 다 됐다 */
static void lose_frame(image_t *im, int wipe, int ms)
{
    boss_snap_t b;
    boss_view_t v;
    fresh(&b, 2);
    memset(&v, 0, sizeof v);
    v.me = 0;
    v.hit_ms = v.hurt_ms = v.wave_ms = v.block_ms = v.dodge_ms = -1;
    v.age_ms = 60000;
    v.cfg = &C;
    b.outcome = BOSS_FLY_WINS;
    b.ticks_left = 0;
    if (wipe) b.p[0].alive = b.p[1].alive = 0;
    v.end_ms = (wipe ? BOSS_FINISH_MS : 0) + ms;
    boss_view_draw_hd(im, &b, &v);
}

static void lose_drop(void)
{
    T_EQ_INT(boss_view_lose_rise(-1), -1);                        /* 아직 글자가 없다 */
    T_EQ_INT(boss_view_lose_rise(BOSS_LOSE_WAIT - 1), -1);
    T_EQ_INT(boss_view_lose_rise(BOSS_LOSE_WAIT), 1000);          /* 맨 위에서 나타난다 */
    int last = 1000;
    for (int ms = BOSS_LOSE_WAIT; ms <= BOSS_LOSE_SETTLE; ms += 10) {   /* 내려오기만 한다 */
        int r = boss_view_lose_rise(ms);
        T_CHECK(r >= 0 && r <= last);
        last = r;
    }
    T_CHECK(boss_view_lose_rise((BOSS_LOSE_WAIT + BOSS_LOSE_SETTLE) / 2) < 300);   /* 빨리 내려오다 천천히 앉는다 */
    T_EQ_INT(boss_view_lose_rise(BOSS_LOSE_SETTLE), 0);
    T_EQ_INT(boss_view_lose_rise(BOSS_LOSE_SETTLE + 60000), 0);

    const int w = 240 * 2, h = 134 * 2;
    image_t *a = image_new(w, h), *p = image_new(w, h);
    T_CHECK(a != NULL && p != NULL);
    if (!a || !p) { image_free(a); image_free(p); return; }
    for (int wipe = 0; wipe < 2; wipe++) {
        lose_frame(a, wipe, BOSS_LOSE_SETTLE);
        lose_frame(p, wipe, BOSS_LOSE_SETTLE + 4000);
        T_CHECK(memcmp(a->px, p->px, (size_t)w * h * 3) == 0);   /* 앉은 뒤로는 그대로다 */
        lose_frame(p, wipe, (BOSS_LOSE_WAIT + BOSS_LOSE_SETTLE) / 2);
        T_CHECK(memcmp(a->px, p->px, (size_t)w * h * 3) != 0);   /* 내려오는 중에는 다르다 */
    }
    image_free(a);
    image_free(p);
}

static void shrink(void)
{
    T_CHECK(fx_shrink_scale(-1) < 0.0f);
    T_CHECK(fx_shrink_scale(FX_SHRINK_MS) < 0.0f);
    float last = 1.0f;
    for (int ms = 0; ms < FX_SHRINK_MS; ms += 10) {               /* 줄어들기만 한다 */
        float s = fx_shrink_scale(ms);
        T_CHECK(s >= 0.0f && s < 1.0f && s <= last);
        last = s;
    }
    T_CHECK(fx_shrink_scale(FX_SHRINK_MS - 1) == 0.0f);           /* 끝에는 다 검다 */
    int steps = 0;
    float prev = -1.0f;
    for (int ms = 0; ms < FX_SHRINK_MS; ms++)
        if (fx_shrink_scale(ms) != prev) { steps++; prev = fx_shrink_scale(ms); }
    T_CHECK(steps >= 4 && steps <= 8);                            /* 몇 단계로 끊어 그린다(장마다 다 보내지 않게) */

    image_t *im = image_new(240, 134);
    T_CHECK(im != NULL);
    if (!im) return;
    for (int i = 0; i < 240 * 134 * 3; i++) im->px[i] = (uint8_t)(100 + i % 7);
    uint8_t mid[3];
    memcpy(mid, im->px + (67 * 240 + 120) * 3, 3);
    fx_shrink_image(im, 0.5f);
    T_CHECK(im->px[0] == 0 && im->px[1] == 0 && im->px[2] == 0);                /* 바깥은 검다 */
    const uint8_t *m = im->px + (67 * 240 + 120) * 3;
    T_CHECK(m[0] == mid[0] && m[1] == mid[1] && m[2] == mid[2]);                 /* 가운데는 원래 그림 */
    fx_shrink_image(im, 0.0f);
    int lit = 0;
    for (int i = 0; i < 240 * 134 * 3; i++) lit += im->px[i] != 0;
    T_EQ_INT(lit, 0);
    image_free(im);

    canvas_t *c = canvas_new(240, 134);
    T_CHECK(c != NULL);
    if (!c) return;
    ui_clear(c, C_WHITE);
    fx_shrink_canvas(c, 0.5f);
    T_EQ_INT(c->px[0], C_BLACK);
    T_EQ_INT(c->px[67 * 240 + 120], C_WHITE);
    fx_shrink_canvas(c, 0.0f);
    int white = 0;
    for (int i = 0; i < 240 * 134; i++) white += c->px[i] == C_WHITE;
    T_EQ_INT(white, 0);
    canvas_free(c);
}

static int same_pose(const boss_swing_pose_t *a, const boss_swing_pose_t *b)
{
    return fabsf(a->x - b->x) < 1e-3f && fabsf(a->y - b->y) < 1e-3f && fabsf(a->th - b->th) < 1e-4f && fabsf(a->k - b->k) < 1e-4f;
}

static void swing(void)
{
    boss_swing_t s;
    boss_swing_pose_t rest, up, p;
    boss_cfg_default(&C);
    T_CHECK(BOSS_SWING_TICKS <= C.swat_cooldown);                 /* 다음 휘두름 전에 제자리에 온다 */
    boss_view_swing(-1, &s);
    rest = s.at;
    T_EQ_INT(s.n_ghost, 0);
    T_CHECK(rest.x > 40.0f && rest.y > 40.0f);                    /* 가만히: 오른쪽 아래 */

    boss_view_swing_pose(-1.0f, &up);                             /* 젖힌 자세: 오른쪽 위 */
    T_CHECK(up.x > 120.0f && up.y < rest.y);
    /* 휘두르는 동안(-1~2틱) 머리는 왼쪽으로만 가고 기울기도 한쪽으로만 돈다. 끝은 왼쪽 아래 */
    float px = 1e9f, pth = -1e9f;
    for (int n = 0; n <= 30; n++) {
        boss_view_swing_pose(-1.0f + (float)n * 0.1f, &p);
        T_CHECK(p.x < px);
        T_CHECK(p.th > pth);
        px = p.x;
        pth = p.th;
    }
    boss_view_swing_pose(2.0f, &p);
    T_CHECK(p.x < -120.0f && p.y > up.y);
    /* 처음이 빠르고 끝이 느리다 */
    boss_swing_pose_t a, b;
    boss_view_swing_pose(0.0f, &a);
    boss_view_swing_pose(1.0f, &b);
    T_CHECK(up.x - a.x > a.x - b.x && a.x - b.x > b.x - p.x);

    /* 가운데(조준 표시)를 지나는 틱은 0틱이고, 머리가 조준 표시 둘레에 있는 틱은 그것 하나다 */
    boss_view_swing(0, &s);
    T_CHECK(fabsf(s.at.x) < 8.0f);
    int center = 0;
    for (int k = 0; k <= BOSS_SWING_TICKS + 1; k++) {
        boss_view_swing(k, &s);
        center += fabsf(s.at.x) < 48.0f && s.at.y < 80.0f;
    }
    T_EQ_INT(center, 1);
    /* 잔상: 빨리 지나가는 0틱에 있고 지나온 쪽(오른쪽)에 남는다. 느려진 뒤로는 없다 */
    boss_view_swing(0, &s);
    T_CHECK(s.n_ghost >= 1 && s.n_ghost <= 2);
    for (int g = 0; g < s.n_ghost; g++) T_CHECK(s.ghost[g].x > s.at.x && s.ghost_a[g] > 0.0f && s.ghost_a[g] < 0.6f);
    for (int k = 2; k <= BOSS_SWING_TICKS; k++) {
        boss_view_swing(k, &s);
        T_EQ_INT(s.n_ghost, 0);
    }
    /* 끝나면 제자리로 돌아와 그대로다 */
    for (int k = BOSS_SWING_TICKS; k <= C.swat_cooldown + 2; k++) {
        boss_view_swing(k, &s);
        T_CHECK(same_pose(&s.at, &rest));
    }
    /* 손잡이 끝은 늘 화면 밖(아래나 옆)이다: 허공에 뜨지 않는다 */
    for (int n = 0; n <= 180; n++) {
        float hx, hy;
        boss_view_swing_pose(-1.0f + (float)n * 0.05f, &p);
        boss_view_swing_hand(&p, &hx, &hy);
        T_CHECK(hy >= 134.0f || fabsf(hx) >= 240.0f);
    }

    /* 서버와 맞춤: 휘두른 틱의 상태에 맞힘(빗나감) 사건과 함께 0틱이 오고, 그 뒤로 한 틱에 하나씩 센다 */
    boss_snap_t sn;
    float rate[BRAIN_GROUP_COUNT];
    memset(rate, 0, sizeof rate);
    fresh(&sn, 1);
    T_EQ_INT(boss_view_swing_tick(&sn, 0, &C, -1), -1);
    boss_input(&S, 0, SK_ACT);
    boss_tick(&S, rate);
    boss_snapshot(&S, &sn);
    int ev = 0;
    for (int e = 0; e < sn.n_ev; e++)
        ev += sn.ev[e].who == 0 && (sn.ev[e].kind == BOSS_EV_SWAT_HIT || sn.ev[e].kind == BOSS_EV_SWAT_MISS);
    T_EQ_INT(ev, 1);
    T_EQ_INT(boss_view_swing_tick(&sn, 0, &C, -1), 0);
    for (int k = 1; k < C.swat_cooldown; k++) {
        boss_tick(&S, rate);
        boss_snapshot(&S, &sn);
        T_EQ_INT(boss_view_swing_tick(&sn, 0, &C, -1), k);
    }
    boss_tick(&S, rate);
    boss_snapshot(&S, &sn);
    T_EQ_INT(boss_view_swing_tick(&sn, 0, &C, -1), -1);
    sn.p[0].cool = (uint8_t)C.swat_cooldown;                     /* 다른 무기를 쥐었으면 휘두르지 않는다 */
    sn.p[0].item = BOSS_SPRAY;
    T_EQ_INT(boss_view_swing_tick(&sn, 0, &C, -1), -1);
    /* 승패가 나면 cool이 멈춘다: 결정타 정지 동안은 때리는 순간 그대로, 그 뒤로 50ms에 한 틱씩 가서 제자리로 */
    sn.p[0].item = BOSS_SWATTER;
    sn.outcome = BOSS_PLAYERS_WIN;
    sn.fly.hp = 0;
    T_EQ_INT(boss_view_swing_tick(&sn, 0, &C, 0), 0);
    T_EQ_INT(boss_view_swing_tick(&sn, 0, &C, BOSS_FINISH_MS), 0);
    T_EQ_INT(boss_view_swing_tick(&sn, 0, &C, BOSS_FINISH_MS + 150), 3);
    T_EQ_INT(boss_view_swing_tick(&sn, 0, &C, BOSS_FINISH_MS + 50 * BOSS_SWING_TICKS), -1);
    T_EQ_INT(boss_view_swing_tick(&sn, 0, &C, 3000), -1);
}

static int same_die(const boss_die_t *a, const boss_die_t *b)
{
    return memcmp(a, b, sizeof *a) == 0;
}

static void die(void)
{
    const float PI = 3.14159265f;
    boss_die_t d, end, e2;
    for (int f = 0; f < 3; f++) {                                 /* 바닥에서, 떠 있다가, 끈끈이에 붙어서(낮게) */
        float h0 = f == 1 ? 1.2f : 0.0f, jump = f == 2 ? 0.35f : 1.0f;
        /* 처음(정지 중과 풀린 순간)엔 서 있다 */
        for (int ms = -400; ms <= 0; ms += 200) {
            boss_view_die(ms, h0, jump, &d);
            T_CHECK(fabsf(d.roll) < 1e-4f && d.sink < 1e-4f && d.curl < 1e-4f && d.spread < 1e-4f && d.eye > 0.999f);
            T_CHECK(fabsf(d.fall - h0) < 1e-4f && d.push < 1e-4f);
        }
        /* 뛰어오름: 처음 자리보다 높이 뜨고, 꼭대기는 한 번이며, BOSS_DIE_LAND_MS에 바닥에 닿는다 */
        float top = 0.0f, prev = h0;
        int turns = 0, rising = 1;
        for (int ms = 0; ms <= BOSS_DIE_LAND_MS; ms += 5) {
            boss_view_die(ms, h0, jump, &d);
            top = fmaxf(top, d.fall);
            if (rising && d.fall < prev - 1e-5f) { rising = 0; turns++; }
            if (!rising && d.fall > prev + 1e-5f) turns++;
            prev = d.fall;
        }
        T_CHECK(top > h0 + 0.4f * jump);
        T_EQ_INT(turns, 1);
        boss_view_die(BOSS_DIE_LAND_MS, h0, jump, &d);
        T_CHECK(d.fall < 1e-4f && fabsf(d.roll - PI) < 1e-3f && d.sink > 0.999f);
        /* 뒤집힘: 각도는 한 방향으로만 늘어 반 바퀴에서 멈춘다. 꼭대기 언저리에서 옆으로 누운 때를 지난다 */
        float pr = 0.0f;
        int mid = 0;
        for (int ms = 0; ms <= BOSS_DIE_MS + 100; ms += 5) {
            boss_view_die(ms, h0, jump, &d);
            T_CHECK(d.roll >= pr - 1e-6f && d.roll <= PI + 1e-4f);
            if (d.roll > 1.2f && d.roll < 2.0f) { mid++; T_CHECK(d.fall > 0.2f * jump); }
            pr = d.roll;
            /* 높이는 바닥 아래로 내려가지 않고, 몫들은 0~1 안이다 */
            T_CHECK(d.fall >= 0.0f && d.sink >= 0.0f && d.sink <= 1.0f && d.curl >= 0.0f && d.curl <= 1.0f);
            T_CHECK(d.spread >= 0.0f && d.spread <= 1.0f && d.eye >= 0.0f && d.eye <= 1.0f && d.squash >= 0.0f && d.squash <= 1.0f);
            T_CHECK(d.dust >= 0.0f && d.dust <= 1.0f && d.push >= 0.0f);
        }
        T_CHECK(mid > 0);
        /* 뛰어오름과 뒤집힘은 결과 띠(격파 연출 0.9초 뒤)보다 먼저 끝난다 */
        boss_view_die(800, h0, jump, &d);
        T_CHECK(fabsf(d.roll - PI) < 1e-3f && d.fall < 1e-4f);
        /* 끝엔 바닥 위에 배를 위로 한 채 다리를 오므리고 멈춘다. 눈의 빛은 꺼졌다. 그 뒤로는 그대로 */
        boss_view_die(BOSS_DIE_MS, h0, jump, &end);
        T_CHECK(fabsf(end.roll - PI) < 1e-3f && end.sink > 0.999f && end.fall < 1e-4f && end.squash < 1e-4f && end.dust < 1e-4f);
        T_CHECK(end.curl > 0.999f && end.wing > 0.999f && fabsf(end.flap) < 1e-4f && fabsf(end.pitch) < 1e-4f && end.eye < 1e-4f);
        for (int ms = BOSS_DIE_MS; ms <= 5000; ms += 37) {
            boss_view_die(ms, h0, jump, &e2);
            T_CHECK(same_die(&e2, &end));
        }
    }
    /* 끈끈이에 붙어 있었으면 낮게 뛴다 */
    float hi = 0.0f, lo = 0.0f;
    for (int ms = 0; ms <= BOSS_DIE_LAND_MS; ms += 5) {
        boss_view_die(ms, 0.0f, 1.0f, &d); hi = fmaxf(hi, d.fall);
        boss_view_die(ms, 0.0f, 0.35f, &d); lo = fmaxf(lo, d.fall);
    }
    T_CHECK(lo < hi * 0.5f);

    /* 결정타로 이겼을 때만: 정지가 풀린 뒤로 센다 */
    boss_snap_t b;
    fresh(&b, 2);
    T_EQ_INT(boss_view_die_ms(&b, 500), -1);
    b.outcome = BOSS_PLAYERS_WIN;
    b.fly.hp = 0;
    T_EQ_INT(boss_view_die_ms(&b, -1), -1);
    T_EQ_INT(boss_view_die_ms(&b, 100), -BOSS_FINISH_MS + 100);
    T_EQ_INT(boss_view_die_ms(&b, BOSS_FINISH_MS + 250), 250);
    b.outcome = BOSS_FLY_WINS;                                    /* 졌다: 초파리는 죽지 않는다 */
    b.fly.hp = 30;
    T_EQ_INT(boss_view_die_ms(&b, 900), -1);
    b.p[0].alive = b.p[1].alive = 0;
    T_EQ_INT(boss_view_die_ms(&b, 900), -1);
}

static void glow(void)
{
    float stim[BRAIN_GROUP_COUNT], rate[BRAIN_GROUP_COUNT], prev[BRAIN_GROUP_COUNT];
    boss_glow_t g0, g1;
    memset(stim, 0, sizeof stim);
    memset(rate, 0, sizeof rate);
    memset(prev, 0, sizeof prev);
    boss_view_brain_glow(stim, rate, 1000, 0, &g0);              /* 조용하다: 어둡고, 번쩍임 없음, 좌우 같음 */
    T_CHECK(g0.level < 1e-4f && g0.flash < 1e-4f && fabsf(g0.left - g0.right) < 1e-4f);
    rate[BR_WALK_L] = 0.8f; stim[BR_LOOM_L] = 0.6f;
    boss_view_brain_glow(stim, rate, 1000, 0, &g1);              /* 왼쪽이 세다: 밝아지고 왼쪽 반이 더 밝다 */
    T_CHECK(g1.level > 0.4f && g1.level <= 1.0f && g1.left > g1.right);
    for (int k = 0; k < BRAIN_GROUP_COUNT; k++) { stim[k] = 1.0f; rate[k] = 1.0f; }
    boss_view_brain_glow(stim, rate, 1000, 0, &g1);
    T_CHECK(g1.level <= 1.0f && g1.level > 0.99f);
    /* 번쩍임: 발화한 틱에 1, BOSS_GLOW_FLASH틱 뒤로는 0 */
    boss_view_brain_glow(stim, rate, 0, 0, &g1);
    T_CHECK(g1.flash > 0.99f);
    boss_view_brain_glow(stim, rate, BOSS_GLOW_FLASH, 0, &g1);
    T_CHECK(g1.flash < 1e-4f);
    T_CHECK(BOSS_GLOW_GAP >= 7);                                 /* 20틱(1초)에 세 번 이하 */
    /* 맥박은 은은하다: 0.85~1 */
    for (int t = 0; t < 40; t++) {
        boss_view_brain_glow(stim, rate, 1000, t, &g1);
        T_CHECK(g1.pulse >= 0.85f - 1e-4f && g1.pulse <= 1.0f + 1e-4f);
    }
    /* 발화: 넘어선 틱에만(이미 넘어 있으면 아니다) */
    memset(rate, 0, sizeof rate);
    T_EQ_INT(boss_view_brain_fired(rate, prev, 0.6f), 0);
    rate[BR_ESCAPE] = 0.7f;
    T_EQ_INT(boss_view_brain_fired(rate, prev, 0.6f), 1);
    prev[BR_ESCAPE] = 0.7f;
    T_EQ_INT(boss_view_brain_fired(rate, prev, 0.6f), 0);
    rate[BR_STEER_R] = 0.55f;
    T_EQ_INT(boss_view_brain_fired(rate, prev, 0.6f), 1);
    T_EQ_INT(boss_view_brain_fired(NULL, prev, 0.6f), 0);
}

/* 맵 뽑기: 씨앗마다 셋이 고르게 나오고, 같은 씨앗이면 같은 맵이며, 한 판(boss_init 뒤 상태) 안에서 그대로다.
 * 돌림판은 처음엔 빠르고 점점 느려져 BOSS_VIEW_SLOT_STOP_MS에 서버가 정한 맵에 멈추고, 그 뒤로는 움직이지 않는다 */
static void slot(void)
{
    int n[BOSS_ARENAS] = { 0 };
    for (uint32_t s = 0; s < 3000; s++) {
        int a = boss_arena_pick(s);
        T_CHECK(a >= 0 && a < BOSS_ARENAS);
        if (a >= 0 && a < BOSS_ARENAS) n[a]++;
        T_EQ_INT(boss_arena_pick(s), a);
    }
    for (int a = 0; a < BOSS_ARENAS; a++) T_CHECK(n[a] > 900 && n[a] < 1100);
    static boss_state_t st;
    boss_cfg_t c;
    boss_snap_t b;
    boss_cfg_default(&c);
    boss_init(&st, &c, 1234u ^ 0xB055u, 2, NULL);
    T_EQ_INT(st.arena, boss_arena_pick(1234u ^ 0xB055u));
    static const float zr[BRAIN_GROUP_COUNT];
    for (int t = 0; t < 40; t++) boss_tick(&st, zr);
    boss_snapshot(&st, &b);
    T_EQ_INT(b.arena, st.arena);
    for (int a = 0; a < BOSS_ARENAS; a++) {
        float last = -1.0f, first_step = boss_view_slot(50, a) - boss_view_slot(0, a);
        for (int ms = 0; ms <= BOSS_SLOT_MS; ms += 50) {
            float p = boss_view_slot(ms, a);
            T_CHECK(p >= last);                                      /* 거꾸로 돌지 않는다 */
            if (ms > 50 && ms <= BOSS_VIEW_SLOT_STOP_MS) T_CHECK(p - last <= first_step + 1e-4f);   /* 점점 느려진다 */
            last = p;
        }
        T_EQ_INT(boss_view_slot_card(boss_view_slot(BOSS_VIEW_SLOT_STOP_MS, a)), a);
        T_EQ_INT(boss_view_slot_card(boss_view_slot(BOSS_SLOT_MS, a)), a);
        T_CHECK(boss_view_slot(BOSS_SLOT_MS, a) == boss_view_slot(BOSS_VIEW_SLOT_STOP_MS, a));
        T_CHECK(first_step > 0.6f);                                    /* 처음엔 50ms에 한 장 가깝게 넘어간다 */
    }
    T_CHECK(BOSS_VIEW_SLOT_STOP_MS < BOSS_SLOT_MS);
}

/* 피해 숫자와 팀 연타: 체력이 준 만큼 숫자 하나, 맞힘이 BOSS_CHAIN_GAP틱 안에 이어지면 연타 수가 는다(누가 때렸든).
 * 늦으면 1부터. 처음 본 상태와 새 싸움에서는 이미 준 체력을 숫자로 띄우지 않는다 */
static void juice_chain(void)
{
    boss_snap_t b;
    boss_juice_t j;
    memset(&j, 0, sizeof j);
    fresh(&b, 2);
    b.tick = 5;
    b.fly.hp = 50;                                                /* 처음 본 상태: 이미 깎여 있어도 숫자는 없다 */
    boss_juice_feed(&j, &b);
    T_EQ_INT(j.n_pop, 0);
    T_EQ_INT(boss_juice_chain(&j, 5), 0);

    b.tick = 10; b.fly.hp = 40;                                   /* 0번이 때렸다 */
    b.n_ev = 1; b.ev[0] = (boss_event_t){ BOSS_EV_SWAT_HIT, 0, 0, 0 };
    boss_juice_feed(&j, &b);
    T_EQ_INT(j.n_pop, 1);
    T_EQ_INT(j.pop[0].dmg, 10);
    T_EQ_INT(j.pop[0].tick, 10);
    T_EQ_INT(boss_juice_chain(&j, 10), 1);

    b.tick = 50; b.fly.hp = 35;                                   /* 40틱 뒤 1번이 때렸다(사건을 놓친 상태여도 하나로 센다) */
    b.n_ev = 0;
    boss_juice_feed(&j, &b);
    T_EQ_INT(boss_juice_chain(&j, 50), 2);
    T_EQ_INT(j.pop[1].chain, 2);
    T_EQ_INT(j.pop[1].dmg, 5);

    b.tick = 51; b.fly.hp = 15;                                   /* 한 틱에 둘이 같이 맞혔다 */
    b.n_ev = 2; b.ev[0] = (boss_event_t){ BOSS_EV_SWAT_HIT, 0, 0, 0 }; b.ev[1] = (boss_event_t){ BOSS_EV_SPRAY_HIT, 1, 0, 0 };
    boss_juice_feed(&j, &b);
    T_EQ_INT(boss_juice_chain(&j, 51), 4);
    T_EQ_INT(j.pop[2].dmg, 20);
    T_EQ_INT(boss_juice_chain(&j, 51 + BOSS_CHAIN_GAP), 4);      /* 이어질 수 있는 동안은 남는다 */
    T_EQ_INT(boss_juice_chain(&j, 52 + BOSS_CHAIN_GAP), 0);      /* 끊겼다 */

    b.tick = 52 + BOSS_CHAIN_GAP; b.fly.hp = 10; b.n_ev = 0;      /* 늦은 맞힘은 1부터 */
    boss_juice_feed(&j, &b);
    T_EQ_INT(boss_juice_chain(&j, b.tick), 1);
    T_EQ_INT(boss_chain_next(3, 10, 10 + BOSS_CHAIN_GAP), 4);
    T_EQ_INT(boss_chain_next(3, 10, 11 + BOSS_CHAIN_GAP), 1);
    T_EQ_INT(boss_chain_next(0, 10, 11), 1);

    b.tick = 3; b.fly.hp = 60;                                    /* 새 싸움: 처음부터 */
    boss_juice_feed(&j, &b);
    T_EQ_INT(j.n_pop, 0);
    T_EQ_INT(boss_juice_chain(&j, 3), 0);
}

/* 망설임 게이지: 기준의 0.6배부터 보이고 0.85배부터 아슬아슬, 기준 이상이면 넘었다. "도망!"은 밑에서 기준을 넘어서는 틱에만 */
static void flee(void)
{
    T_EQ_INT(boss_flee_level(0.20f, 0.5f), BOSS_FLEE_CALM);
    T_EQ_INT(boss_flee_level(0.31f, 0.5f), BOSS_FLEE_UP);
    T_EQ_INT(boss_flee_level(0.43f, 0.5f), BOSS_FLEE_EDGE);
    T_EQ_INT(boss_flee_level(0.50f, 0.5f), BOSS_FLEE_OVER);
    T_EQ_INT(boss_flee_level(0.90f, 0.0f), BOSS_FLEE_CALM);         /* 기준을 모른다 */

    boss_snap_t b;
    boss_juice_t j;
    memset(&j, 0, sizeof j);
    fresh(&b, 1);
    b.tick = 10;
    boss_juice_brain(&j, 10, 0.9f, 0.5f);                         /* 아직 상태를 먹이지 않았다 */
    boss_juice_feed(&j, &b);
    int none = j.flee_tick;
    boss_juice_brain(&j, 10, 0.9f, 0.5f);                         /* 처음 본 값이 이미 넘어 있으면 넘어선 것이 아니다 */
    T_EQ_INT(j.flee_tick, none);
    boss_juice_brain(&j, 11, 0.30f, 0.5f);
    boss_juice_brain(&j, 12, 0.49f, 0.5f);
    T_EQ_INT(j.flee_tick, none);
    boss_juice_brain(&j, 13, 0.55f, 0.5f);                        /* 넘어섰다 */
    T_EQ_INT(j.flee_tick, 13);
    boss_juice_brain(&j, 14, 0.70f, 0.5f);                        /* 넘은 채로는 다시 찍지 않는다 */
    T_EQ_INT(j.flee_tick, 13);
    boss_juice_brain(&j, 15, -1.0f, 0.5f);                        /* 모르는 틱 뒤의 값은 견주지 않는다 */
    boss_juice_brain(&j, 16, 0.80f, 0.5f);
    T_EQ_INT(j.flee_tick, 13);
    T_CHECK(none < 13 - BOSS_FLEE_TICKS);
}

/* 분노 전환: 체력이 40% 밑(배경 음악이 거세지는 때와 같다)으로 내려가는 틱에 한 번. 그 틱의 자세로 4틱 멈추고 글이 뜬다.
 * 처음 본 상태가 이미 그 밑이면 화난 채로 시작하되 멈춤과 글은 없다 */
static void rage(void)
{
    T_EQ_INT(boss_rage_hp(24, 60), 0);                            /* 딱 40%는 아직이다(ui/bgm.c의 fly_hp < 0.4) */
    T_EQ_INT(boss_rage_hp(23, 60), 1);
    T_EQ_INT(boss_rage_hp(0, 0), 0);

    boss_snap_t b;
    boss_juice_t j;
    memset(&j, 0, sizeof j);
    fresh(&b, 2);
    b.fly.hp_max = 60;
    b.tick = 10; b.fly.hp = 60;
    boss_juice_feed(&j, &b);
    T_EQ_INT(j.rage, 0);
    T_CHECK(boss_juice_held(&j, 10) == NULL);
    b.tick = 20; b.fly.hp = 24;
    boss_juice_feed(&j, &b);
    T_EQ_INT(j.rage, 0);
    b.tick = 31; b.fly.hp = 20; b.fly.x = 1234;
    boss_juice_feed(&j, &b);
    T_EQ_INT(j.rage, 1);
    T_EQ_INT(j.rage_tick, 31);
    const boss_snap_t *h = boss_juice_held(&j, 31 + BOSS_HOLD_TICKS - 1);
    T_CHECK(h != NULL && h->fly.x == 1234);
    T_CHECK(boss_juice_held(&j, 31 + BOSS_HOLD_TICKS) == NULL);
    T_CHECK(boss_juice_held(&j, 30) == NULL);
    b.tick = 40; b.fly.hp = 30;                                   /* 한 싸움에 한 번 */
    boss_juice_feed(&j, &b);
    b.tick = 41; b.fly.hp = 10;
    boss_juice_feed(&j, &b);
    T_EQ_INT(j.rage_tick, 31);

    b.tick = 2; b.fly.hp = 10;                                    /* 새 싸움을 이미 깎인 채로 처음 봄 */
    boss_juice_feed(&j, &b);
    T_EQ_INT(j.rage, 1);
    T_CHECK(2 - j.rage_tick >= BOSS_RAGE_TICKS);
    T_CHECK(boss_juice_held(&j, 2) == NULL);
}

/* 막기 성공: 누가 막았든 그 틱의 자세로 4틱 멈추고, 막혀서 멈춘 동안만 별이 돈다(끈끈이에 붙어 멈춘 것은 아니다) */
static void block(void)
{
    boss_snap_t b;
    boss_juice_t j;
    memset(&j, 0, sizeof j);
    fresh(&b, 2);
    b.tick = 10;
    boss_juice_feed(&j, &b);
    T_EQ_INT(boss_juice_dazed(&j, &b), 0);
    b.tick = 20; b.fly.stun = (uint8_t)C.guard_stun; b.fly.x = 777;
    b.n_ev = 1; b.ev[0] = (boss_event_t){ BOSS_EV_BLOCK, 1, 0, 0 };
    boss_juice_feed(&j, &b);
    T_EQ_INT(j.block_tick, 20);
    T_EQ_INT(boss_juice_dazed(&j, &b), 1);
    const boss_snap_t *h = boss_juice_held(&j, 20 + BOSS_HOLD_TICKS - 1);
    T_CHECK(h != NULL && h->fly.x == 777);
    T_CHECK(boss_juice_held(&j, 20 + BOSS_HOLD_TICKS) == NULL);
    b.tick = 30; b.fly.stun = 14; b.n_ev = 0; b.fly.x = 700;
    boss_juice_feed(&j, &b);
    T_EQ_INT(boss_juice_dazed(&j, &b), 1);
    b.tick = 44; b.fly.stun = 0;                                  /* 풀렸다 */
    boss_juice_feed(&j, &b);
    T_EQ_INT(boss_juice_dazed(&j, &b), 0);
    b.tick = 50; b.fly.stun = 60;                                 /* 끈끈이에 붙었다: 별이 없다 */
    b.n_ev = 1; b.ev[0] = (boss_event_t){ BOSS_EV_STUCK, 0, 0, 0 };
    boss_juice_feed(&j, &b);
    T_EQ_INT(boss_juice_dazed(&j, &b), 0);
    T_CHECK(BOSS_BLOCK_TICKS <= C.guard_stun);                    /* "지금 때려!"는 멈춘 동안만 뜬다 */
}

/* 막타 찬스: 10% 이하(0은 아니다)에 든 틱에 한 번. 격파 화면의 막타 주인은 쓰러뜨림 사건의 who(모르면 -1) */
static void last_chance(void)
{
    T_EQ_INT(boss_last_hp(6, 60), 1);
    T_EQ_INT(boss_last_hp(7, 60), 0);
    T_EQ_INT(boss_last_hp(0, 60), 0);
    T_EQ_INT(boss_last_hp(1, 0), 0);

    boss_snap_t b;
    boss_juice_t j;
    memset(&j, 0, sizeof j);
    fresh(&b, 2);
    b.fly.hp_max = 60;
    b.tick = 10; b.fly.hp = 20;
    boss_juice_feed(&j, &b);
    T_EQ_INT(j.last, 0);
    b.tick = 30; b.fly.hp = 5;
    boss_juice_feed(&j, &b);
    T_EQ_INT(j.last, 1);
    T_EQ_INT(j.last_tick, 30);
    b.tick = 40; b.fly.hp = 3;                                    /* 한 번만 */
    boss_juice_feed(&j, &b);
    T_EQ_INT(j.last_tick, 30);

    b.outcome = BOSS_PLAYERS_WIN; b.fly.hp = 0;
    b.n_ev = 2;
    b.ev[0] = (boss_event_t){ BOSS_EV_SWAT_HIT, 1, 0, 0 };
    b.ev[1] = (boss_event_t){ BOSS_EV_FLY_DOWN, 1, 0, 0 };
    T_EQ_INT(boss_view_killer(&b), 1);
    b.ev[1].who = 255;                                            /* 옛 서버: 모른다 */
    T_EQ_INT(boss_view_killer(&b), -1);
    b.n_ev = 0;
    T_EQ_INT(boss_view_killer(&b), -1);
}

int main(void)
{
    juice_chain();
    flee();
    rage();
    block();
    last_chance();
    charge();
    wave();
    warning_phase2();
    finisher();
    eye();
    lose_drop();
    shrink();
    swing();
    die();
    glow();
    slot();
    T_DONE();
}
