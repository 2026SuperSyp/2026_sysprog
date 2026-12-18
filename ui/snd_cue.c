/* 게임의 사건을 효과음으로(ui/snd_cue.h). 무엇을 언제 내는지는 여기 한 곳에 모은다. */
#include "ui/snd_cue.h"
#include "ui/snd.h"
#include "ui/fx_big.h"
#include "ui/fx_end.h"
#include "ui/fx_hud.h"
#include "ui/hd.h"
#include "core/combo.h"
#include "protocol.h"
#include "stage.h"

#include <math.h>

#define TWO_PI_F 6.2831853f

/* ---- 미니게임 ---- */
void snd_cue_juice(int tick, int ev, int combo, int fever, int state)
{
    static int last_tick = -1, last_state = STAGE_PLAYING, loss_tick = -1000;
    if (!snd_on()) return;
    if (tick < last_tick) { last_state = STAGE_PLAYING; loss_tick = -1000; }      /* 새 판 */
    last_tick = tick;
    if (fever) {
        snd_play(SND_FEVER, 0.0f, 0.9f);
    } else if (ev & COMBO_EV_STEP) {
        int mark = fxh_mark(combo - 1, combo);
        int kind = mark == 30 ? SND_COMBO30 : mark == 20 ? SND_COMBO20 : mark == 10 ? SND_COMBO10 : mark == 5 ? SND_COMBO5
                 : mark == 3 ? SND_COMBO3 : SND_GAIN;
        snd_play(kind, 0.0f, mark ? 0.9f : 0.6f);
    }
    if ((ev & COMBO_EV_LOSS) && tick - loss_tick >= 6) {          /* 실점이 이어지면 0.3초에 한 번만 */
        snd_play(SND_LOSS, 0.0f, 0.8f);
        loss_tick = tick;
    }
    if (state == STAGE_DOWN && last_state != STAGE_DOWN) snd_play(SND_OUT, 0.0f, 0.9f);
    last_state = state;
}

void snd_cue_clock(int tick, int ticks_left, int n_ticks, int fast)
{
    static int last_tick = -1, last_sec = -1;
    if (!snd_on()) return;
    if (tick < last_tick) last_sec = -1;
    if (tick == last_tick) return;
    last_tick = tick;
    if (n_ticks <= FXH_TEN || ticks_left > FXH_TEN || ticks_left <= 0) return;      /* 10초보다 짧은 판에는 없다 */
    int sec = (ticks_left + 19) / 20;                /* 남은 초(올림): 10, 9, ... 1 */
    if (sec != last_sec && !fast) snd_play(SND_CLOCK, 0.0f, sec <= 3 ? 1.0f : 0.6f);
    last_sec = sec;
}

