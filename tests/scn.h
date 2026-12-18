/* 시나리오 검사(tests/scn_*.c)가 함께 쓰는 도우미. 서버, 봇, 뇌 프로세스를 직접 띄우고(fork, execv) 기다리며,
 * 로그 파일에서 줄을 찾고 세고, /proc 에서 서버가 띄운 자식과 공유 메모리를 물려받은 프로세스를 찾는다.
 * 셸을 부르지 않는다(system, popen, sh -c 를 쓰지 않는다). 글자열 찾기는 grep과 같은 기본 정규식(regex.h)이다.
 * 모든 검사는 저장소 맨 위 폴더에서 돈다(경로는 상대 경로). 빌드 폴더는 SSP_BUILD(기본 build/dev)로 받는다 */
#ifndef TESTS_SCN_H
#define TESTS_SCN_H

#include <stddef.h>
#include <sys/types.h>

#define SCN_LOGS "build/logs"

/* ---- 시작 ------------------------------------------------------------------------------- */
void scn_init(void);                          /* 표준 출력을 줄 단위로 내보낸다. main 맨 앞에서 부른다 */
const char *scn_build(void);                  /* SSP_BUILD, 없으면 build/dev */
int scn_arg_int(int argc, char **argv, int i, int def);    /* argv[i]가 있으면 그 수, 없으면 def */
void scn_mkdir_p(const char *path);           /* mkdir -p */

/* ---- 프로세스 ----------------------------------------------------------------------------
 * 띄울 때의 출력 자리: NULL이면 물려받고, 경로면 그 파일을 새로 쓴다(띄우기 전에 비우므로 돌아온 뒤에 읽어도 지난번의
 * 내용이 보이지 않는다). err에 SCN_SAME을 주면 out과 같은 곳(2>&1).
 * 표준 입력은 /dev/null 이다. sec > 0이면 그 초가 지나도록 끝나지 않을 때 SIGTERM을 보내고 끝난 값을 124로 한다
 * (timeout 명령과 같다). 한도는 어느 자식을 기다리든 늘 함께 살핀다 */
#define SCN_SAME ((const char *)1)
pid_t scn_spawn(const char *const argv[], const char *out, const char *err, int sec);
int scn_wait(pid_t pid);                      /* 끝날 때까지 기다린다. 끝난 값(신호로 끝났으면 128+신호, 한도를 넘었으면 124) */
int scn_run(const char *const argv[], const char *out, const char *err, int sec);    /* 띄우고 기다린다 */
int scn_alive(pid_t pid);                     /* 아직 도는가(띄운 자식이면 끝났는지 거둬 보고, 아니면 kill 0) */
int scn_end(pid_t pid, int ms);               /* ms까지 끝나기를 기다린다. 안 끝나면 kill -9 하고 99 */
pid_t scn_fork(void);                         /* 검사를 나눠 동시에 돌릴 때. 자식 쪽에서는 띄운 것 목록을 비운다 */
void scn_wait_all(void);                      /* 띄운 것이 모두 끝날 때까지 */
/* 띄우고 표준 출력을 받아 온다(셸의 $(...): 끝의 줄바꿈을 뗀다). 표준 오류는 err 파일로(append면 덧붙인다, NULL이면
 * /dev/null). 받은 글자열은 free 한다 */
char *scn_capture(const char *const argv[], const char *err, int append);

void scn_sleep_ms(long ms);
long scn_ms(void);                            /* 단조 시계(밀리초) */

/* ---- 파일과 로그 --------------------------------------------------------------------------
 * re는 grep과 같은 기본 정규식, ere는 grep -E 와 같은 확장 정규식이다. 줄 단위로 맞춰 본다 */
char *scn_read(const char *path);             /* 내용(셸의 $(cat 파일): 끝의 줄바꿈을 뗀다). 없으면 "". free 한다 */
int scn_has(const char *path, const char *re);              /* grep -q */
int scn_has_e(const char *path, const char *ere);           /* grep -q -E */
int scn_count(const char *path, const char *re);            /* grep -c. 파일이 없으면 -1 */
int scn_line_no(const char *path, const char *re);          /* 처음 맞는 줄의 번호(1부터). 없으면 0 */
char *scn_lines(const char *path, const char *re, int max); /* 맞는 줄들(max > 0이면 앞의 max줄)을 \n으로 이은 것. free 한다 */
int scn_text_count(const char *text, const char *re, int ere);              /* 글자열 안에서 grep -c */
char *scn_text_lines(const char *text, const char *re, int ere, int max);   /* 글자열 안에서 맞는 줄들 */
int scn_wait_line(const char *path, const char *re, int sec);  /* 그 줄이 나올 때까지 sec초까지 기다린다. 나왔으면 1 */
void scn_tail(int n, const char *const paths[]);            /* tail -n N 파일... (파일이 둘 이상이면 머리글을 붙인다) */
void scn_truncate(const char *path);          /* : > 파일 */
int scn_copy(const char *from, const char *to);             /* cp. 되면 0 */
void scn_rm_rf(const char *path);             /* rm -rf */
int scn_exists(const char *path);             /* [ -e ] */
int scn_newer(const char *a, const char *b);  /* [ a -nt b ] */

/* ---- /proc ------------------------------------------------------------------------------- */
pid_t scn_child(pid_t parent, const char *comm, const char *cmd);  /* pgrep -P parent -x comm 또는 -f cmd 의 첫 pid. 없으면 0 */
int scn_kill_children(pid_t parent, const char *cmd, int sig);     /* pkill -sig -P parent -f cmd. 보낸 수 */
int scn_comm_is(pid_t pid, const char *comm);                      /* /proc/pid/comm 이 그 이름인가 */
int scn_heirs(pid_t server);                  /* 서버의 공유 메모리 이름(SSP_BRAIN_SHM=/ssp_brain_<서버 pid>)을 물려받은 프로세스 수 */
int scn_shm_left(pid_t server);               /* /dev/shm/ssp_brain_<서버 pid> 가 남아 있는가 */
char *scn_shm_names(pid_t server);            /* /dev/shm 에서 이름이 ssp_brain_<서버 pid>로 끝나는 것들(셸의 ls | grep). free 한다 */

/* 스테이지가 판이 끝날 때 로그에 남기는 "BRAIN shm=/ssp_brain_<서버 pid> 이름=값 ..." 줄들에서 그 이름의 값.
 * which: 'f' 처음, 'l' 마지막, '<' 가장 작은 것, '>' 가장 큰 것. 없으면 "" 를 두고 0 */
int scn_brain_value(const char *log, pid_t server, const char *name, char which, char *out, size_t cap);

/* 검사용 접속자(tests/fail_peer.c)를 빌드한다(실행 파일이 없거나 소스나 include/protocol.h가 더 새로울 때만).
 * 컴파일러는 CC(기본 gcc), 옵션은 -std=gnu11 -Wall -Wextra -g -O1 이고 메모리 검사는 켜지 않는다. 되면 0 */
int scn_build_peer(const char *peer);

#endif
