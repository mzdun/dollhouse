# Copyright (c) 2026 Marcin Zdun
# This code is licensed under MIT license (see LICENSE for details)

"""The units of a kitchen along one wall, for the kitchen models.

The wall is the XY plane, the kitchen stands in front of it, towards +z,
and runs from left to right along +x. The units are listed in `layout`,
from the left; each unit is a dataclass with its own width and options,
building itself in a group of its own, with the origin in its bottom left
back corner. Base units sit under one worktop, which is cut by what they
put through it (the sink); each base unit has a wall cabinet above it,
unless told otherwise. Every door, flap and drawer opens on its own.

`build_kitchen` puts the units into the model, without any light under
the wall cabinets: that is up to the models, which get the places of
the units back.
"""

from collections.abc import Callable, Sequence
from dataclasses import dataclass, field
from typing import ClassVar

from shapes import (
    I,
    action,
    angle,
    at_x,
    at_y,
    channel,
    cleanup,
    cm,
    deg,
    group,
    length,
    library,
    mm,
    offset,
    rgb,
    solid,
    state,
    transitions,
)

# ---------------------------------------------------------------- materials

_carcass = library.register_paint(rgb(242, 240, 235), roughness=0.8)
_front = library.register_paint(rgb(156, 170, 152), roughness=0.6)
_oak = library.register_paint(rgb(196, 160, 118), roughness=0.5)
inox = library.register_paint(rgb(205, 207, 210), roughness=0.3, metallic=1.0)
_black_glass = library.register_paint(rgb(12, 12, 14), roughness=0.08)
_hob_print = library.register_paint(rgb(110, 110, 112), roughness=0.3)
_enamel = library.register_paint(rgb(40, 40, 44), roughness=0.4)
_liner = library.register_paint(rgb(246, 246, 246), roughness=0.4)
_shelf_glass = library.register_paint(rgb(200, 225, 230, 0.35), roughness=0.05)
_display = library.register_paint(
    rgb(8, 8, 8), roughness=0.2, emissive=rgb(90, 200, 255), emissive_strength=0.6
)
_bin_paints = [
    library.register_paint(rgb(70, 70, 74), roughness=0.5),
    library.register_paint(rgb(60, 140, 80), roughness=0.5),
    library.register_paint(rgb(60, 100, 170), roughness=0.5),
    library.register_paint(rgb(210, 180, 40), roughness=0.5),
]
_spice_paints = [
    library.register_paint(rgb(170, 40, 20), roughness=0.9),  # paprika
    library.register_paint(rgb(220, 160, 20), roughness=0.9),  # turmeric
    library.register_paint(rgb(80, 110, 40), roughness=0.9),  # herbs
    library.register_paint(rgb(120, 70, 35), roughness=0.9),  # cinnamon
    library.register_paint(rgb(40, 35, 30), roughness=0.9),  # pepper
]

# ---------------------------------------------------------------- dimensions

_board = cm(1.8)  # carcass boards and fronts
_gap = mm(3)  # between two fronts
_plinth = cm(10)
_plinth_setback = cm(6)  # of the plinth board, behind the fronts
_depth = cm(56)  # carcass of the base units and columns, fronts excluded
_base_top = cm(86)  # the carcass of a base unit, under the worktop
_worktop = cm(4)
_worktop_top = _base_top + _worktop
_worktop_depth = cm(60)
_tall_top = cm(220)  # the columns and the wall cabinets
wall_bottom = cm(148)
wall_depth = cm(32)
_single_door_max = cm(60)  # anything wider gets two doors
_appliance_front = cm(2)
_tray_wall = _board / 1.5  # drawer boxes and bins
_fridge_feet = cm(1.5)
_fridge_depth = cm(60)  # of the body, behind the doors
_fridge_door_thickness = cm(6)
_fridge_wall = cm(4)

# ---------------------------------------------------------------- primitives


def _box(x: length, y: length, z: length, w: length, h: length, d: length):
    """Box of size (w, h, d) with its minimal corner at (x, y, z)."""
    return solid.cube(w, h, d).transform(I.translate(offset(x, y, z)))


def _rounded(
    x: length, y: length, z: length, w: length, h: length, d: length, r: length
):
    """`_box` with rounded edges."""
    return solid.rounded_cube(w, h, d, r, 2).transform(I.translate(offset(x, y, z)))


