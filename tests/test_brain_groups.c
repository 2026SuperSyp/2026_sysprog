/* 뉴런 집단과 위치를 만드는 도구(tools/brain_groups.c)
 *   표         집단 표(brain/brain_groups.h)의 이름이 brain.h의 이름 그대로이고 겹치지 않는가
 *   고르기     세포 유형(cell_type, hemibrain_type), 맛(cell_class가 gustatory), 좌우, 뉴런 목록에 없는 뉴런은 빠지는가,
 *              같은 뉴런이 두 줄에 나와도 한 번만 들어가는가, 번호가 작은 순서인가
 *   읽기       칸의 자리를 머리줄로 찾는가, 따옴표 칸(안의 탭, 줄바꿈, ""), 빈 칸, 칸이 모자란 줄, CRLF,
 *              뉴런 목록의 빈 줄(번호를 세지 않는다), 마지막 줄에 줄바꿈이 없을 때
 *   위치       가로세로를 같은 비율로 줄이고 버림, 세로는 254까지, 위치를 모르는 뉴런은 255,
 *              같은 뉴런의 뒤 줄이 앞 줄을 덮는가(빈 위치는 덮지 않는다), 목록에 없는 뉴런의 위치는 범위에 들지 않는가
 *   빠진 집단  목록에 없는 집단을 세는가, --if-stale은 빠진 집단이 없으면 원본 없이도 그냥 끝나고 있으면 다시 만드는가
 *   잘못된 원본 원본 파일이 없거나, 머리줄에 칸이 없거나, 뉴런 번호가 숫자가 아니면 실패하고 결과 파일을 만들지 않는가 */
#define BRAIN_GROUPS_NO_MAIN
#include "tools/brain_groups.c"
#include "t.h"

#include <dirent.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char root[64];

static void spit(const char *dir, const char *name, const char *s)
{
    char path[256];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE *f = fopen(path, "wb");
    if (f) { fputs(s, f); fclose(f); }
}

/* 파일 내용. 없으면 NULL. 길이는 *len */
static char *slurp(const char *dir, const char *name, size_t *len)
{
    char path[256];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    static char buf[2][8192];
    static int k;
    char *b = buf[k++ & 1];
    size_t n = fread(b, 1, sizeof buf[0] - 1, f);
    b[n] = '\0';
    fclose(f);
    if (len) *len = n;
    return b;
}

static int entries(const char *dir)
{
    int n = 0;
    DIR *d = opendir(dir);
    if (!d) return -1;
    for (struct dirent *e; (e = readdir(d)) != NULL;) n += e->d_name[0] != '.';
    closedir(d);
    return n;
}

static const char *sub(const char *name)
{
    static char path[4][128];
    static int k;
    char *p = path[k++ & 3];
    snprintf(p, sizeof path[0], "%s/%s", root, name);
    mkdir(p, 0755);
    return p;
}

static int run(const char *src, const char *dst, const char *opt)
{
    char *argv[] = { "brain_groups", (char *)src, (char *)dst, (char *)opt, NULL };
    return bg_run(opt ? 4 : 3, argv);
}

/* 뉴런 목록: 줄 순서가 번호다. 빈 줄은 세지 않는다 */
static const char COMPLETENESS[] =
    ",Completed\n"
    "100,True\n" "200,True\n" "300,False\n" "\n" "400,True\n" "500,True\n" "600,True\n" "700,True\n" "800,True\n";
/*  번호:  100=0  200=1  300=2  400=3  500=4  600=5  700=6  800=7 */

