/* 배경 음악(ui/bgm.h)을 소리 서버 없이 본다.
 *   표       음 높이(라 = 440Hz), 곡마다 마디의 칸 수가 박자와 맞고 갈래들의 길이가 같은가(이어 붙여도 어긋나지 않는다),
 *            곡마다 빠르기, 박자, 조, 가락이 서로 다른가(같은 표를 두 번 쓰지 않았는가), 북 밑의 곡에 타악이 없는가
 *   연주     표본이 범위를 넘지 않고 효과음보다 작다. 곡 하나를 끝까지 연주하면 처음 칸으로 정확히 돌아온다
 *   바꾸기   곡을 바꿀 때 이웃 표본 사이의 차가 곡 안에서 나는 차보다 크지 않다(뚝 끊기는 튐이 없다). 0.3초 안에 바뀐다
 *   세기     세기 1이면 한 겹이 더해져 커지고, 2이면 빨라진다
 *   끄기     음악을 끄거나 음소거이면 표본을 만들지 않는다
 *   고르기   모든 화면에 곡이 있다. 게임마다 곡이 다르다. 효과음이 주인공인 순간에는 낮춘다
 *   스레드   게임 쪽이 곡을 바꾸는 동안 소리 스레드가 섞어도 된다 */
#include "ui/bgm.h"
#include "ui/snd.h"
#include "t.h"

#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#define SEC(x) ((int)((x) * SND_RATE))

static float fbuf[SND_RATE * 2 * 12];

static void render(bgm_t *b, int frames)
{
    memset(fbuf, 0, sizeof(float) * (size_t)frames * 2);
    bgm_render(b, fbuf, frames);
}

static float peak_of(int from, int to)
{
    float p = 0.0f;
    for (int i = from * 2; i < to * 2; i++) p = fmaxf(p, fabsf(fbuf[i]));
    return p;
}

static float rms_of(int from, int to)
{
    double s = 0.0;
    for (int i = from * 2; i < to * 2; i++) s += (double)fbuf[i] * fbuf[i];
    return to > from ? (float)sqrt(s / ((to - from) * 2)) : 0.0f;
}

static float jump_of(int from, int to)          /* 이웃 표본 사이의 차 가운데 가장 큰 것 */
{
    float j = 0.0f;
    for (int i = from + 1; i < to; i++)
        for (int c = 0; c < 2; c++) j = fmaxf(j, fabsf(fbuf[i * 2 + c] - fbuf[(i - 1) * 2 + c]));
    return j;
}

static void test_table(void)
{
    char why[200];
    T_EQ_INT(bgm_load(why, sizeof why), 0);
    if (why[0]) printf("  표: %s\n", why);
    T_CHECK(fabsf(bgm_freq(69) - 440.0f) < 0.01f);
    T_CHECK(fabsf(bgm_freq(81) - 880.0f) < 0.01f);
    T_CHECK(fabsf(bgm_freq(60) - 261.63f) < 0.01f);
    for (int t = 1; t < BGM_N; t++) {
        bgm_info_t in = bgm_info(t);
        int want = in.beats * in.spb * in.bars;
        T_CHECK(in.bars >= 2 && in.bars <= 16);
        T_CHECK(in.bpm >= 50 && in.bpm <= 200);
        for (int l = 0; l < BGM_LANES; l++) {
            const uint8_t *s;
            int n = bgm_lane(t, l, &s);
            if (n != want) printf("  %s: 갈래 %d가 %d칸(%d칸이어야)\n", in.name, l, n, want);
            T_EQ_INT(n, want);
        }
        const uint8_t *lead;
        int n = bgm_lane(t, 0, &lead), notes = 0;
        for (int i = 0; i < n; i++) notes += lead[i] >= 12;
        T_CHECK(notes >= 4);                                     /* 가락이 있다 */
    }
    /* 곡끼리: 가락 표가 같지 않고, 조나 박자가 다르거나 빠르기가 10 넘게 다르다 */
    for (int a = 1; a < BGM_N; a++)
        for (int b = a + 1; b < BGM_N; b++) {
            bgm_info_t x = bgm_info(a), y = bgm_info(b);
            const uint8_t *la, *lb;
            int na = bgm_lane(a, 0, &la), nb = bgm_lane(b, 0, &lb);
            int same_lead = na == nb && memcmp(la, lb, (size_t)na) == 0;
            int differ = x.key != y.key || x.beats != y.beats || x.spb != y.spb || abs(x.bpm - y.bpm) >= 10;
            if (same_lead || !differ) printf("  %s 와 %s 가 너무 닮음\n", x.name, y.name);
            T_CHECK(!same_lead);
            T_CHECK(differ);
        }
    /* 미니게임 곡, 입장 곡, 3D 싸움 곡은 조가 모두 다르다 */
    static const int games[] = { BGM_TITLE, BGM_ROCK, BGM_SWAT, BGM_FOOD, BGM_FLAP, BGM_WEB, BGM_BOAT, BGM_RUN, BGM_FIGHT };
    int ng = (int)(sizeof games / sizeof games[0]);
    for (int i = 0; i < ng; i++)
        for (int j = i + 1; j < ng; j++) T_CHECK(bgm_info(games[i]).key != bgm_info(games[j]).key);
    /* 1등 발표의 북 밑에 까는 곡은 타악이 없다 */
    const uint8_t *dr;
    int nd = bgm_lane(BGM_DRUMROLL, BGM_L_DRUM, &dr), hits = 0;
    for (int i = 0; i < nd; i++) hits += dr[i] != 0;
    T_EQ_INT(hits, 0);
}