def _tray(x: length, y: length, z: length, w: length, h: length, d: length):
    """Box open at the top, with walls `_tray_wall` thick."""
    t = _tray_wall
    return _box(x, y, z, w, h, d) - _box(x + t, y + t, z + t, w - 2 * t, h, d - 2 * t)


@dataclass(frozen=True)
class _rect:
    """Rectangle in the XY plane, e.g. a front."""

    x: length
    y: length
    w: length
    h: length

    @staticmethod
    def slot(width: length, y: length, h: length) -> "_rect":
        """Front filling a slot of a unit, `width` wide and `h` tall, with
        half a gap around it."""
        return _rect(_gap / 2, y + _gap / 2, width - _gap, h - _gap)

    @property
    def right(self):
        return self.x + self.w

    @property
    def top(self):
        return self.y + self.h

    def inset(self, by: length) -> "_rect":
        return _rect(self.x + by, self.y + by, self.w - 2 * by, self.h - 2 * by)

    def box(self, z: length, d: length):
        """The rectangle pushed from `z` to `z` + `d`."""
        return _box(self.x, self.y, z, self.w, self.h, d)

    def panel(self, z: length, thick: length = _board):
        """Front of a door or drawer, its back on `z`."""
        return _rounded(self.x, self.y, z, self.w, self.h, thick, mm(1.5))


def _stack(bottom: length, top: length, parts: Sequence[float | length]):
    """Splits bottom..top into the `parts`, from the floor up: a length is
    taken as it is, a number is a share of what the lengths leave. Returns
    a (y, height) pair for every part."""
    fixed = sum((p for p in parts if isinstance(p, length)), cm(0))
    shares = sum(p for p in parts if not isinstance(p, length))
    rest = top - bottom - fixed
    result = []
    y = bottom
    for part in parts:
        height = part if isinstance(part, length) else rest * (part / shares)
        result.append((y, height))
        y = y + height
    return result


def _cabinet(
    width: length,
    y: length,
    height: length,
    depth: length,
    *,
    top: bool = True,
    shelves: Sequence[length] = (),
):
    """Carcass open at the front (and at the top, without `top`), with
    shelves at the given heights."""
    t = _board
    inner_height = height - 2 * t if top else height
    shell = _box(cm(0), y, cm(0), width, height, depth) - _box(
        t, y + t, t, width - 2 * t, inner_height, depth
    )
    result = [shell]
    for shelf in shelves:
        result.append(
            _box(t + mm(1), shelf, t, width - 2 * t - mm(2), t, depth - t - cm(2))
        )
    return result


def _plinth_board(parent: group, width: length):
    parent.add_group(material=_front).add(
        _box(cm(0), cm(0), _depth - _plinth_setback, width, _plinth, _board)
    )


def _bar_handle(span: length, *, vertical: bool = False):
    """Bar handle centered on the origin, standing on z = 0, `span` long
    along x (or y, if `vertical`)."""
    t = cm(1.2)
    reach = cm(3)
    grip = _rounded(-span / 2, -t / 2, reach - t, span, t, t, mm(4))

    def leg(x: length):
        return _box(x - mm(5), -mm(5), cm(0), cm(1), cm(1), reach - t + mm(1))

    shape = cleanup(grip | leg(-span / 2 + cm(2)) | leg(span / 2 - cm(2)))
    return shape.transform(I.rotate_z(deg(90))) if vertical else shape


def _add_handle(parent: group, at: offset, span: length, *, vertical: bool = False):
    parent.add_group(material=inox).add(
        _bar_handle(span, vertical=vertical).transform(I.translate(at))
    )


def _knob():
    """Knob sticking out of a front along +z, centered on the origin."""
    return solid.prism(cm(2), cm(1.8), sides=24).transform(I.rotate_x(deg(90)))


# ---------------------------------------------------------------- moving parts


def _openable(target: group, name: str, change, rule: str = "300ms ease-in-out"):
    """Declares an object opening and closing the group `name`."""
    target.add_active_object(
        name=name,
        states=[state("closed"), state("opened").transform(name, change)],
        actions=[
            action(label="Open", when="closed", then="opened"),
            action(label="Close", when="opened", then="closed"),
        ],
        transitions=transitions().for_all(rule),
    )


def _hinged(parent: group, name: str, pivot: offset, change):
    """Group turning around `pivot`; returns its child, in the coordinates
    of `parent`, to put the moving part into."""
    hinge = parent.add_group(name=name, pos=pivot)
    _openable(hinge, name, change)
    return hinge.add_group(pos=-pivot)


