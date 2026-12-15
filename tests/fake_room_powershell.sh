#!/bin/sh
# 검사용 가짜 powershell.exe(tests/test_room.c). 받는 명령은 둘이다: 윈도우의 주소 묻기(Get-NetIPConfiguration),
# 포트를 여는 관리자 스크립트 띄우기(Start-Process ... -Verb RunAs ... -EncodedCommand).
#   FAKE_ROOM_IP     주소 물음에 찍을 글자열(줄 끝은 \r\n). 비어 있으면 아무것도 찍지 않는다
#   FAKE_ROOM_PS     accept(기본): 사람이 '예'를 눌렀다. 스크립트(UTF-16LE를 base64로 싼 것)를 풀어 그 안의
#                    portproxy add 줄의 포트와 주소를 FAKE_ROOM_PROXY 파일에 진짜 netsh가 보여 주는 꼴로 적는다
#                    refuse: '아니요'를 눌렀다. 진짜가 찍는 오류를 찍고 1로 끝난다
#   FAKE_ROOM_PROXY  가짜 netsh가 보여 줄 portproxy 목록(tests/fake_room_netsh.sh)
#   FAKE_ROOM_LOG    받은 명령을 한 줄씩 적을 파일(없으면 적지 않는다)
#   FAKE_HANG        받은 명령에 이 글자열이 들어 있으면 답하지 않고 멈춰 있다(기다림의 한도를 볼 때)
printf 'powershell %s\n' "$*" >> "${FAKE_ROOM_LOG:-/dev/null}"
if [ -n "$FAKE_HANG" ]; then
    case "$*" in *"$FAKE_HANG"*) exec sleep 60 ;; esac
fi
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
    printf '%s' "$b64" | base64 -d | iconv -f UTF-16LE -t UTF-8 |
        sed -n 's/.*portproxy add v4tov4 listenport=\([0-9]*\) listenaddress=0\.0\.0\.0 connectport=\([0-9]*\) connectaddress=\([0-9.]*\).*/\1 \2 \3/p' |
        while read -r lp cp ca; do
            printf '0.0.0.0         %-12s%-16s%s\r\n' "$lp" "$ca" "$cp" >> "$FAKE_ROOM_PROXY"
        done
    ;;
esac
exit 0
