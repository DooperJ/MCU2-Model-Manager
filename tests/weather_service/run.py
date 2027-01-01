"""Exercise the native parking service with an in-memory gear source and weather provider."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--tsan", action="store_true", help="Also check for data races with ThreadSanitizer")
    args = parser.parse_args()
    here = Path(__file__).resolve().parent
    src = here.parents[1] / "src"
    with tempfile.TemporaryDirectory() as temp:
        work = Path(temp)
        (work / "data").mkdir()
        (work / "run").mkdir()
        # Use the project's file and JSON implementations, omitting the Linux process runner.
        util = (src / "util.cpp").read_text(encoding="utf-8")
        files = util[:util.index("// --- SHA-256")]
        files = files.replace('#include "common/log.h"', '').replace('#include <sys/prctl.h>', '')
        (work / "portable.cpp").write_text(files + util[util.index("struct Json::Parser {"):], encoding="utf-8")
        flags = ["-fsanitize=thread", "-O1", "-g"] if args.tsan else []
        subprocess.run([
            os.environ.get("CXX", "c++"), "-std=c++17", "-pthread", "-Wall", "-Wextra", "-Werror", *flags,
            "-I", src, src / "parking_weather.cpp", here / "check.cpp", "portable.cpp", "-o", "check",
        ], cwd=work, check=True)
        env = os.environ.copy()
        if args.tsan:
            env["TSAN_OPTIONS"] = "halt_on_error=1"
        subprocess.run(["./check"], cwd=work, env=env, check=True, timeout=30)


if __name__ == "__main__":
    main()
