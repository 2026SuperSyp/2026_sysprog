/* 규칙 카드(ui/card_hd.c)와 미리보기 자료(ui/preview.c)에서 계산만 하는 곳과, 여러 크기와 인원에서 그려 보기.
 *   - 미리보기 자료: 만들고 읽으면 같다. 깨지거나(한 바이트), 잘리거나, 머리가 틀리거나, 그림의 개수가 넘치거나 모자라거나,
 *     색 번호가 한도를 넘거나, 장면 수가 0이거나 너무 많으면 읽지 않는다. 게임 이름으로 찾는다. 장면을 차례로 되풀이한다
 *   - 저장소에 넣은 자료(ui/assets/preview 폴더의 .pvw)가 모두 읽히고 장면이 2~4장이며 자기 이름으로 찾아진다
 *   - 미리보기 위의 키 묶음: 게임이 쓰는 키를 키보드에 놓인 모양대로(W 위, A S D 아래 줄, F는 D 옆, 스페이스는 밑의 긴 키)
 *     늘어놓고 쓰지 않는 W A S D도 빈 키로 둔다. 묶음은 장면들이 덜 붐비는 한 자리에 고정한다
 *   - 진행 화면의 남은 시간 글: 이번 판의 길이를 모르면(카운트다운) "--"
 *   - 말풍선의 글자 수와 한 글자씩 나오는 것, 넘김, 카운트다운의 때(숫자, 시프봇의 자리, 들어오는 몫, 참가자가 빠지는 것)
 *   - 그려 보기: 960x536, 1440x804, 2400x1340에서 1~3명, 관전자, 2페이즈의 관전, 미리보기가 없는 게임, 아주 긴 이름으로
 *     카드와 넘김과 카운트다운을 그려도 깨지지 않는다(메모리 검사가 본다) */
#include "ui/arcade.h"
#include "ui/preview.h"
#include "t.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- 미리보기 자료 ---- */
static uint8_t *scene_px(int seed)
{
    uint8_t *px = malloc(PANE_W * PANE_H);
    for (int i = 0; i < PANE_W * PANE_H; i++) px[i] = (uint8_t)(i / 300 % 7 == 0 ? (seed + i / 1000) % 24 : 1 + seed % 3);
    return px;
}

static void make_pv(pv_t *p, int n)
{
    memset(p, 0, sizeof *p);
    snprintf(p->title, sizeof p->title, "보트 탈출");
    p->n = n;
    static const char *const keys[4] = { "A", "D", "SPACE", "" };
    for (int i = 0; i < n; i++) {
        snprintf(p->scene[i].key, sizeof p->scene[i].key, "%s", keys[i % 4]);
        p->scene[i].ms = 400 + 100 * i;
        p->scene[i].px = scene_px(i);
    }
}

