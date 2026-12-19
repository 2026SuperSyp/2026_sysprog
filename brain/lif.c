/* 초파리 뇌 시뮬레이터. 설명은 lif.h에 있다.
 *
 * 뉴런 하나의 모델 (Shiu 등 2024의 수식과 상수)
 *   막 전위 v:    dv/dt = (g - (v - 휴지 전위)) / 20ms
 *   시냅스 입력 g: dg/dt = -g / 5ms
 *   앞 뉴런이 발화하면 1.8ms 뒤에 g가 (시냅스 수 x 0.275mV)만큼 변한다. 억제성이면 줄어든다.
 *   v가 문턱(-45mV)을 넘으면 발화하고, 휴지 전위(-52mV)로 돌아가 2.2ms 동안 쉰다.
 *   외부 자극은 막 전위에 0.275mV x 250을 한 번에 더한다(사실상 그 뉴런을 발화시킨다).
 *
 * 배경 발화(우리가 더한 단순화. 논문 모델은 기저 발화가 0 Hz다. lif_bg_set으로 켜고 0이면 논문 모델 그대로)
 *   뉴런마다 고정된 배경 발화율을 둔다: 평균이 정한 값이 되게, 로그 정규 분포(시그마 BG_SIGMA)의 가중치를 고정 씨앗으로
 *   뽑는다. 그래서 몇몇 뉴런은 자주, 대부분은 드물게 발화한다. 실제 뉴런 종류별 배경 발화율을 따른 것은 아니다.
 *   게임이 쓰는 집단(brain_groups.txt)의 뉴런, 곧 게임이 자극하는 감각 뉴런과 반응을 읽는 명령, 운동 뉴런은 직접
 *   대상에서 뺀다(시냅스로 받아 발화하는 것은 그대로).
 *   스텝마다 "이번 스텝의 배경 발화 수"를 포아송으로 뽑고, 그만큼 가중치의 누적표에서 이분 탐색으로 뉴런을 골라
 *   외부 자극과 같은 길로 발화시킨다(막 전위에 STIM_MV). 난수는 lif_reset의 씨앗에서 나온 따로 된 흐름이라
 *   외부 자극의 난수 차례를 바꾸지 않는다.
 *
 * 빠르게 돌리는 방법
 *   - 연결표는 파일을 mmap으로 붙여서 그대로 읽는다.
 *   - 매 스텝 계산하는 것은 "곧 발화할 수 있는" 뉴런뿐이다. 입력이 더 오지 않으면 문턱에
 *     닿을 수 없는 뉴런은 재워 두고, 다음 입력이 왔을 때 그동안 지난 시간만큼 한 번에 진행시킨다.
 *     입력이 없는 동안의 변화는 식으로 정확히 구할 수 있어서 결과는 매 스텝 계산한 것과 같다.
 *   - 발화는 1.8ms 뒤에 전달되므로, 스텝별 발화 목록을 고리 모양으로 18칸 들고 있는다. */
#include "brain/lif.h"

#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#define DT_MS        0.1f
#define TAU_M_MS     20.0f
#define TAU_S_MS     5.0f
#define THRESHOLD    7.0f          /* 문턱 - 휴지 전위 = -45 - (-52) mV */
#define REFR_STEPS   22            /* 2.2ms */
#define DELAY_STEPS  18            /* 1.8ms */
#define W_SYN        0.275f        /* 시냅스 하나의 세기(mV) */
#define STIM_MV      (0.275f * 250.0f)
#define NAP_MAX      4096          /* 이보다 오래 잔 뉴런은 완전히 쉬는 상태로 본다(약 0.4초) */
#define PEAK_GAIN    0.1575f       /* 시냅스 입력 g가 앞으로 막 전위를 최대 얼마나 올릴 수 있는가(g의 배수) */

#define MAX_GROUPS   32
#define BG_SIGMA     1.2f          /* 배경 발화율의 불균일: 로그 정규 분포의 시그마 */
#define BG_W_SEED    20241002ULL   /* 뉴런마다의 배경 가중치를 정하는 고정 씨앗(뇌의 성질이라 판마다 같다) */
#define HEADER_BYTES 24

