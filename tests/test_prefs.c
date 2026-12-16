/* 설정 화면(ui/prefs.c)
 *   배율      마우스 감도 단계가 맞는 배율이 되는가(5가 지금의 기본, 한 단계에 1.25배, 범위 밖은 끝으로)
 *   파일      없으면 기본값, 적은 것을 읽는가, 바꿀 때마다 바로 적는가(임시 파일이 남지 않는가),
 *             깨진 파일(모르는 키, 범위 밖, 숫자가 아님, 바이너리)과 링크로 바꿔 놓은 파일을 거르는가
 *   키        줄 고르기, 값 바꾸기(한도에서 멈추기), 켬과 끔, Q와 ESC는 닫기
 *   이름      방 화면의 이름 고치기를 그대로 쓰는가(한글은 UTF-8의 바이트가 하나씩 온다. 고치는 중에는 Q도 글자,
 *             ESC는 그만두기, 빈 이름은 받지 않음), ~/.ssp_name 에 적는가
 *   고개 감도 에어팟 설정의 배율과 같은 값인가(한쪽에서 바꾸면 다른 쪽에 보인다), 에어팟을 연결한 적이 없어도 남는가
 *   화면      줄마다의 설명이 글자 칸 화면에 들어가는가(222픽셀) */
#include "ui/prefs.h"
#include "ui/ui_internal.h"
#include "t.h"

#include <dirent.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char dir[64], prefs_path[96], name_path[96], pods_path[96], other_path[96];

static const char *slurp(const char *path)
{
    static char buf[4096];
    buf[0] = '\0';
    FILE *f = fopen(path, "r");
    if (f) {
        size_t n = fread(buf, 1, sizeof buf - 1, f);
        buf[n] = '\0';
        fclose(f);
    }
    return buf;
}

static void spit(const char *path, const char *s)
{
    FILE *f = fopen(path, "w");
    if (f) { fputs(s, f); fclose(f); }
}

/* 검사 폴더에 남은 파일 가운데 이름에 tmp가 든 것의 수(임시 파일이 남았나) */
static int leftovers(void)
{
    int n = 0;
    DIR *d = opendir(dir);
    if (!d) return -1;
    for (struct dirent *e; (e = readdir(d)) != NULL;) n += strstr(e->d_name, "tmp") != NULL;
    closedir(d);
    return n;
}