static void preview_round_trip(void)
{
    pv_t a, b;
    make_pv(&a, 3);
    a.spot = 4;
    size_t need = pv_encode(&a, NULL, 0);
    T_CHECK(need > 20);
    uint8_t *buf = malloc(need);
    T_EQ_INT(pv_encode(&a, buf, need), need);
    T_EQ_INT(pv_encode(&a, buf, need - 1), need);                 /* 모자라면 쓰지 않고 크기만 */
    T_EQ_INT(pv_decode(buf, need, &b), 0);
    T_CHECK(strcmp(b.title, "보트 탈출") == 0);
    T_EQ_INT(b.n, 3);
    T_EQ_INT(b.spot, 4);
    for (int i = 0; i < 3; i++) {
        T_CHECK(strcmp(a.scene[i].key, b.scene[i].key) == 0);
        T_EQ_INT(a.scene[i].ms, b.scene[i].ms);
        T_CHECK(b.scene[i].px && memcmp(a.scene[i].px, b.scene[i].px, PANE_W * PANE_H) == 0);
    }
    pv_free(&b);
    T_CHECK(b.n == 0 && b.scene[0].px == NULL);

    /* 어느 한 바이트가 바뀌어도 읽지 않는다 */
    int bad = 0;
    for (size_t k = 0; k < need; k += 7) {
        buf[k] ^= 0x41;
        if (pv_decode(buf, need, &b) == 0) { bad++; pv_free(&b); }
        buf[k] ^= 0x41;
    }
    T_EQ_INT(bad, 0);
    /* 잘리거나 뒤에 더 붙어도 */
    T_CHECK(pv_decode(buf, need - 1, &b) != 0);
    T_CHECK(pv_decode(buf, 10, &b) != 0);
    T_CHECK(pv_decode(buf, 0, &b) != 0);
    T_CHECK(pv_decode(NULL, need, &b) != 0);
    uint8_t *longer = malloc(need + 3);
    memcpy(longer, buf, need);
    longer[need] = longer[need + 1] = longer[need + 2] = 0;
    T_CHECK(pv_decode(longer, need + 3, &b) != 0);
    free(longer);
    T_EQ_INT(pv_decode(buf, need, &b), 0);                         /* 원래 것은 그대로 읽힌다 */
    pv_free(&b);
    free(buf);
    pv_free(&a);

    /* 만들 때부터 틀린 값은 만들지 않는다: 장면 0, 너무 많음, 색 번호가 넘침, 이름이 비었음, 시간이 범위 밖 */
    make_pv(&a, 2);
    a.n = 0; T_EQ_INT(pv_encode(&a, NULL, 0), 0);
    a.n = PV_MAX_SCENES + 1; T_EQ_INT(pv_encode(&a, NULL, 0), 0);
    a.n = 2;
    a.scene[1].px[5] = PV_COLOR_MAX; T_EQ_INT(pv_encode(&a, NULL, 0), 0);
    a.scene[1].px[5] = 3;
    a.title[0] = '\0'; T_EQ_INT(pv_encode(&a, NULL, 0), 0);
    snprintf(a.title, sizeof a.title, "x");
    a.scene[0].ms = 20; T_EQ_INT(pv_encode(&a, NULL, 0), 0);
    a.scene[0].ms = 500;
    a.spot = PV_SPOTS + 1; T_EQ_INT(pv_encode(&a, NULL, 0), 0);
    a.spot = 0;
    T_CHECK(pv_encode(&a, NULL, 0) > 0);
    pv_free(&a);
}

/* 손으로 만든 자료: 그림의 개수 합이 맞지 않거나 색 번호가 넘치면 읽지 않는다(체크섬은 맞춰 준다) */
static uint32_t fnv(const uint8_t *p, size_t n)
{
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 16777619u; }
    return h;
}
static size_t hand_made(uint8_t *b, int total_px, int color)
{
    size_t n = 0;
    memcpy(b, "SSPV", 4); n = 4;
    b[n++] = 1; b[n++] = 1; b[n++] = PANE_W; b[n++] = PANE_H; b[n++] = 0;   /* 판, 장면 수, 칸 크기, 키 묶음 자리 */
    b[n++] = 1; b[n++] = 'x';
    b[n++] = 1; b[n++] = 'A';
    b[n++] = 0xF4; b[n++] = 0x01;                                    /* 500ms */
    size_t len_at = n;
    n += 4;
    size_t data0 = n;
    for (int left = total_px; left > 0;) {
        int run = left > 255 ? 255 : left;
        b[n++] = (uint8_t)run; b[n++] = (uint8_t)color;
        left -= run;
    }
    uint32_t dl = (uint32_t)(n - data0);
    b[len_at] = (uint8_t)dl; b[len_at + 1] = (uint8_t)(dl >> 8); b[len_at + 2] = (uint8_t)(dl >> 16); b[len_at + 3] = (uint8_t)(dl >> 24);
    uint32_t h = fnv(b, n);
    b[n++] = (uint8_t)h; b[n++] = (uint8_t)(h >> 8); b[n++] = (uint8_t)(h >> 16); b[n++] = (uint8_t)(h >> 24);
    return n;
}
static void preview_hand_made(void)
{
    static uint8_t b[400];
    pv_t p;
    size_t n = hand_made(b, PANE_W * PANE_H, 2);
    T_EQ_INT(pv_decode(b, n, &p), 0);
    if (p.n == 1) T_CHECK(p.scene[0].px[0] == 2 && p.scene[0].px[PANE_W * PANE_H - 1] == 2 && strcmp(p.scene[0].key, "A") == 0);
    pv_free(&p);
    n = hand_made(b, PANE_W * PANE_H - 1, 2); T_CHECK(pv_decode(b, n, &p) != 0);       /* 한 픽셀 모자람 */
    n = hand_made(b, PANE_W * PANE_H + 1, 2); T_CHECK(pv_decode(b, n, &p) != 0);       /* 한 픽셀 넘침 */
    n = hand_made(b, PANE_W * PANE_H, PV_COLOR_MAX); T_CHECK(pv_decode(b, n, &p) != 0);
    n = hand_made(b, PANE_W * PANE_H, 2);
    b[6] = PANE_W - 1;                                              /* 칸 크기가 다르다 */
    uint32_t h = fnv(b, n - 4);
    b[n - 4] = (uint8_t)h; b[n - 3] = (uint8_t)(h >> 8); b[n - 2] = (uint8_t)(h >> 16); b[n - 1] = (uint8_t)(h >> 24);
    T_CHECK(pv_decode(b, n, &p) != 0);
}

