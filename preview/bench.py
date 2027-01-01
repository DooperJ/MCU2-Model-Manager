"""Offline test of the real C++ publisher and Godot receiver, with simulated inputs only."""
import argparse
import json
import os
from pathlib import Path
import select
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent


def build(work):
    src = HERE.parent / "src"
    # Exclude Linux-specific helpers, particularly the subprocess implementation.
    util = (src / "util.cpp").read_text(encoding="utf-8")
    files = util[:util.index("// --- SHA-256")].replace('#include "common/log.h"', '').replace('#include <sys/prctl.h>', '')
    (work / "portable.cpp").write_text(files + util[util.index("struct Json::Parser {"):], encoding="utf-8")
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-pthread", "-Wall", "-Wextra", "-Werror",
                    "-I", src, src / "parking_weather.cpp", src / "weather_feed.cpp", HERE / "bench.cpp",
                    "portable.cpp", "-o", "bench"], cwd=work, check=True)


def smoke(send, work):
    def read(file):
        return json.loads((work / "data" / file).read_text())
    heartbeat = work / "run/parking-state.json"
    send("rain")
    assert json.loads(heartbeat.read_text())["parked"] is True
    assert read("parking-weather.json") == {"mode": "rain", "particles": True}
    send("sun")
    assert read("parking-weather.json")["mode"] == "sun"
    send("p")
    assert not heartbeat.exists()
    send("auto")
    assert not (work / "data/parking-weather-attempt").exists()
    send("p")
    assert read("parking-current.json")["kind"] == "snow"
    send("i")
    assert read("parking-weather.json") == {"mode": "auto", "particles": False}
    send("off")
    assert not heartbeat.exists()
    print("PUBLISHER_OK")


def main():
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    target = parser.add_mutually_exclusive_group(required=True)
    target.add_argument("--test", action="store_true")
    target.add_argument("--studio", type=Path)
    target.add_argument("--godot", type=Path)
    parser.add_argument("--detail", action="store_true")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="offline-studio-") as temp:
        work = Path(temp)
        build(work)
        for folder in ("data", "run"):
            (work / folder).mkdir()
        with subprocess.Popen(["./bench", "--simulation"], cwd=work, stdin=subprocess.PIPE,
                              stdout=subprocess.PIPE, text=True) as host:
            def send(key):
                print(key, file=host.stdin, flush=True)
                status = host.stdout.readline()
                if not status:
                    raise RuntimeError("Publisher stopped unexpectedly")
                print(status.strip(), flush=True)

            try:
                if args.test:
                    smoke(send, work)
                    return
                send("rain")
                cmd = [sys.executable, "-IB", str(HERE / "bridge.py"), "--data", str(work / "data"),
                       "--run-dir", str(work / "run")]
                if args.studio:
                    cmd += ["--studio", str(args.studio.resolve()), "--finish"]
                    if args.detail:
                        cmd.append("--detail")
                else:
                    cmd += ["--godot", str(args.godot.resolve())]
                print("离线演示 · 在终端输入后回车   5 晴  6 雨  7 雪  8 模拟自动降雪  9 关闭  p 切换模拟驻车  i 粒子  q 退出", flush=True)
                keys = dict(zip("56789pi", ["sun", "rain", "snow", "auto", "off", "p", "i"]))
                with subprocess.Popen(cmd) as scene:
                    try:
                        while scene.poll() is None:
                            if not select.select([sys.stdin], [], [], .3)[0]:
                                continue
                            line = sys.stdin.readline()
                            if not line or line.strip() == "q":
                                return
                            if line.strip() in keys:
                                send(keys[line.strip()])
                        if scene.returncode:
                            raise SystemExit(scene.returncode)
                    finally:
                        if scene.poll() is None:
                            scene.terminate()
            finally:
                host.stdin.close()


if __name__ == "__main__":
    main()
