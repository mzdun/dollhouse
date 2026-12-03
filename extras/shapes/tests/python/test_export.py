# Copyright (c) 2026 Marcin Zdun
# This code is licensed under MIT license (see LICENSE for details)

"""Normals of the exported meshes: agreeing with the winding of the face and
pointing out of the solid, flat across the sharp edges and smooth across the
ones within the smoothing angle of the group."""

import math
import re
from pathlib import Path

import pytest
import shapes
from shapes import I, cm, deg, solid

Vec = tuple[float, float, float]


def sub(a: Vec, b: Vec) -> Vec:
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def cross(a: Vec, b: Vec) -> Vec:
    return (
        a[1] * b[2] - a[2] * b[1],
        a[2] * b[0] - a[0] * b[2],
        a[0] * b[1] - a[1] * b[0],
    )


def dot(a: Vec, b: Vec) -> float:
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def unit(a: Vec) -> Vec:
    length = math.sqrt(dot(a, a))
    return (a[0] / length, a[1] / length, a[2] / length)


def export_obj(tmp_path: Path, fill) -> Path:
    def normals_model(root: shapes.group):
        fill(root)
        return "obj"

    shapes.library.model(normals_model)
    shapes.library.output_directory = tmp_path
    try:
        (path,) = shapes.library.build_models()
    finally:
        shapes.library.clear_models()
    return path


def read_obj(path: Path) -> list[list[tuple[Vec, Vec]]]:
    """Triangles of an OBJ file, as (position, normal) per corner."""
    positions: list[Vec] = []
    normals: list[Vec] = []
    faces: list[list[tuple[Vec, Vec]]] = []
    for line in path.read_text(encoding="UTF-8").splitlines():
        parts = line.split()
        if not parts:
            continue
        if parts[0] == "v":
            positions.append(tuple(float(x) for x in parts[1:4]))  # type: ignore
        elif parts[0] == "vn":
            normals.append(tuple(float(x) for x in parts[1:4]))  # type: ignore
        elif parts[0] == "f":
            face = []
            for corner in parts[1:]:
                v, _, n = corner.split("/")
                face.append((positions[int(v) - 1], normals[int(n) - 1]))
            faces.append(face)
    return faces


@pytest.mark.parametrize(
    "matrix",
    [I, I.scale(-1, 1, 1)],
    ids=["plain", "mirrored"],
)
def test_box_normals_are_flat_and_outwards(tmp_path: Path, matrix):
    path = export_obj(
        tmp_path,
        lambda root: root.add(solid.cube(cm(2), cm(2), cm(2)).transform(matrix)),
    )
    faces = read_obj(path)
    assert len(faces) == 12

    corners = [p for face in faces for p, _ in face]
    center: Vec = tuple(  # type: ignore
        sum(p[i] for p in corners) / len(corners) for i in range(3)
    )

    for face in faces:
        (a, _), (b, _), (c, _) = face[:3]
        # b - a and c - a: the edges from a
        # pylint: disable-next=arguments-out-of-order
        winding = unit(cross(sub(b, a), sub(c, a)))
        face_center: Vec = tuple(  # type: ignore
            (a[i] + b[i] + c[i]) / 3 for i in range(3)
        )
        assert dot(winding, sub(face_center, center)) > 0, "face wound inwards"
        for _, normal in face:
            assert dot(winding, unit(normal)) == pytest.approx(1.0, abs=1e-5)


def prism_corners(tmp_path: Path, smoothing, sides: int = 20) -> list[tuple[Vec, Vec]]:
    """Corners of a prism, standing on the XZ plane around the Y axis, as
    (position, unit normal); `smoothing` of None keeps the default."""

    def fill(root: shapes.group):
        if smoothing is not None:
            root.smoothing = smoothing
        root.add(solid.prism(cm(10), cm(5), sides))

    faces = read_obj(export_obj(tmp_path, fill))
    return [(p, unit(n)) for face in faces for p, n in face]


def radial(position: Vec) -> Vec:
    return unit((position[0], 0.0, position[2]))


@pytest.mark.parametrize("smoothing", [None, deg(40)], ids=["default", "40deg"])
def test_prism_sides_are_smooth_and_caps_sharp(tmp_path: Path, smoothing):
    sides = 0
    for position, normal in prism_corners(tmp_path, smoothing):
        if abs(normal[1]) > 0.5:
            # a cap, flat along the axis
            assert abs(normal[1]) == pytest.approx(1.0, abs=1e-5)
            continue
        # a side, radial: from the axis through the corner
        sides += 1
        assert dot(radial(position), normal) == pytest.approx(1.0, abs=1e-5)
    assert sides > 0


