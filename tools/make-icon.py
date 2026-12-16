#!/usr/bin/env python3
"""Draws the program icon resources/Icon/ScratchNotes.png (512 x 512): a staff on a dark tile with a
hand-drawn eighth note in the accent colour, and packaging/windows/ScratchNotes.ico for the installer. Needs
Pillow; run once after a design change."""

import math
from pathlib import Path

from PIL import Image, ImageDraw

SIZE = 512
SCALE = 4  # drawn larger and scaled down for smooth edges
BACKGROUND = (30, 34, 39, 255)
STAFF = (214, 217, 221, 255)
ACCENT = (245, 158, 11, 255)
RECORD = (208, 48, 48, 255)


def main():
    size = SIZE * SCALE
    image = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    draw.rounded_rectangle([0, 0, size - 1, size - 1], radius=size // 6, fill=BACKGROUND)
    left, right = size * 0.12, size * 0.88
    gap = size * 0.09
    top = size * 0.30
    for line in range(5):
        y = top + line * gap
        draw.line([left, y, right, y], fill=STAFF, width=int(size * 0.012))
    # A slightly tilted note head on the third line, with stem and flag: a quick scribble.
    cx, cy = size * 0.42, top + 3 * gap
    rx, ry = size * 0.085, size * 0.062
    head = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    ImageDraw.Draw(head).ellipse([cx - rx, cy - ry, cx + rx, cy + ry], fill=ACCENT)
    image.alpha_composite(head.rotate(20, center=(cx, cy)))
    stem_x = cx + rx * 0.9
    stem_top = top - gap * 0.6
    draw.line([stem_x, cy - ry * 0.3, stem_x, stem_top], fill=ACCENT, width=int(size * 0.025))
    flag = [(stem_x, stem_top)]
    for step in range(1, 21):
        t = step / 20
        flag.append((stem_x + size * 0.16 * math.sin(t * math.pi * 0.8), stem_top + gap * 2.2 * t))
    draw.line(flag, fill=ACCENT, width=int(size * 0.025), joint="curve")
    # The record dot: the program records what it notates.
    r = size * 0.055
    dx, dy = size * 0.78, size * 0.78
    draw.ellipse([dx - r, dy - r, dx + r, dy + r], fill=RECORD)
    root = Path(__file__).resolve().parent.parent
    icon = image.resize((SIZE, SIZE), Image.LANCZOS)
    icon.save(root / "resources" / "Icon" / "ScratchNotes.png")
    icon.save(root / "packaging" / "windows" / "ScratchNotes.ico",
              sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])


if __name__ == "__main__":
    main()
