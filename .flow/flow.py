#!/usr/bin/env python3

# Copyright (c) 2026 Marcin Zdun
# This code is licensed under MIT license (see LICENSE for details)

from __future__ import annotations

import os
import shutil
import subprocess
import sys
from contextlib import contextmanager
from pathlib import Path

# the packages needed by the build itself are in requirements.txt
REQUIREMENTS_TXT = Path(__file__).parent / "requirements.txt"
PROJECT_ROOT = Path(__file__).parent.parent
PYTHON_EXECUTABLE = sys.executable


def python(*args: str, capture_output: bool = False):
    return subprocess.run(
        [PYTHON_EXECUTABLE, *args],
        shell=False,
        capture_output=capture_output,
        check=False,
    )


def pip(*args: str):
    return python("-m", "pip", *args, capture_output=True)


def venv(*args: str):
    return python("-m", "venv", *args)


@contextmanager
def cd(path: Path):
    prev = Path().absolute()
    os.chdir(path)
    try:
        yield
    finally:
        os.chdir(prev)


def get_venv_path():
    bindir = Path(".venv", "bin")
    scripts = Path(".venv", "Scripts")

    if bindir.is_dir():
        return bindir

    if scripts.is_dir():
        return scripts

    return None


def export_venv(venv_root: Path | str):
    """Make child processes (proj-flow -> cmake -> ctest) see the venv.

    Besides what `activate` does, repoint FindPython's root hints:
    actions/setup-python exports them to the base interpreter and
    FindPython searches those HINTS before VIRTUAL_ENV, so otherwise
    CMake's Python3_EXECUTABLE (and ctest's `python -m pytest`) would
    escape the venv.
    """
    venv_root = str(venv_root)
    os.environ["VIRTUAL_ENV"] = venv_root
    os.environ.pop("PYTHONHOME", None)
    export_python_root(venv_root)


def export_python_root(root: Path | str):
    """Point FindPython (and so CMake's Python3_EXECUTABLE) at `root`.

    Without a hint, FindPython on Windows searches the registry before
    PATH, so it picks a python.org install over the interpreter running
    this script, e.g. one selected by pyenv-win, whose versions are not
    registered, and whose shims (.bat) FindPython cannot use anyway.
    """
    for prefix in ("Python", "Python3"):
        os.environ[f"{prefix}_ROOT_DIR"] = str(root)


def venv_works(bindir: Path):
    """Tell, if the interpreter of the virtual environment starts.

    A .venv restored from a cache may come from an interpreter that is
    not installed anymore, such as an older Python of the hosted tool
    cache: on Linux, its python is a dangling symlink; on Windows, the
    python.exe is there, but the home in pyvenv.cfg is not.
    """
    exec_ext = ".exe" if sys.platform == "win32" else ""
    for name in ("python", "python3"):
        interpreter = bindir / f"{name}{exec_ext}"
        if not interpreter.is_file():
            continue
        try:
            proc = subprocess.run(
                [str(interpreter), "-c", ""], shell=False, capture_output=True
            )
        except OSError:
            continue
        if proc.returncode == 0:
            return True
    return False


def activate_virtual_env():
    global PYTHON_EXECUTABLE

    with cd(PROJECT_ROOT):
        bindir = get_venv_path()

        if bindir is None:
            venv(".venv")
            bindir = get_venv_path()
        elif not venv_works(bindir):
            print(
                "The interpreter of .venv does not run, recreating it.",
                file=sys.stderr,
            )
            venv("--clear", ".venv")
            bindir = get_venv_path()

        if bindir is not None:
            export_venv(bindir.parent.absolute())
            os.environ["PATH"] = f"{bindir.absolute()}{os.pathsep}{os.environ['PATH']}"
            PYTHON_EXECUTABLE = (
                shutil.which("python") or shutil.which("python3") or sys.executable
            )


def requirements_txt_satisfied():
    """Tell, if everything in requirements.txt is already installed.

    With --no-index, pip never leaves the machine and can only succeed, if
    the installed packages are enough; --isolated ignores the user's own
    settings, such as a --find-links directory it could install from.
    """
    return (
        pip(
            "install",
            "--isolated",
            "--dry-run",
            "--no-index",
            "--disable-pip-version-check",
            "-r",
            str(REQUIREMENTS_TXT),
        ).returncode
        == 0
    )


def bootstrap_proj_flow(with_venv: bool):
    if sys.prefix != sys.base_prefix:
        # already running from a venv (e.g. .venv/bin on PATH, or CMake
        # calling .venv/bin/python directly); find its proj-flow first,
        # not one from pyenv or pipx later on PATH
        export_venv(sys.prefix)
        bindir = Path(sys.executable).parent
        os.environ["PATH"] = f"{bindir}{os.pathsep}{os.environ['PATH']}"
    else:
        # e.g. a pyenv shim; activate_virtual_env() repoints it, if needed
        export_python_root(sys.prefix)

    if requirements_txt_satisfied():
        return True

    if sys.prefix == sys.base_prefix and with_venv:
        activate_virtual_env()

        if requirements_txt_satisfied():
            return True

    if pip("--version").returncode != 0:
        print("Cannot call pip as a module. Exiting.\n", file=sys.stderr)
        sys.exit(1)

    # pip reports to stdout, which belongs to the proj-flow command (e.g.
    # `system --format os`, captured by CMake).
    install = subprocess.run(
        [
            PYTHON_EXECUTABLE,
            "-m",
            "pip",
            "install",
            "-r",
            str(REQUIREMENTS_TXT),
            "--disable-pip-version-check",
        ],
        shell=False,
        stdout=sys.stderr,
        check=False,
    )
    if install.returncode != 0:
        print(
            f"Cannot install {REQUIREMENTS_TXT.name} with current pip. Exiting.\n",
            file=sys.stderr,
        )
        sys.exit(1)

    return requirements_txt_satisfied()


def check_no_venv():
    args = sys.argv[1:]

    while args and args[0].startswith("-"):
        args = args[1:]

    if not args or args[0] != "bootstrap":
        return False

    return "--no-venv" in args[1:]


def main():
    with_venv = not check_no_venv()
    if not bootstrap_proj_flow(with_venv):
        print(f"Cannot find all the packages from {REQUIREMENTS_TXT}", file=sys.stderr)
        return 1

    with cd(PROJECT_ROOT):
        return python("-m", "proj_flow", *sys.argv[1:]).returncode


if __name__ == "__main__":
    sys.exit(main())
