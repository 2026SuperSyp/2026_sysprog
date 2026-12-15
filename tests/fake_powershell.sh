#!/bin/sh
# 검사용 가짜 powershell.exe(tests/test_wslbt.c). 받는 명령은 둘뿐이다: winget으로 usbipd 깔기, 관리자 권한으로 usbipd bind 띄우기.
#   FAKE_PS_MODE       accept(기본): 사람이 허락했다. bind면 FAKE_USBIPD_STATE의 Not shared를 Shared로 고친다.
#                      winget이면 FAKE_INSTALL_TO가 있을 때 그 자리에 가짜 usbipd(이 폴더의 fake_usbipd.sh)를 놓는다
#                      refuse: 사람이 거절했다. 아무것도 고치지 않고 진짜가 찍는 오류를 찍고 1로 끝난다
#   FAKE_INSTALL_TO    winget이 usbipd를 깔 자리(없으면 깔리는 것이 없다)
#   FAKE_USBIPD_STATE  가짜 usbipd가 알리는 어댑터의 상태를 적은 파일(tests/fake_usbipd.sh)
#   FAKE_WSLBT_LOG     받은 명령을 한 줄씩 적을 파일(없으면 적지 않는다)
#   FAKE_HANG          받은 명령에 이 글자열이 들어 있으면 답하지 않고 멈춰 있다(기다림의 한도를 볼 때)
printf 'powershell %s\n' "$*" >> "${FAKE_WSLBT_LOG:-/dev/null}"
if [ -n "$FAKE_HANG" ]; then
    case "$*" in *"$FAKE_HANG"*) exec sleep 10 ;; esac
fi
if [ "${FAKE_PS_MODE:-accept}" = refuse ]; then
    printf 'Start-Process : This command cannot be run due to the error: The operation was canceled by the user.\r\n' >&2
    exit 1
fi
case "$*" in
*winget*)
    printf 'Found USBIPD-WIN [dorssel.usbipd-win] Version 4.3.0\r\n'
    if [ -n "$FAKE_INSTALL_TO" ]; then
        cp "$(dirname "$0")/fake_usbipd.sh" "$FAKE_INSTALL_TO" && chmod +x "$FAKE_INSTALL_TO"
        printf 'Successfully installed\r\n'
    fi
    ;;
*bind*)
    if [ "$(cat "$FAKE_USBIPD_STATE" 2>/dev/null)" = "Not shared" ]; then
        printf 'Shared' > "$FAKE_USBIPD_STATE"
    fi
    ;;
esac
exit 0
