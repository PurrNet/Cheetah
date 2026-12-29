## The second machine of scenes_host.gd: joins the host on Godot's UDP at 127.0.0.1, and once it has shown the first
## level, a fresh copy of it, then the next level, each with its two bodies, and its confirmed ticks past the change have
## had the host's hashes, leaves and joins again in level 2. In the fresh copy it leaves, plays alone and joins again: each
## of those matches is in the level already shown, so it is the same copy of it throughout, with what this machine's own
## code put in it. Reports to user://scenes_client.json for the host.
extends SceneTree

const ScenesHost := preload("res://tests/scenes/scenes_host.gd")
const RESULT := "user://scenes_client.json"
const LIMIT_MS := 80000

var joined := false
var step := 0
var born := -1
var part_shown := ""
var said := PackedStringArray()
var level_ticks: Array[int] = []   # the tick each level shown came at, by Match.time_since_level_load
var away := 0                      # in the fresh copy: 1 as it leaves, 2 as it plays alone, 3 as it joins again, then 4
var level: Node                    # ...the copy
var mine: Node                     # ...and a plain node of this machine's own in it


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	var path := ScenesHost.LEVEL_2 if step >= 2 else ScenesHost.RIG
	if Time.get_ticks_msec() > LIMIT_MS:
		return _write(["at step %d: %s" % [step, ScenesHost.seen(self, path, born)]])
	if runner == null or current_scene == null:
		return false
	if runner.error != "":
		return _write(["the client's runner failed: " + runner.error])
	if step == 4:
		# Leave leaves us in no match. The next join starts in level 2.
		if int(runner.status.get("state", 0)) != 0:
			return false
		joined = false
		step = 5
	if not joined and runner.simulation:
		runner.bind_address = "127.0.0.1"
		runner.godot_network = true
		if not runner.request(PurrRunner.Request.JOIN, "127.0.0.1:" + OS.get_cmdline_user_args()[0]):
			return _write(["the client couldn't join: the error above says why"])
		joined = true
	if away in [1, 2, 3]:
		return _away(runner)
	if int(runner.status.get("state", 0)) != 2:
		return false
	var now := ScenesHost.seen(self, path, born)
	if step < 3 and now.begins_with("ok"):
		said.append(now.substr(3))
		level_ticks.append(ScenesHost.level_tick())
		born = (Simulated.find_all(SceneArena)[0] as SceneArena).born
		step += 1
		if step == 2:
			level = current_scene
			mine = Node.new()
			level.add_child(mine)
			Session.leave()
			away = 1
			return false
		_shown()
	if step == 1 and part_shown != ScenesHost.part_seen(self):
		part_shown = ScenesHost.part_seen(self)
		var file := FileAccess.open(ScenesHost.PART, FileAccess.WRITE)
		file.store_string(part_shown)
		file.close()
	if step == 3:
		var resyncs := int(runner.status.get("resyncs", 0))
		if resyncs != 0:
			return _write(["%d confirmed ticks had other hashes than the host's" % resyncs])
		if runner.packet and runner.packet.verified_tick > born + 60:
			said.append("confirmed to tick %d with the host's hashes" % runner.packet.verified_tick)
			Session.leave()
			born = level_ticks[1]
			step = 4
	if step == 5 and now.begins_with("ok") and ScenesHost.level_tick() == level_ticks[2]:
		var roots := root.get_children().filter(func(node: Node) -> bool: return node is SceneKeeper)
		if roots.size() != 1:
			return _write(["after rejoin: %d keeper nodes under the root, including inactive copies" % roots.size()])
		return _write([], "; ".join(said) + "; rejoined: " + now)
	return false


# The host waits for this before it goes on to the next level
func _shown() -> void:
	var file := FileAccess.open(ScenesHost.SHOWN, FileAccess.WRITE)
	file.store_string(str(step))
	file.close()


func _away(runner: PurrRunner) -> bool:
	var what: String = ["", "leaving", "playing alone", "joining again"][away]
	if current_scene != level or not is_instance_valid(mine) or mine.get_parent() != level:
		return _write(["%s showed another copy of the level than the one that was there" % what])
	var state := int(runner.status.get("state", 0))
	var server: bool = runner.status.get("server", false)
	if away == 1:
		if state == 0:
			Session.start()
			away = 2
		return false
	var arenas := Simulated.find_all(SceneArena)
	if state != 2 or server != (away == 2) or arenas.size() != 1 or Simulated.find_all(SceneBody).size() != (1 if away == 2 else 2):
		return false
	var arena: SceneArena = arenas[0]
	if arena.keeper_tick < arena.born + 5:
		return false
	if not arena.is_visible_in_tree() or arena.get_parent() != level or arena.keeper_count != 1 or Simulated.find_all(SceneKeeper).size() != 1:
		return _write(["%s didn't show the match in the level's own nodes" % what])
	if away == 3:
		if arena.born != born:
			return _write(["joining again shows the arena born at tick %d, and the host's was at %d" % [arena.born, born]])
		var pack := ScenesHost.pack_seen(self)
		if pack != "":
			return _write(["joined again in the fresh copy: " + pack])
		away = 4
		said.append("the same copy of the level alone and joined again")
		_shown()
	else:
		if not runner.request(PurrRunner.Request.JOIN, "127.0.0.1:" + OS.get_cmdline_user_args()[0]):
			return _write(["the client couldn't join again: the error above says why"])
		away = 3
	return false


func _write(failures: Array, seen := "") -> bool:
	var f := FileAccess.open(RESULT, FileAccess.WRITE)
	f.store_string(JSON.stringify({"done": true, "failures": failures, "seen": seen, "level_ticks": level_ticks}))
	f.close()
	quit(0 if failures.is_empty() else 1)
	return true
