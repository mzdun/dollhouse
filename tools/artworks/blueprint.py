"""Generates data/artwork/blueprint.svg: a single-storey flat as a blueprint.

All plan coordinates are in centimeters, on the wall centerlines, with the
origin at the top-left corner of the outer walls. The skeleton (outer walls,
partitions at x=300, x=630, y=420) follows the plan of the app icon (walls at
10, 21 and 14 of its 32x34 grid, 30 cm a unit).
"""

import math
import sys

S = 0.75  # px per cm
PX, PY = 150.0, 140.0  # where the plan origin lands on the canvas
W, H = 1600, 1000

OUTER = 30
MAIN = 15
DETAIL = 10


def X(x):
    return PX + S * x


def Y(y):
    return PY + S * y


def f(v):
    s = f"{v:.2f}".rstrip("0").rstrip(".")
    return "0" if s == "-0" else s


def pt(x, y):
    return f"{f(X(x))},{f(Y(y))}"


out = []


def emit(line=""):
    out.append(line)


# ---------------------------------------------------------------- walls
# (axis, at, start, end, thickness, kind, openings)
# axis "h": a horizontal wall at y=at from x=start to x=end
WALLS = [
    # outer shell
    ("h", 0, 0, 960, OUTER, "outer", [(60, 240), (560, 760)]),
    ("h", 1020, 0, 960, OUTER, "outer", [(420, 520)]),
    ("v", 0, 0, 1020, OUTER, "outer", [(780, 880)]),
    ("v", 960, 0, 1020, OUTER, "outer", [(100, 340), (600, 800)]),
    # main partitions (the icon)
    ("v", 300, 0, 1020, MAIN, "main", [(470, 560), (760, 840)]),
    ("h", 420, 300, 630, MAIN, "main", [(520, 610)]),
    ("v", 630, 420, 1020, MAIN, "main", [(680, 820)]),
    # detail partitions
    ("h", 600, 0, 300, DETAIL, "detail", []),
]

WINDOWS = [
    ("h", 0, 60, 240),
    ("h", 0, 560, 760),
    ("v", 0, 780, 880),
    ("v", 960, 100, 340),
    ("v", 960, 600, 800),
]

# (axis, at, a, b, hinge ("a"|"b"), side (+1 toward larger coordinate))
DOORS = [
    ("h", 1020, 420, 520, "a", -1),  # entrance
    ("h", 420, 520, 610, "b", -1),  # hall -> living
    ("v", 300, 470, 560, "b", -1),  # hall -> bedroom
    ("v", 300, 760, 840, "a", -1),  # hall -> bathroom
]

WALL_THICKNESS = {(w[0], w[1]): w[4] for w in WALLS}


def wall_pieces(axis, at, start, end, t, openings):
    """Solid rectangles of a wall, as (x0, y0, x1, y1) in cm."""
    edges = [start - t / 2]
    for a, b in sorted(openings):
        edges += [a, b]
    edges.append(end + t / 2)
    pieces = []
    for i in range(0, len(edges), 2):
        a, b = edges[i], edges[i + 1]
        if axis == "h":
            pieces.append((a, at - t / 2, b, at + t / 2))
        else:
            pieces.append((at - t / 2, a, at + t / 2, b))
    return pieces


def rect_cm(x0, y0, x1, y1, cls=None, extra=""):
    c = f' class="{cls}"' if cls else ""
    return (
        f'<rect{c} x="{f(X(x0))}" y="{f(Y(y0))}" width="{f(S * (x1 - x0))}" '
        f'height="{f(S * (y1 - y0))}"{extra} />'
    )


# ---------------------------------------------------------------- rooms
# clear rectangles, for the areas; the open plan splits at the face of the
# hall wall
ROOMS = [
    ("01", "LIVING ROOM", [(307.5, 15, 945, 412.5)], (470, 140)),
    ("02", "KITCHEN", [(637.5, 412.5, 945, 1005)], (810, 470)),
    ("03", "HALL", [(307.5, 427.5, 622.5, 1005)], (465, 640)),
    ("04", "BEDROOM", [(15, 15, 295, 595)], (155, 500)),
    ("05", "BATHROOM", [(15, 605, 292.5, 1005)], (175, 860)),
]


