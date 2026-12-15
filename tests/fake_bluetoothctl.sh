#!/bin/sh
# 검사용 가짜 bluetoothctl. 표준 입력으로 받은 명령에 진짜가 찍는 글자열로 답한다(tests/test_btctl.c, test_pods_setup.c).
#   FAKE_BT_MODE  ok(기본): 어댑터가 있고, 찾으면 에어팟 하나가 보이고, 짝짓기가 된다
#                 noadapter: 어댑터가 없다      pairfail: 짝짓기가 실패한다
#                 known: 전부터 알던 에어팟이 하나 있다(찾기에서는 보이지 않는다)
#                 nodaemon: 블루투스 데몬이 꺼져 있다(기다린다는 말만 하고 아무 답도 하지 않는다)
#                 handover: 뜰 때 FAKE_SYSFS 폴더에 hci0이 있으면 ok, 없으면 nodaemon(어댑터를 넘겨받기 전과 후)
#   FAKE_BT_LOG   받은 명령을 한 줄씩 적을 파일(없으면 적지 않는다)
mode=${FAKE_BT_MODE:-ok}
pod="11:22:33:44:55:66"
if [ "$mode" = handover ]; then
    if [ -e "$FAKE_SYSFS/hci0" ]; then mode=ok; else mode=nodaemon; fi
fi
if [ "$mode" = nodaemon ]; then
    printf 'Waiting to connect to bluetoothd...\n'
    while read -r cmd arg rest; do :; done
    exit 0
fi
printf 'Agent registered\n'
while read -r cmd arg rest; do
    [ -n "$FAKE_BT_LOG" ] && echo "$cmd $arg" >> "$FAKE_BT_LOG"
    case "$cmd" in
    show)
        if [ "$mode" = noadapter ]; then
            printf 'No default controller available\n'
        else
            printf '\033[0;94m[bluetooth]\033[0m# Controller AA:AA:AA:AA:AA:AA (public)\n\tName: FAKE\n\tPowered: yes\n\tDiscovering: no\n'
        fi ;;
    devices)
        [ "$mode" = known ] && printf 'Device %s AirPods Pro\n' "$pod" ;;
    scan)
        if [ "$arg" = off ]; then
            printf 'Discovery stopped\n'
        elif [ "$mode" != noadapter ]; then
            printf 'Discovery started\n[\033[0;93mCHG\033[0m] Controller AA:AA:AA:AA:AA:AA Discovering: yes\n'
            [ "$mode" = known ] || printf '[\033[0;92mNEW\033[0m] Device %s AirPods Pro\n' "$pod"
        fi ;;
    pair)
        printf 'Attempting to pair with %s\n' "$arg"
        if [ "$mode" = pairfail ]; then
            printf '\033[0;94m[AirPods Pro]\033[0m# Failed to pair: org.bluez.Error.AuthenticationFailed\n'
        else
            printf '[\033[0;93mCHG\033[0m] Device %s Paired: yes\nPairing successful\n' "$arg"
        fi ;;
    trust)
        printf 'Changing %s trust succeeded\n' "$arg" ;;
    remove)
        printf '[\033[0;91mDEL\033[0m] Device %s AirPods Pro\nDevice has been removed\n' "$arg" ;;
    quit)
        exit 0 ;;
    esac
done