static void test_play(void)
{
    static bgm_t b;
    /* 효과음 한 소리(시작의 삑, 0.38초)의 평균 크기와 꼭대기. 음악은 둘 다 그 절반 아래다 */
    static snd_mix_t m;
    static int16_t pcm[SND_RATE / 2 * 2];
    snd_mix_init(&m);
    snd_mix_start(&m, SND_GO, 0.0f, 1.0f);
    snd_mix_render(&m, pcm, SND_RATE * 38 / 100);
    double es = 0.0;
    for (int i = 0; i < SND_RATE * 38 / 100 * 2; i++) es += ((double)pcm[i] / 32767.0) * ((double)pcm[i] / 32767.0);
    float fx_rms = (float)sqrt(es / (SND_RATE * 38 / 100 * 2)) * 0.5f;
    float fx_peak = 0.0f;
    for (int i = 0; i < SND_RATE * 38 / 100 * 2; i++) fx_peak = fmaxf(fx_peak, fabsf((float)pcm[i] / 32767.0f));
    fx_peak *= 0.5f;
    for (int t = 1; t < BGM_N; t++) {
        bgm_info_t in = bgm_info(t);
        bgm_init(&b);
        bgm_set(&b, t, BGM_V_FULL, 2, 1.0f);
        render(&b, SEC(6));
        float pk = peak_of(0, SEC(6)), rm = rms_of(SEC(0.5), SEC(6));
        if (pk > fx_peak || rm < 0.004f || rm > fx_rms)
            printf("  %s: 꼭대기 %.3f, 평균 %.4f (효과음의 절반: 평균 %.4f, 꼭대기 %.3f)\n", in.name, pk, rm, fx_rms, fx_peak);
        T_CHECK(pk <= fx_peak);                                  /* 넘지 않고 효과음 꼭대기의 절반 아래 */
        T_CHECK(rm >= 0.004f);                                   /* 소리가 난다 */
        T_CHECK(rm <= fx_rms);                                   /* 효과음보다 작다 */
        /* 끝까지 연주하면 처음 칸으로 돌아온다: 곡 길이(표본)는 칸 길이의 정수배 */
        bgm_init(&b);
        bgm_set(&b, t, BGM_V_FULL, 0, 1.0f);
        double step = (double)SND_RATE * 60.0 / ((double)in.bpm * in.spb);
        int n = in.beats * in.spb * in.bars;
        long total = lrint(step * n);
        long done = 0;
        while (done < total - 2) {
            int k = total - 2 - done > SND_RATE ? SND_RATE : (int)(total - 2 - done);
            render(&b, k);
            done += k;
        }
        T_EQ_INT(b.step, n - 1);                                 /* 마지막 칸 */
        render(&b, 4);
        T_EQ_INT(b.step, 0);                                     /* 끊김 없이 처음으로 */
        T_CHECK(b.pos < 4.0 / step);
    }
}

