extends Reference
# Read-only, fail-closed desktop consumer. No model scripts or data-supplied resources are loaded.
const OFF = {"kind":"off", "particles":false, "night":false}
var data_dir = ""
var run_dir = ""
var sample = OFF
var until = 0
var last_time = 0
var poll_at = 0

func _init():
    var args = OS.get_cmdline_args()
    for i in range(args.size()-1):
        if args[i] == "--manager-data":
            data_dir = args[i+1]
        if args[i] == "--manager-run":
            run_dir = args[i+1]

func read_json(path):
    var f = File.new()
    if f.open(path, File.READ) != OK:
        return {}
    var text = f.get_as_text() if f.get_len() <= 1024 else ""
    f.close()
    if text.empty() or validate_json(text) != "":
        return {}
    var result = JSON.parse(text)
    if result.error != OK or typeof(result.result) != TYPE_DICTIONARY:
        return {}
    return result.result

func fresh(stamp, now, ttl):
    return typeof(stamp) in [TYPE_INT, TYPE_REAL] and stamp == floor(stamp) and stamp > 0 and stamp <= now and now-stamp <= ttl

func snapshot(now):
    if data_dir.empty() or run_dir.empty():
        return OFF
    var state = read_json(run_dir.plus_file("parking-state.json"))
    if state.size() != 2 or typeof(state.get("parked")) != TYPE_BOOL or not state.parked:
        return OFF
    if not fresh(state.get("at"), now, 5):
        return OFF
    until = state.at + 5
    var prefs = read_json(data_dir.plus_file("parking-weather.json"))
    if prefs.size() != 2 or typeof(prefs.get("particles")) != TYPE_BOOL:
        return OFF
    var mode = prefs.get("mode")
    var night = false
    if mode == "auto":
        var weather = read_json(data_dir.plus_file("parking-current.json"))
        if weather.size() != 4 or typeof(weather.get("is_day")) != TYPE_BOOL:
            return OFF
        if not weather.get("source") in ["open-meteo", "fixture"] or not fresh(weather.get("observed_at"), now, 1800):
            return OFF
        if not weather.get("kind") in ["sun", "rain", "snow", "cloud"]:
            return OFF
        mode = weather.kind
        night = not weather.is_day
        until = min(until, weather.observed_at+1800)
    elif not mode in ["sun", "rain", "snow"]:
        return OFF
    return {"kind":mode, "particles":prefs.particles, "night":night}

func current():
    var ticks = OS.get_ticks_msec()
    var now = OS.get_unix_time()
    # Expiry is checked each frame, including the first frame after sleep.
    if ticks >= poll_at or now < last_time or (sample.kind != "off" and now > until):
        sample = snapshot(now)
        last_time = now
        poll_at = ticks + 200
    return sample
