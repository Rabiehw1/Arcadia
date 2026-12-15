# SPDX-License-Identifier: GPL-2.0-or-later
"""Render Arcadia's interface mask and Windows icon. Requires Pillow and resvg-py."""
import io
import math
from pathlib import Path
from xml.etree import ElementTree

from PIL import Image
from resvg_py import svg_to_bytes

ROOT = Path(__file__).resolve().parents[1]
TILE = 80


def stroke(path, width=1.7):
    return f'<path d="{path}" fill="none" stroke="white" stroke-width="{width}" stroke-linejoin="round" stroke-linecap="round"/>'


def fill(path):
    return f'<path fill="white" d="{path}"/>'


def circle(x, y, r):
    return f'<circle fill="white" cx="{x}" cy="{y}" r="{r}"/>'


def spiral():
    points = []
    for step in range(181):
        t = step / 180
        angle = (t - 1) * 5.3 * math.pi
        r = .3 + 10.3 * t
        points.append(f'{12+r*math.cos(angle):.3f} {12+r*math.sin(angle):.3f}')
    return stroke("M" + " L".join(points), 1.55)


def render(content, size):
    svg = f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24">{content}</svg>'
    return Image.open(io.BytesIO(svg_to_bytes(svg_string=svg, width=size, height=size))).convert("RGBA")


brand = fill("M0.6 18C1.8 10.3 6.8 5.1 12 4.6C17.3 5.1 22.2 10.3 23.4 18H17.6C16.7 13.8 14.7 11.4 12 10C9.3 11.4 7.3 13.8 6.4 18Z")
emblem = ElementTree.parse(ROOT / "design/xbox.svg").getroot().find("{*}path").attrib["d"]
# Row-major order matches desk::Icon in src/desk.h. The BMP stores one grayscale
# coverage channel; every control can tint the same mark for hover and selection.
icons = [
    brand,
    stroke("M12 5Q7 2 2 4V19Q7 17 12 20Q17 17 22 19V4Q17 2 12 5V20"),
    "".join(f'<rect x="{x}" y="{y}" width="3.6" height="3.6" rx=".6" fill="white"/>'
            for x in (3, 10, 17) for y in (3, 10, 17)),
    fill(emblem), spiral(),
    stroke("M9.6 2h4.8l.7 2.6 2 .9 2.4-1.2 2.3 4-1.9 1.9.1 2.4 1.8 1.9-2.4 4.1-2.5-1-2 .9-.7 2.5H9.6l-.7-2.6-2-.9-2.4 1.1-2.3-4 1.8-1.8v-2.6L2.2 8.4l2.3-4 2.4 1.1 2-.9z")
      + stroke("M15.5 12a3.5 3.5 0 1 1-7 0a3.5 3.5 0 1 1 7 0"),
    stroke("M16 16l5.1 5.1M18 10.3a7.7 7.7 0 1 1-15.4 0a7.7 7.7 0 1 1 15.4 0"),
    stroke("M8 5h13M8 12h13M8 19h13", 1.9) + "".join(circle(3,y,1.35) for y in (5,12,19)),
    stroke("M3 3h7v7H3zM14 3h7v7h-7zM3 14h7v7H3zM14 14h7v7h-7z"),
    stroke("M5.8 2.8h12.4v18.5L12 17.1l-6.2 4.2z"),
    fill("M5.8 2.8h12.4v18.5L12 17.1l-6.2 4.2z"),
    "".join(circle(x,12,1.8) for x in (4,12,20)),
    fill("M5.8 2.8 21.4 12 5.8 21.2z"),
    stroke("M5 9l7 7 7-7"), stroke("M5 15l7-7 7 7"),
    stroke("M7 6h10q3 0 4 4l1 6q0 4-3 3l-4-3H9l-4 3q-3 1-3-3l1-6q1-4 4-4zM7 9v5M4.5 11.5h5") + circle(16,11,1) + circle(19,13,1),
    stroke("M20.5 8A9 9 0 1 0 21 15M20.5 3v5h-5"),
    stroke("M2 6h7l2 2h11v12H2z"), stroke("M6 6l12 12M18 6 6 18"),
    # Saturn. Leave a clear gap between the planet and the near edge of its ring.
    fill("M3.8 14.7A8.6 8.6 0 0 1 18.9 6.8Q13 12 3.8 14.7Z "
         "M6.3 18.4Q14 16.5 20.5 10.9A8.6 8.6 0 0 1 6.3 18.4Z") +
    stroke("M4.1 12.5C-5 20 9 17.2 17 11.1C23.9 6.1 24.1 3.1 17.4 5.3", 1.8),
    fill(ElementTree.parse(ROOT / "design/playstation.svg").getroot().find("{*}path").attrib["d"]),
    # Two faces of the Nintendo 64 block N.
    fill("M1.5 5L5 6.5L8.1 15V7.8L11.4 9.2V23L8 21.5L4.8 13V20.2L1.5 18.7Z "
         "M12.6 9.2L16 7.8L19.2 13.8V6.5L22.5 5V18.7L19.1 20.2L15.9 14.2V21.6L12.6 23Z "
         "M2.2 4L5.6 2.5L12 5.2L18.4 2.5L21.8 4L12 8.1Z "
         "M8.1 2.2L12 .6L15.9 2.2L12 3.8Z")
]
columns = 5
rows = math.ceil(len(icons) / columns)
mask = Image.new("L", (TILE*columns,TILE*rows))
for i, icon in enumerate(icons):
    mask.paste(render(icon,TILE-4).getchannel("A"), ((i%columns)*TILE+2,(i//columns)*TILE+2))
mask.save(ROOT / "assets/interface.bmp")
icon = render(brand.replace('fill="white"', 'fill="#0624b5"'),256)
icon.save(ROOT / "design/arcadia.ico", sizes=[(s,s) for s in (16,24,32,48,64,128,256)])
