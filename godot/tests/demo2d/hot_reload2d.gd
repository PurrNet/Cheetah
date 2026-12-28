## Hot reload of the 2D playground, as a save in the editor does it while the game plays (plugin.gd builds then): the
## body runs right with D for a moment, its speed measured; then the Player's script (player.gd) is rewritten to run
## three times as fast, with a field added, and the main scene edited at the same time: the Zone removed, a Zone2 added
## farther right. The game is built while it runs, and the match must swap the new build in (the runner hears
## "reloaded") and go on from the tick it was at: the body faster, the Zone gone, the Zone2 counting the body run through.
extends SceneTree

const PLAYER := "res://player.gd"
const ZONE2_X := 1000.0
var phase := 0
var base := {}       # the body's x at two ticks while D was held, before the build
var started := -1    # the tick the build started at
var reloaded := -1   # the tick the runner heard the reload at
var after := {}
var zones := 0       # the entities with a Zone component before the scene was edited


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	var tick: int = runner.packet.tick if runner and runner.packet else 0
	if Time.get_ticks_msec() > 240000:
		return _finish("FAIL: the 2D hot reload didn't finish in 240 s: phase %d, tick %d, reloaded at %d" % [phase, tick, reloaded])
	if runner and runner.error != "":
		return _finish("FAIL: " + runner.error)
	var bodies := Simulated.find_all(Player)
	if runner == null or current_scene == null or bodies.size() != 1:
		return false
	var body := bodies[0] as Node2D
	match phase:
		0:
			# D held from tick 20 to 50: the speed it runs at, from tick 30 to 45
			if tick >= 20 and not base.has("pressed"):
				base.pressed = true
				runner.simulation.input_key(KEY_D, 0, true)
			if tick >= 30 and not base.has("t0"):
				base.t0 = tick
				base.x0 = body.global_position.x
			if tick >= 45 and not base.has("t1"):
				base.t1 = tick
				base.x1 = body.global_position.x
			if tick < 50:
				return false
			runner.simulation.input_key(KEY_D, 0, false)
			runner.logged.connect(func(kind: int, _text: String) -> void:
				if kind == PurrRunner.Log.RELOADED and reloaded < 0:
					reloaded = runner.packet.tick if runner.packet else 0)
			var text := FileAccess.get_file_as_string(PLAYER)
			var faster := text.replace("var home := Vector2.ZERO", "var home := Vector2.ZERO\nvar boost := 3.0") \
				.replace("move_right\") * speed", "move_right\") * speed * boost")
			if faster == text or not faster.contains("* speed * boost"):
				return _finish("FAIL: the test couldn't rewrite player.gd: its `velocity.x = ... * speed` or `var home` line changed")
			var f := FileAccess.open(PLAYER, FileAccess.WRITE)
			f.store_string(faster)
			f.close()
			# The main scene edited in the editor while it plays: the Zone removed, a Zone2 added on the floor farther
			# right. Saved, as the editor saves it, and the same done to the running scene, as Godot's live edit does
			var main: String = ProjectSettings.get_setting("application/run/main_scene")
			var edited := (load(main) as PackedScene).instantiate(PackedScene.GEN_EDIT_STATE_INSTANCE)
			for tree: Node in [edited, current_scene]:
				var zone := tree.get_node("Zone")
				var added := zone.duplicate() as Node2D
				added.name = "Zone2"
				added.position = Vector2(ZONE2_X, 448.0)
				tree.add_child(added)
				added.owner = tree
				for child in added.get_children():
					child.owner = tree
				tree.remove_child(zone)
				zone.free()
			var packed := PackedScene.new()
			packed.pack(edited)
			packed.take_over_path(main)   # what load() gives the build, as the editor's saved scene is
			ResourceSaver.save(packed, main)
			edited.free()
			zones = _count(runner, "Zone")
			started = tick
			var build := PurrBuild.new()
			if not build.run(true):
				return _finish("FAIL: the build while the game ran failed: " + build.output)
			phase = 1
		1:
			if reloaded < 0 or tick < reloaded + 5:
				return false
			runner.simulation.input_key(KEY_D, 0, true)
			after = {"pressed": tick}
			phase = 2
		2:
			if tick >= after.pressed + 10 and not after.has("t0"):
				after.t0 = tick
				after.x0 = body.global_position.x
			if tick >= after.pressed + 25 and not after.has("t1"):
				after.t1 = tick
				after.x1 = body.global_position.x
			if not after.has("t1") or (body.global_position.x < ZONE2_X + 100.0 and tick < after.pressed + 150):
				return false
			runner.simulation.input_key(KEY_D, 0, false)
			var speed_before: float = (base.x1 - base.x0) / (base.t1 - base.t0)
			var speed_after: float = (after.x1 - after.x0) / (after.t1 - after.t0)
			if speed_before < 1.0:
				return _finish("FAIL: D held before the build didn't run the body right: %.3f a tick" % speed_before)
			if reloaded < started:
				return _finish("FAIL: the match started over at the reload (tick %d, and it was at %d)" % [reloaded, started])
			if absf(speed_after / speed_before - 3.0) > 0.2:
				return _finish("FAIL: after the reload the body runs %.3f a tick, and %.3f before: the new code (three times as fast) isn't running" % [speed_after, speed_before])
			if not str(runner.schema.type_at(runner.schema.type_named("Player"))).contains("boost"):
				return _finish("FAIL: the runner still reads the old build's schema, whose Player has no `boost`")
			if current_scene.get_node_or_null("Zone") != null or _count(runner, "Zone") != zones:
				return _finish("FAIL: the Zone removed and the Zone2 added while it played: %d entities with Zone before, %d after (one each), the Zone node %s" % [zones, _count(runner, "Zone"), "still there" if current_scene.get_node_or_null("Zone") else "gone"])
			var zone2 := current_scene.get_node("Zone2") as Zone
			if zone2.entered < 1:
				return _finish("FAIL: the Zone2 added while it played should count the body running through it (x %.0f), and heard body_entered %d times; the body is at %s" % [ZONE2_X, zone2.entered, body.global_position])
			return _finish("ok: a build while the 2D game ran swapped in at tick %d, going on from %d; the body ran %.2f a tick before and %.2f after (%.2fx), its new field in the runner's schema; the Zone removed is gone and the Zone2 added counted the body (%d in, %d out)" % [
				reloaded, started, speed_before, speed_after, speed_after / speed_before, zone2.entered, zone2.exited])
	return false


func _count(runner: PurrRunner, component: String) -> int:
	return runner.packet.entities.filter(func(e): return e.components.has(component)).size()


func _finish(result: String) -> bool:
	(print if result.begins_with("ok") else printerr).call(result)
	quit(0 if result.begins_with("ok") else 1)
	return true
