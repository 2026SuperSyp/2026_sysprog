/* preview_cap.c : 규칙 카드의 미리보기 자료(ui/assets/preview/스테이지이름.pvw)를 만든다. 형식은 ui/preview.h에 있다.
 *
 *   make previews                                    스테이지마다 이 도구를 붙여 만들고 돌린다
 *   build/dev/preview_cap_이름 이름 OUT.pvw [PPM폴더] 직접 돌릴 때. PPM폴더를 주면 찍은 장면을 그림으로도 남긴다(확인용)
 *
 * 스테이지 코드는 고치지 않는다. 스테이지를 이 프로세스 안에서 한 사람(가짜 뇌)으로 돌리고(host_play), 정해 둔 틱에
 * 정해 둔 키를 눌러 그 뒤의 내 칸을 찍는다. 장면마다 "이때 누르는 키"를 같이 적는다(카드가 그림 위에 키 묶음을 겹쳐 그 키만 눌린 모양으로 그린다).
 * 누르는 차례는 아래 표(SPEC)에 스테이지마다 적었다. 표에 없는 스테이지는 조작 키(stage_info_t의 controls)를 앞에서부터
 * 하나씩 누른다. 씨앗이 고정이라 언제 다시 만들어도 같은 자료가 나온다. */
#include "core/host.h"
#include "ui/hd.h"
#include "ui/preview.h"
#include "brain.h"
#include "stage.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define SEED      11
#define SCENE_MS  500

/* 장면 하나: from부터 to까지 every틱마다 key를 누르고(every가 0이면 from에 한 번), shot틱의 내 칸을 찍는다 */
typedef struct { const char *label; int sk, from, to, every, shot; } scene_spec_t;
/* spot: 키 묶음의 자리(ui/preview.h의 pv_key_spot 후보 번호). 0이면 카드가 장면을 보고 고른다. 고른 자리가 화면의 글이나
 * 중요한 것을 가리면 여기서 정한다 */
typedef struct { const char *id; int n; scene_spec_t s[PV_MAX_SCENES]; int spot; } stage_spec_t;

static const stage_spec_t SPEC[] = {
    /* 보트 탈출: 화면이 "지금! A"라고 할 때 A, 다음 차례에 D. 누르기 바로 전 장면을 찍는다(화면의 키와 묶음의 눌린 키가 같다) */
    { "boat", 4, { { "A", SK_LEFT, 5, 5, 0, 4 }, { "D", SK_RIGHT, 15, 15, 0, 14 }, { "A", SK_LEFT, 25, 25, 0, 24 },
                   { "D", SK_RIGHT, 35, 35, 0, 34 } }, 0 },
    /* 파리채 피하기: 그림자 밖으로 왼쪽, 오른쪽, 다시 왼쪽(키를 누르고 있는 것처럼 2틱마다) */
    { "swat", 3, { { "A", SK_LEFT, 18, 26, 2, 26 }, { "D", SK_RIGHT, 34, 58, 2, 58 }, { "A", SK_LEFT, 64, 76, 2, 76 } }, 0 },
    /* 거미줄 탈출: 거미줄 사이로 위로 오른다 */
    { "web", 4, { { "W", SK_UP, 10, 12, 2, 12 }, { "W", SK_UP, 14, 20, 2, 20 }, { "W", SK_UP, 22, 24, 2, 24 },
                  { "W", SK_UP, 26, 28, 2, 28 } }, 0 },
    /* 플래핑 플라이: 스페이스로 날갯짓해 가운데 높이로 날다가 기둥을 지난다("통과"). 위에는 안내 글("스페이스: 날기")이
     * 있어 묶음은 아래 왼쪽(땅 위, 새의 밑) */
    { "flap", 3, { { "SPACE", SK_ACT, 30, 42, 12, 45 }, { "SPACE", SK_ACT, 54, 54, 0, 57 }, { "SPACE", SK_ACT, 66, 66, 0, 69 } }, 1 },
    /* 음식 골라 먹기: 처음에 한 칸 비킨 뒤, 단 것(아이스크림) 쪽으로 오른쪽, 먹고(+8), 다음 단 것 쪽으로 왼쪽 */
    { "food", 4, { { "D", SK_RIGHT, 5, 100, 95, 101 }, { "D", SK_RIGHT, 103, 106, 3, 108 }, { "D", SK_RIGHT, 109, 112, 3, 116 },
                   { "A", SK_LEFT, 140, 146, 3, 150 } }, 0 },
    /* 초파리 추격: 차선 바꾸기, "점프!"에 점프, 막대 밑으로 슬라이드, 다시 차선 */
    { "run", 4, { { "A", SK_LEFT, 20, 20, 0, 24 }, { "W", SK_UP, 39, 39, 0, 42 }, { "S", SK_DOWN, 59, 59, 0, 62 },
                  { "D", SK_RIGHT, 73, 73, 0, 77 } }, 0 },
};