def area(rects):
    return sum((x1 - x0) * (y1 - y0) for x0, y0, x1, y1 in rects) / 10000


def simple_plan(tx, ty):
    """The centerlines of the walls, broken by the doors, not by the windows."""
    windows = {(w[0], w[1], w[2], w[3]) for w in WINDOWS}
    segments = []
    for axis, at, start, end_, t, kind, openings in WALLS:
        edges = [start]
        for a, b in sorted(openings):
            if (axis, at, a, b) in windows:
                continue
            edges += [a, b]
        edges.append(end_)
        for i in range(0, len(edges), 2):
            a, b = edges[i], edges[i + 1]
            if axis == "h":
                segments.append(f"M{f(tx(a))},{f(ty(at))} H{f(tx(b))}")
            else:
                segments.append(f"M{f(tx(at))},{f(ty(a))} V{f(ty(b))}")
    return " ".join(segments)


# ---------------------------------------------------------------- document
emit('<?xml version="1.0" encoding="UTF-8"?>')
emit(
    f'<svg xmlns="http://www.w3.org/2000/svg" '
    f'xmlns:inkscape="http://www.inkscape.org/namespaces/inkscape" '
    f'width="{W}" height="{H}" viewBox="0 0 {W} {H}" version="1.1">'
)
emit("    <title>Dollhouse blueprint: flat 01, ground floor</title>")
emit("""    <desc>
        A single-storey flat drawn as a blueprint, the source for banners, application icons and document icons.

        The flat follows the plan of the application icon: the outer walls, the partition between the bedroom and
        the rest (x = 10 of the 32 x 34 icon grid), the one between the hall and the kitchen (x = 21) and the one
        between the hall and the living room (y = 14), 30 cm a unit. Plan coordinates are in centimeters, drawn at
        0.75 px a centimeter.

        Every kind of detail is a layer of its own (an Inkscape layer: a top-level group with an id), drawn from the
        back to the front: background, grid, sheet, axes, dimensions, furniture, fixtures, walls, openings, labels,
        title-block. To strip the drawing down, hide the layers from the end of that list: walls and openings alone
        are a floor plan, without the paper around it.

        The layer plan-simple, hidden, is the skeleton of the plan in the style of the icons: the centerlines of the
        walls, with round caps and the doorways as gaps. Shown alone over the background, it is the start of a new
        icon.
    </desc>""")

