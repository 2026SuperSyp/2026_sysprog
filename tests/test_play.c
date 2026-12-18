/* 게임 창을 여는 도구(tools/play.c)의 글자 다루기와 파일 넣기
 *   찾기       PATH의 폴더들에서 실행할 수 있는 파일을 앞에서부터 찾는가(없으면 못 찾음, 빈 칸은 건너뜀)
 *   조각 폴더  wt.exe의 자리(.../AppData/Local/Microsoft/WindowsApps/wt.exe)에서 Windows Terminal의 조각 설정 폴더를
 *              알아내는가(그 꼴이 아니면 알아내지 않는다: 엉뚱한 곳에 쓰지 않게)
 *   넣기       프로필 파일을 없던 폴더까지 만들어 넣는가, 같은 내용이면 다시 쓰지 않는가, 내용이 바뀌면 바꾸는가,
 *              원본이 없으면 아무것도 만들지 않는가
 *   명령       새 창을 여는 명령의 차례가 맞는가(wt.exe -F -p 프로필 wsl.exe -d 배포판 --cd 폴더 -e 나 --inside 옵션...) */
#define PLAY_NO_MAIN
#include "tools/play.c"
#include "t.h"

static void put(const char *path, const char *text, int mode)
{
    FILE *f = fopen(path, "w");
    if (f) { fputs(text, f); fclose(f); }
    chmod(path, (mode_t)mode);
}

static int file_is(const char *path, const char *want)
{
    size_t n = 0;
    char *got = play_read(path, &n);
    int ok = got && strcmp(got, want) == 0;
    free(got);
    return ok;
}

int main(void)
{
    /* 임시 폴더의 이름이 짧으므로 그 아래 경로들은 작은 칸으로 충분하다(잘릴 일이 없게 칸을 넉넉히 키워 간다) */
    char dir[] = "/tmp/test_play_XXXXXX", a[64], b[64], p[128], out[PATH_MAX], path_env[256];
    T_CHECK(mkdtemp(dir) != NULL);
    snprintf(a, sizeof a, "%s/a", dir);
    snprintf(b, sizeof b, "%s/b", dir);
    T_EQ_INT(mkdir(a, 0755), 0);
    T_EQ_INT(mkdir(b, 0755), 0);

    /* 찾기: 뒤 폴더에만 있으면 거기서, 두 곳에 있으면 앞의 것, 실행 권한이 없는 것은 세지 않는다 */
    snprintf(p, sizeof p, "%s/wt.exe", b);
    put(p, "x", 0755);
    snprintf(path_env, sizeof path_env, "%s::%s", a, b);
    T_CHECK(play_find(path_env, "wt.exe", out, sizeof out) && strcmp(out, p) == 0);
    T_CHECK(!play_find(path_env, "nothere.exe", out, sizeof out));
    T_CHECK(!play_find(NULL, "wt.exe", out, sizeof out));
    T_CHECK(!play_find("", "wt.exe", out, sizeof out));
    snprintf(p, sizeof p, "%s/wt.exe", a);
    put(p, "x", 0644);
    T_CHECK(play_find(path_env, "wt.exe", out, sizeof out) && strstr(out, "/b/wt.exe") != NULL);
    chmod(p, 0755);
    T_CHECK(play_find(path_env, "wt.exe", out, sizeof out) && strstr(out, "/a/wt.exe") != NULL);

    /* 조각 폴더 */
    T_CHECK(play_fragment_dir("/mnt/c/Users/me/AppData/Local/Microsoft/WindowsApps/wt.exe", out, sizeof out));
    T_CHECK(strcmp(out, "/mnt/c/Users/me/AppData/Local/Microsoft/Windows Terminal/Fragments/SuperSypParty") == 0);
    T_CHECK(!play_fragment_dir("/usr/local/bin/wt.exe", out, sizeof out));
    T_CHECK(!play_fragment_dir("/Microsoft/WindowsApps/wt.exe", out, sizeof out));
    T_CHECK(!play_fragment_dir("/mnt/c/Users/me/AppData/Local/Microsoft/WindowsApps/wt.exe", out, 20));

    /* 넣기 */
    char src[128], frag[256], dst[512], tmp[512];
    snprintf(src, sizeof src, "%s/profile_src.json", dir);
    snprintf(frag, sizeof frag, "%s/Local/Microsoft/Windows Terminal/Fragments/SuperSypParty", dir);
    snprintf(dst, sizeof dst, "%s/profile.json", frag);
    snprintf(tmp, sizeof tmp, "%s/profile.json.tmp", frag);
    T_EQ_INT(play_install(src, frag), -1);                 /* 원본이 없다: 폴더도 만들지 않는다 */
    T_CHECK(access(frag, F_OK) != 0);
    put(src, "{ \"profiles\": [] }\n", 0644);
    T_EQ_INT(play_install(src, frag), 1);                  /* 없던 폴더까지 만들어 넣는다 */
    T_CHECK(file_is(dst, "{ \"profiles\": [] }\n"));
    T_CHECK(access(tmp, F_OK) != 0);                       /* 임시 파일이 남지 않는다 */
    T_EQ_INT(play_install(src, frag), 0);                  /* 같은 내용: 다시 쓰지 않는다 */
    put(src, "{ \"profiles\": [ 1 ] }\n", 0644);
    T_EQ_INT(play_install(src, frag), 1);                  /* 내용이 바뀌었다: 바꾼다 */
    T_CHECK(file_is(dst, "{ \"profiles\": [ 1 ] }\n"));

    /* 명령 */
    char *av[32], *opts[] = { "--scale=2", "--no-sound" };
    int n = play_window_argv(av, 32, "/w/wt.exe", "Ubuntu-24.04", "/home/me/game", "/home/me/game/build/release/play", 2, opts);
    const char *want[] = { "/w/wt.exe", "-F", "-p", "Super Syp Party HD", "wsl.exe", "-d", "Ubuntu-24.04", "--cd",
                           "/home/me/game", "-e", "/home/me/game/build/release/play", "--inside", "--scale=2", "--no-sound" };
    T_EQ_INT(n, 14);
    for (int i = 0; i < 14 && i < n; i++) T_CHECK(strcmp(av[i], want[i]) == 0);
    T_CHECK(n == 14 && av[14] == NULL);
    T_EQ_INT(play_window_argv(av, 14, "/w/wt.exe", "d", "/c", "/s", 2, opts), -1);   /* 칸이 모자라면 만들지 않는다 */

    /* 치우기 */
    unlink(dst);
    unlink(src);
    snprintf(p, sizeof p, "%s/wt.exe", a); unlink(p);
    snprintf(p, sizeof p, "%s/wt.exe", b); unlink(p);
    rmdir(a);
    rmdir(b);
    rmdir(frag);
    for (int i = 0; i < 4; i++) {
        char *slash = strrchr(frag, '/');
        if (!slash) break;
        *slash = 0;
        rmdir(frag);
    }
    rmdir(dir);
    T_DONE();
}
