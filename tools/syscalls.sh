#!/bin/sh
# 게임이 실제로 부르는 리눅스 시스템 콜을 센다(make syscalls).
#
# 빌드된 목적 파일(.o)에서 밖으로 부르는 함수 이름(nm -u)을 모으고, 그중 커널의 시스템 콜 번호표
# (<sys/syscall.h>의 __NR_ 이름)에 있는 것만 남긴다. 검사 코드(tests/)와 도구(tools/)는 빼고 센다.
# libc가 이름을 바꿔 부르는 것은 커널 쪽 이름으로 바꿔 센다(예: waitpid → wait4, sigaction → rt_sigaction).
# _FORTIFY_SOURCE가 붙인 __poll_chk 같은 이름은 poll로 센다.
#   sh tools/syscalls.sh [빌드 폴더]     기본 build/dev
set -eu
B=${1:-build/dev}
if [ ! -d "$B" ]; then echo "$B 가 없습니다. 먼저 make 를 하세요." >&2; exit 1; fi
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT

printf '#include <sys/syscall.h>\n' | ${CC:-gcc} -dM -E - | sed -n 's/^#define __NR_\([a-z0-9_]*\) .*/\1/p' | sort -u > "$tmp/nr"

find "$B" -name '*.o' ! -path '*/tests/*' ! -path '*/tools/*' -exec nm -u {} + 2>/dev/null \
  | awk 'NF { print $NF }' | sed -e 's/@.*//' -e 's/^__\(.*\)_chk$/\1/' \
  | sed -e 's/^execv$/execve/' -e 's/^waitpid$/wait4/' -e 's/^sigaction$/rt_sigaction/' \
        -e 's/^sigwaitinfo$/rt_sigtimedwait/' -e 's/^pthread_sigmask$/rt_sigprocmask/' \
        -e 's/^mkfifo$/mknodat/' -e 's/^send$/sendto/' -e 's/^recv$/recvfrom/' -e 's/^raise$/tgkill/' \
        -e 's/^tc[gs]etattr$/ioctl/' -e 's/^isatty$/ioctl/' -e 's/^shm_open$/openat/' -e 's/^shm_unlink$/unlink/' \
  | sort -u > "$tmp/used"

# syslog(3)과 exit(3)은 libc 함수로, 같은 이름의 커널 시스템 콜을 부르지 않으므로 세지 않는다
comm -12 "$tmp/nr" "$tmp/used" | grep -vxE 'syslog|exit' > "$tmp/both"
n=$(wc -l < "$tmp/both" | tr -d ' ')
echo "시스템 콜 ${n}종 ($B 의 목적 파일에서 센 값. tests/, tools/ 제외)"
tr '\n' ' ' < "$tmp/both" | fold -s -w 100
echo
