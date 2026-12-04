"""Generates the app icon, data/icons/dollhouse.svg (turned by 30 degrees):
the walls of the flat rising from the blueprint, in an isometric view.

    python model.py <blueprint.svg> <output.svg> holes|open [turn] [height]

`turn`: degrees the plan is turned by, 45 by default; at 0 the entrance wall
faces the viewer, at 90 the right wall does. `height`: of the walls, in cm,
320 by default.

`holes`: the doors and windows are holes in the walls. `open`: the windows
have glass, and the doors stand open, as the blueprint swings them.

Plan coordinates are centimeters (x to the right, y down the plan, toward
the entrance, z up). The ground plane maps to the screen with an affine
transform, so the layers of the blueprint are reused as they are.
"""

import math
import sys
import xml.etree.ElementTree as ET

SOURCE, TARGET, MODE = sys.argv[1], sys.argv[2], sys.argv[3]

# ---------------------------------------------------------------- view
# an isometric view: the plan turned by 45 degrees, the entrance toward the
# lower left, the eye arcsin(tan 30) above the horizon, so the three axes
# shrink alike
THETA = math.radians(float(sys.argv[4]) if len(sys.argv) > 4 else 45)
ELEV = math.asin(math.tan(math.radians(30)))
HEIGHT = int(sys.argv[5]) if len(sys.argv) > 5 else 320  # the walls
DOOR_TOP = 220
SILL = 70
WINDOW_TOP = 250

COS_T, SIN_T = math.cos(THETA), math.sin(THETA)
SIN_E, COS_E = math.sin(ELEV), math.cos(ELEV)
# toward the viewer, in plan coordinates
EYE = (SIN_T * COS_E, COS_T * COS_E, SIN_E)


def project_raw(x, y, z):
    u = x * COS_T - y * SIN_T
    v = x * SIN_T + y * COS_T
    return u, v * SIN_E - z * COS_E


# ---------------------------------------------------------------- the model
# boxes: (x0, y0, z0, x1, y1, z1, kind); the walls do not overlap, so they
# can be ordered for drawing
boxes = []


def wall(axis, lo, hi, c0, c1, openings):
    """A wall along x (axis "h") or y ("v") from lo to hi, c0..c1 across,
    with openings: (a, b, "door"|"window")."""
    edges = [lo]
    for a, b, _ in sorted(openings):
        edges += [a, b]
    edges.append(hi)

    def box(a, b, z0, z1, kind="wall"):
        if axis == "h":
            boxes.append((a, c0, z0, b, c1, z1, kind))
        else:
            boxes.append((c0, a, z0, c1, b, z1, kind))

    for i in range(0, len(edges), 2):
        box(edges[i], edges[i + 1], 0, HEIGHT)
    for a, b, kind in openings:
        top = DOOR_TOP if kind == "door" else WINDOW_TOP
        box(a, b, top, HEIGHT)
        if kind == "window":
            box(a, b, 0, SILL)
            if MODE == "open":
                mid = (c0 + c1) / 2
                if axis == "h":
                    boxes.append((a, mid - 1, SILL, b, mid + 1, top, "glass"))
                else:
                    boxes.append((mid - 1, a, SILL, mid + 1, b, top, "glass"))


# the outer walls take the corners; the partitions end at the faces of the
# walls they meet
wall("h", -15, 975, -15, 15, [(60, 240, "window"), (560, 760, "window")])
wall("h", -15, 975, 1005, 1035, [(420, 520, "door")])
wall("v", 15, 1005, -15, 15, [(780, 880, "window")])
wall("v", 15, 1005, 945, 975, [(100, 340, "window"), (600, 800, "window")])
wall("v", 15, 1005, 292.5, 307.5, [(470, 560, "door"), (760, 840, "door")])
wall("h", 307.5, 637.5, 412.5, 427.5, [(520, 610, "door")])
wall("v", 427.5, 1005, 622.5, 637.5, [(680, 820, "door")])
wall("h", 15, 292.5, 595, 605, [])

