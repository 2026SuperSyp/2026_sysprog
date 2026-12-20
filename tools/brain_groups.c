/* 진짜 뇌의 뉴런 집단 목록(brain_groups.txt)과 뉴런 위치(brain_map.bin)를 원본 표에서 만든다. 몇 초 걸린다.
 *   build/dev/brain_groups <원본 폴더> <결과 폴더>              만든다
 *   build/dev/brain_groups <원본 폴더> <결과 폴더> --if-stale   집단 목록에 빠진 집단이 있을 때만 만든다(make brain-check)
 *
 * 원본 폴더에 있어야 하는 것(make brain-data가 받는다)
 *   Completeness_783.csv   뉴런 목록. 머리줄 다음의 줄 순서가 뉴런 번호다(빈 줄은 세지 않는다). 첫 칸이 뉴런의 root_id
 *   annotations.tsv        세포 유형 표(flywire_annotations). 탭으로 나눈 표이고 칸의 자리는 머리줄로 찾는다.
 *                          따옴표로 싼 칸은 안에 탭과 줄바꿈이 있을 수 있고 ""는 따옴표 하나다
 * 만드는 것
 *   brain_groups.txt   게임이 쓰는 뉴런 집단. 한 줄에 "이름 개수 번호 번호 ..."(번호는 작은 순서, 겹치지 않음).
 *                      어느 집단을 어떻게 고르는지는 brain/brain_groups.h의 표에 있다
 *   brain_map.bin      뉴런의 위치(앞에서 본 모습). 뉴런마다 2바이트: 가로(0~255), 세로(0~254).
 *                      가로세로를 같은 비율로 줄이고 소수점 아래는 버린다. 위치를 모르는 뉴런은 둘 다 255다
 * 결과 파일은 임시 파일에 다 쓴 뒤 이름을 바꿔 넣는다. 도중에 실패하면 원래 파일이 그대로 남는다.
 * 종료 코드: 0 성공(또는 --if-stale에서 할 일 없음), 1 원본이 없거나 잘못됨, 2 쓰는 법이 틀림 */
#include "brain/brain_groups.h"

#include <errno.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static FILE *bg_out, *bg_err;           /* 알림과 오류를 적는 곳. 검사에서는 /dev/null로 바꾼다 */

/* ---- 파일 ------------------------------------------------------------------ */

/* 파일 전체를 읽는다. 끝에 '\0'을 하나 붙인다. 실패하면 NULL */
static char *read_all(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    size_t cap = 1 << 16, n = 0;
    char *buf = malloc(cap);
    for (size_t got; buf && (got = fread(buf + n, 1, cap - n - 1, f)) > 0;) {
        n += got;
        if (cap - n - 1 == 0) {
            char *more = realloc(buf, cap * 2);
            if (!more) { free(buf); buf = NULL; break; }
            buf = more;
            cap *= 2;
        }
    }
    int bad = ferror(f);
    fclose(f);
    if (!buf || bad) { free(buf); return NULL; }
    buf[n] = '\0';
    *len = n;
    return buf;
}

/* 임시 파일에 쓰고 이름을 바꿔 넣는다. 0이면 성공 */
static int write_file(const char *dir, const char *name, const void *data, size_t len)
{
    char path[1024], tmp[1100];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    if (!f) { fprintf(bg_err, "%s 를 쓸 수 없습니다: %s\n", tmp, strerror(errno)); return -1; }
    int ok = fwrite(data, 1, len, f) == len;
    ok = (fclose(f) == 0) && ok;
    if (!ok || rename(tmp, path) != 0) {
        fprintf(bg_err, "%s 를 쓸 수 없습니다: %s\n", path, strerror(errno));
        remove(tmp);
        return -1;
    }
    return 0;
}

/* ---- 탭으로 나눈 표 ---------------------------------------------------------- */

#define MAX_FIELDS 64

