# Copyright (c) 2026 Marcin Zdun
# This code is licensed under MIT license (see LICENSE for details)

from shapes import (
    I,
    action,
    channel,
    cm,
    deg,
    group,
    library,
    mm,
    offset,
    rgb,
    slot,
    slot_direction,
    slot_type,
    solid,
    state,
    transitions,
)

_base_paint = library.register_paint(rgb(70, 74, 82), roughness=0.6)
_knob_paint = library.register_paint(rgb(230, 120, 40), roughness=0.3)

# a slab lying on the floor (y = 0), with a knob on top of it, which slides
# from one end of the slab to the other
_slab = (cm(30), cm(2), cm(10))
_knob = cm(4)
_travel = cm(20)

# every value type, in the order of the specification
_types = [
    ("boolean", slot_type.boolean),
    ("float", slot_type.float),
    ("factor", slot_type.factor),
    ("angle", slot_type.angle),
    ("length", slot_type.length),
    ("offset", slot_type.offset),
]

# the values of the outputs and variables in the two states; the inputs
# keep their defaults, as only wires (or the inspector) set them
_values = {
    "a": {
        "boolean": False,
        "float": -2.5,
        "factor": 0.0,
        "angle": deg(-90),
        "length": mm(0),
        "offset": offset(cm(0), cm(0), cm(0)),
    },
    "b": {
        "boolean": True,
        "float": 12.75,
        "factor": 1.0,
        "angle": deg(135),
        "length": cm(20),
        "offset": offset(cm(10), cm(-5), cm(2.5)),
    },
}


def _slots():
    """One slot per type and direction, named `<direction>-<type>`; the
    defaults are the values of state "a"."""
    result = []
    for direction in [
        slot_direction.input,
        slot_direction.output,
        slot_direction.variable,
    ]:
        prefix = str(direction).rsplit(".", 1)[-1]
        for name, kind in _types:
            result.append(slot(f"{prefix}-{name}", kind, direction, _values["a"][name]))
    return result


def _state(name: str, knob_at):
    result = state(name).transform("knob", channel.translate_x(knob_at))
    for prefix in ["output", "variable"]:
        for value_name, _ in _types:
            result = result.set(f"{prefix}-{value_name}", _values[name][value_name])
    return result


@library.model
def slot_showcase(root: group):
    """A slab with a sliding knob, whose active object has a slot of every
    value type in every direction; the origin is under the middle of the
    slab, which lies on y = 0."""
    root.name = "Slot showcase"

    width, height, depth = _slab
    base = root.add_group(name="base")
    base.material = _base_paint
    base.add(
        solid.cube(width, height, depth).transform(
            I.translate(x=-width / 2, z=-depth / 2)
        )
    )

    # the knob sits at the left end of its travel; the states move it
    knob = root.add_group(name="knob")
    knob.material = _knob_paint
    knob.add(
        solid.cube(_knob, _knob, _knob).transform(
            I.translate(x=-_travel / 2 - _knob / 2, y=height, z=-_knob / 2)
        )
    )

    root.add_active_object(
        name="showcase",
        slots=_slots(),
        states=[
            _state("a", mm(0)),
            _state("b", _travel),
        ],
        actions=[
            action(label="Go to B", when="a", then="b"),
            action(label="Go to A", when="b", then="a"),
        ],
        # slow enough to watch the numbers move; the booleans jump at the end
        transitions=transitions().for_all("1.5s ease-in-out"),
    )