if MODE == "open":
    # (axis, at, a, b, hinge, side, thickness), as the blueprint swings them:
    # the leaf at the hinge, square to the wall, on the side of the swing
    DOORS = [
        ("h", 1020, 420, 520, "a", -1, 30),
        ("h", 420, 520, 610, "b", -1, 15),
        ("v", 300, 470, 560, "b", -1, 15),
        ("v", 300, 760, 840, "a", -1, 15),
    ]
    for axis, at, a, b, hinge, side, t in DOORS:
        width = b - a
        face = at + side * t / 2
        h0, h1 = (a, a + 4) if hinge == "a" else (b - 4, b)
        n0, n1 = sorted((face, face + side * width))
        if axis == "h":
            boxes.append((h0, n0, 0, h1, n1, DOOR_TOP - 3, "leaf"))
        else:
            boxes.append((n0, h0, 0, n1, h1, DOOR_TOP - 3, "leaf"))

# ---------------------------------------------------------------- the sheet
SHEET = (-170, -160, 1130, 1170)  # x0, y0, x1, y1

# the frame of the icon: the sheet and the walls, fit into 256 x 256
points = []
sx0, sy0, sx1, sy1 = SHEET
for x, y in ((sx0, sy0), (sx1, sy0), (sx1, sy1), (sx0, sy1)):
    points.append(project_raw(x, y, 0))
for x0, y0, z0, x1, y1, z1, _ in boxes:
    for x in (x0, x1):
        for y in (y0, y1):
            points.append(project_raw(x, y, z1))
min_u = min(p[0] for p in points)
max_u = max(p[0] for p in points)
min_w = min(p[1] for p in points)
max_w = max(p[1] for p in points)
MARGIN = 10
K = (256 - 2 * MARGIN) / max(max_u - min_u, max_w - min_w)
OX = 128 - K * (min_u + max_u) / 2
OY = 128 - K * (min_w + max_w) / 2


def project(x, y, z):
    u, w = project_raw(x, y, z)
    return OX + K * u, OY + K * w


# the ground plane, as an SVG matrix from plan centimeters
GROUND = (K * COS_T, K * SIN_E * SIN_T, -K * SIN_T, K * SIN_E * COS_T, OX, OY)


def f(v):
    s = f"{v:.2f}".rstrip("0").rstrip(".")
    return "0" if s == "-0" else s


def matrix(m):
    return "matrix(" + ",".join(f(v) if abs(v) >= 0.01 else f"{v:.5f}" for v in m) + ")"


def compose(m, n):
    """m after n, both (a, b, c, d, e, f)."""
    a1, b1, c1, d1, e1, f1 = m
    a2, b2, c2, d2, e2, f2 = n
    return (
        a1 * a2 + c1 * b2,
        b1 * a2 + d1 * b2,
        a1 * c2 + c1 * d2,
        b1 * c2 + d1 * d2,
        a1 * e2 + c1 * f2 + e1,
        b1 * e2 + d1 * f2 + f1,
    )


# the canvas of the blueprint to plan centimeters: x = (px - 150) / 0.75
FROM_BLUEPRINT = (1 / 0.75, 0, 0, 1 / 0.75, -150 / 0.75, -140 / 0.75)

# ---------------------------------------------------------------- the faces
FACE_COLORS = {
    # (normal): fill
    "top": "#ffffff",
    "x+": "#9fb0e2",
    "x-": "#9fb0e2",
    "y+": "#d4dcf3",
    "y-": "#d4dcf3",
}