def _door(
    parent: group,
    name: str,
    front: _rect,
    *,
    z: length,
    hinge: str,
    handle_y: length,
    handle_span: length = cm(16),
    swing=deg(100),
):
    """Door with its back on `z`, hinged on the "left" or "right" edge."""
    left = hinge == "left"
    face = z + _board
    pivot = offset(front.x if left else front.right, front.y, face)
    pane = _hinged(parent, name, pivot, channel.rotate_y(-swing if left else swing))
    pane.add_group(material=_front).add(front.panel(z))
    handle_x = front.right - cm(4) if left else front.x + cm(4)
    _add_handle(pane, offset(handle_x, handle_y, face), handle_span, vertical=True)


def _doors(
    parent: group,
    name: str,
    *,
    width: length,
    y: length,
    h: length,
    z: length,
    hinge: str = "left",
    handle_y: length,
    handle_span: length = cm(16),
    swing=deg(100),
):
    """One door over the slot `width` x `h`, or two, if it is too wide."""
    front = _rect.slot(width, y, h)
    common = {"z": z, "handle_y": handle_y, "handle_span": handle_span}
    if width <= _single_door_max:
        _door(parent, name, front, hinge=hinge, swing=swing, **common)
        return
    half = (front.w - _gap) / 2
    left = _rect(front.x, front.y, half, front.h)
    right = _rect(front.right - half, front.y, half, front.h)
    _door(parent, f"{name}-left", left, hinge="left", swing=swing, **common)
    _door(parent, f"{name}-right", right, hinge="right", swing=swing, **common)


def _flap(parent: group, name: str, *, width: length, y: length, h: length, z: length):
    """Front lifted up around its top edge."""
    front = _rect.slot(width, y, h)
    face = z + _board
    pivot = offset(front.x, front.top, face)
    pane = _hinged(parent, name, pivot, channel.rotate_x(-deg(80)))
    pane.add_group(material=_front).add(front.panel(z))
    _add_handle(
        pane, offset(width / 2, front.y + cm(4), face), min(front.w - cm(10), cm(32))
    )


Contents = Callable[[group, length, length, length, length, length, length], None]


def _drawer(
    parent: group,
    name: str,
    *,
    width: length,
    y: length,
    h: length,
    box_height: length | None = None,
    slide: length = cm(42),
    contents: Contents | None = None,
):
    """Drawer filling the slot `width` x `h` of a base unit or a column;
    `contents` is called with the inside of the box (x, y, z, w, h, d)."""
    drawer = parent.add_group(name=name)
    _openable(drawer, name, channel.translate_z(slide))

    front = _rect.slot(width, y, h)
    drawer.add_group(material=_front).add(front.panel(_depth))
    _add_handle(
        drawer,
        offset(width / 2, front.top - min(front.h / 2, cm(6)), _depth + _board),
        min(front.w - cm(10), cm(32)),
    )
    if box_height is None:
        box_height = max(front.h - cm(8), cm(6))
    _drawer_box(drawer, width, front.y + cm(2), box_height, contents)


def _drawer_box(
    drawer: group, width: length, y: length, h: length, contents: Contents | None
):
    t = _tray_wall
    x, z = _board + cm(1.3), cm(4)
    w, d = width - 2 * x, _depth - z
    drawer.add(_tray(x, y, z, w, h, d))
    if contents is not None:
        contents(drawer, x + t, y + t, z + t, w - 2 * t, h - t, d - 2 * t)


# ---------------------------------------------------------------- wall cabinet


def _wall_cabinet(
    parent: group, name: str, width: length, *, hinge: str, swing=deg(100)
):
    height = _tall_top - wall_bottom
    for part in _cabinet(
        width, wall_bottom, height, wall_depth, shelves=[wall_bottom + height / 2]
    ):
        parent.add(part)
    _doors(
        parent,
        f"{name}-door",
        width=width,
        y=wall_bottom,
        h=height,
        z=wall_depth,
        hinge=hinge,
        handle_y=wall_bottom + cm(10),
        swing=swing,
    )


# ---------------------------------------------------------------- appliances