/* ---- 단계 ---- */
void snd_cue_phase(int phase, int64_t at, double t, int ready)
{
    static int64_t cur_at = -1;
    static int cur = -1, beat = -1, go_done = 1, last_ready = -1;
    if (!snd_on()) return;
    if (at != cur_at || phase != cur) {              /* 새 단계 */
        if (phase == PH_VERDICT && cur == PH_PLAY) snd_play(SND_TIMEUP, 0.0f, 0.9f);
        if (phase == PH_PLAY && cur == PH_READY && !go_done) snd_play(SND_GO, 0.0f, 1.0f);
        if (phase == PH_READY) { beat = -1; go_done = 0; }
        cur = phase;
        cur_at = at;
        last_ready = ready;
    }
    if (phase == PH_READY) {
        /* 카운트다운의 숫자는 그림과 같은 함수로(ui/card_hd.c). 3, 2, 1은 같은 음, 시작은 높은 음 */
        card_count_t c = card_count_at(t);
        int k = c.go ? 3 : 3 - c.digit;
        if (k > beat) {
            if (k == 3) { snd_play(SND_GO, 0.0f, 1.0f); go_done = 1; }
            else snd_play(SND_COUNT, 0.0f, 0.9f);
            beat = k;
        }
    }
    if ((phase == PH_LOBBY || phase == PH_CARD) && ready >= 0) {
        if (last_ready == 0 && ready == 1) snd_play(SND_SELECT, 0.0f, 0.8f);
        last_ready = ready;
    }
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

void snd_cue_verdict(const round_result_t *r)
{
    static double last_t = 1e9, last_te = -1.0;
    if (!snd_on() || !r) return;
    double te = fx_end_time(r->t, r->dur);
    if (r->t < last_t) last_te = te > 0.1 ? te - 0.06 : -1.0;     /* 새 판정. 도중에 봤으면 지난 것은 내지 않는다 */
    last_t = r->t;
    int nb = bonus_lines(r);
    if (fx_end_bonus_shown(te, nb) > fx_end_bonus_shown(last_te, nb)) snd_play(SND_BONUS, 0.0f, 0.8f);
    if (last_te < FX_END_REVEAL && te >= FX_END_REVEAL) {
        int me = r->me >= 0 && r->me < r->n ? r->me : -1;
        if (me < 0) snd_play(SND_PASS, 0.0f, 0.5f);                /* 관전 */
        else if (fxb_win_on(r)) snd_play(SND_WIN, 0.0f, 1.0f);
        else if (!r->passed[me]) snd_play(SND_LOSE, 0.0f, 0.9f);
        else snd_play(SND_PASS, 0.0f, 0.9f);                       /* 비겨서 통과 */
    }
    last_te = te;
}

void snd_cue_award(const award_view_t *v, double t)
{
    static double last_t = 1e9;
    static int fired = -1;
    if (!snd_on() || !v) return;
    award_spot_t o;
    award_show_spot(v, t, &o);
    if (t < last_t) fired = o.cur >= 0 && o.k > AWARD_SHOW_REVEAL + 2 ? o.cur : -1;   /* 새 공개. 도중에 봤으면 지난 것은 내지 않는다 */
    last_t = t;
    if (o.cur >= 0 && o.cur != fired && o.k >= AWARD_SHOW_REVEAL) {
        snd_play(SND_AWARD, 0.0f, 0.9f);
        fired = o.cur;
    }
}

void snd_cue_champ(int c)
{
    static int last = -1;
    if (!snd_on() || c < 0) return;
    if (c < last) last = -1;                         /* 새 발표 */
    int from = last + 1 > c - 2 ? last + 1 : c - 2;  /* 건너뛴 틱은 두 틱까지만 따라잡는다(도중에 봤으면 한꺼번에 치지 않는다) */
    for (int i = from; i <= c; i++) {
        int h = fxb_drum_hit(i);                     /* 북채 그림과 같은 함수: 1 왼쪽, 2 오른쪽, 3 둘이 함께 */
        if (h == 1 || h == 3) snd_play(SND_DRUM, -0.35f, h == 3 ? 1.0f : 0.8f);
        if (h == 2 || h == 3) snd_play(SND_DRUM, 0.35f, h == 3 ? 1.0f : 0.8f);
        if (i == FXB_CHAMP_HIT) snd_play(SND_CRASH, 0.0f, 1.0f);          /* 한 틱 하얀 화면 */
        if (i == FXB_CHAMP_HIT + 2) snd_play(SND_CHAMP, 0.0f, 1.0f);
    }
    last = c;
}

/* ---- 보스전 ---- */
void snd_cue_boss(const boss_snap_t *b, int me, uint16_t look)
{
    static int last_tick = -1, last_outcome = BOSS_GOING;
    if (!snd_on() || !b) return;
    int fresh = b->tick != last_tick;
    if (b->tick < last_tick || last_tick < 0) last_outcome = b->outcome;  /* 새 싸움(또는 처음 봄): 이미 난 승패는 내지 않는다 */
    last_tick = b->tick;
    int n = b->n_players < BOSS_PLAYERS ? b->n_players : BOSS_PLAYERS;
    int have = me >= 0 && me < n;
    float mx = have ? (float)b->p[me].x / BOSS_FIX : 0.0f, my = have ? (float)b->p[me].y / BOSS_FIX : 0.0f;
    float ang = (float)look * TWO_PI_F / 65536.0f;
    for (int k = 0; fresh && k < b->n_ev && k < BOSS_EVENTS; k++) {
        const boss_event_t *e = &b->ev[k];
        int mine = have && e->who == me;
        float pan = have ? snd_pan_toward((float)e->x / BOSS_FIX - mx, (float)e->y / BOSS_FIX - my, ang) : 0.0f;
        switch (e->kind) {
        case BOSS_EV_SWAT_HIT:
            snd_play(SND_SWING, mine ? 0.0f : pan, mine ? 0.8f : 0.3f);
            snd_play(SND_SWAT, pan, mine ? 1.0f : 0.45f);
            break;
        case BOSS_EV_SWAT_MISS: snd_play(SND_SWING, mine ? 0.0f : pan, mine ? 0.8f : 0.3f); break;
        case BOSS_EV_SPRAY_HIT:
        case BOSS_EV_SPRAY_MISS: snd_play(SND_SPRAY, mine ? 0.0f : pan, mine ? 0.8f : 0.3f); break;
        case BOSS_EV_TRAP_THROW: snd_play(SND_TRAP, mine ? 0.0f : pan, mine ? 0.8f : 0.3f); break;
        case BOSS_EV_STUCK: snd_play(SND_STUCK, pan, 0.9f); break;
        case BOSS_EV_CHARGE: snd_play(SND_CHARGE, pan, mine ? 1.0f : 0.4f); break;    /* 겨누기 시작: 0.6초 뒤 달린다 */
        case BOSS_EV_HIT_PLAYER: snd_play(SND_HURT, mine ? 0.0f : pan, mine ? 1.0f : 0.35f); break;
        case BOSS_EV_BLOCK: snd_play(SND_BLOCK, mine ? 0.0f : pan, mine ? 1.0f : 0.4f); break;
        case BOSS_EV_DODGE: if (mine) snd_play(SND_SWING, 0.0f, 0.5f); break;
        case BOSS_EV_WAVE: snd_play(SND_SWING, pan, 0.45f); break;              /* 날갯짓의 바람 */
        case BOSS_EV_DEATH: snd_play(mine ? SND_OUT : SND_LOSS, mine ? 0.0f : pan, mine ? 1.0f : 0.4f); break;
        default: break;
        }
    }
    if (b->outcome != last_outcome) {
        if (b->outcome == BOSS_PLAYERS_WIN) snd_play(SND_KO, 0.0f, 1.0f);     /* 결정타 정지 뒤 쾅, 이어서 팡파르 */
        else if (b->outcome == BOSS_FLY_WINS) snd_play(SND_DEFEAT, 0.0f, 1.0f);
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
