/* 효과음의 합성과 섞기(ui/snd.h). 녹음한 파일 없이 음 하나하나를 파형, 음량 변화, 음 높이 미끄러짐으로 만든다.
 * 소리 종류마다 음 목록(아래 표)이 있고, 소리를 내면 그 음들이 각자의 때에 나온다. 섞은 값은 마지막에 한 번 자른다.
 * 가락은 모두 이 게임을 위해 지은 단순한 것이다(장3화음을 오르내리는 몇 음).
 * 상태는 snd_mix_t 하나에 다 있고 전역 상태가 없다: 소리 스레드가 하나를 쓰고 검사는 따로 만들어 본다. */
#include "ui/snd.h"

#include <math.h>
#include <string.h>

#define TWO_PI 6.283185307179586

/* 음 이름(Hz) */
#define C3 130.81f
#define G3 196.00f
#define B3 246.94f
#define C4 261.63f
#define D4 293.66f
#define E4 329.63f
#define G4 392.00f
#define GS3 207.65f
#define C5 523.25f
#define E5 659.26f
#define G5 783.99f
#define A5 880.00f
#define C6 1046.50f
#define D6 1174.66f
#define E6 1318.51f
#define G6 1567.98f
#define A6 1760.00f
#define C7 2093.00f
#define E7 2637.02f
#define G7 3135.96f

/* 음 하나: 때(ms), 길이(ms), 파형, 음량 변화, 올라오는 시간(ms), 높은 쪽만(잡음), 처음과 끝 주파수, 음량 */
#define N(at, dur, w, e, atk, hp, f0, f1, vol) { at, dur, SND_W_##w, SND_E_##e, atk, hp, f0, f1, vol }
#define TONE(at, dur, w, f, vol) N(at, dur, w, LINE, 3, 0, f, f, vol)

static const snd_note_t K_MENU[]   = { N(0, 25, SQ12, PERC, 1, 0, G6, G6, 0.35f) };
static const snd_note_t K_SELECT[] = { N(0, 55, SQ25, PERC, 2, 0, A5, A5, 0.40f), N(55, 90, SQ25, PERC, 2, 0, E6, E6, 0.40f) };
static const snd_note_t K_COUNT[]  = { TONE(0, 110, SQ25, D6 / 2.0f, 0.50f), TONE(0, 110, TRI, D4, 0.40f) };
static const snd_note_t K_GO[]     = { TONE(0, 380, SQ25, D6, 0.50f), TONE(0, 380, TRI, D6 / 2.0f, 0.45f),
                                       N(0, 60, NOISE, PERC, 1, 1, 4000.0f, 4000.0f, 0.25f) };
static const snd_note_t K_CLOCK[]  = { N(0, 18, NOISE, PERC, 0, 1, 5000.0f, 5000.0f, 0.45f), N(0, 30, SINE, PERC, 1, 0, 2000.0f, 2000.0f, 0.35f) };
static const snd_note_t K_TIMEUP[] = { TONE(0, 450, SQ50, G3, 0.35f), TONE(0, 450, SQ50, GS3, 0.35f), TONE(0, 450, SQ25, G4, 0.20f) };
static const snd_note_t K_GAIN[]   = { N(0, 60, SQ25, PERC, 1, 0, E6, G6, 0.40f) };
static const snd_note_t K_LOSS[]   = { N(0, 90, NOISE, PERC, 1, 0, 900.0f, 300.0f, 0.60f), N(0, 120, TRI, PERC, 1, 0, 160.0f, 70.0f, 0.60f) };
static const snd_note_t K_OUT[]    = { N(0, 450, SQ25, LINE, 3, 0, E5, E4 / 2.0f, 0.40f), N(0, 450, TRI, LINE, 3, 0, E4, E4 / 4.0f, 0.40f),
                                       N(0, 120, NOISE, PERC, 1, 0, 1500.0f, 400.0f, 0.30f) };
