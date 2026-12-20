/* 게임의 사건을 효과음으로(ui/snd_cue.h). 무엇을 언제 내는지는 여기 한 곳에 모은다.
 *
 * 게임별 소리 묶음과 점수가 바뀐 양의 뜻(stages/이름/config.ini)
 *   돌 피하기       +2 돌이 떨어져 피함(쿵), +4 아슬하게 피함(스침). 맞으면 점수가 바뀌지 않아 소리도 없다
 *   파리채 피하기   +6.5 피함(파리채가 바닥을 탁!), +8.5 바로 옆에서 피함(휙), -4.5 맞음(찰싹), 되살아남 -5
 *   음식 골라 먹기  +8 좋은 음식(냠, 연속이면 음계를 오른다), +12 연속 보너스(더 화려하게), +4 나쁜 음식을 피함, -10 웩
 *   플래핑 플라이   +7~10 기둥 통과(딩, 이어서 통과할수록 높게), -4 부딪힘
 *   거미줄 탈출     오르면 점수가 조금씩 오름(줄을 튕기는 음이 높이를 따라 오른다), -3.5 거미줄에 걸림, 크게 뛰면 도착
 *   보트 탈출, 초파리 추격   점수가 시간에 따라 오른다. 조작음(노, 점프...)과 물림(초파리 추격, 판이 끝난 상태로 바뀜)만
 *   그 밖            어느 게임에도 맞는 삑과 퍽 */
#include "ui/snd_cue.h"
#include "ui/snd.h"
#include "ui/fx_big.h"
#include "ui/fx_end.h"
#include "ui/fx_hud.h"
#include "ui/hd.h"
#include "ui/ui_internal.h"
#include "core/combo.h"
#include "stage.h"

#include <math.h>
#include <stdatomic.h>
#include <string.h>
#include <time.h>

#define TWO_PI_F 6.2831853f

static atomic_int g_pal, g_watch, g_fly_pan = 60;     /* g_fly_pan: 100배 */

static int64_t mono_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/* ---- 화면 사건에 맞추기 ----
 * 그리는 장은 50ms까지 사이를 두고 오고, 넣은 소리는 SND_OUT_LAT_MS 뒤에 들린다. 시간표를 아는 사건(카운트다운, 마지막
 * 3초, 판정의 공개, 1등 발표, 보스전의 결과)은 사건이 dt_ms 뒤에 있을 때 미리 넣되 그만큼 늦춰서(snd_play_at, snd_say의
 * delay) 출력 지연과 말소리의 앞머리(snd_voice_onset_ms)를 빼고 들리게 한다. 다음 장을 기다리면 늦을 만큼 가까워지면 넣는다 */
#define SND_FRAME_MS 60

/* 사건이 dt_ms 뒤이고 들리기까지 lead_ms가 걸린다: 지금 넣어야 하면 늦출 시간(0 이상), 아직이면 -1 */
int snd_cue_due(double dt_ms, int lead_ms)
{
    double d = dt_ms - lead_ms;
    if (d > SND_FRAME_MS) return -1;
    return d > 0.0 ? (int)lrint(d) : 0;
}

static int voice_lead(int v) { return SND_OUT_LAT_MS + snd_voice_onset_ms(v); }

/* 목소리 한 마디(관전 중이어도 같은 크기. 효과음은 말하는 동안 소리 스레드가 낮춘다) */
static void say(int v, float pitch, int delay_ms) { snd_say(v, 0.0f, 1.0f, pitch, delay_ms); }

/* 모든 소리는 여기로: 관전 중이면 작게 */
static void cue(int kind, float pan, float gain, int step, int lvl)
{
    if (atomic_load_explicit(&g_watch, memory_order_relaxed)) gain *= 0.45f;
    snd_play_ex(kind, pan, gain, step, lvl);
}

static void cue_at(int kind, float gain, int step, int delay_ms)
{
    if (atomic_load_explicit(&g_watch, memory_order_relaxed)) gain *= 0.45f;
    snd_play_at(kind, 0.0f, gain, step, 0, delay_ms);
}

int snd_pal_of(const char *title)
{
    static const struct { const char *key; int pal; } T[] = {
        { "돌 피하기", SND_PAL_ROCK }, { "파리채", SND_PAL_SWAT }, { "음식", SND_PAL_FOOD }, { "플래핑", SND_PAL_FLAP },
        { "거미줄", SND_PAL_WEB }, { "보트", SND_PAL_BOAT }, { "추격", SND_PAL_RUN },
    };
    if (!title) return SND_PAL_NONE;
    for (size_t i = 0; i < sizeof T / sizeof T[0]; i++) if (strstr(title, T[i].key)) return T[i].pal;
    return SND_PAL_NONE;
}

int snd_cue_river_on(int pal, int phase, int fast, int paused) { return pal == SND_PAL_BOAT && phase == PH_PLAY && !fast && !paused; }

void snd_cue_ambience(int phase, int fast, int paused)
{
    if (snd_on()) snd_river(snd_cue_river_on(atomic_load(&g_pal), phase, fast, paused));
}

void snd_cue_stage(const char *title, int chase) { atomic_store(&g_pal, chase ? SND_PAL_RUN : snd_pal_of(title)); }
void snd_cue_watching(int on) { atomic_store(&g_watch, on != 0); }
void snd_cue_fly_pan(float pan) { atomic_store(&g_fly_pan, (int)lrintf(pan * 100.0f)); }

int snd_cue_run_step(int n)
{
    static const int S[7] = { 0, 2, 4, 5, 7, 9, 11 };
    int i = n < 1 ? 0 : (n - 1) % 11;                /* 레 미 파까지 오르면 처음 도로 돌아가 다시 오른다 */
    return S[i % 7] + 12 * (i / 7);
}

int snd_cue_judge_lvl(int n)
{
    if (n < 5 || n % 5) return 0;
    return n % 10 == 0 ? 2 : 1;                      /* 5, 15, 25...는 1, 10, 20, 30...은 2 */
}

/* ---- 미니게임 ---- */
int snd_cue_gain_kind(int pal, int delta)
{
    if (delta <= 0) return -1;
    switch (pal) {
    case SND_PAL_ROCK: return delta >= 4 ? SND_ROCK_GRAZE : SND_ROCK_LAND;
    case SND_PAL_SWAT: return delta >= 8 ? SND_SWAT_NEAR : SND_SWAT_SLAM;
    case SND_PAL_FOOD: return delta >= 6 ? SND_FOOD_YUM : SND_FOOD_SKIP;
    case SND_PAL_FLAP: return SND_FLAP_PASS;
    case SND_PAL_WEB:  return delta >= 5 ? SND_WEB_GOAL : SND_WEB_CLIMB;
    case SND_PAL_BOAT: case SND_PAL_RUN: return -1;     /* 점수가 시간에 따라 오른다 */
    default: return SND_GAIN;
    }
}

