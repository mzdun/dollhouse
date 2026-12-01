# Copyright (c) 2026 Marcin Zdun
# This code is licensed under MIT license (see LICENSE for details)

import math

from shapes import (
    I,
    angle,
    at_x,
    at_y,
    at_z,
    axis,
    cleanup,
    cm,
    deg,
    group,
    length,
    library,
    light,
    light_cone,
    light_type,
    mm,
    offset,
    rad,
    rgb,
    solid,
)

_white_rgb = rgb(255, 255, 255)
_ball_glass_rgb = rgb(255, 255, 255, 0.99)
_wood = library.register_paint(rgb(226, 196, 152), roughness=0.55)
_black_plastic = library.register_paint(rgb(22, 22, 22), roughness=0.4)
_bulb_glass = library.register_paint(
    rgb(255, 255, 255, 0.7), roughness=0, metallic=0.4, emissive=rgb(255, 255, 255)
)

_red_plastic = library.register_paint(rgb(180, 22, 22), roughness=0.4)
_green_plastic = library.register_paint(rgb(22, 180, 22), roughness=0.4)
_blue_plastic = library.register_paint(rgb(22, 22, 180), roughness=0.4)
_black_plastic = library.register_paint(rgb(22, 22, 22), roughness=0.4)
_black_metal = library.register_paint(rgb(22, 22, 22), roughness=0.3, metallic=0.8)


@library.model
def simple_lamp(root: group):
    sides = 32
    base = solid.revolve(
        [
            (cm(0), cm(0)),
            (cm(10), cm(0)),
            (cm(10), cm(2)),
            (cm(3), cm(2)),
            (cm(3), cm(30)),
            (cm(0), cm(30)),
        ],
        sides=sides,
    )

    bulb_sphere = solid.sphere(cm(4), longitudes=sides)
    bulb_neck = solid.prism(cm(4), cm(2.5), sides=sides).transform(
        I.translate(at_y(-cm(5)))
    )

    root.material = _wood
    base_group = root.add_group(name="base")
    base_group.add(base)

    socket = root.add_group(pos=at_y(cm(30)), name="socket", material=_black_plastic)
    socket.add(solid.prism(cm(2), cm(2.9), sides=sides))

    bulb = socket.add_group(pos=at_y(cm(6)), name="bulb")
    bulb.material = _bulb_glass
    bulb.add(cleanup(bulb_sphere | bulb_neck))
    bulb.add(light(name="bulb-light", color=rgb(255, 255, 255)))
    bulb.set_light_transition("bulb-light", "2s")
    bulb.set_light_glows("bulb-light", groups=[bulb.name])


def _spot_lamp_parts(radius: length, cone: angle):
    ratio = 0.05
    cut_side = 2 * radius
    height = mm(radius.to_mm() * math.cos(cone.to_rad()))
    first_offset = -(at_y(cut_side + height) + at_x(cut_side / 2) + at_z(cut_side / 2))
    second_offset = -at_y(radius * ratio)
    third_offset = at_y(cut_side)

    shade = solid.sphere(radius, longitudes=48)
    glass = solid.sphere(radius * (1 - ratio / 2), longitudes=48)
    cutter = solid.cube(cut_side, cut_side, cut_side).transform(
        I.translate(first_offset)
    )

    shade = shade - cutter
    shade = shade | solid.sphere(radius * (1 - ratio))

    cutter = cutter.transform(I.translate(second_offset))
    shade = shade - cutter

    cutter = cutter.transform(I.translate(third_offset))
    glass = glass - cutter

    return shade, glass


def _down_towards(direction: offset):
    """Rotation turning (0, -1, 0) towards `direction`, around the origin."""
    dx, dy, dz = (direction[at].to_mm() for at in (axis.x, axis.y, axis.z))
    size = math.sqrt(dx * dx + dy * dy + dz * dz)
    if size == 0:
        return I
    dx, dy, dz = dx / size, dy / size, dz / size

    # (0, -1, 0) x (dx, dy, dz)
    nx, nz = -dz, dx
    sine = math.hypot(nx, nz)
    cosine = -dy
    if sine < 1e-9:
        return I if cosine > 0 else I.rotate_x(deg(180))
    return I.rotate(rad(math.atan2(sine, cosine)), nx / sine, 0, nz / sine)


_lamp_radius = cm(25)


def _add_lamp(
    parent: group,
    *,
    name: str,
    pos: offset,
    emissive_color=_white_rgb,
    glass_color=_ball_glass_rgb,
    intensity=6,
    target: offset | None = None,
    outer_cone: angle | None = None,
):
    _outer_cone = outer_cone or deg(20)
    lamp = parent.add_group(pos=pos).add_group(name=name, material=_black_metal)
    lamp.transform(_down_towards((target or pos) - pos))

    shade, glass = _spot_lamp_parts(_lamp_radius, deg(60))
    source = light(
        name=f"{name}-light",
        type=light_type.spot,
        color=emissive_color,
        intensity=intensity,
        cone=light_cone(inner_angle=_outer_cone * 3 / 4, outer_angle=_outer_cone),
    )

    lamp.add(shade)
    light_group = lamp.add_group().transform(I.rotate_x(-deg(90)))
    light_group.add(light=source)

    glass_cover = lamp.add_group(
        name=f"{name}-glass-cover",
        material=library.register_paint(
            glass_color, roughness=0.05, metallic=0.8, emissive=emissive_color
        ),
    )
    glass_cover.add(glass)

    lamp.set_light_transition(source.name, "1.5s")
    lamp.set_light_glows(source.name, groups=[glass_cover.name])

    return lamp


@library.model
def spots_and_blocks(root: group):
    root.name = "Three spot lights lighting up stacked blocks"
    m1 = cm(100)
    offset = m1
    block = solid.rounded_cube(m1, m1, m1, cm(1))

    blocks = root.add_group(name="blocks")
    blocks.add_group(name="black", material=_black_plastic).add(block)
    blocks.add_group(pos=at_y(offset), name="red", material=_red_plastic).add(block)
    blocks.add_group(pos=at_z(offset), name="green", material=_green_plastic).add(block)
    blocks.add_group(pos=at_x(offset), name="blue", material=_blue_plastic).add(block)

    lamps = root.add_group(name="lamps")
    _add_lamp(lamps, name="lamp-1", pos=at_y(4 * m1) + at_x(m1 / 2) + at_z(m1 / 2))
    _add_lamp(
        lamps,
        name="lamp-2",
        pos=at_y(m1 * 2.5) + at_z(m1 * 2.5) + at_x(m1 / 2),
        target=at_z(m1 * 1.5) + at_y(m1 / 2) + at_x(m1 / 2),
        outer_cone=deg(10),
    )
    _add_lamp(
        lamps,
        name="lamp-3",
        pos=at_x(m1 * 3) + at_z(m1 * 3) + at_y(_lamp_radius),
        target=at_x(m1 / 2) + at_z(m1 / 2) + at_y(m1 * 1.5),
        intensity=18,
    )
