/* 판이 끝나는 순간과 판정 화면의 순서. 설명은 ui/fx_end.h에 있다.
 *
 * 근거(조사 보고서 "멈춤과 예고가 터미널 파티 게임을 살립니다"의 개선안 3, 6, 13): 판의 끝은 화면을 멈추고 큰 한 단어를
 * 찍어 "방금 끝났다"를 못 박는다. 멈춘 화면은 바뀌는 픽셀이 없어 터미널로 보낼 것도 없다. 결과는 계산이 끝났어도 바로
 * 보이지 않고 점수를 세는 동안(소리 없는 북소리)과 짧은 뜸 뒤에 공개한다. 공개한 뒤에는 이유를 숫자 한 줄로 말해 준다.
 * 넘김은 원이 닫혔다 열리는 것 하나이고 판 수 한 줄을 얹는다. 한 점에서 사방으로 뻗는 무늬는 쓰지 않는다. */
#include "ui/fx_end.h"
#include "ui/arcade.h"
#include "core/combo.h"
#include "core/chance.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CLOSE_LOSS 3             /* 이만큼 이하로 지면 "딱 N점 모자랐어요"(판정 화면의 "아슬아슬!"과 같은 기준) */

static int K(double te) { return (int)lround(te * 20.0); }      /* 시간표의 때 -> 틱 */

/* ---- 시간표 ---- */
double fx_end_time(double t, double dur)
{
    if (dur > 0.0 && dur < FX_END_DESIGN) return t * FX_END_DESIGN / dur;
    return t;
}

int fx_end_tick(double te)
{
    if (!(te > 0.0)) return 0;
    return (int)floor(te * 20.0 + 1e-6);
}

double fx_end_iris(double te)
{
    int k = fx_end_tick(te), a = K(FX_END_STAMP_END), b = K(FX_END_IRIS_SHUT), c = K(FX_END_IRIS_OPEN), d = K(FX_END_IRIS_END);
    if (k < a || k >= d) return -1.0;
    if (k < b) return 1.0 - (double)(k - a + 1) / (double)(b - a + 1);    /* 닫힌다: 고르게(첫 장부터 모서리를 덮는다) */
    if (k < c) return 0.0;                                   /* 다 닫혔다 */
    return (double)(k - c + 1) / (double)(d - c + 1);        /* 열린다: 고르게(처음 두 장은 작아서 판 수 한 줄이 읽힌다) */
}

int fx_end_round_on(double te)
{
    double r = fx_end_iris(te);
    return r >= 0.0 && r <= 0.35;                            /* 원이 작을 때만: 글이 그림 위에 거의 얹히지 않는다 */
}

int fx_end_stamp_big(double te) { return fx_end_tick(te) < 2; }

double fx_end_count(double te, int n_bonus)
{
    int k = fx_end_tick(te), a = K(FX_END_COUNT_AT), b = K(FX_END_COUNT_END - (n_bonus > 0 ? FX_END_BONUS_LEN : 0.0));
    if (k <= a) return 0.0;
    if (k >= b) return 1.0;
    double p = (double)(k - a) / (double)(b - a);
    return 1.0 - (1.0 - p) * (1.0 - p);
}

int fx_end_bonus_shown(double te, int n_bonus)
{
    if (n_bonus <= 0) return 0;
    int k = fx_end_tick(te), k0 = K(FX_END_COUNT_END - FX_END_BONUS_LEN), span = K(FX_END_COUNT_END) - k0, n = 0;
    for (int i = 0; i < n_bonus; i++) {                      /* i번째가 더해지는 틱: 본 점수가 끝난 다음 틱부터 세기의 끝까지 고르게 */
        int at = k0 + 1 + (n_bonus > 1 ? i * (span - 1) / (n_bonus - 1) : 0);
        n += k >= at;
    }
    return n;
}

int fx_end_revealed(double te) { return fx_end_tick(te) >= K(FX_END_REVEAL); }
int fx_end_reason_on(double te) { return fx_end_tick(te) >= K(FX_END_REASON); }

double fx_end_motion(double te)
{
    int k = fx_end_tick(te), a = K(FX_END_REVEAL), z = K(FX_END_SETTLE);
    if (k < a) return -1.0;
    return (double)((k < z ? k : z) - a) * 0.05;
}