/* 한 줄(레코드)을 읽어 칸을 나눈다. 칸은 buf 안에서 제자리로 풀고 '\0'으로 끝낸다(따옴표를 벗긴 칸은 짧아지기만 한다).
 * 빈 줄이면 칸 수 0. 파일이 끝났으면 -1. 칸이 MAX_FIELDS보다 많으면 나머지는 버린다.
 * 읽는 법은 파이썬 csv 모듈(구분자 탭)과 같다: 따옴표는 칸의 맨 앞에 있을 때만 칸을 싸고, 싼 칸 안의 ""는 따옴표 하나,
 * 닫는 따옴표 뒤에 다른 글자가 오면 그대로 이어 붙인다. 줄 끝은 \n, \r\n, \r 어느 것이든 된다. */
static int next_record(char **pos, char *end, char *field[MAX_FIELDS])
{
    char *p = *pos;
    if (p >= end) return -1;
    if (*p == '\n' || *p == '\r') {                           /* 빈 줄 */
        p += (*p == '\r' && p + 1 < end && p[1] == '\n') ? 2 : 1;
        *pos = p;
        return 0;
    }
    int n = 0;
    for (;;) {
        char *w = p;                                          /* 이 칸을 풀어 쓰는 자리 */
        if (n < MAX_FIELDS) field[n] = w;
        n++;
        int quoted = p < end && *p == '"';
        if (quoted) p++;
        for (;;) {
            if (p >= end) break;
            char c = *p;
            if (quoted) {
                if (c == '"') {
                    if (p + 1 < end && p[1] == '"') { *w++ = '"'; p += 2; continue; }
                    quoted = 0; p++; continue;                /* 닫는 따옴표 */
                }
                *w++ = c; p++; continue;
            }
            if (c == '\t' || c == '\n' || c == '\r') break;
            *w++ = c; p++;
        }
        char stop = p < end ? *p : '\n';
        *w = '\0';                                            /* 구분자 자리 이하라 넘치지 않는다 */
        if (stop == '\t') { p++; continue; }
        if (p < end) p += (stop == '\r' && p + 1 < end && p[1] == '\n') ? 2 : 1;
        break;
    }
    *pos = p;
    return n < MAX_FIELDS ? n : MAX_FIELDS;
}

/* ---- 뉴런 번호 --------------------------------------------------------------- */

typedef struct { int64_t id; uint32_t index; } neuron_t;

static int by_id(const void *a, const void *b)
{
    const neuron_t *x = a, *y = b;
    if (x->id != y->id) return x->id < y->id ? -1 : 1;
    return x->index < y->index ? -1 : (x->index > y->index);
}

/* 숫자 하나로 된 글자면 1. 앞뒤의 빈칸은 허용한다 */
static int parse_id(const char *s, int64_t *out)
{
    char *e;
    errno = 0;
    long long v = strtoll(s, &e, 10);
    if (e == s || errno) return 0;
    while (*e == ' ') e++;
    if (*e) return 0;
    *out = v;
    return 1;
}

/* 뉴런 목록을 읽어 root_id 순서로 정렬한 표를 만든다. 뉴런 수를 돌려준다. 실패하면 -1 */
static long read_neurons(const char *path, neuron_t **out)
{
    size_t len;
    char *buf = read_all(path, &len);
    if (!buf) { fprintf(bg_err, "%s 를 읽을 수 없습니다\n", path); return -1; }
    size_t cap = 1024, n = 0;
    neuron_t *t = malloc(sizeof *t * cap);
    char *line = strchr(buf, '\n');                           /* 머리줄은 건너뛴다 */
    long line_no = 1;
    while (t && line && *++line) {
        line_no++;
        char *nl = strchr(line, '\n');
        if (nl) *nl = '\0';
        if (*line) {
            char *comma = strchr(line, ',');
            if (comma) *comma = '\0';
            size_t l = strlen(line);
            if (l && line[l - 1] == '\r') line[l - 1] = '\0';
            int64_t id;
            if (!parse_id(line, &id)) {
                fprintf(bg_err, "%s 의 %ld째 줄의 뉴런 번호가 숫자가 아닙니다: %s\n", path, line_no, line);
                free(t); free(buf);
                return -1;
            }
            if (n == cap) {
                neuron_t *more = realloc(t, sizeof *t * cap * 2);
                if (!more) { free(t); t = NULL; break; }
                t = more;
                cap *= 2;
            }
            t[n] = (neuron_t){ id, (uint32_t)n };
            n++;
        }
        if (!nl) break;
        line = nl;
    }
    free(buf);
    if (!t) { fprintf(bg_err, "메모리가 모자랍니다\n"); return -1; }
    if (n == 0) { fprintf(bg_err, "%s 에 뉴런이 없습니다\n", path); free(t); return -1; }
    qsort(t, n, sizeof *t, by_id);
    *out = t;
    return (long)n;
}