typedef struct { char name[24]; uint32_t *idx; int n; } group_t;

/* 뉴런 하나의 상태. u는 휴지 전위에서 잰 막 전위, g는 시냅스 입력이다(mV). */
typedef struct {
    float u, g;
    uint32_t at;                   /* 재운 뉴런: u, g가 몇 번째 스텝의 값인가 */
    uint16_t refr;                 /* 남은 불응 스텝 */
    uint8_t  awake;                /* 매 스텝 계산하는 목록에 올라 있는가 */
} cell_t;

struct lif {
    /* 연결표(파일에서 읽기 전용) */
    void *map; size_t map_len;
    uint32_t n, n_syn;
    const uint32_t *row;           /* 뉴런 i가 보내는 연결은 row[i] ~ row[i+1]-1 */
    const uint32_t *post;          /* 받는 뉴런 */
    const int16_t  *w;             /* 시냅스 수. 억제성이면 음수 */

    cell_t *cell;                  /* 뉴런의 상태 */
    uint32_t *count;               /* 누적 발화 횟수 */
    uint32_t *active; uint32_t n_active;       /* 매 스텝 계산하는 뉴런 목록 */
    float nap_u[NAP_MAX], nap_g[NAP_MAX];      /* k스텝 동안 u, g에 곱해지는 값 */

    /* 스텝별 발화 목록(고리) */
    uint32_t *fired[DELAY_STEPS]; uint32_t n_fired[DELAY_STEPS], cap_fired[DELAY_STEPS];

    uint32_t *recent; uint32_t n_recent, cap_recent;   /* 마지막 lif_run 동안 발화한 뉴런 */

    /* 외부 자극 */
    uint32_t *stim_idx; float *stim_p; uint32_t n_stim, cap_stim;

    group_t groups[MAX_GROUPS]; int n_groups;

    /* 배경 발화 */
    float bg_mean;                 /* 평균(Hz). 0이면 끔 */
    uint32_t *bg_idx; double *bg_cum; uint32_t n_bg;   /* 대상 뉴런과 가중치의 누적표(합이 1) */
    float *bg_w;                   /* 뉴런마다의 가중치(평균 1). 대상이 아니면 0 */
    double bg_exp;                 /* exp(-한 스텝에 기대하는 배경 발화 수) */
    uint64_t bg_rng, bg_total;
    float keep_u, keep_g, feed;    /* 한 스텝 동안의 변화 계수 */
    uint64_t step, rng, total;
};

static float rand01(lif_t *l)
{
    l->rng ^= l->rng >> 12;
    l->rng ^= l->rng << 25;
    l->rng ^= l->rng >> 27;
    return (float)((l->rng * 0x2545F4914F6CDD1DULL) >> 40) / 16777216.0f;
}

static int load_groups(lif_t *l, const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) { fprintf(stderr, "뇌: %s 를 열 수 없습니다\n", path); return -1; }
    char name[24];
    int n;
    while (l->n_groups < MAX_GROUPS && fscanf(f, "%23s %d", name, &n) == 2) {
        group_t *gr = &l->groups[l->n_groups];
        if (n < 0 || n > 100000) break;
        snprintf(gr->name, sizeof gr->name, "%s", name);
        gr->idx = malloc(sizeof(uint32_t) * (size_t)(n > 0 ? n : 1));
        gr->n = 0;
        for (int i = 0; i < n; i++) {
            unsigned v;
            if (fscanf(f, "%u", &v) != 1) break;
            if (v < l->n) gr->idx[gr->n++] = v;
        }
        l->n_groups++;
    }
    fclose(f);
    return 0;
}

