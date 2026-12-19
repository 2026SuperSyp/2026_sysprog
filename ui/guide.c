/* 준비 안내의 문구 고르기(ui/guide.h). 그리는 것은 부르는 화면이 한다 */
#include "ui/guide.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define AUTO_SHOW_SECS 20            /* 저절로 시작까지 이만큼 남았을 때부터 남은 초를 적는다 */

static guide_t make(int tone, const char *key, const char *say)
{
    guide_t g;
    memset(&g, 0, sizeof g);
    g.tone = tone;
    g.key = key;
    snprintf(g.say, sizeof g.say, "%s", say);
    return g;
}

guide_t guide_card(int playing, int ready, int n_done, int n_play, int auto_secs)
{
    guide_t g;
    int all = n_play > 0 && n_done >= n_play;
    if (!playing) {
        g = make(GUIDE_WAIT, NULL, "");
        snprintf(g.say, sizeof g.say, "이번 판은 구경해요 (준비 %d/%d)", n_done, n_play);
    } else if (!ready) {
        g = make(GUIDE_PRESS, "SPACE", "를 눌러 준비해요!");
    } else if (all) {
        g = make(GUIDE_DONE, NULL, "모두 준비! 곧 시작해요");
    } else {
        g = make(GUIDE_DONE, NULL, "");
        snprintf(g.say, sizeof g.say, "준비 완료! 다른 사람을 기다려요 %d/%d", n_done, n_play);
    }
    if (auto_secs > 0 && auto_secs <= AUTO_SHOW_SECS && !all)
        snprintf(g.sub, sizeof g.sub, "%d초 뒤 자동으로 시작해요", auto_secs);
    return g;
}

guide_t guide_lobby(int seated, int ready, int host, int n_ready, int n_seats)
{
    guide_t g;
    if (!seated || n_seats <= 0) return make(GUIDE_NONE, NULL, "");
    int all = n_ready >= n_seats;
    if (!ready) {
        g = make(GUIDE_PRESS, "SPACE", "를 눌러 준비해요!");
        if (n_seats == 1 && host) snprintf(g.sub, sizeof g.sub, "준비하고 R을 누르면 혼자서도 시작해요");
    } else if (host && all) {
        g = make(GUIDE_PRESS, "R", "을 누르면 시작해요!");
        if (n_seats == 1) snprintf(g.sub, sizeof g.sub, "혼자서도 시작할 수 있어요");
    } else if (all) {
        g = make(GUIDE_WAIT, NULL, "방장이 시작하기를 기다려요");
    } else {
        g = make(GUIDE_WAIT, NULL, "");
        snprintf(g.say, sizeof g.say, "다른 사람의 준비를 기다려요 %d/%d", n_ready, n_seats);
    }
    return g;
}

void guide_text(const guide_t *g, char *out, int cap)
{
    if (!out || cap <= 0) return;
    snprintf(out, (size_t)cap, "%s%s", g && g->key ? g->key : "", g ? g->say : "");
}

float guide_pulse(double t)
{
    const double period = 1.6;
    double k = 0.5 - 0.5 * cos(2.0 * 3.14159265358979 * fmod(t < 0.0 ? 0.0 : t, period) / period);
    return (float)floor(k * 4.0 + 0.5) / 4.0f;
}
