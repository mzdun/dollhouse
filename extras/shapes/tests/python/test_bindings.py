# Copyright (c) 2026 Marcin Zdun
# This code is licensed under MIT license (see LICENSE for details)

"""The members of the bindings the other suites do not reach: the overloads
taking the parts of an offset or a size, the in-place operators, and the
reprs of every enum value."""

import importlib.util
import math
import subprocess
import sys

import pytest
import shapes
from conftest import BuildModel
from shapes import (
    I,
    area,
    axis,
    channel,
    cm,
    deg,
    light,
    light_area,
    light_type,
    offset,
    rgb,
    size,
    slot,
    slot_direction,
    slot_type,
    solid,
    state,
    transitions,
)
from test_interactions import build


class TestColor:
    def test_alpha_out_of_range(self):
        with pytest.raises(ValueError, match="alpha must be within"):
            rgb(1, 2, 3, 2.0)

    def test_hashable(self):
        assert hash(rgb(1, 2, 3)) == hash(rgb(1, 2, 3))
        assert len({rgb(1, 2, 3), rgb(1, 2, 3), rgb(1, 2, 3, 0.5)}) == 2

    def test_repr_with_alpha(self):
        assert repr(rgb(1, 2, 3, 0.5)) == "rgb(1, 2, 3, 0.5)"


class TestMatrix:
    pivot = offset(cm(1), cm(2), cm(3))

    def test_rotate_around_pivot(self):
        by_offset = I.rotate(deg(30), 1, 1, 0, self.pivot)
        by_parts = I.rotate(deg(30), 1, 1, 0, cm(1), cm(2), cm(3))
        assert by_offset == by_parts

    @pytest.mark.parametrize(
        "name, parts",
        [
            ("rotate_x", (cm(2), cm(3))),
            ("rotate_y", (cm(1), cm(3))),
            ("rotate_z", (cm(1), cm(2))),
        ],
    )
    def test_rotate_axis_around_pivot(self, name, parts):
        axis_pivot = {
            "rotate_x": offset(cm(0), cm(2), cm(3)),
            "rotate_y": offset(cm(1), cm(0), cm(3)),
            "rotate_z": offset(cm(1), cm(2), cm(0)),
        }[name]
        by_offset = getattr(I, name)(deg(30), axis_pivot)
        by_parts = getattr(I, name)(deg(30), *parts)
        assert by_offset == by_parts

    def test_product(self):
        move = I.translate(cm(10))
        turn = I.rotate_z(deg(90))
        assert turn @ move == move.rotate_z(deg(90))
        assert I @ move == move

    def test_translate_by_offset(self):
        assert I.translate(self.pivot) == I.translate(cm(1), cm(2), cm(3))


class TestOffset:
    def test_replace(self):
        start = offset(cm(1), cm(2), cm(3))
        assert start.replace(y=cm(5)) == offset(cm(1), cm(5), cm(3))
        assert start.replace() == start

    def test_repr(self):
        assert repr(offset(cm(1), cm(2), cm(3))) == "offset(x=cm(1), y=cm(2), z=cm(3))"

    def test_str(self):
        assert str(offset(cm(1), cm(2), cm(3))) == "(1 cm, 2 cm, 3 cm)"

    def test_items(self):
        value = offset(cm(1), cm(2), cm(3))
        assert [value[axis.x], value[axis.y], value[axis.z]] == [cm(1), cm(2), cm(3)]
        value[axis.y] = cm(5)
        assert value == offset(cm(1), cm(5), cm(3))

    def test_point_functions(self):
        lhs = offset(cm(1), cm(2), cm(3))
        rhs = offset(cm(4), cm(-2), cm(3))
        assert shapes.distance(lhs, rhs).to_cm() == pytest.approx(5)
        assert shapes.min_pt(lhs, rhs) == offset(cm(1), cm(-2), cm(3))
        assert shapes.max_pt(lhs, rhs) == offset(cm(4), cm(2), cm(3))

    def test_free_functions(self):
        start = offset()
        end = offset(cm(3), cm(4))
        assert shapes.distance_squared(start, end).to_cm2() == pytest.approx(25)
        assert shapes.lerp(start, end, 0.5) == shapes.midpoint(start, end)
        assert shapes.near(end, offset(cm(3), cm(4) + shapes.mm(0.5)), shapes.mm(1))
        assert not shapes.near(end, offset(cm(3), cm(5)), shapes.mm(1))

    def test_in_place(self):
        value = offset(cm(1), cm(2), cm(3))
        same = value
        value += offset(cm(1), cm(1), cm(1))
        value -= offset(cm(0), cm(1), cm(2))
        value *= 2
        value /= 4
        assert value is same
        assert shapes.near(value, offset(cm(1), cm(1), cm(1)))

    def test_in_place_overflow(self):
        value = offset(cm(1e8))
        with pytest.raises(OverflowError):
            value *= 1e308