lif_t *lif_open(const char *bin_path, const char *groups_path)
{
    int fd = open(bin_path, O_RDONLY);
    if (fd < 0) { fprintf(stderr, "뇌: %s 를 열 수 없습니다 (make brain-data 로 받습니다)\n", bin_path); return NULL; }
    struct stat st;
    if (fstat(fd, &st) != 0 || st.st_size < HEADER_BYTES) { close(fd); return NULL; }
    /* MAP_POPULATE: 처음 쓸 때 멈칫하지 않도록 파일을 미리 다 읽어 둔다 */
    void *map = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE | MAP_POPULATE, fd, 0);
    close(fd);
    if (map == MAP_FAILED) { fprintf(stderr, "뇌: mmap 실패\n"); return NULL; }

    uint32_t head[4];
    memcpy(head, (const char *)map + 8, sizeof head);
    uint32_t n = head[1], n_syn = head[2];
    size_t need = HEADER_BYTES + 4 * ((size_t)n + 1) + 4 * (size_t)n_syn + 2 * (size_t)n_syn;
    if (memcmp(map, "SSPBRAIN", 8) != 0 || head[0] != 1 || need > (size_t)st.st_size) {
        fprintf(stderr, "뇌: %s 의 형식이 맞지 않습니다\n", bin_path);
        munmap(map, (size_t)st.st_size);
        return NULL;
    }

    lif_t *l = calloc(1, sizeof *l);
    l->map = map; l->map_len = (size_t)st.st_size;
    l->n = n; l->n_syn = n_syn;
    l->row  = (const uint32_t *)((const char *)map + HEADER_BYTES);
    l->post = l->row + n + 1;
    l->w    = (const int16_t *)(l->post + n_syn);
    l->cell = calloc(n, sizeof(cell_t));
    l->count = calloc(n, sizeof(uint32_t));
    l->active = malloc(sizeof(uint32_t) * n);

    /* 한 스텝(0.1ms) 뒤의 값: u' = u*keep_u + g*feed,  g' = g*keep_g  (미분방정식의 정확한 해) */
    l->keep_u = expf(-DT_MS / TAU_M_MS);
    l->keep_g = expf(-DT_MS / TAU_S_MS);
    l->feed   = TAU_S_MS / (TAU_S_MS - TAU_M_MS) * (l->keep_g - l->keep_u);
    for (int k = 0; k < NAP_MAX; k++) {
        l->nap_u[k] = expf(-DT_MS * (float)k / TAU_M_MS);
        l->nap_g[k] = expf(-DT_MS * (float)k / TAU_S_MS);
    }

    if (load_groups(l, groups_path) != 0) { lif_close(l); return NULL; }
    lif_reset(l, 1);
    return l;
}

void lif_close(lif_t *l)
{
    if (!l) return;
    munmap(l->map, l->map_len);
    free(l->cell); free(l->count); free(l->active);
    for (int i = 0; i < DELAY_STEPS; i++) free(l->fired[i]);
    for (int i = 0; i < l->n_groups; i++) free(l->groups[i].idx);
    free(l->stim_idx); free(l->stim_p); free(l->recent);
    free(l->bg_idx); free(l->bg_cum); free(l->bg_w);
    free(l);
}

void lif_reset(lif_t *l, uint64_t seed)
{
    memset(l->cell, 0, sizeof(cell_t) * l->n);
    memset(l->count, 0, sizeof(uint32_t) * l->n);
    memset(l->n_fired, 0, sizeof l->n_fired);
    l->n_active = 0;
    l->n_recent = 0;
    l->step = 0;
    l->total = 0;
    l->rng = (seed << 1) | 1ULL;
    for (int i = 0; i < 8; i++) rand01(l);
    l->bg_rng = (seed * 0x9E3779B97F4A7C15ULL) ^ 0xD1B54A32D192ED03ULL;
    if (!l->bg_rng) l->bg_rng = 1;
    l->bg_total = 0;
}

static double bg_rand(lif_t *l)
{
    l->bg_rng ^= l->bg_rng >> 12;
    l->bg_rng ^= l->bg_rng << 25;
    l->bg_rng ^= l->bg_rng >> 27;
    return (double)((l->bg_rng * 0x2545F4914F6CDD1DULL) >> 11) / 9007199254740992.0;
}

