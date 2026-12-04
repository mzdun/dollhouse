"""Generates data/icons/house-document.svg: the file icon of a .house project.

The plan of data/artwork/blueprint.svg (same walls, doors and windows, in
centimeters on the wall axes), without the furniture, fixtures and labels, on a
portrait page with a folded corner and a title block reduced to shapes. Drawn
on a 256 x 256 grid, so the thin lines fall on whole pixels at 256 px.
"""

import math
import sys

# the plan, as in blueprint.py
WALLS = [
    ("h", 0, 0, 960, "outer", [(60, 240), (560, 760)]),
    ("h", 1020, 0, 960, "outer", [(420, 520)]),
    ("v", 0, 0, 1020, "outer", [(780, 880)]),
    ("v", 960, 0, 1020, "outer", [(100, 340), (600, 800)]),
    ("v", 300, 0, 1020, "main", [(470, 560), (760, 840)]),
    ("h", 420, 300, 630, "main", [(520, 610)]),
    ("v", 630, 420, 1020, "main", [(680, 820)]),
    ("h", 600, 0, 300, "detail", []),
]
WINDOWS = [
    ("h", 0, 60, 240),
    ("h", 0, 560, 760),
    ("v", 0, 780, 880),
    ("v", 960, 100, 340),
    ("v", 960, 600, 800),
]
DOORS = [
    ("h", 1020, 420, 520, "a", -1),
    ("h", 420, 520, 610, "b", -1),
    ("v", 300, 470, 560, "b", -1),
    ("v", 300, 760, 840, "a", -1),
]
# in pixels: thick enough to read at 256 px
THICKNESS = {"outer": 4.0, "main": 2.0, "detail": 1.5}
KIND = {(w[0], w[1]): w[4] for w in WALLS}

# the page: x 36..220, y 8..248, the corner folded along x - y = 168
PAGE_L, PAGE_T, PAGE_R, PAGE_B = 36, 8, 220, 248
FOLD = 44  # the flap is a right triangle with legs this long
SCALE = 0.125  # px per cm
# where the plan origin lands: the outer walls of the plan alone (124 x 131.5
# px) have the same 21.5 px of the sheet on every side, between the border of
# the sheet (44.5..211.5 across, from 16.5 down) and the title block (from
# 191.5); the dimension marks and the entrance fall into that margin, wherever
# they fall; whole pixels keep the outer walls crisp
OX, OY = 68.0, 40.0


def X(x):
    return OX + SCALE * x


def Y(y):
    return OY + SCALE * y


def f(v):
    s = f"{v:.2f}".rstrip("0").rstrip(".")
    return "0" if s == "-0" else s


out = []
emit = out.append

fx = PAGE_R - FOLD  # where the fold meets the top edge
fy = PAGE_T + FOLD  # where it meets the right edge

emit('<?xml version="1.0" encoding="UTF-8"?>')
emit(
    "<svg xmlns='http://www.w3.org/2000/svg' width='256px' height='256px' viewBox='0 0 256 256' "
    "version='1.1' fill='none'>"
)
emit("    <title>Dollhouse project</title>")
emit("""    <desc>
        The file icon of a .house project: the floor plan of data/artwork/blueprint.svg on a page with a folded
        corner, without the furniture, the fixtures and the labels, and with the title block reduced to shapes.
    </desc>""")
emit(f"""    <defs>
        <linearGradient id="paper" x1="{PAGE_L}" y1="{PAGE_T}" x2="{PAGE_R}" y2="{PAGE_B}" gradientUnits="userSpaceOnUse">
            <stop offset="0" stop-color="#3057E1" />
            <stop offset="1" stop-color="#002882" />
        </linearGradient>
        <linearGradient id="flap" x1="{fx}" y1="{fy}" x2="{fx + FOLD / 2}" y2="{fy - FOLD / 2}" gradientUnits="userSpaceOnUse">
            <stop offset="0" stop-color="#ced8f7" />
            <stop offset="1" stop-color="#8ea6ef" />
        </linearGradient>
        <style>
            .line {{ fill: none; stroke: #ffffff; stroke-linecap: butt; stroke-linejoin: miter; }}
            .border {{ stroke-width: 1; stroke-opacity: 0.55; }}
            .thin {{ stroke-width: 1; stroke-opacity: 0.8; }}
            .swing {{ stroke-width: 1; stroke-opacity: 0.5; }}
            .wall {{ fill: #ffffff; }}
            .glass {{ fill: #9fb4f2; }}
        </style>
    </defs>""")