int snd_cue_loss_kind(int pal)
{
    switch (pal) {
    case SND_PAL_SWAT: return SND_SWAT_SMACK;
    case SND_PAL_FOOD: return SND_FOOD_YUCK;
    case SND_PAL_FLAP: return SND_FLAP_CRASH;
    case SND_PAL_WEB:  return SND_WEB_STUCK;
    default: return SND_LOSS;
    }
}

void snd_cue_juice(const snd_juice_t *j)
{
    static int last_tick = -1, last_state = STAGE_PLAYING, loss_tick = -1000, fly_tick = -1000, climb_tick = -1000;
    static int run = 0, run_tick = -1000, judges = 0, perfects = 0, last_combo = 0;
    if (!snd_on() || !j) return;
    if (j->tick < last_tick) {                       /* 새 판 */
        last_state = STAGE_PLAYING;
        loss_tick = fly_tick = climb_tick = run_tick = -1000;
        run = judges = perfects = last_combo = 0;
    }
    if (j->combo < last_combo || j->delta < 0) judges = perfects = 0;   /* 콤보가 끊기면 판정의 음도 처음으로 */
    last_combo = j->combo;
    last_tick = j->tick;
    int pal = atomic_load(&g_pal);
    int revived = last_state == STAGE_DOWN && j->state == STAGE_PLAYING;

    /* 점수를 얻음: 그 게임의 음색으로. 이어서 얻으면(3초 안) 음계를 오른다 */
    if (j->delta > 0) {
        if (j->tick - run_tick > 60) run = 0;
        run++;
        run_tick = j->tick;
        int kind = snd_cue_gain_kind(pal, j->delta);
        int up = snd_cue_run_step(run);
        if (pal == SND_PAL_WEB) {
            run = 0;
            if (kind == SND_WEB_GOAL) cue(kind, 0.0f, 1.0f, 0, 0);
            else if (j->tick - climb_tick >= 3) {    /* 줄을 튕기는 음이 높이를 따라 오른다(0~70점) */
                int h = j->score * 14 / 70;
                cue(kind, 0.0f, 0.5f, h > 14 ? 14 : h, 0);
                climb_tick = j->tick;
            }
        } else if (kind == SND_FOOD_YUM || kind == SND_FLAP_PASS) {
            cue(kind, 0.0f, 0.85f, up, j->delta >= 10);          /* 이어서 얻으면 음계를 오르고, 큰 점수는 화려하게 */
        } else if (kind == SND_GAIN) {
            cue(kind, 0.0f, 0.75f, up, j->delta >= 10 ? 2 : j->delta >= 5);
        } else if (kind >= 0) {
            cue(kind, 0.0f, 0.8f, 0, 0);
        }
    }
    /* 콤보 마디와 피버 */
    if (j->fever) {
        cue(SND_FEVER, 0.0f, 0.9f, 0, 0);
        say(SND_V_FEVER, 1.0f, 0);
    } else if (j->ev & COMBO_EV_STEP) {
        int mark = fxh_mark(j->combo - 1, j->combo);
        int kind = mark == 30 ? SND_COMBO30 : mark == 20 ? SND_COMBO20 : mark == 10 ? SND_COMBO10 : mark == 5 ? SND_COMBO5
                 : mark == 3 ? SND_COMBO3 : -1;
        if (kind >= 0) cue(kind, 0.0f, 0.85f, 0, 0);
        if (mark >= 10) say(SND_V_COMBO, mark >= 30 ? 1.12f : mark >= 20 ? 1.06f : 1.0f, 0);   /* 큰 글자가 지나갈 때 */
    }
    /* 판정 도장(좋아!, 아슬!, PERFECT) */
    /* 연속 판정마다 음계를 한 단계씩 오르고(세 모양을 번갈아), 매번 나는 것은 짧고 작게. PERFECT가 이어서 5번째, 10번째...면
     * 화려하고 크게, 그때만 목소리 */
    if (j->judge != JUDGE_NONE) {
        judges++;
        perfects = j->judge == JUDGE_PERFECT ? perfects + 1 : 0;
        int up = snd_cue_run_step(judges), lvl = j->judge == JUDGE_PERFECT ? snd_cue_judge_lvl(perfects) : 0;
        if (j->judge == JUDGE_PERFECT) {
            cue(SND_STAMP_PERFECT, 0.0f, lvl ? 0.85f : 0.42f, up, lvl);
            if (lvl && !j->fever) say(SND_V_PERFECT, 1.0f, 0);
        } else if (j->judge == JUDGE_CLOSE) {
            cue(SND_STAMP_CLOSE, 0.0f, 0.45f, up, 0);
        } else {
            cue(SND_STAMP_GOOD, 0.0f, 0.32f, up, 0);
        }
    }

    /* 되살아남, 실점(이어지면 0.3초에 한 번만), 탈락, 물림 */
    if (revived) {
        cue(SND_REVIVE, 0.0f, 0.9f, 0, 0);
    } else if (j->delta < 0 && j->tick - loss_tick >= 6) {
        cue(snd_cue_loss_kind(pal), 0.0f, 0.85f, 0, j->delta <= -5);
        loss_tick = j->tick;
    }
    if (j->delta < 0) run = 0;
    if (j->state == STAGE_DOWN && last_state != STAGE_DOWN) cue(SND_OUT, 0.0f, 0.9f, 0, 0);
    if (j->state == STAGE_DONE && last_state == STAGE_PLAYING && pal == SND_PAL_RUN) cue(SND_RUN_BITTEN, 0.0f, 1.0f, 0, 0);
    last_state = j->state;

    /* 초파리 칸의 득점: 그 칸 쪽에서 작게(점수가 매 틱 조금씩 오르는 거미줄 탈출은 빼고, 0.4초에 한 번까지) */
    if (j->fly_delta > 0 && pal != SND_PAL_WEB && j->tick - fly_tick >= 8) {
        cue(SND_FLY_GAIN, (float)atomic_load(&g_fly_pan) / 100.0f, 0.3f, 0, 0);
        fly_tick = j->tick;
    }
}

void snd_cue_flip(int tick, int dir)
{
    static int last = -1;
    if (!snd_on() || tick == last || dir == 0) return;
    last = tick;
    if (dir > 0) cue(SND_FLIP, 0.0f, 0.8f, 0, 0);
    else cue(SND_FLIP, 0.0f, 0.55f, -5, 0);          /* 추월당함: 같은 모양을 낮게 */
}