static void preview_lookup_and_loop(void)
{
    pv_t list[3];
    make_pv(&list[0], 2);
    make_pv(&list[1], 3);
    make_pv(&list[2], 4);
    snprintf(list[1].title, sizeof list[1].title, "파리채 피하기");
    snprintf(list[2].title, sizeof list[2].title, "거미줄 탈출");
    T_CHECK(pv_lookup(list, 3, "파리채 피하기") == &list[1]);
    T_CHECK(pv_lookup(list, 3, "보트 탈출") == &list[0]);
    T_CHECK(pv_lookup(list, 3, "보트") == NULL);
    T_CHECK(pv_lookup(list, 3, "") == NULL);
    T_CHECK(pv_lookup(list, 3, NULL) == NULL);
    T_CHECK(pv_lookup(NULL, 0, "보트 탈출") == NULL);

    /* 되풀이: 400, 500, 600ms */
    const pv_t *p = &list[1];
    double at;
    T_EQ_INT(pv_scene_at(p, 0.0, &at), 0);
    T_CHECK(at < 1e-9);
    T_EQ_INT(pv_scene_at(p, 0.399, NULL), 0);
    T_EQ_INT(pv_scene_at(p, 0.401, &at), 1);
    T_CHECK(at > 0.0 && at < 0.01);
    T_EQ_INT(pv_scene_at(p, 0.899, NULL), 1);
    T_EQ_INT(pv_scene_at(p, 0.901, NULL), 2);
    T_EQ_INT(pv_scene_at(p, 1.499, NULL), 2);
    T_EQ_INT(pv_scene_at(p, 1.501, NULL), 0);                       /* 한 바퀴 1.5초 */
    T_EQ_INT(pv_scene_at(p, 15.0 + 0.45, NULL), 1);
    T_EQ_INT(pv_scene_at(p, -3.0, NULL), 0);
    T_EQ_INT(pv_scene_at(NULL, 1.0, NULL), -1);
    for (int i = 0; i < 3; i++) pv_free(&list[i]);
}

/* 저장소에 넣은 자료 */
static void preview_assets(void)
{
    DIR *d = opendir(PV_DIR);
    T_CHECK(d != NULL);
    if (!d) return;
    int files = 0;
    size_t bytes = 0;
    struct dirent *e;
    while ((e = readdir(d))) {
        size_t len = strlen(e->d_name);
        if (len < 5 || strcmp(e->d_name + len - 4, ".pvw") != 0) continue;
        char path[512];
        snprintf(path, sizeof path, "%s/%s", PV_DIR, e->d_name);
        FILE *f = fopen(path, "rb");
        T_CHECK(f != NULL);
        if (!f) continue;
        static uint8_t buf[1 << 20];
        size_t n = fread(buf, 1, sizeof buf, f);
        fclose(f);
        bytes += n;
        pv_t p;
        int ok = pv_decode(buf, n, &p) == 0;
        if (!ok) printf("  읽지 못함: %s\n", path);
        T_CHECK(ok);
        if (!ok) continue;
        files++;
        T_CHECK(p.n >= 2 && p.n <= PV_MAX_SCENES);
        T_CHECK(p.spot >= 0 && p.spot <= PV_SPOTS);
        for (int i = 0; i < p.n; i++) T_CHECK(p.scene[i].key[0] != '\0');
        const pv_t *found = pv_find(p.title);
        T_CHECK(found != NULL && strcmp(found->title, p.title) == 0);
        pv_free(&p);
    }
    closedir(d);
    T_CHECK(files >= 6);                                            /* 여섯 스테이지 */
    T_CHECK(bytes < 200 * 1024);
    T_CHECK(pv_find("없는 게임") == NULL);
}