def _appliance_body(
    parent: group, width: length, front: _rect, *, back: length, cavity: _rect
):
    """Enamelled box behind the front of an appliance, from `back` to the
    front of the carcass, with the `cavity` open to the front."""
    body = _rect(_board + mm(2), front.y, width - 2 * _board - mm(4), front.h)
    outer = body.box(back, _depth - back)
    inner = cavity.box(back + cm(2), _depth)
    parent.add_group(material=_enamel).add(outer - inner)


def _display_at(parent: group, x: length, y: length, w: length, h: length):
    parent.add_group(material=_display).add(
        _box(x, y, _depth + _appliance_front, w, h, mm(1))
    )


def _oven(parent: group, name: str, width: length, y: length, h: length):
    """Built-in oven in the slot, with a door folding down."""
    front = _rect.slot(width, y, h)
    door = _rect(front.x, front.y, front.w, front.h - cm(11))
    strip = _rect(front.x, door.top, front.w, front.top - door.top)
    face = _depth + _appliance_front
    _appliance_body(
        parent,
        width,
        front,
        back=cm(6),
        cavity=_rect(cm(5), front.y + cm(4), width - cm(10), door.h - cm(8)),
    )

    panel = parent.add_group(material=inox)
    panel.add(strip.panel(_depth, _appliance_front))
    knob_y = strip.y + strip.h / 2
    for share in (0.15, 0.85):
        panel.add(_knob().transform(I.translate(offset(width * share, knob_y, face))))
    _display_at(parent, width / 2 - cm(6), knob_y - cm(1.5), cm(12), cm(3))

    pivot = offset(door.x, door.y, face)
    pane = _hinged(parent, name, pivot, channel.rotate_x(deg(88)))
    pane.add_group(material=_black_glass).add(
        _rect(door.x, door.y, door.w, door.h - _gap).panel(_depth, _appliance_front)
    )
    _add_handle(pane, offset(width / 2, door.top - cm(6), face), door.w - cm(10))


def _microwave(parent: group, name: str, width: length, y: length, h: length):
    """Built-in microwave in the slot, with a door hinged on the left."""
    front = _rect.slot(width, y, h)
    door = _rect(front.x, front.y, front.w - cm(14), front.h)
    strip = _rect(door.right + _gap, front.y, front.right - door.right - _gap, front.h)
    face = _depth + _appliance_front
    _appliance_body(
        parent,
        width,
        front,
        back=cm(20),
        cavity=_rect(cm(4), front.y + cm(4), door.w - cm(6), front.h - cm(8)),
    )

    panel = parent.add_group(material=inox)
    panel.add(strip.panel(_depth, _appliance_front))
    middle = strip.x + strip.w / 2
    for row in range(3):
        button_y = strip.y + cm(6) + row * cm(5)
        panel.add(_rounded(middle - cm(3), button_y, face, cm(6), cm(3), mm(4), mm(1)))
    _display_at(parent, middle - cm(4), strip.top - cm(8), cm(8), cm(3))

    pivot = offset(door.x, door.y, face)
    pane = _hinged(parent, name, pivot, channel.rotate_y(-deg(100)))
    pane.add_group(material=_black_glass).add(door.panel(_depth, _appliance_front))
    _add_handle(
        pane,
        offset(door.right - cm(3), door.y + door.h / 2, face),
        door.h * 0.6,
        vertical=True,
    )


def _liner_of(cavity: _rect, z: length):
    """White inside of a fridge cavity, from `z` to the front of the body."""
    t = mm(4)
    outer = cavity.inset(mm(1)).box(z + mm(1), _fridge_depth - z - mm(1))
    return outer - cavity.inset(t).box(z + t, _fridge_depth)


def _fridge_body(fridge: group, body: _rect, freezer: length):
    """The body standing on its feet, with the two cavities lined, and the
    shelves in the upper one."""
    feet = fridge.add_group(material=_enamel)
    for x in (body.x + cm(3), body.right - cm(6)):
        for z in (cm(4), _fridge_depth - cm(7)):
            feet.add(_box(x, cm(0), z, cm(3), body.y, cm(3)))

    wall = _fridge_wall
    split = body.y + freezer
    inner_w = body.w - 2 * wall
    cavities = [
        _rect(body.x + wall, body.y + wall, inner_w, freezer - wall - cm(2)),
        _rect(body.x + wall, split + cm(2), inner_w, body.top - wall - split - cm(2)),
    ]
    shell = _rounded(body.x, body.y, cm(0), body.w, body.h, _fridge_depth, cm(1))
    liner = fridge.add_group(material=_liner)
    for cavity in cavities:
        shell = shell - cavity.box(wall, _fridge_depth)
        liner.add(_liner_of(cavity, wall))
    fridge.add_group(material=inox).add(shell)
    _fridge_shelves(fridge, cavities[1], wall)