#define H "supervoxel_id\troot_id\tnotes\tpos_x\tpos_y\tcell_class\tcell_sub_class\tcell_type\themibrain_type\tside\tsynonyms\n"
static const char ANNOTATIONS[] =
    H
    "1\t100\t\t0.0\t10.0\t\t\tLC4\t\tleft\t\n"                        /* 다가옴 왼쪽. 위치는 뒤의 줄이 덮는다 */
    "1\t200\t\t256\t20\t\t\tLPLC2\t\tright\t\n"                       /* 다가옴 오른쪽 */
    "1\t300\t\t0\t300\t\t\tX\tLC4\tleft\t\n"                          /* hemibrain_type으로 다가옴 왼쪽. 세로가 254를 넘는다 */
    "1\t400\t\t\t\tgustatory\tsugar\t\t\tright\t\n"                   /* 단맛(쪽을 가리지 않는다). 위치 모름 */
    "1\t500\t\"say \"\"hi\"\"\tand\nnext\"\t64\t4\t\t\tDNp01\t\tcenter\t\n"   /* 따옴표 칸 안의 탭과 줄바꿈 */
    "1\t600\t\t5\t\tvisual\tsugar\tLC4\"\tx\"y\tleft\t\n"            /* 맛이 아님, LC4"는 LC4가 아님, 세로가 비어 위치 모름 */
    "1\t900\t\t1\t1\t\t\tLC4\t\tleft\t\n"                             /* 뉴런 목록에 없다 */
    "1\t100\t\t128\t30\t\t\tLC4\t\tleft\t\n"                          /* 같은 뉴런이 또: 한 번만, 위치는 이것 */
    "1\t700\t\t\t\t\t\tDNa02\t\tright\t\r\n"                          /* CRLF */
    "1\t800\tx\n"                                                     /* 칸이 모자란 줄 */
    "1\t200\t\t\t\t\t\tDNa01\t\tleft\t\n"                             /* 위치가 비어 있으면 앞의 위치를 덮지 않는다 */
    "\n"
    "1\t400\t\t\t\tgustatory\tbitter\t\t\tleft\t";                    /* 줄바꿈 없이 끝난다 */

static const char *expected_members(const char *name)
{
    static const struct { const char *name, *line; } E[] = {
        { "BR_LOOM_L", "2 0 2" }, { "BR_LOOM_R", "1 1" }, { "BR_SUGAR", "1 3" }, { "BR_BITTER", "1 3" },
        { "BR_ESCAPE", "1 4" }, { "BR_TURN_L", "1 1" }, { "BR_TURN_R", "1 6" }, { "BR_STEER_R", "1 6" },
    };
    for (size_t i = 0; i < sizeof E / sizeof E[0]; i++) if (!strcmp(E[i].name, name)) return E[i].line;
    return "0";
}

static const char *expected_groups(void)
{
    static char out[4096];
    size_t n = 0;
    for (int i = 0; i < BRAIN_GROUP_DEFS; i++)
        n += (size_t)snprintf(out + n, sizeof out - n, "%s %s\n", brain_group_defs[i].name, expected_members(brain_group_defs[i].name));
    return out;
}

/* 가로 0~256 -> 0~255(255/256배), 세로는 4를 뺀 뒤 같은 배율 */
static const unsigned char MAP[16] = { 127, 25,  255, 15,  0, 254,  255, 255,  63, 0,  255, 255,  255, 255,  255, 255 };

static void test_table(void)
{
    T_EQ_INT(BRAIN_GROUP_DEFS, 22);
    for (int i = 0; i < BRAIN_GROUP_DEFS; i++) {
        T_CHECK(!strncmp(brain_group_defs[i].name, "BR_", 3));
        T_CHECK(brain_group_name(brain_group_defs[i].group) == brain_group_defs[i].name);
        T_CHECK(brain_group_defs[i].values[0] != NULL);
        for (int j = 0; j < i; j++) {
            T_CHECK(brain_group_defs[i].group != brain_group_defs[j].group);
            T_CHECK(strcmp(brain_group_defs[i].name, brain_group_defs[j].name) != 0);
        }
    }
    T_CHECK(!strcmp(brain_group_name(BR_LOOM_L), "BR_LOOM_L"));
    T_CHECK(!strcmp(brain_group_name(BR_LAND), "BR_LAND"));
    T_CHECK(brain_group_name(BR_FORWARD) == NULL);           /* 진짜 뇌에서는 규칙으로 정하는 값이라 집단이 없다 */
}

static void test_make(void)
{
    const char *src = sub("src"), *dst = sub("out");
    spit(src, "Completeness_783.csv", COMPLETENESS);
    spit(src, "annotations.tsv", ANNOTATIONS);
    T_EQ_INT(run(src, dst, NULL), 0);
    const char *g = slurp(dst, "brain_groups.txt", NULL);
    T_CHECK(g && !strcmp(g, expected_groups()));
    if (g && strcmp(g, expected_groups())) printf("  받은 것:\n%s  바랐던 것:\n%s", g, expected_groups());
    size_t len = 0;
    const char *m = slurp(dst, "brain_map.bin", &len);
    T_EQ_INT(len, sizeof MAP);
    T_CHECK(m && !memcmp(m, MAP, sizeof MAP));
    if (m) for (size_t i = 0; i < len && i < sizeof MAP; i++)
        if ((unsigned char)m[i] != MAP[i]) printf("  위치 %zu번째 바이트: %u (바랐던 것 %u)\n", i, (unsigned char)m[i], MAP[i]);
    T_EQ_INT(entries(dst), 2);                                 /* 임시 파일이 남지 않는다 */

    /* 같은 원본을 다시 돌려도 같다 */
    T_EQ_INT(run(src, dst, NULL), 0);
    g = slurp(dst, "brain_groups.txt", NULL);
    T_CHECK(g && !strcmp(g, expected_groups()));
}