/* ---- 키 묶음 ---- */
static const card_key_t *find_key(const card_key_t *k, int n, const char *label)
{
    for (int i = 0; i < n; i++) if (!strcmp(k[i].label, label)) return &k[i];
    return NULL;
}

static void key_layout(void)
{
    card_key_t k[CARD_KEYS_MAX];
    const card_key_t *w, *a, *s, *d, *f, *sp;
    /* 좌우만 쓰는 게임: W와 S는 자리만(빈 키) */
    int n = card_key_layout("A D 좌우 이동", "피해!", k);
    T_EQ_INT(n, 4);
    w = find_key(k, n, "W"); a = find_key(k, n, "A"); s = find_key(k, n, "S"); d = find_key(k, n, "D");
    T_CHECK(w && a && s && d && !find_key(k, n, "F") && !find_key(k, n, "SPACE"));
    if (w && a && s && d) {
        T_CHECK(!w->used && a->used && !s->used && d->used);
        T_CHECK(w->row == 0 && w->col == 1 && a->row == 1 && a->col == 0 && s->row == 1 && s->col == 1 && d->row == 1 && d->col == 2);
        T_CHECK(w->w == 1 && a->w == 1);
    }
    /* 보트 탈출: F는 D 옆, S만 빈 키 */
    n = card_key_layout("A D 젓기 W 물튀김 F 열매", "저어!", k);
    T_EQ_INT(n, 5);
    f = find_key(k, n, "F"); s = find_key(k, n, "S"); w = find_key(k, n, "W");
    T_CHECK(f && f->used && f->row == 1 && f->col == 3 && s && !s->used && w && w->used);
    /* 플래핑 플라이: 스페이스는 아래 줄 밑의 긴 키, W는 위. A S D는 빈 키 */
    n = card_key_layout("스페이스 또는 W", "날아!", k);
    T_EQ_INT(n, 5);
    sp = find_key(k, n, "SPACE"); w = find_key(k, n, "W"); a = find_key(k, n, "A");
    T_CHECK(sp && sp->used && sp->row == 2 && sp->col == 0 && sp->w == 3);
    T_CHECK(w && w->used && a && !a->used);
    /* W A S D 모두, 마우스는 키가 아니다 */
    n = card_key_layout("W A S D 이동", "올라가!", k);
    T_EQ_INT(n, 4);
    for (int i = 0; i < n; i++) T_CHECK(k[i].used);
    T_EQ_INT(card_key_layout("A D 또는 마우스", "피해!", k), 4);
    T_EQ_INT(card_key_layout("마우스", "", k), 0);                 /* 쓰는 키가 없으면 묶음을 그리지 않는다 */
    T_EQ_INT(card_key_layout(NULL, NULL, k), 0);
    /* 장면의 키 이름과 맞추기 */
    n = card_key_layout("스페이스 또는 W", "날아!", k);
    sp = find_key(k, n, "SPACE");
    T_CHECK(sp && card_key_is(sp, "SPACE") && card_key_is(sp, "스페이스") && !card_key_is(sp, "W") && !card_key_is(sp, ""));
}

