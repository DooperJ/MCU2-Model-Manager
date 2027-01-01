extends "res://demo.gd"

func weather_test():
    check(wx.celestial.valid, "local ephemeris")
    act("doors", true)
    var door = car.get_node("Door_LF_Spatial")
    var pose = door.transform
    var fixture = preload("res://test_receiver.gd").new()
    var ok = yield(fixture.verify(self, wx), "completed")
    check(ok, "receiver")
    check(door.transform == pose, "door pose")
    check(car.get_node("Headlights_GLOBAL").visible, "headlights")