# ---- defs
emit("    <defs>")
emit("""        <linearGradient id="paper" x1="0" y1="0" x2="1" y2="1">
            <stop offset="0" stop-color="#3057E1" />
            <stop offset="1" stop-color="#002882" />
        </linearGradient>
        <radialGradient id="vignette" cx="0.45" cy="0.45" r="0.75">
            <stop offset="0.55" stop-color="#000814" stop-opacity="0" />
            <stop offset="1" stop-color="#000814" stop-opacity="0.45" />
        </radialGradient>
        <pattern id="grid-minor" width="7.5" height="7.5" patternUnits="userSpaceOnUse">
            <path d="M7.5,0 V7.5 H0" fill="none" stroke="#ffffff" stroke-opacity="0.05" stroke-width="0.5" />
        </pattern>
        <pattern id="grid-major" width="75" height="75" patternUnits="userSpaceOnUse" x="0" y="0">
            <rect width="75" height="75" fill="url(#grid-minor)" />
            <path d="M75,0 V75 H0" fill="none" stroke="#ffffff" stroke-opacity="0.12" stroke-width="0.75" />
        </pattern>
        <pattern id="hatch" width="6" height="6" patternUnits="userSpaceOnUse" patternTransform="rotate(45)">
            <rect width="6" height="6" fill="#1f45b8" />
            <path d="M0,0 V6" stroke="#ffffff" stroke-opacity="0.55" stroke-width="1" />
        </pattern>
        <style>
            .line { fill: none; stroke: #ffffff; stroke-linecap: round; stroke-linejoin: round; }
            .thin { stroke-width: 1; stroke-opacity: 0.85; }
            .hair { stroke-width: 0.6; stroke-opacity: 0.6; }
            .faint { stroke-width: 0.75; stroke-opacity: 0.35; }
            .wall-outline { fill: none; stroke: #ffffff; stroke-width: 3.5; stroke-linejoin: miter; }
            .wall-outer { fill: url(#hatch); }
            .wall-main { fill: #6f8ce8; }
            .wall-detail { fill: #5a7be2; }
            .glass { fill: #2a50cf; stroke: #ffffff; stroke-width: 0.8; }
            .furniture { fill: #ffffff; fill-opacity: 0.06; stroke: #ffffff; stroke-width: 1; stroke-opacity: 0.75;
                stroke-linejoin: round; }
            .fixture { fill: #ffffff; fill-opacity: 0.1; stroke: #ffffff; stroke-width: 1.1; stroke-linejoin: round; }
            .dashed { stroke-dasharray: 4 3; }
            .axis { fill: none; stroke: #ffffff; stroke-width: 0.75; stroke-opacity: 0.35;
                stroke-dasharray: 14 3 2 3; }
            .bubble { fill: #1d3fae; stroke: #ffffff; stroke-width: 1.2; }
            text { fill: #ffffff; font-family: 'Segoe UI', 'DejaVu Sans', 'Helvetica Neue', Arial, sans-serif; }
            .dim { font-size: 11px; fill-opacity: 0.85; text-anchor: middle; }
            .room { font-size: 15px; font-weight: 600; letter-spacing: 2px; text-anchor: middle; }
            .room-no { font-size: 11px; fill-opacity: 0.7; letter-spacing: 1px; text-anchor: middle; }
            .room-area { font-size: 12px; fill-opacity: 0.8; text-anchor: middle; }
            .axis-label { font-size: 13px; font-weight: 600; text-anchor: middle; dominant-baseline: central; }
            .brand { font-size: 46px; font-weight: 300; letter-spacing: 9px; }
            .tagline { font-size: 14px; fill-opacity: 0.8; letter-spacing: 1px; }
            .heading { font-size: 12px; font-weight: 600; letter-spacing: 3px; fill-opacity: 0.9; }
            .cell-label { font-size: 9px; letter-spacing: 1.5px; fill-opacity: 0.6; }
            .cell { font-size: 15px; letter-spacing: 1px; }
            .table { font-size: 12px; fill-opacity: 0.9; }
            .table-number { font-size: 12px; fill-opacity: 0.9; text-anchor: end; }
        </style>
    </defs>""")


def layer(id_, label, hidden=False):
    style = ' style="display:none"' if hidden else ""
    emit(f'    <g id="{id_}" inkscape:groupmode="layer" inkscape:label="{label}"{style}>')


def end():
    emit("    </g>")


# ---- background
layer("background", "Background")
emit(f'        <rect width="{W}" height="{H}" fill="url(#paper)" />')
emit(f'        <rect width="{W}" height="{H}" fill="url(#vignette)" />')
end()

# ---- grid (aligned with the plan: a minor line every 10 cm, a major one every meter)
layer("grid", "Grid")
emit(
    f'        <rect width="{W}" height="{H}" fill="url(#grid-major)" '
    f'transform="translate({f(PX % 75)},{f(PY % 75)})" />'
)
end()

# ---- sheet
layer("sheet", "Sheet")
emit(f'        <rect class="line thin" x="24" y="24" width="{W - 48}" height="{H - 48}" />')
emit(f'        <rect class="line hair" x="32" y="32" width="{W - 64}" height="{H - 64}" />')
# corner ticks every 100 px along the border
ticks = []
for x in range(100, W - 40, 100):
    ticks.append(f"M{x},24 v8 M{x},{H - 24} v-8")
for y in range(100, H - 40, 100):
    ticks.append(f"M24,{y} h8 M{W - 24},{y} h-8")
emit(f'        <path class="line hair" d="{" ".join(ticks)}" />')
end()

