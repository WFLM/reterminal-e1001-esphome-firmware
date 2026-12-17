#!/usr/bin/env python3
"""Regenerate the host-test fixtures (PNG pages).

Deterministic: stdlib only (zlib + struct), fixed compression level. The
generated files are committed; run this only to change them.
"""
import struct
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
W, H = 800, 480
SIGNATURE = b"\x89PNG\r\n\x1a\n"


def chunk(kind, data):
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)


def png(width, height, rows, color_type=0, bit_depth=8):
    ihdr = struct.pack(">IIBBBBB", width, height, bit_depth, color_type, 0, 0, 0)
    raw = b"".join(b"\x00" + bytes(row) for row in rows)
    return SIGNATURE + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")


class Gray:
    def __init__(self, width=W, height=H, value=255):
        self.width, self.height = width, height
        self.rows = [bytearray([value] * width) for _ in range(height)]

    def block(self, x0, y0, x1, y1, value):
        """Fill the inclusive rectangle x0..x1, y0..y1."""
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                self.rows[y][x] = value
        return self

    def copy(self):
        other = Gray(self.width, self.height)
        other.rows = [bytearray(row) for row in self.rows]
        return other

    def encode(self):
        return png(self.width, self.height, self.rows)


def page_one_a():
    img = Gray()
    img.block(300, 100, 363, 163, 85)    # static gray
    img.block(300, 300, 363, 363, 170)   # static gray
    img.block(104, 48, 127, 63, 0)       # a value: black 24x16 block
    img.block(160, 48, 175, 63, 85)      # static gray-85 block
    img.block(408, 208, 447, 215, 0)     # a value: black bar 40x8
    img.block(464, 216, 479, 231, 85)    # an icon: gray-85 block
    return img


def page_one_b():
    img = page_one_a()
    img.block(104, 48, 127, 63, 255)
    img.block(112, 48, 135, 63, 0)       # the block moved by 8 px
    return img


def page_one_d():
    return page_one_a().block(464, 216, 479, 231, 170)  # icon gray 85 -> 170


def page_one_e():
    img = page_one_b()
    img.block(408, 208, 447, 215, 255)
    img.block(416, 208, 455, 215, 0)     # the bar moved by 8 px
    return img


def page_one_f():
    return page_one_b().block(464, 216, 479, 231, 170)  # a value change and an icon change


def page_one_h():
    """A 24x32 "digit" with anti-aliased edges (27 % gray) in an empty area."""
    img = page_one_a()
    img.block(600, 100, 623, 131, 170)
    img.block(601, 101, 622, 130, 85)
    img.block(602, 102, 621, 129, 0)
    return img


def page_one_many():
    img = page_one_a()
    for i in range(17):                  # 17 separate changes: more than 16 windows
        img.block(8 + 40 * i, 400, 15 + 40 * i, 407, 0)
    return img


def page_one_big():
    return page_one_a().block(0, 0, 799, 175, 0)  # more than a third of the screen


def page_one_icons():
    img = page_one_a()
    for i in range(5):                   # 5 separate image changes: more than 4
        img.block(8 + 48 * i, 400, 23 + 48 * i, 415, 170)
    return img


def page_two():
    img = Gray()
    img.block(0, 0, 799, 3, 0).block(0, 444, 799, 447, 0)
    img.block(0, 0, 3, 447, 0).block(796, 0, 799, 447, 0)
    img.block(200, 120, 599, 319, 170)
    img.block(360, 180, 439, 259, 85)
    return img


def gray_columns():
    img = Gray()
    for x0, value in ((0, 0), (200, 85), (400, 170), (600, 255)):
        img.block(x0, 0, x0 + 199, H - 1, value)
    return img


def rgba_alpha():
    rows = []
    for y in range(H):
        row = bytearray([255, 255, 255, 255] * W)
        if y == 0:
            row[0:4] = bytes([0, 0, 0, 0])
            row[4:8] = bytes([0, 0, 0, 128])
        rows.append(row)
    return png(W, H, rows, color_type=6)


def bad_depth():
    ihdr = struct.pack(">IIBBBBB", W, H, 3, 0, 0, 0, 0)
    return SIGNATURE + chunk(b"IHDR", ihdr) + chunk(b"IEND", b"")


def main():
    files = {
        "one_a.png": page_one_a().encode(),
        "one_b.png": page_one_b().encode(),
        "one_d.png": page_one_d().encode(),
        "one_e.png": page_one_e().encode(),
        "one_f.png": page_one_f().encode(),
        "one_h.png": page_one_h().encode(),
        "one_many.png": page_one_many().encode(),
        "one_big.png": page_one_big().encode(),
        "one_icons.png": page_one_icons().encode(),
        "two.png": page_two().encode(),
        "small.png": Gray(10, 10, 128).encode(),
        "gray_columns.png": gray_columns().encode(),
        "rgba_alpha.png": rgba_alpha(),
        "corner_black.png": Gray().block(0, 0, 0, 0, 0).encode(),
        "signature_only.png": SIGNATURE,
        "bad_depth.png": bad_depth(),
    }
    for name, data in files.items():
        (HERE / name).write_bytes(data)
        print(f"{name}: {len(data)} bytes")


if __name__ == "__main__":
    main()