def _fridge_shelves(fridge: group, cooler: _rect, z: length):
    glass = fridge.add_group(material=_shelf_glass)
    x, w = cooler.x + mm(5), cooler.w - mm(10)
    for share in (0.25, 0.5, 0.75):
        y = cooler.y + cooler.h * share
        glass.add(_box(x, y, z + mm(5), w, mm(5), cm(48)))


def _fridge_door(
    fridge: group, name: str, front: _rect, *, handle_bottom: length, span: length
):
    """Door of the fridge or of the freezer, hinged on the right."""
    thick = _fridge_door_thickness
    face = _fridge_depth + thick
    pivot = offset(front.right, front.y, face)
    pane = _hinged(fridge, name, pivot, channel.rotate_y(deg(110)))
    outer = _rounded(front.x, front.y, _fridge_depth, front.w, front.h, thick, cm(1))
    pane.add_group(material=inox).add(outer)
    # the inside of the door, reaching into the cavity
    inset = _fridge_wall + mm(5)
    inside = _rect(
        front.x + inset, front.y + cm(5), front.w - 2 * inset, front.h - cm(10)
    )
    pane.add_group(material=_liner).add(inside.box(_fridge_depth - cm(2), cm(2)))
    _add_handle(
        pane,
        offset(front.x + cm(4), handle_bottom + span / 2, face),
        span,
        vertical=True,
    )


def _fridge(parent: group, name: str, width: length, height: length, freezer: length):
    """Freestanding fridge, `height` tall, with a freezer at the bottom."""
    body = _rect(mm(2.5), _fridge_feet, width - mm(5), height - _fridge_feet)
    split = body.y + freezer
    fridge = parent.add_group(name=name)
    _fridge_body(fridge, body, freezer)
    _fridge_door(
        fridge,
        f"{name}-freezer",
        _rect(body.x, body.y, body.w, freezer - mm(2)),
        handle_bottom=split - cm(32),
        span=cm(26),
    )
    _fridge_door(
        fridge,
        f"{name}-fridge",
        _rect(body.x, split + mm(2), body.w, body.top - split - mm(2)),
        handle_bottom=split + cm(14),
        span=cm(44),
    )


# ---------------------------------------------------------------- the sink


@dataclass
class basin:
    """Inside of the bowl: `width` (x) by `front_to_back`, `depth` measured
    from the rim; `back` is the space behind it, for the tap."""

    width: length = cm(60)
    front_to_back: length = cm(40)
    depth: length = cm(27)
    back: length = cm(14)


_sink_rim = mm(8)
_sink_wall = mm(6)


def _sink_inside(cx: length, bowl: basin):
    """(x, floor, z) of the inside of the bowl."""
    floor = _worktop_top + _sink_rim - bowl.depth
    return cx - bowl.width / 2, floor, bowl.back


def _faucet():
    """Tap standing on the origin, its spout towards +z."""
    reach = cm(22)
    column_h = cm(26)
    base_disc = solid.prism(cm(2), cm(2.6), sides=32)
    column = solid.prism(column_h, cm(1.4), sides=24)
    elbow = solid.sphere(cm(1.4), longitudes=24).transform(I.translate(at_y(column_h)))
    spout = solid.prism(reach, cm(1.1), sides=24).transform(
        I.rotate_x(deg(90)).translate(at_y(column_h))
    )
    nozzle = solid.prism(cm(4), cm(1.2), sides=24).transform(
        I.translate(offset(cm(0), column_h - cm(4), reach))
    )
    lever = _box(cm(1), cm(15), -mm(5), cm(7), cm(1), cm(1))
    return cleanup(base_disc | column | elbow | spout | nozzle | lever)


