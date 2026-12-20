/* 진짜 뇌에 필요한 자료를 받아서 data/ 아래에 준비한다(make brain-data). 한 번만 돌리면 된다(약 126MB를 받는다).
 *   build/dev/brain_data
 * 하는 일
 *   1. 원본 표 두 개를 원래 주소에서 data/raw/ 에 받는다: 뉴런 목록(Completeness_783.csv, 3MB),
 *      세포 유형 표(annotations.tsv, 32MB). 이미 받아 둔 것은 다시 받지 않는다
 *   2. 같은 폴더의 brain_groups(tools/brain_groups.c)가 그 둘로 data/brain_groups.txt(뉴런 집단)와
 *      data/brain_map.bin(뉴런 위치)을 만든다
 *   3. data/brain.bin(배선, 91MB)을 이 저장소의 Release에서 받고 sha256을 맞춰 본다. 맞지 않으면 지우고 실패한다.
 *      이미 맞는 파일이 있으면 다시 받지 않는다. 이 파일은 원본 배선 표(Shiu 등 2024의 Connectivity_783.parquet)를
 *      게임이 읽는 형식(brain/lif.c의 lif_open)으로 한 번 바꿔 Release에 올려 둔 것이다
 * 받는 일은 curl을 띄워서 한다(tools/spawn.h: fork, execvp, waitpid. 셸을 거치지 않는다). sha256은 여기서 직접 센다.
 * 실행 파일은 build/<방식>/ 에 있으므로 그 두 단계 위(저장소 맨 위 폴더)로 옮겨 가서 일한다. 방을 만드는 클라이언트가
 * 자료가 없을 때 뒤에서 부를 때(core/client.c의 brain_fetch_start)도 같다.
 * 환경 변수
 *   BRAIN_BIN_URL   brain.bin을 받을 주소(기본은 Release). file:// 주소도 된다
 * 배선 파일을 맨 나중에 넣으므로 data/brain.bin이 있으면 나머지도 다 있다. data/ 는 저장소에 올리지 않는다.
 * 종료 코드: 0 성공, 1 실패 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* ---- sha256 (FIPS 180-4) --------------------------------------------------- */

typedef struct {
    uint32_t h[8];
    uint64_t len;           /* 지금까지 넣은 바이트 수 */
    uint8_t buf[64];
    size_t n;               /* buf에 모인 바이트 수 */
} sha256_t;

static const uint32_t SHA_K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
};

#define SHA_ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))

