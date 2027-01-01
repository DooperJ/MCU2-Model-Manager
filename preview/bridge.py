"""Offline Godot 3.2.2 receiver. Run only with a trusted desktop engine and local copies."""
import argparse
import json
import os
from pathlib import Path
import shutil
import signal
import subprocess
import sys
import tempfile
import time

HERE = Path(__file__).resolve().parent


def prepare(root, studio, finish):
    project = root / "project"
    if studio:
        # Keep the tester's original renderer, inputs and project files untouched.
        shutil.copytree(studio / "Mission-Weather/project", project)
        if finish:
            # Optional reference material pass for the studio's packed mesh format.
            for file in ("MS_Body.shader", "MS_Glass.shader", "MS_Shadow.shader"):
                shader = project / "Lab" / "high" / file
                if not shader.is_file():
                    raise SystemExit("This studio does not provide the expected Lab/high materials")
                shutil.copyfile(HERE / "finish" / file, shader)
            shutil.copyfile(HERE / "finish/sky.shader", project / "Weather/sky.shader")
        controller = project / "Weather/controller.gd"
        controller.rename(controller.with_name("local_controller.gd"))
        shutil.copyfile(HERE / "studio_controller.gd", controller)
        sys.path.insert(0, str(studio / "tools"))
        from launch import schedule, SUZHOU, write_state

        def sky(now):
            write_state(root / "sky.json", schedule(*SUZHOU, now))
    else:
        project.mkdir()
        (project / "project.godot").write_text("config_version=4\n")
        shutil.copyfile(HERE / "studio.shader", project / "studio.shader")
        shutil.copyfile(HERE / "fall.shader", project / "fall.shader")
        shutil.copyfile(HERE / "example.gd", project / "example.gd")
        sky = None
    shutil.copyfile(HERE / "parking_input.gd", project / "parking_input.gd")
    return project, sky


def run(args, root):
    project, sky = prepare(root, args.studio, args.finish)
    script = "demo.gd" if args.studio else "example.gd"
    engine = args.godot or args.studio / "Mission-Weather/bin/godot322-gl"
    data = args.data or root / "data"
    runtime = args.run_dir or data
    extra = ['--detail'] if args.detail else []
    if args.test:
        data.mkdir()
        runtime = root / "run"
        runtime.mkdir()
        script = "test_studio.gd" if args.studio else "test_example.gd"
        for name in ("test_receiver.gd", script):
            shutil.copyfile(HERE / name, project / name)
        extra += ["--no-window", "--check-weather"]
    if args.simulate_park:
        runtime = root / "simulation"
        runtime.mkdir()
        print("Simulated Park • desktop only", flush=True)
    cmd = [str(engine), "--path", str(project), "--resolution", "960x600",
           "--audio-driver", "Dummy", "--video-driver", "GLES2", "-s", script,
           "--manager-data", str(data), "--manager-run", str(runtime), *extra]
    if sky:
        cmd += ["--sky-file", str(root / "sky.json")]
        sky(int(time.time()))
    next_sky = time.monotonic() + 60

    def heartbeat():
        if args.simulate_park:
            if os.path.lexists(data / "parking-state.json"):
                raise SystemExit("Simulation refused: a state file exists in --data.")
            temp = runtime / "state.tmp"
            temp.write_text(json.dumps({"parked": True, "at": int(time.time())}))
            temp.replace(runtime / "parking-state.json")

    heartbeat()
    env = dict(os.environ, LANG="en_US.UTF-8", LC_ALL="en_US.UTF-8")
    if args.test:
        result = subprocess.run(cmd, env=env, capture_output=True, text=True, timeout=40)
        log = result.stdout + result.stderr
        if result.returncode or "RECEIVER_OK" not in log or "ERROR:" in log:
            raise SystemExit(log[-2500:])
        print("RECEIVER_OK • " + ("studio" if args.studio else "standalone"))
        return 0
    proc = subprocess.Popen(cmd, env=env)
    try:
        while True:
            try:
                return proc.wait(timeout=1)
            except subprocess.TimeoutExpired:
                heartbeat()
                if sky and time.monotonic() >= next_sky:
                    sky(int(time.time()))
                    next_sky = time.monotonic() + 60
    finally:
        if proc.poll() is None:
            proc.terminate()
            try:
                proc.wait(timeout=4)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()


def main():
    p = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    p.add_argument("--studio", type=Path, help="Trusted local weather-studio project root")
    p.add_argument("--finish", action="store_true", help="Studio only: try the high tier paint, glass, shadow and backdrop")
    p.add_argument("--detail", action="store_true", help="Studio only: request desktop supersampling")
    p.add_argument("--godot", type=Path, help="Desktop Godot 3.2.2 executable")
    src = p.add_mutually_exclusive_group(required=True)
    src.add_argument("--data", type=Path, help="Read-only local input directory")
    src.add_argument("--test", action="store_true", help="Temporary fixtures only")
    state = p.add_mutually_exclusive_group()
    state.add_argument("--run-dir", type=Path, help="Heartbeat directory (default: --data)")
    state.add_argument("--simulate-park", action="store_true", help="Local simulated P only")
    args = p.parse_args()
    if (args.finish or args.detail) and not args.studio:
        p.error("--detail and --finish require --studio")
    if not args.godot and not args.studio:
        p.error("Supply --godot or --studio")
    if args.test and (args.run_dir or args.simulate_park):
        p.error("--test takes no external state")
    for key in ("studio", "data", "run_dir", "godot"):
        path = getattr(args, key)
        if path:
            if not (path.is_file() if key == "godot" else path.is_dir()):
                p.error("Invalid path for " + key)
            setattr(args, key, path.resolve())
    with tempfile.TemporaryDirectory(prefix="parking-preview-") as temp:
        return run(args, Path(temp))


if __name__ == "__main__":
    def stop(signum, frame):
        raise SystemExit(128 + signum)
    signal.signal(signal.SIGTERM, stop)
    sys.exit(main())