/* root_id의 뉴런 번호. 목록에 없으면 -1. 같은 root_id가 여러 줄이면 뒤의 줄(파이썬 dict와 같다) */
static long index_of(const neuron_t *t, long n, int64_t id)
{
    long lo = 0, hi = n;                                      /* id보다 큰 첫 자리를 찾는다 */
    while (lo < hi) {
        long mid = lo + (hi - lo) / 2;
        if (t[mid].id <= id) lo = mid + 1; else hi = mid;
    }
    return lo > 0 && t[lo - 1].id == id ? (long)t[lo - 1].index : -1;
}

/* ---- 집단 ------------------------------------------------------------------ */

typedef struct { uint32_t *v; size_t n, cap; } list_t;

static int push(list_t *l, uint32_t v)
{
    if (l->n == l->cap) {
        size_t cap = l->cap ? l->cap * 2 : 16;
        uint32_t *more = realloc(l->v, sizeof *more * cap);
        if (!more) return -1;
        l->v = more;
        l->cap = cap;
    }
    l->v[l->n++] = v;
    return 0;
}

static int by_u32(const void *a, const void *b)
{
    uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
    return x < y ? -1 : (x > y);
}

static int one_of(const char *s, const char *const values[BG_VALUES])
{
    for (int k = 0; k < BG_VALUES && values[k]; k++) if (!strcmp(s, values[k])) return 1;
    return 0;
}

/* 세포 유형 표의 한 줄이 그 집단에 드는가 */
static int in_group(const brain_group_def_t *d, const char *type, const char *hemi, const char *cls, const char *subcls,
                    const char *side)
{
    int hit = d->by == BG_TYPE ? (one_of(type, d->values) || one_of(hemi, d->values))
                               : (!strcmp(cls, "gustatory") && one_of(subcls, d->values));
    if (d->side == BG_LEFT)  hit = hit && !strcmp(side, "left");
    if (d->side == BG_RIGHT) hit = hit && !strcmp(side, "right");
    return hit;
}

/* ---- 만들기 ------------------------------------------------------------------ */

enum { C_ROOT, C_X, C_Y, C_CLASS, C_SUBCLASS, C_TYPE, C_HEMI, C_SIDE, N_COLS };
static const char *const COLUMN[N_COLS] = { "root_id", "pos_x", "pos_y", "cell_class", "cell_sub_class", "cell_type",
                                            "hemibrain_type", "side" };