/* 키 묶음의 자리: 장면들에서 덜 붐비는 곳. 모든 장면에 같은 자리 */
static void key_spot(void)
{
    pv_t p;
    make_pv(&p, 3);
    for (int s = 0; s < 3; s++) memset(p.scene[s].px, 1, PANE_W * PANE_H);
    /* 왼쪽 아래 40x40이 붐빈다 */
    for (int s = 0; s < 3; s++)
        for (int y = PANE_H - 40; y < PANE_H; y++) for (int x = 0; x < 40; x++) p.scene[s].px[y * PANE_W + x] = (uint8_t)(5 + (x + y) % 3);
    int x = -1, y = -1;
    T_EQ_INT(pv_key_spot(&p, 30, 30, &x, &y), 0);
    T_CHECK(x >= 0 && y >= 0 && x + 30 <= PANE_W && y + 30 <= PANE_H);
    T_CHECK(!(x < 40 && y + 30 > PANE_H - 40));                    /* 붐비는 곳을 가리지 않는다 */
    /* 오른쪽 아래가 붐비면 왼쪽으로. 한 장면에만 있어도 피한다 */
    for (int s = 0; s < 3; s++) memset(p.scene[s].px, 1, PANE_W * PANE_H);
    for (int yy = PANE_H - 40; yy < PANE_H; yy++) for (int xx = PANE_W - 40; xx < PANE_W; xx++) p.scene[2].px[yy * PANE_W + xx] = 7;
    T_EQ_INT(pv_key_spot(&p, 30, 30, &x, &y), 0);
    T_CHECK(x + 30 <= PANE_W - 40 || y + 30 <= PANE_H - 40);
    /* 장면 차례를 바꿔도 같은 자리 */
    int x2, y2;
    uint8_t *tmp = p.scene[0].px; p.scene[0].px = p.scene[2].px; p.scene[2].px = tmp;
    T_EQ_INT(pv_key_spot(&p, 30, 30, &x2, &y2), 0);
    T_CHECK(x2 == x && y2 == y);
    /* 묶음이 칸보다 크거나 자료가 없으면 못 정한다 */
    T_CHECK(pv_key_spot(&p, PANE_W + 1, 10, &x, &y) != 0);
    T_CHECK(pv_key_spot(NULL, 10, 10, &x, &y) != 0);
    /* 만드는 도구가 자리를 정해 두었으면 그것: 2는 아래 오른쪽, 5는 위 왼쪽 */
    p.spot = 2;
    T_EQ_INT(pv_key_spot(&p, 30, 30, &x, &y), 0);
    T_CHECK(x == PANE_W - 30 - 2 && y == PANE_H - 30 - 2);
    p.spot = 5;
    T_EQ_INT(pv_key_spot(&p, 30, 30, &x, &y), 0);
    T_CHECK(x == 2 && y == 2);
    pv_free(&p);
}

/* 진행 화면의 남은 시간 */
static void time_text(void)
{
    char b[16];
    hud_t h = { .ticks_left = 399, .n_ticks = 400 };
    art_play_time_text(&h, b, sizeof b);
    T_CHECK(strcmp(b, "20.0") == 0);
    h.ticks_left = 0;
    art_play_time_text(&h, b, sizeof b);
    T_CHECK(strcmp(b, "0.0") == 0);
    h.ticks_left = 599; h.n_ticks = 600; h.time_hidden = 1;           /* 카운트다운: 이번 판의 길이를 아직 모른다 */
    art_play_time_text(&h, b, sizeof b);
    T_CHECK(strcmp(b, "--") == 0);
}

