extends SceneTree
# Asset-free receiver example. One background quad and one precipitation mesh.
var input = preload("res://parking_input.gd").new()
var background = ShaderMaterial.new()
var precipitation = ShaderMaterial.new()
var field = MeshInstance.new()
var phase = 0.0
var last = ""
var manual_sky = false
var minute = -1
var local_night = false
var preview_night = -1
var day_offset = 0
var last_key = 0

# Decorative approximations in UTC. No device position, ephemeris data or network.
func suzhou_night(at):
    var latitude = deg2rad(31.30)
    var solar_hour = fposmod(at / 3600.0 + 120.58 / 15.0, 24.0)
    var year = TAU * ((at - 946684800) / 86400.0 + 10.0) / 365.2422
    var tilt = -deg2rad(23.44) * cos(year)
    var altitude_sine = sin(latitude)*sin(tilt) + cos(latitude)*cos(tilt)*cos((solar_hour-12.0)*PI/12.0)
    return altitude_sine < -0.0145

func moon_light(at):
    # Mean synodic month from a new moon near 2000-01-06 18:14 UTC.
    var angle = TAU * fposmod((at - 947182440) / 86400.0, 29.53059) / 29.53059
    return Vector2(sin(angle), -cos(angle))

func sunny_night(at, weather_night):
    var key = 0
    for k in [KEY_N, KEY_BRACKETLEFT, KEY_BRACKETRIGHT, KEY_C]:
        if Input.is_key_pressed(k):
            key = k
    var night = local_night if manual_sky else weather_night
    if key != 0 and key != last_key:
        if key == KEY_C:
            preview_night = -1
            day_offset = 0
        elif key == KEY_N:
            preview_night = 1 - (int(night) if preview_night < 0 else preview_night)
        else:
            day_offset += 1 if key == KEY_BRACKETRIGHT else -1
            preview_night = 1
        minute = -1
    last_key = key
    if minute != int(at / 60):
        minute = int(at / 60)
        local_night = suzhou_night(at)
        background.set_shader_param("moon_light", moon_light(at + day_offset*86400))
    if preview_night >= 0:
        return preview_night == 1
    return local_night if manual_sky else weather_night

func _init():
    var camera = Camera.new()
    camera.fov = 17.0
    camera.current = true
    get_root().add_child(camera)
    var stage = MeshInstance.new()
    stage.mesh = QuadMesh.new()
    stage.mesh.size = Vector2(2, 2)
    stage.translation = Vector3(0, 0, -45)
    background.shader = preload("res://studio.shader")
    stage.material_override = background
    camera.add_child(stage)
    make_field(camera)

func make_field(camera):
    var vertices = PoolVector3Array()
    var colors = PoolColorArray()
    var uv = PoolVector2Array()
    var indices = PoolIntArray()
    var rng = RandomNumberGenerator.new()
    rng.seed = 19006
    # Each group of three quads shares wind and depth. The shader uses Z for the species.
    var corners = [Vector2(0,0), Vector2(1,0), Vector2(1,1), Vector2(0,1)]
    var origin = Vector2()
    var proximity = 0.0
    var gust = 0.0
    for i in range(432):
        if i%3 == 0:
            origin = Vector2(rng.randf(), rng.randf())
            proximity = rng.randf()
            gust = rng.randf()
        var start = origin + Vector2(rng.randf()-.5, rng.randf()-.5)*.181
        var col = Color(proximity, gust, rng.randf(), rng.randf())
        for corner in corners:
            uv.append(corner)
            vertices.append(Vector3(start.x, start.y, 1.0 if i < 270 else 0.0))
            colors.append(col)
        for k in [0,1,2,0,2,3]:
            indices.append(i*4+k)
    var arrays = []
    arrays.resize(Mesh.ARRAY_MAX)
    arrays[Mesh.ARRAY_VERTEX] = vertices
    arrays[Mesh.ARRAY_COLOR] = colors
    arrays[Mesh.ARRAY_TEX_UV] = uv
    arrays[Mesh.ARRAY_INDEX] = indices
    field.mesh = ArrayMesh.new()
    field.mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays, [], 0)
    precipitation.shader = preload("res://fall.shader")
    field.material_override = precipitation
    field.extra_cull_margin = 80.0
    field.translation = Vector3(0, 0, -22)
    field.cast_shadow = GeometryInstance.SHADOW_CASTING_SETTING_OFF
    field.visible = false
    camera.add_child(field)

func _idle(dt):
    if Input.is_key_pressed(KEY_ESCAPE):
        quit()
        return true
    var previous_poll = input.poll_at
    var s = input.current()
    var night = s.night
    if s.kind == "sun":
        if previous_poll != input.poll_at:
            manual_sky = input.read_json(input.data_dir.plus_file("parking-weather.json")).get("mode") == "sun"
        night = sunny_night(OS.get_unix_time(), s.night)
    else:
        preview_night = -1
        day_offset = 0
        minute = -1
    var key = s.kind+str(s.particles)+str(night)
    if key != last:
        last = key
        var mode = ["off","sun","cloud","rain","snow"].find(s.kind)
        background.set_shader_param("mode", float(mode))
        background.set_shader_param("night", night)
        field.visible = s.particles and s.kind in ["rain", "snow"]
        precipitation.set_shader_param("climate", Plane(0, int(s.kind=="rain"), int(s.kind=="snow"), 0))
        precipitation.set_shader_param("night", float(s.night))
        OS.set_window_title("Offline weather • " + s.kind + " • Esc")
    if field.visible:
        phase = fposmod(phase+dt/128.0, 1.0)
        precipitation.set_shader_param("rain_phase", phase)
    return false