static void test_missing(void)
{
    const char *dst = sub("missing"), *first = NULL;
    char path[256];
    snprintf(path, sizeof path, "%s/brain_groups.txt", dst);
    T_EQ_INT(bg_missing(path, &first), BRAIN_GROUP_DEFS);      /* 파일이 없다 */
    T_CHECK(first && !strcmp(first, "BR_LOOM_L"));
    spit(dst, "brain_groups.txt", "BR_LOOM_L 1 0\nBR_SUGAR 0\n");
    T_EQ_INT(bg_missing(path, &first), BRAIN_GROUP_DEFS - 2);
    T_CHECK(first && !strcmp(first, "BR_LOOM_R"));
    spit(dst, "brain_groups.txt", expected_groups());
    T_EQ_INT(bg_missing(path, &first), 0);
    spit(dst, "brain_groups.txt", "BR_LOOM_LX 1 0\n");        /* 이름이 앞부분만 같으면 다른 집단이다 */
    T_EQ_INT(bg_missing(path, &first), BRAIN_GROUP_DEFS);
}

static void test_if_stale(void)
{
    const char *dst = sub("stale"), *none = sub("no_src"), *src = sub("src");
    /* 빠진 집단이 없으면 원본이 없어도 그냥 끝나고 건드리지 않는다 */
    spit(dst, "brain_groups.txt", expected_groups());
    T_EQ_INT(run(none, dst, "--if-stale"), 0);
    T_EQ_INT(entries(dst), 1);
    /* 빠진 집단이 있는데 원본이 없으면 실패하고 목록은 그대로다 */
    spit(dst, "brain_groups.txt", "BR_LOOM_L 1 0\n");
    T_EQ_INT(run(none, dst, "--if-stale"), 1);
    const char *g = slurp(dst, "brain_groups.txt", NULL);
    T_CHECK(g && !strcmp(g, "BR_LOOM_L 1 0\n"));
    /* 원본이 있으면 다시 만든다(위치도) */
    T_EQ_INT(run(src, dst, "--if-stale"), 0);
    g = slurp(dst, "brain_groups.txt", NULL);
    T_CHECK(g && !strcmp(g, expected_groups()));
    size_t len = 0;
    T_CHECK(slurp(dst, "brain_map.bin", &len) && len == sizeof MAP);
}

static void test_bad(void)
{
    const char *dst = sub("bad_out");
    T_EQ_INT(run(sub("bad_none"), dst, NULL), 1);              /* 원본 파일이 없다 */

    const char *nocol = sub("bad_nocol");                      /* 머리줄에 side 칸이 없다 */
    spit(nocol, "Completeness_783.csv", COMPLETENESS);
    spit(nocol, "annotations.tsv", "root_id\tpos_x\tpos_y\tcell_class\tcell_sub_class\tcell_type\themibrain_type\n1\t1\t1\t\t\tLC4\t\n");
    T_EQ_INT(run(nocol, dst, NULL), 1);

    const char *nan = sub("bad_id");                           /* 뉴런 번호가 숫자가 아니다 */
    spit(nan, "Completeness_783.csv", ",Completed\n100,True\nabc,True\n");
    spit(nan, "annotations.tsv", ANNOTATIONS);
    T_EQ_INT(run(nan, dst, NULL), 1);

    T_EQ_INT(entries(dst), 0);                                 /* 결과 파일도 임시 파일도 없다 */

    char *argv[] = { "brain_groups", "a", NULL };              /* 쓰는 법이 틀렸다 */
    T_EQ_INT(bg_run(2, argv), 2);
    char *argv2[] = { "brain_groups", "a", "b", "--what", NULL };
    T_EQ_INT(bg_run(4, argv2), 2);
}

int main(void)
{
    snprintf(root, sizeof root, "/tmp/ssp_bg_XXXXXX");
    if (!mkdtemp(root)) { printf("  임시 폴더를 만들 수 없습니다\n"); return 1; }
    bg_out = bg_err = fopen("/dev/null", "w");
    test_table();
    test_make();
    test_missing();
    test_if_stale();
    test_bad();
    char cmd[128];
    snprintf(cmd, sizeof cmd, "rm -rf %s", root);
    if (system(cmd) != 0) printf("  %s 를 지우지 못했습니다\n", root);
    T_DONE();
}
