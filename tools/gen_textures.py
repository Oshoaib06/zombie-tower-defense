"""Generates the procedural textures in assets/textures/.

Standard library only (writes PNGs with zlib), so it runs on any Python 3.
Usage:  python tools/gen_textures.py
The generated PNGs are committed, so this only needs re-running to change them.
"""

import math
import os
import random
import struct
import zlib

OUT_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "assets", "textures")


def write_png(path, width, height, pixels):
    """pixels: list of (r, g, b) tuples, row-major, top row first."""
    raw = bytearray()
    for y in range(height):
        raw.append(0)  # filter type: none
        for x in range(width):
            raw.extend(pixels[y * width + x])

    def chunk(tag, data):
        c = struct.pack(">I", len(data)) + tag + data
        return c + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(raw), 9))
    png += chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)


def tileable_value_noise(size, cells, rng):
    """Smooth value noise that wraps at the edges so the texture tiles seamlessly."""
    lattice = [[rng.random() for _ in range(cells)] for _ in range(cells)]
    out = []
    for y in range(size):
        for x in range(size):
            fx, fy = x / size * cells, y / size * cells
            x0, y0 = int(fx), int(fy)
            tx, ty = fx - x0, fy - y0
            # smoothstep interpolation
            tx, ty = tx * tx * (3 - 2 * tx), ty * ty * (3 - 2 * ty)
            x1, y1 = (x0 + 1) % cells, (y0 + 1) % cells
            a = lattice[y0][x0] * (1 - tx) + lattice[y0][x1] * tx
            b = lattice[y1][x0] * (1 - tx) + lattice[y1][x1] * tx
            out.append(a * (1 - ty) + b * ty)
    return out


def clamp8(v):
    return max(0, min(255, int(v)))


def grass(size=256):
    """Clean lawn: gentle low-contrast variation plus fine vertical blade streaks.
    Large-scale color variation is added in the shader (world-space noise), so the
    texture itself stays calm and doesn't show obvious repeating blotches."""
    rng = random.Random(7)
    soft = tileable_value_noise(size, 6, rng)
    fine = tileable_value_noise(size, 64, rng)
    pixels = []
    for y in range(size):
        for x in range(size):
            i = y * size + x
            n = 0.6 * soft[i] + 0.4 * fine[i]
            # Thin blade streaks: hashed per column, stretched along Y.
            blade = fine[((y // 3) * size + x) % (size * size)]
            r = 72 + 22 * n + 10 * blade
            g = 128 + 34 * n + 16 * blade
            b = 48 + 12 * n
            s = rng.random()
            if s > 0.992:  # rare tiny light flecks
                r, g, b = r + 18, g + 22, b + 8
            pixels.append((clamp8(r), clamp8(g), clamp8(b)))
    return pixels


def dirt(size=256):
    """Packed-dirt road: smooth light-brown base, fine grain and a few pebbles.
    Texture U runs across the road, V along it."""
    rng = random.Random(23)
    soft = tileable_value_noise(size, 8, rng)
    fine = tileable_value_noise(size, 48, rng)
    pixels = []
    for y in range(size):
        for x in range(size):
            i = y * size + x
            n = 0.55 * soft[i] + 0.45 * fine[i]
            r, g, b = 150 + 28 * n, 122 + 22 * n, 86 + 16 * n
            u = x / size
            # Slightly worn (lighter) center line where most feet go.
            center = math.exp(-((u - 0.5) / 0.22) ** 2)
            r, g, b = r + 8 * center, g + 7 * center, b + 5 * center
            s = rng.random()
            if s > 0.993:
                r, g, b = r - 30, g - 28, b - 24  # small dark pebbles
            elif s > 0.986:
                r, g, b = r + 22, g + 20, b + 18  # light grit
            pixels.append((clamp8(r), clamp8(g), clamp8(b)))
    return pixels

def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    write_png(os.path.join(OUT_DIR, "grass.png"), 256, 256, grass())
    write_png(os.path.join(OUT_DIR, "dirt.png"), 256, 256, dirt())
    print("Wrote grass.png and dirt.png to", os.path.normpath(OUT_DIR))


if __name__ == "__main__":
    main()
