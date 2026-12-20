/* fx_pane.c : 미니게임 진행 화면의 칸 안 손맛. 무엇이 보이는지는 fx_pane.h에 있다.
 *
 * 근거. 아케이드와 닌텐도 게임의 손맛 기법 가운데 20틱/초와 Sixel(바뀐 곳만 보낸다)에 맞는 것을 골랐다.
 *   - 맞은 순간 대상만 흰 실루엣 한 틱(국소 impact frame). 1틱이 60프레임 게임의 3프레임이라 한 틱이면 충분하다
 *   - 멈춤(hit stop)은 화면 전체가 아니라 당사자 칸의 그림만. 2~4명이 같이 하므로 다른 사람의 화면은 멈추지 않고, 4명이면
 *     Smash Ultimate처럼 0.862배로 줄인다. 자주 나는 약한 사건은 멈추지 않는다. 게임 진행은 서버에 있으므로 건드리지 않는다
 *   - 흔들림은 대상 그림만, 크게 시작해 잦아들고, 땅 위는 좌우, 공중은 위아래(Sakurai의 hit stop 설명)
 *   - 깜빡임: 같은 칸의 흰 실루엣은 FXP_SIL_GAP틱에 한 번까지(1초에 3번 이하), 도장은 한 번 뜨고 어두워지며 사라진다.
 *     화면 전체를 번쩍이지 않고, 넓은 빨간 면을 깜빡이지 않는다. 멈춤 동안에는 스테이지의 칸 번쩍임(한 칸 건너 한 칸을
 *     한 색으로 덮는 것)을 걷어 낸 그림을 둔다(번쩍임을 멈춤만큼 늘이지 않는다)
 *   - 기호와 큰 연출은 드물게: 초파리의 기호는 역전, 실수, 막판에만, FXP_SYM_GAP틱에 하나
 *
 * 사건은 받은 것만으로 가린다. 내 칸의 득점은 콤보의 판정 한 마디(ui/juice.c)가 나온 틱이고 그 세기를 그대로 쓴다.
 * 실점은 점수가 내려간 틱, 맞음은 스테이지가 칸을 나쁜 색(C_BAD)으로 번쩍인 틱이나 크게 잃은 틱, 탈락과 부활은 상태가
 * 바뀐 틱이다. 초파리 칸은 판정을 여기서 같은 규칙으로 고르고(24틱에 한 번), 맞음은 초파리 그림이 맞은 모습(어두운 겹눈)이
 * 된 틱이다. 대상의 자리는 칸 그림에서 그림(.spr)을 맞춰 찾는다: 사람은 피부색 칸에서, 초파리는 뇌 연출(ui/brain_fx.c)이
 * 찾은 겹눈 자리에서 시작한다. 못 찾으면 칸 테두리에 효과를 준다.
 *
 * 그리는 것은 모두 격자 칸(ui/arcade.h)이다. 게임 칸의 한 픽셀이 격자 한 칸이다. */
#include "ui/fx_pane.h"
#include "ui/fx_parts.h"
#include "ui/brain_fx.h"
#include "brain.h"
#include "stage.h"
#include "core/combo.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const rgb_t INK = { 0x1c, 0x16, 0x30 }, PAPER = { 0xff, 0xff, 0xff }, SHADE = { 0x0e, 0x0a, 0x1a };

static rgb_t mixc(rgb_t a, rgb_t b, float k) { return hd_mix(a, b, k); }

/* ---- 사건 판정 ---- */
static const char *const WORD[FXP_WORDS] = { "", "좋아!", "접전!", "PERFECT", "부활!", "앗!", "실수!", "아웃!" };
const char *fxp_word_text(int w) { return w > 0 && w < FXP_WORDS ? WORD[w] : ""; }

#define NEVER     (-1000000)
#define BIG_LOSS  5              /* 한 틱에 이만큼 이상 잃으면 맞은 것으로 친다 */
#define JUDGE_GAP 24             /* 초파리의 판정은 이만큼(틱)에 한 번까지(ui/juice.c와 같다) */
#define CLOSE_GAP 2              /* 판정 "접전!"(ui/juice.c의 "아슬!"): 얻은 뒤에도 상대와 이만큼 안쪽(ui/juice.c와 같다) */
#define HURT_GAP  16             /* 초파리가 맞은 모습이 된 것을 따로 치는 최소 틱 */

void fxp_track_reset(fxp_track_t *t)
{
    memset(t, 0, sizeof *t);
    t->judge_tick = t->hurt_tick = NEVER;
}

int fxp_continuous(unsigned rise) { return __builtin_popcount(rise & 0x3FFu) >= 5; }
int fxp_steady(unsigned rise, int gain) { return gain <= 2 && __builtin_popcount(rise) >= 6; }

static fxp_event_t ev(int kind, int tier, int good, int word) { return (fxp_event_t){ kind, tier, good, word }; }

static fxp_event_t gain_event(int tier)
{
    return ev(FXP_GAIN, tier, 1, tier == 3 ? FXP_W_PERFECT : (tier == 2 ? FXP_W_CLOSE : FXP_W_GOOD));
}

fxp_event_t fxp_classify(fxp_track_t *t, int subject, const fxp_obs_t *o)
{
    fxp_event_t e = ev(FXP_NONE, 0, 0, FXP_W_NONE);
    if (!t->have || o->tick < t->last.tick) {
        fxp_track_reset(t);
        t->have = 1;
        t->last = *o;
        return e;
    }
    if (o->tick == t->last.tick) return e;
    const fxp_obs_t *p = &t->last;
    int d = o->score - p->score, gap = o->tick - p->tick;
    t->rise = (gap >= 32 ? 0u : t->rise << gap) | (d > 0 ? 1u : 0u);
    t->fall = (gap >= 32 ? 0u : t->fall << gap) | (d < 0 ? 1u : 0u);
    /* 점수가 틱마다 오르는 판(달린 거리, 저은 거리)의 득점과, 틱마다 내려가는 판의 작은 실점은 사건이 아니다 */
    int rising = fxp_steady(t->rise, d), falling = fxp_continuous(t->fall), bad_flash = o->flash < 0 && p->flash >= 0;
    if (subject == FXP_ME) {
        if (p->state == STAGE_PLAYING && o->state == STAGE_DOWN) e = ev(FXP_DOWN, 3, 0, FXP_W_DOWN);
        else if (p->state == STAGE_DOWN && o->state == STAGE_PLAYING) e = ev(FXP_REVIVE, 2, 1, FXP_W_REVIVE);
        else if (o->state != STAGE_PLAYING) { /* 탈락했거나 끝났다: 사건 없음 */ }
        else if (bad_flash || d <= -BIG_LOSS) e = ev(FXP_HIT, 2, 0, FXP_W_OUCH);
        else if (d < 0) { if (!falling) e = ev(FXP_LOSS, 1, 0, FXP_W_OOPS); }
        else if (o->judge > JUDGE_NONE && o->judge <= JUDGE_CLOSE && !rising)
            e = gain_event(o->judge == JUDGE_PERFECT ? 3 : (o->judge == JUDGE_CLOSE ? 2 : 1));
    } else {
        /* 초파리: 맞은 모습이 된 틱과 큰 득점(나와 붙은 득점, 평균보다 훨씬 큰 득점)만. 평범한 득점은 상대의 일상이고,
         * 점수만 내려간 것은 대개 다음 틱에 맞은 모습으로 온다 */
        int onset = o->hurt && !p->hurt;
        if ((onset && o->tick - t->hurt_tick >= HURT_GAP) || bad_flash) {
            e = ev(FXP_HIT, 2, 0, FXP_W_OUCH);
            t->hurt_tick = o->tick;
        } else if (d > 0) {
            if (o->tick - t->judge_tick >= JUDGE_GAP) {
                int tier = 1;
                if (t->gain_n >= 2 && (long)d * 10 * t->gain_n >= t->gain_sum * 16) tier = 3;
                else if (abs(o->score - o->rival) <= CLOSE_GAP) tier = 2;
                t->judge_tick = o->tick;
                if (tier >= 2 && !rising) e = gain_event(tier);
            }
            t->gain_sum += d;
            t->gain_n++;
        }
    }
    t->last = *o;
    return e;
}

/* ---- 때 ---- */
int fxp_hold_ticks(int kind, int tier, int n_players)
{
    int base = kind == FXP_DOWN ? 5 : (kind == FXP_HIT ? 3 : (kind == FXP_GAIN && tier >= 3 ? 2 : 1));
    float f = n_players >= 4 ? 0.862f : (n_players == 3 ? 0.925f : 1.0f);
    int h = (int)lroundf((float)base * f);
    return h < 1 ? 1 : h;
}

void fxp_shake(const fxp_event_t *e, int hold, int age, int air, int *dx, int *dy)
{
    *dx = *dy = 0;
    if (!e || e->good || e->kind == FXP_NONE || hold < 1 || age < 0 || age >= hold) return;
    int amp = e->tier >= 2 ? 2 : 1, m = (int)lroundf((float)amp * (float)(hold - age) / (float)hold);
    if (age == 0 && m < 1) m = 1;
    int v = age % 2 ? -m : m;
    if (air) *dy = v; else *dx = v;
}

int fxp_stamp_life(int tier, int good)
{
    static const int life[2][4] = { { 0, 6, 8, 12 }, { 0, 8, 10, 14 } };
    return tier >= 1 && tier <= 3 ? life[good ? 1 : 0][tier] : 0;
}