static void test_switch(void)
{
    static bgm_t b;
    static const int pairs[][2] = { { BGM_ROCK, BGM_JUDGE }, { BGM_FIGHT, BGM_BOSS_WIN }, { BGM_TITLE, BGM_FOOD },
                                    { BGM_DRUMROLL, BGM_RANK }, { BGM_RUN, BGM_WARN } };
    for (size_t p = 0; p < sizeof pairs / sizeof pairs[0]; p++) {
        int a = pairs[p][0], c = pairs[p][1];
        /* 곡마다 홀로 낼 때의 가장 큰 이웃 차 */
        bgm_init(&b);
        bgm_set(&b, a, BGM_V_FULL, 0, 1.0f);
        render(&b, SEC(3));
        float ja = jump_of(SEC(0.3), SEC(3));
        bgm_init(&b);
        bgm_set(&b, c, BGM_V_FULL, 0, 1.0f);
        render(&b, SEC(3));
        float jc = jump_of(SEC(0.3), SEC(3));
        /* a를 내다가 c로: 바꾸는 0.5초 동안의 이웃 차 */
        bgm_init(&b);
        bgm_set(&b, a, BGM_V_FULL, 0, 1.0f);
        render(&b, SEC(1.37));
        bgm_set(&b, c, BGM_V_FULL, 0, 1.0f);
        render(&b, SEC(0.5));
        float js = jump_of(0, SEC(0.5));
        if (js > fmaxf(ja, jc) * 1.001f) printf("  %s -> %s: 바꿀 때 %.4f, 곡 안 %.4f, %.4f\n", bgm_info(a).name, bgm_info(c).name, js, ja, jc);
        T_CHECK(js <= fmaxf(ja, jc) * 1.001f);
        T_EQ_INT(b.track, c);                                    /* 0.5초 안에 바뀌었다 */
        T_CHECK(b.fade >= 0.999f);                               /* 0.27초면 다 키운다 */
        T_CHECK(peak_of(SEC(0.115), SEC(0.125)) < 0.01f);         /* 다 줄인 때가 있다 */
        /* 낮추기(효과음이 주인공): 처음으로 돌아가지 않고 음량만 */
        double pos = b.pos;
        bgm_set(&b, c, BGM_V_FULL, 0, 0.3f);
        render(&b, SEC(0.5));
        T_EQ_INT(b.track, c);
        T_CHECK(b.pos > pos || b.pos < 1.0);
        T_CHECK(fabsf(b.gain - 0.3f) < 0.001f);
        T_CHECK(jump_of(0, SEC(0.5)) <= jc * 1.001f);
    }
    /* 같은 곡에서 바꿔 연주하기(규칙 카드 -> 카운트다운 -> 진행)는 처음으로 돌아가지 않는다 */
    bgm_init(&b);
    bgm_set(&b, BGM_BOAT, BGM_V_SOFT, 0, 1.0f);
    render(&b, SEC(2));
    int st = b.step;
    bgm_set(&b, BGM_BOAT, BGM_V_PULSE, 0, 1.0f);
    render(&b, SEC(0.1));
    T_CHECK(b.step >= st);
    T_CHECK(b.fade >= 0.999f);
}

static void test_level(void)
{
    static bgm_t b;
    /* 더하는 겹은 높은 소리(한 옥타브 위의 가락, 16분 하이햇)다: 이웃 표본 차의 평균 크기(높은 쪽의 크기)가 커진다 */
    static const int tracks[] = { BGM_FIGHT, BGM_ROCK, BGM_FOOD, BGM_BOAT };
    for (size_t k = 0; k < sizeof tracks / sizeof tracks[0]; k++) {
        float hf[3];
        for (int lv = 0; lv < 3; lv++) {
            bgm_init(&b);
            bgm_set(&b, tracks[k], BGM_V_FULL, lv, 1.0f);
            T_CHECK(lv == 0 ? b.mix_to[BGM_MIX_OCT] == 0.0f && b.mix_to[BGM_MIX_HATS] == 0.0f : b.mix_to[BGM_MIX_OCT] == 1.0f && b.mix_to[BGM_MIX_HATS] == 1.0f);
            render(&b, SEC(4));
            double s = 0.0;
            for (int i = SEC(0.5); i < SEC(4); i++) { float d = fbuf[i * 2] - fbuf[i * 2 - 2]; s += (double)d * d; }
            hf[lv] = (float)sqrt(s / (SEC(4) - SEC(0.5)));
            T_CHECK(fabsf(b.tempo - (lv == 2 ? BGM_FAST : 1.0f)) < 0.001f);
        }
        if (!(hf[1] > hf[0] * 1.08f)) printf("  %s: 세기 0, 1의 높은 쪽 크기 %.5f, %.5f\n", bgm_info(tracks[k]).name, hf[0], hf[1]);
        T_CHECK(hf[1] > hf[0] * 1.08f);                           /* 한 겹 더 */
    }
    /* 바꿔 연주하기: 카운트다운에는 타악과 가락이 없고, 규칙 카드에는 타악이 없다 */
    bgm_init(&b);
    bgm_set(&b, BGM_ROCK, BGM_V_PULSE, 0, 1.0f);
    T_CHECK(b.mix_to[BGM_L_LEAD] == 0.0f && b.mix_to[BGM_L_DRUM] == 0.0f);
    bgm_set(&b, BGM_ROCK, BGM_V_SOFT, 2, 1.0f);
    T_CHECK(b.mix_to[BGM_L_DRUM] == 0.0f && b.mix_to[BGM_MIX_OCT] == 0.0f && b.tempo_to < 1.0f);
}