/* ---- 때 ---- */
static void timing(void)
{
    T_EQ_INT(card_rule_chars("+ 차례대로 [노 젓기]\n- 물림\n! [멀리]"), 9 + 2 + 2);
    T_EQ_INT(card_rule_chars(""), 0);
    T_EQ_INT(card_rule_chars(NULL), 0);
    T_EQ_INT(card_rule_chars("AB"), 2);                             /* 표시 없는 줄 */

    /* 한 글자씩: 말하기 전에는 0, 줄지 않고, 넘지 않고, 끝나면 다 */
    int total = 30, prev = 0;
    T_EQ_INT(card_reveal(0.0, total), 0);
    T_EQ_INT(card_reveal(CARD_TALK_AT - 0.01, total), 0);
    for (double t = 0.0; t < 5.0; t += 0.013) {
        int r = card_reveal(t, total);
        T_CHECK(r >= prev && r <= total);
        prev = r;
    }
    T_EQ_INT(card_reveal(CARD_TALK_AT + total / CARD_TALK_CPS + 0.01, total), total);
    T_EQ_INT(card_reveal(100.0, 0), 0);

    /* 넘김 */
    T_CHECK(card_drop_at(0.0) == 0.0f);
    T_CHECK(card_drop_at(ART_CARD_DROP) == 1.0f && card_drop_at(9.0) == 1.0f);
    float pd = 0.0f;
    for (double t = 0.0; t <= ART_CARD_DROP; t += 0.01) { float d = card_drop_at(t); T_CHECK(d >= pd); pd = d; }

    /* 카운트다운 */
    int hx, hy;
    art_play_host_xy(&hx, &hy);
    T_CHECK(hx > 200 && hx < PX_GW && hy >= 0 && hy < 40);         /* 진행 화면의 오른쪽 위 */
    card_count_t c = card_count_at(0.0);
    T_CHECK(c.say && !c.go && !c.landed && c.digit == 3);
    T_CHECK(c.sx == CARD_HOST_X && c.sy == CARD_HOST_Y && c.slide == 0.0f && c.right_out == 0.0f);
    T_EQ_INT(card_count_at(0.49).digit, 3);
    T_EQ_INT(card_count_at(0.51).digit, 2);
    T_EQ_INT(card_count_at(1.01).digit, 1);
    T_EQ_INT(card_count_at(1.49).digit, 1);
    c = card_count_at(1.5);
    T_CHECK(c.go && c.digit == 0 && c.landed);
    T_CHECK(card_count_at(1.99).go && card_count_at(5.0).go);
    T_CHECK(!card_count_at(0.4).say);                              /* 말은 처음 0.35초 */
    float ps = 0.0f, pr = 0.0f;
    int was_landed = 0;
    for (double t = 0.0; t < 1.5; t += 0.01) {
        c = card_count_at(t);
        T_CHECK(c.slide >= ps && c.slide <= 1.0f);
        T_CHECK(c.right_out >= pr);
        ps = c.slide;
        pr = c.right_out;
        T_CHECK(c.landed == (c.slide >= 1.0f));                    /* 다 들어와야 진행 화면의 시프봇을 쓴다 */
        if (was_landed) T_CHECK(c.landed);
        was_landed = c.landed;
        T_CHECK(c.sx >= CARD_HOST_X - 1 && c.sx <= hx + 1);       /* 시프봇은 카드 자리에서 진행 화면 자리 사이 */
    }
    c = card_count_at(0.6);
    T_CHECK(c.sx == hx && c.sy == hy);                              /* 0.55초에 자리에 닿는다 */
    T_CHECK(card_count_at(0.8).landed);

    /* 참가자는 처음에 조금 올라갔다가 아래로 빠진다. 차례로(초파리가 마지막) */
    for (int i = 0; i < 4; i++) {
        T_CHECK(card_exit_dy(i, 0.0) == 0.0f);
        float lo = 0.0f;
        for (double t = 0.0; t < 0.6; t += 0.01) { float d = card_exit_dy(i, t); if (d < lo) lo = d; }
        T_CHECK(lo < -1.0f);                                         /* 깡충 */
        T_CHECK(card_exit_dy(i, 0.6) > 60.0f);                      /* 화면 밖 */
    }
    T_CHECK(card_exit_dy(0, 0.1) != card_exit_dy(3, 0.1));
}

