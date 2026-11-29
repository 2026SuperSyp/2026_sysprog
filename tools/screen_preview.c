/* 화면 미리보기: 화면 하나를 예시 상태로 띄운다. 아무 키나 누르면 끝난다.
 *   make screen SCREEN=lobby|result|ranking|spectate [CASE=1..3, result는 1..5] */
#include "screen.h"
#include "core/toplist.h"
#include "ui/ui_internal.h"

#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void fill_lobby(lobby_state_t *s, int c)
{
    static const char *names[] = { "HENRY", "YEONWOO", "GOEUN", "ABCDEFGHIJKLMNO" };
    s->n = c == 1 ? 1 : (c == 2 ? 3 : 4);
    for (int i = 0; i < s->n; i++) {
        snprintf(s->p[i].name, sizeof s->p[i].name, "%s", names[i]);
        s->p[i].ready = (i + c) % 2;
        s->p[i].ping_ms = 12 + i * 20;
        s->p[i].is_host = i == 0;
    }
    s->me = c == 3 ? -1 : 0;
}

/* 판정의 예시
 *   1: 혼자, 3점 차로 이김, 보너스 네 가지(역전승, 퍼펙트, 피버 x7, 3연승)
 *   2: 셋, 나는 크게 이김(퍼펙트 하나), 한 명은 짐, 한 명은 부활
 *   3: 셋을 관전(me = -1)
 *   4: 셋, 나는 짐(피버만)
 *   5: 둘, 나는 짐(보너스 없음) */
static void fill_result(round_result_t *r, int c)
{
    static const char *names[] = { "HENRY", "연우", "ABCDEFGHIJKLMNO" };
    static const float scores[5][3] = { { 73 }, { 100, 40, 75 }, { 100, 40, 75 }, { 52, 81, 90 }, { 30, 95 } };
    r->n = c == 1 ? 1 : (c == 5 ? 2 : 3);
    r->fly_score = 70;
    r->stage_name = "돌 피하기";
    r->dur = 3.0;
    for (int i = 0; i < r->n; i++) {
        snprintf(r->name[i], sizeof r->name[i], "%s", names[i]);
        r->score[i] = scores[c - 1][i];
        r->passed[i] = r->score[i] >= r->fly_score;
        r->lives[i] = r->passed[i] ? 3 : 2 - i % 2;
        r->streak[i] = r->passed[i];
        r->next[i] = r->lives[i] > 0 ? NEXT_ROUND : NEXT_SPECTATE;
    }
    r->me = c == 3 ? -1 : 0;
    if (c == 1) {
        r->streak[0] = 3;
        r->max_combo[0] = 7;
        r->bonus_comeback[0] = 10;
        r->bonus_perfect[0] = 10;
        r->bonus_fever[0] = 7;
        r->bonus_streak[0] = 10;
    } else if (c == 2 || c == 3) {
        r->bonus_perfect[0] = 10;
        r->revived[2] = 1;
        r->lives[2] = 1;
        r->max_combo[2] = 12;
        r->bonus_fever[2] = 12;
        r->streak[0] = 2;
        r->bonus_streak[0] = 5;
    } else if (c == 4) {
        r->max_combo[0] = 6;
        r->bonus_fever[0] = 6;
        r->streak[1] = 4;
        r->bonus_streak[1] = 15;
    }
}

/* 랭킹의 예시. 1: 혼자, 2: 셋(나는 2등), 3: 셋을 관전. 아래 띠에 예시 역대 순위를 같이 그린다 */
static void fill_ranking(ranking_t *r, top_msg_t *top, int c)
{
    static const char *names[] = { "HENRY", "연우", "ABCDEFGHIJKLMNO" };
    r->n = c == 1 ? 1 : 3;
    for (int i = 0; i < r->n; i++) {
        snprintf(r->name[i], sizeof r->name[i], "%s", names[i]);
        r->total[i] = 412 - i * 57;
        snprintf(r->best_stage[i], sizeof r->best_stage[i], "%s", i % 2 ? "돌 피하기" : "거미줄 미로");
    }
    r->me = c == 3 ? -1 : (c == 1 ? 0 : 1);
    top->n = PROTO_TOP_N;
    for (int i = 0; i < PROTO_TOP_N; i++) {
        snprintf(top->name[i], sizeof top->name[i], "%s", i < 3 ? names[i] : "PLAYER");
        top->score[i] = 530 - i * 31;
        top->fresh[i] = i == 1;
    }
}