fxp_look_t fxp_stamp_look(int tier, int good, int age)
{
    fxp_look_t l = { 0 };
    int life = fxp_stamp_life(tier, good);
    if (age < 0 || age >= life) return l;
    int m = age >= 2 ? (age - 1) / 2 : 0;                /* 찍힌 뒤 두 틱은 그 자리, 그 뒤로 두 틱에 한 칸 */
    if (m > 6) m = 6;
    l.visible = 1;
    l.pop = age == 0;
    l.dy = good ? -m : m;
    l.fade = age >= life - 3;
    return l;
}

void fxp_dir_reset(fxp_dir_t *d)
{
    memset(d, 0, sizeof *d);
    d->start = d->last_sil = d->hold_end = NEVER;
}

int fxp_direct(fxp_dir_t *d, int tick, const fxp_event_t *e, int n_players)
{
    if (!e || e->kind == FXP_NONE) return 0;
    if (d->active && tick >= d->start && tick < d->start + d->hold) return 0;       /* 멈춰 있는 동안은 받지 않는다 */
    int live = d->active && tick >= d->start && tick - d->start < fxp_stamp_life(d->ev.tier, d->ev.good);
    if (live && (e->tier < d->ev.tier || (e->tier == d->ev.tier && tick - d->start < 4))) return 0;
    d->ev = *e;
    d->start = tick;
    d->active = 1;
    int h = fxp_hold_ticks(e->kind, e->tier, n_players);
    if (h > 1 && tick < d->hold_end + FXP_HOLD_GAP) h = 1;
    d->hold = h;
    if (h > 1) d->hold_end = tick + h;
    d->sil = tick - d->last_sil >= FXP_SIL_GAP;
    if (d->sil) d->last_sil = tick;
    return 1;
}

int fxp_frozen(const fxp_dir_t *d, int tick) { return d->active && d->hold > 1 && tick > d->start && tick < d->start + d->hold; }

/* ---- 초파리의 기호 ---- */
void fxp_sym_reset(fxp_sym_t *s)
{
    memset(s, 0, sizeof *s);
    s->start = s->last_hurt = NEVER;
}

int fxp_symbol(fxp_sym_t *s, const fxp_sym_in_t *in)
{
    if (!s->have || in->tick < s->tick) {
        fxp_sym_reset(s);
        s->have = 1;
        s->tick = in->tick;
        s->prev_flip = in->flip;
        s->prev_left = in->ticks_left;
        return FXP_SYM_NONE;
    }
    if (in->tick == s->tick) return FXP_SYM_NONE;
    int pick = FXP_SYM_NONE;
    if (in->fly_hurt) {                                  /* 실수: 뒤처지고 있거나 잇따르면 화남, 아니면 어지러움 */
        pick = in->me - in->fly >= 1 || in->tick - s->last_hurt <= 60 ? FXP_SYM_ANGER : FXP_SYM_STARS;
        s->last_hurt = in->tick;
    } else if (in->flip > 0 && s->prev_flip <= 0) {      /* 내가 앞질렀다: 깜짝 */
        pick = FXP_SYM_BANG;
    } else if ((s->prev_left > 200 && in->ticks_left <= 200) || (s->prev_left > 60 && in->ticks_left <= 60)) {
        if (in->fly <= in->me + CLOSE_GAP) pick = FXP_SYM_SWEAT;     /* 막판인데 뒤처지거나 붙어 있다: 땀 */
    }
    s->tick = in->tick;
    s->prev_flip = in->flip;
    s->prev_left = in->ticks_left;
    if (pick == FXP_SYM_NONE || in->tick - s->start < FXP_SYM_GAP) return FXP_SYM_NONE;
    s->sym = pick;
    s->start = in->tick;
    return pick;
}

/* ---- 칸 그림 읽기 ---- */
int fxp_flash_find(const canvas_t *c, color_t *col, int *parity)
{
    if (!c || c->w < 4 || c->h < 4) return 0;
    /* 짝수 쪽과 홀수 쪽에서 가장 많은 색과 그 몫. 덮인 쪽은 거의 다 한 색이다. 거의 빈 칸에서는 덮이지 않은 쪽도 바탕색이
     * 90%쯤 되므로 더 꽉 찬 쪽을 고른다 */
    int best[2] = { 0, 0 }, share[2] = { 0, 0 }, tot[2] = { 0, 0 };
    static int cnt[2][256];
    memset(cnt, 0, sizeof cnt);
    for (int y = 0; y < c->h; y++)
        for (int x = 0; x < c->w; x++) { int q = (x + y) % 2; cnt[q][c->px[y * c->w + x]]++; tot[q]++; }
    for (int q = 0; q < 2; q++) {
        for (int k = 1; k < 256; k++) if (cnt[q][k] > cnt[q][best[q]]) best[q] = k;
        share[q] = cnt[q][best[q]] * 1000 / (tot[q] ? tot[q] : 1);
    }
    int par = share[1] > share[0] ? 1 : 0, b = best[par];
    if (share[par] < 850) return 0;
    if (cnt[!par][b] * 100 >= tot[!par] * 40) return 0;  /* 다른 쪽도 그 색이면 그냥 한 색 바탕이다 */
    *col = (color_t)b;
    *parity = par;
    return 1;
}

/* 앞 틱의 그림을 가로로 dx 민 것의 (x, y). 밖이면 -1 */
static int prev_at(const canvas_t *prev, int dx, int x, int y)
{
    int sx = x - dx;
    return sx < 0 || sx >= prev->w ? -1 : prev->px[y * prev->w + sx];
}

/* (x, y) 둘레 5x5에서 덮이지 않은 칸이 앞 틱의 그림을 d 민 것과 모두 같은가. 같으면 맞춰 본 칸 수, 아니면 0 */
static int still_around(const canvas_t *c, const canvas_t *prev, int parity, int d, int x, int y)
{
    int n = 0;
    for (int q = -2; q <= 2; q++)
        for (int r = -2; r <= 2; r++) {
            int nx = x + r, ny = y + q;
            if (nx < 0 || ny < 0 || nx >= c->w || ny >= c->h || ((nx + ny) & 1) == parity) continue;
            if (prev_at(prev, d, nx, ny) != c->px[ny * c->w + nx]) return 0;
            n++;
        }
    return n;
}

void fxp_deflash(canvas_t *c, color_t col, int parity, const canvas_t *prev)
{
    /* 덮인 칸의 둘레는 덮이지 않은 쪽이다. 둘레 5x5가 앞 틱의 그림과 모두 같으면 그 둘레는 가만히 있었으므로 앞 틱의 색을
     * 쓴다(가는 획이 그대로 남는다). 스테이지가 같은 틱에 칸을 가로로 흔들었을 수 있고(-3~3칸) 세상이 흘러가는 판도 있어서,
     * 밀어 보는 양은 칸마다 따로 고른다(칸 전체에서 가장 많이 맞는 양부터). 둘레가 바뀌었으면 네 이웃 가운데 많은 색
     * (같으면 왼쪽, 오른쪽, 위, 아래 순서) */
    if (prev && (prev->w != c->w || prev->h != c->h)) prev = NULL;
    int order[7], no = 0;
    if (prev) {
        long best = -1;
        int dx = 0;
        for (int d = -3; d <= 3; d++) {
            long n = 0, m = 0;                           /* 맞춰 본 칸과 맞은 칸(밀려서 밖으로 나간 칸은 세지 않는다) */
            for (int y = 0; y < c->h; y++)
                for (int x = (y + parity + 1) % 2; x < c->w; x += 2) {
                    int v = prev_at(prev, d, x, y);
                    if (v < 0) continue;
                    m++;
                    n += v == c->px[y * c->w + x];
                }
            long q = m ? n * 100000 / m : 0;
            if (q > best || (q == best && abs(d) < abs(dx))) { best = q; dx = d; }
        }
        order[no++] = dx;
        for (int a = 0; a <= 3; a++)
            for (int sgn = -1; sgn <= 1; sgn += 2)
                if (a * sgn != dx && !(a == 0 && sgn > 0)) order[no++] = a * sgn;
    }
    for (int y = 0; y < c->h; y++)
        for (int x = (y + parity) % 2; x < c->w; x += 2) {
            int i = y * c->w + x;
            if (c->px[i] != col) continue;
            int was = -1, bn = 0;
            for (int k = 0; k < no; k++) {               /* 둘레가 가장 넓게 맞는 양(같으면 앞의 것) */
                int v = prev_at(prev, order[k], x, y), m = v >= 0 ? still_around(c, prev, parity, order[k], x, y) : 0;
                if (m > bn) { bn = m; was = v; }
            }
            if (was >= 0 && bn >= 8) { c->px[i] = (color_t)was; continue; }
            color_t nb[4];
            int n = 0;
            static const int D[4][2] = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } };
            for (int k = 0; k < 4; k++) {
                int nx = x + D[k][0], ny = y + D[k][1];
                if (nx >= 0 && ny >= 0 && nx < c->w && ny < c->h) nb[n++] = c->px[ny * c->w + nx];
            }
            int bi = 0, bc = 0;
            for (int a = 0; a < n; a++) {
                int k = 0;
                for (int b = 0; b < n; b++) k += nb[b] == nb[a];
                if (k > bc) { bc = k; bi = a; }
            }
            if (n) c->px[i] = nb[bi];
        }
}

/* 그림 한 장(틀): 빈 곳이 아닌 칸과 피부색 칸의 자리 */
#define TP_MAX 16
typedef struct { const color_t *px; int w, h, air, n_skin; int8_t sx[96], sy[96]; } tmpl_t;
static tmpl_t TP[TP_MAX];
static int n_tp, tp_ready;