void lif_bg_set(lif_t *l, float mean_hz)
{
    l->bg_mean = mean_hz > 0.0f ? mean_hz : 0.0f;
    if (l->bg_mean == 0.0f) return;
    if (!l->bg_w) {                                /* 가중치는 처음 한 번만 정한다 */
        l->bg_w = calloc(l->n, sizeof(float));
        l->bg_idx = malloc(sizeof(uint32_t) * l->n);
        l->bg_cum = malloc(sizeof(double) * l->n);
        uint8_t *skip = calloc(l->n, 1);
        if (!l->bg_w || !l->bg_idx || !l->bg_cum || !skip) { free(skip); l->bg_mean = 0.0f; return; }
        for (int g = 0; g < l->n_groups; g++)
            for (int k = 0; k < l->groups[g].n; k++) skip[l->groups[g].idx[k]] = 1;
        uint64_t r = BG_W_SEED;
        double sum = 0.0;
        l->n_bg = 0;
        for (uint32_t i = 0; i < l->n; i++) {
            if (skip[i]) continue;
            double u1, u2;                         /* 표준 정규(박스-뮬러) */
            r ^= r >> 12; r ^= r << 25; r ^= r >> 27; u1 = ((double)((r * 0x2545F4914F6CDD1DULL) >> 11) + 1.0) / 9007199254740993.0;
            r ^= r >> 12; r ^= r << 25; r ^= r >> 27; u2 = (double)((r * 0x2545F4914F6CDD1DULL) >> 11) / 9007199254740992.0;
            double z = sqrt(-2.0 * log(u1)) * cos(6.283185307179586 * u2);
            l->bg_w[i] = (float)exp((double)BG_SIGMA * z);
            sum += l->bg_w[i];
            l->bg_idx[l->n_bg++] = i;
        }
        free(skip);
        double mean = l->n_bg ? sum / l->n_bg : 1.0, acc = 0.0;
        for (uint32_t k = 0; k < l->n_bg; k++) {
            l->bg_w[l->bg_idx[k]] = (float)(l->bg_w[l->bg_idx[k]] / mean);
            acc += l->bg_w[l->bg_idx[k]];
            l->bg_cum[k] = acc;
        }
        for (uint32_t k = 0; k < l->n_bg; k++) l->bg_cum[k] /= acc;
    }
    l->bg_exp = exp(-(double)l->bg_mean * (double)l->n_bg * (double)DT_MS / 1000.0);
}

float lif_bg_hz(const lif_t *l, uint32_t idx)
{
    return l->bg_w && idx < l->n ? l->bg_mean * l->bg_w[idx] : 0.0f;
}

uint64_t lif_bg_spikes(const lif_t *l) { return l->bg_total; }

int lif_group(const lif_t *l, const char *name, const uint32_t **idx)
{
    for (int i = 0; i < l->n_groups; i++) {
        if (strcmp(l->groups[i].name, name) == 0) {
            if (idx) *idx = l->groups[i].idx;
            return l->groups[i].n;
        }
    }
    return 0;
}

void lif_stim_clear(lif_t *l) { l->n_stim = 0; }

void lif_stim_add(lif_t *l, const uint32_t *idx, int n, float hz)
{
    if (hz <= 0.0f || n <= 0) return;
    if (l->n_stim + (uint32_t)n > l->cap_stim) {
        l->cap_stim = (l->n_stim + (uint32_t)n) * 2;
        l->stim_idx = realloc(l->stim_idx, sizeof(uint32_t) * l->cap_stim);
        l->stim_p = realloc(l->stim_p, sizeof(float) * l->cap_stim);
    }
    for (int i = 0; i < n; i++) {
        l->stim_idx[l->n_stim] = idx[i];
        l->stim_p[l->n_stim++] = hz * DT_MS / 1000.0f;       /* 한 스텝에 발화할 확률 */
    }
}

