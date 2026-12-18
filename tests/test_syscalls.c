/* 시스템 콜을 세는 도구(tools/syscalls.c)의 글자 다루기
 *   번호표     "#define __NR_이름 값" 줄에서 이름만 꺼내는가(다른 줄, 대문자가 섞인 이름은 버린다)
 *   이름 바꾸기 버전 꼬리(@GLIBC_...)를 떼는가, __이름_chk는 이름으로, libc의 이름은 커널 쪽 이름으로 바꾸는가
 *   접기       fold -s -w 폭과 같게 빈칸 뒤에서 줄을 나누는가(빈칸이 없으면 폭에서 자른다) */
#define SYSCALLS_NO_MAIN
#include "tools/syscalls.c"
#include "t.h"

#include <stdlib.h>
#include <string.h>

static int nr_is(const char *line, const char *want)
{
    char got[64];
    int ok = sc_nr_name(line, got, sizeof got);
    if (!want) return !ok;
    return ok && strcmp(got, want) == 0;
}

static int norm_is(const char *sym, const char *want)
{
    char got[128];
    sc_normalize(sym, got, sizeof got);
    if (strcmp(got, want) == 0) return 1;
    printf("  %s -> %s (맞는 값 %s)\n", sym, got, want);
    return 0;
}

static int fold_is(const char *in, int width, const char *want)
{
    char *got = sc_fold(in, width);
    int ok = got && strcmp(got, want) == 0;
    if (!ok) printf("  접은 결과 [%s]\n  맞는 값    [%s]\n", got ? got : "(NULL)", want);
    free(got);
    return ok;
}

int main(void)
{
    /* 번호표 */
    T_CHECK(nr_is("#define __NR_read 0", "read"));
    T_CHECK(nr_is("#define __NR_rt_sigaction 13", "rt_sigaction"));
    T_CHECK(nr_is("#define __NR_wait4 61", "wait4"));
    T_CHECK(nr_is("#define __NR_Read 0", NULL));
    T_CHECK(nr_is("#define __NR_read", NULL));
    T_CHECK(nr_is("#define SYS_read __NR_read", NULL));
    T_CHECK(nr_is("#define __X32_SYSCALL_BIT 0x40000000", NULL));

    /* 이름 바꾸기 */
    T_CHECK(norm_is("read", "read"));
    T_CHECK(norm_is("read@GLIBC_2.2.5", "read"));
    T_CHECK(norm_is("__poll_chk", "poll"));
    T_CHECK(norm_is("__read_chk@GLIBC_2.4", "read"));
    T_CHECK(norm_is("__stack_chk_fail", "__stack_chk_fail"));
    T_CHECK(norm_is("waitpid", "wait4"));
    T_CHECK(norm_is("sigaction", "rt_sigaction"));
    T_CHECK(norm_is("sigwaitinfo", "rt_sigtimedwait"));
    T_CHECK(norm_is("pthread_sigmask", "rt_sigprocmask"));
    T_CHECK(norm_is("execv", "execve"));
    T_CHECK(norm_is("execvp", "execvp"));
    T_CHECK(norm_is("mkfifo", "mknodat"));
    T_CHECK(norm_is("send", "sendto"));
    T_CHECK(norm_is("recv", "recvfrom"));
    T_CHECK(norm_is("raise", "tgkill"));
    T_CHECK(norm_is("tcgetattr", "ioctl"));
    T_CHECK(norm_is("tcsetattr", "ioctl"));
    T_CHECK(norm_is("isatty", "ioctl"));
    T_CHECK(norm_is("shm_open", "openat"));
    T_CHECK(norm_is("shm_unlink", "unlink"));
    T_CHECK(norm_is("sendmsg", "sendmsg"));

    /* 접기 (fold -s -w 10 의 결과와 같아야 한다) */
    T_CHECK(fold_is("", 10, ""));
    T_CHECK(fold_is("ab cd ", 10, "ab cd "));
    T_CHECK(fold_is("abc defg hij ", 10, "abc defg \nhij "));
    T_CHECK(fold_is("abcd efghi jk ", 10, "abcd \nefghi jk "));
    T_CHECK(fold_is("abcdefghijklm no ", 10, "abcdefghij\nklm no "));
    T_CHECK(fold_is("a b c d e f g h i j ", 10, "a b c d e \nf g h i j "));
    T_DONE();
}