static void tmpl_add(sprite_id_t id, int air)
{
    for (int f = 0; f < ui_sprite_frames(id) && n_tp < TP_MAX; f++) {
        tmpl_t *t = &TP[n_tp];
        t->px = ui_sprite_pixels(id, f, &t->w, &t->h);
        if (!t->px || t->w > 40 || t->h > 40) continue;
        t->air = air;
        t->n_skin = 0;
        for (int y = 0; y < t->h; y++)
            for (int x = 0; x < t->w; x++)
                if (t->px[y * t->w + x] == CX_TAN && t->n_skin < 96) { t->sx[t->n_skin] = (int8_t)x; t->sy[t->n_skin] = (int8_t)y; t->n_skin++; }
        if (t->n_skin >= 3) n_tp++;
    }
}

/* 미니게임의 사람(ui/assets/person.spr)과 플래핑 플라이의 날개 단 사람(그 스테이지의 그림). 파일이 없으면 그 틀은 없다
 * (읽지 못한 그림은 로그에 경고를 남기므로 먼저 있는지 본다). 날개 단 사람은 스테이지 폴더의 그림이라, 그림을 찾는 곳의
 * 하나인 ui/assets/ 에서 두 층 올라간 길로 부른다(스테이지 폴더 설정은 건드리지 않는다) */
static void tmpl_init(void)
{
    tp_ready = 1;
    if (access("ui/assets/person.spr", R_OK) == 0) tmpl_add(ui_sprite_load("person"), 0);
    if (access("stages/flap/assets/person_wing.spr", R_OK) == 0) tmpl_add(ui_sprite_load("../../stages/flap/assets/person_wing"), 1);
}

/* 그림을 (x, y)에 놓았을 때 맞는 칸 수와 맞춰 본 칸 수(*seen). skip 짝(번쩍임이 덮은 칸)은 보지 않는다.
 * 틀린 칸이 lim을 넘으면 그만 센다(-1) */
static int match(const canvas_t *c, const color_t *px, int w, int h, int x, int y, int skip, int lim, int *seen)
{
    int ok = 0, bad = 0, n = 0;
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            color_t s = px[j * w + i];
            int cx = x + i, cy = y + j;
            if (s == C_NONE || (skip >= 0 && ((cx + cy) & 1) == skip)) continue;
            n++;
            if (cx >= 0 && cy >= 0 && cx < c->w && cy < c->h && c->px[cy * c->w + cx] == s) ok++;
            else if (++bad > lim) return -1;
        }
    *seen = n;
    return ok;
}

static int opaque_of(const color_t *px, int w, int h)
{
    int n = 0;
    for (int i = 0; i < w * h; i++) n += px[i] != C_NONE;
    return n;
}

/* 맞춘 몫이 먼저(천분율), 같으면 많이 맞은 쪽 */
static int score_of(int m, int seen) { return m * 1000 / (seen > 0 ? seen : 1) + m; }

int fxp_find_person(const canvas_t *c, int skip, fxp_target_t *t)
{
    memset(t, 0, sizeof *t);
    if (!c || c->w != PANE_W || c->h != PANE_H) return 0;
    if (!tp_ready) tmpl_init();
    static int16_t kx[2048], ky[2048];
    int nk = 0;
    for (int y = 0; y < PANE_H; y++)
        for (int x = 0; x < PANE_W && nk < 2048; x++)
            if (c->px[y * PANE_W + x] == CX_TAN) { kx[nk] = (int16_t)x; ky[nk] = (int16_t)y; nk++; }
    if (nk < 2) return 0;
    enum { TW = PANE_W + 80, TH = PANE_H + 80 };
    static uint16_t tried[TW * TH];                      /* 이 틀로 이미 맞춰 본 자리 */
    static uint16_t gen;
    int best = -1, bi = -1, bx = 0, by = 0;
    for (int f = 0; f < n_tp; f++) {
        const tmpl_t *tp = &TP[f];
        if (++gen == 0) { memset(tried, 0, sizeof tried); gen = 1; }
        int op = opaque_of(tp->px, tp->w, tp->h), lim = skip >= 0 ? op / 8 + 1 : op / 4;
        for (int k = 0; k < nk; k++)
            for (int j = 0; j < tp->n_skin; j++) {
                int x = kx[k] - tp->sx[j], y = ky[k] - tp->sy[j], seen = 0;
                if (x < -40 || y < -40 || x >= PANE_W || y >= PANE_H) continue;
                uint16_t *tr = &tried[(y + 40) * TW + x + 40];
                if (*tr == gen) continue;
                *tr = gen;
                int m = match(c, tp->px, tp->w, tp->h, x, y, skip, lim, &seen);
                if (m < 0 || seen * 5 < op * 2 || m * 4 < seen * 3) continue;
                int q = score_of(m, seen);
                if (q > best) { best = q; bi = f; bx = x; by = y; }
            }
    }
    if (bi < 0) return 0;
    *t = (fxp_target_t){ .found = 1, .x = bx, .y = by, .w = TP[bi].w, .h = TP[bi].h, .px = TP[bi].px, .air = TP[bi].air };
    return 1;
}

int fxp_find_fly(const canvas_t *c, int skip, fxp_target_t *t)
{
    memset(t, 0, sizeof *t);
    if (!c || c->w != PANE_W || c->h != PANE_H) return 0;
    /* 겹눈 덩어리는 번쩍임에 끊기므로 자리는 번쩍임을 걷어 낸 그림에서 찾고, 그림 맞추기는 덮이지 않은 칸으로 한다 */
    const canvas_t *look = c;
    static canvas_t *tmp;
    if (skip >= 0) {
        if (!tmp) tmp = canvas_new(PANE_W, PANE_H);
        if (!tmp) return 0;
        memcpy(tmp->px, c->px, (size_t)PANE_W * PANE_H);
        int n[256] = { 0 }, b = 0;
        for (int y = 0; y < PANE_H; y++)
            for (int x = 0; x < PANE_W; x++) if (((x + y) & 1) == skip) n[c->px[y * PANE_W + x]]++;
        for (int k = 1; k < 256; k++) if (n[k] > n[b]) b = k;
        fxp_deflash(tmp, (color_t)b, skip, NULL);
        look = tmp;
    }
    int cx, cy;
    if (!brain_fx_find_fly(look, &cx, &cy)) return 0;
    /* 뇌 연출이 준 자리는 두 겹눈의 가운데에서 조금 아래다. 그림의 왼쪽 위는 그 둘레에서 맞춰 본다 */
    static const sprite_id_t ids[4] = { SPR_FLY_IDLE, SPR_FLY_EAT, SPR_FLY_JUMP, SPR_FLY_HIT };
    int best = -1, bk = 0, bx = 0, by = 0, bw = 0, bh = 0;
    const color_t *bpx = NULL;
    for (int k = 0; k < 4; k++) {
        int w, h;
        const color_t *px = ui_sprite_pixels(ids[k], 0, &w, &h);
        if (!px) continue;
        int op = opaque_of(px, w, h);
        for (int y = cy - h / 2 - 5; y <= cy - h / 2 + 5; y++)
            for (int x = cx - w / 2 - 4; x <= cx - w / 2 + 4; x++) {
                int seen = 0, m = match(c, px, w, h, x, y, skip, op / 3, &seen);
                if (m < 0 || m * 10 < seen * 7) continue;
                int q = score_of(m, seen);
                if (q > best) { best = q; bk = k; bx = x; by = y; bw = w; bh = h; bpx = px; }
            }
    }
    if (best < 0) return 0;
    *t = (fxp_target_t){ .found = 1, .x = bx, .y = by, .w = bw, .h = bh, .px = bpx, .air = ids[bk] == SPR_FLY_JUMP,
                         .hurt = ids[bk] == SPR_FLY_HIT, .eat = ids[bk] == SPR_FLY_EAT };
    return 1;
}

/* 대상의 칸(찾은 그림의 빈 곳이 아닌 칸) */
static int tgt_px(const fxp_target_t *t, int x, int y)
{
    int i = x - t->x, j = y - t->y;
    if (!t->found || i < 0 || j < 0 || i >= t->w || j >= t->h || x < 0 || y < 0 || x >= PANE_W || y >= PANE_H) return 0;
    return t->px[j * t->w + i] != C_NONE;
}

/* 번쩍임을 걷어 낸 그림에서 대상을 그림(.spr)대로 다시 칠한다(한 칸 건너 덮였던 가는 획을 되살린다) */
static void paint_target(canvas_t *c, const fxp_target_t *t)
{
    for (int y = t->y; y < t->y + t->h; y++)
        for (int x = t->x; x < t->x + t->w; x++)
            if (tgt_px(t, x, y)) c->px[y * PANE_W + x] = t->px[(y - t->y) * t->w + x - t->x];
}