# ---- axes
COLUMNS = [("A", 0), ("B", 300), ("C", 630), ("D", 960)]
ROWS = [("1", 0), ("2", 420), ("3", 600), ("4", 1020)]
BUBBLE_TOP = 58
BUBBLE_LEFT = 62
layer("axes", "Axes")
for name, x in COLUMNS:
    emit(f'        <path class="axis" d="M{f(X(x))},{BUBBLE_TOP + 12} V{f(Y(1020) + 20)}" />')
for name, y in ROWS:
    emit(f'        <path class="axis" d="M{BUBBLE_LEFT + 12},{f(Y(y))} H{f(X(960) + 20)}" />')
for name, x in COLUMNS:
    emit(f'        <circle class="bubble" cx="{f(X(x))}" cy="{BUBBLE_TOP}" r="12" />')
    emit(f'        <text class="axis-label" x="{f(X(x))}" y="{BUBBLE_TOP}">{name}</text>')
for name, y in ROWS:
    emit(f'        <circle class="bubble" cx="{BUBBLE_LEFT}" cy="{f(Y(y))}" r="12" />')
    emit(f'        <text class="axis-label" x="{BUBBLE_LEFT}" y="{f(Y(y))}">{name}</text>')
end()


# ---- dimensions
def dim_h(y_px, stops, label_above=True, outer_ext=None):
    """A horizontal chain at canvas y, through plan x stops."""
    lines = [f"M{f(X(stops[0]))},{f(y_px)} H{f(X(stops[-1]))}"]
    for x in stops:
        lines.append(f"M{f(X(x) - 3)},{f(y_px + 3)} L{f(X(x) + 3)},{f(y_px - 3)}")
        lines.append(f"M{f(X(x))},{f(y_px - 6)} V{f(y_px + 6)}")
    emit(f'        <path class="line thin" d="{" ".join(lines)}" />')
    for a, b in zip(stops, stops[1:]):
        ty = y_px - 5 if label_above else y_px + 14
        emit(f'        <text class="dim" x="{f((X(a) + X(b)) / 2)}" y="{f(ty)}">{b - a:g}</text>')


def dim_v(x_px, stops, label_left=True):
    lines = [f"M{f(x_px)},{f(Y(stops[0]))} V{f(Y(stops[-1]))}"]
    for y in stops:
        lines.append(f"M{f(x_px - 3)},{f(Y(y) + 3)} L{f(x_px + 3)},{f(Y(y) - 3)}")
        lines.append(f"M{f(x_px - 6)},{f(Y(y))} H{f(x_px + 6)}")
    emit(f'        <path class="line thin" d="{" ".join(lines)}" />')
    for a, b in zip(stops, stops[1:]):
        cx = x_px - 6 if label_left else x_px + 6
        cy = (Y(a) + Y(b)) / 2
        emit(
            f'        <text class="dim" x="{f(cx)}" y="{f(cy)}" '
            f'transform="rotate(-90 {f(cx)} {f(cy)})">{b - a:g}</text>'
        )


layer("dimensions", "Dimensions")
# the axes, then the whole
dim_h(Y(0) - 34, [0, 300, 630, 960])
dim_h(Y(0) - 54, [0, 960])
# openings along the top wall
dim_h(Y(0) - 14, [0, 60, 240, 560, 760, 960])
dim_v(X(0) - 26, [0, 420, 600, 1020])
dim_v(X(0) - 46, [0, 1020])
dim_v(X(960) + 30, [0, 100, 340, 600, 800, 1020], label_left=False)
dim_h(Y(1020) + 30, [0, 300, 420, 520, 630, 960], label_above=False)
# witness lines from the plan to the chains
wit = []
for x in [0, 300, 630, 960]:
    wit.append(f"M{f(X(x))},{f(Y(0) - 20)} V{f(Y(0) - 60)}")
for y in [0, 420, 600, 1020]:
    wit.append(f"M{f(X(0) - 20)},{f(Y(y))} H{f(X(0) - 52)}")
emit(f'        <path class="line faint" d="{" ".join(wit)}" />')
end()

# ---- furniture
layer("furniture", "Furniture")


def r(x0, y0, x1, y1, cls="furniture", rx=None):
    extra = f' rx="{f(rx * S)}"' if rx else ""
    emit("        " + rect_cm(x0, y0, x1, y1, cls, extra))