int fx_end_blink(double te)
{
    int k = fx_end_tick(te), a = K(FX_END_REVEAL), z = K(FX_END_SETTLE);
    if (k < a) return 0;
    return (((k < z ? k : z) - a) / 4) % 2;                  /* 4틱마다 바뀐다: 초당 2.5번 */
}

/* ---- 사진 판정 ---- */
static int round_n(double v) { return (int)(v < 0.0 ? v - 0.5 : v + 0.5); }

int fx_end_close_i(const round_result_t *r, int i)
{
    if (!r || i < 0 || i >= r->n || i >= 8 || fx_end_chase(r)) return 0;
    int d = round_n((double)r->score[i]) - round_n((double)r->fly_score);
    return d >= -FX_END_CLOSE && d <= FX_END_CLOSE;
}

int fx_end_photo(const round_result_t *r)
{
    if (!r) return 0;
    for (int i = 0; i < r->n && i < 8; i++) if (fx_end_close_i(r, i)) return 1;
    return 0;
}

double fx_end_count_p(double te, int n_bonus, int photo)
{
    if (!photo) return fx_end_count(te, n_bonus);
    int k = fx_end_tick(te), a = K(FX_END_COUNT_AT), b = K(FX_END_PHOTO_END - (n_bonus > 0 ? FX_END_BONUS_LEN : 0.0));
    if (k <= a) return 0.0;
    if (k >= b) return 1.0;
    double p = (double)(k - a) / (double)(b - a);
    return 1.0 - (1.0 - p) * (1.0 - p);
}

int fx_end_bonus_shown_p(double te, int n_bonus, int photo)
{
    if (!photo) return fx_end_bonus_shown(te, n_bonus);
    if (n_bonus <= 0) return 0;
    int k = fx_end_tick(te), k0 = K(FX_END_PHOTO_END - FX_END_BONUS_LEN), span = K(FX_END_PHOTO_END) - k0, n = 0;
    for (int i = 0; i < n_bonus; i++) {                      /* fx_end_bonus_shown과 같은 나눔을 사진 판정의 세기 끝에 */
        int at = k0 + 1 + (n_bonus > 1 ? i * (span - 1) / (n_bonus - 1) : 0);
        n += k >= at;
    }
    return n;
}

double fx_end_split(double te, int photo)
{
    if (!photo) return 1.0;
    int k = fx_end_tick(te), b = K(FX_END_PHOTO_END), a = b - FX_END_PHOTO_SPLIT;
    if (k <= a) return 0.0;
    if (k >= b) return 1.0;
    double p = (double)(k - a) / (double)(b - a);
    return p * p * (3.0 - 2.0 * p);                          /* 천천히 벌어지기 시작해 끝에 자리를 잡는다 */
}

int fx_end_lens(double te, int photo)
{
    if (!photo) return -1;
    int k = fx_end_tick(te), a = K(FX_END_PHOTO_END), b = K(FX_END_REVEAL);
    return k >= a && k < b ? k - a : -1;
}

int fx_end_rank(const round_result_t *r, int i)
{
    if (!r || i < 0 || i >= r->n || i >= 8) return 0;
    int n = r->n < 8 ? r->n : 8, any = 0, rank = 1, s = round_n((double)r->score[i]);
    for (int j = 0; j < n; j++) any |= r->passed[j] != 0;
    if (!any) return 0;                                      /* 모두 졌다: 순위 대신 X만 */
    for (int j = 0; j < n; j++) rank += round_n((double)r->score[j]) > s;
    return rank;
}

double fx_end_photo_value(double v, double lo, double split)
{
    if (split < 0.0) split = 0.0;
    if (split > 1.0) split = 1.0;
    return lo + (v - lo) * split;
}

int fx_end_word(int fast) { return fast ? FX_END_FINISH : FX_END_TIME_UP; }
const char *fx_end_word_text(int word) { return word == FX_END_FINISH ? "FINISH!" : "TIME UP!"; }

/* ---- 이유 한 줄 ---- */
static int round_i(double v) { return (int)(v < 0.0 ? v - 0.5 : v + 0.5); }

int fx_end_draw(const round_result_t *r)
{
    if (!r || r->me < 0 || r->me >= r->n || r->me >= 8) return 0;
    return r->passed[r->me] && round_i((double)r->score[r->me]) == round_i((double)r->fly_score);
}

int fx_end_ot_lost(const round_result_t *r)
{
    if (!r || r->me < 0 || r->me >= r->n || r->me >= 8) return 0;
    return !r->passed[r->me] && round_i((double)r->score[r->me]) == round_i((double)r->fly_score);
}

