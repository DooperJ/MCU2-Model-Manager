extends Reference
# Only the test launcher uses these fixtures, in its own temporary project.
var fixtures = preload("res://parking_input.gd").new()
var failures = 0

func expect(ok, reason):
    if not ok:
        print("FAILED ", reason)
        failures += 1

func put(path, value):
    var f = File.new()
    expect(f.open(path, File.WRITE) == OK, "write fixture")
    f.store_string(value if typeof(value) == TYPE_STRING else JSON.print(value))
    f.close()

func update_case(controller, kind):
    if controller != null:
        controller.receiver.poll_at = 0
        controller.update(1.5, 41.0, 1.4, 0.0)
        expect(controller.live == kind, kind)
        expect(controller.parking == (kind != "off"), "parked")
        var background = controller.old_bg if kind == "off" else controller.sky
        expect(controller.bg_node.material_override == background, "background")
    expect(fixtures.snapshot(OS.get_unix_time()).kind == kind, "receiver: "+kind)

func pixel(tree, controller):
    if controller == null:
        tree.input.poll_at = 0
        tree._idle(0.0)
    VisualServer.force_draw()
    var image = tree.get_root().get_texture().get_data()
    expect(image.get_width()==960 and image.get_height()==600, "viewport")
    image.lock()
    var c = image.get_pixel(25, 530)
    image.unlock()
    return c

func capture_corner(tree):
    var frame = tree.get_root().get_texture().get_data()
    return frame.get_rect(Rect2(0, 420, 260, 175)).get_data().hex_encode()

func verify(tree, controller = null):
    var now = OS.get_unix_time()
    var state = fixtures.run_dir.plus_file("parking-state.json")
    var prefs = fixtures.data_dir.plus_file("parking-weather.json")
    var weather = fixtures.data_dir.plus_file("parking-current.json")
    update_case(controller, "off")
    yield(tree, "idle_frame")
    var initial = pixel(tree, controller)
    put(prefs, {"particles":true,"mode":"auto"})
    put(state, {"at":now,"parked":true})
    update_case(controller, "off")
    var last = initial
    for kind in ["sun","rain","cloud","snow"]:
        now = OS.get_unix_time()
        put(state, {"at":now,"parked":true})
        put(weather, {"observed_at":now,"kind":kind,"source":"fixture","is_day":true})
        update_case(controller, kind)
        if controller != null:
            expect(controller.fall_mesh.visible == (kind in ["rain","snow"]), "precipitation")
        yield(tree, "idle_frame")
        var current = pixel(tree, controller)
        expect(current != last, "background colour: "+kind)
        last = current
        if kind in ["rain", "snow"]:
            var before = capture_corner(tree)
            if controller == null:
                tree._idle(0.36)
            else:
                controller.update(0.36, 41.0, 1.4, 0.0)
            VisualServer.force_draw()
            expect(before != capture_corner(tree), "animated pixels: "+kind)
    put(prefs, {"mode":"auto","particles":false})
    update_case(controller, "snow")
    if controller != null:
        expect(not controller.fall_mesh.visible, "particles off")
    for stamp in [now-1801,now+120,now-.5]:
        put(weather, {"observed_at":stamp,"kind":"rain","source":"open-meteo","is_day":false})
        update_case(controller, "off")
    put(prefs, {"mode":"sun","particles":false})
    update_case(controller, "sun")
    for bad in [{"parked":false,"at":now},{"parked":1,"at":now},{"at":now-6,"parked":true},
                {"parked":true,"at":now+120},{"parked":true},"[]","{"]:
        put(state, bad)
        update_case(controller, "off")
    put(state, {"parked":true,"at":OS.get_unix_time()})
    for bad in [{"mode":"invalid","particles":true},{"mode":"sun","particles":"true"},"{},","[]"]:
        put(prefs, bad)
        update_case(controller, "off")
    expect(pixel(tree, controller) == initial, "background restored")
    if failures == 0:
        print("RECEIVER_OK")
    return failures == 0