class TestSize:
    def test_replace_scaled_inflate(self):
        box = size(cm(1), cm(2), cm(3))
        assert box.replace(depth=cm(4)) == size(cm(1), cm(2), cm(4))
        assert box.scaled(x=2) == size(cm(2), cm(2), cm(3))
        assert box.inflate(dx=cm(1)) == size(cm(2), cm(2), cm(3))

    def test_repr(self):
        box = size(cm(1), cm(2), cm(3))
        assert repr(box) == "size(width=cm(1), height=cm(2), depth=cm(3))"

    def test_str(self):
        assert str(size(cm(1), cm(2), cm(3))) == "1 cm × 2 cm × 3 cm"

    def test_items(self):
        box = size(cm(1), cm(2), cm(3))
        assert [box[axis.x], box[axis.y], box[axis.z]] == [cm(1), cm(2), cm(3)]
        box[axis.x] = cm(5)
        assert box == size(cm(5), cm(2), cm(3))

    def test_opposite_corner(self):
        box = size(cm(1), cm(2), cm(3))
        at = offset(cm(10))
        assert box + at == offset(cm(11), cm(2), cm(3))
        assert at + box == offset(cm(11), cm(2), cm(3))

    def test_in_place(self):
        box = size(cm(2), cm(2), cm(2))
        same = box
        box += size(cm(2), cm(2), cm(2))
        box -= size(cm(1), cm(1), cm(1))
        box *= 2
        box /= 3
        assert box is same
        assert box == size.cube(cm(2))


class TestMeasures:
    def test_area_in_mm(self):
        assert area(cm2=1).to_mm2() == pytest.approx(100)

    def test_area_str(self):
        assert str(area(cm2=2)) == "2 cm²"

    def test_area_times_length(self):
        assert (area(cm2=2) * cm(3)).to_cm3() == pytest.approx(6)
        assert (cm(3) * area(cm2=2)).to_cm3() == pytest.approx(6)


class Box(shapes.sized):
    def output(self, sink, m):
        sink.add_solid(
            solid.cube(self.size.width, self.size.height, self.size.depth), m
        )


class TestSized:
    def test_modifiers_chain(self):
        box = Box(cm(1), cm(1), cm(1))
        assert box.set_size(size(cm(2), cm(2), cm(2))) is box
        assert box.set_size(cm(1), cm(2), cm(3)).size == size(cm(1), cm(2), cm(3))
        assert box.resize(width=cm(4)).size == size(cm(4), cm(2), cm(3))
        assert box.grow_by(cm(1), cm(1), cm(1)).size == size(cm(5), cm(3), cm(4))
        assert box.scale(x=2.0).size == size(cm(10), cm(3), cm(4))
        assert box.scale(0.5).size == size(cm(5), cm(1.5), cm(2))

    def test_grow_by_size(self):
        box = Box(cm(1), cm(2), cm(3))
        assert box.grow_by(size(cm(1), cm(-1), cm(0))) is box
        assert box.size == size(cm(2), cm(1), cm(3))

    @pytest.mark.xfail(
        reason="pybind11 picks no overload of `scale` for int keyword arguments",
        raises=TypeError,
    )
    def test_int_factors_by_keyword(self):
        box = Box(cm(1), cm(1), cm(1))
        assert box.scale(x=2).size == size(cm(2), cm(1), cm(1))

    def test_size_assigned(self):
        box = Box(size.cube(cm(1)))
        box.size = size.cube(cm(2))  # pylint: disable=attribute-defined-outside-init
        assert box.size == size.cube(cm(2))


