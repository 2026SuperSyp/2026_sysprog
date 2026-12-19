/* 효과음을 차례로 들어 본다(make sound-test).
 *   build/dev/sound_test            무엇으로 소리를 내는지 한 줄로 알리고, 묶음(공통, 게임별, 조작, 보스전)마다 소리의 이름을
 *                                   찍으며 낸다. 소리마다 세 번 이어 내어 변형(번갈아 고르는 모양, 높이의 흔들림)이 들리게 하고,
 *                                   연속 득점처럼 음계를 오르는 소리는 한 단계씩 올려 낸다.
 *                                   마지막에 초파리 날갯소리를 왼쪽에서 오른쪽으로 옮긴다
 *   build/dev/sound_test 이름...    이름의 일부가 맞는 소리만(예: build/dev/sound_test 음식 우승 북), 묶음 이름이면 그 묶음 전부
 *   build/dev/sound_test bgm        배경 음악(ui/bgm.h)을 곡마다 이름, 박자, 빠르기, 조, 쓰는 화면을 찍으며 8초씩 낸다
 *   build/dev/sound_test bgm 보트   이름(또는 쓰는 화면)의 일부가 맞는 곡만 20초(뒤 8초는 세기 2: 한 겹 더, 빠르게)
 *   build/dev/sound_test wav 파일.wav 보트 [초]   소리 장치 없이 그 곡을 WAV로 적는다(기본 30초, 20초가 넘으면 마지막
 *                                   10초는 세기 2). 만드는 데 든 CPU 시간도 찍는다
 *   build/dev/sound_test voice      목소리 조각(ui/assets/voice/)을 말마다 이름과 길이를 찍으며 차례로 낸다
 * 끝에 내보낸 양(PulseAudio면 서버가 달라고 한 바이트와 보낸 바이트, 바닥남 수)을 찍는다. 자세한 것은 build/logs/sound.log */
#include "ui/snd.h"
#include "ui/bgm.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static void nap_ms(int ms)
{
    struct timespec ts = { ms / 1000, (long)(ms % 1000) * 1000000L };
    while (nanosleep(&ts, &ts) != 0) {}
}

static const char *const GROUP[SND_G_N] = { "공통", "게임별", "조작", "보스전" };

/* 게임에서 이어 낼 때 음계를 오르는 소리(ui/snd_cue.c): 세 번을 한 단계씩 올려 낸다 */
static int climbs(int k)
{
    return k == SND_GAIN || k == SND_FOOD_YUM || k == SND_FLAP_PASS || k == SND_WEB_CLIMB || k == SND_BONUS || k == SND_RANK_ROW ||
           k == SND_TALLY;
}

static void report(void)
{
    snd_stats_t s = snd_stats();
    if (s.backend == SND_OUT_PULSE)
        printf("서버가 달라고 한 %llu바이트, 보낸 %llu바이트 (REQUEST %u번, 바닥남 %u번, 서버의 버퍼 %.0fms)\n",
               (unsigned long long)s.asked, (unsigned long long)s.sent, s.requests, s.underflows, s.tlength * 1000.0 / (SND_RATE * 4));
    else
        printf("보낸 %llu바이트\n", (unsigned long long)s.sent);
}

/* 배경 음악(ui/bgm.h): 곡마다 이름, 빠르기, 박자, 조, 쓰는 화면을 찍고 8초씩 낸다. 이름 일부를 주면 그 곡만 길게
 * (12초는 그대로, 이어서 8초는 세기 2: 한 겹 더하고 빠르게) */
