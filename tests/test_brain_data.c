/* 뇌 자료를 받는 도구(tools/brain_data.c)의 sha256
 *   알려진 값   빈 문자열, "abc", 448비트 예문(FIPS 180-4의 예), 'a' 백만 개
 *   나눠 넣기   같은 내용을 여러 크기로 나눠 넣어도(블록 경계 앞뒤, 1바이트씩) 값이 같은가
 *   파일        파일의 값이 내용의 값과 같은가, 없는 파일은 실패하는가 */
#define BRAIN_DATA_NO_MAIN
#include "tools/brain_data.c"
#include "t.h"

#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void hex_of(const void *p, size_t len, char out[65])
{
    sha256_t s;
    sha256_init(&s);
    sha256_update(&s, p, len);
    sha256_hex(&s, out);
}

static int hex_is(const void *p, size_t len, const char *want)
{
    char got[65];
    hex_of(p, len, got);
    if (strcmp(got, want) == 0) return 1;
    printf("  sha256 받은 값 %s\n         맞는 값 %s\n", got, want);
    return 0;
}

int main(void)
{
    /* 알려진 값 */
    T_CHECK(hex_is("", 0, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
    T_CHECK(hex_is("abc", 3, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
    const char *m448 = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    T_CHECK(hex_is(m448, strlen(m448), "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"));
    size_t big = 1000000;
    char *a = malloc(big);
    T_CHECK(a != NULL);
    if (!a) T_DONE();
    memset(a, 'a', big);
    const char *a_hex = "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0";
    T_CHECK(hex_is(a, big, a_hex));

    /* 나눠 넣기: 1, 55, 56, 63, 64, 65, 1000바이트씩 */
    static const size_t steps[] = { 1, 55, 56, 63, 64, 65, 1000 };
    for (size_t k = 0; k < sizeof steps / sizeof steps[0]; k++) {
        sha256_t s;
        char got[65];
        sha256_init(&s);
        for (size_t off = 0; off < big; off += steps[k])
            sha256_update(&s, a + off, big - off < steps[k] ? big - off : steps[k]);
        sha256_hex(&s, got);
        T_CHECK(strcmp(got, a_hex) == 0);
    }

    /* 파일 */
    char path[] = "/tmp/ssp_sha_XXXXXX";
    int fd = mkstemp(path);
    T_CHECK(fd >= 0);
    if (fd >= 0) {
        T_EQ_INT(write(fd, a, big), (long)big);
        close(fd);
        char got[65];
        T_EQ_INT(sha256_file(path, got), 0);
        T_CHECK(strcmp(got, a_hex) == 0);
        unlink(path);
        T_EQ_INT(sha256_file(path, got), -1);
    }
    free(a);
    T_DONE();
}
