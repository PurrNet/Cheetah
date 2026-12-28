## Hot reload, as a save in the editor does it while the game plays (plugin.gd builds then): the arena runs, the test's
## Mover (tests/probe/mover.gd) is rewritten to slide ten times as fast, the game is built, and the running match must
## swap the new build in (the runner hears "reloaded") and go on from the tick it was at, the Mover faster. The main
## scene is edited at the same time, a Mover added and the Strider removed: the one added slides, the one removed goes.
extends SceneTree

const MOVER := "res://tests/probe/mover.gd"
const STEER := "res://tests/probe/steer.gd"
var phase := 0
var given := false
var steer: Steer     # set each frame from tick 10 to 20 with one more nudge, and never again
var nudges := 0
var before := {}     # {tick, x} when the build started, and the speed until then
var reloaded := -1   # the tick the runner heard the reload at
var after := {}
var striders := 0    # the entities with a Strider component before the Strider node was removed


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	var mover := current_scene.get_node_or_null("Mover") as Node3D if current_scene else null
	var tick: int = runner.packet.tick if runner and runner.packet else 0
	if Time.get_ticks_msec() > 240000:
		return _finish("FAIL: hot reload didn't finish in 240 s: phase %d, tick %d, reloaded at %d" % [phase, tick, reloaded])
	if runner == null or mover == null or runner.error != "":
		if runner and runner.error != "":
			return _finish("FAIL: " + runner.error)
		return false
	match phase:
		0:
			if Engine.get_process_frames() < 3 or not given:
				# Set once, and every tick's from then on, in the next build too, which lays the input out anew
				steer = Steer.new()
				steer.turn = 2.5
				var sway := Sway.new()
				sway.by = 1.5
				given = runner.set_input(steer) and runner.set_input(sway)
			if tick >= 10 and tick < 20:
				steer.nudge += 1
				steer.nudge += 1
				nudges += 2
				if not runner.set_input(steer) or steer.nudge != 0:
					return _finish("FAIL: Purr.set_input should take what adds up of the input, which still has a nudge of %d" % steer.nudge)
			if tick < 30:
				return false
			if nudges == 0 or mover.nudged != nudges:
				return _finish("FAIL: %d nudges were set, two a frame, and the Mover has %d: each should be in one tick" % [nudges, mover.nudged])
			if mover.turned != 2.5:
				return _finish("FAIL: Purr.set_input's turn of 2.5 should be the Mover's, which has %s" % mover.turned)
			if mover.swayed != 1.5:
				return _finish("FAIL: the other input's 1.5 should be the Mover's too, which has %s" % mover.swayed)
			before = {"tick": tick, "x": mover.global_position.x, "speed": mover.global_position.x / tick}
			runner.logged.connect(func(kind: int, _text: String) -> void:
				if kind == PurrRunner.Log.RELOADED and reloaded < 0:
					reloaded = runner.packet.tick if runner.packet else 0)
			var text := FileAccess.get_file_as_string(MOVER)
			var f := FileAccess.open(MOVER, FileAccess.WRITE)
			# A field added: the Mover's component is laid out anew, which the runner reads from the new build's schema
			f.store_string(text.replace("var turned", "var boost := 10.0\nvar turned").replace("position.x += delta", "position.x += delta * boost"))
			f.close()
			var input := FileAccess.get_file_as_string(STEER)
			f = FileAccess.open(STEER, FileAccess.WRITE)
			f.store_string(input.replace("var turn", "var held := 7\nvar turn"))
			f.close()
			# The main scene edited in the editor while it plays: a Mover added, the Strider removed. Saved, as the
			# editor saves it, and the same done to the running scene, as Godot's live edit does
			var main: String = ProjectSettings.get_setting("application/run/main_scene")
			var edited := (load(main) as PackedScene).instantiate(PackedScene.GEN_EDIT_STATE_INSTANCE)
			for tree: Node in [edited, current_scene]:
				var added := Node3D.new()
				added.name = "Mover3"
				added.position = Vector3(0.0, 26.0, 30.0)
				added.set_script(load(MOVER))
				tree.add_child(added)
				added.owner = tree
				var strider := tree.get_node("Strider")
				tree.remove_child(strider)
				strider.free()
			var packed := PackedScene.new()
			packed.pack(edited)
			packed.take_over_path(main)   # what load() gives the build, as the editor's saved scene is
			ResourceSaver.save(packed, main)
			edited.free()
			striders = _count(runner, "Strider")
			var build := PurrBuild.new()
			if not build.run(true):
				return _finish("FAIL: the build while the game ran failed: %s\n%s" % [build.diagnostics, build.output])
			phase = 1
		1:
			if reloaded < 0 or tick < reloaded + 5:
				return false
			after = {"tick": tick, "x": mover.global_position.x, "added": (current_scene.get_node("Mover3") as Node3D).global_position.x}
			phase = 2
		2:
			if tick < after.tick + 30:
				return false
			var speed: float = (mover.global_position.x - after.x) / (tick - after.tick)
			if mover.turned != 2.5:
				return _finish("FAIL: the input set before the reload should be the new build's too: turn 2.5, and the Mover has %s" % mover.turned)
			if mover.nudged != nudges:
				return _finish("FAIL: the %d nudges set before the reload shouldn't be the new build's again, and the Mover has %d" % [nudges, mover.nudged])
			if mover.swayed != 1.5:
				return _finish("FAIL: and so should the other one: 1.5, and the Mover has %s" % mover.swayed)
			if reloaded < before.tick:
				return _finish("FAIL: the match started over at the reload (tick %d, and it was at %d)" % [reloaded, before.tick])
			if speed < before.speed * 5.0:
				return _finish("FAIL: after the reload the Mover slides %.4f a tick, and %.4f before: the new code isn't running" % [speed, before.speed])
			if not str(runner.schema.type_at(runner.schema.type_named("Mover"))).contains("boost"):
				return _finish("FAIL: the runner still reads the old build's schema, whose Mover has no `boost`: what it shows of a type laid out anew is misread")
			var added := (current_scene.get_node("Mover3") as Node3D).global_position.x
			if added - after.added < 1.0:
				return _finish("FAIL: the Mover3 added to the scene while it played should slide with the new build, and went from x %.3f to %.3f" % [after.added, added])
			if _count(runner, "Strider") != striders - 1:
				return _finish("FAIL: the Strider removed from the scene while it played should be gone from the match: %d entities with Strider before, %d after (the Sprinter is one)" % [striders, _count(runner, "Strider")])
			return _finish("ok: a build while the game ran swapped in at tick %d, going on from %d, the Mover %.1fx as fast, its new field in the runner's schema; the Mover3 added slid and the Strider removed is gone" % [reloaded, before.tick, speed / before.speed])
	return false


func _count(runner: PurrRunner, component: String) -> int:
	return runner.packet.entities.filter(func(e): return e.components.has(component)).size()


func _finish(result: String) -> bool:
	(print if result.begins_with("ok") else printerr).call(result)
	quit(0 if result.begins_with("ok") else 1)
	return true