def test_prism_with_smoothing_of_zero_is_flat(tmp_path: Path):
    for position, normal in prism_corners(tmp_path, deg(0)):
        if abs(normal[1]) > 0.5:
            continue
        # the normal of the side, which is not radial at any corner
        assert dot(radial(position), normal) < 1.0 - 1e-4


def test_coarse_prism_stays_faceted(tmp_path: Path):
    # six sides meet at 60 degrees, above the default of 40
    corners = prism_corners(tmp_path, None, sides=6)
    normals = {tuple(round(x, 4) for x in normal) for _, normal in corners}
    assert len(normals) == 6 + 2


def test_rounded_box_keeps_flat_front(tmp_path: Path):
    # a door: the strips rounding its edges, 22.5 degrees off the front,
    # are smoothed with it, but are too narrow to bend it
    def fill(root: shapes.group):
        root.add(solid.rounded_cube(cm(60), cm(70), cm(2), cm(0.15), 2))

    corners = [
        (p, unit(n)) for face in read_obj(export_obj(tmp_path, fill)) for p, n in face
    ]
    front = max(p[2] for p, _ in corners)
    on_front = [n for p, n in corners if p[2] == pytest.approx(front, abs=1e-6)]
    assert on_front
    for normal in on_front:
        assert dot(normal, (0.0, 0.0, 1.0)) > math.cos(math.radians(0.5))


def solid_corners(tmp_path: Path, shape: solid) -> list[tuple[Vec, Vec]]:
    """Corners of the exported solid, as (position, unit normal)."""
    faces = read_obj(export_obj(tmp_path, lambda root: root.add(shape)))
    return [(p, unit(n)) for face in faces for p, n in face]


@pytest.mark.parametrize("longitudes", [10, 32])
def test_sphere_normals_point_away_from_center(tmp_path: Path, longitudes: int):
    # the solid knows them; 10 meridians meet at 36 degrees, within the
    # default of 40, so the sphere is still smooth
    for position, normal in solid_corners(tmp_path, solid.sphere(cm(10), longitudes)):
        assert dot(unit(position), normal) == pytest.approx(1.0, abs=1e-5)


def test_coarse_sphere_stays_faceted(tmp_path: Path):
    # 8 meridians meet at 45 degrees, above the default of 40; the
    # triangles around the poles are only 17 degrees apart, and smooth
    for position, normal in solid_corners(tmp_path, solid.sphere(cm(10), 8)):
        if math.hypot(position[0], position[2]) < 1e-6:
            continue
        assert dot(unit(position), normal) < 1.0 - 1e-4


def test_drilled_hole_is_smooth(tmp_path: Path):
    # the wall of the hole is the side of the prism, turned inside out
    block = solid.cube(cm(20), cm(10), cm(20)).transform(
        I.translate(cm(-10), cm(0), cm(-10))
    )
    drill = solid.prism(cm(30), cm(3), 24).transform(I.translate(cm(0), cm(-10), cm(0)))
    walls = 0
    for position, normal in solid_corners(tmp_path, shapes.cleanup(block - drill)):
        if abs(normal[1]) > 0.5 or math.hypot(position[0], position[2]) > 0.031:
            continue
        walls += 1
        inwards = radial(position)
        assert dot(inwards, normal) == pytest.approx(-1.0, abs=1e-5)
    assert walls > 0


def face_area(shape: solid, face: list[int]) -> float:
    points = [shape.vertices[index] for index in face]
    corners: list[Vec] = [(p.x.value, p.y.value, p.z.value) for p in points]
    total: Vec = (0.0, 0.0, 0.0)
    for index, corner in enumerate(corners):
        total = tuple(  # type: ignore
            a + b
            for a, b in zip(total, cross(corner, corners[(index + 1) % len(corners)]))
        )
    return math.sqrt(dot(total, total)) / 2


@pytest.mark.parametrize("tidy", [False, True], ids=["raw", "cleanup"])
def test_operations_export_every_triangle(tmp_path: Path, tidy: bool):
    # two rings on a rod: the operations cut the walls of the rings into
    # long, narrow faces, and cleanup leaves corners on straight lines in
    # them, both of which Assimp's triangulation used to drop
    def ring(z: float, outer: float, inner: float) -> solid:
        body = solid.prism(cm(1.2), cm(outer), 20)
        punch = solid.prism(cm(2.4), cm(inner), 20).transform(
            I.translate(cm(0), cm(-0.6), cm(0))
        )
        return (body - punch).transform(
            I.rotate_z(deg(90)).translate(cm(0.6), cm(-11.3), cm(z))
        )

    profile = [(cm(0), cm(0)), (cm(2.3), cm(0)), (cm(0.45), cm(-4))]
    profile += [(cm(0.45), cm(-11.3)), (cm(0), cm(-11.3))]
    shape = solid.revolve(profile, 20) | ring(3.575, 1.7, 1.3) | ring(-3.575, 1.4, 1)
    if tidy:
        shape = shapes.cleanup(shape)

    expected = sum(face_area(shape, face) for face in shape.faces)
    exported = 0.0
    for face in read_obj(export_obj(tmp_path, lambda root: root.add(shape))):
        (a, _), (b, _), (c, _) = face
        # b - a and c - a: the edges from a
        # pylint: disable-next=arguments-out-of-order
        winding = cross(sub(b, a), sub(c, a))
        exported += math.sqrt(dot(winding, winding)) / 2
        # wound as the face, which the normals point out of
        assert all(dot(winding, normal) > 0 for _, normal in face)
    assert exported == pytest.approx(expected, rel=1e-5)