def path(d_cm, cls="furniture"):
    emit(f'        <path class="{cls}" d="{d_cm}" />')


def circle(x, y, rad, cls="furniture"):
    emit(f'        <circle class="{cls}" cx="{f(X(x))}" cy="{f(Y(y))}" r="{f(rad * S)}" />')


# living room: sofa, coffee table, rug, armchair, TV, dining
r(335, 222, 495, 325, "furniture dashed")  # rug
r(320, 337, 510, 425, rx=8)  # sofa
r(330, 337, 500, 357, rx=4)  # backrest
for x0 in (330, 387, 444):
    r(x0, 360, x0 + 56, 415, rx=4)  # cushions
r(370, 250, 460, 300, rx=4)  # coffee table
r(330, 15, 480, 55, rx=2)  # TV console
path(f"M{pt(345, 62)} L{pt(465, 62)}", "line thin")  # TV
r(520, 205, 595, 290, rx=10)  # armchair
r(520, 205, 540, 290, rx=6)
r(760, 190, 900, 290, rx=4)  # dining table
for x in (785, 830, 875):
    circle(x, 172, 14)
    circle(x, 308, 14)
circle(742, 240, 14)
circle(918, 240, 14)
# plants
circle(925, 40, 16)
circle(925, 40, 8)

# bedroom: bed, nightstands, wardrobe, desk
r(15, 260, 215, 420, rx=4)  # bed
r(15, 260, 55, 420, rx=4)  # headboard side
r(60, 272, 100, 335, rx=8)  # pillows
r(60, 345, 100, 408, rx=8)
path(f"M{pt(130, 260)} L{pt(130, 420)}", "line hair")  # duvet fold
r(15, 215, 55, 255, rx=3)  # nightstands
r(15, 425, 55, 465, rx=3)
r(232, 40, 292, 250)  # wardrobe
path(
    f"M{pt(232, 145)} L{pt(292, 145)} M{pt(238, 50)} L{pt(286, 135)} M{pt(238, 155)} L{pt(286, 240)}",
    "line hair",
)
r(70, 15, 190, 70, rx=2)  # desk
circle(130, 98, 22)  # chair

# hall: shoe cabinet, bench, coat rack
r(582, 890, 622, 1000)
r(307.5, 900, 347.5, 1000)  # bench
for y in (480, 520, 560, 600):
    circle(612, y, 5)  # coat hooks

# kitchen: island with stools
r(710, 560, 800, 760, rx=4)
for y in (600, 660, 720):
    circle(690, y, 13)
end()

# ---- fixtures
layer("fixtures", "Fixtures")
# kitchen counters
r(885, 470, 945, 945, "fixture")
r(700, 945, 945, 1005, "fixture")
# sink under the window
r(893, 660, 937, 740, "fixture", rx=4)
r(898, 666, 932, 734, "furniture", rx=3)
circle(915, 700, 3, "fixture")
# hob
for x, y, rad in ((780, 960, 9), (780, 990, 7), (810, 960, 7), (810, 990, 9)):
    circle(x, y, rad, "fixture")
r(762, 948, 828, 1002, "furniture dashed")
# fridge
r(640, 940, 698, 1005, "fixture")
path(f"M{pt(640, 940)} L{pt(698, 1005)} M{pt(698, 940)} L{pt(640, 1005)}", "line hair")
# bathroom: WC, basin, washing machine, tub
r(40, 605, 85, 623, "fixture", rx=3)  # cistern
emit(
    f'        <ellipse class="fixture" cx="{f(X(62.5))}" cy="{f(Y(650))}" rx="{f(19 * S)}" ry="{f(27 * S)}" />'
)
r(120, 605, 180, 650, "fixture", rx=6)  # basin
emit(
    f'        <ellipse class="furniture" cx="{f(X(150))}" cy="{f(Y(630))}" rx="{f(22 * S)}" ry="{f(14 * S)}" />'
)
r(222, 605, 282, 665, "fixture", rx=4)  # washing machine
circle(252, 635, 20, "furniture")
r(15, 930, 185, 1005, "fixture", rx=8)  # tub
r(25, 940, 175, 995, "furniture", rx=20)
circle(160, 967.5, 3, "fixture")
end()