static int bg_make(const char *src, const char *dst)
{
    char path[1024];
    neuron_t *neurons = NULL;
    snprintf(path, sizeof path, "%s/Completeness_783.csv", src);
    long n = read_neurons(path, &neurons);
    if (n < 0) return -1;

    snprintf(path, sizeof path, "%s/annotations.tsv", src);
    size_t len;
    char *buf = read_all(path, &len);
    if (!buf) { fprintf(bg_err, "%s 를 읽을 수 없습니다\n", path); free(neurons); return -1; }

    int rc = -1;
    list_t members[BRAIN_GROUP_DEFS];
    memset(members, 0, sizeof members);
    double *xy = malloc(sizeof(double) * 2 * (size_t)n);
    unsigned char *map = malloc(2 * (size_t)n);
    char *out = NULL;
    if (!xy || !map) { fprintf(bg_err, "메모리가 모자랍니다\n"); goto done; }
    for (long i = 0; i < 2 * n; i++) xy[i] = NAN;

    /* 머리줄에서 칸의 자리를 찾는다 */
    char *p = buf, *end = buf + len, *f[MAX_FIELDS];
    int nf, col[N_COLS];
    while ((nf = next_record(&p, end, f)) == 0) {}
    for (int c = 0; c < N_COLS; c++) {
        col[c] = -1;
        for (int k = 0; k < nf; k++) if (!strcmp(f[k], COLUMN[c])) { col[c] = k; break; }
        if (col[c] < 0) { fprintf(bg_err, "%s 의 머리줄에 %s 칸이 없습니다\n", path, COLUMN[c]); goto done; }
    }

    /* 한 줄씩: 뉴런 목록에 있는 뉴런이면 위치를 적고 집단을 고른다. 모자란 칸은 빈 칸으로 본다 */
    while ((nf = next_record(&p, end, f)) >= 0) {
        if (nf == 0) continue;
        const char *v[N_COLS];
        for (int c = 0; c < N_COLS; c++) v[c] = col[c] < nf ? f[col[c]] : "";
        int64_t id;
        long i;
        if (!parse_id(v[C_ROOT], &id) || (i = index_of(neurons, n, id)) < 0) continue;
        if (*v[C_X] && *v[C_Y]) {
            xy[2 * i] = strtod(v[C_X], NULL);
            xy[2 * i + 1] = strtod(v[C_Y], NULL);
        }
        for (int g = 0; g < BRAIN_GROUP_DEFS; g++)
            if (in_group(&brain_group_defs[g], v[C_TYPE], v[C_HEMI], v[C_CLASS], v[C_SUBCLASS], v[C_SIDE]) &&
                push(&members[g], (uint32_t)i) != 0) { fprintf(bg_err, "메모리가 모자랍니다\n"); goto done; }
    }

    /* 위치: 아는 뉴런들의 가장 왼쪽, 가장 위를 0으로 하고 가로 폭이 255가 되게 같은 비율로 줄인다 */
    double x0 = INFINITY, y0 = INFINITY, x1 = -INFINITY;
    long known = 0;
    for (long i = 0; i < n; i++) {
        if (isnan(xy[2 * i])) continue;
        known++;
        if (xy[2 * i] < x0) x0 = xy[2 * i];
        if (xy[2 * i] > x1) x1 = xy[2 * i];
        if (xy[2 * i + 1] < y0) y0 = xy[2 * i + 1];
    }
    if (known == 0) { fprintf(bg_err, "%s 에 위치를 아는 뉴런이 없습니다\n", path); goto done; }
    double scale = 255.0 / (x1 - x0);
    int y_max = 0;
    for (long i = 0; i < n; i++) {
        if (isnan(xy[2 * i])) { map[2 * i] = map[2 * i + 1] = 255; continue; }
        double x = (xy[2 * i] - x0) * scale, y = (xy[2 * i + 1] - y0) * scale;
        map[2 * i]     = (unsigned char)(x < 0.0 ? 0.0 : (x > 255.0 ? 255.0 : x));
        map[2 * i + 1] = (unsigned char)(y < 0.0 ? 0.0 : (y > 254.0 ? 254.0 : y));
        if (map[2 * i + 1] > y_max) y_max = map[2 * i + 1];
    }

    /* 집단 목록: 번호를 작은 순서로, 겹친 것은 하나로 */
    size_t cap = 4096, used = 0;
    for (int g = 0; g < BRAIN_GROUP_DEFS; g++) cap += 12 * members[g].n;
    out = malloc(cap);
    if (!out) { fprintf(bg_err, "메모리가 모자랍니다\n"); goto done; }
    /* 화면에는 한 줄로 줄여 적는다. 집단마다의 뉴런 수는 환경 변수 BRAIN_GROUPS_VERBOSE=1 일 때만 */
    const char *vb = getenv("BRAIN_GROUPS_VERBOSE");
    int verbose = vb && vb[0] && strcmp(vb, "0") != 0, empty = 0;
    size_t in_groups = 0;
    for (int g = 0; g < BRAIN_GROUP_DEFS; g++) {
        list_t *m = &members[g];
        if (m->n) qsort(m->v, m->n, sizeof *m->v, by_u32);
        size_t k = 0;
        for (size_t j = 0; j < m->n; j++) if (k == 0 || m->v[j] != m->v[k - 1]) m->v[k++] = m->v[j];
        m->n = k;
        used += (size_t)snprintf(out + used, cap - used, "%s %zu", brain_group_defs[g].name, m->n);
        for (size_t j = 0; j < m->n; j++) used += (size_t)snprintf(out + used, cap - used, " %u", m->v[j]);
        used += (size_t)snprintf(out + used, cap - used, "\n");
        if (verbose) fprintf(bg_out, "%-12s %zu개\n", brain_group_defs[g].name, m->n);
        in_groups += m->n;
        empty += m->n == 0;
    }
    fprintf(bg_out, "뉴런 %ld개(위치를 아는 뉴런 %ld개), 뉴런 집단 %d개(집단에 든 뉴런 %zu개%s)%s\n", n, known, BRAIN_GROUP_DEFS,
            in_groups, empty ? ", 빈 집단이 있음" : "", verbose ? "" : ". 집단마다 보려면 BRAIN_GROUPS_VERBOSE=1");
    if (verbose) fprintf(bg_out, "세로 최댓값 %d\n", y_max);

    if (write_file(dst, "brain_map.bin", map, 2 * (size_t)n) != 0) goto done;
    if (write_file(dst, "brain_groups.txt", out, used) != 0) goto done;
    rc = 0;
done:
    for (int g = 0; g < BRAIN_GROUP_DEFS; g++) free(members[g].v);
    free(out);
    free(map);
    free(xy);
    free(buf);
    free(neurons);
    return rc;
}

