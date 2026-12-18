/* 가짜 바깥 프로그램(tests/fake_*.c)이 함께 쓰는 작은 도우미. 가짜마다 실행 파일 하나이고 이 머리 파일만 넣는다.
 * 가짜들은 받은 명령을 기록 파일에 "이름 인자 인자..." 한 줄로 적고, FAKE_HANG의 글자열이 든 명령이면 답하지 않고
 * 멈춰 있는다. 출력은 진짜 프로그램이 찍는 꼴을 바이트까지 그대로 옮긴 것이다 */
#ifndef TESTS_FAKE_H
#define TESTS_FAKE_H

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* 환경 변수의 값. 없거나 비어 있으면 def */
static inline const char *fake_env(const char *name, const char *def)
{
    const char *v = getenv(name);
    return v && *v ? v : def;
}

/* 인자들을 빈칸 하나로 이어 붙인다(셸의 "$*") */
static inline void fake_join(int argc, char **argv, char *out, size_t cap)
{
    size_t n = 0;
    out[0] = '\0';
    for (int i = 1; i < argc && n + 1 < cap; i++)
        n += (size_t)snprintf(out + n, cap - n, i > 1 ? " %s" : "%s", argv[i]);
}

/* 파일 끝에 글자열을 덧붙인다(셸의 >>). 파일 이름이 없으면 아무것도 하지 않는다 */
static inline void fake_append(const char *path, const char *text, size_t len)
{
    if (!path || !*path) return;
    int fd = open(path, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0666);
    if (fd < 0) return;
    ssize_t w = write(fd, text, len);
    (void)w;
    close(fd);
}

/* 받은 명령을 기록 파일(log_env가 가리키는 것)에 "who 인자...\n" 한 줄로 적는다 */
static inline void fake_log(const char *log_env, const char *who, const char *args)
{
    char line[20000];
    int n = snprintf(line, sizeof line, "%s %s\n", who, args);
    if (n < 0) return;
    if ((size_t)n >= sizeof line) n = (int)sizeof line - 1;
    fake_append(fake_env(log_env, NULL), line, (size_t)n);
}

static inline void fake_sleep_ms(long ms)
{
    struct timespec ts = { ms / 1000, (ms % 1000) * 1000000L };
    while (nanosleep(&ts, &ts) < 0 && errno == EINTR) {}
}

/* 받은 명령에 FAKE_HANG의 글자열이 들어 있으면 sec초 동안 멈춰 있다가 0으로 끝난다(셸의 exec sleep) */
static inline void fake_hang(const char *args, int sec)
{
    const char *h = fake_env("FAKE_HANG", NULL);
    if (h && strstr(args, h)) {
        fake_sleep_ms(sec * 1000L);
        exit(0);
    }
}

/* 파일의 내용을 읽는다. 끝의 줄바꿈은 떼어 낸다(셸의 $(cat 파일)). 없으면 "" */
static inline void fake_read(const char *path, char *buf, size_t cap)
{
    size_t n = 0;
    buf[0] = '\0';
    int fd = path ? open(path, O_RDONLY | O_CLOEXEC) : -1;
    if (fd < 0) return;
    for (ssize_t r; n + 1 < cap && (r = read(fd, buf + n, cap - 1 - n)) > 0;) n += (size_t)r;
    close(fd);
    while (n > 0 && buf[n - 1] == '\n') n--;
    buf[n] = '\0';
}

/* 파일을 이 글자열로 새로 쓴다(셸의 printf '...' > 파일) */
static inline void fake_write(const char *path, const char *text)
{
    int fd = path ? open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666) : -1;
    if (fd < 0) return;
    ssize_t w = write(fd, text, strlen(text));
    (void)w;
    close(fd);
}

/* 폴더를 만든다. 위의 폴더도 없으면 만든다(셸의 mkdir -p) */
static inline void fake_mkdir_p(const char *path)
{
    char p[4096];
    snprintf(p, sizeof p, "%s", path);
    for (char *s = p + 1; *s; s++) {
        if (*s != '/') continue;
        *s = '\0';
        mkdir(p, 0777);
        *s = '/';
    }
    mkdir(p, 0777);
}

#endif
