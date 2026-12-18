/* 게임이 실제로 부르는 리눅스 시스템 콜을 센다(make syscalls).
 *   build/dev/syscalls [빌드 폴더]     기본 build/dev
 *
 * 빌드된 목적 파일(.o)에서 밖으로 부르는 함수 이름(nm -u)을 모으고, 그중 커널의 시스템 콜 번호표
 * (<sys/syscall.h>의 __NR_ 이름)에 있는 것만 남긴다. 검사 코드(tests/)와 도구(tools/)는 빼고 센다.
 * libc가 이름을 바꿔 부르는 것은 커널 쪽 이름으로 바꿔 센다(예: waitpid → wait4, sigaction → rt_sigaction).
 * _FORTIFY_SOURCE가 붙인 __poll_chk 같은 이름은 poll로 센다.
 * 번호표는 컴파일러의 전처리기(gcc -dM -E, 환경 변수 CC로 바꿀 수 있다)로, 이름은 nm -u로 꺼낸다. 둘 다 fork, execvp로
 * 띄우고 표준 입출력을 파이프(pipe, dup2)로 잇는다. 셸을 거치지 않는다.
 * 목록은 이름 순서(바이트 순서)이고 한 줄을 100글자 안으로 빈칸 뒤에서 나눈다. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* "#define __NR_이름 값" 줄이면 이름(영문 소문자, 숫자, _)을 name에 담고 1. 아니면 0 */
