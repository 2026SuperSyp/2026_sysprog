/* 대조 실험: 진짜 배선과 섞은 배선에 같은 자극을 넣고 반응을 나란히 보여 준다(make brain-compare).
 *   build/dev/brain_compare [진짜 뇌 폴더] [섞은 뇌 폴더 ...]     기본: data data/shuffled
 * 섞은 뇌 폴더에 brain.bin이 없으면 씨앗 1로 만든다. 자극을 넣는 일은 같은 폴더의 brainprobe(tools/brainprobe.c)를
 * 폴더마다 띄워서 하고(tools/spawn.h), 그 출력을 build/logs/brainprobe_<번호>.txt 에 남긴 뒤 칸을 맞춰 나란히 찍는다.
 * 숫자는 뉴런 하나의 초당 발화 수다. 섞은 뇌는 게임에도 붙일 수 있다(BRAIN=shuffled, core/stage_main.c).
 *
 * 섞는 방법
 *   모든 연결의 "받는 뉴런" 칸을 전체에서 한꺼번에 섞는다. 보내는 뉴런과 세기는 제자리에 둔다.
 *   그 뒤 자기 자신에게 가는 연결과 같은 쌍이 겹친 연결은 다른 연결과 받는 뉴런을 맞바꿔 없앤다.
 *   난수는 SplitMix64(Steele 등 2014)를 씨앗과 갈래 번호로 직접 계산하고, 같은 값끼리는 앞 번호를 앞에 두고 줄 세운다.
 *   그래서 같은 씨앗이면 어느 컴퓨터에서나 같은 파일이 나온다. 씨앗은 1 이상이고 머리말의 마지막 칸에 적는다(진짜 배선은 0).
 * 그대로인 것: 뉴런 수와 번호(그래서 brain_groups.txt와 brain_map.bin은 복사해서 그대로 쓴다), 연결 수,
 *   뉴런마다 보내는 연결 수와 받는 연결 수, 뉴런마다 보내는 세기들
 * 달라지는 것: 누가 누구에게 보내는가, 뉴런마다 받는 세기의 합(흥분과 억제의 균형), 가까운 뉴런끼리 묶이는 구조
 * 배선 파일의 형식(brain/lif.c의 lif_open): 머리말 24바이트("SSPBRAIN", 판 1, 뉴런 수, 연결 수, 섞은 씨앗),
 *   줄 시작 위치(뉴런 수 + 1개, 4바이트씩), 받는 뉴런(연결 수만큼 4바이트씩), 세기(연결 수만큼 2바이트씩). 리틀 엔디언
 * 종료 코드: 0 성공, 1 실패, 2 진짜 뇌의 자료가 없음 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- 섞기 ------------------------------------------------------------------ */

#define BC_STEP 0x9E3779B97F4A7C15ULL

