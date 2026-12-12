# Copyright (c) 2026 Marcin Zdun
# This code is licensed under MIT license (see LICENSE for details)

"""`python -m shapes`, run in a child interpreter."""

import subprocess
import sys
import textwrap
from pathlib import Path

import pytest
import shapes


def run_shapes(env: dict[str, str], *args: str):
    return subprocess.run(
        [sys.executable, "-m", "shapes", *args],
        env=env,
        capture_output=True,
        text=True,
        timeout=60,
        check=False,
    )


def test_version(module_env: dict[str, str]):
    proc = run_shapes(module_env, "--version")
    assert proc.returncode == 0, proc.stderr
    assert proc.stdout.strip() == f"shapes {shapes.__version__}"


def test_unknown_option(module_env: dict[str, str]):
    proc = run_shapes(module_env, "--no-such-option")
    assert proc.returncode == 2
    assert "unrecognized argument" in proc.stderr


# ---------------------------------------------------------------------------
# Finding and loading the scripts

MODEL = """\
from shapes import cm, library, solid


@library.model
def {name}(root):
    root.add(solid.cube(cm(1), cm(1), cm(1)))
"""


def write(directory: Path, filename: str, source: str) -> Path:
    path = directory / filename
    path.write_text(textwrap.dedent(source), encoding="UTF-8")
    return path


@pytest.fixture(name="scripts")
def fixture_scripts(tmp_path: Path) -> Path:
    directory = tmp_path / "scripts"
    directory.mkdir()
    return directory


def run_in(env: dict[str, str], tmp_path: Path, scripts: Path, *names: str):
    """Runs the tool on `scripts` from tmp_path, writing to tmp_path/out."""
    return subprocess.run(
        [
            sys.executable,
            "-m",
            "shapes",
            "-d",
            str(scripts),
            "-o",
            str(tmp_path / "out"),
            *names,
        ],
        env=env,
        cwd=tmp_path,
        capture_output=True,
        text=True,
        timeout=60,
        check=False,
    )


def test_default_runs_model_scripts_only(module_env, tmp_path, scripts):
    write(scripts, "table.model.py", "print('table')\n" + MODEL.format(name="table"))
    write(scripts, "chair.model.py", "print('chair')\n" + MODEL.format(name="chair"))
    write(scripts, "notes.py", "print('notes')\n")
    proc = run_in(module_env, tmp_path, scripts)
    assert proc.returncode == 0, proc.stderr
    # sorted by name, the helper is never run; every model is listed, as it
    # is written
    assert proc.stdout.splitlines() == [
        "chair",
        "    chair: chair.glb",
        "table",
        "    table: table.glb",
    ]
    assert sorted(p.name for p in (tmp_path / "out").iterdir()) == [
        "chair.glb",
        "table.glb",
    ]


def test_named_script(module_env, tmp_path, scripts):
    write(scripts, "chair.model.py", MODEL.format(name="chair"))
    write(scripts, "table.model.py", MODEL.format(name="table"))
    write(scripts, "stool.py", MODEL.format(name="stool"))
    proc = run_in(module_env, tmp_path, scripts, "chair", "stool.py", "table.model.py")
    assert proc.returncode == 0, proc.stderr
    assert sorted(p.name for p in (tmp_path / "out").iterdir()) == [
        "chair.glb",
        "stool.glb",
        "table.glb",
    ]


def test_script_named_like_a_loaded_module(module_env, tmp_path, scripts):
    # `abc` is imported by the interpreter itself; the script still runs
    write(scripts, "abc.model.py", MODEL.format(name="box"))
    write(scripts, "os.py", MODEL.format(name="other"))
    proc = run_in(module_env, tmp_path, scripts, "abc", "os")
    assert proc.returncode == 0, proc.stderr
    assert sorted(p.name for p in (tmp_path / "out").iterdir()) == [
        "box.glb",
        "other.glb",
    ]


def test_helper_does_not_shadow_stdlib(module_env, tmp_path, scripts):
    write(scripts, "json.py", "print('planted json.py')\n")
    write(scripts, "chair.model.py", "import json\n" + MODEL.format(name="chair"))
    proc = run_in(module_env, tmp_path, scripts)
    assert proc.returncode == 0, proc.stderr
    assert "planted" not in proc.stdout