/* ---- 진행 화면 ---- */
static struct {
    int on, tick, round, me, n_ticks, n;
    fxp_track_t track[FXP_SUBJECTS];
    fxp_dir_t dir[FXP_SUBJECTS];
    fxp_target_t tgt[FXP_SUBJECTS];      /* 사건 틱의 그림에서 찾은 대상 */
    canvas_t *hold[FXP_SUBJECTS];        /* 사건 틱의 그림(스테이지의 번쩍임을 걷어 낸 것) */
    canvas_t *prev[FXP_SUBJECTS];        /* 번쩍임이 없던 마지막 그림(번쩍임을 걷어 낼 때 가만히 있던 곳의 색) */
    int has_prev[FXP_SUBJECTS];
    canvas_t *work;
    fxp_sym_t sym;
    int sym_kind, sym_start;
    fxp_target_t fly_now;                /* 이번 틱의 초파리(기호의 자리) */
    int judge_tick;                      /* 마지막으로 본 판정 한 마디의 틱 */
    int band[FXP_SUBJECTS];              /* 지금 도장의 띠(칸의 위에서부터). 찍힐 때 정한다 */
    int no_stamp[FXP_SUBJECTS];          /* 지금 연출은 도장 없이(스테이지가 맞은 몸 옆에 제 글을 쓴다) */
    int place[FXP_SUBJECTS];             /* 도장 곁 콤보 줄의 자리(FXP_COMBO_*). 찍힐 때 정한다 */
    int combo, combo_bump;               /* 이 틱의 내 콤보(위 띠의 딱지와 같은 값)와 숫자가 막 올랐는지 */
    int notice_y0, notice_y1, notice_tick;   /* 판 전체의 알림이 초파리 칸에 쓴 줄과 그 틱 */
    int wing;                            /* 이 판의 내 칸에서 날개 단 사람(플래핑 플라이)을 보았다 */
    uint32_t hist[FXP_SUBJECTS][PANE_H]; /* 줄마다 최근 32틱에 바빴는지(fxp_rows_note) */
} S;

static uint32_t hash3(uint32_t a, uint32_t b, uint32_t c)
{
    uint32_t h = a * 0x9e3779b1u ^ (b + 0x7f4a7c15u) * 0x85ebca6bu ^ (c + 0x165667b1u) * 0xc2b2ae35u;
    h ^= h >> 15; h *= 0x2c1b3c6du; h ^= h >> 12;
    return h;
}

static void reset_subject(int s)
{
    fxp_track_reset(&S.track[s]);
    fxp_dir_reset(&S.dir[s]);
    S.tgt[s].found = 0;
}

void fx_pane_reset(void)
{
    for (int s = 0; s < FXP_SUBJECTS; s++) { reset_subject(s); S.has_prev[s] = 0; S.no_stamp[s] = 0; S.place[s] = FXP_COMBO_OFF; }
    S.notice_tick = NEVER;
    S.wing = 0;
    memset(S.hist, 0, sizeof S.hist);
    fxp_sym_reset(&S.sym);
    S.sym_kind = FXP_SYM_NONE;
    S.sym_start = NEVER;
    S.fly_now.found = 0;
    S.judge_tick = NEVER;
    fxq_reset();
    fxq_decal_reset();
}

/* 칸 그림의 번쩍임: 있으면 1과 색, 짝 */
typedef struct { int on, par; color_t col; } flash_t;

static int flash_sign(const flash_t *f) { return !f->on ? 0 : (f->col == C_BAD ? -1 : (f->col == C_GOOD || f->col == C_GREEN ? 1 : 0)); }

/* 칸 그림을 dst에 옮기고 번쩍임을 걷어 낸다 */
static void clean_copy(canvas_t *dst, const canvas_t *live, const flash_t *f, int s)
{
    memcpy(dst->px, live->px, (size_t)PANE_W * PANE_H);
    if (f->on) fxp_deflash(dst, f->col, f->par, S.has_prev[s] ? S.prev[s] : NULL);
}

/* ---- 도장의 띠 ----
 * 찍힐 때 한 번 정하고 그 도장이 사라질 때까지 둔다(떠 있는 동안 남은 시간이나 안내가 바뀌어도 뛰지 않는다). 내 칸의 기본
 * 자리는 스테이지가 칸 위쪽 띠 바로 밑에 쓰는 한 줄("이제 혼자서!", "좋아요!". 30째 줄까지)보다 밑인 38째 줄이다: 가장 높이
 * 떠오른 PERFECT(6칸 위, 윤곽선 1칸)도 그 줄에 닿지 않는다. 할 일 안내(25째 줄까지)도 그 위다. 칸 그림의 그 자리나 바로
 * 옆에 글(음식 골라 먹기의 탑 위 "콤보!", 달리기의 "쿵!", 보트의 "지금!")이 있으면 비어 있는 다음 후보로 간다 */
#define BAND_ME  38
#define BAND_FLY 24
#define BAND_MARGIN 3            /* 도장 둘레에서 비어 있어야 하는 줄 */
#define NOTE_Y0  13              /* 탈락한 사람에게 뜨는 안내(ui/play_hd.c의 note, 15째 줄부터 두 줄). 의성어가 피한다 */
#define NOTE_Y1  41
static const int CAND_ME[] = { BAND_ME, 44, 50, 56, 62, 68, 30, 22 };   /* 68 밑은 스테이지의 아래 띠(단, 쓴, 짠 같은 줄) 자리라 쓰지 않는다 */
static const int CAND_FLY[] = { BAND_FLY, 32, 40, 48, 56, 64, 16 };

int fxp_row_busy(const canvas_t *c, int y)
{
    if (!c || y < 0 || y >= c->h) return 0;
    int x0 = c->w / 2 - 40 < 0 ? 0 : c->w / 2 - 40, x1 = c->w / 2 + 40 > c->w ? c->w : c->w / 2 + 40, n = 0;
    const color_t *row = c->px + (size_t)y * (size_t)c->w;
    for (int x = x0 + 1; x < x1; x++) n += row[x] != row[x - 1];
    return n;
}

void fxp_rows_note(uint32_t hist[], const canvas_t *c)
{
    for (int y = 0; y < PANE_H; y++) hist[y] = (hist[y] << 1) | (uint32_t)(c && fxp_row_busy(c, y) >= FXP_BUSY_EDGES);
}

static int row_taken(uint32_t h) { return (h & 1u) || __builtin_popcount(h) > FXP_BUSY_TICKS; }

void fxp_band_rows(int band, int good, int *y0, int *y1)
{
    int th = pf_cap() + 2, m = 6;                        /* 글자 높이(윤곽선 포함)와 떠오르거나 처지는 칸(fxp_stamp_look) */
    *y0 = good ? band - m - 1 : band - 1;                /* 좋은 일: 떠오른 자리와 반짝임. 나쁜 일: 처진 자리와 방울, 그림자 */
    *y1 = good ? band + th + 1 : band + m + th + 5;
}

int fxp_band_pick(const uint32_t hist[], int subject, int good, int lo)
{
    const int *cand = subject == FXP_FLY ? CAND_FLY : CAND_ME;
    int n = subject == FXP_FLY ? (int)(sizeof CAND_FLY / sizeof CAND_FLY[0]) : (int)(sizeof CAND_ME / sizeof CAND_ME[0]);
    int best = -1, best_score = 1 << 30;
    for (int i = 0; i < n; i++) {
        int b = cand[i], y0, y1, score = 0;
        if (b < lo) continue;
        fxp_band_rows(b, good, &y0, &y1);
        if (y0 < 0 || y1 >= PANE_H) continue;
        for (int y = y0 - BAND_MARGIN; y <= y1 + BAND_MARGIN; y++)
            if (y >= 0 && y < PANE_H) score += row_taken(hist[y]);
        score = score * 3 + i;                           /* 바쁜 줄 하나는 후보 세 칸만큼: 기본 자리 가까이를 고른다 */
        if (score < best_score) { best = b; best_score = score; }
    }
    return best >= 0 ? best : (lo > cand[0] ? lo : cand[0]);
}

/* ---- 도장 곁의 콤보 ---- */
void fxp_band_rows_combo(int band, int good, int place, int *y0, int *y1)
{
    fxp_band_rows(band, good, y0, y1);
    if (good && place == FXP_COMBO_BELOW) *y1 += FXP_COMBO_H;
}

/* 줄 [y0, y1]과 그 둘레의 바쁜 줄 수. 둘레는 BAND_MARGIN보다 두 줄 넓다: 글자의 맨 위와 맨 아래 몇 줄은 색이 덜 바뀌어
 * 바쁜 줄로 잡히지 않는다(콤보 줄은 스테이지의 글에 붙지 않아야 한다) */
#define COMBO_MARGIN (BAND_MARGIN + 2)
static int rows_busy(const uint32_t hist[], int y0, int y1)
{
    int n = 0;
    for (int y = y0 - COMBO_MARGIN; y <= y1 + COMBO_MARGIN; y++)
        if (y >= 0 && y < PANE_H) n += row_taken(hist[y]);
    return n;
}

int fxp_band_pick_combo(const uint32_t hist[], int good, int lo, int side_ok, int *place)
{
    *place = FXP_COMBO_OFF;
    if (!good) return fxp_band_pick(hist, FXP_ME, good, lo);
    int n = (int)(sizeof CAND_ME / sizeof CAND_ME[0]), best = -1, best_cost = 1 << 30, best_place = FXP_COMBO_OFF;
    for (int i = 0; i < n; i++) {
        if (CAND_ME[i] < lo) continue;
        for (int pl = FXP_COMBO_BELOW; pl <= FXP_COMBO_SIDE; pl++) {
            int y0, y1;
            if (pl == FXP_COMBO_SIDE && !side_ok) continue;
            fxp_band_rows_combo(CAND_ME[i], 1, pl, &y0, &y1);
            if (y0 < 0 || y1 >= PANE_H) continue;
            /* fxp_band_pick과 같은 값(바쁜 줄 하나는 후보 세 칸). 옆은 두 칸 뒤로 가는 값: 밑을 먼저 */
            int cost = rows_busy(hist, y0, y1) * 3 + i + (pl == FXP_COMBO_SIDE ? 2 : 0);
            if (cost >= best_cost) continue;
            best = CAND_ME[i];
            best_cost = cost;
            best_place = pl;
        }
    }
    if (best < 0) return fxp_band_pick(hist, FXP_ME, good, lo);
    *place = best_place;
    return best;
}

