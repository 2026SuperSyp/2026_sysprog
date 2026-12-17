#!/usr/bin/env python3
"""뇌를 앞에서 본 모습: 뉴런의 위치(data/brain_map.bin)를 칸마다 세어 ui/assets/brain_front.bin 을 만든다.
뉴런 집단 목록(data/brain_groups.txt)도 주면 게임이 읽는 뉴런 집단의 자리 표(ui/brain_spots.h)도 만든다.

보스전의 등장 컷(boss/boss_intro_hd.c)이 초파리 옆에 이 초파리의 뇌를 글자로 찍어 보여 주고, 미니게임 진행 화면의 뇌 칸
(ui/brain_fx.c)이 이 모양 위에 뇌 지도의 발화와 게임이 읽는 뉴런의 자리를 그린다. 뇌 자료(data/)는 서버를 여는 컴퓨터에만
있고 뇌를 진짜 배선으로 돌리지 않는 방도 있다. 그래도 모든 클라이언트가 진짜 뇌의 모양을 그리도록 모양과 자리만 작은
파일로 저장소에 넣어 둔다. 위치는 공개 자료(FlyWire v783의 세포 유형 표)에서 왔고 바뀌지 않는다.

쓰는 법 (저장소 맨 위 폴더에서. data/ 의 두 파일은 make brain-data 가 만든다)
    python3 tools/brain_front.py data/brain_map.bin ui/assets/brain_front.bin
    python3 tools/brain_front.py data/brain_map.bin ui/assets/brain_front.bin data/brain_groups.txt ui/brain_spots.h

brain_front.bin 의 형식 (숫자는 리틀 엔디언)
    머리 12바이트   "SSPFRONT", 가로 칸 수 W(2바이트), 세로 칸 수 H(2바이트)
    칸            W x H바이트. 위 줄부터, 줄마다 왼쪽 칸부터. 그 칸에 있는 뉴런 수(255에서 자른다)
칸 하나가 brain_map.bin 의 위치 단위 하나다(가로 0~255, 세로 0~H-1). 가로세로가 같은 비율이라 그대로 그리면 모양이
맞다. 위치를 모르는 뉴런(세로 255)은 세지 않는다. W=256, H=123이면 31,500바이트다.

brain_spots.h 의 형식
    C 표 하나. 한 줄이 { 집단, 칸 가로, 칸 세로, 그 칸에 있는 그 집단의 뉴런 수 } 이다. 칸은 서버가 보내는 뇌 지도
    (47x24칸)의 칸이고, 정하는 식이 brain/brain_real.c 와 같다(칸 = 위치 * 46 / 255). 집단마다 뉴런이 많은 칸부터 적는다.
    뉴런이 여덟보다 많은 집단(감각 뉴런)은 뉴런이 둘 이상인 칸만 여덟 칸까지, 그보다 적은 집단(명령 뉴런)은 뉴런마다 적는다.
    뉴런의 자리는 세포 유형 표에 적힌 뉴런마다의 대표 점(pos_x, pos_y)이다.
"""
import struct
import sys
from collections import Counter

MAP_W, MAP_H = 47, 24          # brain/brain_host.h 의 BRAIN_MAP_W, BRAIN_MAP_H


def write_front(xs, ys, out):
    known = [(x, y) for x, y in zip(xs, ys) if y != 255]
    w, h = 256, max(y for _, y in known) + 1
    cells = [0] * (w * h)
    for x, y in known:
        cells[y * w + x] += 1
    body = bytes(min(c, 255) for c in cells)
    with open(out, "wb") as f:
        f.write(b"SSPFRONT" + struct.pack("<HH", w, h) + body)
    print(f"뉴런 {len(xs)}개 가운데 위치를 아는 {len(known)}개, {w}x{h}칸, 가장 많은 칸 {max(cells)}개, "
          f"{12 + len(body)}바이트")


def write_spots(xs, ys, groups, out):
    lines = ["/* brain_spots.h : 게임이 읽는 뉴런 집단이 뇌 지도(47x24칸)의 어느 칸에 있는가.",
             " * tools/brain_front.py 가 data/brain_map.bin 과 data/brain_groups.txt 로 만든다. 손으로 고치지 않는다.",
             " * 한 줄이 { 집단, 칸 가로, 칸 세로, 그 칸에 있는 그 집단의 뉴런 수 } 이다(ui/brain_fx.c 가 쓴다). */",
             "static const struct { uint8_t group, x, y, n; } BRAIN_SPOTS[] = {"]
    rows = 0
    for line in open(groups):
        part = line.split()
        if len(part) < 2:
            continue
        name, ids = part[0], [int(v) for v in part[2:]]
        count = Counter()
        for i in ids:
            if ys[i] == 255:
                continue
            cx, cy = xs[i] * (MAP_W - 1) // 255, ys[i] * (MAP_W - 1) // 255
            if cy < MAP_H:
                count[(cx, cy)] += 1
        many = len(ids) > 8
        cells = [(c, n) for c, n in sorted(count.items(), key=lambda kv: (-kv[1], kv[0])) if n >= 2 or not many][:8]
        for (cx, cy), n in cells:
            lines.append(f"    {{ {name}, {cx}, {cy}, {n} }},")
            rows += 1
    lines.append("};")
    with open(out, "w") as f:
        f.write("\n".join(lines) + "\n")
    print(f"집단의 자리 {rows}줄")


def main():
    if len(sys.argv) not in (3, 5):
        sys.exit("쓰는 법: python3 tools/brain_front.py <data/brain_map.bin> <ui/assets/brain_front.bin> "
                 "[<data/brain_groups.txt> <ui/brain_spots.h>]")
    pos = open(sys.argv[1], "rb").read()
    if len(pos) % 2:
        sys.exit("brain_map.bin 의 크기가 홀수입니다(뉴런마다 2바이트여야 합니다)")
    xs, ys = pos[0::2], pos[1::2]
    write_front(xs, ys, sys.argv[2])
    if len(sys.argv) == 5:
        write_spots(xs, ys, sys.argv[3], sys.argv[4])


if __name__ == "__main__":
    main()