def _sink(parent: group, cx: length, bowl: basin):
    """Inset sink with its bowl centered on `cx`, with a tap behind."""
    x, floor, z = _sink_inside(cx, bowl)
    w, d = bowl.width, bowl.front_to_back
    t = _sink_wall
    inside = _rounded(x, floor, z, w, bowl.depth + cm(5), d, cm(2.5))
    outside = _rounded(
        x - t, floor - t, z - t, w + 2 * t, _worktop_top - floor + t, d + 2 * t, cm(3)
    )
    flange_z = z - cm(9)
    flange = _rounded(
        cx - w / 2 - cm(8),
        _worktop_top,
        flange_z,
        w + cm(16),
        _sink_rim,
        d + cm(12),
        cm(1),
    )
    steel = parent.add_group(material=inox)
    steel.add(cleanup((outside | flange) - inside))
    steel.add(
        solid.prism(mm(3), cm(4.5), sides=32).transform(
            I.translate(offset(cx, floor, z + d / 2))
        )
    )
    steel.add(
        _faucet().transform(
            I.translate(offset(cx, _worktop_top + _sink_rim, flange_z + cm(4.5)))
        )
    )


def _sink_cutout(cx: length, bowl: basin):
    x, _, z = _sink_inside(cx, bowl)
    t = _sink_wall + mm(2)
    return _box(
        x - t,
        _base_top - cm(1),
        z - t,
        bowl.width + 2 * t,
        _worktop + cm(2),
        bowl.front_to_back + 2 * t,
    )


def _bins(count: int):
    """Waste bins standing side by side in a drawer."""

    def fill(drawer: group, x, y, z, w, h, d):
        space = cm(1)
        bin_w = (w - space * (count + 1)) / count
        for index in range(count):
            bx = x + space + (bin_w + space) * index
            drawer.add_group(material=_bin_paints[index % len(_bin_paints)]).add(
                _tray(bx, y, z + space, bin_w, h - cm(3), d - 2 * space)
            )

    return fill


# ---------------------------------------------------------------- on the worktop


@dataclass
class hob:
    """Electric hob of black glass, with four cooking zones."""

    width: length = cm(58)
    depth: length = cm(51)
    kind: ClassVar[str] = "hob"

    # (x, z) of the cooking zones, from the middle, and their radii
    zones: ClassVar = [
        (-cm(14), -cm(10), cm(9.5)),
        (cm(14), -cm(10), cm(7.5)),
        (-cm(14), cm(9), cm(7.5)),
        (cm(14), cm(9), cm(10)),
    ]

    def build(self, parent: group, unit_width: length, name: str):
        middle = offset(unit_width / 2, _worktop_top + mm(6), _worktop_depth / 2)
        x = unit_width / 2 - self.width / 2
        z = _worktop_depth / 2 - self.depth / 2
        glass = parent.add_group(name=name, material=_black_glass)
        glass.add(_rounded(x, _worktop_top, z, self.width, mm(6), self.depth, mm(2)))
        marks = glass.add_group(material=_hob_print)
        for dx, dz, radius in self.zones:
            at = middle + offset(dx, cm(0), dz)
            marks.add(_ring(radius, mm(3), mm(1)).transform(I.translate(at)))
        # the touch controls, at the front
        key = solid.cube(cm(1.6), mm(1), cm(1.6))
        for index in range(5):
            at = middle + offset(-cm(7) + index * cm(3), cm(0), self.depth / 2 - cm(4))
            marks.add(key.transform(I.translate(at)))


def _ring(radius: length, width: length, height: length):
    """Flat ring lying on the XZ plane, around the origin."""
    inner = radius - width
    profile = [(inner, cm(0)), (radius, cm(0)), (radius, height), (inner, height)]
    return solid.revolve(profile, sides=48)


@dataclass
class spice_rack:
    """Two shelves of spice jars against the wall."""

    width: length = cm(40)
    depth: length = cm(11)
    height: length = cm(26)
    jars: int = 5
    kind: ClassVar[str] = "spices"

    def build(self, parent: group, unit_width: length, name: str):
        t = cm(1.5)
        x0 = (unit_width - self.width) / 2
        rack = parent.add_group(name=name, material=_oak)
        shelves = [_worktop_top, _worktop_top + self.height / 2 - t / 2]
        for y in shelves:
            rack.add(_box(x0 + t, y, cm(0), self.width - 2 * t, t, self.depth))
        for x in (x0, x0 + self.width - t):
            rack.add(_box(x, _worktop_top, cm(0), t, self.height, self.depth))
        for row, y in enumerate(shelves):
            self.jar_row(rack, x0 + t, y + t, row)

    def jar_row(self, rack: group, x: length, y: length, row: int):
        """A row of jars standing on `y`, from `x` to the other side."""
        jar_height = cm(7.5)
        pitch = (self.width - cm(3)) / self.jars
        radius = min(pitch / 2 - mm(4), cm(2.3))
        lids = rack.add_group(material=inox)
        for index in range(self.jars):
            at = offset(x + pitch * (index + 0.5), y, self.depth / 2)
            paint = _spice_paints[(index + 2 * row) % len(_spice_paints)]
            rack.add_group(material=paint).add(
                solid.prism(jar_height, radius, sides=24).transform(I.translate(at))
            )
            lids.add(
                solid.prism(cm(1.5), radius + mm(1), sides=24).transform(
                    I.translate(at + at_y(jar_height))
                )
            )


