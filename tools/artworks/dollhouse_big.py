"""Generates data/icons/dollhouse-big.svg: the app icon for 16 to 48 px.

The blueprint of dollhouse.svg alone, seen from above: the sheet fills the
icon, and the plan of data/artwork/blueprint.svg is reduced to its walls, with
the doors as gaps, the windows as lighter bars and the entrance marked. Drawn
on a 32 x 32 grid: the walls have whole-unit edges, so they are crisp at 32
px and fall on half pixels at 16 px.

    python dollhouse_big.py <output.svg>
"""

import sys

# the plan, as in blueprint.py: (axis, at, start, end, kind, doors)
WALLS = [
    ("h", 0, 0, 960, "outer", []),
    ("h", 1020, 0, 960, "outer", [(420, 520)]),
    ("v", 0, 0, 1020, "outer", []),
    ("v", 960, 0, 1020, "outer", []),
    ("v", 300, 0, 1020, "inner", [(470, 560), (760, 840)]),
    ("h", 420, 300, 630, "inner", [(520, 610)]),
    ("v", 630, 420, 1020, "inner", [(680, 820)]),
    ("h", 600, 0, 300, "inner", []),
]
WINDOWS = [
    ("h", 0, 60, 240),
    ("h", 0, 560, 760),
    ("v", 0, 780, 880),
    ("v", 960, 100, 340),
    ("v", 960, 600, 800),
]
THICKNESS = {"outer": 2, "inner": 1}

SIZE = 32
# the centerlines of the outer walls: 3 units of the sheet left and right of
# the walls, 2 above them and 3 below, for the entrance; the height is 25
# units for 1020 cm, 2% short of the true shape, so the edges stay whole
X0, X1 = 4, 28
Y0, Y1 = 3, 28


def X(x):
    return X0 + (X1 - X0) * x / 960


def Y(y):
    return Y0 + (Y1 - Y0) * y / 1020


def snap(v, t):
    """A centerline, so that a wall t units thick has whole-unit edges."""
    if t % 2 == 1:
        return round(v - 0.5) + 0.5
    return float(round(v))


def f(v):
    s = f"{v:.2f}".rstrip("0").rstrip(".")
    return "0" if s == "-0" else s


def walls():
    """The pieces of the walls between the doors, as rectangles."""
    for axis, at, start, end, kind, doors in WALLS:
        t = THICKNESS[kind]
        to_screen, across = (X, Y) if axis == "h" else (Y, X)
        c = snap(across(at), t)
        # whole units, so the ends meet the snapped walls
        edges = [round(to_screen(start) - t / 2)]
        for a, b in sorted(doors):
            edges += [round(to_screen(a)), round(to_screen(b))]
        edges.append(round(to_screen(end) + t / 2))
        for i in range(0, len(edges), 2):
            a, b = edges[i], edges[i + 1]
            if axis == "h":
                yield a, c - t / 2, b - a, t
            else:
                yield c - t / 2, a, t, b - a


def windows():
    """The windows, across the whole wall, so they stay crisp."""
    t = THICKNESS["outer"]
    for axis, at, a, b in WINDOWS:
        if axis == "h":
            c = snap(Y(at), t)
            yield round(X(a)), c - t / 2, round(X(b)) - round(X(a)), t
        else:
            c = snap(X(at), t)
            yield c - t / 2, round(Y(a)), t, round(Y(b)) - round(Y(a))


out = []
emit = out.append

emit('<?xml version="1.0" encoding="UTF-8"?>')
emit(
    f"<svg xmlns='http://www.w3.org/2000/svg' width='256px' height='256px' "
    f"viewBox='0 0 {SIZE} {SIZE}' version='1.1' fill='none'>"
)
emit("    <title>Dollhouse</title>")
emit("""    <desc>
        The application icon for 16 to 48 px: the blueprint of dollhouse.svg seen from above, filling the
        icon, with the plan of data/artwork/blueprint.svg reduced to its walls, the doors as gaps, the windows as
        lighter bars and the entrance marked.
    </desc>""")
emit(f"""    <defs>
        <linearGradient id="paper" x1="0" y1="0" x2="{SIZE}" y2="{SIZE}" gradientUnits="userSpaceOnUse">
            <stop offset="0" stop-color="#3057E1" />
            <stop offset="1" stop-color="#002882" />
        </linearGradient>
    </defs>""")

# ---- the sheet and a sparse grid, every 4 units, through the middle of a
# pixel at 32 px; plain lines, as the SVG renderer of ImageMagick draws no
# patterns
emit('    <g id="sheet">')
emit(f'        <rect fill="url(#paper)" x="0" y="0" width="{SIZE}" height="{SIZE}" rx="2" />')
grid = []
for i in range(4, SIZE, 4):
    grid.append(f"M{i - 0.5},0 V{SIZE} M0,{i - 0.5} H{SIZE}")
emit(f'        <path stroke="#ffffff" stroke-opacity="0.15" stroke-width="1" d="{" ".join(grid)}" />')
emit("    </g>")

# ---- the plan
emit('    <g id="plan">')
for x, y, w, h in walls():
    emit(f'        <rect fill="#ffffff" x="{f(x)}" y="{f(y)}" width="{f(w)}" height="{f(h)}" />')
for x, y, w, h in windows():
    emit(f'        <rect fill="#9fb4f2" x="{f(x)}" y="{f(y)}" width="{f(w)}" height="{f(h)}" />')
# the entrance, pointing in, under the gap of the door
ex = (round(X(420)) + round(X(520))) / 2
ey = Y1 + THICKNESS["outer"] / 2 + 0.5
emit(f'        <path fill="#ffffff" d="M{f(ex)},{f(ey)} l1.5,2 h-3 z" />')
emit("    </g>")
emit("</svg>")

target = sys.argv[1]
with open(target, "w", encoding="utf-8", newline="\n") as file:
    file.write("\n".join(out) + "\n")
print(target)