# ---- walls
layer("walls", "Walls")
pieces = {kind: [] for kind in ("outer", "main", "detail")}
for axis, at, start, end_, t, kind, openings in WALLS:
    pieces[kind] += wall_pieces(axis, at, start, end_, t, openings)
emit('        <g id="walls-outline">')
for kind in ("outer", "main", "detail"):
    for p in pieces[kind]:
        emit("            " + rect_cm(*p, "wall-outline"))
emit("        </g>")
emit('        <g id="walls-fill">')
for kind in ("outer", "main", "detail"):
    for p in pieces[kind]:
        emit("            " + rect_cm(*p, f"wall-{kind}"))
emit("        </g>")
end()

# ---- openings
layer("openings", "Doors and windows")
for axis, at, a, b in WINDOWS:
    t = WALL_THICKNESS[(axis, at)]
    if axis == "h":
        emit("        " + rect_cm(a, at - t / 2, b, at + t / 2, "glass"))
        d = f"M{pt(a, at - 3)} L{pt(b, at - 3)} M{pt(a, at + 3)} L{pt(b, at + 3)}"
        # sills, past the wall on the outside
        out_side = -1 if at == 0 else 1
        d += f" M{pt(a - 5, at + out_side * (t / 2 + 4))} L{pt(b + 5, at + out_side * (t / 2 + 4))}"
    else:
        emit("        " + rect_cm(at - t / 2, a, at + t / 2, b, "glass"))
        d = f"M{pt(at - 3, a)} L{pt(at - 3, b)} M{pt(at + 3, a)} L{pt(at + 3, b)}"
        out_side = -1 if at == 0 else 1
        d += f" M{pt(at + out_side * (t / 2 + 4), a - 5)} L{pt(at + out_side * (t / 2 + 4), b + 5)}"
    emit(f'        <path class="line thin" d="{d}" />')

for axis, at, a, b, hinge, side in DOORS:
    t = WALL_THICKNESS[(axis, at)]
    width = b - a
    h, other = (a, b) if hinge == "a" else (b, a)
    face = at + side * t / 2
    if axis == "h":
        hx, hy = h, face
        lx, ly = h, face + side * width
        ox, oy = other, face
    else:
        hx, hy = face, h
        lx, ly = face + side * width, h
        ox, oy = face, other
    # sweep flag: the arc from the leaf tip back to the other jamb
    cross = (lx - hx) * (oy - hy) - (ly - hy) * (ox - hx)
    sweep = 1 if cross > 0 else 0
    emit(
        f'        <path class="line hair dashed" d="M{pt(lx, ly)} '
        f'A{f(width * S)},{f(width * S)} 0 0 {sweep} {pt(ox, oy)}" />'
    )
    # the leaf, 4 cm thick
    if axis == "h":
        x0, x1 = sorted((hx, hx + (4 if hinge == "a" else -4)))
        y0, y1 = sorted((hy, ly))
    else:
        y0, y1 = sorted((hy, hy + (4 if hinge == "a" else -4)))
        x0, x1 = sorted((hx, lx))
    emit("        " + rect_cm(x0, y0, x1, y1, "fixture"))
# the open doorway between the hall and the kitchen: the line of the floor
emit(f'        <path class="line hair dashed" d="M{pt(630, 680)} L{pt(630, 820)}" />')
# the entrance: a marker pointing in, outside the door
emit(f'        <path fill="#ffffff" d="M{pt(470, 1036)} L{pt(482, 1052)} L{pt(458, 1052)} z" />')
end()

# ---- labels
layer("labels", "Labels")
for no, name, rects, (lx, ly) in ROOMS:
    emit(f'        <text class="room-no" x="{f(X(lx))}" y="{f(Y(ly) - 18)}">{no}</text>')
    emit(f'        <text class="room" x="{f(X(lx))}" y="{f(Y(ly))}">{name}</text>')
    emit(f'        <text class="room-area" x="{f(X(lx))}" y="{f(Y(ly) + 16)}">{area(rects):.1f} m²</text>')
