# Copyright (c) 2026 Marcin Zdun
# This code is licensed under MIT license (see LICENSE for details)

from shapes import (
    I,
    action,
    at_x,
    at_y,
    at_z,
    channel,
    cm,
    group,
    library,
    light,
    light_type,
    rgb,
    slot,
    slot_direction,
    slot_type,
    solid,
    state,
    transitions,
)

_ROWS = 4
_COLUMNS = 8

_SIDE = cm(10)
_SPACING = 5
# the cycle lights before the ring: the last cycle light goes back to the
# one after them, not to the first one
#
# The startup is as long as it takes the hare and the tortoise to meet on the
# ring: the smallest multiple of its length reaching it. From the button, the
# ring starts 2 * 32 - 24 + 1 = 41 hops in, and has 24 lights, so they meet
# after 48 ticks; the last 16 of the ring are still lit when the model is
# shown, and go out on the clock. With the ring of all 32 lights, they would
# meet after 64 ticks, at its very end, and the startup would settle it all.
_LEAD_IN = 8
_BRICK = library.register_paint(
    color=rgb(198, 45, 66, 0.8), emissive=rgb(255, 255, 255)
)
_LEAD_IN_PAINT = library.register_paint(
    color=rgb(0xB3, 0x80, 0, 0.8), emissive=rgb(255, 255, 255)
)
_CYCLE = library.register_paint(
    color=rgb(46, 111, 64, 0.8), emissive=rgb(255, 255, 255)
)
_BUTTON_PAINT = library.register_paint(color=rgb(40, 40, 40))
_CAP_PAINT = library.register_paint(color=rgb(60, 160, 80))


def _create_light(parent: group, name: str, index: int, offset=0, material=_BRICK):
    pos = index + offset
    box = parent.add_group().transform(
        I.translate(
            at_y(_SIDE * _SPACING * (pos // _COLUMNS))
            + at_x(_SIDE * _SPACING * (pos % _COLUMNS))
        )
    )
    light_pos = box.add_group(name=f"{name}-{index + 1}").transform(
        I.translate(at_x(_SIDE / 2) + at_y(_SIDE / 2) + at_z(_SIDE / 2))
    )
    light_pos.add(
        light(
            type=light_type.point,
            name=f"{name}-{index + 1}",
            color=rgb(255, 255, 255),
            intensity=1,
        )
    )

    box.add_group(name=f"{name}-{index + 1}-block", material=material).add(
        solid.cube(_SIDE, _SIDE, _SIDE)
    )

    box.set_light_transition(f"{name}-{index + 1}", "2s")
    box.set_light_glows(f"{name}-{index + 1}", groups=[f"{name}-{index + 1}-block"])

    return box


def _create_proxy(parent: group, name: str, index: int, upstream: str, delay=False):
    carry_on = [("", upstream)] if upstream else []
    delayed = transitions().for_slot("enabled", "0s 250ms")
    parent.add_active_object(
        name=f"{name}-proxy-{index+1}",
        slots=[
            slot(
                name="enabled",
                type=slot_type.boolean,
                direction=slot_direction.variable,
                default=True,
            )
        ],
        transitions=delayed if delay else transitions(),
        wires=[("", f"{name}-{index+1}"), *carry_on],
    )


def _create_button(parent: group):
    """A push button next to the first light, starting the chain: its
    `enabled` output goes to the variable of the same name of proxy-1."""
    base = parent.add_group(name="button", material=_BUTTON_PAINT).transform(
        I.translate(at_x(-_SIDE * 2))
    )
    base.add(solid.cube(_SIDE, _SIDE, _SIDE / 5))
    cap = base.add_group(name="button-cap", material=_CAP_PAINT)
    cap.add(
        solid.cube(_SIDE / 2, _SIDE / 2, _SIDE / 4).transform(
            I.translate(at_x(_SIDE / 4) + at_y(_SIDE / 4) + at_z(_SIDE / 5))
        )
    )

    parent.add_active_object(
        name="button",
        slots=[
            slot(
                name="enabled", type=slot_type.boolean, direction=slot_direction.output
            )
        ],
        states=[
            state("off"),
            state("on")
            .transform("button-cap", channel.translate_z(-_SIDE / 8))
            .set("enabled", True),
        ],
        actions=[
            action(label="Turn on", when="off", then="on"),
            action(label="Turn off", when="on", then="off"),
        ],
        transitions=transitions().for_all("100ms"),
        wires=[("", "light-proxy-1")],
    )


@library.model
def burst(parent: group):
    _create_button(parent)

    count = _COLUMNS * _ROWS
    last = count - 1
    for i in range(count):
        delay = i < _COLUMNS
        _create_light(parent, "light", i)
        _create_proxy(
            parent,
            "light",
            i,
            "cycle-proxy-1" if i == last else f"light-proxy-{i+2}",
            delay=delay,
        )
    for i in range(count):
        delay = i < _LEAD_IN
        material = _LEAD_IN_PAINT if delay else _CYCLE
        _create_light(parent, "cycle", i, offset=count, material=material)
        _create_proxy(
            parent,
            "cycle",
            i,
            f"cycle-proxy-{_LEAD_IN + 1}" if i == last else f"cycle-proxy-{i+2}",
            delay=delay,
        )