int fxp_combo_side_ok(int tw, int cw) { return tw + FXP_COMBO_GAP + cw <= PANE_W - 6; }   /* 양쪽 반짝임 세 칸씩 */

int fxp_stamp_left(int tw, int cw, int place)
{
    if (place == FXP_COMBO_SIDE) {
        int l = (PANE_W - (tw + FXP_COMBO_GAP + cw)) / 2;
        return l < 3 ? 3 : l;
    }
    int l = PANE_W / 2 - tw / 2;
    if (l + tw > PANE_W - 1) l = PANE_W - 1 - tw;
    return l < 1 ? 1 : l;
}

void fxp_combo_xy(int tx0, int sy, int tw, int cw, int place, int *x, int *y)
{
    int th = pf_cap() + 2;
    if (place == FXP_COMBO_SIDE) {
        *x = tx0 + tw + FXP_COMBO_GAP;
        *y = sy + (th - FXP_COMBO_H) / 2 + 1;
    } else {                                             /* 밑: 도장의 그림자(PERFECT는 두 칸) 바로 밑 가운데 */
        *x = tx0 + (tw - cw) / 2;
        *y = sy + th + 2;
    }
}

/* ---- 판 전체의 알림의 줄(초파리 칸) ---- */
static const int CAND_NOTE[] = { FXP_NOTICE_Y, 46, 22, 58, 70, 82, 16 };

int fxp_notice_pick(const uint32_t hist[], int h, const int ban[][2], int nb)
{
    int n = (int)(sizeof CAND_NOTE / sizeof CAND_NOTE[0]), best = -1, best_cost = 1 << 30;
    for (int i = 0; i < n; i++) {
        int y = CAND_NOTE[i], busy = 0, hit = 0;
        if (y < 0 || y + h > PANE_H) continue;
        for (int r = y - 1; r <= y + h; r++)
            if (r >= 0 && r < PANE_H) busy += row_taken(hist[r]);
        for (int k = 0; k < nb; k++) hit += y <= ban[k][1] + 1 && ban[k][0] <= y + h;
        int cost = (busy + 40 * hit) * 3 + i;            /* 피할 것(초파리)에 걸치는 것이 바쁜 줄보다 훨씬 나쁘다 */
        if (cost < best_cost) { best = y; best_cost = cost; }
    }
    return best >= 0 ? best : FXP_NOTICE_Y;
}

/* 도장 글자(윤곽선까지)의 너비와 콤보 줄의 너비(두 자리 숫자까지 잡은 것: 숫자가 늘어도 도장이 옆으로 뛰지 않는다) */
static int word_w(int word)
{
    pf_ink_t k = { PAPER, PAPER, INK, SHADE, 1, 1 };
    return px_text(NULL, 0, 0, fxp_word_text(word), &k);
}

static int combo_w_max(void) { return (int)ceilf(tx_w(FXP_COMBO_SIZE, "콤보 x88")); }

/* 사건에 맞춰 알갱이, 의성어, 자국을 낸다. t는 대상(못 찾았으면 found가 0이고 도장 자리에서 터뜨린다) */
static void start_parts(int s, const fxp_event_t *e, const fxp_target_t *t, int tick, const hud_t *h, const canvas_t *clean)
{
    float cx = t->found ? (float)t->x + (float)t->w * 0.5f : (float)PANE_W * 0.5f;
    float cy = t->found ? (float)t->y + (float)t->h * 0.5f : 32.0f;
    float foot = t->found ? (float)(t->y + t->h - 1) : cy;
    uint32_t seed = hash3((uint32_t)tick, (uint32_t)s, (uint32_t)e->kind);
    switch (e->kind) {
    case FXP_GAIN:
        fxq_emit(FXQ_POP, e->tier, s, cx, cy, tick, seed);
        if (e->tier >= 3) fxq_emit(FXQ_CONFETTI, 3, s, cx, cy - 2.0f, tick, seed ^ 0x51u);
        break;
    case FXP_REVIVE:
        fxq_emit(FXQ_POP, 2, s, cx, cy, tick, seed);
        if (t->found) fxq_emit(FXQ_DUST, 2, s, cx, foot, tick, seed ^ 0x33u);
        break;
    case FXP_LOSS:
        if (t->found) fxq_emit(FXQ_DUST, 1, s, cx, foot, tick, seed);
        break;
    case FXP_HIT:
    case FXP_DOWN:                                       /* 사람은 머리 쪽에서(파리채, 천장, 장애물이 위나 앞에서 온다) */
        fxq_emit(FXQ_SPARK, e->tier, s, cx, t->found && s == FXP_ME ? (float)t->y + 3.0f : cy, tick, seed);
        if (e->kind == FXP_DOWN && t->found) fxq_emit(FXQ_DUST, 3, s, cx, foot, tick, seed ^ 0x77u);
        break;
    }
    /* 의성어: 내 칸은 탈락만(스테이지가 맞은 순간의 글("쿵!", 점수)을 이미 그리는 판이 많다). 초파리 칸은 맞음과 먹은 큰
     * 득점. 대상의 왼쪽 위(스테이지가 그리는 글은 대개 오른쪽이나 바로 위다) */
    int w = -1;
    if (e->kind == FXP_DOWN) w = FXQ_W_KWANG;
    else if (e->kind == FXP_HIT && s == FXP_FLY) w = h->brain_stim && h->brain_stim[BR_BITTER] > 0.05f ? FXQ_W_YUCK : FXQ_W_TAK;
    else if (e->kind == FXP_GAIN && s == FXP_FLY && t->eat && e->tier >= 2) w = FXQ_W_GULP;
    if (w >= 0 && t->found && fxq_word_ok(s == FXP_FLY, h->fly_say)) {
        /* 도장과 다른 줄에: 도장의 띠와 (내 칸이면) 탈락 뒤에 뜨는 부활 안내를 피해 그 아래로(없으면 위로) */
        fxq_rows_t ban[2];
        int nb = 0;
        if (S.dir[s].active && !S.no_stamp[s]) { fxp_band_rows_combo(S.band[s], e->good, S.place[s], &ban[0].y0, &ban[0].y1); nb++; }
        if (s == FXP_ME) { ban[nb].y0 = NOTE_Y0; ban[nb].y1 = NOTE_Y1; nb++; }
        fxq_word(s, t->x - 2, fxq_word_fit(t->y + t->h / 2 + 8, fxq_word_h(w), ban, nb), w, tick);
    }
    /* 자국: 맞은 대상의 발밑 바닥에 */
    if ((e->kind == FXP_HIT || e->kind == FXP_DOWN) && t->found) fxq_decal_add(s, clean, (int)cx, (int)foot, tick);
}

/* 맞은 순간 스테이지가 맞은 몸 옆에 제 글을 쓰는 판인가: 플래핑 플라이(내 칸의 날개 단 사람)는 부딪힌 사람과 초파리의 몸
 * 옆에 "쿵!"을 쓴다. 그 판의 맞음에는 같은 뜻의 도장("실수!")을 찍지 않는다. 칸이 기둥(거미줄과 파리지옥)으로 가득해 줄마다
 * 바빠서 도장의 띠가 빈 줄을 가리지 못하고 "쿵!"에 붙거나 겹치기 때문이다. 멈춤, 흰 실루엣, 알갱이는 그대로다.
 * 내 칸에서 한 번 보면 그 판 내내 기억한다(초파리 칸의 맞음은 내 칸을 한 번 찾아본다) */
static int own_hit_word(const canvas_t *mine, int skip)
{
    fxp_target_t t;
    if (!S.wing && mine && fxp_find_person(mine, skip, &t) && t.air) S.wing = 1;
    return S.wing;
}

/* 도장의 띠를 고르는 아래 한계: 부활 안내(15~38째 줄)와 마지막 3초의 큰 숫자(16~42째 줄)가 떠 있으면 그 밑에서만 */
static int band_lo(int s, const hud_t *h)
{
    if (s == FXP_FLY) return 0;
    if (h->out) return 44;
    if (h->ticks_left < 60) return 50;
    return 0;
}