class TestSolid:
    def test_revolve(self):
        cone = solid.revolve([(cm(0), cm(0)), (cm(5), cm(0)), (cm(0), cm(30))], 8)
        assert cone.is_valid()
        assert len(cone.vertices) > 3

    def test_rounded_boxes_of_a_size(self):
        extent = size(cm(4), cm(4), cm(4))
        assert solid.rounded_cube(extent, cm(1)).is_valid()
        assert solid.oval_rounded_cube(extent, cm(1), cm(0.5)).is_valid()

    def test_add_face(self):
        shape = solid()
        for x, y in [(0, 0), (1, 0), (0, 1)]:
            shape.add_vert(cm(x), cm(y), cm(0))
        shape.add_face(0, 1, 2)
        assert shape.faces == [[0, 1, 2]]
        assert repr(shape) == "<solid: 3 vertices, 1 faces>"

    def test_add_face_of_not_an_index(self):
        with pytest.raises(TypeError, match="`'one'` is not a vertex index"):
            solid().add_face(0, "one", 2)

    def test_add_face_with_normals(self):
        shape = solid()
        shape.add_face([0, 1, 2], [(0, 0, 2), (0, 3, 0), (4, 0, 0)])
        shape.add_face([0, 2, 1])
        shape.add_face(0, 1, 2)
        assert shape.normals == [[(0, 0, 1), (0, 1, 0), (1, 0, 0)], [], []]

    @pytest.mark.parametrize(
        "normals",
        [
            [(0, 0, 1)],
            [(0, 0, 1), (0, 0, 0), (0, 0, 1)],
            [(0, 0, 1), (0, 0, 1), (math.nan, 0, 1)],
        ],
        ids=["too-few", "zero", "nan"],
    )
    def test_add_face_with_bad_normals(self, normals):
        with pytest.raises(ValueError):
            solid().add_face([0, 1, 2], normals)

    def test_construct_with_normals(self):
        vertices = [
            offset(cm(0), cm(0), cm(0)),
            offset(cm(1), cm(0), cm(0)),
            offset(cm(0), cm(1), cm(0)),
        ]
        shape = solid(vertices, [[0, 1, 2], [0, 2, 1]], [[], [(0, 0, -1)] * 3])
        assert shape.normals == [[], [(0, 0, -1)] * 3]
        assert solid(vertices, [[0, 1, 2]]).normals == [[]]
        with pytest.raises(ValueError):
            solid(vertices, [[0, 1, 2], [0, 2, 1]], [[]])

    def test_generators_know_their_normals(self):
        ball = solid.sphere(cm(10), 8)
        assert len(ball.normals) == len(ball.faces)
        for face, normals in zip(ball.faces, ball.normals):
            for index, normal in zip(face, normals):
                vertex = ball.vertices[index]
                position = (vertex.x.value, vertex.y.value, vertex.z.value)
                assert normal == pytest.approx(
                    tuple(x / 0.1 for x in position), abs=1e-9
                )

    def test_revolve_with_normals(self):
        profile = [(cm(0), cm(0)), (cm(10), cm(0)), (cm(0), cm(10))]
        shape = solid.revolve(profile, 8, [(0, -1), (1, 1), (0, 1)])
        assert len(shape.normals) == len(shape.faces)
        with pytest.raises(ValueError):
            solid.revolve(profile, 8, [(0, -1), (1, 1)])


class TestLight:
    @pytest.mark.parametrize(
        "kind, text",
        [(light_type.directional, "directional"), (light_type.area, "area")],
    )
    def test_type_repr(self, kind, text):
        assert f"light_type.{text}" in repr(light(type=kind))

    @pytest.mark.parametrize("shape", ["rectangle", "disk"])
    def test_area_shape_repr(self, shape):
        value = light_area(shape=getattr(shapes.area_shape, shape))
        assert repr(value).startswith(f"light_area(shape=area_shape.{shape},")

    def test_color_with_alpha_repr(self):
        assert "rgb(1, 2, 3, 0.5)" in repr(light(color=rgb(1, 2, 3, 0.5)))


