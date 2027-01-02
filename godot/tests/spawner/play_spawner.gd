## Plays the player spawners' rig (rig.tscn, the main scene of purr_godot_spawner's copy of the demo, its players' scripts
## GDScript's or C#'s) on two machines, on Godot's own UDP and this machine alone (127.0.0.1): this process opens the match and
## starts a second Godot with this script (`-- join`), which plays, leaves, and is started again. Each player gets a
## walker at the next of its spawner's two points and a cart where the other spawner is; the walker goes as its player
## leaves, and the cart, whose spawner keeps it, stays.
extends SceneTree

var PORT := 45963 if ClassDB.class_exists("CSharpScript") else 45961   # both languages' tests at once
const SAID := "user://spawner_client.json"
const LIMIT_MS := 100000

var client := false
var opened := false
var joins := 0        # how many times the second machine was started
var pid := 0
var asked := false
var settled := 0      # ticks since what's waited for was there
var failures := PackedStringArray()


func _initialize() -> void:
	client = "join" in OS.get_cmdline_user_args()
	if not client:
		_forget()
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if runner == null or current_scene == null:
		return false
	if runner.error != "":
		return _end("its match stopped: " + runner.error)
	if Time.get_ticks_msec() > LIMIT_MS:
		return _end("nothing more happened in %d s: %d walkers, %d carts, joined %d times, status %s" % [
			LIMIT_MS / 1000, _made("walker").size(), _made("cart").size(), joins, runner.status])
	if runner.simulation == null or runner.packet == null or runner.packet.tick < 10:
		return false
	return _join(runner) if client else _host(runner)


# The first machine: alone, then with the second in, gone and in again
func _host(runner: PurrRunner) -> bool:
	if not opened:
		_look("alone", 1, 1, ["A"])
		runner.bind_address = "127.0.0.1"
		runner.godot_network = true
		if not runner.request(PurrRunner.Request.OPEN, "", PORT):
			return _end("couldn't open its match")
		opened = true
		return false
	if joins == 0 and runner.status.get("open", false):
		_start()
	if pid > 0 and FileAccess.file_exists(SAID) and FileAccess.get_file_as_string(SAID).ends_with("}"):   # (else it is being written)
		var said = JSON.parse_string(FileAccess.get_file_as_string(SAID))
		if typeof(said) != TYPE_DICTIONARY:
			return false   # still being written
		for f: String in said.failures:
			failures.append("the second machine, joined %d times: %s" % [joins, f])
		_look("with the second machine joined %d times" % joins, 2, joins + 1, ["A", "B"] if joins == 1 else ["A", "A"])
		OS.kill(pid)
		_forget()
		pid = -1
		return false
	if pid == -1 and _made("walker").size() == 1:   # (Godot's ENet gives a silent peer up after 5 to 30 s)
		_look("once the second machine left, joined %d times" % joins, 1, joins + 1, ["A"])
		if joins == 2:
			return _end("")
		_start()
	return false


func _start() -> void:
	joins += 1
	pid = OS.create_process(OS.get_executable_path(), ["--headless", "--path", ProjectSettings.globalize_path("res://"),
		"--script", "res://tests/spawner/play_spawner.gd", "--", "join", str(joins)])


# The second machine: once it's in, what it has, said to the first
func _join(runner: PurrRunner) -> bool:
	if not asked:
		runner.bind_address = "127.0.0.1"
		runner.godot_network = true
		if not Session.join("127.0.0.1:%d" % PORT):
			return _end("couldn't ask to join")
		asked = true
	if runner.status.get("server", false) or _made("walker").size() != 2 or runner.status.get("verified_tick", 0) < 30:
		return false
	settled += 1
	if settled < 30:
		return false
	joins = int(OS.get_cmdline_user_args()[1])
	_look("here", 2, joins + 1, ["A", "B"] if joins == 1 else ["A", "A"])
	if int(runner.status.get("resyncs", 0)) != 0:
		failures.append("%d resyncs: its world went wrong" % runner.status.resyncs)
	var f := FileAccess.open(SAID, FileAccess.WRITE)
	f.store_string(JSON.stringify({"failures": failures}))
	f.close()
	settled = -1000000   # said: it plays on until the first machine stops it
	return false


# So many walkers and carts, the walkers at these points in the order they were made, one of each this machine's own
func _look(when: String, walkers: int, carts: int, points: Array) -> void:
	var those := _made("walker")
	if those.size() != walkers or _made("cart").size() != carts:
		failures.append("%s: %d walkers and %d carts, and there should be %d and %d" % [when, those.size(), _made("cart").size(), walkers, carts])
		return
	for kind in ["walker", "cart"]:
		var own := _made(kind).filter(func(n: Node) -> bool: return n.call("Mine") if n.has_method("Mine") else n.get("is_owner")).size()
		if own != 1:
			failures.append("%s: this machine owns %d of the %ss, and one is its own" % [when, own, kind])
	var left := points.duplicate()
	for n: Node3D in those:
		var at := ""
		for point: String in left:
			var spot := (current_scene.get_node("Walkers/A" if point == "A" else "B") as Node3D).global_transform
			if n.global_position.distance_to(spot.origin) < 0.01 and n.global_basis.is_equal_approx(spot.basis):
				at = point
		if at == "":
			failures.append("%s: a walker is at %s turned %s, at none of the points %s" % [when, n.global_position, n.global_rotation, left])
		left.erase(at)
		var steps: int = n.get("steps" if "steps" in n else "Steps")
		if steps <= 0 or steps % 3 != 0:
			failures.append("%s: a walker counted %d by threes, as its scene says" % [when, steps])
	# Carts stand where their spawner does, and push each other from there
	for n: Node3D in _made("cart"):
		if n.global_position.distance_to((current_scene.get_node("Carts") as Node3D).global_position) > 6.0:
			failures.append("%s: a cart is at %s, far from its spawner" % [when, n.global_position])


func _made(kind: String) -> Array:
	return current_scene.get_children().filter(func(n: Node) -> bool:
		return n.scene_file_path == "res://tests/spawner/%s.tscn" % kind and not n.is_queued_for_deletion())


func _forget() -> void:
	DirAccess.remove_absolute(ProjectSettings.globalize_path(SAID))


func _end(why: String) -> bool:
	if why != "":
		failures.append(why)
	if pid > 0:
		OS.kill(pid)
	for f in failures:
		printerr("FAIL " + f)
	if failures.is_empty():
		print("ok: a walker and a cart for each player, on two machines, the second one twice")
	quit(0 if failures.is_empty() else 1)
	return true