def test_help_of_the_scripts_directory(module_env):
    proc = run_shapes(module_env, "--help")
    assert proc.returncode == 0, proc.stderr
    assert "python -P -m shapes" in proc.stdout
    assert "PYTHONSAFEPATH=1" in proc.stdout


def test_safe_path_in_the_scripts_directory(module_env, tmp_path, scripts):
    # started in the scripts directory, without -d, as the help of -d says
    write(scripts, "json.py", "print('planted json.py')\n")
    write(scripts, "chair.model.py", "import json\n" + MODEL.format(name="chair"))
    proc = subprocess.run(
        [sys.executable, "-P", "-m", "shapes", "-o", str(tmp_path / "out")],
        env=module_env,
        cwd=scripts,
        capture_output=True,
        text=True,
        timeout=60,
        check=False,
    )
    assert proc.returncode == 0, proc.stderr
    assert "planted" not in proc.stdout
    assert (tmp_path / "out" / "chair.glb").is_file()


def test_scripts_import_their_helpers(module_env, tmp_path, scripts):
    write(scripts, "helper.py", "SIDE = 2\n")
    write(
        scripts,
        "chair.model.py",
        """\
        import sys
        from helper import SIDE
        from shapes import cm, library, solid

        print(__name__, sys.path.count(sys.path[-1]))


        @library.model
        def chair(root):
            import helper  # pylint: disable=import-outside-toplevel

            root.add(solid.cube(cm(helper.SIDE), cm(SIDE), cm(SIDE)))
        """,
    )
    proc = run_in(module_env, tmp_path, scripts)
    assert proc.returncode == 0, proc.stderr
    assert proc.stdout.splitlines() == ["shapes:chair 1", "    chair: chair.glb"]
    assert (tmp_path / "out" / "chair.glb").is_file()


def test_search_path_is_restored(module_env, tmp_path, scripts):
    # the script directory is on sys.path only while its script runs
    write(
        scripts,
        "a.model.py",
        "import sys\nprint(sys.path[-1])\n" + MODEL.format(name="a"),
    )
    write(
        scripts,
        "b.model.py",
        "import sys\nprint(sys.path.count(sys.path[-1]))\n" + MODEL.format(name="b"),
    )
    proc = run_in(module_env, tmp_path, scripts)
    assert proc.returncode == 0, proc.stderr
    directory, _, count, _ = proc.stdout.splitlines()
    assert Path(directory) == scripts.resolve()
    assert count == "1"


def test_search_path_is_restored_past_an_entry_failing_to_compare(
    module_env, tmp_path, scripts
):
    # the entry after ours fails to compare: the error is reported, as one
    # in __del__ is, the entry is skipped, and ours is removed
    write(
        scripts,
        "a.model.py",
        MODEL.format(name="a") + textwrap.dedent("""\


            class Uncomparable:
                __hash__ = object.__hash__

                def __eq__(self, other):
                    raise RuntimeError("cannot compare")


            import sys

            sys.path.append(Uncomparable())
            """),
    )
    write(
        scripts,
        "b.model.py",
        "import sys\n"
        "sys.path[:] = [entry for entry in sys.path if isinstance(entry, str)]\n"
        "print(sys.path.count(sys.path[-1]))\n" + MODEL.format(name="b"),
    )
    proc = run_in(module_env, tmp_path, scripts)
    assert proc.returncode == 0, proc.stderr
    assert proc.stdout.splitlines() == [
        "    a: a.glb",
        "1",
        "    b: b.glb",
    ]
    # the context is the repr of the message, which holds the repr of the path
    context = f"removing {str(scripts)!r} from sys.path"
    assert f"Exception ignored in: {context!r}" in proc.stderr
    assert "RuntimeError: cannot compare" in proc.stderr


def test_search_path_stays_when_the_script_fails(run_python, tmp_path, scripts):
    # an error on its way out of the script: sys.path is left as it is
    write(scripts, "fail.model.py", "raise RuntimeError('script failed')\n")
    proc = run_python(f"""\
        import sys

        scripts = {str(scripts)!r}
        try:
            shapes._main_importer.main(
                ["shapes", "-d", scripts, "-o", {str(tmp_path / "out")!r}]
            )
        except RuntimeError as error:
            print(error)
        print(sys.path.count(scripts), sys.path[-1] == scripts)
        """)
    assert proc.returncode == 0, proc.stderr
    assert proc.stdout.splitlines() == ["script failed", "1 True"]
    assert proc.stderr == ""