# ---- page: the shadow, the paper, the grid
emit('    <g id="page">')
shadow = f"M{PAGE_L + 2},{PAGE_T + 2} H{fx + 2} L{PAGE_R + 2},{fy + 2} V{PAGE_B + 2} H{PAGE_L + 2} z"
emit(f'        <path fill="#000814" fill-opacity="0.18" d="{shadow}" />')
emit(f'        <path fill="url(#paper)" d="M{PAGE_L},{PAGE_T} H{fx} L{PAGE_R},{fy} V{PAGE_B} H{PAGE_L} z" />')
# the grid, every 16 px, in line with the plan; plain lines cut to the page,
# as the SVG renderer of ImageMagick draws neither patterns nor clip paths
diag_page = fx - PAGE_T  # x - y on the fold
grid = []
x = PAGE_L + (OX - PAGE_L) % 16 + 0.5
while x < PAGE_R:
    top = max(PAGE_T, x - diag_page)
    grid.append(f"M{f(x)},{f(top)} V{PAGE_B}")
    x += 16
y = PAGE_T + (OY - PAGE_T) % 16 + 0.5
while y < PAGE_B:
    right = min(PAGE_R, y + diag_page)
    grid.append(f"M{PAGE_L},{f(y)} H{f(right)}")
    y += 16
emit(f'        <path stroke="#ffffff" stroke-opacity="0.12" stroke-width="1" d="{" ".join(grid)}" />')
emit("    </g>")

# ---- the border of the sheet, 8 px in, its corner cut hidden under the flap
inset = 8
b_l, b_t, b_r, b_b = PAGE_L + inset + 0.5, PAGE_T + inset + 0.5, PAGE_R - inset - 0.5, PAGE_B - inset - 0.5
# x - y on the corner cut: 6 px from the fold toward the corner, so the whole
# cut, (178.5, 16.5) to (211.5, 49.5), stays under the flap
diag = (fx - PAGE_T) - 6
emit('    <g id="sheet">')
emit(
    f'        <path class="line border" d="M{f(b_l)},{f(b_t)} H{f(b_t + diag)} '
    f'L{f(b_r)},{f(b_r - diag)} V{f(b_b)} H{f(b_l)} z" />'
)
emit("    </g>")

# ---- the plan
emit('    <g id="plan">')
# overall dimensions, left and bottom, without numbers
dim = []
lx = X(0) - 12.5
dim.append(f"M{f(lx)},{f(Y(0))} V{f(Y(1020))}")
for y in (0, 1020):
    dim.append(f"M{f(lx - 3)},{f(Y(y))} H{f(lx + 3)}")
by = Y(1020) + 9.5
dim.append(f"M{f(X(0))},{f(by)} H{f(X(960))}")
for x in (0, 960):
    dim.append(f"M{f(X(x))},{f(by - 3)} V{f(by + 3)}")
emit(f'        <path class="line thin" d="{" ".join(dim)}" />')

# the walls, with the openings cut out
for axis, at, start, end, kind, openings in WALLS:
    t = THICKNESS[kind] / SCALE  # back to centimeters
    edges = [start - t / 2]
    for a, b in sorted(openings):
        edges += [a, b]
    edges.append(end + t / 2)
    for i in range(0, len(edges), 2):
        a, b = edges[i], edges[i + 1]
        if axis == "h":
            x0, y0, x1, y1 = a, at - t / 2, b, at + t / 2
        else:
            x0, y0, x1, y1 = at - t / 2, a, at + t / 2, b
        emit(
            f'        <rect class="wall" x="{f(X(x0))}" y="{f(Y(y0))}" '
            f'width="{f(X(x1) - X(x0))}" height="{f(Y(y1) - Y(y0))}" />'
        )