/* 64바이트 한 덩어리를 섞는다 */
static void sha256_block(uint32_t h[8], const uint8_t *p)
{
    uint32_t w[64];
    for (int i = 0; i < 16; i++)
        w[i] = (uint32_t)p[4 * i] << 24 | (uint32_t)p[4 * i + 1] << 16 | (uint32_t)p[4 * i + 2] << 8 | p[4 * i + 3];
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = SHA_ROR(w[i - 15], 7) ^ SHA_ROR(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = SHA_ROR(w[i - 2], 17) ^ SHA_ROR(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], k = h[7];
    for (int i = 0; i < 64; i++) {
        uint32_t t1 = k + (SHA_ROR(e, 6) ^ SHA_ROR(e, 11) ^ SHA_ROR(e, 25)) + ((e & f) ^ (~e & g)) + SHA_K[i] + w[i];
        uint32_t t2 = (SHA_ROR(a, 2) ^ SHA_ROR(a, 13) ^ SHA_ROR(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
        k = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += k;
}

static void sha256_init(sha256_t *s)
{
    static const uint32_t H0[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                                    0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
    memcpy(s->h, H0, sizeof H0);
    s->len = 0;
    s->n = 0;
}

static void sha256_update(sha256_t *s, const void *data, size_t len)
{
    const uint8_t *p = data;
    s->len += len;
    while (len > 0) {
        if (s->n == 0 && len >= 64) { sha256_block(s->h, p); p += 64; len -= 64; continue; }
        size_t take = 64 - s->n < len ? 64 - s->n : len;
        memcpy(s->buf + s->n, p, take);
        s->n += take; p += take; len -= take;
        if (s->n == 64) { sha256_block(s->h, s->buf); s->n = 0; }
    }
}

/* 마무리하고 64글자의 16진수(소문자)로 적는다. 이 뒤로는 s를 다시 쓰지 않는다 */
static void sha256_hex(sha256_t *s, char out[65])
{
    uint64_t bits = s->len * 8;
    uint8_t pad[72] = { 0x80 };
    size_t padlen = (s->n < 56 ? 56 : 120) - s->n;
    for (int i = 0; i < 8; i++) pad[padlen + i] = (uint8_t)(bits >> (56 - 8 * i));
    sha256_update(s, pad, padlen + 8);
    for (int i = 0; i < 8; i++) snprintf(out + 8 * i, 9, "%08x", s->h[i]);
}

/* 파일 전체의 sha256. 0 성공, -1 열거나 읽지 못함 */
static int sha256_file(const char *path, char out[65])
{
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    static uint8_t buf[1 << 16];
    sha256_t s;
    sha256_init(&s);
    size_t got;
    while ((got = fread(buf, 1, sizeof buf, f)) > 0) sha256_update(&s, buf, got);
    int bad = ferror(f);
    fclose(f);
    if (bad) return -1;
    sha256_hex(&s, out);
    return 0;
}

#ifndef BRAIN_DATA_NO_MAIN

#include "spawn.h"

#include <sys/stat.h>

#define BIN_URL    "https://github.com/2026SuperSyp/2026_sysprog/releases/download/brain-v783/brain.bin"
#define BIN_SHA256 "02cefff9d788c653bbf6a135722238ee1e606a175134a845534788b294e74324"
#define SHIU       "https://raw.githubusercontent.com/philshiu/Drosophila_brain_model/main"
#define ANNOT      "https://raw.githubusercontent.com/flyconnectome/flywire_annotations/main/supplemental_files/" \
                   "Supplemental_file1_neuron_annotations.tsv"
#define RAW        "data/raw"

/* url을 part에 받는다. 실패하면 part를 지운다. 0 성공. 터미널에서 돌리면 curl의 진행 막대(#### 42.0%)를 보인다.
 * 로그 파일로 받을 때(방을 만드는 클라이언트가 뒤에서 부를 때)는 막대 없이 오류만 남긴다 */
static int download(const char *url, const char *part)
{
    char *bar[] = { "curl", "-fSL", "--progress-bar", "-o", (char *)part, (char *)url, NULL };
    char *quiet[] = { "curl", "-fsSL", "-o", (char *)part, (char *)url, NULL };
    char **argv = isatty(STDERR_FILENO) ? bar : quiet;
    if (spawn_wait(argv) == 0) return 0;
    unlink(part);
    fprintf(stderr, "받지 못했습니다: %s\n", url);
    return -1;
}

static int move(const char *from, const char *to)
{
    if (rename(from, to) == 0) return 0;
    fprintf(stderr, "%s 를 %s 로 옮기지 못했습니다: %s\n", from, to, strerror(errno));
    return -1;
}

/* 원본 표 하나: 비어 있지 않은 파일이 이미 있으면 그대로 쓴다. 다 받기 전에는 이름.part 에 쓴다 */
static int fetch_raw(const char *name, const char *url)
{
    char path[256], part[256];
    snprintf(path, sizeof path, RAW "/%s", name);
    snprintf(part, sizeof part, RAW "/%s.part", name);
    struct stat st;
    if (stat(path, &st) == 0 && st.st_size > 0) return 0;
    printf("받는 중: %s\n", name);
    if (download(url, part) != 0) return -1;
    return move(part, path);
}

int main(void)
{
    /* 이 실행 파일의 폴더(build/<방식>)를 알아 두고 저장소 맨 위로 옮겨 간다 */
    char dir[4096];
    ssize_t n = readlink("/proc/self/exe", dir, sizeof dir - 32);
    char *slash = n > 0 ? (dir[n] = '\0', strrchr(dir, '/')) : NULL;
    if (!slash) { fprintf(stderr, "이 실행 파일의 자리를 알 수 없습니다\n"); return 1; }
    *slash = '\0';
    if (chdir(dir) != 0 || chdir("../..") != 0) { fprintf(stderr, "저장소 폴더로 옮겨 가지 못했습니다: %s\n", dir); return 1; }
    char tool[4200];
    snprintf(tool, sizeof tool, "%s/brain_groups", dir);

    const char *url = getenv("BRAIN_BIN_URL");
    if (!url || !url[0]) url = BIN_URL;

    /* 1. 원본 표 */
    mkdir("data", 0755);
    if (mkdir(RAW, 0755) != 0 && errno != EEXIST) { fprintf(stderr, RAW " 를 만들지 못했습니다: %s\n", strerror(errno)); return 1; }
    if (fetch_raw("Completeness_783.csv", SHIU "/Completeness_783.csv") != 0) return 1;
    if (fetch_raw("annotations.tsv", ANNOT) != 0) return 1;

    /* 2. 뉴런 집단과 위치 */
    char *groups[] = { tool, RAW, "data", NULL };
    if (spawn_wait(groups) != 0) return 1;

    /* 3. 배선 */
    char got[65] = "";
    struct stat st;
    int have = stat("data/brain.bin", &st) == 0;
    if (have && sha256_file("data/brain.bin", got) == 0 && strcmp(got, BIN_SHA256) == 0) {
        printf("data/brain.bin 은 이미 받아 두었습니다(sha256 맞음)\n");
    } else {
        if (have) printf("data/brain.bin 이 받을 파일과 다릅니다(옛 파일이거나 덜 받은 파일). 새로 받습니다\n");
        printf("받는 중: brain.bin (91MB)\n");
        if (download(url, "data/brain.bin.part") != 0) return 1;
        if (sha256_file("data/brain.bin.part", got) != 0 || strcmp(got, BIN_SHA256) != 0) {
            unlink("data/brain.bin.part");
            fprintf(stderr, "받은 brain.bin 의 sha256 이 맞지 않아 지웠습니다(받은 값 %s, 맞는 값 %s). 주소: %s\n",
                    got, BIN_SHA256, url);
            return 1;
        }
        if (move("data/brain.bin.part", "data/brain.bin") != 0) return 1;
    }
    char *ls[] = { "ls", "-l", "data/brain.bin", "data/brain_groups.txt", "data/brain_map.bin", NULL };
    return spawn_wait(ls) == 0 ? 0 : 1;
}

#endif
