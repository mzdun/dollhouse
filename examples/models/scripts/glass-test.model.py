# Copyright (c) 2026 Marcin Zdun
# This code is licensed under MIT license (see LICENSE for details)

from shapes import (
    I,
    at_x,
    at_y,
    at_z,
    cleanup,
    cm,
    deg,
    group,
    length,
    library,
    rgb,
    solid,
)

_concrete = library.register_paint(rgb(220, 220, 220))
_red = library.register_paint(rgb(255, 0, 0, 0.4), roughness=0.1, metallic=0.6)
_green = library.register_paint(rgb(0, 255, 0, 0.4), roughness=0.1, metallic=0.6)
_blue = library.register_paint(rgb(0, 0, 255, 0.4), roughness=0.1, metallic=0.6)


def _centered(width: length, height: length, depth: length):
    return solid.cube(width, height, depth).transform(
        I.translate(at_x(-width / 2) + at_y(-height / 2) + at_z(-depth / 2))
    )


@library.model
def glass_test(root: group):
    center_w = cm(12)
    center_inner_w = cm(9)
    slab_w = cm(4)
    slab_glass_w = cm(1)
    slab_h = cm(48)

    root.name = "Glass test"
    center = root.add_group(material=_concrete)
    red = root.add_group(material=_red)
    green = root.add_group(material=_green)
    blue = root.add_group(material=_blue)

    center_solid = _centered(center_w, center_w, center_w)
    slab_solid = _centered(slab_w, slab_h, slab_h)
    glass_solid = _centered(slab_glass_w, slab_h, slab_h)

    center_solid = center_solid - slab_solid

    blue.add(glass_solid)

    slab_solid = slab_solid.transform(I.rotate_z(deg(90)))
    glass_solid = glass_solid.transform(I.rotate_z(deg(90)))
    center_solid = center_solid - slab_solid

    red.add(glass_solid)

    slab_solid = slab_solid.transform(I.rotate_x(deg(90)))
    glass_solid = glass_solid.transform(I.rotate_x(deg(90)))
    center_solid = center_solid - slab_solid

    green.add(glass_solid)

    center.add(
        cleanup(
            center_solid | _centered(center_inner_w, center_inner_w, center_inner_w)
        )
    )
