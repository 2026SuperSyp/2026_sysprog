/* 효과음을 차례로 들어 본다(make sound-test).
 *   build/dev/sound_test            무엇으로 소리를 내는지 한 줄로 알리고, 묶음(공통, 게임별, 조작, 보스전)마다 소리의 이름을
 *                                   찍으며 낸다. 소리마다 세 번 이어 내어 변형(번갈아 고르는 모양, 높이의 흔들림)이 들리게 하고,
 *                                   연속 득점처럼 음계를 오르는 소리는 한 단계씩 올려 낸다.
 *                                   마지막에 초파리 날갯소리를 왼쪽에서 오른쪽으로 옮긴다
 *   build/dev/sound_test 이름...    이름의 일부가 맞는 소리만(예: build/dev/sound_test 음식 우승 북), 묶음 이름이면 그 묶음 전부
 *   build/dev/sound_test voice      목소리 조각(ui/assets/voice/)을 말마다 이름과 길이를 찍으며 차례로 낸다
 * 끝에 내보낸 양(PulseAudio면 서버가 달라고 한 바이트와 보낸 바이트, 바닥남 수)을 찍는다. 자세한 것은 build/logs/sound.log */
#include "ui/snd.h"

#include <stdio.h>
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

int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IONBF, 0);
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
    snd_stats_t s = snd_stats();
    if (s.backend == SND_OUT_PULSE)
        printf("서버가 달라고 한 %llu바이트, 보낸 %llu바이트 (REQUEST %u번, 바닥남 %u번, 서버의 버퍼 %.0fms)\n",
               (unsigned long long)s.asked, (unsigned long long)s.sent, s.requests, s.underflows, s.tlength * 1000.0 / (SND_RATE * 4));
    else
        printf("보낸 %llu바이트\n", (unsigned long long)s.sent);
    snd_shutdown();
    return 0;
}