/* ---- 다음 미니게임 돌림판 ---- */
static void reel(void)
{
    /* 자리: 0에서 시작해 CARD_REEL_END에 CARD_REEL_STEPS에 앉고, 그 뒤로는 그대로. 마지막 칸을 조금(0.5칸 안) 지나쳤다 돌아오는
     * 것 말고는 뒤로 가지 않는다 */
    T_CHECK(card_reel_pos(0.0) == 0.0 && card_reel_pos(-1.0) == 0.0);
    T_CHECK(card_reel_pos(CARD_REEL_END) == CARD_REEL_STEPS && card_reel_pos(9.0) == CARD_REEL_STEPS);
    T_EQ_INT(card_reel_step(CARD_REEL_END), CARD_REEL_STEPS);
    double prev = 0.0, top = 0.0;
    for (double t = 0.0; t <= CARD_REEL_END + 0.2; t += 0.001) {
        double p = card_reel_pos(t);
        if (p < CARD_REEL_STEPS - 0.5) T_CHECK(p >= prev - 1e-9);
        if (p > top) top = p;
        T_CHECK(card_reel_step(t) >= 0 && card_reel_step(t) <= CARD_REEL_STEPS);
        prev = p;
    }
    T_CHECK(top > CARD_REEL_STEPS + 0.02 && top < CARD_REEL_STEPS + 0.2);    /* 앉기 전에 조금 지나친다 */
    T_CHECK(card_reel_pos(0.05) >= 1.5);                                       /* 처음엔 한 틱에 한 칸 넘게 */
    /* 가운데에 서 있는 시간: 빠를 때는 2틱 안, 느려지면 4틱 넘게. 한 번 느려지면 끝까지 느리다 */
    int cur = card_reel_step(0.0), slow = 0, slow_n = 0;
    double since = 0.0;
    for (double t = 0.0005; t < CARD_REEL_END + 0.5; t += 0.001) {
        int s = card_reel_step(t);
        if (s == cur) continue;
        double dwell = t - since;
        if (since > 0.0) {
            T_CHECK(dwell <= 0.10 || dwell >= 0.20);
            if (dwell >= 0.20) { slow = 1; slow_n++; }
            else T_CHECK(!slow);
        }
        cur = s;
        since = t;
    }
    T_CHECK(slow_n >= 2);                                                      /* 멈추기 전 두 칸은 천천히 */
    T_EQ_INT(cur, CARD_REEL_STEPS);
    /* 멈추는 칸이 이번 게임이고, 게임은 차례대로 돈다 */
    for (int n = 2; n <= 6; n++)
        for (int g = 0; g < n; g++) {
            T_EQ_INT(card_reel_game(CARD_REEL_STEPS, n, g), g);
            T_EQ_INT((card_reel_game(3, n, g) + 1) % n, card_reel_game(4, n, g));
            T_CHECK(card_reel_game(-2, n, g) >= 0 && card_reel_game(-2, n, g) < n);
        }
    T_EQ_INT(card_reel_game(0, 0, 0), -1);
    /* 미니게임 카드에만: 보스전 1페이즈, 모르는 게임에는 없다. 말풍선은 멈춘 뒤에 */
    T_CHECK(art_card_reel("보트 탈출", 0) && art_card_reel("돌 피하기", 0));
    T_CHECK(!art_card_reel("보트 탈출", 1) && !art_card_reel("초파리 추격", 1) && !art_card_reel("초파리 추격", 0));
    T_CHECK(!art_card_reel("아무도 모르는 게임", 0) && !art_card_reel(NULL, 0));
    T_CHECK(CARD_TALK_AT + CARD_REEL_SHIFT > CARD_REEL_END);
    T_CHECK(CARD_HOLD_MS >= CARD_REEL_MS);                                     /* 모두 눌러도 멈추는 것은 본다 */
}

/* ---- 그려 보기 ---- */
static uint64_t sum_px(const image_t *im)
{
    uint64_t s = 0;
    for (size_t i = 0; i < (size_t)im->w * (size_t)im->h * 3; i += 97) s += im->px[i];
    return s;
}

