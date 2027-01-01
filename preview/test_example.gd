extends "res://example.gd"

func _init():
    call_deferred("verify")

func disk_pixel(at, x):
    background.set_shader_param("mode", 1.0)
    background.set_shader_param("night", true)
    background.set_shader_param("moon_light", moon_light(at))
    VisualServer.force_draw()
    var frame = get_root().get_texture().get_data()
    frame.lock()
    var strength = frame.get_pixel(x, 480).r
    frame.unlock()
    return strength

func verify():
    var fixture = preload("res://test_receiver.gd").new()
    var ok = yield(fixture.verify(self), "completed")
    var epoch = 947182440
    fixture.expect(suzhou_night(946684800 + 16*3600), "Suzhou midnight")
    fixture.expect(not suzhou_night(946684800 + 4*3600), "Suzhou noon")
    fixture.expect(disk_pixel(epoch+15*86400,222) > disk_pixel(epoch,222)+.3, "full vs new")
    fixture.expect(disk_pixel(epoch+7*86400,251) > disk_pixel(epoch+7*86400,193)+.3, "waxing")
    fixture.expect(disk_pixel(epoch+22*86400,193) > disk_pixel(epoch+22*86400,251)+.3, "waning")
    quit(0 if ok and fixture.failures == 0 else 1)
