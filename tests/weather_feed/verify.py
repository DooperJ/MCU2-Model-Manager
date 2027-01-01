"""Portable weather adapter tests. No network unless --live-suzhou is explicitly requested."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--live-suzhou", action="store_true",
                    help="Send one request for central Suzhou to Open-Meteo and validate the live result")
args = parser.parse_args()
here = Path(__file__).resolve().parent
src = here.parents[1] / "src"

with tempfile.TemporaryDirectory() as temp:
    work = Path(temp)
    # Keep the project's JSON and file helpers verbatim, omitting Linux-only process setup.
    util = (src / "util.cpp").read_text(encoding="utf-8")
    portable = util[:util.index("// --- SHA-256")].replace('#include "common/log.h"', '').replace('#include <sys/prctl.h>', '')
    (work / "portable.cpp").write_text(portable + util[util.index("struct Json::Parser {"):], encoding="utf-8")
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-Wall", "-Wextra", "-Werror",
                    "-I", src, src / "weather_feed.cpp", here / "check.cpp", "portable.cpp", "-o", "check"],
                   cwd=work, check=True)
    subprocess.run(["./check", temp], cwd=work, check=True)
    if args.live_suzhou:
        print("Weather data: https://open-meteo.com/ · CC BY 4.0 · WMO codes mapped to display scenes.", flush=True)
        command = json.loads((work / "curl.json").read_text())
        response = subprocess.run(command, cwd=work, capture_output=True, timeout=9)
        if response.returncode:
            raise SystemExit(f"Open-Meteo request failed with curl exit {response.returncode}")
        (work / "response").write_bytes(response.stdout)
        (work / "live").mkdir()
        result = subprocess.run(["./check", "live", "response"], cwd=work)
        if result.returncode:
            raise SystemExit("Live response unusable. Check the HTTP status, local clock and freshness of current.time.")
