# Copyright (c) 2026 Marcin Zdun
# This code is licensed under MIT license (see LICENSE for details)

"""`shapes.__variant__`, the description of the build of the module, read
from the file next to its binary (see .flow/cmake/variant.cmake)."""

import json
import shutil
import subprocess
import sys
from pathlib import Path

import shapes

_BINARY = Path(shapes.__file__)
_TAG = _BINARY.name.removeprefix("__init__.")


def test_variant_of_this_build():
    path = _BINARY.parent / "__init__.variant.json"
    assert path.is_file(), "the build writes the variant next to the module"
    variant = shapes.__variant__
    assert variant is not None
    assert variant == json.loads(path.read_text(encoding="UTF-8"))
    assert variant["binary"] == _BINARY.name


def _import_copy(module_env: dict[str, str], root: Path) -> object:
    """The `__variant__` of the module imported from root, in a child."""
    env = dict(module_env)
    env["PYTHONPATH"] = str(root)
    proc = subprocess.run(
        [
            sys.executable,
            "-P",
            "-c",
            "import json, shapes; print(json.dumps(shapes.__variant__))",
        ],
        env=env,
        cwd=root,
        capture_output=True,
        text=True,
        timeout=60,
        check=False,
    )
    assert proc.returncode == 0, proc.stderr
    return json.loads(proc.stdout)


def _copy_runtime(target: Path):
    # on the sanitized MSVC builds, the ASan runtime sits next to the module
    for library in _BINARY.parent.glob("*.dll"):
        shutil.copy2(library, target / library.name)


def test_no_variant_file(module_env, tmp_path: Path):
    package = tmp_path / "shapes"
    package.mkdir()
    shutil.copy2(_BINARY, package / _BINARY.name)
    _copy_runtime(package)
    assert _import_copy(module_env, tmp_path) is None


def test_variant_of_a_single_file_module(module_env, tmp_path: Path):
    shutil.copy2(_BINARY, tmp_path / f"shapes.{_TAG}")
    _copy_runtime(tmp_path)
    variant = {"binary": f"shapes.{_TAG}", "build_type": "Release"}
    (tmp_path / "shapes.variant.json").write_text(json.dumps(variant), "UTF-8")
    assert _import_copy(module_env, tmp_path) == variant


def test_variant_does_not_read(module_env, tmp_path: Path):
    package = tmp_path / "shapes"
    package.mkdir()
    shutil.copy2(_BINARY, package / _BINARY.name)
    _copy_runtime(package)
    (package / "__init__.variant.json").write_text("{ not JSON", "UTF-8")
    assert _import_copy(module_env, tmp_path) is None