@pytest.mark.parametrize("value", [deg(-1), deg(181)], ids=["negative", "over-180"])
def test_smoothing_out_of_range_raises(tmp_path: Path, value):
    raised: list[BaseException] = []

    def fill(root: shapes.group):
        try:
            root.smoothing = value
        except ValueError as error:
            raised.append(error)
        root.add(solid.cube(cm(1), cm(1), cm(1)))

    export_obj(tmp_path, fill)
    assert len(raised) == 1


def test_smoothing_property_round_trips(tmp_path: Path):
    seen: list = []

    def fill(root: shapes.group):
        child = root.add_group()
        seen.append(child.smoothing)
        root.set_smoothing(deg(10))
        seen.append(root.smoothing)
        root.smoothing = None
        seen.append(root.smoothing)
        root.add(solid.cube(cm(1), cm(1), cm(1)))

    export_obj(tmp_path, fill)
    assert seen == [None, deg(10), None]


def test_child_group_inherits_smoothing(tmp_path: Path):
    def fill(root: shapes.group):
        root.smoothing = deg(0)
        root.add_group().add(solid.prism(cm(10), cm(5)))

    faces = read_obj(export_obj(tmp_path, fill))
    for face in faces:
        for position, normal in face:
            normal = unit(normal)
            if abs(normal[1]) > 0.5:
                continue
            assert dot(radial(position), normal) < 1.0 - 1e-4


def _named_model(name: str):
    def model(root: shapes.group):
        root.add(solid.cube(cm(1), cm(1), cm(1)))
        return "obj"

    model.__name__ = name
    return model


@pytest.mark.parametrize(
    "name,expected",
    [
        ("group/chair", "group/chair.obj"),
        ("group\\chair", "group/chair.obj"),
        ("a/b\\c", "a/b/c.obj"),
        ("a/../chair", "chair.obj"),
        ("./chair", "chair.obj"),
    ],
)
def test_model_name_creates_subdirectories(tmp_path: Path, name: str, expected: str):
    out = tmp_path / "out"
    shapes.library.model(_named_model(name))
    shapes.library.output_directory = out
    (path,) = shapes.library.build_models()
    assert Path(path).resolve() == (out / expected).resolve()
    assert (out / expected).is_file()


@pytest.mark.parametrize(
    "name",
    [
        "../escaped",
        "..\\escaped",
        "a/../../escaped",
        "a\\..\\..\\escaped",
        "/absolute",
        "\\absolute",
    ],
)
def test_model_name_cannot_leave_output_directory(name: str):
    with pytest.raises(ValueError, match="leaves the output directory"):
        shapes.library.model(_named_model(name))


@pytest.mark.parametrize(
    "name,message",
    [
        ("nul\0byte", "model `nul\\0byte`: the name has a NUL character"),
        ("c:chair", "has a `:`"),
        ("chair:stream", "has a `:`"),
        ("CON", "`CON` is a device name on Windows"),
        ("nul", "`nul` is a device name on Windows"),
        ("Aux.chair", "`Aux` is a device name on Windows"),
        ("prn /chair", "`prn` is a device name on Windows"),
        ("group/com1", "`com1` is a device name on Windows"),
        ("lpt0\\chair", "`lpt0` is a device name on Windows"),
        ("com¹", "`com¹` is a device name on Windows"),
    ],
)
def test_model_name_must_be_portable(name: str, message: str):
    with pytest.raises(ValueError, match=re.escape(message)):
        shapes.library.model(_named_model(name))


@pytest.mark.parametrize(
    "name", ["console", "com", "com10", "lpt", "nul-light", "chair.con", "a/connect"]
)
def test_model_name_close_to_reserved(tmp_path: Path, name: str):
    shapes.library.model(_named_model(name))
    shapes.library.output_directory = tmp_path
    (path,) = shapes.library.build_models()
    assert Path(path).resolve() == (tmp_path / f"{name}.obj").resolve()
    assert Path(path).is_file()