void fx_pane_step(const hud_t *h, const canvas_t *mine, int me, int n, const canvas_t *fly)
{
    if (!h) return;
    /* 카운트다운(규칙 카드에서 이어지는 진행 화면, ui/card_hd.c의 art_count)은 판의 길이를 모르고 칸이 비어 있다. 지난 판의
     * 마지막 틱에 떠 있던 연출(도장, 알갱이, 멈춘 그림, 기호)이 카운트다운 내내 남지 않게 지운다 */
    if (h->n_ticks <= 0 || h->time_hidden) { fx_pane_reset(); return; }
    if (!mine || mine->w != PANE_W || mine->h != PANE_H) return;
    S.combo = h->juice.on ? h->juice.combo : 0;          /* 도장 곁의 콤보 줄은 위 띠의 딱지와 같은 값을 쓴다 */
    S.combo_bump = h->juice.on && h->juice.gain_age < 2;
    int tick = h->n_ticks - 1 - h->ticks_left;
    if (tick < 0) tick = 0;
    if (S.on && tick == S.tick && h->round == S.round && me == S.me) return;
    if (!S.on || tick < S.tick || h->round != S.round || h->n_ticks != S.n_ticks) fx_pane_reset();
    else if (me != S.me) { reset_subject(FXP_ME); fxq_decal_reset(); }   /* 관전하는 칸이 바뀌었다 */
    S.on = 1;
    S.tick = tick;
    S.round = h->round;
    S.me = me;
    S.n_ticks = h->n_ticks;
    S.n = n;
    if (fly && (fly->w != PANE_W || fly->h != PANE_H)) fly = NULL;

    const canvas_t *live[FXP_SUBJECTS] = { mine, fly };
    flash_t fl[FXP_SUBJECTS] = { { 0 }, { 0 } };
    for (int s = 0; s < FXP_SUBJECTS; s++) {
        if (live[s]) fl[s].on = fxp_flash_find(live[s], &fl[s].col, &fl[s].par);
        if (!S.hold[s]) S.hold[s] = canvas_new(PANE_W, PANE_H);
        if (!S.prev[s]) S.prev[s] = canvas_new(PANE_W, PANE_H);
    }
    if (!S.work) S.work = canvas_new(PANE_W, PANE_H);
    if (!S.hold[FXP_ME] || !S.hold[FXP_FLY] || !S.prev[FXP_ME] || !S.prev[FXP_FLY] || !S.work) return;

    /* 본 것 */
    fxp_obs_t o = { .tick = tick, .score = h->my_score, .rival = h->fly_score,
                    .state = h->out == STAGE_DOWN ? STAGE_DOWN : (h->out == STAGE_DONE ? STAGE_DONE : STAGE_PLAYING),
                    .flash = flash_sign(&fl[FXP_ME]) };
    const juice_view_t *j = &h->juice;
    if (j->on && j->judge > JUDGE_NONE && j->judge_age < JUICE_NEVER) {
        int jt = j->tick - j->judge_age;
        if (jt > S.judge_tick) {
            if (tick - jt <= 2) o.judge = j->judge;
            S.judge_tick = jt;
        }
    }
    fxp_target_t ft = { 0 };
    if (fly) fxp_find_fly(fly, fl[FXP_FLY].on ? fl[FXP_FLY].par : -1, &ft);
    fxp_obs_t fo = { .tick = tick, .score = h->fly_score, .rival = h->my_score, .state = STAGE_PLAYING, .flash = flash_sign(&fl[FXP_FLY]),
                     .hurt = ft.hurt };
    fxp_event_t e[FXP_SUBJECTS] = { fxp_classify(&S.track[FXP_ME], FXP_ME, &o), fxp_classify(&S.track[FXP_FLY], FXP_FLY, &fo) };
    for (int s = 0; s < FXP_SUBJECTS; s++) {                     /* 줄마다 바쁜가(도장의 띠). 번쩍임은 걷어 내고 본다 */
        if (!live[s]) continue;
        if (fl[s].on) { clean_copy(S.work, live[s], &fl[s], s); fxp_rows_note(S.hist[s], S.work); }
        else fxp_rows_note(S.hist[s], live[s]);
    }
    if (!fl[FXP_ME].on) fxq_still_step(FXP_ME, mine, tick);        /* 바닥이 가만히 있는지는 번쩍임이 없는 틱으로만 센다 */
    if (fly && !fl[FXP_FLY].on) fxq_still_step(FXP_FLY, fly, tick);

    if (h->fast) {                                       /* 빨리 감는 동안은 아무것도 하지 않는다 */
        fxp_dir_reset(&S.dir[FXP_ME]);
        fxp_dir_reset(&S.dir[FXP_FLY]);
        S.sym_kind = FXP_SYM_NONE;
    }
    for (int s = 0; s < FXP_SUBJECTS && !h->fast; s++) {
        if (!live[s] || !fxp_direct(&S.dir[s], tick, &e[s], n)) continue;
        /* 높이는 지금 정해 사라질 때까지 둔다. 내 칸의 좋은 도장은 곁의 콤보 줄 자리까지, 초파리 칸의 도장은 판 전체의 알림이
         * 쓰는 줄을 피해 고른다 */
        S.place[s] = FXP_COMBO_OFF;
        if (s == FXP_ME && e[s].good && h->juice.on) {
            int side = fxp_combo_side_ok(word_w(e[s].word), combo_w_max());
            S.band[s] = fxp_band_pick_combo(S.hist[s], 1, band_lo(s, h), side, &S.place[s]);
        } else if (s == FXP_FLY && S.notice_tick >= tick - 1) {
            uint32_t hs[PANE_H];
            memcpy(hs, S.hist[s], sizeof hs);
            for (int y = S.notice_y0; y <= S.notice_y1; y++)
                if (y >= 0 && y < PANE_H) hs[y] |= 1u;
            S.band[s] = fxp_band_pick(hs, s, e[s].good, band_lo(s, h));
        } else {
            S.band[s] = fxp_band_pick(S.hist[s], s, e[s].good, band_lo(s, h));
        }
        clean_copy(S.hold[s], live[s], &fl[s], s);       /* 사건 틱의 그림을 잡아 둔다 */
        fxp_target_t t = { 0 };
        int skip = fl[s].on ? fl[s].par : -1;
        if (s == FXP_ME) fxp_find_person(live[s], skip, &t);
        else fxp_find_fly(live[s], skip, &t);
        if (t.found && fl[s].on) paint_target(S.hold[s], &t);
        S.tgt[s] = t;
        if (s == FXP_ME && t.found && t.air) S.wing = 1;
        S.no_stamp[s] = e[s].kind == FXP_HIT && own_hit_word(mine, fl[FXP_ME].on ? fl[FXP_ME].par : -1);
        start_parts(s, &e[s], &t, tick, h, S.hold[s]);
    }
    /* 멈추지 않는 사건의 다음 틱(흰 외곽선): 대상이 움직였을 수 있어 지금 그림에서 다시 찾는다 */
    for (int s = 0; s < FXP_SUBJECTS; s++) {
        fxp_dir_t *d = &S.dir[s];
        if (d->active && d->hold == 1 && tick - d->start == 1 && live[s]) {
            if (s == FXP_ME) fxp_find_person(live[s], fl[s].on ? fl[s].par : -1, &S.tgt[s]);
            else fxp_find_fly(live[s], fl[s].on ? fl[s].par : -1, &S.tgt[s]);
        }
    }
    /* 초파리의 기호와 그 자리 */
    fxp_sym_in_t si = { .tick = tick, .ticks_left = h->ticks_left, .me = h->my_score, .fly = h->fly_score, .flip = h->flip,
                        .fly_hurt = e[FXP_FLY].kind == FXP_HIT };
    int sym = fxp_symbol(&S.sym, &si);
    if (sym != FXP_SYM_NONE) { S.sym_kind = sym; S.sym_start = tick; }
    S.fly_now = fxp_frozen(&S.dir[FXP_FLY], tick) ? S.tgt[FXP_FLY] : ft;
    for (int s = 0; s < FXP_SUBJECTS; s++)
        if (live[s] && !fl[s].on) { memcpy(S.prev[s]->px, live[s]->px, (size_t)PANE_W * PANE_H); S.has_prev[s] = 1; }
}

int fx_pane_stamp_y(int subject)
{
    if (subject < 0 || subject >= FXP_SUBJECTS || !S.on || !S.dir[subject].active || S.no_stamp[subject]) return -1;
    const fxp_dir_t *d = &S.dir[subject];
    fxp_look_t l = fxp_stamp_look(d->ev.tier, d->ev.good, S.tick - d->start);
    return l.visible ? S.band[subject] + l.dy : -1;
}

/* 지금 보이는 콤보 줄의 글과 왼쪽 위(칸 기준, 튀는 칸까지). 도장 글자의 왼쪽은 tx0에 */
static int combo_line(char *buf, size_t cap, int *x, int *y, int *tx0)
{
    int sy = fx_pane_stamp_y(FXP_ME);
    const fxp_dir_t *d = &S.dir[FXP_ME];
    if (sy < 0 || !d->ev.good || S.place[FXP_ME] == FXP_COMBO_OFF || S.combo < 2) return 0;
    snprintf(buf, cap, "콤보 x%d", S.combo);
    int tw = word_w(d->ev.word), cw = (int)ceilf(tx_w(FXP_COMBO_SIZE, buf));
    *tx0 = fxp_stamp_left(tw, combo_w_max(), S.place[FXP_ME]);
    fxp_combo_xy(*tx0, sy, tw, cw, S.place[FXP_ME], x, y);
    *y -= S.combo_bump;                                  /* 숫자가 막 올랐다: 한 칸 튄다 */
    return 1;
}

int fx_pane_combo_at(int *x, int *y, int *n)
{
    char buf[32];
    int tx0;
    if (!S.on || !combo_line(buf, sizeof buf, x, y, &tx0)) return 0;
    *n = S.combo;
    return 1;
}

int fx_pane_notice_pick(int h)
{
    int ban[2][2], nb = 0;
    if (S.on && S.fly_now.found) {                       /* 초파리와 그 머리 위 기호(느낌표는 머리 위 10칸까지) */
        ban[nb][0] = S.fly_now.y - 12;
        ban[nb][1] = S.fly_now.y + S.fly_now.h + 2;
        nb++;
    }
    if (fx_pane_stamp_y(FXP_FLY) >= 0) {                 /* 떠 있는 초파리 도장 */
        fxp_band_rows(S.band[FXP_FLY], S.dir[FXP_FLY].ev.good, &ban[nb][0], &ban[nb][1]);
        nb++;
    }
    return fxp_notice_pick(S.hist[FXP_FLY], h, (const int (*)[2])ban, nb);
}

void fx_pane_notice_rows(int y0, int y1)
{
    S.notice_y0 = y0;
    S.notice_y1 = y1;
    S.notice_tick = S.tick;
}