end()

# ---- title block
TX0, TX1 = 1010, 1550
layer("title-block", "Title block")
emit(f'        <path class="line thin" d="M{TX0},40 V{H - 40}" />')
emit(f'        <text class="brand" x="{TX0 + 28}" y="104">DOLLHOUSE</text>')
emit(f'        <text class="tagline" x="{TX0 + 30}" y="132">Your house, your furniture, in one place</text>')
emit(f'        <path class="line hair" d="M{TX0},158 H{TX1}" />')

emit(f'        <text class="heading" x="{TX0 + 30}" y="190">GROUND FLOOR PLAN</text>')
emit(f'        <text class="tagline" x="{TX0 + 30}" y="212">Flat 01 · one bedroom · single storey</text>')

# room schedule
y = 252
emit(f'        <text class="cell-label" x="{TX0 + 30}" y="{y}">NO</text>')
emit(f'        <text class="cell-label" x="{TX0 + 80}" y="{y}">ROOM</text>')
emit(f'        <text class="cell-label" x="{TX1 - 30}" y="{y}" text-anchor="end">AREA</text>')
emit(f'        <path class="line hair" d="M{TX0 + 30},{y + 8} H{TX1 - 30}" />')
total = 0.0
for no, name, rects, _ in ROOMS:
    y += 24
    a = area(rects)
    total += a
    emit(f'        <text class="table" x="{TX0 + 30}" y="{y}">{no}</text>')
    emit(f'        <text class="table" x="{TX0 + 80}" y="{y}">{name.capitalize()}</text>')
    emit(f'        <text class="table-number" x="{TX1 - 30}" y="{y}">{a:.1f} m²</text>')
emit(f'        <path class="line hair" d="M{TX0 + 30},{y + 10} H{TX1 - 30}" />')
y += 30
emit(f'        <text class="table" x="{TX0 + 80}" y="{y}" font-weight="600">Floor area</text>')
emit(f'        <text class="table-number" x="{TX1 - 30}" y="{y}" font-weight="600">{total:.1f} m²</text>')
emit(f'        <path class="line hair" d="M{TX0},{y + 26} H{TX1}" />')

# legend
y += 60
emit(f'        <text class="heading" x="{TX0 + 30}" y="{y}">LEGEND</text>')
y += 22
ly = y
items = [
    ("outer", "Outer wall, 30 cm"),
    ("main", "Partition, 15 cm"),
    ("detail", "Partition, 10 cm"),
]
for kind, text in items:
    emit(f'        <rect class="wall-outline" x="{TX0 + 30}" y="{ly}" width="56" height="12" />')
    emit(f'        <rect class="wall-{kind}" x="{TX0 + 30}" y="{ly}" width="56" height="12" />')
    emit(f'        <text class="table" x="{TX0 + 104}" y="{ly + 11}">{text}</text>')
    ly += 26
# window and door samples
emit(f'        <rect class="glass" x="{TX0 + 30}" y="{ly}" width="56" height="12" />')
emit(f'        <path class="line thin" d="M{TX0 + 30},{ly + 4} h56 M{TX0 + 30},{ly + 8} h56" />')
emit(f'        <text class="table" x="{TX0 + 104}" y="{ly + 11}">Window</text>')
ly += 26
emit(f'        <path class="line hair dashed" d="M{TX0 + 30},{ly - 8} A40,40 0 0 1 {TX0 + 70},{ly + 32}" />')
emit(f'        <rect class="fixture" x="{TX0 + 28}" y="{ly - 8}" width="3" height="40" />')
emit(f'        <path class="line thin" d="M{TX0 + 30},{ly + 32} h50" />')
emit(f'        <text class="table" x="{TX0 + 104}" y="{ly + 16}">Door, with its swing</text>')