/* 입력이 더 오지 않아도 문턱에 닿을 수 있는가. 닿을 수 없으면 재워도 된다.
 * 입력이 없을 때 u는 max(u, 0) + PEAK_GAIN * g 를 넘지 못한다(g가 양수일 때). */
static inline int may_fire(float u, float g)
{
    float top = u > 0.0f ? u : 0.0f;
    if (g > 0.0f) top += PEAK_GAIN * g;
    return top >= THRESHOLD - 0.01f;
}

/* 재워 둔 뉴런을 지금 스텝까지 한 번에 진행시킨다. */
static inline void catch_up(const lif_t *l, cell_t *c, uint32_t now)
{
    uint32_t k = now - c->at;
    if (k == 0) return;
    if (k >= NAP_MAX) {
        c->u = 0.0f;
        c->g = 0.0f;
    } else {
        /* k스텝 뒤: u' = u*a + g*(ts/(ts-tm))*(b - a),  g' = g*b   (a, b는 k스텝 동안의 감쇠) */
        float a = l->nap_u[k], b = l->nap_g[k];
        c->u = c->u * a + c->g * (TAU_S_MS / (TAU_S_MS - TAU_M_MS)) * (b - a);
        c->g = c->g * b;
    }
    c->at = now;
}

static inline void wake_if_needed(lif_t *l, cell_t *c, uint32_t i)
{
    if (!c->awake && may_fire(c->u, c->g)) {
        c->awake = 1;
        l->active[l->n_active++] = i;
    }
}

static void step_once(lif_t *l)
{
    int slot = (int)(l->step % DELAY_STEPS);
    uint32_t now = (uint32_t)l->step;
    cell_t *restrict cell = l->cell;

    /* 1. 1.8ms 전에 발화한 뉴런들의 신호가 지금 도착한다 */
    const uint32_t *src = l->fired[slot];
    for (uint32_t k = 0; k < l->n_fired[slot]; k++) {
        uint32_t end = l->row[src[k] + 1];
        for (uint32_t s = l->row[src[k]]; s < end; s++) {
            uint32_t p = l->post[s];
            cell_t *c = &cell[p];
            if (!c->awake) catch_up(l, c, now);
            c->g += W_SYN * (float)l->w[s];
            wake_if_needed(l, c, p);
        }
    }
    l->n_fired[slot] = 0;          /* 이 칸은 이번 스텝의 발화를 담는 데 다시 쓴다 */

    /* 2. 외부 자극 */
    for (uint32_t k = 0; k < l->n_stim; k++) {
        if (rand01(l) < l->stim_p[k]) {
            cell_t *c = &cell[l->stim_idx[k]];
            if (!c->awake) catch_up(l, c, now);
            c->u += STIM_MV;
            wake_if_needed(l, c, l->stim_idx[k]);
        }
    }

    /* 2-1. 배경 발화: 이번 스텝의 수를 포아송으로 뽑고 가중치대로 뉴런을 고른다 */
    if (l->bg_mean > 0.0f && l->n_bg) {
        int k = 0;
        for (double p = bg_rand(l); p > l->bg_exp; p *= bg_rand(l)) k++;
        while (k-- > 0) {
            double u = bg_rand(l);
            uint32_t lo = 0, hi = l->n_bg - 1;
            while (lo < hi) { uint32_t mid = (lo + hi) / 2; if (l->bg_cum[mid] < u) lo = mid + 1; else hi = mid; }
            uint32_t i = l->bg_idx[lo];
            cell_t *c = &cell[i];
            if (!c->awake) catch_up(l, c, now);
            c->u += STIM_MV;
            wake_if_needed(l, c, i);
            l->bg_total++;
        }
    }

    /* 3. 깨어 있는 뉴런만 한 스텝 진행한다. 문턱에 닿을 수 없게 된 뉴런은 재운다 */
    uint32_t keep = 0;
    for (uint32_t a = 0; a < l->n_active; a++) {
        uint32_t i = l->active[a];
        cell_t *c = &cell[i];
        if (c->refr) {                             /* 불응기: 값이 멈춰 있다 */
            c->refr--;
            l->active[keep++] = i;
            continue;
        }
        float nu = c->u * l->keep_u + c->g * l->feed;
        float ng = c->g * l->keep_g;
        if (nu > THRESHOLD) {                      /* 발화 */
            c->u = 0.0f;
            c->g = 0.0f;
            c->refr = REFR_STEPS;
            l->count[i]++;
            l->total++;
            if (l->n_fired[slot] == l->cap_fired[slot]) {
                l->cap_fired[slot] = l->cap_fired[slot] ? l->cap_fired[slot] * 2 : 256;
                l->fired[slot] = realloc(l->fired[slot], sizeof(uint32_t) * l->cap_fired[slot]);
            }
            l->fired[slot][l->n_fired[slot]++] = i;
            if (l->n_recent == l->cap_recent) {
                l->cap_recent = l->cap_recent ? l->cap_recent * 2 : 4096;
                l->recent = realloc(l->recent, sizeof(uint32_t) * l->cap_recent);
            }
            l->recent[l->n_recent++] = i;
            l->active[keep++] = i;
            continue;
        }
        c->u = nu;
        c->g = ng;
        if (may_fire(nu, ng)) {
            l->active[keep++] = i;
        } else {
            c->awake = 0;
            c->at = now + 1;
        }
    }
    l->n_active = keep;
    l->step++;
}