WorktopItem = hob | spice_rack

# ---------------------------------------------------------------- the units


@dataclass
class unit:
    width: length
    kind: ClassVar[str] = "unit"
    under_worktop: ClassVar[bool] = False

    def build(self, parent: group, name: str):
        raise NotImplementedError

    def cutout(self) -> solid | None:
        """What the unit cuts out of the worktop, in its own coordinates."""
        return None


@dataclass
class pantry(unit):
    """Floor to top column with shelves, behind a tall and a short door."""

    split: length = cm(172)  # where the upper door starts
    shelves: int = 6
    hinge: str = "left"
    kind: ClassVar[str] = "pantry"

    def build(self, parent: group, name: str):
        _plinth_board(parent, self.width)
        height = _tall_top - _plinth
        shelves = [
            _plinth + height * (i / (self.shelves + 1))
            for i in range(1, self.shelves + 1)
        ]
        for part in _cabinet(self.width, _plinth, height, _depth, shelves=shelves):
            parent.add(part)
        _doors(
            parent,
            f"{name}-lower",
            width=self.width,
            y=_plinth,
            h=self.split - _plinth,
            z=_depth,
            hinge=self.hinge,
            handle_y=self.split - cm(40),
            handle_span=cm(30),
        )
        _doors(
            parent,
            f"{name}-upper",
            width=self.width,
            y=self.split,
            h=_tall_top - self.split,
            z=_depth,
            hinge=self.hinge,
            handle_y=self.split + cm(12),
        )


@dataclass
class appliance_column(unit):
    """Column with drawers, an oven, a microwave on top of it and a flap
    above; all heights are slots, from the floor up."""

    drawers: Sequence[length] = (cm(32), cm(32))
    oven: length = cm(60)
    microwave: length = cm(38)
    kind: ClassVar[str] = "appliances"

    def build(self, parent: group, name: str):
        _plinth_board(parent, self.width)
        slots = _stack(
            _plinth, _tall_top, [*self.drawers, self.oven, self.microwave, 1]
        )
        count = len(self.drawers)
        shelves = [y - _board for y, _ in slots[count:]]
        for part in _cabinet(
            self.width, _plinth, _tall_top - _plinth, _depth, shelves=shelves
        ):
            parent.add(part)
        for index, (y, h) in enumerate(slots[:count], start=1):
            _drawer(parent, f"{name}-drawer-{index}", width=self.width, y=y, h=h)
        _oven(parent, f"{name}-oven", self.width, *slots[count])
        _microwave(parent, f"{name}-microwave", self.width, *slots[count + 1])
        y, h = slots[count + 2]
        _flap(parent, f"{name}-top", width=self.width, y=y, h=h, z=_depth)


three = (2, 2, 1)
four = (1.5, 1.5, 1, 1)


@dataclass
class base(unit):
    """Base unit with drawers, the `fronts` from the floor up (see
    `_stack`), and a wall cabinet above it."""

    fronts: Sequence[float | length] = four
    on_top: WorktopItem | None = None
    wall: bool = True
    hinge: str = "left"  # of the wall cabinet
    kind: ClassVar[str] = "base"
    swing: angle = deg(100)
    under_worktop: ClassVar[bool] = True

    def build(self, parent: group, name: str):
        self.carcass(parent)
        for index, (y, h) in enumerate(
            _stack(_plinth, _base_top, self.fronts), start=1
        ):
            _drawer(parent, f"{name}-drawer-{index}", width=self.width, y=y, h=h)
        self.finish(parent, name)

    def carcass(self, parent: group):
        _plinth_board(parent, self.width)
        for part in _cabinet(
            self.width, _plinth, _base_top - _plinth, _depth, top=False
        ):
            parent.add(part)

    def finish(self, parent: group, name: str):
        if self.on_top is not None:
            self.on_top.build(parent, self.width, f"{name}-{self.on_top.kind}")
        if self.wall:
            _wall_cabinet(
                parent, f"{name}-wall", self.width, hinge=self.hinge, swing=self.swing
            )


