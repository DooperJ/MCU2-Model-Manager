"""Compile the real settings page, JSON and persistence against a recording canvas."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile


def run():
    here = Path(__file__).resolve().parent
    src = here.parents[1] / "src"
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        for name in ("ui/canvas.h", "ui/theme.h", "common/log.h"):
            path = work / name
            path.parent.mkdir(exist_ok=True)
            path.write_text('#include "surface.h"\n', encoding="utf-8")
        if sys.platform == "darwin":
            # Unrelated Linux-only subprocess helpers in util.cpp must never run.
            (work / "sys").mkdir()
            (work / "sys/prctl.h").write_text(
                "#include <cstdlib>\n"
                "constexpr int PR_SET_PDEATHSIG = 1;\n"
                "inline int prctl(int, int) { std::abort(); }\n"
                'extern "C" inline int pipe2(int*, int) { std::abort(); }\n',
                encoding="utf-8",
            )
        compiler = [os.environ.get("CXX", "c++"), "-std=c++17", "-pthread", "-I.", "-I", here, "-I", src]
        # Check callback wiring without linking or starting the app or its weather service.
        subprocess.run([*compiler, "-fsyntax-only", src / "main.cpp"], cwd=work, check=True)
        subprocess.run([
            *compiler, "-Wall", "-Wextra", src / "page.cpp", src / "util.cpp",
            here / "check.cpp", "-o", "check",
        ], cwd=work, check=True)
        subprocess.run(["./check"], cwd=work, check=True)
    print("OK: weather preferences, consent, status refresh, persistence and fullscreen")


if __name__ == "__main__":
    run()