static void test_off(void)
{
    static int16_t pcm[2048 * 2];
    for (int i = 0; i < 2048 * 2; i++) pcm[i] = (int16_t)(i % 7);
    bgm_setup(0);
    bgm_play(BGM_ROCK, BGM_V_FULL, 0, 1.0f);
    uint64_t f0 = bgm_frames();
    bgm_add(pcm, 2048, 0);
    T_EQ_INT(bgm_frames(), f0);                                  /* 꺼져 있으면 만들지 않는다 */
    int same = 1;
    for (int i = 0; i < 2048 * 2; i++) same &= pcm[i] == (int16_t)(i % 7);
    T_CHECK(same);
    bgm_setup(1);
    bgm_add(pcm, 2048, 1);                                       /* 음소거 */
    T_EQ_INT(bgm_frames(), f0);
    setenv("SSP_MUSIC", "0", 1);
    bgm_setup(1);
    T_EQ_INT(bgm_enabled(), 0);
    unsetenv("SSP_MUSIC");
    bgm_setup(1);
    T_EQ_INT(bgm_enabled(), 1);
    bgm_add(pcm, 2048, 0);                                       /* 켜면 만든다 */
    T_EQ_INT(bgm_frames(), f0 + 2048);
    bgm_play(BGM_NONE, 0, 0, 1.0f);
}

