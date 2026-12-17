#!/bin/sh
# 점수 규칙 가운데 서버가 하는 두 가지를 서버와 봇 2명으로 끝까지 돌려 본다(규칙 자체는 tests/test_late.c, test_awards.c).
#   sh tests/rules.sh [포트]
#  1. 연장전(core/late.h): 가짜 스테이지 t_tie(tests/fail_peer.c)는 본 라운드에서 두 사람 모두 초파리와 50점으로 비긴다.
#     연장전에서는 칸 0(먼저 들어온 BOT1)이 5틱째에 먼저 1점을 얻고, 초파리가 8틱째에 1점을 얻는다(칸 1은 0점).
#     그래서 BOT1은 연장전을 이겨 51점 승, BOT2는 50점 패다
#  2. 숨은 보너스(core/awards.h): BOT1은 판정 때 퍼펙트 보너스(+10, core/combo.h)를 받아 61점이다. BOT2는 0점 차로 진 판이
#     하나라 아까워상(+20)을 받아 70점이 되고 BOT1을 앞선다.
#     봇의 total=과 award=, 랭킹 파일(상을 더한 점수가 들어간다)을 본다
PORT=${1:-4697}
B=${SSP_BUILD:-build/dev}
L=build/logs
PEER=$B/tests/fail_peer
mkdir -p $L $B/tests
RANK=$L/rules_ranking_$PORT.txt
rm -f "$RANK"

# 가짜 스테이지는 검사용 접속자가 한다(tests/fail.sh와 같은 방법으로 빌드한다)
if [ ! -x $PEER ] || [ tests/fail_peer.c -nt $PEER ] || [ include/protocol.h -nt $PEER ]; then
    ${CC:-gcc} -std=gnu11 -Wall -Wextra -g -O1 -D_GNU_SOURCE -Iinclude -I. -o $PEER tests/fail_peer.c \
        || { echo "실패 rules: tests/fail_peer.c 를 빌드하지 못했습니다"; exit 1; }
fi
cp $PEER $B/stage_t_tie || exit 1
trap 'rm -f $B/stage_t_tie' EXIT

timeout 60 $B/server --port=$PORT --fast --once --seed=1 --order=t_tie --rounds=1 --boss=0 --ranking="$RANK" \
    > $L/rules_server.log 2>&1 &
SV=$!
i=0
while ! grep -q "기다립니다" $L/rules_server.log && kill -0 $SV 2>/dev/null && [ $i -lt 100 ]; do sleep 0.05; i=$((i + 1)); done
timeout 60 $B/client --bot --port=$PORT --name=BOT1 --wait=2 > $L/rules_bot1.log 2>&1 &
B1=$!
sleep 0.2
timeout 60 $B/client --bot --port=$PORT --name=BOT2 --wait=2 > $L/rules_bot2.log 2>&1 &
B2=$!
wait $B1; r1=$?
wait $B2; r2=$?
wait $SV; rs=$?

why=""
[ $r1 -eq 0 ] && [ $r2 -eq 0 ] && [ $rs -eq 0 ] || why="$why 봇=$r1,$r2 서버=$rs"
grep -q "50점으로 비긴 2명이 연장전을 합니다" $L/rules_server.log || why="$why 연장전이 열리지 않음"
grep -q "연장전 BOT1 님 승 (5틱째)" $L/rules_server.log || why="$why BOT1이 5틱째에 이기지 않음"
grep -q "연장전 BOT2 님 패 (8틱째)" $L/rules_server.log || why="$why BOT2가 8틱째에 지지 않음"
grep -q " total=61 bonus=10 award=0 " $L/rules_bot1.log || why="$why BOT1의 누적이 61(퍼펙트 +10 포함)이 아님($(cat $L/rules_bot1.log))"
grep -q " total=70 bonus=0 award=20 " $L/rules_bot2.log || why="$why BOT2의 누적이 70(아까워상 포함)이 아님($(cat $L/rules_bot2.log))"
grep -q "숨은 보너스 아까워상(1) BOT2 +20" $L/rules_server.log || why="$why 서버가 아까워상을 BOT2에게 주지 않음"
grep -q "^BOT2 70 " "$RANK" 2>/dev/null && grep -q "^BOT1 61 " "$RANK" 2>/dev/null || why="$why 랭킹 파일의 점수가 다름($(cat "$RANK" 2>/dev/null))"

if [ -z "$why" ]; then
    echo "통과 rules (연장전: BOT1 51 승, BOT2 50 패. 숨은 보너스: BOT2 아까워상 +20으로 70, 퍼펙트 보너스를 받은 BOT1의 61을 앞섬)"
    exit 0
fi
echo "실패 rules:$why"
tail -n 12 $L/rules_server.log
exit 1