int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    const char *name = "";
    int c = 1;
    for (int i = 1; i < argc; i++) {
        if (strncmp(argv[i], "--screen=", 9) == 0) name = argv[i] + 9;
        else if (strncmp(argv[i], "--case=", 7) == 0) c = atoi(argv[i] + 7);
    }
    int which = strcmp(name, "lobby") == 0 ? 0 : strcmp(name, "result") == 0 ? 1 :
                strcmp(name, "ranking") == 0 ? 2 : strcmp(name, "spectate") == 0 ? 3 : -1;
    if (which < 0) {
        printf("SCREEN=lobby|result|ranking|spectate 중 하나를 주세요\n");
        return 2;
    }
    if (c < 1 || c > (which == 1 ? 5 : 3)) c = 1;

    lobby_state_t lobby = {0};
    round_result_t result = {0};
    ranking_t ranking = {0};
    spectate_state_t spec = {0};
    top_msg_t top = {0};
    fill_lobby(&lobby, c);
    fill_result(&result, c);
    fill_ranking(&ranking, &top, c);
    snprintf(spec.watching, sizeof spec.watching, "%s", c == 3 ? "ABCDEFGHIJKLMNO" : "YEONWOO");

    if (term_enter() != 0) {
        printf("터미널에서 실행해 주세요\n");
        return 2;
    }
    canvas_t *full = canvas_new(SCREEN_W, SCREEN_H);
    present_state_t *ps = present_new();
    char *out = malloc(1 << 20);
    int shown_small = 0;

    for (int tick = 0;; tick++) {
        double t = tick * 0.05;
        lobby.t = spec.t = t;
        result.t = (tick % 80) * 0.05;               /* 판정(3초)과 랭킹은 움직임을 되풀이해 보여 준다 */
        ranking.t = (tick % 140) * 0.05;
        ui_clear(full, C_BG);
        switch (which) {
        case 0: screen_lobby(full, &lobby); break;
        case 1: screen_result(full, &result); break;
        case 2:
            default_screen_drew();
            screen_ranking(full, &ranking);
            if (default_screen_drew()) toplist_draw(full, &top, TOPLIST_RANK_Y0, TOPLIST_RANK_Y1, 1);
            break;
        case 3: screen_result(full, &result); screen_spectate(full, &spec); break;
        }
        int cols = 0, rows = 0;
        term_size(&cols, &rows);
        size_t n = present_encode(ps, full, cols, rows, out, 1 << 20);
        if (n > 0) {
            ssize_t w = write(STDOUT_FILENO, out, n);
            (void)w;
            shown_small = 0;
        } else if ((cols < SCREEN_W || rows < SCREEN_H / 2) && !shown_small) {
            char msg[200];
            int m = snprintf(msg, sizeof msg, "\033[0m\033[2J\033[H지금 %d칸 %d줄입니다. 240칸 67줄 이상이 필요합니다.\r\n", cols, rows);
            ssize_t w = write(STDOUT_FILENO, msg, (size_t)m);
            (void)w;
            shown_small = 1;
        }
        struct pollfd pf = { STDIN_FILENO, POLLIN, 0 };
        if (poll(&pf, 1, 50) > 0) {
            char ch;
            if (read(STDIN_FILENO, &ch, 1) == 1 && ch != 0x1B) break;
        }
    }
    term_leave();
    canvas_free(full);
    present_free(ps);
    free(out);
    return 0;
}
