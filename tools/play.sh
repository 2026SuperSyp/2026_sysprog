#!/bin/sh
# play.cmd가 게임 창 안에서 돌리는 것: 게임을 띄우고, 잘못 끝났으면(접속이 끊김, 서버에 닿지 않음) 창이 바로 닫히지 않게
# 까닭이 보이는 채로 기다린다. 스스로 나갔으면(끝난 값 0) 그대로 닫힌다.
#   sh tools/play.sh [클라이언트에 줄 옵션...]
build/release/client "$@"
st=$?
if [ "$st" -ne 0 ]; then
    printf '\n게임이 끝났습니다(코드 %s). ENTER를 누르면 닫힙니다.\n' "$st"
    read -r _
fi
exit "$st"