static int end_buzzed;               /* 이번 판의 끝 신호를 snd_cue_clock이 이미 냈다(시간이 다 됐을 때) */

void snd_cue_clock(int tick, int ticks_left, int n_ticks, int fast)
{
    static int last_tick = -1, done = 1 << 30;      /* done: 이미 소리를 넣은 경계(남은 틱) */
    if (!snd_on()) return;
    if (tick < last_tick) { done = 1 << 30; end_buzzed = 0; }   /* 새 판 */
    if (tick == last_tick) return;
    last_tick = tick;
    if (fast || n_ticks <= FXH_TEN || ticks_left > FXH_TEN || ticks_left < 0) return;   /* 10초보다 짧은 판에는 없다 */
    /* 경계: 남은 틱이 199, 179, ... 19(화면의 큰 숫자 10...1이 뜨고 시간 판이 10.0...1.0이 되는 틱)와 -1(끝, 0.0 다음 틱).
     * 지금 틱에서 다음 경계까지 (남은 틱 - 경계) x 50ms */
    for (int b = ticks_left - ((ticks_left + 1) % 20); b >= -1 && b > ticks_left - 4; b -= 20) {
        if (b >= done) continue;
        int d = snd_cue_due((ticks_left - b) * 50.0, SND_OUT_LAT_MS);
        if (d < 0) break;
        int sec = (b + 1) / 20;
        if (sec == 0) { snd_play_at(SND_TIMEUP, 0.0f, 0.9f, 0, 0, d); end_buzzed = 1; }     /* 끝: 1초 간격 그대로 */
        else if (sec <= 3) snd_play_at(SND_CLOCK_HI, 0.0f, 0.95f, 0, 0, d);
        else snd_play_at(SND_CLOCK, 0.0f, 0.55f, 0, 0, d);
        done = b;
    }
}

void snd_cue_beat(int tick, int v)
{
    static int last_tick = -1, last_v = 0;
    if (!snd_on()) return;
    if (tick < last_tick) last_v = 0;
    if (tick == last_tick) return;
    last_tick = tick;
    if (v == 6) {                                            /* 추격: 초파리가 무는 순간마다 콱(물린 순간의 소리 뒤 0.35초 간격) */
        if (last_v != 6) cue(SND_RUN_CHOMP, 0.0f, 0.9f, 0, 0);
        last_v = 6;
        return;
    }
    if (v == 5) {                                            /* 추격: "멀어졌다!" 띵 한 번(세던 단계는 그대로 둔다) */
        static int away_tick = -100;
        if (tick - away_tick > 4) cue(SND_STAMP_GOOD, 0.0f, 0.7f, 0, 0);
        away_tick = tick;
        return;
    }
    if (v != last_v && v >= 1 && v <= 4) {
        if (v == 4) cue(SND_COUNT, 0.0f, 0.85f, 12, 0);          /* 지금: 한 옥타브 높게 */
        else cue(SND_COUNT, 0.0f, 0.6f, 0, 0);                    /* 3, 2, 1: 같은 음 */
    }
    last_v = v;
}

/* ---- 단계 ---- */
/* 카운트다운: 화면의 3, 2, 1, "시작!"이 뜨는 때(card_count_at의 경계)와 그 목소리. 숫자마다의 삑은 목소리 밑에 작게 */
static const int COUNT_VOICE[4] = { SND_V_THREE, SND_V_TWO, SND_V_ONE, SND_V_GO };
double snd_cue_count_at(int k) { return 0.5 * k; }   /* k: 0 셋, 1 둘, 2 하나, 3 시작 */

void snd_cue_phase(int phase, int64_t at, double t, int ready)
{
    static int64_t cur_at = -1;
    static int cur = -1, beat = -1, go_done = 1, last_ready = -1;
    if (!snd_on()) return;
    if (at != cur_at || phase != cur) {              /* 새 단계 */
        if (phase == PH_VERDICT && cur == PH_PLAY && !end_buzzed) snd_play(SND_TIMEUP, 0.0f, 0.9f);   /* 일찍 끝났다 */
        if (phase == PH_PLAY && cur == PH_READY && !go_done) { snd_play(SND_GO, 0.0f, 0.6f); say(SND_V_GO, 1.0f, 0); }
        if (phase == PH_READY && cur == PH_CARD) snd_play(SND_CARD_OUT, 0.0f, 0.5f);      /* 규칙 카드가 넘어간다 */
        if ((phase == PH_VERDICT || phase == PH_RANK) && cur >= 0) snd_play(SND_WIPE, 0.0f, 0.55f);   /* 화면 쓸림 */
        if (phase == PH_READY) { beat = -1; go_done = 0; }
        if (phase == PH_PLAY) end_buzzed = 0;
        cur = phase;
        cur_at = at;
        last_ready = ready;
    }
    if (phase == PH_READY) {
        for (int k = beat + 1; k <= 3; k++) {
            double dt = (snd_cue_count_at(k) - t) * 1000.0;
            if (k == 0 && t > 0.3) { beat = 0; continue; }          /* 도중에 봤다 */
            int dv = snd_cue_due(dt, voice_lead(COUNT_VOICE[k]));
            if (dv < 0) break;
            int ds = dt - SND_OUT_LAT_MS > 0 ? (int)lrint(dt - SND_OUT_LAT_MS) : 0;
            if (k == 3) { snd_play_at(SND_GO, 0.0f, 0.6f, 0, 0, ds); go_done = 1; }
            else snd_play_at(SND_COUNT, 0.0f, 0.35f, 0, 0, ds);
            snd_say(COUNT_VOICE[k], 0.0f, k == 3 ? 1.0f : 0.9f, 1.0f, dv);
            beat = k;
        }
    }
    if ((phase == PH_LOBBY || phase == PH_CARD) && ready >= 0) {
        if (last_ready == 0 && ready == 1) snd_play(SND_SELECT, 0.0f, 0.8f);
        last_ready = ready;
    }
}

void snd_cue_card(int64_t at, double tc)
{
    static int64_t done = -1;
    if (!snd_on() || at == done || tc < 0.0) return;
    done = at;
    if (tc < 1.0) cue(SND_CARD_IN, 0.0f, 0.8f, 0, 0);   /* 도중에 봤으면 내지 않는다 */
}