int fx_end_chase(const round_result_t *r) { return r && r->n > 0 && r->next[0] == NEXT_FIGHT; }

const char *fx_end_head(const round_result_t *r)
{
    if (!r || r->me < 0 || r->me >= r->n || r->me >= 8) return "결과";
    int won = r->passed[r->me] != 0;
    if (fx_end_chase(r)) return won ? "안 물렸어요!" : "물렸어요...";
    return fx_end_draw(r) ? "비겼어요!" : (won ? "이겼어요!" : "아쉬워요...");
}

int fx_end_reason(const round_result_t *r, char *out, size_t cap)
{
    char buf[160];
    int why;
    int n = r->n < 8 ? r->n : 8, f = round_i((double)r->fly_score);
    if (fx_end_chase(r)) {                                   /* 보스전 1페이즈(추격): 점수 대신 물렸는가와 다음 단계 */
        if (r->me < 0 || r->me >= n) {
            int k = 0;
            for (int i = 0; i < n; i++) k += r->passed[i] != 0;
            snprintf(buf, sizeof buf, "%d명 중 %d명 안 물림 · 이제 3D 싸움!", n, k);
            why = FX_END_WHY_CHASE_WATCH;
        } else if (r->passed[r->me]) {
            snprintf(buf, sizeof buf, "이제 3D 싸움!");
            why = FX_END_WHY_CHASE_SAFE;
        } else {
            snprintf(buf, sizeof buf, "체력 하나 잃고 · 이제 3D 싸움!");
            why = FX_END_WHY_CHASE_BIT;
        }
    } else if (r->me < 0 || r->me >= n) {
        int k = 0;
        for (int i = 0; i < n; i++) k += r->passed[i] != 0;
        snprintf(buf, sizeof buf, "%d명 중 %d명 통과 · 초파리 %d점", n, k, f);
        why = FX_END_WHY_WATCH;
    } else {
        int me = r->me, s = round_i((double)r->score[me]), combo = r->max_combo[me];
        if (fx_end_draw(r)) {
            snprintf(buf, sizeof buf, "%d 대 %d 동점 · 같으면 통과", s, f);
            why = FX_END_WHY_DRAW;
        } else if (fx_end_ot_lost(r)) {
            snprintf(buf, sizeof buf, "%d 대 %d 동점 · 연장전 패", s, f);
            why = FX_END_WHY_OT_LOSE;
        } else if (r->passed[me]) {
            if (r->bonus_comeback[me] > 0) {
                snprintf(buf, sizeof buf, "%d점 이상 뒤처져 역전 · %d 대 %d", BEHIND_LEAD, s, f);
                why = FX_END_WHY_COMEBACK;
            } else if (r->bonus_perfect[me] > 0) {
                snprintf(buf, sizeof buf, "실점 없이 이겼어요 · %d 대 %d", s, f);
                why = FX_END_WHY_PERFECT;
            } else if (combo >= FEVER_AT) {
                snprintf(buf, sizeof buf, "최고 콤보 %d번 · %d 대 %d", combo, s, f);
                why = FX_END_WHY_COMBO;
            } else {
                snprintf(buf, sizeof buf, "내 %d점 · 초파리 %d점", s, f);
                why = FX_END_WHY_WIN;
            }
        } else if (f - s > 0 && f - s <= CLOSE_LOSS) {
            snprintf(buf, sizeof buf, "딱 %d점 모자랐어요 · %d 대 %d", f - s, s, f);
            why = FX_END_WHY_CLOSE;
        } else if (combo >= FEVER_AT) {
            snprintf(buf, sizeof buf, "최고 콤보 %d번 · %d 대 %d", combo, s, f);
            why = FX_END_WHY_LOSE_COMBO;
        } else {
            snprintf(buf, sizeof buf, "내 %d점 · 초파리 %d점", s, f);
            why = FX_END_WHY_LOSE;
        }
    }
    if (cap > 0) {
        /* 작은 버퍼에 자를 때 한글 한 글자의 가운데에서 자르지 않는다 */
        size_t len = strlen(buf);
        if (len >= cap) {
            len = cap - 1;
            while (len > 0 && ((unsigned char)buf[len] & 0xC0) == 0x80) len--;
        }
        memcpy(out, buf, len);
        out[len] = '\0';
    }
    return why;
}

