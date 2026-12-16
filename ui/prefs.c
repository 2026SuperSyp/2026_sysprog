/* 설정 화면. 줄과 값, 둘 곳은 prefs.h.
 *
 * 마우스 감도는 지금까지의 기본(마우스가 2400만큼 움직이면 한 바퀴)을 가운데 단계(5)에 두고 한 단계마다 1.25배씩
 * 달라진다. 배로 늘리는 까닭은 사람이 느끼는 빠르기가 차이보다 비율을 따라서다: 같은 0.25를 더해도 느린 쪽에서는
 * 크게, 빠른 쪽에서는 작게 느낀다. 양 끝(1은 0.41배, 9는 2.44배)은 6배쯤 벌어진다 */
#include "ui/prefs.h"
#include "ui/ui_internal.h"

#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define MOUSE_STEP 1.25              /* 마우스 감도 한 단계의 배율 */
#define GAIN_STEP  0.5               /* 고개 감도 한 칸(pods_setup_set_gain이 이 단위로 맞춘다) */
#define FILE_CAP   4096              /* 읽는 파일의 크기 한도. 우리가 적는 것은 100바이트가 안 된다 */

/* 줄마다의 설명. 글자 칸 화면에서 이름 앞의 들여쓰기(10픽셀)를 빼고 들어가게 222픽셀 이하로 쓴다 */
static const char *const about[PREFS_ROWS] = {
    [PREFS_NAME]     = "로비와 랭킹에 나오는 내 이름이에요",
    [PREFS_MOUSE]    = "높을수록 보스전 시선이 빨리 돌아요",
    [PREFS_HEADKEYS] = "미니게임에서 고개로 W A S D를 눌러요",
    [PREFS_HEADGAIN] = "높을수록 보스전에서 고개를 덜 돌려요",
};
#define ABOUT_EDIT "새 이름을 치고 ENTER, ESC는 그만두기"

double prefs_mouse_scale(int level)
{
    if (level < PREFS_MOUSE_MIN) level = PREFS_MOUSE_MIN;
    if (level > PREFS_MOUSE_MAX) level = PREFS_MOUSE_MAX;
    return pow(MOUSE_STEP, level - PREFS_MOUSE_DEFAULT);
}

/* ---- 파일 -------------------------------------------------------------------------------- */
/* 한 줄 "키 값"을 읽는다. 값 뒤에 다른 것이 붙었거나 범위 밖이면 그 줄은 없는 것으로 친다 */
static void load_line(prefs_t *p, const char *line)
{
    char k[32], v[32], extra[2];
    if (sscanf(line, "%31s %31s %1s", k, v, extra) != 2) return;
    if (strcmp(k, "mouse_speed") == 0) {
        char *end;
        errno = 0;
        long n = strtol(v, &end, 10);
        if (errno == 0 && *end == '\0' && n >= PREFS_MOUSE_MIN && n <= PREFS_MOUSE_MAX) p->mouse = (int)n;
    } else if (strcmp(k, "head_keys") == 0) {
        if (strcmp(v, "on") == 0) p->head_keys = 1;
        else if (strcmp(v, "off") == 0) p->head_keys = 0;
    }
}

/* 링크는 따라가지 않는다(O_NOFOLLOW). 누가 이 자리를 다른 파일로 가는 링크로 바꿔 놓았으면 읽지 않고 기본값을 쓴다 */
static void load(prefs_t *p)
{
    char buf[FILE_CAP];
    size_t len = 0;
    if (!p->hooks.path) return;
    int fd = open(p->hooks.path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0) return;
    while (len < sizeof buf - 1) {
        ssize_t n = read(fd, buf + len, sizeof buf - 1 - len);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        len += (size_t)n;
    }
    close(fd);
    buf[len] = '\0';
    if (len == sizeof buf - 1) {                                 /* 한도에서 잘렸다: 반쯤 읽은 끝 줄은 버린다 */
        char *last = strrchr(buf, '\n');
        if (last) last[1] = '\0';
    }
    for (char *line = buf, *next; line; line = next) {
        next = strchr(line, '\n');
        if (next) *next++ = '\0';
        load_line(p, line);
    }
}

static int write_all(int fd, const char *s, size_t n)
{
    while (n > 0) {
        ssize_t k = write(fd, s, n);
        if (k < 0 && errno == EINTR) continue;
        if (k <= 0) return -1;
        s += k;
        n -= (size_t)k;
    }
    return 0;
}

/* 옆의 임시 파일에 다 쓰고 rename으로 바꿔 끼운다. 쓰다가 꺼져도 반쯤 쓴 설정 파일이 남지 않고, 그 자리가 링크였으면
 * 링크만 보통 파일로 바뀐다(가리키던 파일에는 쓰지 않는다). 임시 파일은 O_EXCL|O_NOFOLLOW로 만들어서 남이 미리 놓아 둔
 * 링크를 따라 쓰지 않는다. 이름에 pid를 넣어 두 게임이 같이 떠 있어도 부딪치지 않는다. 못 적으면 조용히 넘어간다
 * (값은 이번 판에는 그대로 쓴다) */