void snd_cue_seats(const phase_msg_t *ph)
{
    static int have;
    static uint8_t seated[PROTO_SEATS], ready[PROTO_SEATS];
    if (!snd_on() || !ph) return;
    if (ph->phase != PH_LOBBY && ph->phase != PH_CARD) { have = 0; return; }
    if (have && ph->phase == PH_CARD && ph->me >= 0 && ph->me < PROTO_SEATS && ph->ready[ph->me] && !ready[ph->me]) {
        int waiting = 0;                             /* 아직 안 누른 사람이 있으면 카운트다운이 곧바로 오지 않는다 */
        for (int s = 0; s < PROTO_SEATS; s++) waiting |= s != ph->me && ph->seated[s] && ph->pane_of[s] >= 0 && !ph->ready[s];
        if (waiting) say(SND_V_READY, 1.0f, 0);
    }
    if (have) {
        for (int s = 0; s < PROTO_SEATS; s++) {
            if (s == ph->me) continue;
            float pan = (float)(s - 1) * 0.4f;
            if (ph->seated[s] && !seated[s]) cue(SND_JOIN, pan, 0.75f, 0, 0);
            else if (ph->seated[s] && ph->ready[s] && !ready[s]) cue(SND_READY, pan, 0.6f, 0, 0);
        }
    }
    memcpy(seated, ph->seated, sizeof seated);
    memcpy(ready, ph->ready, sizeof ready);
    have = 1;
}

void snd_cue_overtime(int64_t at)
{
    static int64_t done = -1;
    if (!snd_on() || at == done) return;
    done = at;
    cue(SND_OVERTIME, 0.0f, 1.0f, 0, 0);
}

void snd_cue_heart(int tick, int fast)
{
    static int last_beat = -1;
    int beat = tick / SND_HEART_TICKS;                  /* 그리는 쪽이 틱을 건너뛰어도 박자마다 한 번 */
    if (!snd_on() || tick < 0 || beat == last_beat) return;
    last_beat = beat;
    if (!fast) cue(SND_HP_LOW, 0.0f, 0.6f, 0, 0);
}

void snd_cue_gate(int64_t at, int fail)
{
    static int64_t done = -1;
    if (!snd_on() || at == done) return;
    done = at;
    cue(fail ? SND_GATE_FAIL : SND_GATE_GO, 0.0f, 1.0f, 0, 0);
    if (!fail) say(SND_V_GATE, 1.0f, 200);
}

void snd_cue_warning(int64_t at, int age_ms)
{
    static int64_t done = -1;
    if (!snd_on() || at == done || age_ms < 250) return;      /* WARNING 글자가 박히는 때(boss/boss_intro_hd.c) */
    done = at;
    if (age_ms < 1500) { cue(SND_WARNING, 0.0f, 1.0f, 0, 0); say(SND_V_WARNING, 1.0f, 0); }
}

/* 랭킹 표: 글자 칸 화면(core/default_screens.c의 screen_ranking)은 아래 줄부터 RANK_START 뒤 gap 간격으로 들어와
 * RANK_SLIDE에 자리를 잡는다. 픽셀 그림은 1등 발표 뒤 표가 다 들어온 모습으로 시작하므로(t가 1.4부터) 줄 소리는 나지 않는다 */
#define RANK_START 0.25
#define RANK_SLIDE 0.3
void snd_cue_rank(int64_t at, double t, int n, int record)
{
    static int64_t cur = -1;
    static unsigned done;
    static int rec_done;
    if (!snd_on() || n <= 0) return;
    if (n > 8) n = 8;
    double gap = n <= 4 ? 0.4 : 1.6 / n;
    if (at != cur) {                                 /* 새 표. 이미 들어온 줄은 내지 않는다 */
        cur = at;
        done = 0;
        rec_done = 0;
        for (int i = 0; i < n; i++) if (t >= RANK_START + (n - 1 - i) * gap + RANK_SLIDE + 0.1) done |= 1u << i;
    }
    for (int i = n - 1; i >= 0; i--) {
        if ((done >> i) & 1) continue;
        if (t < RANK_START + (n - 1 - i) * gap + RANK_SLIDE) continue;
        done |= 1u << i;
        cue(SND_RANK_ROW, 0.0f, i == 0 ? 0.9f : 0.65f, (n - 1 - i) * 3 + (i == 0 ? 2 : 0), 0);
    }
    if (record && !rec_done && t >= RANK_START + (n - 1) * gap + RANK_SLIDE + 0.3) {
        cue(SND_RECORD, 0.0f, 0.9f, 0, 0);
        rec_done = 1;
    }
}

/* 역대 순위의 새 기록 줄이 한 줄 앞지를 때마다 작은 톡, 한 걸음씩 높게(core/toplist.h). started는 시작한 앞지르기 수 */
void snd_cue_top_climb(int64_t at, int started)
{
    static int64_t cur = -1;
    static int done;
    if (!snd_on()) return;
    if (at != cur) { cur = at; done = started > 1 ? started : 0; }   /* 새 표. 도중에 봤으면 지난 것은 내지 않는다 */
    if (started <= done) return;
    done = started;
    cue(SND_MENU, 0.0f, 0.5f, snd_cue_run_step(started), 0);
}

void snd_cue_endword(int64_t at, double t, int finish)
{
    static int64_t done = -1;
    if (!snd_on() || at == done) return;
    done = at;
    if (t < 0.4) say(finish ? SND_V_FINISH : SND_V_TIMEUP, 1.0f, 0);
}

void snd_cue_net(int lost)
{
    if (!snd_on()) return;
    snd_play(lost ? SND_DISCONNECT : SND_RECONNECT, 0.0f, 0.9f);
}

/* ---- 판정 ---- */
static int bonus_lines(const round_result_t *r)      /* 줄마다의 보너스 가지 수 가운데 가장 큰 것(ui/result_hd.c와 같다) */
{
    int nb = 0, n = r->n < 8 ? r->n : 8;
    for (int i = 0; i < n; i++) {
        int k = (r->bonus_comeback[i] > 0) + (r->bonus_perfect[i] > 0) + (r->bonus_fever[i] > 0) + (r->bonus_streak[i] > 0);
        if (k > nb) nb = k;
    }
    return nb;
}

/* 결과 두구두구: 끝 신호("Time!", "Finish!") 뒤 ROLL_FROM부터 공개 ROLL_STOP초 앞까지 점점 촘촘하고 크게 치다가 뚝 멈춘다.
 * 친 때(판정 화면의 시간, fx_end_time)를 돌려준다. 다 쳤으면 -1 */
#define ROLL_FROM 0.85
#define ROLL_STOP 0.06
double snd_cue_roll_at(int i) { return snd_cue_roll_at_p(i, 0); }