static void test_pick(void)
{
    /* 모든 화면에 곡이 있다 */
    for (int sc = 0; sc < BGM_S_N; sc++)
        for (int r = 0; r < 4; r++)
            for (int o = 0; o < 3; o++) {
                bgm_scene_t s = { .screen = sc, .title = "돌 피하기", .result = r, .outcome = o, .since = 0.5, .fly_hp = 0.5f };
                bgm_cmd_t c = bgm_pick(&s);
                T_CHECK(c.track > BGM_NONE && c.track < BGM_N);
                T_CHECK(c.gain > 0.0f);
            }
    static const struct { const char *title; int track; } games[] = {
        { "돌 피하기", BGM_ROCK }, { "파리채 피하기", BGM_SWAT }, { "음식 골라 먹기", BGM_FOOD }, { "플래핑 플라이", BGM_FLAP },
        { "거미줄 탈출", BGM_WEB }, { "보트 탈출", BGM_BOAT }, { "초파리 추격", BGM_RUN } };
    for (size_t i = 0; i < sizeof games / sizeof games[0]; i++) {
        T_EQ_INT(bgm_stage_track(games[i].title), games[i].track);
        bgm_scene_t s = { .screen = BGM_S_PLAY, .title = games[i].title };
        T_EQ_INT(bgm_pick(&s).track, games[i].track);
        s.screen = BGM_S_CARD;
        T_EQ_INT(bgm_pick(&s).var, BGM_V_SOFT);
        s.screen = BGM_S_READY;
        T_EQ_INT(bgm_pick(&s).var, BGM_V_PULSE);
    }
    /* 연장전은 앞의 게임 곡을 세게. 보스전 1페이즈는 추격 곡 */
    bgm_scene_t s = { .screen = BGM_S_PLAY, .title = "보트 탈출" };
    bgm_pick(&s);
    s.title = "연장전";
    bgm_cmd_t c = bgm_pick(&s);
    T_EQ_INT(c.track, BGM_BOAT);
    T_EQ_INT(c.level, 2);
    s = (bgm_scene_t){ .screen = BGM_S_PLAY, .title = "보스전", .chase = 1 };
    T_EQ_INT(bgm_pick(&s).track, BGM_RUN);
    s = (bgm_scene_t){ .screen = BGM_S_PLAY, .title = "돌 피하기", .fever = 1 };
    T_EQ_INT(bgm_pick(&s).level, 1);
    s.last10 = 1;
    T_EQ_INT(bgm_pick(&s).level, 2);
    /* 판정: 점수를 세는 동안은 낮게, 이김과 짐은 다른 곡, 공개 직후에는 낮게 */
    s = (bgm_scene_t){ .screen = BGM_S_VERDICT, .result = 0 };
    c = bgm_pick(&s);
    T_EQ_INT(c.track, BGM_JUDGE);
    T_CHECK(c.gain < 0.7f);
    s.result = 1;
    s.since = 0.2;
    c = bgm_pick(&s);
    T_EQ_INT(c.track, BGM_WIN);
    T_CHECK(c.gain < 0.6f);
    s.since = 3.0;
    T_CHECK(bgm_pick(&s).gain == 1.0f);
    s.result = 2;
    T_EQ_INT(bgm_pick(&s).track, BGM_LOSE);
    /* 1등 발표: 북 동안은 타악 없는 곡을 낮게, 쾅 뒤 잠시 랭킹 곡을 낮게, 그다음 되돌린다 */
    s = (bgm_scene_t){ .screen = BGM_S_CHAMP, .since = -0.5 };
    c = bgm_pick(&s);
    T_EQ_INT(c.track, BGM_DRUMROLL);
    T_CHECK(c.gain < 1.0f);
    s.since = 0.3;
    c = bgm_pick(&s);
    T_EQ_INT(c.track, BGM_RANK);
    T_CHECK(c.gain < 0.5f);
    s.since = 2.0;
    T_CHECK(bgm_pick(&s).gain == 1.0f);
    /* 3D 싸움: 초파리 체력이 낮으면 한 겹 더, 격파 순간은 낮게 */
    s = (bgm_scene_t){ .screen = BGM_S_FIGHT, .fly_hp = 1.0f };
    T_EQ_INT(bgm_pick(&s).level, 0);
    s.fly_hp = 0.3f;
    T_EQ_INT(bgm_pick(&s).level, 1);
    s.fly_hp = 0.1f;
    T_EQ_INT(bgm_pick(&s).level, 2);
    s.outcome = 1;
    s.since = 0.5;
    c = bgm_pick(&s);
    T_EQ_INT(c.track, BGM_BOSS_WIN);
    T_CHECK(c.gain < 0.5f);
    s.outcome = 2;
    T_EQ_INT(bgm_pick(&s).track, BGM_BOSS_LOSE);
    /* 갈림길 둘, 등장 컷, 시상, 로비, 랭킹 */
    s = (bgm_scene_t){ .screen = BGM_S_GATE_GO };
    T_EQ_INT(bgm_pick(&s).track, BGM_GATE_GO);
    s.screen = BGM_S_GATE_FAIL;
    T_EQ_INT(bgm_pick(&s).track, BGM_GATE_FAIL);
    s.screen = BGM_S_WARN;
    T_EQ_INT(bgm_pick(&s).track, BGM_WARN);
    s.screen = BGM_S_AWARD;
    T_EQ_INT(bgm_pick(&s).track, BGM_AWARD);
    s.screen = BGM_S_LOBBY;
    T_EQ_INT(bgm_pick(&s).track, BGM_TITLE);
    s.screen = BGM_S_RANK;
    T_EQ_INT(bgm_pick(&s).track, BGM_RANK);
}

/* 게임 쪽 스레드가 곡을 바꾸는 동안 소리 스레드가 섞는다(스레드 검사 빌드에서 경합이 없어야 한다) */
static atomic_int stop_flag;
static void *chooser(void *arg)
{
    (void)arg;
    for (int i = 0; !atomic_load(&stop_flag); i++) bgm_play(1 + i % (BGM_N - 1), i % 3, i % 3, (float)(i % 10) / 10.0f);
    return NULL;
}

static void test_threads(void)
{
    static int16_t pcm[441 * 2];
    bgm_setup(1);
    pthread_t th;
    bgm_play(BGM_ROCK, BGM_V_FULL, 0, 1.0f);
    atomic_store(&stop_flag, 0);
    pthread_create(&th, NULL, chooser, NULL);
    uint64_t f0 = bgm_frames();
    for (int i = 0; i < 100; i++) {
        memset(pcm, 0, sizeof pcm);
        bgm_add(pcm, 441, 0);
    }
    atomic_store(&stop_flag, 1);
    pthread_join(th, NULL);
    T_EQ_INT(bgm_frames() - f0, 44100);
    bgm_play(BGM_NONE, 0, 0, 1.0f);
}