def faces(box):
    x0, y0, z0, x1, y1, z1, kind = box
    out = []
    candidates = [
        ("top", (0, 0, 1), [(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]),
        ("x+", (1, 0, 0), [(x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1)]),
        ("x-", (-1, 0, 0), [(x0, y0, z0), (x0, y1, z0), (x0, y1, z1), (x0, y0, z1)]),
        ("y+", (0, 1, 0), [(x0, y1, z0), (x1, y1, z0), (x1, y1, z1), (x0, y1, z1)]),
        ("y-", (0, -1, 0), [(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)]),
    ]
    for name, n, corners in candidates:
        if n[0] * EYE[0] + n[1] * EYE[1] + n[2] * EYE[2] <= 1e-9:
            continue
        out.append((name, [project(*c) for c in corners]))
    return out


def screen_bounds(box):
    x0, y0, z0, x1, y1, z1, _ = box
    pts = [project(x, y, z) for x in (x0, x1) for y in (y0, y1) for z in (z0, z1)]
    return (min(p[0] for p in pts), min(p[1] for p in pts), max(p[0] for p in pts), max(p[1] for p in pts))


def before(a, b):
    """True, if a is to be drawn before b (b is nearer), None if it does not
    matter or cannot be told."""
    for i in range(3):
        if EYE[i] == 0:
            continue
        if a[i + 3] <= b[i] + 1e-6:  # b on the + side of a
            return EYE[i] > 0
        if b[i + 3] <= a[i] + 1e-6:
            return EYE[i] < 0
    return None


def draw_order(items):
    n = len(items)
    bounds = [screen_bounds(b) for b in items]
    after = [set() for _ in range(n)]
    incoming = [0] * n
    for i in range(n):
        for j in range(i + 1, n):
            bi, bj = bounds[i], bounds[j]
            if bi[2] <= bj[0] or bj[2] <= bi[0] or bi[3] <= bj[1] or bj[3] <= bi[1]:
                continue
            order = before(items[i], items[j])
            if order is None:
                continue
            first, second = (i, j) if order else (j, i)
            if second not in after[first]:
                after[first].add(second)
                incoming[second] += 1

    # Kahn, the farthest first among the free ones
    def depth(box):
        cx, cy, cz = (box[0] + box[3]) / 2, (box[1] + box[4]) / 2, (box[2] + box[5]) / 2
        return cx * EYE[0] + cy * EYE[1] + cz * EYE[2]

    ready = sorted((i for i in range(n) if incoming[i] == 0), key=lambda i: depth(items[i]))
    result = []
    while ready:
        i = ready.pop(0)
        result.append(items[i])
        for j in after[i]:
            incoming[j] -= 1
            if incoming[j] == 0:
                ready.append(j)
        ready.sort(key=lambda k: depth(items[k]))
    if len(result) != n:
        raise SystemExit("the boxes cannot be ordered")
    return result


# ---------------------------------------------------------------- the ground
source = ET.parse(SOURCE).getroot()
SVG = "{http://www.w3.org/2000/svg}"
ET.register_namespace("", "http://www.w3.org/2000/svg")


def strip_text(element):
    for child in list(element):
        if child.tag == SVG + "text":
            element.remove(child)
        else:
            strip_text(child)


def layer(name):
    for g in source.findall(SVG + "g"):
        if g.get("id") == name:
            copy = ET.fromstring(ET.tostring(g))
            strip_text(copy)
            copy.attrib.pop("{http://www.inkscape.org/namespaces/inkscape}groupmode", None)
            copy.attrib.pop("{http://www.inkscape.org/namespaces/inkscape}label", None)
            copy.set("id", f"ground-{name}")
            return copy
    raise SystemExit(f"no layer {name}")


def inner(element):
    text = "".join(ET.tostring(child, encoding="unicode") for child in element)
    return text.replace(' xmlns="http://www.w3.org/2000/svg"', "").replace("ns0:", "")


out = []
emit = out.append
emit('<?xml version="1.0" encoding="UTF-8"?>')
emit(
    "<svg xmlns='http://www.w3.org/2000/svg' width='256px' height='256px' viewBox='0 0 256 256' version='1.1'>"
)
title = "doors and windows as holes" if MODE == "holes" else "open doors and glazed windows"
title += f", turned by {math.degrees(THETA):g} degrees"
emit(f"    <title>Dollhouse: the flat rising from its blueprint, {title}</title>")
emit("""    <desc>
        A proposal of the application icon: the walls of the flat of data/artwork/blueprint.svg, 320 cm high,
        rising from the blueprint lying under them, in an isometric view from the front and the left, above the
        entrance. The ground is the blueprint itself (its furniture, fixtures, doors, dimensions and axes, without
        the text), drawn through the matrix of the ground plane.
    </desc>""")
emit("    <defs>")
sx0, sy0, sx1, sy1 = SHEET
emit(f"""        <linearGradient id="paper" x1="{sx0}" y1="{sy0}" x2="{sx1}" y2="{sy1}" gradientUnits="userSpaceOnUse">
            <stop offset="0" stop-color="#3057E1" />
            <stop offset="1" stop-color="#002882" />
        </linearGradient>""")
# the styles of the blueprint, for its layers
style = source.find(SVG + "defs").find(SVG + "style").text
emit(f"        <style>{style}")
emit("            .wall-edge { stroke-linejoin: round; stroke-width: 0.5; }")
emit("        </style>")
emit("    </defs>")

# the sheet, its shadow and its grid, on the ground plane
emit(f'    <g id="sheet" transform="{matrix(GROUND)}">')
emit(
    f'        <rect x="{sx0 + 18}" y="{sy0 + 22}" width="{sx1 - sx0}" height="{sy1 - sy0}" '
    f'fill="#000814" fill-opacity="0.3" />'
)
emit(f'        <rect x="{sx0}" y="{sy0}" width="{sx1 - sx0}" height="{sy1 - sy0}" fill="url(#paper)" />')
grid = []
step = 50
x = sx0 + (0 - sx0) % step
while x < sx1:
    grid.append(f"M{f(x)},{sy0} V{sy1}")
    x += step
y = sy0 + (0 - sy0) % step
while y < sy1:
    grid.append(f"M{sx0},{f(y)} H{sx1}")
    y += step
emit(f'        <path fill="none" stroke="#ffffff" stroke-opacity="0.12" stroke-width="2" d="{" ".join(grid)}" />')
emit(
    f'        <rect x="{sx0 + 25}" y="{sy0 + 25}" width="{sx1 - sx0 - 50}" height="{sy1 - sy0 - 50}" '
    f'fill="none" stroke="#ffffff" stroke-opacity="0.6" stroke-width="4" />'
)
emit("    </g>")

# the layers of the blueprint, from its canvas onto the ground plane
emit(f'    <g id="ground" transform="{matrix(compose(GROUND, FROM_BLUEPRINT))}">')
for name in ("axes", "dimensions", "furniture", "fixtures", "openings"):
    g = layer(name)
    emit(f'        <g id="ground-{name}">{inner(g)}</g>')
emit("    </g>")

# the walls, back to front
emit('    <g id="model">')
for box in draw_order(boxes):
    kind = box[6]
    for name, pts in faces(box):
        d = "M" + " L".join(f"{f(px)},{f(py)}" for px, py in pts) + " z"
        if kind == "glass":
            fill, opacity = "#9fd8ff", ' fill-opacity="0.45"'
            emit(f'        <path fill="{fill}"{opacity} stroke="#ffffff" stroke-opacity="0.7" stroke-width="0.35" d="{d}" />')
            continue
        fill = FACE_COLORS[name]
        if kind == "leaf":
            fill = "#f4d9a6" if name == "top" else ("#d9b77c" if name.startswith("x") else "#e8c78e")
        emit(f'        <path class="wall-edge" fill="{fill}" stroke="#1c3a96" stroke-opacity="0.45" d="{d}" />')
emit("    </g>")
emit("</svg>")

with open(TARGET, "w", encoding="utf-8", newline="\n") as file:
    file.write("\n".join(out) + "\n")
print(TARGET, len(boxes), "boxes")