static int sc_nr_name(const char *line, char *name, size_t cap)
{
    static const char pre[] = "#define __NR_";
    if (strncmp(line, pre, sizeof pre - 1) != 0) return 0;
    const char *p = line + sizeof pre - 1, *s = p;
    while ((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '_') p++;
    if (*p != ' ' || (size_t)(p - s) >= cap) return 0;
    memcpy(name, s, (size_t)(p - s));
    name[p - s] = '\0';
    return 1;
}

/* nm이 보여 준 이름을 커널 쪽 이름으로 바꾼다. 버전 꼬리(@GLIBC_...)를 떼고, __이름_chk는 이름으로,
 * libc가 다른 시스템 콜로 부르는 함수는 그 시스템 콜 이름으로 */
static void sc_normalize(const char *sym, char *out, size_t cap)
{
    static const char *const MAP[][2] = {
        { "execv", "execve" },          { "waitpid", "wait4" },          { "sigaction", "rt_sigaction" },
        { "sigwaitinfo", "rt_sigtimedwait" }, { "pthread_sigmask", "rt_sigprocmask" },
        { "mkfifo", "mknodat" },        { "send", "sendto" },            { "recv", "recvfrom" },
        { "raise", "tgkill" },          { "tcgetattr", "ioctl" },        { "tcsetattr", "ioctl" },
        { "isatty", "ioctl" },          { "shm_open", "openat" },        { "shm_unlink", "unlink" },
    };
    snprintf(out, cap, "%s", sym);
    char *at = strchr(out, '@');
    if (at) *at = '\0';
    size_t n = strlen(out);
    if (n >= 6 && strncmp(out, "__", 2) == 0 && strcmp(out + n - 4, "_chk") == 0) {
        memmove(out, out + 2, n - 6);
        out[n - 6] = '\0';
    }
    for (size_t i = 0; i < sizeof MAP / sizeof MAP[0]; i++)
        if (strcmp(out, MAP[i][0]) == 0) { snprintf(out, cap, "%s", MAP[i][1]); break; }
}

/* fold -s -w width 와 같게 접는다: 한 줄이 width 글자를 넘으려 하면 그 줄의 마지막 빈칸 뒤에서 나누고,
 * 빈칸이 없으면 width 글자에서 자른다. 돌려준 것은 free 한다(메모리가 모자라면 NULL) */
static char *sc_fold(const char *in, int width)
{
    size_t len = strlen(in), o = 0, n = 0;
    char *out = malloc(len * 3 + 1), *line = malloc((size_t)width + 1);
    if (!out || !line) { free(out); free(line); return NULL; }
    for (size_t i = 0; i < len; i++) {
        char c = in[i];
        if (c == '\n') { memcpy(out + o, line, n); o += n; out[o++] = '\n'; n = 0; continue; }
        while ((int)n + 1 > width) {
            size_t k = n;
            while (k > 0 && line[k - 1] != ' ' && line[k - 1] != '\t') k--;
            if (k == 0 && n == 0) break;            /* 폭이 0이면 한 글자씩 */
            if (k == 0) k = n;                      /* 빈칸이 없으면 그대로 자른다 */
            memcpy(out + o, line, k); o += k; out[o++] = '\n';
            memmove(line, line + k, n - k); n -= k;
        }
        line[n++] = c;
    }
    memcpy(out + o, line, n); o += n;
    out[o] = '\0';
    free(line);
    return out;
}

#ifndef SYSCALLS_NO_MAIN

#include "spawn.h"

#include <ftw.h>
#include <sys/stat.h>

typedef struct { char **v; size_t n, cap; } list_t;

static void list_add(list_t *l, const char *s)
{
    if (l->n == l->cap) {
        l->cap = l->cap ? l->cap * 2 : 256;
        l->v = realloc(l->v, l->cap * sizeof *l->v);
        if (!l->v) { fprintf(stderr, "메모리가 모자랍니다\n"); exit(1); }
    }
    l->v[l->n] = strdup(s);
    if (!l->v[l->n]) { fprintf(stderr, "메모리가 모자랍니다\n"); exit(1); }
    l->n++;
}

static void list_free(list_t *l)
{
    for (size_t i = 0; i < l->n; i++) free(l->v[i]);
    free(l->v);
    l->v = NULL;
    l->n = l->cap = 0;
}

static int cmp_str(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

static void list_sort_unique(list_t *l)
{
    if (l->n == 0) return;
    qsort(l->v, l->n, sizeof *l->v, cmp_str);
    size_t k = 1;
    for (size_t i = 1; i < l->n; i++) {
        if (strcmp(l->v[i], l->v[k - 1]) == 0) free(l->v[i]);
        else l->v[k++] = l->v[i];
    }
    l->n = k;
}

static int list_has(const list_t *l, const char *s)
{
    const char *key = s;
    return l->n && bsearch(&key, l->v, l->n, sizeof *l->v, cmp_str) != NULL;
}

static list_t objs;                     /* 셀 목적 파일 */

static int add_obj(const char *path, const struct stat *st, int type, struct FTW *ftw)
{
    (void)st; (void)ftw;
    size_t n = strlen(path);
    if (type == FTW_F && n > 2 && strcmp(path + n - 2, ".o") == 0
        && !strstr(path, "/tests/") && !strstr(path, "/tools/"))
        list_add(&objs, path);
    return 0;
}

int main(int argc, char **argv)
{
    const char *b = argc > 1 ? argv[1] : "build/dev";
    struct stat st;
    if (stat(b, &st) != 0 || !S_ISDIR(st.st_mode)) { fprintf(stderr, "%s 가 없습니다. 먼저 make 를 하세요.\n", b); return 1; }

    /* 커널의 시스템 콜 번호표 */
    const char *cc = getenv("CC");
    char *cpp[] = { (char *)(cc && cc[0] ? cc : "gcc"), "-dM", "-E", "-", NULL };
    int status;
    char *defs = spawn_capture(cpp, "#include <sys/syscall.h>\n", -1, 0, &status);
    if (!defs || status != 0) { fprintf(stderr, "시스템 콜 번호표를 읽지 못했습니다(%s -dM -E)\n", cpp[0]); return 1; }
    list_t nr = { 0 };
    for (char *line = strtok(defs, "\n"); line; line = strtok(NULL, "\n")) {
        char name[128];
        if (sc_nr_name(line, name, sizeof name)) list_add(&nr, name);
    }
    list_sort_unique(&nr);

    /* 목적 파일이 밖에서 가져다 쓰는 이름 */
    if (nftw(b, add_obj, 16, FTW_PHYS) != 0) { fprintf(stderr, "%s 를 다 읽지 못했습니다\n", b); return 1; }
    list_t used = { 0 };
    if (objs.n > 0) {
        char **nm = calloc(objs.n + 3, sizeof *nm);
        if (!nm) return 1;
        nm[0] = "nm";
        nm[1] = "-u";
        for (size_t i = 0; i < objs.n; i++) nm[i + 2] = objs.v[i];
        int null = open("/dev/null", O_WRONLY);     /* nm의 알림(기호가 없는 파일 등)은 버린다 */
        char *syms = spawn_capture(nm, NULL, null, 0, &status);
        if (!syms) { fprintf(stderr, "nm 을 띄우지 못했습니다\n"); return 1; }
        for (char *line = strtok(syms, "\n"); line; line = strtok(NULL, "\n")) {
            char *last = NULL, *save;       /* 줄의 마지막 칸 */
            for (char *t = strtok_r(line, " \t", &save); t; t = strtok_r(NULL, " \t", &save)) last = t;
            if (!last) continue;
            char name[256];
            sc_normalize(last, name, sizeof name);
            list_add(&used, name);
        }
        free(syms);
        free(nm);
        close(null);
    }
    list_sort_unique(&used);
    free(defs);

    /* 둘 다에 있는 것. syslog(3)과 exit(3)은 libc 함수로, 같은 이름의 커널 시스템 콜을 부르지 않으므로 세지 않는다 */
    size_t len = 1, count = 0;
    for (size_t i = 0; i < used.n; i++) len += strlen(used.v[i]) + 1;
    char *joined = malloc(len);
    if (!joined) return 1;
    char *end = joined;
    *end = '\0';
    for (size_t i = 0; i < used.n; i++) {
        const char *s = used.v[i];
        if (!list_has(&nr, s) || strcmp(s, "syslog") == 0 || strcmp(s, "exit") == 0) continue;
        end += sprintf(end, "%s ", s);
        count++;
    }
    char *folded = sc_fold(joined, 100);
    if (!folded) return 1;
    printf("시스템 콜 %zu종 (%s 의 목적 파일에서 센 값. tests/, tools/ 제외)\n%s\n", count, b, folded);
    free(folded);
    free(joined);
    list_free(&nr);
    list_free(&used);
    list_free(&objs);
    return 0;
}

#endif