static int play_bgm(int n, char **names)
{
    bgm_setup(1);
    if (!bgm_enabled()) { printf("SSP_MUSIC=0 이라 음악이 꺼져 있습니다\n"); snd_shutdown(); return 1; }
    int any = 0;
    for (int t = 1; t < BGM_N; t++) {
        bgm_info_t in = bgm_info(t);
        int pick = n == 0;
        const char *ft = bgm_file_title(t);
        for (int a = 0; a < n; a++)
            if (strstr(in.name, names[a]) || strstr(in.where, names[a]) || (ft && strstr(ft, names[a]))) pick = 1;
        if (!pick) continue;
        any = 1;
        char meter[16];
        if (in.spb == 3) snprintf(meter, sizeof meter, "%d/8", in.beats * 3);   /* 한 박을 셋으로: 6/8, 12/8(셔플) */
        else snprintf(meter, sizeof meter, "%d/4", in.beats);
        if (ft) printf("%2d. 받은 곡 %s  [%s]\n", t, ft, in.where);
        else printf("%2d. %s  [%s]  %s박자, 한 박 %d BPM, %s, %d마디\n    %s\n", t, in.name, in.where, meter, in.bpm,
                    bgm_key_name(in.key), in.bars, in.mood);
        bgm_play(t, BGM_V_FULL, 0, 1.0f);
        if (n == 0) { nap_ms(8000); continue; }
        nap_ms(12000);
        printf("    세기 2: 한 겹 더하고 %.0f%% 빠르게\n", (BGM_FAST - 1.0f) * 100.0f);
        bgm_play(t, BGM_V_FULL, 2, 1.0f);
        nap_ms(8000);
    }
    if (!any) printf("그런 곡이 없습니다. 이름 없이 build/dev/sound_test bgm 으로 목록을 들어 보세요\n");
    bgm_play(BGM_NONE, BGM_V_FULL, 0, 1.0f);
    nap_ms(400);
    report();
    snd_shutdown();
    return any ? 0 : 1;
}

/* 배경 음악 한 곡을 소리 장치 없이 WAV 파일(16비트 스테레오 44100)로 적는다. 앞은 세기 0, 20초가 넘으면 마지막 10초는
 * 세기 2(마지막 10초와 같이 한 겹 더하고 빠르게). 곡을 만드는 데 든 CPU 시간과 곡 길이의 비도 찍는다 */
static void put32(FILE *f, uint32_t v) { for (int i = 0; i < 4; i++) fputc((int)((v >> (8 * i)) & 255), f); }
static void put16(FILE *f, uint16_t v) { fputc(v & 255, f); fputc(v >> 8, f); }

static int write_wav(const char *path, const char *name, double sec)
{
    int track = 0;
    bgm_setup(1);                                    /* 받은 곡(ui/assets/bgm/)을 읽는다 */
    for (int t = 1; t < BGM_N && !track; t++) {
        bgm_info_t in = bgm_info(t);
        const char *ft = bgm_file_title(t);
        if (strstr(in.name, name) || strstr(in.where, name) || (ft && strstr(ft, name))) track = t;
    }
    if (!track) { printf("그런 곡이 없습니다: %s\n", name); return 1; }
    FILE *f = fopen(path, "wb");
    if (!f) { printf("열 수 없습니다: %s\n", path); return 1; }
    long frames = (long)(sec * SND_RATE), hot = sec > 20.0 ? (long)((sec - 10.0) * SND_RATE) : frames;
    fputs("RIFF", f); put32(f, (uint32_t)(36 + frames * 4)); fputs("WAVEfmt ", f);
    put32(f, 16); put16(f, 1); put16(f, 2); put32(f, SND_RATE); put32(f, SND_RATE * 4); put16(f, 4); put16(f, 16);
    fputs("data", f); put32(f, (uint32_t)(frames * 4));
    static bgm_t b;
    static float buf[1024 * 2];
    bgm_init(&b);
    bgm_set(&b, track, BGM_V_FULL, 0, 1.0f);
    struct timespec t0, t1;
    clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t0);
    for (long done = 0; done < frames;) {
        if (done == hot) bgm_set(&b, track, BGM_V_FULL, 2, 1.0f);
        int k = frames - done > 1024 ? 1024 : (int)(frames - done);
        if (done < hot && done + k > hot) k = (int)(hot - done);
        memset(buf, 0, sizeof(float) * (size_t)k * 2);
        bgm_render(&b, buf, k);
        for (int i = 0; i < k * 2; i++) {
            float v = buf[i] * 32767.0f;
            put16(f, (uint16_t)(int16_t)(v > 32767.0f ? 32767 : v < -32768.0f ? -32768 : (int)v));
        }
        done += k;
    }
    clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t1);
    fclose(f);
    double cpu = (double)(t1.tv_sec - t0.tv_sec) + (double)(t1.tv_nsec - t0.tv_nsec) / 1e9;
    const char *ft = bgm_file_title(track);
    printf("%s: %s %.0f초 (CPU %.3f초, 곡 길이의 %.2f%%)\n", path, ft ? ft : bgm_info(track).name, sec, cpu, cpu / sec * 100.0);
    return 0;
}