/* 사건 틱의 그림을 보여 주는 동안인가(사건 틱 포함) */
static int showing_hold(int s)
{
    const fxp_dir_t *d = &S.dir[s];
    return S.on && d->active && S.hold[s] && S.tick >= d->start && S.tick < d->start + d->hold;
}

const canvas_t *fx_pane_canvas(int subject, const canvas_t *live)
{
    if (subject < 0 || subject >= FXP_SUBJECTS) return live;
    return showing_hold(subject) ? S.hold[subject] : live;
}

/* 대상만 (dx, dy) 옮긴 그림을 w에 만든다. 대상이 비운 자리는 같은 줄의 가까운 바탕 색으로 메운다 */
static void move_target(canvas_t *w, const canvas_t *base, const fxp_target_t *t, int dx, int dy)
{
    memcpy(w->px, base->px, (size_t)PANE_W * PANE_H);
    for (int y = t->y; y < t->y + t->h; y++)
        for (int x = t->x; x < t->x + t->w; x++) {
            if (!tgt_px(t, x, y)) continue;
            color_t fill = C_BG;
            int got = 0;
            for (int k = 1; k < 24 && !got; k++) {
                if (x - k >= 0 && !tgt_px(t, x - k, y)) { fill = base->px[y * PANE_W + x - k]; got = 1; }
                else if (x + k < PANE_W && !tgt_px(t, x + k, y)) { fill = base->px[y * PANE_W + x + k]; got = 1; }
            }
            w->px[y * PANE_W + x] = fill;
        }
    for (int y = t->y; y < t->y + t->h; y++)
        for (int x = t->x; x < t->x + t->w; x++) {
            int nx = x + dx, ny = y + dy;
            if (tgt_px(t, x, y) && nx >= 0 && ny >= 0 && nx < PANE_W && ny < PANE_H) w->px[ny * PANE_W + nx] = base->px[y * PANE_W + x];
        }
}

/* 칸 전체를 옮긴다(대상을 못 찾았을 때). 비는 가장자리는 끝 칸을 늘인다 */
static void move_all(canvas_t *w, const canvas_t *base, int dx, int dy)
{
    for (int y = 0; y < PANE_H; y++)
        for (int x = 0; x < PANE_W; x++) {
            int sx = x - dx, sy = y - dy;
            sx = sx < 0 ? 0 : (sx >= PANE_W ? PANE_W - 1 : sx);
            sy = sy < 0 ? 0 : (sy >= PANE_H ? PANE_H - 1 : sy);
            w->px[y * PANE_W + x] = base->px[sy * PANE_W + sx];
        }
}

/* 흰 실루엣(fill이 1: 안은 흰색, 둘레 한 칸은 어둡게) 또는 옅은 흰 외곽선(0). 대상을 (dx, dy) 옮긴 자리에 */
static void silhouette(px_t *p, int ox, int oy, const fxp_target_t *t, int dx, int dy, int fill)
{
    for (int y = t->y - 1; y <= t->y + t->h; y++)
        for (int x = t->x - 1; x <= t->x + t->w; x++) {
            int in = tgt_px(t, x, y), near = 0;
            for (int q = -1; q <= 1 && !in && !near; q++)
                for (int r = -1; r <= 1 && !near; r++) near = (q || r) && tgt_px(t, x + r, y + q);
            int X = x + dx, Y = y + dy;
            if (X < 0 || Y < 0 || X >= PANE_W || Y >= PANE_H) continue;
            if (fill && in) px_dot(p, ox + X, oy + Y, PAPER);
            else if (fill && near) px_dot(p, ox + X, oy + Y, INK);
            else if (!fill && near) px_dot(p, ox + X, oy + Y, (rgb_t){ 0xff, 0xf4, 0xc8 });
        }
}

void fx_pane_draw(px_t *p, int subject, int x, int y, const canvas_t *live)
{
    if (!live) return;
    if (subject < 0 || subject >= FXP_SUBJECTS || !S.on || live->w != PANE_W || live->h != PANE_H) { px_canvas(p, x, y, live, 0); return; }
    const fxp_dir_t *d = &S.dir[subject];
    const fxp_target_t *t = &S.tgt[subject];
    const canvas_t *ref = fx_pane_canvas(subject, live), *base = ref;   /* ref: 옮기기 전의 그림(대상의 칸을 가린다) */
    int age = S.tick - d->start, dx = 0, dy = 0;
    if (d->active) fxp_shake(&d->ev, d->hold, age, t->found && t->air, &dx, &dy);
    if (!S.work) S.work = canvas_new(PANE_W, PANE_H);
    if ((dx || dy) && S.work) {
        if (t->found && ref == S.hold[subject]) move_target(S.work, ref, t, dx, dy);
        else move_all(S.work, ref, dx, dy);
        base = S.work;
    }
    px_canvas(p, x, y, base, 0);
    fxq_decal_draw(p, subject, x, y, ref);
    if (!d->active || !d->sil) return;
    if (age == 0) {
        if (t->found) silhouette(p, x, y, t, dx, dy, 1);
        else {                                           /* 대상을 못 찾았다: 칸 안쪽 테두리 두 칸 */
            px_blend(p, x, y, PANE_W, 2, PAPER, 0.85f);
            px_blend(p, x, y + PANE_H - 2, PANE_W, 2, PAPER, 0.85f);
            px_blend(p, x, y + 2, 2, PANE_H - 4, PAPER, 0.85f);
            px_blend(p, x + PANE_W - 2, y + 2, 2, PANE_H - 4, PAPER, 0.85f);
        }
    } else if (age == 1 && d->ev.tier >= 2 && t->found) {
        silhouette(p, x, y, t, dx, dy, 0);
    }
}

/* ---- 도장 ----
 * 판 없이 글자만 찍는다. 글자 둘레에 어두운 윤곽선 한 칸, 그 밑으로 더 짙은 그림자(3단계는 두 칸)를 깔아 밝은 바탕에서도
 * 어두운 바탕에서도 읽힌다. 세기와 좋고 나쁨은 글자색(위 절반, 아래 절반)과 장식으로 가린다: 좋은 일은 노랑(1단계는 옅게,
 * 2단계는 진하게), PERFECT는 노랑에서 주황, 나쁜 일은 보라(1단계는 옅게, 2, 3단계는 진하게). 예전 판의 색을 글자로 옮긴 것이다 */
typedef struct { rgb_t top, bot, accent; } stamp_ink_t;

static stamp_ink_t stamp_ink(int tier, int good)
{
    static const stamp_ink_t g[4] = {
        { { 0 }, { 0 }, { 0 } },
        { { 0xff, 0xf2, 0xa8 }, { 0xff, 0xcf, 0x2a }, { 0xff, 0xd8, 0x2a } },   /* 좋아!: 옅은 노랑 */
        { { 0xff, 0xe4, 0x4a }, { 0xff, 0xb4, 0x10 }, { 0xff, 0xf2, 0xa8 } },   /* 접전!, 부활!: 진한 노랑 */
        { { 0xff, 0xe0, 0x5a }, { 0xff, 0x8a, 0x1c }, { 0xff, 0xf2, 0xa8 } },   /* PERFECT: 노랑에서 주황 */
    }, b[4] = {
        { { 0 }, { 0 }, { 0 } },
        { { 0xd8, 0xcc, 0xf0 }, { 0xa8, 0x96, 0xd0 }, { 0x9a, 0x86, 0xd0 } },   /* 앗!: 옅은 보라 */
        { { 0xd8, 0xc8, 0xff }, { 0x9c, 0x7e, 0xe8 }, { 0x9a, 0x86, 0xd0 } },   /* 실수!: 진한 보라 */
        { { 0xcc, 0xb8, 0xff }, { 0x88, 0x62, 0xe0 }, { 0x8a, 0x74, 0xc4 } },   /* 아웃!: 더 진한 보라 */
    };
    return good ? g[tier] : b[tier];
}

static rgb_t dim(rgb_t c) { return mixc(c, (rgb_t){ 0x3a, 0x38, 0x4c }, 0.55f); }

/* 작은 반짝임(십자, 3x3)과 처진 방울 */
static void twinkle(px_t *p, int x, int y, rgb_t c)
{
    px_rect(p, x - 1, y, 3, 1, c);
    px_rect(p, x, y - 1, 1, 3, c);
}

static void drip(px_t *p, int x, int y, rgb_t c)
{
    px_rect(p, x, y, 2, 2, INK);
    px_rect(p, x - 1, y + 1, 4, 3, INK);
    px_dot(p, x, y + 1, c);
    px_rect(p, x, y + 2, 2, 1, c);
    px_dot(p, x + 1, y + 1, c);
}