/* 사진 판정(ui/fx_end.h)은 돋보기 앞(FX_END_PHOTO_END)에서 같은 모양으로 촘촘해지다 멈추고, 마지막 한 번만 한 박 늦게
 * 공개 순간에 친다 */
double snd_cue_roll_at_p(int i, int photo)
{
    if (i < 0) return -1.0;
    double end = (photo ? FX_END_PHOTO_END : FX_END_REVEAL) - ROLL_STOP, te = ROLL_FROM;
    for (int k = 0; k < i; k++) {
        double f = (te - ROLL_FROM) / (end - ROLL_FROM);
        te += 0.11 - 0.078 * f;                      /* 0.11초 사이에서 0.032초 사이로 */
    }
    if (te > end) return -1.0;
    if (photo) {                                     /* 마지막 한 번(다음 타격이 멈춤 뒤로 넘어간다)은 공개 순간으로 */
        double f = (te - ROLL_FROM) / (end - ROLL_FROM);
        if (te + 0.11 - 0.078 * f > end) return FX_END_REVEAL;
    }
    return te;
}

/* 격파의 "K.O.!": 착지(BOSS_FINISH_MS + BOSS_DIE_LAND_MS)의 쾅 뒤 0.8초. K_KO의 팡파르(2400)보다 앞 */
#define SND_KO_VOICE_MS 1800

/* 공개의 팡파르는 공개 순간에, 목소리는 첫 두 타격 뒤에(VOICE_AFTER) 얹는다 */
#define VOICE_AFTER 0.30

void snd_cue_verdict(const round_result_t *r)
{
    static double last_t = 1e9;
    static int roll, reveal_done, voice_done, bonus_done;
    if (!snd_on() || !r) return;
    double te = fx_end_time(r->t, r->dur), k = te > 0.0 && r->t > 0.0 ? te / r->t : 1.0;   /* 판정 시간 / 실제 시간 */
    int photo = fx_end_photo(r);                     /* 사진 판정: 두구두구가 돋보기 앞에서 멈추고 마지막 한 번이 공개에 */
    if (r->t < last_t) {                             /* 새 판정. 도중에 봤으면 지난 것은 내지 않는다 */
        roll = 0;
        while (snd_cue_roll_at_p(roll, photo) >= 0.0 && snd_cue_roll_at_p(roll, photo) < te) roll++;
        reveal_done = voice_done = te > FX_END_REVEAL;
        bonus_done = fx_end_bonus_shown_p(te, 4, photo);
    }
    last_t = r->t;
    int nb = bonus_lines(r), me = r->me >= 0 && r->me < r->n ? r->me : -1, chase = fx_end_chase(r);
    #define DT(x) (((x) - te) / k * 1000.0)          /* 판정 시간 x까지 남은 실제 ms */
    double roll_end = (photo ? FX_END_PHOTO_END : FX_END_REVEAL) - ROLL_STOP;
    for (double at; (at = snd_cue_roll_at_p(roll, photo)) >= 0.0; roll++) {
        int d = snd_cue_due(DT(at), SND_OUT_LAT_MS);
        if (d < 0) break;
        double f = (at - ROLL_FROM) / (roll_end - ROLL_FROM);
        if (f > 1.0) f = 1.0;                        /* 사진 판정의 마지막 한 번(공개 순간)은 가장 크게 */
        snd_play_at(SND_ROLL, 0.0f, (float)(0.3 + 0.6 * f), (int)(f * 5.0), 0, d);
    }
    /* 보너스 줄: 화면에 한 줄씩 들어오는 때를 앞서 찾아 맞춘다 */
    for (double x = te; x <= te + 0.15 * k && bonus_done < nb; x += 0.005) {
        if (fx_end_bonus_shown_p(x, nb, photo) <= bonus_done) continue;
        int d = snd_cue_due(DT(x), SND_OUT_LAT_MS);
        if (d < 0) break;
        cue_at(SND_BONUS, 0.8f, bonus_done * 2, d);  /* 줄마다 한 음씩 높게 */
        if (bonus_done == 0) say(SND_V_BONUS, 1.0f, snd_cue_due(DT(x), voice_lead(SND_V_BONUS)) > 0 ? snd_cue_due(DT(x), voice_lead(SND_V_BONUS)) : 0);
        bonus_done++;
    }
    /* 공개: 팡파르의 첫 타격이 공개 순간에 */
    int win = me >= 0 && !chase && fxb_win_on(r), lose = me >= 0 && !chase && !r->passed[me];
    if (!reveal_done) {
        int d = snd_cue_due(DT(FX_END_REVEAL), SND_OUT_LAT_MS);
        if (d >= 0) {
            int kind = me < 0 ? SND_PASS : chase ? (r->passed[me] ? SND_CHASE_SAFE : SND_CHASE_CAUGHT)
                     : win ? SND_WIN : lose ? SND_LOSE : SND_PASS;
            snd_play_at(kind, 0.0f, me < 0 ? 0.5f : 1.0f, 0, 0, d);
            reveal_done = 1;
        }
    }
    /* 목소리: 팡파르의 첫 두 타격 뒤에 */
    int v = me < 0 ? -1 : chase ? (r->passed[me] ? SND_V_SAFE : SND_V_CAUGHT) : win ? SND_V_WIN : lose ? SND_V_LOSE : -1;
    if (!voice_done && v >= 0) {
        int d = snd_cue_due(DT(FX_END_REVEAL) + VOICE_AFTER * 1000.0, voice_lead(v));
        if (d >= 0) { say(v, 1.0f, d); voice_done = 1; }
    }
    #undef DT
}

void snd_cue_award(const award_view_t *v, double t)
{
    static double last_t = 1e9;
    static int fired = -1, hopped = -1;
    if (!snd_on() || !v) return;
    award_spot_t o;
    award_show_spot(v, t, &o);
    int hop_key = o.cur >= 0 && o.hop >= 0 ? o.cur * AWARD_SPOT_N + o.hop : -1;
    if (t < last_t) {                                /* 새 공개. 도중에 봤으면 지난 것은 내지 않는다 */
        fired = o.cur >= 0 && o.k > AWARD_SHOW_REVEAL + 2 ? o.cur : -1;
        hopped = o.cur >= 0 && o.hop >= 0 && o.k > AWARD_SPOT_AT[o.hop] + 2 ? hop_key : -1;
    }
    last_t = t;
    /* 오가는 조명이 자리에 닿을 때마다 톡, 한 걸음씩 높게(받는 사람에 닿는 마지막은 아래의 짠). 조명 쪽에서 들린다 */
    if (hop_key >= 0 && hop_key != hopped && o.rows > 1 && o.hop < AWARD_SPOT_N - 1) {
        float pan = o.beam >= 0.0f ? (o.beam / (float)SCREEN_W * 2.0f - 1.0f) * 0.5f : 0.0f;
        cue(SND_MENU, pan, 0.75f, snd_cue_run_step(o.hop + 1), 0);
        hopped = hop_key;
    }
    if (o.cur >= 0 && o.cur != fired && o.k >= AWARD_SHOW_REVEAL) {
        snd_play(SND_AWARD, 0.0f, 0.9f);
        fired = o.cur;
    }
}

