## The second machine of slow_host.gd: joins it on Godot's UDP at 127.0.0.1 with ticks that take most of their time, taps
## T now and then, and writes when each tap's frame began and was over to user://slow_client.json.
extends SceneTree

const SlowHost := preload("res://tests/slow/slow_host.gd")
const RESULT := SlowHost.RESULT
const LIMIT_MS := 50000
const TAPS := 16

var joined := false
var met := 0
var taps := []   # [from, to] of each one's frame
var look := Look.new()


# After the runner's own frame, and every other node's
class Last extends Node:
	var taps: Array

	func _init() -> void:
		process_priority = 0x7FFFFFFF

	func _process(_delta: float) -> void:
		if not taps.is_empty() and taps[-1].size() == 1:
			taps[-1].append(SlowHost.now_ms())


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	var last := Last.new()
	last.taps = taps
	root.add_child.call_deferred(last)


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if runner == null or current_scene == null:
		return false
	if runner.error != "":
		return _write("its runner failed: " + runner.error)
	if Time.get_ticks_msec() > LIMIT_MS:
		return _write("%d of %d taps in %d ms" % [taps.size(), TAPS, LIMIT_MS])
	if not joined and runner.simulation:
		runner.bind_address = "127.0.0.1"
		runner.godot_network = true
		if not runner.request(PurrRunner.Request.JOIN, "127.0.0.1:" + OS.get_cmdline_user_args()[0]):
			return _write("couldn't join: the error above says why")
		joined = true
	var now := Time.get_ticks_msec()
	if met == 0 and not runner.status.get("server", true) and Simulated.find_all(Aimer).size() == 2:
		met = now
	if met == 0:
		return false
	if now < met + 1500 + taps.size() * 400 + (1000 if taps.size() == TAPS else 0):   # (The last has to get there)
		runner.set_input(look)
		return false
	if taps.size() == TAPS:
		return _write("")
	look.yaw = SlowHost.mark(taps.size()).decode_float(0)
	runner.set_input(look)
	taps.append([SlowHost.now_ms()])
	for pressed: bool in [true, false]:
		Input.parse_input_event(SlowHost.AimHost._key(KEY_T, pressed))
	Input.flush_buffered_events()
	return false


func _write(failure: String) -> bool:
	var f := FileAccess.open(RESULT, FileAccess.WRITE)
	f.store_string(JSON.stringify({"failure": failure, "taps": taps}))
	f.close()
	quit(0 if failure == "" else 1)
	return true