# the windows: a lighter bar across the opening, so the outer walls stay one
# shape
for axis, at, a, b in WINDOWS:
    t = THICKNESS[KIND[(axis, at)]] / SCALE
    if axis == "h":
        x0, y0, x1, y1 = a, at - t / 2, b, at + t / 2
    else:
        x0, y0, x1, y1 = at - t / 2, a, at + t / 2, b
    emit(
        f'        <rect class="glass" x="{f(X(x0))}" y="{f(Y(y0))}" '
        f'width="{f(X(x1) - X(x0))}" height="{f(Y(y1) - Y(y0))}" />'
    )

# the doors: the leaf and the swing
for axis, at, a, b, hinge, side in DOORS:
    t = THICKNESS[KIND[(axis, at)]] / SCALE
    width = b - a
    h, other = (a, b) if hinge == "a" else (b, a)
    face = at + side * t / 2
    if axis == "h":
        hx, hy, lx_, ly_, ox, oy = h, face, h, face + side * width, other, face
    else:
        hx, hy, lx_, ly_, ox, oy = face, h, face + side * width, h, face, other
    cross = (lx_ - hx) * (oy - hy) - (ly_ - hy) * (ox - hx)
    sweep = 1 if cross > 0 else 0
    r = width * SCALE
    emit(
        f'        <path class="line swing" d="M{f(X(lx_))},{f(Y(ly_))} '
        f'A{f(r)},{f(r)} 0 0 {sweep} {f(X(ox))},{f(Y(oy))}" />'
    )
    emit(f'        <path class="line thin" d="M{f(X(hx))},{f(Y(hy))} L{f(X(lx_))},{f(Y(ly_))}" />')

# the entrance, pointing in
ex = X(470)
ey = Y(1020) + 2.5
emit(f'        <path fill="#ffffff" d="M{f(ex)},{f(ey)} l3.5,5 h-7 z" />')
emit("    </g>")

# ---- the title block, as shapes
tb_t = 191.5
emit('    <g id="title-block">')
emit(f'        <path class="line border" d="M{f(b_l)},{tb_t} H{f(b_r)} M172.5,{tb_t} V{f(b_b)}" />')
emit('        <rect fill="#ffffff" x="53" y="201" width="104" height="8" />')
emit('        <rect fill="#ffffff" fill-opacity="0.6" x="53" y="215" width="84" height="2" />')
emit('        <rect fill="#ffffff" fill-opacity="0.6" x="53" y="221" width="64" height="2" />')
emit('        <rect fill="#ffffff" fill-opacity="0.6" x="53" y="227" width="44" height="2" />')
# a north arrow in the cell on the right
nx, ny = 192.5, 215.5
emit(f'        <circle class="line thin" cx="{nx}" cy="{ny}" r="12" />')
emit(f'        <path fill="#ffffff" d="M{nx},{ny - 9.5} L{nx + 5.5},{ny + 7} L{nx},{ny + 3.5} L{nx - 5.5},{ny + 7} z" />')
emit("    </g>")

# ---- the flap, folded down over the page, with its shadow
emit('    <g id="flap">')
emit(f'        <path fill="#000814" fill-opacity="0.3" d="M{fx},{PAGE_T} L{fx - 3},{fy + 3} L{PAGE_R},{fy} z" />')
emit(f'        <path fill="url(#flap)" d="M{fx},{PAGE_T} V{fy - 4} q0,4 4,4 H{PAGE_R} z" />')
emit(f'        <path stroke="#ffffff" stroke-opacity="0.8" stroke-width="1" d="M{fx},{PAGE_T} L{PAGE_R},{fy}" />')
emit("    </g>")
emit("</svg>")

target = sys.argv[1]
with open(target, "w", encoding="utf-8", newline="\n") as file:
    file.write("\n".join(out) + "\n")
print(target)