/* 1등 발표: tc는 장면의 시간(초). 틱 i(0.05초마다)의 북채, 쾅(FXB_CHAMP_HIT, 하얀 화면)과 "Winner!", 우승 팡파르를
 * 그 틱이 화면에 뜨는 순간에 들리게 앞서 넣는다 */
/* 두구두구: 장면이 뜰 때부터 쾅(FXB_CHAMP_HIT) CHAMP_ROLL_GAP초 앞까지. 사이는 0.11초에서 0.03초로 매끈하게 줄어든다
 * (틱의 50ms 칸에 매이지 않고 그 때에 늦춰 넣는다). 마지막 타(50ms)가 끝나고 쾅까지 숨 한 번(80ms 넘게)이 빈다.
 * 장면의 시간만으로 정해지므로 누구에게나 같은 때에 난다 */
#define CHAMP_ROLL_GAP 0.14
static double champ_roll_end(void) { return FXB_CHAMP_HIT * 0.05 - CHAMP_ROLL_GAP; }

double snd_cue_champ_roll_at(int i)
{
    if (i < 0) return -1.0;
    double end = champ_roll_end(), t = 0.0;
    for (int k = 0; k < i; k++) t += 0.11 - 0.08 * (t / end);
    return t <= end ? t : -1.0;
}

void snd_cue_champ(double tc)
{
    static double last = 1e9;
    static int next = 0, roll = 0;
    if (!snd_on() || tc < 0.0 || fxb_champ_tick(tc) < 0) { last = 1e9; return; }
    if (tc < last) {                                 /* 새 발표. 지난 틱과 타는 내지 않는다(처음 장이 조금 늦어도 첫 타는 낸다) */
        next = (int)ceil(tc * 20.0 - 0.06 * 20.0) < 0 ? 0 : (int)ceil(tc * 20.0 - 0.06 * 20.0);
        for (roll = 0; snd_cue_champ_roll_at(roll) >= 0.0 && snd_cue_champ_roll_at(roll) < tc - 0.06; roll++) {}
    }
    last = tc;
    /* 두구두구: 점점 크게(0.3 -> 1.0) 높게(0 -> 7반음), 두와 구를 번갈아(소리의 두 변형) 좌우로 조금씩 */
    for (double at; (at = snd_cue_champ_roll_at(roll)) >= 0.0; roll++) {
        int d = snd_cue_due((at - tc) * 1000.0, SND_OUT_LAT_MS);
        if (d < 0) break;
        double f = at / champ_roll_end();
        snd_play_at(SND_CHAMP_ROLL, roll % 2 ? 0.15f : -0.15f, (float)(0.3 + 0.7 * f), (int)(f * 7.0), 0, d);
    }
    for (; next < FXB_CHAMP_TICKS; next++) {
        double dt = (next * 0.05 - tc) * 1000.0;
        int lead = next == FXB_CHAMP_HIT ? voice_lead(SND_V_CHAMP) : SND_OUT_LAT_MS;
        if (snd_cue_due(dt, lead) < 0) break;
        int d = dt > SND_OUT_LAT_MS ? (int)lrint(dt - SND_OUT_LAT_MS) : 0;   /* 목소리 때문에 일찍 넣었으면 그만큼 늦춘다 */
        /* 큰북은 북채 그림이 닿는 틱의 낮은 강세만. 두구두구가 촘촘해질수록 작게. 두 손이 함께 치는 마지막 틱(쾅 두 틱 앞)은
         * 쾅 앞의 숨을 메우므로 내지 않는다 */
        int h = fxb_drum_hit(next);                  /* 북채 그림과 같은 함수: 1 왼쪽, 2 오른쪽, 3 둘이 함께 */
        float dg = (float)(0.6 * (1.0 - 0.6 * (next * 0.05 / champ_roll_end())));
        if (h == 1 && next * 0.05 <= champ_roll_end()) snd_play_at(SND_DRUM, -0.35f, dg, 0, 0, d);
        if (h == 2 && next * 0.05 <= champ_roll_end()) snd_play_at(SND_DRUM, 0.35f, dg, 0, 0, d);
        if (next == FXB_CHAMP_HIT) {                 /* 한 틱 하얀 화면: 쾅과 "Winner!" */
            snd_play_at(SND_CRASH, 0.0f, 1.0f, 0, 0, d);
            say(SND_V_CHAMP, 1.0f, snd_cue_due(dt, voice_lead(SND_V_CHAMP)));
        }
        if (next == FXB_CHAMP_HIT + 2) snd_play_at(SND_CHAMP, 0.0f, 1.0f, 0, 0, d);
    }
}

/* ---- 내 조작 ---- */
/* 키를 꾹 누르고 있으면 터미널이 1초에 30번쯤 되풀이한다. 같은 자리의 소리는 gap_ms에 한 번까지만 */
static int act_ok(int slot, int gap_ms)
{
    static int64_t at[8];
    int64_t now = mono_ms();
    if (now - at[slot] < gap_ms) return 0;
    at[slot] = now;
    return 1;
}