/* 받은 곡(ui/assets/bgm/): 다섯 곡을 읽고, 크기가 합성 곡과 같은 범위이며, 끝에서 되풀이 시작으로 넘어갈 때 튀지 않는다.
 * 세기를 올리면 조금 커지고, 파일을 쓰지 않으면 합성 곡으로 돌아간다 */
static void test_files(void)
{
    static const int tracks[] = { BGM_TITLE, BGM_FOOD, BGM_WEB, BGM_RUN, BGM_FIGHT };
    static bgm_t b;
    static float win[SND_RATE * 2 * 4];
    bgm_files_use(1);
    T_EQ_INT(bgm_files_load(), 5);
    for (size_t k = 0; k < sizeof tracks / sizeof tracks[0]; k++) {
        int t = tracks[k];
        T_CHECK(bgm_has_file(t));
        T_CHECK(bgm_file_title(t) != NULL);
        uint32_t rate = 0, n = 0, loop = 0;
        T_CHECK(bgm_file_loop(t, &rate, &n, &loop));
        T_CHECK(loop > rate * 5 && n > loop + rate * 20);              /* 앞부분 5초 넘게, 되풀이 20초 넘게 */
        bgm_init(&b);
        bgm_set(&b, t, BGM_V_FULL, 0, 1.0f);
        T_CHECK(b.file == 1);
        render(&b, SEC(6));
        float pk = peak_of(0, SEC(6)), rm = rms_of(SEC(0.5), SEC(6));
        if (pk > 0.125f || rm < 0.004f || rm > 0.0325f) printf("  %s: 꼭대기 %.3f, 평균 %.4f\n", bgm_file_title(t), pk, rm);
        T_CHECK(pk <= 0.125f && rm >= 0.004f && rm <= 0.0325f);
        /* 끝까지 틀어 되풀이 시작으로 넘어가는 앞뒤 0.1초의 이웃 차가 그 둘레(앞 1.9초, 뒤 0.9초)의 이웃 차보다 크지 않다 */
        long until = (long)((double)n / rate * SND_RATE);              /* 넘어가는 때(출력 표본) */
        long done = SEC(6);
        while (done < until - SEC(2)) {
            int c = until - SEC(2) - done > SND_RATE ? SND_RATE : (int)(until - SEC(2) - done);
            render(&b, c);
            done += c;
        }
        memset(win, 0, sizeof win);
        bgm_render(&b, win, SEC(3));
        float before = 0.0f, seam = 0.0f;
        for (int i = 1; i < SEC(3); i++) {
            float d = fmaxf(fabsf(win[i * 2] - win[i * 2 - 2]), fabsf(win[i * 2 + 1] - win[i * 2 - 1]));
            if (i < SEC(1.9) || i >= SEC(2.1)) before = fmaxf(before, d);
            else if (i < SEC(2.1)) seam = fmaxf(seam, d);
        }
        T_CHECK(b.fpos > loop && b.fpos < loop + rate * 2);             /* 되풀이 시작으로 넘어갔다 */
        if (seam > before * 1.05f) printf("  %s: 이음매 %.4f, 그 앞 %.4f\n", bgm_file_title(t), seam, before);
        T_CHECK(seam <= before * 1.05f);
        /* 세기: 조금 커진다. 규칙 카드는 작아진다 */
        bgm_set(&b, t, BGM_V_FULL, 2, 1.0f);
        T_CHECK(b.fvol_to > 1.0f && b.track == t);
        bgm_set(&b, t, BGM_V_SOFT, 0, 1.0f);
        T_CHECK(b.fvol_to < 1.0f && b.track == t);
    }
    bgm_files_use(0);
    T_CHECK(!bgm_has_file(BGM_FIGHT));
    bgm_init(&b);
    bgm_set(&b, BGM_FIGHT, BGM_V_FULL, 0, 1.0f);
    T_CHECK(b.file == 0);
    render(&b, SEC(1));
    T_CHECK(rms_of(SEC(0.3), SEC(1)) > 0.004f);                         /* 합성 곡이 난다 */
    bgm_files_use(1);
}

int main(void)
{
    printf("배경 음악\n");
    bgm_files_use(0);                                /* 아래 합성 곡의 검사는 받은 곡 없이 */
    test_table();
    test_play();
    test_switch();
    test_level();
    test_off();
    test_pick();
    test_threads();
    test_files();
    T_DONE();
}