/* 콤보 마디: 도 미 솔 도 미 솔을 위로 쌓는다. 마디가 클수록 더 높이 오른다 */
#define STEP(i, f) N((i) * 60, 90, SQ25, PERC, 2, 0, f, f, 0.40f)
static const snd_note_t K_C3[]  = { STEP(0, C6), N(60, 150, SQ25, PERC, 2, 0, E6, E6, 0.40f) };
static const snd_note_t K_C5[]  = { STEP(0, C6), STEP(1, E6), N(120, 160, SQ25, PERC, 2, 0, G6, G6, 0.40f) };
static const snd_note_t K_C10[] = { STEP(0, C6), STEP(1, E6), STEP(2, G6), N(180, 180, SQ25, PERC, 2, 0, C7, C7, 0.40f),
                                    TONE(180, 180, TRI, C5, 0.35f) };
static const snd_note_t K_C20[] = { STEP(0, C6), STEP(1, E6), STEP(2, G6), STEP(3, C7), N(240, 200, SQ25, PERC, 2, 0, E7, E7, 0.38f),
                                    TONE(240, 200, TRI, C5, 0.35f) };
static const snd_note_t K_C30[] = { STEP(0, C6), STEP(1, E6), STEP(2, G6), STEP(3, C7), STEP(4, E7), N(300, 260, SQ25, PERC, 2, 0, G7, G7, 0.35f),
                                    TONE(300, 260, TRI, C5, 0.35f), N(300, 120, NOISE, PERC, 1, 1, 6000.0f, 6000.0f, 0.25f) };
static const snd_note_t K_FEVER[] = { TONE(0, 80, SQ25, G5, 0.40f), TONE(100, 80, SQ25, G5, 0.40f), TONE(200, 80, SQ25, C6, 0.40f),
                                      TONE(300, 320, SQ25, E6, 0.40f), TONE(300, 320, SQ12, C6, 0.25f), TONE(0, 620, TRI, C4, 0.40f),
                                      N(300, 150, NOISE, PERC, 1, 1, 5000.0f, 5000.0f, 0.30f) };
static const snd_note_t K_WIN[]   = { TONE(0, 100, SQ25, E6, 0.38f), TONE(110, 100, SQ25, G6, 0.38f), TONE(220, 100, SQ25, E6, 0.38f),
                                      TONE(330, 520, SQ25, C7, 0.38f), TONE(330, 520, SQ12, G6 / 2.0f, 0.25f),
                                      TONE(0, 330, TRI, C4, 0.45f), TONE(330, 520, TRI, C4, 0.45f) };
static const snd_note_t K_LOSE[]  = { TONE(0, 260, SQ12, G4, 0.35f), TONE(0, 260, TRI, G3, 0.40f),
                                      N(300, 620, SQ12, LINE, 3, 0, C4, B3, 0.35f), N(300, 620, TRI, LINE, 3, 0, C3, C3 * 0.94f, 0.40f) };
static const snd_note_t K_PASS[]  = { TONE(0, 90, SQ25, E6, 0.35f), TONE(100, 220, SQ25, G6, 0.35f), TONE(0, 320, TRI, C5, 0.30f) };
static const snd_note_t K_BONUS[] = { N(0, 350, SINE, PERC, 1, 0, A6, A6, 0.45f), N(0, 200, SINE, PERC, 1, 0, A6 * 2.0f, A6 * 2.0f, 0.15f),
                                      N(0, 300, TRI, PERC, 1, 0, A5, A5, 0.20f) };
static const snd_note_t K_AWARD[] = { N(0, 380, SQ25, PERC, 2, 0, C6, C6, 0.22f), N(0, 380, SQ25, PERC, 2, 0, E6, E6, 0.22f),
                                      N(0, 380, SQ25, PERC, 2, 0, G6, G6, 0.22f), N(0, 260, NOISE, PERC, 1, 1, 6000.0f, 6000.0f, 0.35f),
                                      N(0, 380, TRI, PERC, 2, 0, C5, C5, 0.35f) };
/* 북: 걸러 낸 잡음과 뚝 떨어지는 낮은 사인파 */
static const snd_note_t K_DRUM[]  = { N(0, 140, NOISE, PERC, 1, 0, 1200.0f, 400.0f, 0.60f), N(0, 160, SINE, PERC, 1, 0, 150.0f, 55.0f, 0.80f) };
/* 쾅: 낮은 울림, 심벌(높은 잡음이 길게), 몸통(낮은 잡음) */
static const snd_note_t K_CRASH[] = { N(0, 600, SINE, PERC, 1, 0, 90.0f, 40.0f, 0.90f), N(0, 1200, NOISE, PERC, 2, 1, 5000.0f, 5000.0f, 0.60f),
                                      N(0, 300, NOISE, PERC, 1, 0, 800.0f, 200.0f, 0.50f) };