int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc >= 4 && strcmp(argv[1], "wav") == 0) return write_wav(argv[2], argv[3], argc >= 5 ? atof(argv[4]) : 30.0);
    snd_init(1);
    const char *out = snd_output(3000);
    printf("소리를 내는 곳: %s\n", out);
    if (!snd_on()) {
        printf("소리를 낼 수 없습니다. 까닭은 build/logs/sound.log 에 있습니다%s\n",
               strcmp(out, "꺼짐") == 0 ? " (SSP_SOUND=0 이면 꺼집니다)" : "");
        snd_shutdown();
        return 1;
    }
    nap_ms(300);
    if (argc >= 2 && strcmp(argv[1], "bgm") == 0) return play_bgm(argc - 2, argv + 2);
    int voice = 0;
    for (int a = 1; a < argc; a++) voice |= strcmp(argv[a], "voice") == 0;
    for (int v = 0; voice && v < SND_V_N; v++) {
        int ms = snd_voice_ms(v);
        if (!ms) { printf("%3d. %s \"%s\": 조각 없음 (build/logs/sound.log)\n", v + 1, snd_voice_file(v), snd_voice_text(v)); continue; }
        printf("%3d. %s \"%s\" (%dms)\n", v + 1, snd_voice_file(v), snd_voice_text(v), ms);
        snd_say(v, 0.0f, 1.0f, 1.0f, 0);
        nap_ms(ms + 400);
    }
    int no = 0;
    for (int g = 0; g < SND_G_N && !voice; g++) {
        int head = 0;
        for (int k = 0; k < SND_N; k++) {
            if (snd_kind_group(k) != g) continue;
            int pick = argc < 2;
            for (int a = 1; a < argc; a++) if (strstr(snd_kind_name(k), argv[a]) || strcmp(GROUP[g], argv[a]) == 0) pick = 1;
            if (!pick) continue;
            if (!head) { printf("---- %s ----\n", GROUP[g]); head = 1; }
            printf("%3d. %s (%dms)\n", ++no, snd_kind_name(k), snd_kind_ms(k));
            int gap = snd_kind_ms(k) < 300 ? 180 : 0;    /* 짧은 소리는 붙여서, 긴 소리는 끝난 뒤에 다시 */
            for (int r = 0; r < 3; r++) {
                snd_play_ex(k, 0.0f, 1.0f, climbs(k) ? r * 2 : 0, climbs(k) ? r : 0);
                nap_ms(gap ? gap : snd_kind_ms(k) + 150);
            }
            nap_ms(snd_kind_ms(k) + 300);
        }
    }
    if (!voice && (argc < 2 || strstr("날갯소리", argv[1]))) {
        printf("초파리 날갯소리: 왼쪽에서 오른쪽으로 (4초)\n");
        for (int i = 0; i <= 200; i++) {
            float pan = -1.0f + 2.0f * (float)i / 200.0f;
            snd_buzz(pan, 0.9f, 1.0f);
            char bar[32];
            int at = (int)((pan + 1.0f) * 10.0f + 0.5f);
            for (int j = 0; j <= 20; j++) bar[j] = j == at ? '*' : '-';
            bar[21] = '\0';
            printf("\r  왼쪽 [%s] 오른쪽", bar);
            nap_ms(20);
        }
        printf("\n");
        nap_ms(400);                                 /* 부르지 않으면 잦아든다 */
    }
    report();
    snd_shutdown();
    return 0;
}