static void save(const prefs_t *p)
{
    char tmp[600], text[256];
    if (!p->hooks.path) return;
    if (snprintf(tmp, sizeof tmp, "%s.%d.tmp", p->hooks.path, (int)getpid()) >= (int)sizeof tmp) return;
    int n = snprintf(text, sizeof text, "# 슈퍼 시프 파티 설정. 게임의 설정 화면(입장 화면의 4)이 고쳐 쓴다\n"
                                        "mouse_speed %d\nhead_keys %s\n", p->mouse, p->head_keys ? "on" : "off");
    const int how = O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC;
    int fd = open(tmp, how, 0644);
    if (fd < 0 && errno == EEXIST && unlink(tmp) == 0) fd = open(tmp, how, 0644);     /* 같은 pid로 떴던 옛 게임이 남긴 것 */
    if (fd < 0) return;
    int ok = write_all(fd, text, (size_t)n) == 0;
    ok = close(fd) == 0 && ok;
    if (!ok || rename(tmp, p->hooks.path) != 0) unlink(tmp);
}

/* ---- 밖에서 부르는 것 ---------------------------------------------------------------------- */
void prefs_init(prefs_t *p, const prefs_hooks_t *hooks)
{
    memset(p, 0, sizeof *p);
    if (hooks) p->hooks = *hooks;
    p->mouse = PREFS_MOUSE_DEFAULT;
    p->head_keys = 1;
    p->sel = PREFS_NAME;
    load(p);
}

void prefs_show(prefs_t *p)
{
    p->sel = PREFS_NAME;
    if (p->hooks.room && p->hooks.room->editing) room_name_cancel(p->hooks.room);
}

int prefs_key(prefs_t *p, int code, int64_t now_ms)
{
    room_t *r = p->hooks.room;
    if (r && r->editing) {                                       /* 이름을 고치는 중: ESC 말고는 방 화면의 이름 고치기가 받는다 */
        if (code == 0x1b) room_name_cancel(r);
        else room_key(r, code, now_ms);
        return 0;
    }
    if (code == 'q' || code == 'Q' || code == 0x1b) return 1;
    int up = code == IN_K_UP || code == 'w' || code == 'W', down = code == IN_K_DOWN || code == 's' || code == 'S';
    int left = code == IN_K_LEFT || code == 'a' || code == 'A', right = code == IN_K_RIGHT || code == 'd' || code == 'D';
    int enter = code == '\r' || code == '\n' || code == ' ';
    if (up || down) {
        p->sel = (p->sel + (up ? PREFS_ROWS - 1 : 1)) % PREFS_ROWS;
        return 0;
    }
    switch (p->sel) {
    case PREFS_NAME:
        if (enter && r) room_name_edit(r);
        break;
    case PREFS_MOUSE:
        if (!left && !right) break;
        p->mouse += right ? 1 : -1;
        if (p->mouse < PREFS_MOUSE_MIN) p->mouse = PREFS_MOUSE_MIN;
        if (p->mouse > PREFS_MOUSE_MAX) p->mouse = PREFS_MOUSE_MAX;
        save(p);
        break;
    case PREFS_HEADKEYS:                                         /* 끔이 왼쪽, 켬이 오른쪽에 있다 */
        if (!left && !right && !enter) break;
        p->head_keys = enter ? !p->head_keys : right;
        save(p);
        break;
    case PREFS_HEADGAIN:
        if ((left || right) && p->hooks.pods) pods_setup_set_gain(p->hooks.pods, p->hooks.pods->gain + (right ? GAIN_STEP : -GAIN_STEP));
        break;
    }
    return 0;
}

/* ---- 화면에 보일 것 ------------------------------------------------------------------------ */
void prefs_view(const prefs_t *p, prefs_view_t *v)
{
    const room_t *r = p->hooks.room;
    memset(v, 0, sizeof *v);
    v->sel = p->sel;
    v->mouse = p->mouse;
    v->head_keys = p->head_keys;
    v->gain = p->hooks.pods ? p->hooks.pods->gain : PODS_GAIN_DEFAULT;
    v->gain_steps = (int)lround((PODS_GAIN_MAX - PODS_GAIN_MIN) / GAIN_STEP) + 1;
    v->gain_step = (int)lround((v->gain - PODS_GAIN_MIN) / GAIN_STEP) + 1;
    for (int i = 0; i < PREFS_ROWS; i++) snprintf(v->about[i], sizeof v->about[i], "%s", about[i]);
    if (!r) return;
    memcpy(v->name, r->name, sizeof v->name);
    v->editing = r->editing;
    memcpy(v->edit, r->edit, sizeof v->edit);
    /* 고치는 중에는 설명 자리에 쓰는 법을, 정하지 못했으면 그 까닭(방 화면의 알림)을 쓴다 */
    if (r->editing) {
        v->about_warn = r->note[0] != '\0';
        snprintf(v->about[PREFS_NAME], sizeof v->about[PREFS_NAME], "%s", v->about_warn ? r->note : ABOUT_EDIT);
    }
}