static const snd_note_t K_CHAMP[] = { TONE(0, 120, SQ25, C6, 0.35f), TONE(140, 120, SQ25, C6, 0.35f), TONE(280, 120, SQ25, G6, 0.35f),
                                      TONE(420, 120, SQ25, E6, 0.35f), TONE(560, 760, SQ25, C7, 0.35f), TONE(560, 760, SQ12, E6, 0.22f),
                                      TONE(0, 560, TRI, C4, 0.40f), TONE(560, 760, TRI, C3, 0.40f),
                                      N(560, 200, NOISE, PERC, 1, 1, 6000.0f, 6000.0f, 0.30f) };
/* 휙: 거르는 주파수가 올라가는 잡음 */
static const snd_note_t K_SWING[] = { N(0, 150, NOISE, LINE, 60, 0, 300.0f, 3500.0f, 0.60f) };
static const snd_note_t K_SWAT[]  = { N(0, 60, NOISE, PERC, 0, 1, 2500.0f, 2500.0f, 0.80f), N(0, 45, SQ50, PERC, 0, 0, 420.0f, 160.0f, 0.35f),
                                      N(0, 90, NOISE, PERC, 0, 0, 2000.0f, 600.0f, 0.40f) };
static const snd_note_t K_SPRAY[] = { N(0, 380, NOISE, LINE, 25, 1, 4000.0f, 4000.0f, 0.50f) };
static const snd_note_t K_TRAP[]  = { N(0, 160, SQ12, LINE, 5, 0, 300.0f, 900.0f, 0.35f), N(0, 120, NOISE, LINE, 5, 0, 1000.0f, 3000.0f, 0.25f) };
static const snd_note_t K_STUCK[] = { N(0, 220, TRI, PERC, 1, 0, 420.0f, 140.0f, 0.55f), N(0, 180, NOISE, PERC, 1, 0, 700.0f, 200.0f, 0.50f) };
static const snd_note_t K_HURT[]  = { N(0, 180, NOISE, PERC, 1, 0, 1200.0f, 300.0f, 0.70f), N(0, 220, SQ25, PERC, 1, 0, 140.0f, 60.0f, 0.45f) };
static const snd_note_t K_CHARGE[] = { TONE(0, 70, SQ50, C6, 0.30f), TONE(110, 70, SQ50, G5, 0.30f), TONE(220, 70, SQ50, C6, 0.30f) };
static const snd_note_t K_BLOCK[] = { N(0, 90, SQ25, PERC, 0, 0, 1200.0f, 1200.0f, 0.30f), N(0, 90, SQ25, PERC, 0, 0, 1690.0f, 1690.0f, 0.25f),
                                      N(0, 40, NOISE, PERC, 0, 1, 3000.0f, 3000.0f, 0.40f) };
/* 격파: 결정타 정지(0.4초) 뒤 화면이 하얘질 때 쾅, 이어서 팡파르 */
static const snd_note_t K_KO[]    = { N(400, 600, SINE, PERC, 1, 0, 90.0f, 40.0f, 0.90f), N(400, 1100, NOISE, PERC, 2, 1, 5000.0f, 5000.0f, 0.55f),
                                      N(400, 300, NOISE, PERC, 1, 0, 800.0f, 200.0f, 0.50f),
                                      TONE(850, 90, SQ25, G5, 0.35f), TONE(950, 90, SQ25, C6, 0.35f), TONE(1050, 90, SQ25, E6, 0.35f),
                                      TONE(1150, 90, SQ25, G6, 0.35f), TONE(1250, 600, SQ25, C7, 0.35f), TONE(1250, 600, TRI, C4, 0.40f) };