void lif_run(lif_t *l, int steps)
{
    l->n_recent = 0;
    for (int s = 0; s < steps; s++) step_once(l);
}

int lif_run_capped(lif_t *l, int steps, uint32_t max_spikes, uint32_t max_5ms)
{
    l->n_recent = 0;
    uint32_t mark = 0;
    for (int s = 0; s < steps; s++) {
        step_once(l);
        if (l->n_recent > max_spikes) return s + 1;
        if ((s + 1) % (5 * LIF_STEPS_PER_MS) == 0) {
            if (l->n_recent - mark > max_5ms) return s + 1;
            mark = l->n_recent;
        }
    }
    return steps;
}

int lif_top_inputs(const lif_t *l, const uint32_t *tg, int ntg, int k, uint32_t *out)
{
    int32_t *score = calloc(l->n, sizeof(int32_t));
    uint8_t *mark = calloc(l->n, 1);                 /* 1: 대상, 2: 집단(빼는 뉴런) */
    if (!score || !mark) { free(score); free(mark); return 0; }
    for (int g = 0; g < l->n_groups; g++)
        for (int q = 0; q < l->groups[g].n; q++) mark[l->groups[g].idx[q]] = 2;
    for (int q = 0; q < ntg; q++) if (tg[q] < l->n) mark[tg[q]] = 1;
    for (uint32_t i = 0; i < l->n; i++)
        for (uint32_t s = l->row[i]; s < l->row[i + 1]; s++)
            if (mark[l->post[s]] == 1 && l->w[s] > 0) score[i] += l->w[s];
    int m = 0;
    for (; m < k; m++) {
        int64_t best = -1;
        for (uint32_t i = 0; i < l->n; i++)
            if (!mark[i] && score[i] > 0 && (best < 0 || score[i] > score[best])) best = i;
        if (best < 0) break;
        out[m] = (uint32_t)best;
        mark[best] = 2;
    }
    free(score);
    free(mark);
    return m;
}

uint32_t lif_neurons(const lif_t *l)                 { return l->n; }
uint32_t lif_count(const lif_t *l, uint32_t idx)     { return idx < l->n ? l->count[idx] : 0; }
uint64_t lif_total_spikes(const lif_t *l)            { return l->total; }
uint32_t lif_active(const lif_t *l)                  { return l->n_active; }

uint32_t lif_fired(const lif_t *l, const uint32_t **idx)
{
    if (idx) *idx = l->recent;
    return l->n_recent;
}