class TestInteractions:
    @pytest.mark.parametrize(
        "kind", ["float", "factor", "boolean", "angle", "length", "offset"]
    )
    def test_slot_type_repr(self, kind):
        value = slot(
            name="s", type=getattr(slot_type, kind), direction=slot_direction.input
        )
        assert f"type=slot_type.{kind}," in repr(value)

    @pytest.mark.parametrize("direction", ["input", "output", "variable"])
    def test_slot_direction_repr(self, direction):
        value = slot(
            name="s",
            type=slot_type.float,
            direction=getattr(slot_direction, direction),
        )
        assert f"direction=slot_direction.{direction})" in repr(value)

    def test_channel_scales(self):
        assert channel.scale_y(2) == channel.scale_y(2)
        assert repr(channel.scale(1, 2, 3)).startswith("channel.scale(")

    def test_state_with_many_changes(self):
        value = (
            state("on")
            .transform("lid", [channel.rotate_x(deg(10)), channel.translate_y(cm(1))])
            .set("level", 0.5)
        )
        text = repr(value)
        assert text.startswith("state('on').transform('lid', [")
        assert text.endswith(".set('level', 0.5)")
        (change,) = value.slots["level"]
        assert repr(change) == "slot_transformation(set=0.5)"

    def test_transitions_for_all(self):
        value = transitions().for_all("linear 1s")
        assert value.defaults == "linear 1s"
        assert repr(value) == "transitions().for_all('linear 1s')"

    def test_geo_object_repr(self, tmp_path):
        found = []

        def fill(root: shapes.group):
            lid = root.add_group(name="lid")
            lid.add(solid.cube(cm(1), cm(1), cm(1)))
            root.add_active_object(
                name="box",
                slots=[
                    slot(
                        name="open",
                        type=slot_type.boolean,
                        direction=slot_direction.output,
                    )
                ],
                states=[
                    state("closed"),
                    state("opened").transform("lid", channel.rotate_x(deg(90))),
                ],
                actions=[shapes.action("Open", "closed", "opened")],
                transitions=transitions().for_all("linear 1s"),
            )
            found.extend(repr(item) for item in root.active_objects)

        build(tmp_path, fill)
        assert len(found) == 1
        text = found[0]
        assert text.startswith("geo_active_object(name='box', slots=[slot(")
        assert "transitions=transitions().for_all('linear 1s'), wires=[])" in text


class TestGroup:
    def test_name_and_material(self, build_model: BuildModel):
        seen = []

        def fill(root: shapes.group):
            child = root.add_group(pos=offset(cm(1)), name="first", material="wood")
            child.name = "second"
            child.material = "steel"
            seen.append((child.name, child.material))
            child.add(solid.cube(cm(1), cm(1), cm(1)))

        assert list(build_model(fill)) == ["second"]
        assert seen == [("second", "steel")]

    def test_add_not_an_object(self, build_model: BuildModel):
        def fill(root: shapes.group):
            root.add(42)

        with pytest.raises(
            TypeError, match="expected a `shapes.object` or a `shapes.solid`, not int"
        ):
            build_model(fill)

    def test_light_rules(self, tmp_path):
        def fill(root: shapes.group):
            lamp = root.add_group(name="lamp")
            lamp.add(light(name="bulb"))
            lamp.add(solid.cube(cm(1), cm(1), cm(1)))
            assert root.set_light_transition("bulb", "linear 1s") is root
            assert root.set_light_glows("bulb", ["lamp"]) is root

        build(tmp_path, fill)


class TestSink:
    def test_scope_entered(self, build_model: BuildModel):
        class Scoped(shapes.object):
            def output(self, sink, m):
                with sink.scope("inner", "wood") as scope:
                    assert scope is not None
                    sink.add_solid(solid.cube(cm(1), cm(1), cm(1)), m)

        def fill(root: shapes.group):
            root.add(Scoped())

        assert list(build_model(fill)) == ["inner"]


class TestRng:
    def test_dice_of_a_range(self):
        rng = shapes.RNG("0" * 32)
        dice = rng.dice(3, 5)
        assert (dice.min, dice.max) == (3, 5)
        assert 3 <= dice.roll() <= 5

    def test_spinner(self):
        spinner = shapes.RNG("0" * 32).spinner(1.0, 2.0)
        assert 1.0 <= spinner.spin() < 2.0
        assert math.isfinite(spinner.max)


class TestLibrary:
    def test_register_paint(self):
        unnamed = shapes.library.register_paint(rgb(10, 20, 30))
        named = shapes.library.register_paint(
            "test-paint", rgb(10, 20, 30), roughness=0.5
        )
        assert unnamed
        assert named == "test-paint"


class TestMainLoader:
    def test_source_and_package(self):
        spec = importlib.util.find_spec("shapes.__main__")
        assert spec is not None
        loader = spec.loader
        assert "sys.exit(main(sys.argv))" in loader.get_source("shapes.__main__")
        assert loader.get_source("shapes.other") is None
        assert loader.is_package("shapes.__main__") is False
        with pytest.raises(ImportError, match="cannot load `shapes.other`"):
            loader.get_code("shapes.other")

    def test_plain_import_runs_main(self, module_env: dict[str, str]):
        proc = subprocess.run(
            [sys.executable, "-c", "import shapes.__main__", "--help"],
            env=module_env,
            capture_output=True,
            text=True,
            timeout=60,
            check=False,
        )
        assert proc.returncode == 0, proc.stderr
        assert "usage" in proc.stdout.lower()