static const snd_note_t K_DEFEAT[] = { TONE(0, 250, SQ12, G4, 0.35f), TONE(0, 250, TRI, G3, 0.40f), TONE(280, 250, SQ12, E4, 0.35f),
                                       TONE(280, 250, TRI, E4 / 2.0f, 0.40f), N(560, 700, SQ12, LINE, 3, 0, C4, B3, 0.35f),
                                       N(560, 700, TRI, LINE, 3, 0, C3, C3 * 0.94f, 0.40f) };

#define KIND(name, notes) { name, notes, (int)(sizeof notes / sizeof notes[0]) }
static const struct { const char *name; const snd_note_t *notes; int n; } KINDS[SND_N] = {
    [SND_MENU] = KIND("메뉴 옮김", K_MENU),          [SND_SELECT] = KIND("고름, 준비", K_SELECT),
    [SND_COUNT] = KIND("카운트다운", K_COUNT),        [SND_GO] = KIND("시작", K_GO),
    [SND_CLOCK] = KIND("마지막 10초 째깍", K_CLOCK),  [SND_TIMEUP] = KIND("시간 끝", K_TIMEUP),
    [SND_GAIN] = KIND("점수", K_GAIN),               [SND_LOSS] = KIND("실수", K_LOSS),
    [SND_OUT] = KIND("탈락", K_OUT),
    [SND_COMBO3] = KIND("3콤보", K_C3),   [SND_COMBO5] = KIND("5콤보", K_C5),   [SND_COMBO10] = KIND("10콤보", K_C10),
    [SND_COMBO20] = KIND("20콤보", K_C20), [SND_COMBO30] = KIND("30콤보", K_C30),
    [SND_FEVER] = KIND("피버", K_FEVER),
    [SND_WIN] = KIND("판정: 이김", K_WIN),           [SND_LOSE] = KIND("판정: 짐", K_LOSE),
    [SND_PASS] = KIND("판정: 비겨서 통과", K_PASS),  [SND_BONUS] = KIND("보너스 한 줄", K_BONUS),
    [SND_AWARD] = KIND("숨은 보너스", K_AWARD),
    [SND_DRUM] = KIND("1등 발표의 북", K_DRUM),      [SND_CRASH] = KIND("1등 발표의 쾅", K_CRASH),
    [SND_CHAMP] = KIND("우승 팡파르", K_CHAMP),
    [SND_SWING] = KIND("파리채 휘두름", K_SWING),     [SND_SWAT] = KIND("파리채 맞힘", K_SWAT),
    [SND_SPRAY] = KIND("스프레이", K_SPRAY),          [SND_TRAP] = KIND("끈끈이 던짐", K_TRAP),
    [SND_STUCK] = KIND("끈끈이에 붙음", K_STUCK),     [SND_HURT] = KIND("내가 맞음", K_HURT),
    [SND_CHARGE] = KIND("돌진 예고", K_CHARGE),       [SND_BLOCK] = KIND("돌진 막음", K_BLOCK),
    [SND_KO] = KIND("초파리 격파", K_KO),             [SND_DEFEAT] = KIND("보스전 패배", K_DEFEAT),
};

int snd_kind_notes(int kind, const snd_note_t **notes)
{
    if (kind < 0 || kind >= SND_N || !KINDS[kind].notes) return 0;
    if (notes) *notes = KINDS[kind].notes;
    return KINDS[kind].n;
}

const char *snd_kind_name(int kind)
{
    return kind >= 0 && kind < SND_N && KINDS[kind].name ? KINDS[kind].name : "?";
}

/* ---- 좌우와 자르기 ---- */
void snd_pan_gains(float pan, float *l, float *r)
{
    if (!(pan >= -1.0f)) pan = -1.0f;                /* NaN도 왼쪽 끝으로 */
    if (pan > 1.0f) pan = 1.0f;
    double a = (pan + 1.0) * 0.25 * 3.141592653589793;   /* 0~pi/2 */
    *l = (float)cos(a);
    *r = (float)sin(a);
    if (*l < 1e-6f) *l = 0.0f;
    if (*r < 1e-6f) *r = 0.0f;
}

