#!/bin/sh
# 검사용 가짜 wsl.exe(tests/test_wslbt.c). 받은 명령을 적고 -e 뒤의 명령을 이 리눅스에서 돌린다(-d와 -u는 무시한다).
# 다만 modprobe, systemctl, service는 진짜를 부르지 않는다: 셸 함수로 바꿔 "> 명령"으로 적기만 한다.
#   FAKE_WSLBT_LOG  받은 명령을 한 줄씩 적을 파일(없으면 적지 않는다)
#   FAKE_HANG       받은 명령에 이 글자열이 들어 있으면 답하지 않고 멈춰 있다(기다림의 한도를 볼 때)
printf 'wsl %s\n' "$*" >> "${FAKE_WSLBT_LOG:-/dev/null}"
if [ -n "$FAKE_HANG" ]; then
    case "$*" in *"$FAKE_HANG"*) exec sleep 10 ;; esac
fi
while [ $# -gt 0 ]; do
    case "$1" in
    -d|-u) shift 2 ;;
    -e) shift; break ;;
    *) printf 'wsl: unknown option %s\r\n' "$1" >&2; exit 1 ;;
    esac
done
if [ "$1" = sh ] && [ "$2" = -c ]; then
    stub='fake_note() { printf "> %s\n" "$*" >> "${FAKE_WSLBT_LOG:-/dev/null}"; }
modprobe() { fake_note modprobe "$@"; }
systemctl() { fake_note systemctl "$@"; }
service() { fake_note service "$@"; }
'
    exec sh -c "$stub$3"
fi
exec "$@"