static uint64_t bc_mix(uint64_t z)
{
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

/* 씨앗 seed, 갈래 stream의 i번째 64비트 난수 */
static uint64_t bc_rand64(uint64_t seed, uint64_t stream, uint64_t i)
{
    uint64_t start = bc_mix(seed * BC_STEP + stream);
    return bc_mix(start + (i + 1) * BC_STEP);
}

typedef struct { uint64_t key; uint32_t idx; } bc_kv_t;

/* 값이 같으면 앞 번호가 앞에 오게 줄 세운다 */
static int bc_kv_cmp(const void *a, const void *b)
{
    const bc_kv_t *x = a, *y = b;
    if (x->key != y->key) return x->key < y->key ? -1 : 1;
    return (x->idx > y->idx) - (x->idx < y->idx);
}

/* 고칠 연결: 자기 자신에게 가는 연결과, 같은 (보내는 뉴런, 받는 뉴런) 쌍의 두 번째부터. 번호가 작은 순서로 bad에 담고 개수를 돌려준다 */
static uint32_t bc_bad_edges(uint32_t n, const uint32_t *pre, const uint32_t *post, uint32_t m,
                             bc_kv_t *kv, uint8_t *mark, uint32_t *bad)
{
    for (uint32_t e = 0; e < m; e++) {
        kv[e].key = (uint64_t)pre[e] * n + post[e];
        kv[e].idx = e;
        mark[e] = pre[e] == post[e];
    }
    qsort(kv, m, sizeof *kv, bc_kv_cmp);
    for (uint32_t e = 1; e < m; e++)
        if (kv[e].key == kv[e - 1].key) mark[kv[e].idx] = 1;
    uint32_t nb = 0;
    for (uint32_t e = 0; e < m; e++)
        if (mark[e]) bad[nb++] = e;
    return nb;
}

/* 받는 뉴런 칸(post)을 섞어 out에 담는다. 0 성공, -1 메모리가 모자람이나 겹친 연결을 다 없애지 못함 */
static int bc_shuffle(uint32_t n, const uint32_t *row, const uint32_t *post, uint32_t m, uint64_t seed, uint32_t *out)
{
    uint32_t *pre = malloc(sizeof *pre * (m ? m : 1)), *bad = malloc(sizeof *bad * (m ? m : 1));
    bc_kv_t *kv = malloc(sizeof *kv * (m ? m : 1));
    uint8_t *mark = malloc(m ? m : 1), *chosen = calloc(m ? m : 1, 1);
    int ret = -1;
    if (!pre || !bad || !kv || !mark || !chosen) goto done;
    for (uint32_t i = 0; i < n; i++)
        for (uint32_t e = row[i]; e < row[i + 1]; e++) pre[e] = i;

    /* 전체를 한꺼번에 섞는다: 연결마다 난수를 하나씩 주고 그 순서로 줄 세운다 */
    for (uint32_t e = 0; e < m; e++) { kv[e].key = bc_rand64(seed, 0, e); kv[e].idx = e; }
    qsort(kv, m, sizeof *kv, bc_kv_cmp);
    for (uint32_t e = 0; e < m; e++) out[e] = post[kv[e].idx];

    for (uint64_t turn = 1; turn < 500; turn++) {
        uint32_t nb = bc_bad_edges(n, pre, out, m, kv, mark, bad);
        if (nb == 0) { ret = 0; goto done; }
        /* 고칠 연결마다 아무 연결이나 하나 고른다. 같은 연결이 여러 번 뽑히면 처음 뽑은 것만 쓴다(고른 연결의 번호 순서) */
        for (uint32_t j = 0; j < nb; j++) { kv[j].key = bc_rand64(seed, turn, j) % m; kv[j].idx = j; }
        qsort(kv, nb, sizeof *kv, bc_kv_cmp);
        uint32_t k = 0;
        for (uint32_t j = 0; j < nb; j++)
            if (j == 0 || kv[j].key != kv[j - 1].key) kv[k++] = kv[j];
        for (uint32_t j = 0; j < k; j++) chosen[bad[kv[j].idx]] = 1;
        /* 고른 연결이 이번에 고칠 연결이 아니면 받는 뉴런을 맞바꾼다. 받는 연결 수는 변하지 않는다 */
        for (uint32_t j = 0; j < k; j++) {
            uint32_t b = bad[kv[j].idx], o = (uint32_t)kv[j].key;
            if (chosen[o]) continue;
            uint32_t t = out[b]; out[b] = out[o]; out[o] = t;
        }
        for (uint32_t j = 0; j < k; j++) chosen[bad[kv[j].idx]] = 0;
    }
    fprintf(stderr, "겹친 연결을 다 없애지 못했습니다\n");
done:
    free(pre); free(bad); free(kv); free(mark); free(chosen);
    return ret;
}

/* ---- 표 -------------------------------------------------------------------- */

#define BC_ROWS  64
#define BC_FILES 8

/* brainprobe의 한 줄: 자극 이름, 반응 5개, |, 총 발화, 계산 뉴런, |, 틱 평균 ms, 최대 ms.
 * 자극 이름에 빈칸이 있어서 칸은 뒤에서부터 센다. 한글은 폭이 달라서 이름을 줄 끝에 둔다.
 * texts[f]는 brainprobe의 출력(앞의 두 줄은 머리), names[f]는 그 폴더 이름. 첫째가 진짜 배선이다 */
static void bc_table(int nf, const char *const *texts, const char *const *names, FILE *out)
{
    static char cell[BC_ROWS][BC_FILES][96], label[BC_ROWS][256];
    int rows = 0;
    memset(cell, 0, sizeof cell);
    for (int f = 0; f < nf && f < BC_FILES; f++) {
        const char *p = texts[f];
        for (int line = 1; *p; line++) {
            size_t len = strcspn(p, "\n");
            char buf[1024], *tok[64], *save;
            snprintf(buf, sizeof buf, "%.*s", (int)(len < sizeof buf ? len : sizeof buf - 1), p);
            p += len + (p[len] ? 1 : 0);
            int r = line - 3;
            if (r < 0 || r >= BC_ROWS) continue;
            int nt = 0;
            for (char *t = strtok_r(buf, " \t", &save); t && nt < 64; t = strtok_r(NULL, " \t", &save)) tok[nt++] = t;
            if (r + 1 > rows) rows = r + 1;
            label[r][0] = '\0';
            for (int i = 0; i < nt && (i == 0 || i < nt - 11); i++)
                snprintf(label[r] + strlen(label[r]), sizeof label[r] - strlen(label[r]), "%s%s", i ? " " : "", tok[i]);
            if (nt < 12) continue;
            snprintf(cell[r][f], sizeof cell[r][f], "%7.1f%7.1f%7.1f%7.1f%7.1f%9lld%7.2f%7.2f",
                     atof(tok[nt - 11]), atof(tok[nt - 10]), atof(tok[nt - 9]), atof(tok[nt - 8]), atof(tok[nt - 7]),
                     (long long)atof(tok[nt - 5]), atof(tok[nt - 2]), atof(tok[nt - 1]));
        }
    }
    for (int f = 0; f < nf; f++)
        fprintf(out, "%s%s %-47s", f ? " | " : "", f ? "섞은 배선:" : "진짜 배선:", names[f]);
    fprintf(out, "\n");
    for (int f = 0; f < nf; f++)
        fprintf(out, "%s   도주   왼쪽 오른쪽   후진   먹기   총발화   틱ms 최대ms", f ? " | " : "");
    fprintf(out, " | 자극(초당 발화 수)\n");
    for (int r = 0; r < rows; r++) {
        for (int f = 0; f < nf && f < BC_FILES; f++) fprintf(out, "%s%s", f ? " | " : "", cell[r][f]);
        fprintf(out, " | %s\n", label[r]);
    }
}

#ifndef BRAIN_COMPARE_NO_MAIN

#include "spawn.h"

#include <limits.h>
#include <sys/stat.h>

/* path 파일 전체를 읽는다. 실패하면 NULL */
static void *slurp(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    struct stat st;
    void *buf = fstat(fileno(f), &st) == 0 ? malloc((size_t)st.st_size + 1) : NULL;
    if (buf && fread(buf, 1, (size_t)st.st_size, f) != (size_t)st.st_size) { free(buf); buf = NULL; }
    fclose(f);
    if (buf) *len = (size_t)st.st_size;
    return buf;
}

static int spit(const char *path, const void *data, size_t len)
{
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    int ok = fwrite(data, 1, len, f) == len;
    return fclose(f) == 0 && ok ? 0 : -1;
}

static int copy_file(const char *from, const char *to)
{
    size_t len;
    void *buf = slurp(from, &len);
    int ret = buf ? spit(to, buf, len) : -1;
    free(buf);
    if (ret != 0) fprintf(stderr, "%s 를 %s 로 복사하지 못했습니다\n", from, to);
    return ret;
}

/* 진짜 뇌 폴더 src의 배선을 섞어 dst에 넣고, 뉴런 집단과 위치 파일을 복사한다. 0 성공 */
static int make_shuffled(const char *src, const char *dst, uint32_t seed)
{
    char a[PATH_MAX], b[PATH_MAX], path[PATH_MAX + 32];
    if (realpath(src, a) && realpath(dst, b) && strcmp(a, b) == 0) {
        fprintf(stderr, "결과 폴더가 원본 폴더와 같습니다. 진짜 배선을 덮어쓰게 되므로 멈춥니다.\n");
        return -1;
    }
    snprintf(path, sizeof path, "%s/brain.bin", src);
    size_t len;
    uint8_t *raw = slurp(path, &len);
    uint32_t head[4];
    if (!raw || len < 24 || memcmp(raw, "SSPBRAIN", 8) != 0 || (memcpy(head, raw + 8, 16), head[0] != 1)) {
        fprintf(stderr, "%s: 형식이 맞지 않습니다\n", path);
        free(raw);
        return -1;
    }
    uint32_t n = head[1], m = head[2];
    size_t need = 24 + 4 * ((size_t)n + 1) + 6 * (size_t)m;
    uint32_t *row = malloc(4 * ((size_t)n + 1)), *post = malloc(4 * (size_t)m + 4), *out = malloc(4 * (size_t)m + 4);
    int ret = -1;
    if (len != need || !row || !post || !out) { fprintf(stderr, "%s: 길이가 맞지 않습니다\n", path); goto done; }
    memcpy(row, raw + 24, 4 * ((size_t)n + 1));
    memcpy(post, raw + 24 + 4 * ((size_t)n + 1), 4 * (size_t)m);
    if (row[n] != m) { fprintf(stderr, "%s: 길이가 맞지 않습니다\n", path); goto done; }
    if (bc_shuffle(n, row, post, m, seed, out) != 0) goto done;

    /* 받는 뉴런 칸만 바꾸고 씨앗을 적는다. 나머지 바이트는 그대로다 */
    memcpy(raw + 24 + 4 * ((size_t)n + 1), out, 4 * (size_t)m);
    head[3] = seed;
    memcpy(raw + 8, head, 16);
    mkdir(dst, 0755);
    snprintf(path, sizeof path, "%s/brain.bin", dst);
    if (spit(path, raw, len) != 0) { fprintf(stderr, "%s 를 쓰지 못했습니다\n", path); goto done; }
    printf("섞은 배선: %s (씨앗 %u)\n", path, seed);
    ret = 0;
done:
    free(raw); free(row); free(post); free(out);
    return ret;
}

int main(int argc, char **argv)
{
    const char *real = argc > 1 && argv[1][0] ? argv[1] : "data";
    char def[PATH_MAX];
    snprintf(def, sizeof def, "%s/shuffled", real);
    int nd = argc > 2 ? argc - 1 : 2;
    if (nd > BC_FILES) { fprintf(stderr, "폴더는 %d개까지 봅니다\n", BC_FILES); return 1; }
    const char *dirs[BC_FILES];
    dirs[0] = real;
    for (int i = 1; i < nd; i++) dirs[i] = argc > 2 ? argv[i + 1] : def;

    char probe[4200];
    ssize_t n = readlink("/proc/self/exe", probe, sizeof probe - 16);
    char *slash = n > 0 ? (probe[n] = '\0', strrchr(probe, '/')) : NULL;
    if (!slash) { fprintf(stderr, "이 실행 파일의 자리를 알 수 없습니다\n"); return 1; }
    strcpy(slash + 1, "brainprobe");
    mkdir("build", 0755);
    mkdir("build/logs", 0755);

    char path[PATH_MAX + 32];
    struct stat st;
    snprintf(path, sizeof path, "%s/brain.bin", real);
    if (stat(path, &st) != 0 || st.st_size == 0) {
        printf("진짜 뇌의 자료가 없습니다. 먼저 make brain-data 를 실행하세요.\n");
        return 2;
    }

    const char *texts[BC_FILES];
    for (int k = 0; k < nd; k++) {
        const char *dir = dirs[k];
        snprintf(path, sizeof path, "%s/brain.bin", dir);
        if (stat(path, &st) != 0 || st.st_size == 0) {
            printf("%s 가 없어서 만듭니다(씨앗 1).\n", dir);
            if (make_shuffled(real, dir, 1) != 0) return 1;
        }
        /* 집단과 위치 파일은 진짜 뇌의 것과 같아야 비교가 된다. 섞은 폴더의 것을 매번 다시 맞춘다 */
        if (strcmp(dir, real) != 0) {
            static const char *const same[] = { "brain_groups.txt", "brain_map.bin" };
            for (int i = 0; i < 2; i++) {
                char from[PATH_MAX + 32], to[PATH_MAX + 32];
                snprintf(from, sizeof from, "%s/%s", real, same[i]);
                snprintf(to, sizeof to, "%s/%s", dir, same[i]);
                if (copy_file(from, to) != 0) return 1;
            }
        }
        char *args[] = { probe, (char *)dir, NULL };
        int status;
        char *text = spawn_capture(args, NULL, -1, 0, &status);
        snprintf(path, sizeof path, "build/logs/brainprobe_%d.txt", k);
        if (text) spit(path, text, strlen(text));
        if (!text || status != 0) return 1;
        texts[k] = text;
    }
    bc_table(nd, texts, dirs, stdout);
    for (int k = 0; k < nd; k++) free((char *)texts[k]);
    return 0;
}

#endif