@dataclass
class sink_base(base):
    """Base unit under the sink: one deep drawer of waste bins."""

    bowl: basin = field(default_factory=basin)
    bins: int = 3
    kind: ClassVar[str] = "sink"

    def build(self, parent: group, name: str):
        self.carcass(parent)
        _sink(parent, self.width / 2, self.bowl)
        _, floor, _ = _sink_inside(self.width / 2, self.bowl)
        # the drawer box stays under the bowl
        y, h = _plinth, _base_top - _plinth
        box_top = floor - _sink_wall - cm(3)
        _drawer(
            parent,
            f"{name}-bins",
            width=self.width,
            y=y,
            h=h,
            box_height=box_top - (y + _gap / 2 + cm(2)),
            contents=_bins(self.bins),
        )
        self.finish(parent, name)

    def cutout(self):
        return _sink_cutout(self.width / 2, self.bowl)


@dataclass
class fridge_column(unit):
    """Freestanding fridge with a cabinet above it."""

    height: length = cm(186)
    freezer: length = cm(70)
    kind: ClassVar[str] = "fridge"

    def build(self, parent: group, name: str):
        _fridge(parent, f"{name}-appliance", self.width, self.height, self.freezer)
        bottom = self.height + cm(4)
        for part in _cabinet(self.width, bottom, _tall_top - bottom, _depth):
            parent.add(part)
        _flap(
            parent,
            f"{name}-top",
            width=self.width,
            y=bottom,
            h=_tall_top - bottom,
            z=_depth,
        )


# ---------------------------------------------------------------- the kitchen

layout: tuple[unit, ...] = (
    pantry(cm(60)),
    appliance_column(cm(60)),
    base(cm(40)),
    base(cm(60), fronts=three, on_top=hob()),
    base(cm(60), on_top=spice_rack(), hinge="right"),
    sink_base(cm(80)),
    base(cm(40), hinge="right"),
    base(cm(50), fronts=three, hinge="right", swing=deg(85)),
    fridge_column(cm(60)),
)


@dataclass
class placed:
    """A unit put into the model, in the group `node`, its left side on
    `x` (in the coordinates of the units, see `build_kitchen`)."""

    item: unit
    name: str
    x: length
    node: group

    @property
    def right(self):
        return self.x + self.item.width


def has_worktop(item: unit):
    return item.under_worktop


def has_wall_cabinet(item: unit):
    return isinstance(item, base) and item.wall


def runs(units: Sequence[placed], keep: Callable[[unit], bool]):
    """The runs of neighbouring units, which `keep` keeps."""
    result: list[list[placed]] = []
    current: list[placed] = []
    for unit_at in units:
        if keep(unit_at.item):
            current.append(unit_at)
        elif current:
            result.append(current)
            current = []
    if current:
        result.append(current)
    return result


def _worktop_slab(parent: group, name: str, run: list[placed]):
    x0, x1 = run[0].x, run[-1].right
    slab = _rounded(x0, _base_top, cm(0), x1 - x0, _worktop, _worktop_depth, mm(3))
    for unit_at in run:
        cutout = unit_at.item.cutout()
        if cutout is not None:
            slab = slab - cutout.transform(I.translate(at_x(unit_at.x)))
    parent.add_group(name=name, material=_oak).add(slab)


def build_kitchen(root: group, units: Sequence[unit] = layout) -> list[placed]:
    """Builds the `units` into `root`, from x = 0 to the right, with the
    worktops over the base units, and returns where they went. The root
    is then moved to put the middle of the kitchen on the origin; what is
    added to it later moves with it, so it uses the coordinates of the
    units, too."""
    root.material = _carcass
    result: list[placed] = []
    x = cm(0)
    for index, item in enumerate(units, start=1):
        name = f"{item.kind}-{index}"
        node = root.add_group(name=name, pos=at_x(x))
        item.build(node, name)
        result.append(placed(item, name, x, node))
        x = x + item.width

    for index, run in enumerate(runs(result, has_worktop), start=1):
        _worktop_slab(root, f"worktop-{index}", run)

    root.transform(I.translate(at_x(-x / 2)))
    return result