float snd_pan_toward(float dx, float dy, float look)
{
    float d = sqrtf(dx * dx + dy * dy);
    if (d < 1e-4f) return 0.0f;
    /* 오른쪽 방향은 (-sin, cos): y가 아래로 느는 좌표에서 시선을 90도 오른쪽으로 돌린 것 */
    float right = (-dx * sinf(look) + dy * cosf(look)) / d;
    return right < -1.0f ? -1.0f : (right > 1.0f ? 1.0f : right);
}

int16_t snd_clip(float v)
{
    if (!(v > -1.0f)) return -32767;                 /* NaN도 */
    if (v >= 1.0f) return 32767;
    return (int16_t)lrintf(v * 32767.0f);
}

/* ---- 음 ---- */
static double noise_coef(double f)                   /* 한 겹 거르개의 계수 */
{
    double a = 1.0 - exp(-TWO_PI * f / SND_RATE);
    return a < 1e-4 ? 1e-4 : (a > 1.0 ? 1.0 : a);
}

void snd_mix_init(snd_mix_t *m)
{
    memset(m, 0, sizeof *m);
    m->master = SND_MASTER;
    m->bz_pitch = m->bz_p = 1.0f;
}

void snd_mix_note(snd_mix_t *m, const snd_note_t *n, float pan, float gain)
{
    int k = -1, best = 1 << 30;
    for (int i = 0; i < SND_VOICES; i++) {
        if (!m->v[i].on) { k = i; break; }
        int left = m->v[i].wait + m->v[i].len - m->v[i].i;        /* 다 찼으면 가장 먼저 끝날 음을 밀어낸다 */
        if (left < best) { best = left; k = i; }
    }
    snd_voice_t *v = &m->v[k];
    memset(v, 0, sizeof *v);
    v->n = *n;
    v->on = 1;
    v->wait = (int)((long)n->at_ms * SND_RATE / 1000);
    v->len = (int)((long)n->dur_ms * SND_RATE / 1000);
    if (v->len < 1) v->len = 1;
    float l, r;
    snd_pan_gains(pan, &l, &r);
    if (gain < 0.0f) gain = 0.0f;
    if (gain > 1.0f) gain = 1.0f;
    v->gl = l * gain * n->vol;
    v->gr = r * gain * n->vol;
    v->f = n->f0 > 1.0f ? n->f0 : 1.0f;
    double f1 = n->f1 > 1.0f ? n->f1 : 1.0;
    v->fmul = pow(f1 / v->f, 1.0 / v->len);
    v->rnd = 0x9e3779b9u ^ (uint32_t)(k * 2654435761u) ^ (uint32_t)(m->started * 40503u);
    m->started++;
}

void snd_mix_start(snd_mix_t *m, int kind, float pan, float gain)
{
    const snd_note_t *ns;
    int n = snd_kind_notes(kind, &ns);
    for (int i = 0; i < n; i++) snd_mix_note(m, &ns[i], pan, gain);
}

void snd_mix_buzz(snd_mix_t *m, float pan, float gain, float pitch)
{
    m->bz_pan = pan;
    m->bz_gain = gain < 0.0f ? 0.0f : (gain > 1.0f ? 1.0f : gain);
    m->bz_pitch = pitch > 0.25f && pitch < 4.0f ? pitch : 1.0f;
}

int snd_mix_busy(const snd_mix_t *m)
{
    int n = 0;
    for (int i = 0; i < SND_VOICES; i++) n += m->v[i].on;
    return n;
}

static float envelope(const snd_voice_t *v)
{
    int a = v->n.atk_ms * SND_RATE / 1000;
    if (v->i < a) return (float)v->i / (float)a;
    if (v->n.env == SND_E_FLAT) return 1.0f;
    float u = (float)(v->i - a) / (float)(v->len - a > 0 ? v->len - a : 1);
    if (v->n.env == SND_E_PERC) return (1.0f - u) * expf(-4.0f * u);
    return u < 0.75f ? 1.0f - u / 3.0f : (1.0f - u) * 3.0f;     /* 그대로 있다가 끝의 4분의 1에 줄어든다 */
}