def test_script_without_models(module_env, tmp_path, scripts):
    write(scripts, "empty.model.py", "pass\n")
    proc = run_in(module_env, tmp_path, scripts)
    assert proc.returncode == 1
    assert "registered no models" in proc.stderr


def test_unknown_script(module_env, tmp_path, scripts):
    proc = run_in(module_env, tmp_path, scripts, "missing")
    assert proc.returncode == 2
    assert "script `missing` not found" in proc.stderr


def test_no_model_scripts(module_env, tmp_path, scripts):
    write(scripts, "chair.py", MODEL.format(name="chair"))
    proc = run_in(module_env, tmp_path, scripts)
    assert proc.returncode == 2
    assert "no `*.model.py` scripts" in proc.stderr


def test_chosen_format(module_env, tmp_path, scripts):
    write(scripts, "chair.model.py", MODEL.format(name="chair"))
    proc = run_in(module_env, tmp_path, scripts, "-f", "objnomtl")
    assert proc.returncode == 0, proc.stderr
    assert proc.stdout.splitlines() == ["    chair: chair.obj"]
    assert sorted(p.name for p in (tmp_path / "out").iterdir()) == ["chair.obj"]


def test_output_directory_cannot_be_made(module_env, tmp_path, scripts):
    # a directory inside a file: the path is no directory yet, so it passes
    # the arguments, but cannot be made
    write(scripts, "chair.model.py", MODEL.format(name="chair"))
    blocker = write(tmp_path, "blocker.txt", "not a directory\n")
    outdir = blocker / "out"
    proc = run_shapes(module_env, "-d", str(scripts), "-o", str(outdir))
    assert proc.returncode == 1
    assert proc.stdout == ""
    assert (
        f"python -m shapes: error: cannot create output directory `{outdir}`: "
        in proc.stderr
    )
    assert blocker.is_file()


def test_models_built_by_the_script_are_listed_once(module_env, tmp_path, scripts):
    write(
        scripts,
        "chair.model.py",
        MODEL.format(name="chair") + "\n\nlibrary.build_models()\n",
    )
    proc = run_in(module_env, tmp_path, scripts)
    assert proc.returncode == 0, proc.stderr
    assert proc.stdout.splitlines() == ["    chair: chair.glb"]


NAMED_MODELS = """\
from shapes import cm, library, solid


def add(name):
    def model(root):
        root.add(solid.cube(cm(1), cm(1), cm(1)))

    model.__name__ = name
    library.model(model)


for name in {names!r}:
    add(name)
"""

# model name, line listed; each line is an entry of a YAML block mapping:
# underscores in the name read as spaces and slashes as ": ", the path is
# relative to the output directory, and a scalar, which would not read back
# as the same string, is double-quoted
LISTED = [
    ("plain_name", "    plain name: plain_name.glb"),
    ("doors/left_ajar", '    "doors: left ajar": doors/left_ajar.glb'),
    ("&anchor", '    "&anchor": "&anchor.glb"'),
    ("'quote", '    "\'quote": "\'quote.glb"'),
    ("true", '    "true": true.glb'),
    ("x_#tag", '    "x #tag": x_#tag.glb'),
    ("_lead", '    " lead": _lead.glb'),
    ("tail_", '    "tail ": tail_.glb'),
    ("1_door", '    "1 door": "1_door.glb"'),
]


@pytest.mark.parametrize("name, line", LISTED, ids=[name for name, _ in LISTED])
def test_listed_line(module_env, tmp_path, scripts, name, line):
    write(scripts, "models.model.py", NAMED_MODELS.format(names=[name]))
    proc = run_in(module_env, tmp_path, scripts)
    assert proc.returncode == 0, proc.stderr
    assert proc.stdout.splitlines() == [line]


def test_listing_is_yaml(module_env, tmp_path, scripts):
    yaml = pytest.importorskip("yaml")
    names = [name for name, _ in LISTED]
    write(scripts, "models.model.py", NAMED_MODELS.format(names=names))
    proc = run_in(module_env, tmp_path, scripts)
    assert proc.returncode == 0, proc.stderr
    expected = {
        name.replace("_", " ").replace("/", ": "): f"{name}.glb" for name in names
    }
    assert yaml.safe_load(proc.stdout) == expected
    for path in expected.values():
        assert (tmp_path / "out" / path).is_file()
