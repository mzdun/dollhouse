# Copyright (c) 2026 Marcin Zdun
# This code is licensed under MIT license (see LICENSE for details)

"""Two lightings of the same kitchen (see kitchen_units.py): a spot light
under every wall cabinet, or one LED bar under all of them."""

from kitchen_units import (
    build_kitchen,
    has_wall_cabinet,
    inox,
    runs,
    wall_bottom,
    wall_depth,
)
from shapes import (
    I,
    area_shape,
    at_y,
    cm,
    deg,
    group,
    length,
    library,
    light,
    light_area,
    light_cone,
    light_type,
    mm,
    offset,
    rgb,
    solid,
)

_warm_white = rgb(255, 236, 210)
_lamp_glass = library.register_paint(
    rgb(40, 40, 40), roughness=0.1, emissive=_warm_white
)
_profile = library.register_paint(rgb(236, 236, 232), roughness=0.5)
_diffuser = library.register_paint(
    rgb(250, 250, 248), roughness=0.7, emissive=_warm_white
)


def _switched(parent: group, source: light, glowing: group):
    """Adds the transition of the light, with `glowing` glowing with it."""
    parent.set_light_transition(source.name, "150ms")
    parent.set_light_glows(source.name, groups=[glowing.name])


# ---------------------------------------------------------------- spot lights


def _spot_light(parent: group, name: str, width: length):
    """Puck light under a wall cabinet `width` wide, shining down on the
    worktop."""
    lamp = parent.add_group(pos=offset(width / 2, wall_bottom, wall_depth - cm(6)))
    lamp.add_group(material=inox).add(
        solid.prism(mm(5), cm(3.5), sides=32).transform(I.translate(at_y(-mm(5))))
    )
    glass = lamp.add_group(name=f"{name}-lamp", material=_lamp_glass)
    glass.add(
        solid.prism(mm(2), cm(2.8), sides=32).transform(I.translate(at_y(-mm(7))))
    )

    source = light(
        name=f"{name}-light",
        type=light_type.spot,
        color=_warm_white,
        intensity=0.5,
        cone=light_cone(inner_angle=deg(35), outer_angle=deg(60)),
    )
    # a light shines along -z; turn it down first, then move it, as a
    # rotation after the move would swing the place around, too
    turned_down = I.rotate_x(-deg(90)).translate(at_y(-mm(7)))
    lamp.add_group().transform(turned_down).add(light=source)
    _switched(parent, source, glass)


@library.model
def kitchen_spotlights(root: group):
    root.name = "Kitchen with spot lights"
    for unit_at in build_kitchen(root):
        if has_wall_cabinet(unit_at.item):
            _spot_light(unit_at.node, f"{unit_at.name}-wall", unit_at.item.width)


# ---------------------------------------------------------------- LED bar

# The profile: a U-shaped channel, its bottom screwed to the bottom of
# the wall cabinets, open downwards, where the diffuser closes it.
_bar_width = cm(2)  # front to back
_bar_height = cm(1)
_bar_wall = mm(1)
_bar_setback = cm(3)  # from the front of the cabinets


def _led_bar(parent: group, name: str, x0: length, x1: length):
    """LED bar under the wall cabinets, from `x0` to `x1`."""
    span = x1 - x0
    t = _bar_wall
    z = wall_depth - _bar_setback - _bar_width
    bottom = wall_bottom - _bar_height

    profile = parent.add_group(name=name, material=_profile)
    # closed at the ends, open at the bottom
    channel = solid.cube(span, _bar_height, _bar_width) - solid.cube(
        span - 2 * t, _bar_height, _bar_width - 2 * t
    ).transform(I.translate(offset(t, -t, t)))
    profile.add(channel.transform(I.translate(offset(x0, bottom, z))))

    inside = offset(x0 + t, bottom, z + t)
    diffuser = profile.add_group(name=f"{name}-diffuser", material=_diffuser)
    diffuser.add(
        solid.cube(span - 2 * t, t, _bar_width - 2 * t).transform(I.translate(inside))
    )

    # the light lies in its x-y plane, shining along -z; turned down, its
    # width runs along the bar, and its height across it
    source = light(
        name=f"{name}-light",
        type=light_type.area,
        color=_warm_white,
        intensity=3,
        area=light_area(
            shape=area_shape.rectangle,
            width=span - 2 * t,
            height=_bar_width - 2 * t,
            spread=deg(120),
        ),
    )
    middle = offset(x0 + span / 2, bottom, z + _bar_width / 2)
    turned_down = I.rotate_x(-deg(90)).translate(middle)
    profile.add_group().transform(turned_down).add(light=source)
    _switched(profile, source, diffuser)


@library.model
def kitchen_led(root: group):
    root.name = "Kitchen with LED lighting"
    units = build_kitchen(root)
    for index, run in enumerate(runs(units, has_wall_cabinet), start=1):
        _led_bar(root, f"led-{index}", run[0].x, run[-1].right)