static stage_spec_t spec;
static uint8_t *shot_px[PV_MAX_SCENES];
static int last_tick;

static int key_sk(const char *k)
{
    if (!strcmp(k, "A")) return SK_LEFT;
    if (!strcmp(k, "D")) return SK_RIGHT;
    if (!strcmp(k, "W")) return SK_UP;
    if (!strcmp(k, "S")) return SK_DOWN;
    if (!strcmp(k, "F")) return SK_SUB;
    if (!strcmp(k, "스페이스") || !strcmp(k, "SPACE")) return SK_ACT;
    return SK_NONE;
}

/* 표에 없는 스테이지: 조작 키를 앞에서부터 하나씩, 20틱부터 15틱마다 한 번 누르고 3틱 뒤를 찍는다 */
static void default_spec(const stage_info_t *info, const char *id)
{
    static keycap_group_t g[KEYCAP_GROUPS];                 /* 장면의 키 이름이 이것을 가리킨다 */
    int ng = keycap_parse(info->controls, info->verb, g);
    memset(&spec, 0, sizeof spec);
    spec.id = id;
    for (int i = 0; i < ng && spec.n < PV_MAX_SCENES; i++)
        for (int k = 0; k < g[i].n && spec.n < PV_MAX_SCENES; k++) {
            int sk = key_sk(g[i].key[k]);
            if (sk == SK_NONE) continue;
            int t0 = 20 + 15 * spec.n;
            spec.s[spec.n++] = (scene_spec_t){ !strcmp(g[i].key[k], "스페이스") ? "SPACE" : g[i].key[k], sk, t0, t0, 0, t0 + 3 };
        }
}

static int fe_inputs(host_frontend_t *fe, int tick, host_input_t *out, int max)
{
    (void)fe;
    int n = 0;
    for (int i = 0; i < spec.n && n < max; i++) {
        const scene_spec_t *s = &spec.s[i];
        if (tick < s->from || tick > s->to) continue;
        if (s->every > 0 ? (tick - s->from) % s->every != 0 : tick != s->from) continue;
        out[n++] = (host_input_t){ .player = 0, .key = s->sk };
    }
    return n;
}

static void fe_frame(host_frontend_t *fe, int tick, const canvas_t *fly, canvas_t *const panes[], const stage_result_t *res,
                     const uint8_t *state)
{
    (void)fe; (void)fly; (void)res; (void)state;
    last_tick = tick;
    for (int i = 0; i < spec.n; i++) {
        if (tick != spec.s[i].shot || shot_px[i]) continue;
        shot_px[i] = malloc(PANE_W * PANE_H);
        if (shot_px[i]) for (int k = 0; k < PANE_W * PANE_H; k++) shot_px[i][k] = panes[0]->px[k];
    }
}

static void save_ppm(const char *dir, const char *id, int i, const uint8_t *px)
{
    char path[512];
    snprintf(path, sizeof path, "%s/%s_%d.ppm", dir, id, i);
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); return; }
    fprintf(f, "P6\n%d %d\n255\n", PANE_W * 4, PANE_H * 4);
    for (int y = 0; y < PANE_H * 4; y++)
        for (int x = 0; x < PANE_W * 4; x++) {
            rgb_t c = hd_color((color_t)px[(y / 4) * PANE_W + x / 4]);
            fputc(c.r, f); fputc(c.g, f); fputc(c.b, f);
        }
    fclose(f);
}

