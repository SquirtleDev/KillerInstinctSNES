#!/usr/bin/env python3
"""Generate the Killer Instinct app icon (1024x1024 PNG).

Pure stdlib (zlib + struct) so CI can run it on a bare macOS runner and
the repo carries no binary icon -- snapshot pushes are UTF-8 only, and
game artwork does not belong in the public repo anyway. The design is
original: dark green field, big KI block letters with a purple offset
shadow, and four SNES face-button dots (PAL colors) underneath.

Usage: make_icon.py <output.png> [size]
"""
import struct
import sys
import zlib

# 5x7 block font for the letters we need.
FONT = {
    "K": ["10001", "10010", "10100", "11000", "10100", "10010", "10001"],
    "I": ["01110", "00100", "00100", "00100", "00100", "00100", "01110"],
}

BG = (10, 26, 14)
BG_EDGE = (4, 12, 7)
GREEN = (64, 220, 110)
GREEN_DARK = (24, 140, 66)
PURPLE = (120, 70, 200)
BUTTONS = [(52, 120, 235), (225, 45, 45), (50, 195, 90), (245, 205, 40)]


def render(size):
    px = [[BG] * size for _ in range(size)]
    # Vignette edge frame.
    edge = size // 28
    for y in range(size):
        for x in range(size):
            if x < edge or y < edge or x >= size - edge or y >= size - edge:
                px[y][x] = BG_EDGE
    # Letters: two glyphs, each 5x7 cells.
    cell = size // 20
    text_w = cell * 11
    text_h = cell * 7
    ox = (size - text_w) // 2
    oy = size // 8
    for shadow, color in ((cell // 3, PURPLE), (0, GREEN)):
        for li, ch in enumerate("KI"):
            glyph = FONT[ch]
            gx = ox + li * cell * 6 + shadow
            gy = oy + shadow
            for row in range(7):
                for col in range(5):
                    if glyph[row][col] != "1":
                        continue
                    for y in range(gy + row * cell, gy + (row + 1) * cell):
                        for x in range(gx + col * cell, gx + (col + 1) * cell):
                            if 0 <= x < size and 0 <= y < size:
                                px[y][x] = color
    # Underline bar.
    bar_y = oy + text_h + cell // 2
    for y in range(bar_y, bar_y + cell // 3):
        for x in range(ox, ox + text_w):
            px[y][x] = GREEN_DARK
    # SNES face-button dots in a diamond.
    cx, cy = size // 2, size * 72 // 100
    r = size // 20
    off = size // 11
    centers = [(cx, cy - off), (cx + off, cy), (cx - off, cy), (cx, cy + off)]
    for (bx, by), color in zip(centers, BUTTONS):
        for y in range(by - r, by + r):
            for x in range(bx - r, bx + r):
                if (x - bx) ** 2 + (y - by) ** 2 <= r * r:
                    # Simple top-left highlight.
                    if (x - bx) ** 2 + (y - by) ** 2 <= (r // 2) ** 2 and x < bx and y < by:
                        px[y][x] = tuple(min(255, c + 70) for c in color)
                    else:
                        px[y][x] = color
    return px


def write_png(path, px):
    size = len(px)
    raw = b"".join(
        b"\x00" + b"".join(struct.pack("BBB", *px[y][x]) for x in range(size))
        for y in range(size)
    )

    def chunk(tag, data):
        body = tag + data
        return struct.pack(">I", len(data)) + body + struct.pack(
            ">I", zlib.crc32(body) & 0xFFFFFFFF
        )

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw, 9))
    png += chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)


if __name__ == "__main__":
    out = sys.argv[1] if len(sys.argv) > 1 else "AppIcon1024.png"
    size = int(sys.argv[2]) if len(sys.argv) > 2 else 1024
    write_png(out, render(size))
    print(f"wrote {out} ({size}x{size})")
