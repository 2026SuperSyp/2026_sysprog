#!/usr/bin/env python3
"""뇌를 앞에서 본 모습: 뉴런의 위치(data/brain_map.bin)를 칸마다 세어 ui/assets/brain_front.bin 을 만든다.

보스전의 등장 컷(boss/boss_intro_hd.c)이 초파리 옆에 이 초파리의 뇌를 글자로 찍어 보여 준다. 뇌 자료(data/)는
서버를 여는 컴퓨터에만 있고 뇌를 진짜 배선으로 돌리지 않는 방도 있다. 그래도 모든 클라이언트가 진짜 뇌의 모양을
그리도록 모양만 작은 파일로 저장소에 넣어 둔다. 위치는 공개 자료(FlyWire v783의 세포 유형 표)에서 왔고 바뀌지 않는다.

쓰는 법 (저장소 맨 위 폴더에서. data/brain_map.bin 은 make brain-data 가 만든다)
    python3 tools/brain_front.py data/brain_map.bin ui/assets/brain_front.bin

파일 형식 (숫자는 리틀 엔디언)
    머리 12바이트   "SSPFRONT", 가로 칸 수 W(2바이트), 세로 칸 수 H(2바이트)
    칸            W x H바이트. 위 줄부터, 줄마다 왼쪽 칸부터. 그 칸에 있는 뉴런 수(255에서 자른다)
칸 하나가 brain_map.bin 의 위치 단위 하나다(가로 0~255, 세로 0~H-1). 가로세로가 같은 비율이라 그대로 그리면 모양이
맞다. 위치를 모르는 뉴런(세로 255)은 세지 않는다. W=256, H=123이면 31,500바이트다.
"""
import struct
import sys


def main():
    if len(sys.argv) != 3:
        sys.exit("쓰는 법: python3 tools/brain_front.py <data/brain_map.bin> <ui/assets/brain_front.bin>")
    pos = open(sys.argv[1], "rb").read()
    if len(pos) % 2:
        sys.exit("brain_map.bin 의 크기가 홀수입니다(뉴런마다 2바이트여야 합니다)")
    xs, ys = pos[0::2], pos[1::2]
    known = [(x, y) for x, y in zip(xs, ys) if y != 255]
    w, h = 256, max(y for _, y in known) + 1
    cells = [0] * (w * h)
    for x, y in known:
        cells[y * w + x] += 1
    body = bytes(min(c, 255) for c in cells)
    with open(sys.argv[2], "wb") as f:
        f.write(b"SSPFRONT" + struct.pack("<HH", w, h) + body)
    print(f"뉴런 {len(xs)}개 가운데 위치를 아는 {len(known)}개, {w}x{h}칸, 가장 많은 칸 {max(cells)}개, "
          f"{12 + len(body)}바이트")


if __name__ == "__main__":
    main()
