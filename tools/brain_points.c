/* 진행 화면의 입체 뇌(ui/brain3d.c)가 쓰는 점 자료(ui/assets/brain_points.bin)를 원본 표에서 만든다. 몇 초 걸린다.
 *   build/dev/brain_points <원본 폴더 data/raw> <결과 파일 ui/assets/brain_points.bin>
 *
 * 원본(make brain-data가 받는다): Completeness_783.csv(뉴런 번호의 차례), annotations.tsv(뉴런의 위치 pos_x, pos_y, pos_z와
 * 세포 유형). 읽는 법과 집단을 고르는 법은 tools/brain_groups.c와 같다(그 파일을 그대로 가져다 쓴다).
 *
 * 고르는 뉴런: 위치를 아는 뉴런을 번호 차례로 네 개에 하나, 그리고 게임이 쓰는 집단(brain/brain_groups.h)의 뉴런은 모두.
 * 위치: 가로(pos_x)와 세로(pos_y)는 data/brain_map.bin과 같은 단위다(위치를 아는 뉴런의 가장 왼쪽, 가장 위가 0이고 가로 폭이
 * 255가 되게 같은 비율로 줄이고 소수점 아래는 버린다. 세로는 254까지). 깊이(pos_z)는 원본에서 한 칸이 가로세로의 10배라
 * (40nm 대 4nm) 10배 해서 같은 비율로 줄이고 가장 앞(가장 작은 값)이 0이다. 그래서 세 축이 같은 비율이다.
 *
 * 파일 형식(숫자는 리틀 엔디언)
 *   머리 16바이트  "SSPB", 버전(1바이트, 1)과 0 세 바이트, 점의 수 N(4바이트), 집단 중심의 수 M(2바이트), 0 두 바이트
 *   점             N개 x 4바이트: 가로, 세로, 깊이(각 0~255), 집단(brain.h의 BR_* 번호 + 1, 집단 밖이면 0)
 *   집단 중심      M개 x 4바이트: 집단(BR_* 번호), 그 집단 뉴런들의 가로, 세로, 깊이의 평균(소수점 아래는 버림)
 * 종료 코드: 0 성공, 1 원본이 없거나 잘못됨, 2 쓰는 법이 틀림 */
#define BRAIN_GROUPS_NO_MAIN
#include "tools/brain_groups.c"

#define EVERY 4                  /* 번호 차례로 몇 개에 하나를 고르는가 */