#define OAR_EARLY_MS 250             /* 보트: 앞 노질에서 이만큼(config.ini의 cooldown_ticks 5틱) 안에 저으면 엇박 */
void snd_cue_key(int code)
{
    static int64_t oar_at;
    if (!snd_on()) return;
    int left = code == 'a', right = code == 'd';
    switch (atomic_load(&g_pal)) {
    case SND_PAL_ROCK: case SND_PAL_SWAT: case SND_PAL_FOOD:
        if ((left || right) && act_ok(0, 110)) cue(SND_STEP, left ? -0.25f : 0.25f, 0.55f, 0, 0);
        break;
    case SND_PAL_FLAP:
        if ((code == ' ' || code == 'w') && act_ok(1, 80)) cue(SND_WING, 0.0f, 0.7f, 0, 0);
        break;
    case SND_PAL_WEB:
        if ((left || right || code == 'w' || code == 's') && act_ok(2, 90))
            cue(SND_WEB_STEP, left ? -0.3f : right ? 0.3f : 0.0f, 0.6f, code == 'w' ? 2 : code == 's' ? -2 : 0, 0);
        break;
    case SND_PAL_BOAT:
        if (left || right) {                         /* 왼쪽 노는 왼쪽에서, 오른쪽 노는 오른쪽에서 */
            int64_t now = mono_ms();
            if (act_ok(3, 60)) cue(now - oar_at < OAR_EARLY_MS ? SND_OAR_MISS : SND_OAR, left ? -0.7f : 0.7f, 1.0f, left ? -2 : 1, 0);   /* 왼쪽 노는 조금 낮게 */
            oar_at = now;
        } else if (code == 'w' && act_ok(4, 200)) cue(SND_SPLASH, 0.0f, 0.8f, 0, 0);
        else if (code == 'f' && act_ok(5, 200)) cue(SND_FRUIT, 0.0f, 0.8f, 0, 0);
        break;
    case SND_PAL_RUN:
        if ((left || right) && act_ok(0, 120)) cue(SND_LANE, left ? -0.5f : 0.5f, 0.7f, 0, 0);
        else if ((code == 'w' || code == ' ') && act_ok(1, 200)) cue(SND_JUMP, 0.0f, 0.75f, 0, 0);
        else if (code == 's' && act_ok(2, 200)) cue(SND_SLIDE, 0.0f, 0.75f, 0, 0);
        break;
    default: break;
    }
}

void snd_cue_boss_step(int sneak)
{
    static int foot;
    if (!snd_on() || !act_ok(6, sneak ? 420 : 280)) return;
    foot = !foot;
    cue(SND_BOSS_STEP, foot ? -0.12f : 0.12f, sneak ? 0.3f : 0.55f, 0, 0);
}

void snd_cue_boss_jump(void) { if (snd_on()) cue(SND_BOSS_JUMP, 0.0f, 0.75f, 0, 0); }
void snd_cue_boss_land(void) { if (snd_on()) cue(SND_BOSS_LAND, 0.0f, 0.75f, 0, 0); }

