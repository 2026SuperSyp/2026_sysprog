#!/bin/sh
# 판정 화면이 정해진 시간(3초) 동안 떠 있는지 본다. 틱의 박자를 주기 타이머(SIGALRM)로 받는 보통 진행에서만
# 드러나는 일이라, 다른 검사와 달리 --fast나 --tick-ms 없이 서버를 띄운다.
#   sh tests/verdict.sh [포트]
# 미니게임은 2초(--ticks=40)만 하고, 봇이 적어 주는 "가장 짧았던 판정"(verdict=밀리초)을 본다.
PORT=${1:-4694}
B=${SSP_BUILD:-build/dev}
L=build/logs
mkdir -p $L
RANK=$L/verdict_ranking_$PORT.txt
rm -f "$RANK"

timeout 60 $B/server --port=$PORT --once --seed=1 --order=example --rounds=1 --ticks=40 --boss=3 --ranking="$RANK" > $L/verdict_server.log 2>&1 &
SV=$!
sleep 0.5
timeout 60 $B/client --bot --port=$PORT --name=BOT1 --wait=1 > $L/verdict_bot.log 2>&1
rb=$?
wait $SV; rs=$?

ms=$(sed -n "s/^BOT rounds=.* verdict=\([0-9-]*\) .*/\1/p" $L/verdict_bot.log)
if [ $rb -eq 0 ] && [ $rs -eq 0 ] && [ "${ms:-0}" -ge 2500 ]; then
    echo "통과 verdict (판정 화면 ${ms}ms)"
    exit 0
fi
echo "실패 verdict: 봇=$rb 서버=$rs 판정 화면=${ms:-없음}ms (2500ms 이상이어야 한다)"
tail -n 5 $L/verdict_server.log $L/verdict_bot.log
exit 1