static int bp_make(const char *src, const char *dst)
{
    char path[1024];
    neuron_t *neurons = NULL;
    snprintf(path, sizeof path, "%s/Completeness_783.csv", src);
    long n = read_neurons(path, &neurons);
    if (n < 0) return -1;
    snprintf(path, sizeof path, "%s/annotations.tsv", src);
    size_t len;
    char *buf = read_all(path, &len);
    if (!buf) { fprintf(stderr, "%s 를 읽을 수 없습니다\n", path); free(neurons); return -1; }

    int rc = -1;
    double *xyz = malloc(sizeof(double) * 3 * (size_t)n);
    unsigned char *grp = calloc((size_t)n, 1);
    unsigned char *out = NULL;
    if (!xyz || !grp) { fprintf(stderr, "메모리가 모자랍니다\n"); goto done; }
    for (long i = 0; i < 3 * n; i++) xyz[i] = NAN;

    enum { P_ROOT, P_X, P_Y, P_Z, P_CLASS, P_SUBCLASS, P_TYPE, P_HEMI, P_SIDE, P_COLS };
    static const char *const name[P_COLS] = { "root_id", "pos_x", "pos_y", "pos_z", "cell_class", "cell_sub_class", "cell_type",
                                             "hemibrain_type", "side" };
    char *p = buf, *end = buf + len, *f[MAX_FIELDS];
    int nf, col[P_COLS];
    while ((nf = next_record(&p, end, f)) == 0) {}
    for (int c = 0; c < P_COLS; c++) {
        col[c] = -1;
        for (int k = 0; k < nf; k++) if (!strcmp(f[k], name[c])) { col[c] = k; break; }
        if (col[c] < 0) { fprintf(stderr, "%s 의 머리줄에 %s 칸이 없습니다\n", path, name[c]); goto done; }
    }
    while ((nf = next_record(&p, end, f)) >= 0) {
        if (nf == 0) continue;
        const char *v[P_COLS];
        for (int c = 0; c < P_COLS; c++) v[c] = col[c] < nf ? f[col[c]] : "";
        int64_t id;
        long i;
        if (!parse_id(v[P_ROOT], &id) || (i = index_of(neurons, n, id)) < 0) continue;
        if (*v[P_X] && *v[P_Y] && *v[P_Z]) {
            xyz[3 * i] = strtod(v[P_X], NULL);
            xyz[3 * i + 1] = strtod(v[P_Y], NULL);
            xyz[3 * i + 2] = strtod(v[P_Z], NULL) * 10.0;
        }
        for (int g = 0; g < BRAIN_GROUP_DEFS && !grp[i]; g++)
            if (in_group(&brain_group_defs[g], v[P_TYPE], v[P_HEMI], v[P_CLASS], v[P_SUBCLASS], v[P_SIDE]))
                grp[i] = (unsigned char)(brain_group_defs[g].group + 1);
    }

    double x0 = INFINITY, y0 = INFINITY, z0 = INFINITY, x1 = -INFINITY;
    long known = 0;
    for (long i = 0; i < n; i++) {
        if (isnan(xyz[3 * i])) continue;
        known++;
        if (xyz[3 * i] < x0) x0 = xyz[3 * i];
        if (xyz[3 * i] > x1) x1 = xyz[3 * i];
        if (xyz[3 * i + 1] < y0) y0 = xyz[3 * i + 1];
        if (xyz[3 * i + 2] < z0) z0 = xyz[3 * i + 2];
    }
    if (known == 0) { fprintf(stderr, "%s 에 위치를 아는 뉴런이 없습니다\n", path); goto done; }
    double scale = 255.0 / (x1 - x0);
    out = malloc(16 + 4 * (size_t)n + 4 * BRAIN_GROUP_COUNT);
    if (!out) { fprintf(stderr, "메모리가 모자랍니다\n"); goto done; }
    uint32_t np = 0;
    double sum[BRAIN_GROUP_COUNT][3] = { { 0 } };
    long cnt[BRAIN_GROUP_COUNT] = { 0 };
    for (long i = 0; i < n; i++) {
        if (isnan(xyz[3 * i])) continue;
        double x = (xyz[3 * i] - x0) * scale, y = (xyz[3 * i + 1] - y0) * scale, z = (xyz[3 * i + 2] - z0) * scale;
        unsigned char q[4] = { (unsigned char)(x < 0.0 ? 0.0 : (x > 255.0 ? 255.0 : x)),
                               (unsigned char)(y < 0.0 ? 0.0 : (y > 254.0 ? 254.0 : y)),
                               (unsigned char)(z < 0.0 ? 0.0 : (z > 255.0 ? 255.0 : z)), grp[i] };
        if (grp[i]) {
            int g = grp[i] - 1;
            sum[g][0] += q[0]; sum[g][1] += q[1]; sum[g][2] += q[2];
            cnt[g]++;
        }
        if (i % EVERY != 0 && !grp[i]) continue;
        memcpy(out + 16 + 4 * (size_t)np, q, 4);
        np++;
    }
    uint16_t nc = 0;
    size_t o = 16 + 4 * (size_t)np;
    for (int g = 0; g < BRAIN_GROUP_COUNT; g++) {
        if (!cnt[g]) continue;
        out[o++] = (unsigned char)g;
        for (int a = 0; a < 3; a++) out[o++] = (unsigned char)(sum[g][a] / (double)cnt[g]);
        nc++;
    }
    memcpy(out, "SSPB", 4);
    out[4] = 1; out[5] = out[6] = out[7] = 0;
    memcpy(out + 8, &np, 4);
    memcpy(out + 12, &nc, 2);
    out[14] = out[15] = 0;
    FILE *fo = fopen(dst, "wb");
    if (!fo || fwrite(out, 1, o, fo) != o) { fprintf(stderr, "%s 를 쓸 수 없습니다\n", dst); if (fo) fclose(fo); goto done; }
    if (fclose(fo) != 0) goto done;
    int ymax = 0, zmax = 0;
    for (uint32_t k = 0; k < np; k++) {
        if (out[16 + 4 * (size_t)k + 1] > ymax) ymax = out[16 + 4 * (size_t)k + 1];
        if (out[16 + 4 * (size_t)k + 2] > zmax) zmax = out[16 + 4 * (size_t)k + 2];
    }
    printf("뉴런 %ld개(위치를 아는 것 %ld개)에서 점 %u개, 집단 중심 %u개. 세로 최댓값 %d, 깊이 최댓값 %d -> %s (%zu바이트)\n", n, known,
           np, nc, ymax, zmax, dst, o);
    rc = 0;
done:
    free(out);
    free(grp);
    free(xyz);
    free(buf);
    free(neurons);
    return rc;
}

int main(int argc, char **argv)
{
    bg_out = stdout;
    bg_err = stderr;
    (void)bg_run;                /* 가져온 파일의 실행 부분은 쓰지 않는다 */
    if (argc != 3) {
        fprintf(stderr, "쓰는 법: %s <원본 폴더 data/raw> <결과 파일 ui/assets/brain_points.bin>\n", argc > 0 ? argv[0] : "brain_points");
        return 2;
    }
    return bp_make(argv[1], argv[2]) != 0 ? 1 : 0;
}