/* ---- 그리기 ---- */
static const rgb_t INK = { 0x1c, 0x16, 0x30 }, PAPER = { 0xff, 0xff, 0xff }, ACC = { 0xff, 0xd8, 0x2a },
                   ORANGE = { 0xff, 0x9a, 0x3c }, SKY_T = { 0xbf, 0xe6, 0xff }, DARK = { 0x08, 0x08, 0x10 };

/* 큰 한 단어(픽셀 글꼴, Galmuri11 Bold)를 k배로 키워 (cx, cy)를 가운데로 찍는다. 윤곽선 한 칸, 아래로만 sdy칸의 그림자,
 * 위 절반 top, 아래 절반 bot. 판 없이 찍는다 */
#define WM_W 200
#define WM_H 16
#define WS_W (WM_W * 3 + 8)
#define WS_H (WM_H * 3 + 8)
static void word(px_t *p, int cx, int cy, const char *s, int k, rgb_t top, rgb_t bot, rgb_t line, int sdy)
{
    static uint8_t m[WM_W * WM_H], big[WS_W * WS_H], ring[WS_W * WS_H];
    memset(m, 0, sizeof m);
    int w = pf_mask(m, WM_W, WM_H, 0, 0, s), h = pf_cap();
    if (w <= 0) return;
    if (w > WM_W) w = WM_W;
    if (k < 1) k = 1;
    if (k > 3) k = 3;
    int bw = w * k + 4, bh = WM_H * k + 4;                   /* 둘레 두 칸 */
    memset(big, 0, sizeof big);
    memset(ring, 0, sizeof ring);
    for (int y = 0; y < WM_H; y++)
        for (int x = 0; x < w; x++)
            if (m[y * WM_W + x])
                for (int dy = 0; dy < k; dy++)
                    for (int dx = 0; dx < k; dx++) big[(2 + y * k + dy) * WS_W + 2 + x * k + dx] = 1;
    for (int y = 1; y < bh - 1; y++)                          /* 윤곽선: 한 칸 넓힌다 */
        for (int x = 1; x < bw - 1; x++)
            if (big[y * WS_W + x])
                for (int dy = -1; dy <= 1; dy++)
                    for (int dx = -1; dx <= 1; dx++) ring[(y + dy) * WS_W + x + dx] = 1;
    int ox = cx - bw / 2, oy = cy - (h * k) / 2 - 2, mid = 2 + (h * k + 1) / 2;
    for (int y = 0; y < bh; y++)
        for (int x = 0; x < bw; x++)
            if (ring[y * WS_W + x] && sdy > 0) px_rect(p, ox + x, oy + y + sdy, 1, 1, line);
    for (int y = 0; y < bh; y++)
        for (int x = 0; x < bw; x++) {
            if (big[y * WS_W + x]) px_rect(p, ox + x, oy + y, 1, 1, y < mid ? top : bot);
            else if (ring[y * WS_W + x]) px_rect(p, ox + x, oy + y, 1, 1, line);
        }
}

/* 원 밖을 덮는다. r은 0~1(1이면 격자 가운데에서 그림의 가장 먼 모서리까지), 격자 칸 단위로 끊어 픽셀 그림의 결을 지킨다.
 * 둘레에 노란 테 두 칸 */
static void iris_cover(image_t *im, double r)
{
    px_t P = px_begin(im), *p = &P;
    int x0, y0, w, h;
    px_bounds(p, &x0, &y0, &w, &h);
    double cx = PX_GW * 0.5, cy = PX_GH * 0.5;
    double far = sqrt((double)(x0 + w - cx) * (x0 + w - cx) + (double)(y0 + h - cy) * (y0 + h - cy));
    double R = r * far, rim = r > 0.0 ? 2.0 : 0.0;
    for (int gy = y0; gy < y0 + h; gy++) {
        double dy = gy + 0.5 - cy;
        int run = x0;                                         /* 검은 칸을 이어서 칠한다 */
        for (int gx = x0; gx <= x0 + w; gx++) {
            int kind = 2;                                     /* 0 안(그대로), 1 테, 2 밖 */
            if (gx < x0 + w) {
                double dx = gx + 0.5 - cx, d = sqrt(dx * dx + dy * dy);
                kind = d <= R ? 0 : (d <= R + rim ? 1 : 2);
            } else {
                kind = -1;
            }
            if (kind != 2) {
                if (gx > run) px_rect(p, run, gy, gx - run, 1, DARK);
                run = gx + 1;
                if (kind == 1) px_rect(p, gx, gy, 1, 1, ACC);
            }
        }
    }
}

