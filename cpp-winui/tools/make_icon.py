#!/usr/bin/env python3
"""앱 아이콘(src/app.ico)을 그려서 만든다. 외부 라이브러리 없이 표준 라이브러리만 쓴다.

    python3 tools/make_icon.py            # src/app.ico 생성
    python3 tools/make_icon.py preview.png  # 256px 미리보기 PNG도 함께 저장
"""
import math
import struct
import sys
import zlib
from pathlib import Path

SIZES = [16, 20, 24, 32, 40, 48, 64, 256]
TOP = (0x4C, 0x9B, 0xFF)      # 배경 위쪽 색
BOTTOM = (0x1F, 0x5F, 0xE0)   # 배경 아래쪽 색


def rounded_box(x, y, cx, cy, hw, hh, r):
    """둥근 사각형까지의 부호 있는 거리(안쪽이 음수)."""
    qx, qy = abs(x - cx) - (hw - r), abs(y - cy) - (hh - r)
    return math.hypot(max(qx, 0), max(qy, 0)) + min(max(qx, qy), 0) - r


def pod(x, y, mirror):
    """이어폰 한 짝(머리 + 아래로 뻗은 기둥). 좌표는 0~1."""
    if mirror:
        x = 1 - x
    head = math.hypot(x - 0.325, y - 0.375) - 0.135
    stem = rounded_box(x, y, 0.392, 0.575, 0.050, 0.215, 0.050)
    return min(head, stem)


def sample(x, y):
    """한 점의 (r, g, b, a). 좌표는 0~1."""
    if rounded_box(x, y, 0.5, 0.5, 0.5, 0.5, 0.225) > 0:
        return (0, 0, 0, 0)
    if min(pod(x, y, False), pod(x, y, True)) <= 0:
        return (255, 255, 255, 255)
    return tuple(round(TOP[i] + (BOTTOM[i] - TOP[i]) * y) for i in range(3)) + (255,)


def render(size, ss=4):
    """size x size RGBA 픽셀 목록(위에서 아래로). 가장자리는 ss x ss 표본으로 부드럽게 한다."""
    pixels = []
    n = ss * ss
    for py in range(size):
        for px in range(size):
            r = g = b = a = 0
            for sy in range(ss):
                for sx in range(ss):
                    cr, cg, cb, ca = sample((px + (sx + 0.5) / ss) / size, (py + (sy + 0.5) / ss) / size)
                    r += cr * ca
                    g += cg * ca
                    b += cb * ca
                    a += ca
            if a:
                pixels.append((round(r / a), round(g / a), round(b / a), round(a / n)))
            else:
                pixels.append((0, 0, 0, 0))
    return pixels


def png(size, pixels):
    def chunk(kind, data):
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body))

    raw = bytearray()
    for y in range(size):
        raw.append(0)
        for r, g, b, a in pixels[y * size:(y + 1) * size]:
            raw += bytes((r, g, b, a))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b""))


def dib(size, pixels):
    """아이콘용 32비트 비트맵(아래에서 위로, BGRA) + 1비트 마스크."""
    data = bytearray(struct.pack("<IiiHHIIiiII", 40, size, size * 2, 1, 32, 0, 0, 0, 0, 0, 0))
    for y in range(size - 1, -1, -1):
        for r, g, b, a in pixels[y * size:(y + 1) * size]:
            data += bytes((b, g, r, a))
    row = ((size + 31) // 32) * 4
    for y in range(size - 1, -1, -1):
        bits = bytearray(row)
        for x in range(size):
            if pixels[y * size + x][3] == 0:
                bits[x // 8] |= 0x80 >> (x % 8)
        data += bits
    return bytes(data)


def main():
    root = Path(__file__).resolve().parent.parent
    images = []
    for size in SIZES:
        pixels = render(size)
        # 256px는 PNG로, 작은 크기는 어디서나 읽히는 비트맵으로 넣는다.
        images.append((size, png(size, pixels) if size >= 256 else dib(size, pixels)))
        if size == 256 and len(sys.argv) > 1:
            Path(sys.argv[1]).write_bytes(png(size, pixels))

    out = bytearray(struct.pack("<HHH", 0, 1, len(images)))
    offset = 6 + 16 * len(images)
    for size, data in images:
        out += struct.pack("<BBBBHHII", size % 256, size % 256, 0, 0, 1, 32, len(data), offset)
        offset += len(data)
    for _, data in images:
        out += data
    (root / "src" / "app.ico").write_bytes(out)
    print(f"src/app.ico ({len(out)} bytes, {len(images)} sizes)")


if __name__ == "__main__":
    main()
