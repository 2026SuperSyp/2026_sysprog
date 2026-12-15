#!/bin/sh
# 검사용 가짜 usbipd.exe(tests/test_wslbt.c). 진짜 usbipd-win이 찍는 꼴로 답한다(줄 끝은 \r\n, 이름은 한국어 윈도우의 것).
#   FAKE_USBIPD_STATE   블루투스 어댑터의 상태를 적어 둔 파일: Not shared, Shared, Attached,
#                       none(목록에 블루투스 어댑터가 없다), flood(목록 앞에 아주 긴 출력이 붙고 어댑터는 Shared).
#                       attach가 Attached로, detach가 Shared로 고쳐 쓴다(bind는 가짜 powershell이 고친다)
#   FAKE_USBIPD_ATTACH  fail이면 attach가 진짜가 찍는 오류를 찍고 1로 끝난다
#   FAKE_SYSFS          attach가 여기에 hci0을 만들고 detach가 지운다(커널에 어댑터가 나타나는 것을 흉내 낸다)
#   FAKE_WSLBT_LOG      받은 명령을 한 줄씩 적을 파일(없으면 적지 않는다)
#   FAKE_HANG           받은 명령에 이 글자열이 들어 있으면 답하지 않고 멈춰 있다(기다림의 한도를 볼 때)
printf 'usbipd %s\n' "$*" >> "${FAKE_WSLBT_LOG:-/dev/null}"
if [ -n "$FAKE_HANG" ]; then
    case "$*" in *"$FAKE_HANG"*) exec sleep 10 ;; esac
fi
state=$(cat "$FAKE_USBIPD_STATE" 2>/dev/null)
case "$1" in
list)
    if [ "$state" = flood ]; then
        i=0
        while [ $i -lt 2000 ]; do
            printf '1-1    0000:0000  USB filler device                                             Not shared\r\n'
            i=$((i + 1))
        done
        state=Shared
    fi
    printf 'Connected:\r\n'
    printf 'BUSID  VID:PID    DEVICE                                                        STATE\r\n'
    printf '2-4    046d:c092  G102 LIGHTSYNC, USB 입력 장치, VHF(가상 HID 프레임워크) HID 장치           Not shared\r\n'
    printf '2-5    3277:0059  ASUS FHD webcam, ASUS IR camera, USB 입력 장치, Camera DFU De...  Not shared\r\n'
    if [ "$state" != none ]; then
        printf '2-6    8087:0037  인텔(R) 무선 Bluetooth(R)                                         %s\r\n' "$state"
    fi
    printf '\r\nPersisted:\r\nGUID                                  DEVICE\r\n'
    ;;
attach)
    if [ "$FAKE_USBIPD_ATTACH" = fail ]; then
        printf '%s%s\r\n' 'usbipd: error: The device appears to be used by Windows; stop the software using the device, ' \
            "or bind the device using the '--force' option." >&2
        exit 1
    fi
    printf '%s%s\r\n' "usbipd: info: Using WSL distribution 'Ubuntu-24.04' to attach; " \
        'the device will be available in all WSL 2 distributions.'
    printf 'Attached' > "$FAKE_USBIPD_STATE"
    [ -n "$FAKE_SYSFS" ] && mkdir -p "$FAKE_SYSFS/hci0"
    ;;
detach)
    printf 'Shared' > "$FAKE_USBIPD_STATE"
    [ -n "$FAKE_SYSFS" ] && rmdir "$FAKE_SYSFS/hci0" 2>/dev/null
    ;;
*)
    printf "usbipd: error: Unrecognized command or argument '%s'.\r\n" "$1" >&2
    exit 1
    ;;
esac
exit 0