/* 글자 칸 화면에서의 너비(픽셀): 한글 음절 12, ASCII 6. 글꼴에 없을 수 있는 그 밖의 글자는 넘치는 것으로 친다 */
static int px(const char *s)
{
    const unsigned char *p = (const unsigned char *)s;
    int w = 0;
    while (*p) {
        if (*p < 0x80) { w += 6; p++; continue; }
        if ((p[0] & 0xF0) != 0xE0 || (p[1] & 0xC0) != 0x80 || (p[2] & 0xC0) != 0x80) return 1000;
        int c = ((p[0] & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F);
        if (c < 0xAC00 || c > 0xD7A3) return 1000;
        w += 12;
        p += 3;
    }
    return w;
}

/* 지금 상태의 화면을 만들어 줄마다의 설명이 들어가는지 본다 */
static prefs_view_t see(const prefs_t *p)
{
    prefs_view_t v;
    prefs_view(p, &v);
    for (int i = 0; i < PREFS_ROWS; i++) {
        T_CHECK(v.about[i][0] != '\0');
        if (px(v.about[i]) > 222) printf("  넘친 설명(%d픽셀): %s\n", px(v.about[i]), v.about[i]);
        T_CHECK(px(v.about[i]) <= 222);
    }
    return v;
}

static int key(prefs_t *p, int code)
{
    int r = prefs_key(p, code, 0);
    see(p);
    return r;
}

/* 한 바이트씩 키로 친다(한글은 UTF-8의 바이트가 하나씩) */
static void type(prefs_t *p, const char *s)
{
    while (*s) key(p, (unsigned char)*s++);
}

static prefs_hooks_t hooks(room_t *r, pods_setup_t *pods)
{
    return (prefs_hooks_t){ .path = prefs_path, .room = r, .pods = pods };
}

static void test_scale(void)
{
    T_CHECK(prefs_mouse_scale(PREFS_MOUSE_DEFAULT) == 1.0);          /* 5는 지금까지의 기본(2400이면 한 바퀴) 그대로다 */
    T_CHECK(fabs(prefs_mouse_scale(6) - 1.25) < 1e-9);
    T_CHECK(fabs(prefs_mouse_scale(4) - 0.8) < 1e-9);
    T_CHECK(fabs(prefs_mouse_scale(9) - 2.44140625) < 1e-9);
    T_CHECK(fabs(prefs_mouse_scale(1) - 0.4096) < 1e-9);
    T_CHECK(prefs_mouse_scale(0) == prefs_mouse_scale(1));          /* 범위 밖은 끝으로 */
    T_CHECK(prefs_mouse_scale(-7) == prefs_mouse_scale(1));
    T_CHECK(prefs_mouse_scale(10) == prefs_mouse_scale(9));
    for (int k = PREFS_MOUSE_MIN; k < PREFS_MOUSE_MAX; k++)            /* 높을수록 빨리 돈다 */
        T_CHECK(fabs(prefs_mouse_scale(k + 1) / prefs_mouse_scale(k) - 1.25) < 1e-9);
    /* 한 바퀴에 드는 마우스 움직임으로 보면: 5는 2400, 9는 983쯤, 1은 5859쯤 */
    T_EQ_INT(lround(2400.0 / prefs_mouse_scale(5)), 2400);
    T_EQ_INT(lround(2400.0 / prefs_mouse_scale(9)), 983);
    T_EQ_INT(lround(2400.0 / prefs_mouse_scale(1)), 5859);
}

static void test_file(void)
{
    prefs_t p;
    unlink(prefs_path);

    /* 파일이 없으면 기본값이고, 열기만 해서는 적지 않는다 */
    prefs_hooks_t h = hooks(NULL, NULL);
    prefs_init(&p, &h);
    T_EQ_INT(p.mouse, PREFS_MOUSE_DEFAULT);
    T_EQ_INT(p.head_keys, 1);
    T_EQ_INT(p.sel, PREFS_NAME);
    T_EQ_INT(access(prefs_path, F_OK), -1);

    /* 바꾸면 바로 적는다. 사람이 읽을 수 있는 "키 값" 줄이고 임시 파일은 남지 않는다 */
    key(&p, IN_K_DOWN);
    T_EQ_INT(p.sel, PREFS_MOUSE);
    key(&p, IN_K_RIGHT);
    T_EQ_INT(p.mouse, 6);
    T_CHECK(strstr(slurp(prefs_path), "\nmouse_speed 6\n") != NULL);
    T_CHECK(strstr(slurp(prefs_path), "\nhead_keys on\n") != NULL);
    T_EQ_INT(leftovers(), 0);
    key(&p, IN_K_DOWN);
    key(&p, IN_K_LEFT);
    T_EQ_INT(p.head_keys, 0);
    T_CHECK(strstr(slurp(prefs_path), "\nhead_keys off\n") != NULL);
    T_EQ_INT(leftovers(), 0);

    /* 다시 켜면 적어 둔 것을 읽는다 */
    prefs_init(&p, &h);
    T_EQ_INT(p.mouse, 6);
    T_EQ_INT(p.head_keys, 0);

    /* 사람이 고쳐 쓴 파일: 빈칸, 빈 줄, 주석, CRLF, 같은 키가 두 번이면 나중 것 */
    spit(prefs_path, "# 내 설정\n\n   mouse_speed   3  \r\nhead_keys on\r\nmouse_speed 8\n");
    prefs_init(&p, &h);
    T_EQ_INT(p.mouse, 8);
    T_EQ_INT(p.head_keys, 1);

    /* 깨진 값은 건너뛴다(그 키는 기본값). 모르는 키도 건너뛴다 */
    spit(prefs_path, "mouse_speed 12\nhead_keys maybe\nvolume 3\nmouse_speed 3x\nmouse_speed\nmouse_speed -4\nmouse_speed 0\n");
    prefs_init(&p, &h);
    T_EQ_INT(p.mouse, PREFS_MOUSE_DEFAULT);
    T_EQ_INT(p.head_keys, 1);
    spit(prefs_path, "volume 11\nmouse_speed 2\nhead_keys 1\nmouse_speed 99999999999999999999\n");
    prefs_init(&p, &h);
    T_EQ_INT(p.mouse, 2);                                /* 앞에서 읽은 바른 값은 남는다 */
    T_EQ_INT(p.head_keys, 1);                            /* "1"은 on, off가 아니다 */

    /* 바이너리, 아주 긴 줄, 끝에 줄바꿈이 없는 줄 */
    char junk[3000];
    for (size_t i = 0; i < sizeof junk - 1; i++) junk[i] = (char)(1 + i * 37 % 250);
    junk[sizeof junk - 1] = '\0';
    spit(prefs_path, junk);
    prefs_init(&p, &h);
    T_EQ_INT(p.mouse, PREFS_MOUSE_DEFAULT);
    T_EQ_INT(p.head_keys, 1);
    memset(junk, 'x', sizeof junk - 1);
    memcpy(junk + sizeof junk - 40, "\nhead_keys off\nmouse_speed 4", 28);
    junk[sizeof junk - 12] = '\0';
    spit(prefs_path, junk);
    prefs_init(&p, &h);
    T_EQ_INT(p.mouse, 4);
    T_EQ_INT(p.head_keys, 0);

    /* 파일 자리를 다른 파일로 가는 링크로 바꿔 놓았으면 따라가지 않는다: 읽지 않고, 적을 때는 링크를 보통 파일로
     * 바꿔 끼우며 링크가 가리키던 파일은 건드리지 않는다 */
    spit(other_path, "mouse_speed 2\n");
    unlink(prefs_path);
    T_EQ_INT(symlink(other_path, prefs_path), 0);
    prefs_init(&p, &h);
    T_EQ_INT(p.mouse, PREFS_MOUSE_DEFAULT);
    p.sel = PREFS_MOUSE;
    key(&p, IN_K_LEFT);
    struct stat st;
    T_EQ_INT(lstat(prefs_path, &st), 0);
    T_CHECK(S_ISREG(st.st_mode));
    T_CHECK(strstr(slurp(prefs_path), "\nmouse_speed 4\n") != NULL);
    T_CHECK(strcmp(slurp(other_path), "mouse_speed 2\n") == 0);
    T_EQ_INT(leftovers(), 0);

    /* 적을 곳이 없으면(폴더가 없음) 값만 바뀌고 조용히 넘어간다 */
    h.path = "/nonexistent_ssp_dir/prefs";
    prefs_init(&p, &h);
    p.sel = PREFS_MOUSE;
    key(&p, IN_K_RIGHT);
    T_EQ_INT(p.mouse, 6);
    h.path = NULL;                                       /* 적지 않는 설정 */
    prefs_init(&p, &h);
    T_EQ_INT(p.mouse, PREFS_MOUSE_DEFAULT);
    p.sel = PREFS_MOUSE;
    key(&p, IN_K_RIGHT);
    T_EQ_INT(p.mouse, 6);
    unlink(prefs_path);
    unlink(other_path);
}

static void test_keys(void)
{
    prefs_t p;
    unlink(prefs_path);
    prefs_hooks_t h = hooks(NULL, NULL);
    prefs_init(&p, &h);

    /* 위아래로 줄을 고르고 끝에서 돌아간다. W S도 된다 */
    T_EQ_INT(key(&p, IN_K_UP), 0);
    T_EQ_INT(p.sel, PREFS_HEADGAIN);
    key(&p, IN_K_DOWN);
    T_EQ_INT(p.sel, PREFS_NAME);
    key(&p, 's');
    key(&p, 'S');
    T_EQ_INT(p.sel, PREFS_HEADKEYS);
    key(&p, 'w');
    T_EQ_INT(p.sel, PREFS_MOUSE);

    /* 마우스 감도는 좌우(A D)로 한 단계씩, 1과 9에서 멈춘다 */
    for (int i = 0; i < 20; i++) key(&p, IN_K_RIGHT);
    T_EQ_INT(p.mouse, PREFS_MOUSE_MAX);
    key(&p, 'a');
    T_EQ_INT(p.mouse, 8);
    for (int i = 0; i < 20; i++) key(&p, 'A');
    T_EQ_INT(p.mouse, PREFS_MOUSE_MIN);
    key(&p, 'd');
    T_EQ_INT(p.mouse, 2);
    key(&p, '\r');                                       /* ENTER는 이 줄에서 하는 일이 없다 */
    T_EQ_INT(p.mouse, 2);
    T_EQ_INT(p.sel, PREFS_MOUSE);

    /* 고개로 움직이기: 왼쪽은 끔, 오른쪽은 켬, ENTER와 스페이스는 바꾸기 */
    key(&p, IN_K_DOWN);
    key(&p, IN_K_LEFT);
    T_EQ_INT(p.head_keys, 0);
    key(&p, IN_K_LEFT);
    T_EQ_INT(p.head_keys, 0);
    key(&p, IN_K_RIGHT);
    T_EQ_INT(p.head_keys, 1);
    key(&p, '\r');
    T_EQ_INT(p.head_keys, 0);
    key(&p, ' ');
    T_EQ_INT(p.head_keys, 1);

    /* 화면에 보일 것 */
    prefs_view_t v = see(&p);
    T_EQ_INT(v.sel, PREFS_HEADKEYS);
    T_EQ_INT(v.mouse, 2);
    T_EQ_INT(v.head_keys, 1);
    T_EQ_INT(v.editing, 0);
    T_CHECK(v.name[0] == '\0');                          /* 이름을 가진 곳이 없다 */
    T_CHECK(v.gain == PODS_GAIN_DEFAULT);                /* 배율을 가진 곳이 없으면 기본값 */

    /* Q와 ESC는 닫기. 게임을 끄는 것이 아니다. 다른 키는 아무 일도 없다 */
    T_EQ_INT(key(&p, 'q'), 1);
    T_EQ_INT(key(&p, 'Q'), 1);
    T_EQ_INT(key(&p, 0x1b), 1);
    T_EQ_INT(key(&p, 'x'), 0);
    T_EQ_INT(key(&p, '\t'), 0);
    T_EQ_INT(key(&p, 0xEA), 0);
    T_EQ_INT(key(&p, '5'), 0);
    T_EQ_INT(p.mouse, 2);
    T_EQ_INT(p.head_keys, 1);

    /* 이름을 가진 곳이 없으면 이름 줄의 ENTER는 아무 일도 없다 */
    p.sel = PREFS_NAME;
    T_EQ_INT(key(&p, '\r'), 0);
    T_EQ_INT(key(&p, 'q'), 1);

    /* 다시 열면 맨 위 줄부터 */
    p.sel = PREFS_HEADGAIN;
    prefs_show(&p);
    T_EQ_INT(p.sel, PREFS_NAME);
}

static void test_name(void)
{
    unlink(name_path);
    unlink(prefs_path);
    room_hooks_t rh = { .server = "tests/no_such_server", .name_path = name_path };
    room_t r;
    room_init(&r, &rh);
    room_set_name(&r, "진석");
    prefs_t p;
    prefs_hooks_t h = hooks(&r, NULL);
    prefs_init(&p, &h);
    prefs_show(&p);
    prefs_view_t v = see(&p);
    T_CHECK(strcmp(v.name, "진석") == 0);
    T_EQ_INT(v.editing, 0);

    /* ENTER로 고치기 시작: 지금 이름이 채워져 있다 */
    T_EQ_INT(key(&p, '\r'), 0);
    T_EQ_INT(r.editing, 1);
    v = see(&p);
    T_EQ_INT(v.editing, 1);
    T_CHECK(strcmp(v.edit, "진석") == 0);

    /* 고치는 중에는 위아래와 Q도 이름 고치기가 받는다(Q는 글자다). 한글은 바이트가 하나씩 온다 */
    T_EQ_INT(key(&p, 'q'), 0);
    T_EQ_INT(key(&p, IN_K_DOWN), 0);
    T_EQ_INT(p.sel, PREFS_NAME);
    T_CHECK(strcmp(r.edit, "진석q") == 0);
    key(&p, 0x7f);                                       /* 백스페이스: 한 글자 */
    key(&p, 0x7f);                                       /* 한글 한 글자(3바이트) */
    T_CHECK(strcmp(r.edit, "진") == 0);
    key(&p, 8);
    T_CHECK(r.edit[0] == '\0');
    type(&p, "홍길");
    T_CHECK(strcmp(r.edit, "홍길") == 0);
    key(&p, 0xEB);                                       /* "동"(EB 8F 99)의 첫 바이트만 왔다 */
    v = see(&p);
    T_CHECK(strncmp(v.edit, "홍길", 6) == 0);
    key(&p, 0x8F);
    key(&p, 0x99);
    T_CHECK(strcmp(r.edit, "홍길동") == 0);

    /* ESC는 그만두기: 고친 것은 버리고 이름과 파일은 그대로다. 그다음의 ESC는 닫기 */
    T_EQ_INT(key(&p, 0x1b), 0);
    T_EQ_INT(r.editing, 0);
    T_CHECK(strcmp(r.name, "진석") == 0);
    T_CHECK(strcmp(slurp(name_path), "진석\n") == 0);
    T_EQ_INT(key(&p, 0x1b), 1);

    /* 빈 이름은 받지 않는다: 고치는 중으로 남고 이름 줄의 설명 자리에 까닭이 경고로 뜬다 */
    key(&p, ' ');                                        /* 스페이스로도 시작한다 */
    T_EQ_INT(r.editing, 1);
    key(&p, 0x7f);
    key(&p, 0x7f);
    key(&p, '\r');
    T_EQ_INT(r.editing, 1);
    T_CHECK(strcmp(r.name, "진석") == 0);
    v = see(&p);
    T_EQ_INT(v.about_warn, 1);
    T_CHECK(strstr(v.about[PREFS_NAME], "이름") != NULL);

    /* 한글 이름을 정하면 방 화면의 이름이 바뀌고 ~/.ssp_name 에 적힌다. 경고는 사라진다 */
    type(&p, "홍길동");
    T_EQ_INT(key(&p, '\r'), 0);
    T_EQ_INT(r.editing, 0);
    T_CHECK(strcmp(r.name, "홍길동") == 0);
    T_CHECK(strcmp(slurp(name_path), "홍길동\n") == 0);
    v = see(&p);
    T_EQ_INT(v.about_warn, 0);
    T_CHECK(strcmp(v.name, "홍길동") == 0);
    T_EQ_INT(access(prefs_path, F_OK), -1);              /* 이름은 설정 파일에 적지 않는다 */

    /* 넘치는 이름은 다 들어가지 않는 글자를 받지 않는다(방 화면과 같다) */
    key(&p, '\r');
    type(&p, "가나다");
    T_CHECK(strcmp(r.edit, "홍길동가나") == 0);
    key(&p, '\r');
    T_CHECK(strcmp(slurp(name_path), "홍길동가나\n") == 0);

    /* 다시 켜도 그 이름이다(방 화면이 읽는 그 파일) */
    room_t r2;
    room_init(&r2, &rh);
    T_CHECK(strcmp(r2.name, "홍길동가나") == 0);

    /* 이름이 없을 때도 고칠 수 있다. 그만두면 이름이 없는 채로 남아서, 방 화면이 처음에 이름을 묻는 흐름은 그대로다
     * (room_host_begin, room_join_begin은 이름이 없고 고치는 중이 아닐 때 묻는다) */
    room_set_name(&r, "");
    v = see(&p);
    T_CHECK(v.name[0] == '\0');
    key(&p, '\r');
    T_CHECK(r.edit[0] == '\0');
    T_EQ_INT(key(&p, 0x1b), 0);
    T_EQ_INT(r.editing, 0);
    T_CHECK(r.name[0] == '\0');
    room_shutdown(&r);
    room_shutdown(&r2);
    unlink(name_path);
}

static void test_gain(void)
{
    unlink(pods_path);
    unlink(prefs_path);
    pods_hooks_t ph = { .save_path = pods_path, .bluetoothctl = "tests/no_such_program" };
    pods_setup_t pods;
    pods_setup_init(&pods, &ph);
    prefs_t p;
    prefs_hooks_t h = hooks(NULL, &pods);
    prefs_init(&p, &h);
    prefs_view_t v = see(&p);
    T_CHECK(v.gain == PODS_GAIN_DEFAULT);
    T_EQ_INT(v.gain_steps, (int)lround((PODS_GAIN_MAX - PODS_GAIN_MIN) / 0.5) + 1);
    T_EQ_INT(v.gain_step, (int)lround((PODS_GAIN_DEFAULT - PODS_GAIN_MIN) / 0.5) + 1);

    /* 설정에서 바꾸면 에어팟 설정의 배율이 바뀐다. 에어팟을 연결한 적이 없어도 적어 둔다 */
    p.sel = PREFS_HEADGAIN;
    key(&p, IN_K_RIGHT);
    T_CHECK(pods.gain == PODS_GAIN_DEFAULT + 0.5);
    T_CHECK(strcmp(slurp(pods_path), "- 3.5 \n") == 0);
    T_EQ_INT(access(prefs_path, F_OK), -1);              /* 설정 파일에는 적지 않는다(둘 곳은 한 군데) */
    for (int i = 0; i < 30; i++) key(&p, 'd');
    T_CHECK(pods.gain == PODS_GAIN_MAX);
    v = see(&p);
    T_EQ_INT(v.gain_step, v.gain_steps);
    for (int i = 0; i < 30; i++) key(&p, IN_K_LEFT);
    T_CHECK(pods.gain == PODS_GAIN_MIN);
    v = see(&p);
    T_EQ_INT(v.gain_step, 1);
    key(&p, IN_K_RIGHT);
    key(&p, IN_K_RIGHT);
    T_CHECK(pods.gain == 1.5);

    /* 다시 켜면 그 배율이다 */
    pods_setup_t again;
    pods_setup_init(&again, &ph);
    T_CHECK(again.gain == 1.5);
    T_CHECK(again.saved[0] == '\0');

    /* 에어팟 화면에서 바꾼 것(같은 함수를 부른다)도 설정에 그대로 보인다 */
    pods_setup_set_gain(&pods, 6.0);
    v = see(&p);
    T_CHECK(v.gain == 6.0);
    pods_setup_end(&pods);
    pods_setup_end(&again);
    unlink(pods_path);
}

int main(void)
{
    snprintf(dir, sizeof dir, "/tmp/ssp_test_prefs_%d", (int)getpid());
    mkdir(dir, 0700);
    snprintf(prefs_path, sizeof prefs_path, "%s/prefs", dir);
    snprintf(name_path, sizeof name_path, "%s/name", dir);
    snprintf(pods_path, sizeof pods_path, "%s/airpods", dir);
    snprintf(other_path, sizeof other_path, "%s/other", dir);
    test_scale();
    test_file();
    test_keys();
    test_name();
    test_gain();
    unlink(prefs_path);
    unlink(other_path);
    rmdir(dir);
    T_DONE();
}