int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "쓰는 법: %s 스테이지이름 OUT.pvw [PPM폴더]\n", argv[0]); return 2; }
    const char *id = argv[1], *out = argv[2], *ppm = argc > 3 ? argv[3] : NULL;
    static char dir[96];
    snprintf(dir, sizeof dir, "stages/%s", id);
    const stage_info_t *info = stage_info();
    int found = 0;
    for (size_t i = 0; i < sizeof SPEC / sizeof SPEC[0]; i++)
        if (!strcmp(SPEC[i].id, id)) { spec = SPEC[i]; found = 1; }
    if (!found) default_spec(info, id);
    /* 표를 고치기 전에 차례를 바꿔 볼 때: PREVIEW_SPEC="키:시작:끝:간격:찍을틱;..." (예: "A:6:6:0:5;D:16:16:0:15") */
    const char *ov = getenv("PREVIEW_SPEC");
    if (ov && ov[0]) {
        static char lab[PV_MAX_SCENES][16];
        memset(&spec, 0, sizeof spec);
        spec.id = id;
        for (const char *q = ov; *q && spec.n < PV_MAX_SCENES;) {
            scene_spec_t *s = &spec.s[spec.n];
            if (sscanf(q, "%15[^:]:%d:%d:%d:%d", lab[spec.n], &s->from, &s->to, &s->every, &s->shot) != 5) break;
            s->label = lab[spec.n];
            s->sk = key_sk(lab[spec.n]);
            spec.n++;
            q = strchr(q, ';');
            if (!q) break;
            q++;
        }
    }
    if (spec.n < 1) { fprintf(stderr, "%s: 누를 키가 없어 미리보기를 만들지 않습니다\n", id); return 1; }
    int last = 0;
    for (int i = 0; i < spec.n; i++) if (spec.s[i].shot > last) last = spec.s[i].shot;

    host_opts_t o = { .stage_dir = dir, .seed = SEED, .n_players = 1, .n_ticks = last + 2, .brain = BRAIN_FAKE_FAST, .draws_per_tick = 1 };
    host_frontend_t fe = { .inputs = fe_inputs, .frame = fe_frame, .self = NULL };
    stage_result_t fin;
    if (host_play(&o, &fe, &fin) != 0) { fprintf(stderr, "%s: 스테이지를 돌리지 못했습니다\n", id); return 1; }

    pv_t pv = { .n = spec.n, .spot = spec.spot };
    snprintf(pv.title, sizeof pv.title, "%s", info->title ? info->title : id);
    for (int i = 0; i < spec.n; i++) {
        if (!shot_px[i]) { fprintf(stderr, "%s: %d틱의 장면을 찍지 못했습니다(마지막 틱 %d)\n", id, spec.s[i].shot, last_tick); return 1; }
        snprintf(pv.scene[i].key, sizeof pv.scene[i].key, "%s", spec.s[i].label);
        pv.scene[i].ms = SCENE_MS;
        pv.scene[i].px = shot_px[i];
        if (ppm) { mkdir(ppm, 0755); save_ppm(ppm, id, i, shot_px[i]); }
    }
    size_t need = pv_encode(&pv, NULL, 0);
    uint8_t *buf = need ? malloc(need) : NULL;
    if (!buf || pv_encode(&pv, buf, need) != need) { fprintf(stderr, "%s: 자료를 만들지 못했습니다\n", id); return 1; }
    FILE *f = fopen(out, "wb");
    if (!f || fwrite(buf, 1, need, f) != need) { perror(out); if (f) fclose(f); return 1; }
    fclose(f);
    printf("%s: %s, 장면 %d개, %zu바이트\n", out, pv.title, pv.n, need);
    free(buf);
    for (int i = 0; i < spec.n; i++) free(shot_px[i]);
    return 0;
}
