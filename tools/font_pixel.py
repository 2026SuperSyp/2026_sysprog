"""픽셀 글꼴 변환기: Galmuri11 Bold의 BDF 글꼴에서 쓰는 글자를 골라 ui/assets/galmuri.fnt로 만든다.

미니게임 진행 화면과 판정 화면(ui/pixfont.c, ui/arcade.c, ui/play_hd.c, ui/result_hd.c)의 큰 한마디("이겼어요!", "피해!",
"PERFECT")는 화면의 픽셀 격자에 맞춘 픽셀 글자로 찍는다. 그래서 윤곽선 글꼴(tools/font_hd.py)이 아니라 설계 크기 그대로의
비트맵을 담는다. 그릴 때 키우지 않는다(격자 한 칸 = 글자 픽셀 하나). 읽어야 하는 작은 글은 윤곽선 글꼴로 쓴다(작은 픽셀
글자는 획이 뭉개져 2026-12-17부터 쓰지 않는다).

쓰는 법 (저장소 맨 위 폴더에서)
    python3 tools/font_pixel.py ui/assets/galmuri.fnt data/raw/font/Galmuri11-Bold.bdf

글꼴
    Galmuri 2.40.4(https://github.com/quiple/galmuri)의 Galmuri11 Bold. SIL Open Font License 1.1
    (ui/assets/FONT_LICENSE.txt). 원본 글꼴 파일은 저장소에 넣지 않는다(data/raw/font/).
    README의 Legal Stuff가 모든 글자를 직접 그렸다고 밝힌 굵기다. 다른 굵기는 다른 게임기의 글꼴 디자인에서 영감을 받은,
    직접 그리지 않은 글자가 섞여 있다고 적었다. 특정 게임이 떠오르는 모양을 피하려고 쓰지 않는다.

담는 글자
    영문과 숫자와 기호(0x20..0x7E), 호환 자모, 아래 EXTRA의 부호, 한글 음절은 KS X 1001의 2350자(화면에 정해 둔 글만 쓴다).
    없는 글자는 그릴 때 12x12 글꼴로 대신한다.

파일 형식 (숫자는 리틀 엔디언)
    머리 8바이트   "SSPP", 버전(1), 글꼴 수 N(지금은 1), 0 두 바이트
    글꼴 N개, 각각:
        글꼴 머리 12바이트   대문자와 한글의 높이(1바이트), 0 세 바이트, 글자 수(4바이트), 글자들의 바이트 수(4바이트)
        글자들(코드가 작은 것부터), 각각:
            코드(2바이트), 나아가는 폭(1바이트), 폭과 높이(위 4비트가 폭, 아래 4비트가 높이),
            그림의 자리(위 4비트가 가로, 아래 4비트가 세로. 부호 있는 4비트로 BDF의 BBX x, y와 같다),
            그림: 폭 x 높이 비트를 한 줄씩 이어 붙여 8비트씩 끊은 것(앞 비트가 왼쪽, 마지막 바이트는 0으로 채움)
"""
import sys

EXTRA = [0x00B7, 0x00D7, 0x2018, 0x2019, 0x201C, 0x201D, 0x2026,
         0x2190, 0x2191, 0x2192, 0x2193, 0x2605, 0x2665]
JAMO = list(range(0x3131, 0x3164))


def ksx1001():
    out = []
    for b1 in range(0xB0, 0xC9):
        for b2 in range(0xA1, 0xFF):
            try:
                out.append(ord(bytes([b1, b2]).decode("euc-kr")))
            except UnicodeDecodeError:
                pass
    return sorted(out)


def read_bdf(path):
    """BDF를 읽어 {코드: (나아가는 폭, 폭, 높이, x, y, [줄마다의 비트 목록])}와 대문자 높이를 돌려준다"""
    glyphs, cap = {}, 0
    cur, rows, in_bitmap = None, None, False
    with open(path, encoding="latin-1") as f:
        for line in f:
            w = line.split()
            if not w:
                continue
            if w[0] == "CAP_HEIGHT":
                cap = int(w[1])
            elif w[0] == "ENCODING":
                cur = {"cp": int(w[1])}
            elif w[0] == "DWIDTH" and cur is not None:
                cur["dw"] = int(w[1])
            elif w[0] == "BBX" and cur is not None:
                cur["w"], cur["h"], cur["x"], cur["y"] = (int(v) for v in w[1:5])
            elif w[0] == "BITMAP":
                in_bitmap, rows = True, []
            elif w[0] == "ENDCHAR":
                in_bitmap = False
                if cur is not None and "dw" in cur:
                    width = cur["w"]
                    bits = []
                    for r in rows[:cur["h"]]:
                        v = int(r, 16)
                        n = len(r) * 4
                        bits.append([(v >> (n - 1 - i)) & 1 for i in range(width)])
                    glyphs[cur["cp"]] = (cur["dw"], cur["w"], cur["h"], cur["x"], cur["y"], bits)
                cur = None
            elif in_bitmap:
                rows.append(w[0])
    return glyphs, cap


def nib(v):
    if not -8 <= v <= 7:
        raise ValueError("자리가 4비트에 들어가지 않는다: %d" % v)
    return v & 15


def pack_font(glyphs, cap, codes):
    out = bytearray()
    n = 0
    for cp in sorted(set(codes)):
        g = glyphs.get(cp)
        if g is None or cp > 0xFFFF:
            continue
        dw, w, h, x, y, bits = g
        if w > 15 or h > 15:
            raise ValueError("글자가 너무 크다: U+%04X %dx%d" % (cp, w, h))
        flat = [b for row in bits for b in row] if w and h else []
        data = bytearray((len(flat) + 7) // 8)
        for i, b in enumerate(flat):
            if b:
                data[i // 8] |= 0x80 >> (i % 8)
        out += cp.to_bytes(2, "little") + bytes([dw, (w << 4) | h, (nib(x) << 4) | nib(y)]) + data
        n += 1
    head = bytes([cap, 0, 0, 0]) + n.to_bytes(4, "little") + len(out).to_bytes(4, "little")
    return head + bytes(out), n


def main():
    if len(sys.argv) != 3:
        print("쓰는 법: python3 tools/font_pixel.py 결과.fnt Galmuri11-Bold.bdf")
        return 2
    out, bold = sys.argv[1], sys.argv[2]
    blobs = []
    for path, codes in ((bold, list(range(0x20, 0x7F)) + JAMO + EXTRA + ksx1001()),):
        glyphs, cap = read_bdf(path)
        blob, n = pack_font(glyphs, cap, codes)
        print("%s: 글자 %d개, %d바이트" % (path, n, len(blob)))
        blobs.append(blob)
    with open(out, "wb") as f:
        f.write(b"SSPP" + bytes([1, len(blobs), 0, 0]))
        for b in blobs:
            f.write(b)
    return 0


if __name__ == "__main__":
    sys.exit(main())
