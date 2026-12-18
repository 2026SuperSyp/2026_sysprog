/* 효과음을 차례로 들어 본다(make sound-test).
 *   build/dev/sound_test            무엇으로 소리를 내는지 한 줄로 알리고, 소리마다 이름을 찍으며 낸다.
 *                                   마지막에 초파리 날갯소리를 왼쪽에서 오른쪽으로 옮긴다
 *   build/dev/sound_test 이름...    그 소리만(예: build/dev/sound_test 우승 북)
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

static int kind_ms(int k)                    /* 소리의 길이: 가장 늦게 끝나는 음 */
{
    const snd_note_t *ns;
    int n = snd_kind_notes(k, &ns), end = 0;
    for (int i = 0; i < n; i++) if (ns[i].at_ms + ns[i].dur_ms > end) end = ns[i].at_ms + ns[i].dur_ms;
    return end;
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
    for (int k = 0; k < SND_N; k++) {
        int pick = argc < 2;
        for (int a = 1; a < argc; a++) if (strstr(snd_kind_name(k), argv[a])) pick = 1;
        if (!pick) continue;
        printf("%2d. %s\n", k + 1, snd_kind_name(k));
        snd_play(k, 0.0f, 1.0f);
        nap_ms(kind_ms(k) + 400);
    }
    if (argc < 2 || strstr("날갯소리", argv[1])) {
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
