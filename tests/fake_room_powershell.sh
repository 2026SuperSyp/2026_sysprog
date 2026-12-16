#!/bin/sh
# 검사용 가짜 powershell.exe(tests/test_room.c). 받는 명령은 둘이다: 윈도우의 주소 묻기(Get-NetIPConfiguration),
# 포트를 여는 관리자 스크립트 띄우기(Start-Process ... -Verb RunAs ... -EncodedCommand).
#   FAKE_ROOM_IP     주소 물음에 찍을 글자열(줄 끝은 \r\n). 비어 있으면 아무것도 찍지 않는다
#   FAKE_ROOM_PS     accept(기본): 사람이 '예'를 눌렀다. 스크립트(UTF-16LE를 base64로 싼 것)를 풀어 관리자 스크립트가
#                    하는 일을 흉내 낸다(아래)
#                    refuse: '아니요'를 눌렀다. 진짜가 찍는 오류를 찍고 1로 끝난다
#   FAKE_ROOM_PROXY  가짜 netsh가 보여 줄 portproxy 목록(tests/fake_room_netsh.sh). 한 줄이 "0.0.0.0 포트 주소 포트"
#   FAKE_ROOM_LOG    받은 명령을 한 줄씩 적을 파일(없으면 적지 않는다)
#   FAKE_HANG        받은 명령에 이 글자열이 들어 있으면 답하지 않고 멈춰 있다(기다림의 한도를 볼 때)
#
# 관리자 스크립트 흉내: 스크립트의 $m 줄에서 표시 파일의 자리를 읽어(\\wsl.localhost\배포판\... 를 리눅스 경로로)
# 그 파일이 있을 때만, 그 포트의 줄을 스크립트의 portproxy add 줄의 것으로 바꾼다. 뒤에 남는 감시 프로세스가 표시 파일이
# 사라지기를 기다렸다가 그 포트의 줄을 지우고, 스크립트가 전에 있던 줄을 기억하고 되돌리는 꼴이면($old) 그 줄을 되돌린다
printf 'powershell %s\n' "$*" >> "${FAKE_ROOM_LOG:-/dev/null}"
if [ -n "$FAKE_HANG" ]; then
    case "$*" in *"$FAKE_HANG"*) exec sleep 60 ;; esac
fi

# 목록에서 그 포트(listen 0.0.0.0)의 줄을 지운다. 줄 끝은 진짜처럼 \r\n
drop() {
    touch "$FAKE_ROOM_PROXY"
    tr -d '\r' < "$FAKE_ROOM_PROXY" | awk -v p="$1" '!(NF == 4 && $1 == "0.0.0.0" && $2 == p)' | sed 's/$/\r/' \
        > "$FAKE_ROOM_PROXY.new"
    mv "$FAKE_ROOM_PROXY.new" "$FAKE_ROOM_PROXY"
}

case "$*" in
*Get-NetIPConfiguration*)
    [ -n "$FAKE_ROOM_IP" ] && printf '%s\r\n' "$FAKE_ROOM_IP"
    ;;
*Start-Process*)
    if [ "${FAKE_ROOM_PS:-accept}" = refuse ]; then
        printf 'Start-Process : This command cannot be run due to the error: The operation was canceled by the user.\r\n' >&2
        exit 1
    fi
    b64=$(printf '%s' "$*" | sed -n "s/.*'-EncodedCommand','\([A-Za-z0-9+\/=]*\)'.*/\1/p")
    script=$(printf '%s' "$b64" | base64 -d | iconv -f UTF-16LE -t UTF-8)
    re='.*portproxy add v4tov4 listenport=\([0-9]*\) listenaddress=0\.0\.0\.0 connectport=\([0-9]*\)'
    re="$re"' connectaddress=\([0-9.]*\).*'
    set -- $(printf '%s\n' "$script" | sed -n "s/$re/\1 \2 \3/p" | head -n 1)
    lp=$1 cp=$2 ca=$3
    win=$(printf '%s\n' "$script" | awk -F"'" '/^\$m = /{ print $2; exit }')
    marker=/$(printf '%s' "$win" | cut -d '\' -f 5- | tr '\\' '/')
    # 되돌리는 것은 스크립트가 이 차례로 할 때만: 기억, 목록 읽기, 우리 것 더하기, 기다리기, 기억한 줄 되돌리기
    restores=0
    case "$script" in
    *'$old = $null'*'portproxy show v4tov4'*'portproxy add'*'while (Test-Path $m)'*'$($old[3]) connectaddress=$($old[2])'*)
        restores=1 ;;
    esac
    [ -n "$lp" ] && [ -e "$marker" ] || exit 0                  # 표시 파일이 보이지 않으면 아무것도 하지 않는다
    touch "$FAKE_ROOM_PROXY"
    old=$(tr -d '\r' < "$FAKE_ROOM_PROXY" | awk -v p="$lp" 'NF == 4 && $1 == "0.0.0.0" && $2 == p { print; exit }')
    drop "$lp"
    printf '0.0.0.0         %-12s%-16s%s\r\n' "$lp" "$ca" "$cp" >> "$FAKE_ROOM_PROXY"
    (
        i=0
        while [ -e "$marker" ] && [ $i -lt 600 ]; do sleep 0.05; i=$((i + 1)); done
        drop "$lp"
        if [ $restores = 1 ] && [ -n "$old" ]; then printf '%s\r\n' "$old" >> "$FAKE_ROOM_PROXY"; fi
    ) < /dev/null > /dev/null 2>&1 &
    ;;
esac
exit 0
