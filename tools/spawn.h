/* 도구들이 다른 프로그램(curl, nm, gcc, 스테이지 실행 파일 등)을 띄우는 두 함수. 셸을 거치지 않는다:
 * fork로 갈라 execvp로 바꾸고, 표준 입출력은 pipe와 dup2로 잇고, 끝나기를 waitpid로 기다린다.
 *   spawn_wait(argv)            띄우고 끝나기를 기다린다. 표준 입출력은 그대로 물려준다
 *   spawn_capture(argv, ...)    띄우고 표준 출력을 모두 읽어 돌려준다
 * 끝난 값: 프로그램의 종료 코드. 신호로 죽으면 128 + 신호 번호, 띄우지 못하면 127, 시간이 넘으면 124(timeout 명령과 같다).
 * 여러 도구가 하나씩 따로 링크하므로 static inline으로 둔다. */
#ifndef TOOLS_SPAWN_H
#define TOOLS_SPAWN_H

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static inline int spawn_status(int st)
{
    return WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
}

static inline int spawn_wait(char *const argv[])
{
    fflush(stdout);
    fflush(stderr);
    pid_t pid = fork();
    if (pid < 0) { fprintf(stderr, "fork 실패: %s\n", strerror(errno)); return 127; }
    if (pid == 0) {
        execvp(argv[0], argv);
        fprintf(stderr, "%s 를 실행하지 못했습니다: %s\n", argv[0], strerror(errno));
        _exit(127);
    }
    int st;
    while (waitpid(pid, &st, 0) < 0)
        if (errno != EINTR) return 127;
    return spawn_status(st);
}

static inline long spawn_now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/* argv를 띄워 표준 출력을 모두 읽어 돌려준다(끝에 '\0'을 붙인다. 다 쓰면 free). 띄우지 못하면 NULL.
 *   input       NULL이 아니면 그 글을 표준 입력으로 넣는다
 *   err_fd      표준 오류를 보낼 파일 기술자. -1이면 물려준 그대로 둔다
 *   timeout_ms  0보다 크면 그 시간 안에 끝나지 않을 때 프로세스 묶음에 SIGTERM을 보낸다(2초 더 버티면 SIGKILL)
 *   status      끝난 값 */
static inline char *spawn_capture(char *const argv[], const char *input, int err_fd, int timeout_ms, int *status)
{
    int in[2] = { -1, -1 }, out[2];
    if (input && pipe(in) != 0) return NULL;
    if (pipe(out) != 0) {
        if (input) { close(in[0]); close(in[1]); }
        return NULL;
    }
    fflush(stdout);
    fflush(stderr);
    pid_t pid = fork();
    if (pid < 0) {
        if (input) { close(in[0]); close(in[1]); }
        close(out[0]);
        close(out[1]);
        return NULL;
    }
    if (pid == 0) {
        if (timeout_ms > 0) setpgid(0, 0);              /* 시간이 넘으면 손자까지 한꺼번에 끝내려고 묶음을 따로 둔다 */
        if (input) { dup2(in[0], STDIN_FILENO); close(in[0]); close(in[1]); }
        dup2(out[1], STDOUT_FILENO);
        close(out[0]);
        close(out[1]);
        if (err_fd >= 0) dup2(err_fd, STDERR_FILENO);
        execvp(argv[0], argv);
        fprintf(stderr, "%s 를 실행하지 못했습니다: %s\n", argv[0], strerror(errno));
        _exit(127);
    }
    if (timeout_ms > 0) setpgid(pid, pid);
    if (input) {
        close(in[0]);
        void (*old)(int) = signal(SIGPIPE, SIG_IGN);    /* 읽지 않고 끝난 프로그램에 써도 죽지 않게 */
        for (size_t off = 0, len = strlen(input); off < len;) {
            ssize_t w = write(in[1], input + off, len - off);
            if (w < 0 && errno == EINTR) continue;
            if (w <= 0) break;
            off += (size_t)w;
        }
        close(in[1]);
        signal(SIGPIPE, old);
    }
    close(out[1]);

    size_t cap = 1 << 16, n = 0;
    char *buf = malloc(cap);
    long deadline = timeout_ms > 0 ? spawn_now_ms() + timeout_ms : 0;
    int timed_out = 0;
    while (buf) {
        if (cap - n < 4096) {
            char *more = realloc(buf, cap * 2);
            if (!more) { free(buf); buf = NULL; break; }
            buf = more;
            cap *= 2;
        }
        if (deadline) {
            long left = deadline - spawn_now_ms();
            if (left <= 0) {
                kill(-pid, timed_out ? SIGKILL : SIGTERM);
                deadline = timed_out ? 0 : spawn_now_ms() + 2000;
                timed_out = 1;
                continue;
            }
            struct pollfd p = { .fd = out[0], .events = POLLIN };
            int r = poll(&p, 1, (int)left);
            if (r < 0 && errno != EINTR) break;
            if (r <= 0) continue;
        }
        ssize_t r = read(out[0], buf + n, cap - n - 1);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) break;
        n += (size_t)r;
    }
    close(out[0]);
    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) { }
    *status = timed_out ? 124 : spawn_status(st);
    if (buf) buf[n] = '\0';
    return buf;
}

#endif