/* 집단 목록 파일에 없는 집단(표 기준)의 수. 처음 빠진 집단의 이름은 *first. 파일이 없으면 전부 빠진 것이다 */
static int bg_missing(const char *groups_path, const char **first)
{
    size_t len = 0;
    char *buf = read_all(groups_path, &len);
    int missing = 0;
    *first = NULL;
    for (int g = 0; g < BRAIN_GROUP_DEFS; g++) {
        const char *name = brain_group_defs[g].name;
        size_t l = strlen(name);
        int found = 0;
        for (char *line = buf; line && *line && !found;) {
            found = !strncmp(line, name, l) && (line[l] == ' ' || line[l] == '\n' || line[l] == '\0');
            line = strchr(line, '\n');
            if (line) line++;
        }
        if (!found) { if (!missing) *first = name; missing++; }
    }
    free(buf);
    return missing;
}

static int bg_run(int argc, char **argv)
{
    if (!bg_out) bg_out = stdout;
    if (!bg_err) bg_err = stderr;
    int if_stale = argc == 4 && !strcmp(argv[3], "--if-stale");
    if (argc != 3 && !if_stale) {
        fprintf(bg_err, "쓰는 법: %s <원본 폴더 data/raw> <결과 폴더 data> [--if-stale]\n", argc > 0 ? argv[0] : "brain_groups");
        return 2;
    }
    const char *src = argv[1], *dst = argv[2];
    char path[1024];
    snprintf(path, sizeof path, "%s/brain_groups.txt", dst);
    const char *first;
    int missing = bg_missing(path, &first);
    if (if_stale && missing == 0) return 0;
    if (if_stale)
        fprintf(bg_out, "뇌 자료의 뉴런 집단 목록이 옛것입니다(빠진 집단 %d개: %s 등). 다시 만듭니다\n", missing, first);
    static const char *const need[] = { "Completeness_783.csv", "annotations.tsv" };
    for (int k = 0; k < 2; k++) {
        snprintf(path, sizeof path, "%s/%s", src, need[k]);
        FILE *f = fopen(path, "rb");
        if (!f) {
            fprintf(bg_err, "%s 이 없습니다. 먼저 make brain-data 로 자료를 받아야 합니다(약 126MB)\n", path);
            return 1;
        }
        fclose(f);
    }
    if (bg_make(src, dst) != 0) return 1;
    fprintf(bg_out, "%s/brain_groups.txt, %s/brain_map.bin 을 만들었습니다\n", dst, dst);
    return 0;
}

#ifndef BRAIN_GROUPS_NO_MAIN
int main(int argc, char **argv)
{
    return bg_run(argc, argv);
}
#endif