static void draw_smoke(void)
{
    static const int scales[3] = { 4, 6, 10 };
    static const char *const titles[2] = { "보트 탈출", "아무도 모르는 게임" };    /* 미리보기가 있는 것과 없는 것 */
    canvas_t *blank = canvas_new(PANE_W, PANE_H), *panes[3] = { blank, blank, blank };
    ui_clear(blank, C_BG);
    for (int si = 0; si < 3; si++) {
        int n = scales[si];
        image_t *im = image_new(SCREEN_W * n, SCREEN_H * n), *from = image_new(SCREEN_W * n, SCREEN_H * n);
        memset(from->px, 90, (size_t)from->w * (size_t)from->h * 3);
        for (int ti = 0; ti < 2; ti++)
            for (int people = 1; people <= 3; people++)
                for (int who = -1; who < 2; who++) {                /* -1 관전자, 0 첫 자리, 1 둘째 자리 */
                    art_card_t c = { .title = titles[ti], .rule = "+ 차례대로 [노 젓기]\n- 초파리에 닿으면 물림\n! [멀리] 갈수록 고득점",
                                     .controls = "A D 젓기 W 물튀김 F 열매", .verb = "저어!", .round = 2, .n_rounds = 4,
                                     .phase2 = who == 1 && people == 3, .overtime = ti == 0 && people == 2,
                                     .chance = (people + ti + who + 1) % 4 };     /* 역전 찬스: 없음, 첫째~셋째 자리(빈 자리도) */
                    static const char *const names[3] = { "ABCDEFGHIJKLMNOP", "가나다라마바사아자", "지우" };
                    for (int s = 0; s < 3; s++) {
                        c.seat[s].name = names[s];
                        c.seat[s].color = s;
                        c.seat[s].me = s == who;
                        c.seat[s].state = s >= people ? ART_SEAT_EMPTY : (s == 2 && c.phase2 ? ART_SEAT_OUT : (s == 0 ? ART_SEAT_READY : ART_SEAT_WAIT));
                        c.seat[s].fill = 0.5f;
                    }
                    for (double t = 0.0; t < 4.0; t += 0.37) {
                        T_EQ_INT(art_card(im, &c, t), 1);
                        if (t < ART_CARD_DROP) art_card_drop(im, from, t);
                    }
                    hud_t hud = { .title = c.title, .ticks_left = 400, .n_ticks = 400, .round = 2, .lives = who >= 0 ? 2 : -1,
                                  .controls = c.controls, .watch = -1, .verb = c.verb };
                    hud.juice.loss_age = hud.juice.break_age = hud.juice.fly_age = hud.juice.fever_age = hud.juice.gain_age = JUICE_NEVER;
                    art_play_t v = { .hud = &hud, .n = people, .me = who >= 0 && who < people ? who : 0, .panes = panes, .fly = blank,
                                     .n_rounds = 4, .phase2 = c.phase2, .watching = who < 0 ? "지우" : NULL };
                    for (int p = 0; p < people; p++) { v.name[p] = names[p]; v.color[p] = p; v.lives[p] = 2; }
                    uint64_t before = sum_px(im);
                    for (double t = 0.0; t < 2.0; t += 0.11) art_count(im, &c, &v, t);
                    T_CHECK(sum_px(im) != before);
                    T_CHECK(hud.host_hide == 0 && hud.host_say == NULL);   /* 부른 쪽의 것은 바꾸지 않는다 */
                    if (c.overtime) {                                       /* 연장전: 시프봇이 셋 대신 "연장전!"을 알린다 */
                        art_count(im, &c, &v, 1.0);
                        uint64_t ot = sum_px(im);
                        c.overtime = 0;
                        art_count(im, &c, &v, 1.0);
                        T_CHECK(sum_px(im) != ot);
                    }
                }
        /* 너무 작은 그림은 그리지 않는다(부르는 쪽이 캔버스를 키운다) */
        image_free(im);
        image_free(from);
    }
    image_t *small = image_new(SCREEN_W * 3, SCREEN_H * 3);
    art_card_t c = { .title = "보트 탈출", .rule = "", .controls = "", .verb = "" };
    T_EQ_INT(art_card(small, &c, 1.0), 0);
    image_free(small);
    canvas_free(blank);
}

int main(void)
{
    preview_round_trip();
    preview_hand_made();
    preview_lookup_and_loop();
    preview_assets();
    key_layout();
    key_spot();
    time_text();
    timing();
    reel();
    draw_smoke();
    T_DONE();
}
