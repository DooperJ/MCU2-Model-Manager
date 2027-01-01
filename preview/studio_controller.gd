extends "res://Weather/local_controller.gd"
# Keep the studio renderer, camera and animation tree. Only replace the weather input.
var receiver = preload("res://parking_input.gd").new()

func init(cam, stage, compare, root, _ui):
    .init(cam, stage, compare, root, false)
    choose("off")
    allow("unknown")

func keys():
    if down_once(KEY_C):
        celestial.reset()
    if parking and live == "sun":
        if down_once(KEY_BRACKETLEFT):
            celestial.step_day(-1)
        if down_once(KEY_BRACKETRIGHT):
            celestial.step_day(1)

func update(dt, yaw, el, night):
    var state = receiver.current()
    if state.kind != mode or state.particles != particles:
        print("PREVIEW_SCENE ", state.kind, " particles=", state.particles)
    if state.kind == "off":
        if parking:
            choose("off")
            allow("unknown")
            celestial.reset()
    else:
        if not parking:
            allow("P")
        if state.kind != mode:
            choose(state.kind)
    particles = state.particles
    auto_night = state.night
    .update(dt, yaw, el, night)