static void round_line(image_t *im, int round, int n_rounds)
{
    if (round <= 0 || n_rounds <= 0) return;
    char buf[32];
    snprintf(buf, sizeof buf, "ROUND %d/%d", round, n_rounds);
    px_t P = px_begin(im);
    word(&P, PX_GW / 2, PX_GH / 2, buf, 2, PAPER, SKY_T, INK, 2);
}

static struct {
    uint8_t *px;
    int w, h, ok, word;
} snap;

void fx_end_capture(const image_t *im, int w)
{
    if (!im || !im->px) { snap.ok = 0; return; }
    size_t n = (size_t)im->w * (size_t)im->h * 3;
    if (snap.w != im->w || snap.h != im->h || !snap.px) {
        uint8_t *q = realloc(snap.px, n);
        if (!q) { snap.ok = 0; return; }
        snap.px = q;
        snap.w = im->w;
        snap.h = im->h;
    }
    memcpy(snap.px, im->px, n);
    snap.word = w;
    snap.ok = 1;
}

void fx_end_drop(void) { snap.ok = 0; }

int fx_end_cover(image_t *im, double te, int round, int n_rounds)
{
    if (!im) return 0;
    int k = fx_end_tick(te);
    if (k >= K(FX_END_IRIS_OPEN)) return 0;
    px_t P = px_begin(im), *p = &P;
    if (k >= K(FX_END_IRIS_SHUT) || !snap.ok || snap.w != im->w || snap.h != im->h) {
        hd_fill(im, DARK);                                    /* 다 닫혔다(잡아 둔 장이 없어도 여기서 시작한다) */
    } else {
        memcpy(im->px, snap.px, (size_t)im->w * (size_t)im->h * 3);   /* 멈춘 화면: 마지막 진행 화면 그대로 */
        const char *s = fx_end_word_text(snap.word);
        if (fx_end_stamp_big(te)) word(p, PX_GW / 2, PX_GH / 2, s, 3, PAPER, PAPER, INK, 0);
        else word(p, PX_GW / 2, PX_GH / 2, s, 2, PAPER, snap.word == FX_END_FINISH ? ACC : ORANGE, INK, 2);
        double r = fx_end_iris(te);
        if (r >= 0.0) iris_cover(im, r);
    }
    if (fx_end_round_on(te)) round_line(im, round, n_rounds);
    return 1;
}

/* 꼴찌 역전 찬스(core/chance.h)를 받은 사람이 이겼다: 이유 한 줄과 같은 때 오른쪽 위(왼쪽 위의 내 보너스 영수증과 마주 보는
 * 자리, 결과 한 마디와 단상의 왕관에 겹치지 않는다)에 "역전 찬스 +30"과 그 사람 이름 두 줄을 오른쪽에 붙여 쓴다.
 * 판 없이 윤곽선 글자이고 처음 두 장은 한 칸 위에 있다가 내려앉는다(딱지와 같다) */
void fx_end_chance(image_t *im, double te, const char *name)
{
    if (!im || !name || !name[0] || !fx_end_reason_on(te)) return;
    char head[32], nm[64];
    snprintf(head, sizeof head, "역전 찬스 +%d", BONUS_CHANCE);
    tx_fit(7.0f, name, 60.0f, nm, sizeof nm);
    px_t P = px_begin(im);
    float jump = fx_end_tick(te) - fx_end_tick(FX_END_REASON) < 2 ? 1.0f : 0.0f, xr = (float)(PX_GW - 5);
    tx_ink_t hk = { ACC, INK, 1, 1, 1 }, nk = { PAPER, INK, 1, 1, 1 };
    tx(&P, xr - tx_w(9.0f, head), 6.0f - jump, 9.0f, head, &hk);
    tx(&P, xr - tx_w(7.0f, nm), 17.0f - jump, 7.0f, nm, &nk);
}

void fx_end_open(image_t *im, double te, int round, int n_rounds)
{
    double r = fx_end_iris(te);
    if (!im || r < 0.0 || fx_end_tick(te) < K(FX_END_IRIS_OPEN)) return;
    iris_cover(im, r);
    if (fx_end_round_on(te)) round_line(im, round, n_rounds);
}