/* 판정 한 마디를 칸(왼쪽 x0)의 위 y에 찍는다. 가로는 칸 가운데(콤보 줄을 옆에 두면 둘이 함께 가운데에, fxp_stamp_left) */
static void stamp(px_t *p, int x0, int y, const fxp_event_t *e, int age, int place)
{
    fxp_look_t l = fxp_stamp_look(e->tier, e->good, age);
    if (!l.visible) return;
    /* 탈락: 탈락이 있는 스테이지(음식 골라 먹기, 파리채 피하기, 거미줄 탈출)는 모두 칸 안에 "탈락!"을 직접 쓰고 그 옆에 실점
     * 숫자도 띄운다. "아웃!"까지 찍으면 세 글자가 겹치므로 글자는 찍지 않는다(멈춤, 흔들림, 번쩍임은 그대로) */
    if (e->kind == FXP_DOWN) return;
    const char *s = fxp_word_text(e->word);
    stamp_ink_t k = stamp_ink(e->tier, e->good);
    if (l.fade) { k.top = dim(k.top); k.bot = dim(k.bot); k.accent = dim(k.accent); }
    y += l.dy;
    pf_ink_t pk = { k.top, k.bot, INK, SHADE, 1, e->tier >= 3 ? 2 : 1 };
    if (l.pop) { pk.fill = pk.fill2 = PAPER; pk.sdy = 2; }   /* 막 찍힌 틱: 흰 글자에 깊은 그림자 */
    int tw = px_text(NULL, 0, 0, s, &pk), th = pf_cap() + 2;   /* 너비와 높이는 윤곽선까지 */
    int tx0 = x0 + fxp_stamp_left(tw, combo_w_max(), place);
    px_text(p, tx0, y, s, &pk);
    int x1 = tx0 + tw - 1, y1 = y + th - 1;              /* 윤곽선의 오른쪽 끝과 아래 끝 */
    if (e->good) {                                       /* 좋은 일: 글자 모서리의 반짝임(1단계 하나, 2단계 둘, 3단계 넷) */
        twinkle(p, x1 + 2, y, k.accent);
        if (e->tier >= 2) twinkle(p, tx0 - 2, y, k.accent);
        if (e->tier >= 3) { twinkle(p, tx0 - 2, y1 + 1, k.accent); twinkle(p, x1 + 2, y1 + 1, k.accent); }
    } else {                                             /* 나쁜 일: 글자 밑으로 처진 방울(3단계는 둘) */
        drip(p, x1 - 5, y1 + 1, k.accent);
        if (e->tier >= 3) drip(p, tx0 + 3, y1 + 1, k.accent);
    }
}

/* 도장 곁의 콤보 줄: 매끈한 글자에 어두운 윤곽선과 그림자(판 없이). 색은 위 띠의 콤보 딱지와 같은 차례(2 흰색, 3~4 노랑,
 * 피버 주황)이고, 도장이 막 찍힌 틱에는 흰색, 도장이 사라지는 틱들에는 도장과 같이 어두워진다. (x, y)는 줄의 왼쪽 위 */
static void combo_draw(px_t *p, int x, int y, const char *s, const fxp_event_t *e, int age)
{
    fxp_look_t l = fxp_stamp_look(e->tier, e->good, age);
    rgb_t c = S.combo >= FEVER_AT ? (rgb_t){ 0xff, 0x9c, 0x3c } : (S.combo >= 3 ? (rgb_t){ 0xff, 0xd8, 0x2a } : PAPER);
    if (l.pop) c = PAPER;
    if (l.fade) c = dim(c);
    tx_ink_t k = { c, INK, 1, 1, 1 };
    tx(p, (float)x, (float)y + 1.0f, FXP_COMBO_SIZE, s, &k);
}

/* 초파리 칸의 도장이 이 장의 판 전체 알림("마지막 10초!")과 같은 줄에 걸치나(걸치면 도장은 쉰다) */
static int notice_over(int s)
{
    if (s != FXP_FLY || S.notice_tick != S.tick) return 0;
    int y0, y1;
    fxp_band_rows(S.band[s], S.dir[s].ev.good, &y0, &y1);
    return y0 <= S.notice_y1 && S.notice_y0 <= y1;
}

/* ---- 초파리의 기호(격자 칸 그림). '#'은 바탕색, 'o'는 밝은 점, 둘레 한 칸은 어두운 테 ---- */
static void bits(px_t *p, const char *const *rows, int n, int x, int y, rgb_t fill, rgb_t hi)
{
    int w = (int)strlen(rows[0]);
    for (int j = -1; j <= n; j++)
        for (int i = -1; i <= w; i++) {
            int on = 0;
            for (int q = -1; q <= 1 && !on; q++)
                for (int r = -1; r <= 1 && !on; r++) {
                    int jj = j + q, ii = i + r;
                    on = jj >= 0 && jj < n && ii >= 0 && ii < w && rows[jj][ii] != '.';
                }
            if (on) px_dot(p, x + i, y + j, INK);
        }
    for (int j = 0; j < n; j++)
        for (int i = 0; i < w; i++)
            if (rows[j][i] == '#') px_dot(p, x + i, y + j, fill);
            else if (rows[j][i] == 'o') px_dot(p, x + i, y + j, hi);
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

/* (hx, hy)는 머리 꼭대기의 가운데, hw는 그림의 너비, (x0, y0)은 초파리 칸의 왼쪽 위 */
static void symbol(px_t *p, int kind, int age, int hx, int hy, int hw, int x0, int y0)
{
    if (kind == FXP_SYM_NONE || age < 0 || age >= FXP_SYM_LIFE) return;
    int fade = age >= FXP_SYM_LIFE - 4;
    const rgb_t yel = { 0xff, 0xd8, 0x2a }, sky = { 0x8a, 0xd4, 0xff }, sky_hi = { 0xe0, 0xf6, 0xff }, red = { 0xff, 0x3a, 0x4a },
                star = { 0xff, 0xe2, 0x3a };
    switch (kind) {
    case FXP_SYM_BANG: {                                 /* 깜짝: 머리 오른쪽 위에 굵은 느낌표. 처음 두 틱은 한 칸 위로 튄다 */
        static const char *const r[] = { "##", "##", "##", "##", "##", "..", "##" };
        int x = clampi(hx + hw / 2 + 2, x0 + 2, x0 + PANE_W - 4), y = clampi(hy - 10 - (age < 2), y0 + 2, y0 + PANE_H - 9);
        bits(p, r, 7, x, y, fade ? dim(yel) : yel, PAPER);
        break;
    }
    case FXP_SYM_SWEAT: {                                /* 땀: 머리 오른쪽에 물방울, 네 틱에 한 칸씩 흘러내린다 */
        static const char *const r[] = { ".#..", ".##.", "####", "#o##", ".##." };
        int x = clampi(hx + hw / 2 + 1, x0 + 2, x0 + PANE_W - 6), y = clampi(hy - 3 + age / 4, y0 + 2, y0 + PANE_H - 7);
        bits(p, r, 5, x, y, fade ? dim(sky) : sky, fade ? dim(sky_hi) : sky_hi);
        break;
    }
    case FXP_SYM_ANGER: {                                /* 화남: 머리 왼쪽 위에 네 갈래 핏줄. 처음 8틱은 두 틱마다 작아졌다 커진다 */
        static const char *const big[] = { "..#...#..", "..#...#..", "###...###", ".........", "###...###", "..#...#..", "..#...#.." };
        static const char *const sml[] = { ".#...#.", "##...##", ".......", "##...##", ".#...#." };
        int x = clampi(hx - hw / 2 - 8, x0 + 2, x0 + PANE_W - 11), y = clampi(hy - 8, y0 + 2, y0 + PANE_H - 9);
        if (age < 8 && (age / 2) % 2 == 1) bits(p, sml, 5, x + 1, y + 1, fade ? dim(red) : red, PAPER);
        else bits(p, big, 7, x, y, fade ? dim(red) : red, PAPER);
        break;
    }
    case FXP_SYM_STARS: {                                /* 어지러움: 별 셋이 머리 위를 돈다(12틱에 한 바퀴). 뒤쪽 별은 어둡게 */
        static const char *const r[] = { ".#.", "###", ".#." };
        for (int k = 0; k < 3; k++) {
            float a = (float)age * 6.2831853f / 12.0f + (float)k * 2.0943951f;
            int x = hx + (int)lroundf(cosf(a) * (float)(hw / 2 + 2)) - 1, y = clampi(hy - 5 + (int)lroundf(sinf(a) * 2.0f), y0 + 2, y0 + PANE_H - 4);
            rgb_t c = sinf(a) < 0.0f ? mixc(star, INK, 0.35f) : star;
            bits(p, r, 3, clampi(x, x0 + 2, x0 + PANE_W - 4), y, fade ? dim(c) : c, PAPER);
        }
        break;
    }
    }
}

void fx_pane_overlay(px_t *p, const hud_t *h, int mx, int fx, int py)
{
    if (!S.on || !h || h->fast) return;
    int x0[FXP_SUBJECTS] = { mx, fx };
    for (int s = 0; s < FXP_SUBJECTS; s++) {
        const fxp_dir_t *d = &S.dir[s];
        if (d->active && !S.no_stamp[s] && !(s == FXP_ME && h->verb_big) && !notice_over(s)) {
            char cb[32];
            int cx, cy, ctx0, with = s == FXP_ME && combo_line(cb, sizeof cb, &cx, &cy, &ctx0);
            stamp(p, x0[s], py + S.band[s], &d->ev, S.tick - d->start, with ? S.place[s] : FXP_COMBO_OFF);
            if (with) combo_draw(p, x0[s] + cx, py + cy, cb, &d->ev, S.tick - d->start);
        }
        fxq_draw(p, s, x0[s], py, S.tick);
        fxq_word_draw(p, s, x0[s], py, S.tick);
    }
    int age = S.tick - S.sym_start;
    if (S.sym_kind != FXP_SYM_NONE && age >= 0 && age < FXP_SYM_LIFE) {
        int hx, hy, hw;
        if (S.fly_now.found) { hx = fx + S.fly_now.x + S.fly_now.w / 2; hy = py + S.fly_now.y; hw = S.fly_now.w; }
        else { hx = fx + PANE_W - 14; hy = py + 22; hw = 8; }     /* 초파리를 못 찾았다(초파리의 눈으로 본 화면): 칸 오른쪽 위 */
        symbol(p, S.sym_kind, age, hx, hy, hw, fx, py);
    }
}