/* ---- 보스전 ---- */
void snd_cue_boss(const boss_snap_t *b, int me, uint16_t look, float wave_r)
{
    static int last_tick = -1, last_outcome = BOSS_GOING;
    static int fly_hp, fly_stun, stun_cause, wave_warned, my_hp, my_item, my_sneak, low_tick;
    static int chain, chain_tick;                    /* 팀 연타(boss_chain_next, 화면의 "연타 xN"과 같은 셈) */
    if (!snd_on() || !b) return;
    int fresh = b->tick != last_tick;
    int n = b->n_players < BOSS_PLAYERS ? b->n_players : BOSS_PLAYERS;
    int have = me >= 0 && me < n;
    if (b->tick < last_tick || last_tick < 0) {      /* 새 싸움(또는 처음 봄): 이미 난 승패와 상태는 내지 않는다 */
        last_outcome = b->outcome;
        fly_hp = b->fly.hp;
        fly_stun = b->fly.stun;
        stun_cause = 0;
        wave_warned = boss_view_wave_warn(b) >= 0;
        my_hp = have ? b->p[me].hp : 0;
        my_item = have ? b->p[me].item : 0;
        my_sneak = have ? b->p[me].sneak : 0;
        low_tick = -1000;
        chain = 0;
    }
    last_tick = b->tick;
    if (!fresh) return;
    /* 팀 연타: 초파리 체력이 줄었으면 이번 틱의 맞힘 수(없으면 하나)만큼 잇는다. 맞힘 소리가 연타마다 장음계를 탄다
     * (미니게임에서 점수를 이어 얻을 때와 같은 사다리, snd_cue_run_step) */
    int hit_step = 0;
    if (b->fly.hp < fly_hp) {
        int hits = 0;
        for (int k = 0; k < b->n_ev && k < BOSS_EVENTS; k++)
            hits += b->ev[k].kind == BOSS_EV_SWAT_HIT || b->ev[k].kind == BOSS_EV_SPRAY_HIT;
        for (int k = 0; k < (hits > 0 ? hits : 1); k++) { chain = boss_chain_next(chain, chain_tick, b->tick); chain_tick = b->tick; }
        hit_step = chain >= 2 ? snd_cue_run_step(chain) : 0;
    }
    float mx = have ? (float)b->p[me].x / BOSS_FIX : 0.0f, my = have ? (float)b->p[me].y / BOSS_FIX : 0.0f;
    float ang = (float)look * TWO_PI_F / 65536.0f;
    float fdx = (float)b->fly.x / BOSS_FIX - mx, fdy = (float)b->fly.y / BOSS_FIX - my;
    float fpan = have ? snd_pan_toward(fdx, fdy, ang) : 0.0f;
    for (int k = 0; k < b->n_ev && k < BOSS_EVENTS; k++) {
        const boss_event_t *e = &b->ev[k];
        int mine = have && e->who == me;
        float pan = have ? snd_pan_toward((float)e->x / BOSS_FIX - mx, (float)e->y / BOSS_FIX - my, ang) : 0.0f;
        switch (e->kind) {
        case BOSS_EV_SWAT_HIT:
            cue(SND_SWING, mine ? 0.0f : pan, mine ? 0.8f : 0.3f, 0, 0);
            cue(SND_SWAT, pan, mine ? 1.0f : 0.45f, hit_step, mine);
            break;
        case BOSS_EV_SWAT_MISS: cue(SND_SWING, mine ? 0.0f : pan, mine ? 0.8f : 0.3f, 0, 0); break;
        case BOSS_EV_SPRAY_HIT: cue(SND_SPRAY, mine ? 0.0f : pan, mine ? 0.8f : 0.3f, hit_step, 0); break;
        case BOSS_EV_SPRAY_MISS: cue(SND_SPRAY, mine ? 0.0f : pan, mine ? 0.8f : 0.3f, 0, 0); break;
        case BOSS_EV_TRAP_THROW: cue(SND_TRAP, mine ? 0.0f : pan, mine ? 0.8f : 0.3f, 0, 0); break;
        case BOSS_EV_STUCK: cue(SND_STUCK, pan, 0.9f, 0, 0); stun_cause = 1; break;
        case BOSS_EV_CHARGE: cue(SND_CHARGE, pan, mine ? 1.0f : 0.4f, 0, 0); break;    /* 겨누기 시작: 0.6초 뒤 달린다 */
        case BOSS_EV_HIT_PLAYER: cue(SND_HURT, mine ? 0.0f : pan, mine ? 1.0f : 0.35f, 0, 0); break;
        case BOSS_EV_BLOCK:                          /* 막아 냈다: 장음계로 한 음 높게(화면의 "지금 때려!"와 같이) */
            cue(SND_BLOCK, mine ? 0.0f : pan, mine ? 1.0f : 0.4f, snd_cue_run_step(2), 0);
            stun_cause = 2;
            break;
        case BOSS_EV_DODGE: if (mine) cue(SND_SWING, 0.0f, 0.5f, 0, 0); break;
        case BOSS_EV_WAVE: {                         /* 날갯짓: 바람이 닿는 거리에 있으면 밀려난다 */
            int hit = have && b->p[me].alive && sqrtf(fdx * fdx + fdy * fdy) <= wave_r + 0.5f;
            cue(SND_PUSHED, hit ? 0.0f : fpan, hit ? 0.9f : 0.35f, 0, 0);
            break;
        }
        case BOSS_EV_DEATH: if (mine) cue(SND_DOWNED, 0.0f, 1.0f, 0, 0); else cue(SND_LOSS, pan, 0.4f, 0, 0); break;
        case BOSS_EV_FLY_DOWN: cue(SND_FINISH, fpan, 1.0f, 0, 0); break;           /* 결정타: 멈춘 순간 */
        case BOSS_EV_BAIT: cue(SND_BAIT, mine ? 0.0f : pan, mine ? 0.8f : 0.35f, 0, 0); break;
        case BOSS_EV_EAT: cue(SND_FLY_EAT, fpan, 0.7f, 0, 0); break;
        default: break;
        }
    }
    /* 초파리가 맞아 체력이 줄었다: 줄수록 높고, 3분의 1 아래면 떨림이 붙는다 */
    if (b->fly.hp < fly_hp && b->fly.hp > 0) {
        int hmax = b->fly.hp_max > 0 ? b->fly.hp_max : 1;
        cue(SND_FLY_PAIN, fpan, 0.7f, (hmax - b->fly.hp) * 12 / hmax, b->fly.hp * 3 <= hmax);
    }
    fly_hp = b->fly.hp;
    /* 끈끈이에서 벗어났다(막기에 멈춘 것은 빼고) */
    if (fly_stun > 0 && b->fly.stun == 0 && stun_cause == 1 && b->fly.hp > 0) cue(SND_UNSTUCK, fpan, 0.7f, 0, 0);
    if (b->fly.stun == 0) stun_cause = 0;
    fly_stun = b->fly.stun;
    /* 날갯짓 예고: 화면의 예고(boss_view_wave_warn)가 시작될 때 한 번 */
    int ww = boss_view_wave_warn(b);
    if (ww >= 0 && !wave_warned && b->outcome == BOSS_GOING) cue(SND_WAVE_WARN, fpan, 0.8f, 0, 0);
    wave_warned = ww >= 0;
    if (have) {
        /* 체력이 하나 남았다: 그때 두근, 그 뒤로도 1.5초마다 작게 */
        if (b->p[me].alive && b->p[me].hp == 1 && b->outcome == BOSS_GOING && (my_hp != 1 || b->tick - low_tick >= 30)) {
            cue(SND_HP_LOW, 0.0f, my_hp != 1 ? 1.0f : 0.45f, 0, 0);
            low_tick = b->tick;
        }
        if (b->p[me].item != my_item && b->p[me].alive) cue(SND_WEAPON, 0.0f, 0.7f, 0, 0);
        if (b->p[me].sneak != my_sneak && b->p[me].alive) cue(b->p[me].sneak ? SND_SNEAK_ON : SND_SNEAK_OFF, 0.0f, 0.7f, 0, 0);
        my_hp = b->p[me].hp;
        my_item = b->p[me].item;
        my_sneak = b->p[me].sneak;
    }
    if (b->outcome != last_outcome) {
        /* 화면: 결정타 정지(BOSS_FINISH_MS) 뒤 하얀 번쩍과 격파. 졌으면 BOSS_LOSE_WAIT 뒤(모두 쓰러져 끝났으면 정지 뒤에 그만큼)
         * "졌어요..." 글자. 쾅(K_KO 안에서 출력 지연만큼 앞당김)과 목소리를 그 순간에 맞춘다 */
        if (b->outcome == BOSS_PLAYERS_WIN) {
            snd_play(SND_KO, 0.0f, 1.0f);
            say(SND_V_KO, 1.0f, SND_KO_VOICE_MS - voice_lead(SND_V_KO));   /* 착지의 쾅이 잦아든 뒤, 팡파르 앞 */
        } else if (b->outcome == BOSS_FLY_WINS) {
            int show = BOSS_LOSE_WAIT + (boss_view_finisher(b) != BOSS_FINISH_NONE ? BOSS_FINISH_MS : 0);
            snd_play_at(SND_DEFEAT, 0.0f, 1.0f, 0, 0, show - SND_OUT_LAT_MS);
            say(SND_V_DEFEAT, 1.0f, show - voice_lead(SND_V_DEFEAT));
        }
        last_outcome = b->outcome;
    }
}

/* 날갯소리: 화면의 눈에서 본 초파리의 좌우(snd_pan_toward)와 거리. 가까울수록 크고, 뒤에 있으면 조금 작다(앞뒤를 가리게).
 * 떠 있으면 높고, 끈끈이에 붙어 있으면 작다. 쓰러졌거나 승패가 났으면 끈다 */
void snd_cue_fly(const boss_snap_t *b, const boss_view_t *v)
{
    if (!snd_on() || !b || !v) return;
    int eye = boss_view_eye(b, v);
    if (eye < 0 || b->outcome != BOSS_GOING || b->fly.hp <= 0) { snd_buzz(0.0f, 0.0f, 1.0f); return; }
    float ang = (float)(eye == v->me && v->look_on ? v->look_ang : b->p[eye].ang) * TWO_PI_F / 65536.0f;
    float dx = (float)(b->fly.x - b->p[eye].x) / BOSS_FIX, dy = (float)(b->fly.y - b->p[eye].y) / BOSS_FIX;
    float d = sqrtf(dx * dx + dy * dy), ahead = dx * cosf(ang) + dy * sinf(ang);
    float gain = 1.0f / (1.0f + 0.22f * d);
    if (ahead < 0.0f) gain *= 0.7f;
    if (b->fly.stun) gain *= 0.5f;
    snd_buzz(snd_pan_toward(dx, dy, ang), gain * 0.8f, b->fly.air ? 1.3f : (b->fly.charging ? 1.15f : 1.0f));
}