static float voice_sample(snd_voice_t *v)
{
    float s;
    double ph = v->ph;
    switch (v->n.wave) {
    case SND_W_SQ50: s = ph < 0.5 ? 1.0f : -1.0f; break;
    case SND_W_SQ25: s = ph < 0.25 ? 1.0f : -0.25f / 0.75f; break;         /* 평균이 0이 되게 아래를 줄인다 */
    case SND_W_SQ12: s = ph < 0.125 ? 1.0f : -0.125f / 0.875f; break;
    case SND_W_TRI:  s = (float)(1.0 - 4.0 * fabs(ph - 0.5)); break;
    case SND_W_SINE: s = (float)sin(TWO_PI * ph); break;
    default: {                                                              /* 잡음: xorshift32를 한 겹 거른다 */
        v->rnd ^= v->rnd << 13;
        v->rnd ^= v->rnd >> 17;
        v->rnd ^= v->rnd << 5;
        float x = (float)((int32_t)v->rnd) / 2147483648.0f;
        float a = (float)noise_coef(v->f);
        v->lp += a * (x - v->lp);
        if (v->n.hp) {
            s = (x - v->lp) * 0.8f;
        } else {                                     /* 낮게 거를수록 작아지는 만큼 키운다(실효값 0.4 안팎) */
            float g = 0.4f / (0.577f * sqrtf(a / (2.0f - a)));
            s = v->lp * (g > 5.0f ? 5.0f : g);
        }
        break;
    }
    }
    if (v->n.wave != SND_W_NOISE) {
        ph += v->f / SND_RATE;
        v->ph = ph - floor(ph);
    }
    v->f *= v->fmul;
    return s * envelope(v);
}

/* 날갯소리: 175Hz(초파리의 날갯짓 빠르기 근처)의 좁은 펄스와 두 배 높이의 삼각파를 섞어 부드럽게 거르고, 크기가 살짝 떨린다.
 * 크기와 좌우는 30ms쯤에 걸쳐 따라가서 튀지 않는다 */
static void buzz_sample(snd_mix_t *m, float *L, float *R)
{
    const float k = 1.0f - expf(-1.0f / (0.03f * SND_RATE));
    float l, r;
    snd_pan_gains(m->bz_pan, &l, &r);
    float tl = l * m->bz_gain * 0.35f, tr = r * m->bz_gain * 0.35f;
    m->bz_cl += (tl - m->bz_cl) * k;
    m->bz_cr += (tr - m->bz_cr) * k;
    m->bz_p += (m->bz_pitch - m->bz_p) * k * 0.3f;
    if (m->bz_cl < 1e-5f && m->bz_cr < 1e-5f && tl == 0.0f && tr == 0.0f) return;
    double f = 175.0 * m->bz_p;
    m->bz_ph1 += f / SND_RATE;
    m->bz_ph2 += f * 2.006 / SND_RATE;
    m->bz_ph3 += 6.5 / SND_RATE;
    m->bz_ph1 -= floor(m->bz_ph1);
    m->bz_ph2 -= floor(m->bz_ph2);
    m->bz_ph3 -= floor(m->bz_ph3);
    float a = m->bz_ph1 < 0.25 ? 1.0f : -1.0f / 3.0f;
    float b = (float)(1.0 - 4.0 * fabs(m->bz_ph2 - 0.5));
    float x = 0.6f * a + 0.4f * b;
    m->bz_lp += 0.18f * (x - m->bz_lp);              /* 1.4kHz쯤에서 거른다 */
    float s = m->bz_lp * (0.85f + 0.15f * (float)sin(TWO_PI * m->bz_ph3));
    *L += s * m->bz_cl;
    *R += s * m->bz_cr;
}

void snd_mix_render(snd_mix_t *m, int16_t *out, int frames)
{
    for (int f = 0; f < frames; f++) {
        float L = 0.0f, R = 0.0f;
        for (int i = 0; i < SND_VOICES; i++) {
            snd_voice_t *v = &m->v[i];
            if (!v->on) continue;
            if (v->wait > 0) { v->wait--; continue; }
            float s = voice_sample(v);
            L += s * v->gl;
            R += s * v->gr;
            if (++v->i >= v->len) v->on = 0;
        }
        buzz_sample(m, &L, &R);
        out[f * 2] = snd_clip(L * m->master);
        out[f * 2 + 1] = snd_clip(R * m->master);
    }
}