# north arrow and scale bar, right of the legend
nx, ny = TX1 - 80, y + 44
emit(f'        <circle class="line thin" cx="{nx}" cy="{ny}" r="34" />')
emit(f'        <circle class="line hair" cx="{nx}" cy="{ny}" r="28" />')
emit(f'        <path fill="#ffffff" d="M{nx},{ny - 30} L{nx + 10},{ny + 14} L{nx},{ny + 6} z" />')
emit(f'        <path class="line thin" d="M{nx},{ny - 30} L{nx - 10},{ny + 14} L{nx},{ny + 6}" />')
emit(f'        <text class="axis-label" x="{nx}" y="{ny + 52}">N</text>')

y = ly + 52
emit(f'        <path class="line hair" d="M{TX0},{y} H{TX1}" />')
y += 36
emit(f'        <text class="heading" x="{TX0 + 30}" y="{y}">SCALE 1:50</text>')
y += 18
bar = []
for i in range(5):
    x0 = TX0 + 30 + i * 75
    if i % 2 == 0:
        emit(f'        <rect fill="#ffffff" fill-opacity="0.85" x="{x0}" y="{y}" width="75" height="6" />')
    bar.append(f"M{x0},{y} v6")
emit(f'        <rect class="line thin" x="{TX0 + 30}" y="{y}" width="375" height="6" />')
for i in range(6):
    emit(f'        <text class="dim" x="{TX0 + 30 + i * 75}" y="{y + 22}">{i}</text>')
emit(f'        <text class="cell-label" x="{TX0 + 420}" y="{y + 7}">METERS</text>')

# key plan: the simple plan, small, and the notes next to it
y += 40
emit(f'        <path class="line hair" d="M{TX0},{y} H{TX1}" />')
ky = y + 22
emit(f'        <text class="cell-label" x="{TX0 + 30}" y="{ky + 6}">KEY PLAN</text>')
k = 0.068
kx0, ky0 = TX0 + 36, ky + 18
emit(
    f'        <path fill="none" stroke="#ffffff" stroke-width="3.5" stroke-linecap="round" '
    f'stroke-linejoin="round" d="{simple_plan(lambda x: kx0 + k * x, lambda v: ky0 + k * v)}" />'
)
notes = [
    "NOTES",
    "1. Dimensions in centimeters, to the axes of the walls.",
    "2. Areas are the clear floor areas of the rooms.",
    "3. Ceiling height 270 cm, the same in every room.",
    "4. The kitchen is open to the living room.",
]
for i, text in enumerate(notes):
    cls = "cell-label" if i == 0 else "table"
    emit(f'        <text class="{cls}" x="{TX0 + 160}" y="{ky + 6 + i * 17}">{text}</text>')

# info cells along the bottom
cy0 = H - 140
emit(f'        <path class="line hair" d="M{TX0},{cy0} H{TX1} M{TX0},{cy0 + 50} H{TX1}" />')
cells = [("PROJECT", "Flat 01"), ("SHEET", "A-101"), ("REVISION", "A"), ("DATE", "2026-12")]
cw = (TX1 - TX0) / len(cells)
for i, (label, value) in enumerate(cells):
    x0 = TX0 + i * cw
    if i:
        emit(f'        <path class="line hair" d="M{f(x0)},{cy0} V{H - 40}" />')
    emit(f'        <text class="cell-label" x="{f(x0 + 14)}" y="{cy0 + 18}">{label}</text>')
    emit(f'        <text class="cell" x="{f(x0 + 14)}" y="{cy0 + 40}">{value}</text>')
emit(f'        <text class="cell-label" x="{TX0 + 14}" y="{cy0 + 68}">DRAWN WITH</text>')
emit(f'        <text class="cell" x="{TX0 + 14}" y="{cy0 + 90}">pyxel · plans</text>')
end()

# ---- plan-simple (hidden): the skeleton in the style of the icons
layer("plan-simple", "Simple plan (icon)", hidden=True)
emit(
    f'        <path fill="none" stroke="#ffffff" stroke-width="14" stroke-linecap="round" '
    f'stroke-linejoin="round" d="{simple_plan(X, Y)}" />'
)
end()

emit("</svg>")

target = sys.argv[1]
with open(target, "w", encoding="utf-8", newline="\n") as file:
    file.write("\n".join(out) + "\n")
print(f"{target}: {sum(area(r) for _, _, r, _ in ROOMS):.1f} m2")
