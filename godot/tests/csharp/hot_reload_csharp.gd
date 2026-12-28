## Live hot-reload test on DemoCSharp:
## Runs arena.tscn until tick >= 30, edits Target.cs mid-play (adding a new simulated field `Boost = 5f`
## and shifting Target's sway by `+ Boost`), rebuilds via PurrBuild.run(true), waits for PurrRunner.Log.RELOADED,
## and verifies tick continuity, new `Boost` field in the runner's schema, and updated Target1 movement.
extends SceneTree

const TARGET_CS := "res://Target.cs"
var phase := 0
var before_tick := 0
var reloaded := -1
var after_tick := 0


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	var t1 := current_scene.get_node_or_null("Target1") as Node3D if current_scene else null
	var tick: int = runner.packet.tick if runner and runner.packet else 0
	if Time.get_ticks_msec() > 240000:
		return _finish("FAIL: C# hot reload timed out after 240 s (phase=%d, tick=%d, reloaded=%d)" % [phase, tick, reloaded])
	if runner == null or t1 == null or runner.error != "":
		if runner and runner.error != "":
			return _finish("FAIL: " + runner.error)
		return false

	match phase:
		0:
			if tick < 30:
				return false
			before_tick = tick
			if t1.global_position.x > -2.5:
				return _finish("FAIL: Target1 started outside expected [-7, -3] sway range (x=%.3f)" % t1.global_position.x)
			runner.logged.connect(func(kind: int, _text: String) -> void:
				if kind == PurrRunner.Log.RELOADED and reloaded < 0:
					reloaded = runner.packet.tick if runner.packet else 0)
			var src := FileAccess.get_file_as_string(TARGET_CS)
			var edited := src.replace(
				"[Export] public float Pace = 1f;",
				"[Export] public float Pace = 1f;\n    public float Boost = 5f;"
			).replace(
				"Position = Home + Vector3.Right * Mathf.Sin(Clock * Pace) * Sway;",
				"Position = Home + Vector3.Right * (Mathf.Sin(Clock * Pace) * Sway + Boost);"
			)
			if edited == src:
				return _finish("FAIL: could not patch Target.cs for hot-reload test")
			var f := FileAccess.open(TARGET_CS, FileAccess.WRITE)
			f.store_string(edited)
			f.close()
			var build := PurrBuild.new()
			if not build.run(true, false):
				var diag := PackedStringArray()
				for d in build.diagnostics:
					diag.append(PurrDock.line_of(d))
				return _finish("FAIL: C# hot-reload build failed:\n%s\n%s" % ["\n".join(diag), build.output])
			phase = 1
		1:
			if reloaded < 0 or tick < reloaded + 15:
				return false
			after_tick = tick
			if reloaded < before_tick:
				return _finish("FAIL: match restarted on reload (reloaded=%d < before=%d)" % [reloaded, before_tick])
			var ttype := runner.schema.type_named("Target")
			if ttype < 0 or not str(runner.schema.type_at(ttype)).contains("Boost"):
				return _finish("FAIL: runner schema after reload does not contain new Target.Boost field")
			if t1.global_position.x <= -2.5:
				return _finish("FAIL: Target1 did not pick up reloaded Boost=+5 behavior (x=%.3f at tick %d)" % [t1.global_position.x, after_tick])
			return _finish("ok: C# hot reload swapped at tick %d (continuing from %d), schema updated with Target.Boost, Target1 shifted to x=%.2f" % [
				reloaded, before_tick, t1.global_position.x])
	return false


func _finish(result: String) -> bool:
	(print if result.begins_with("ok") else printerr).call(result)
	quit(0 if result.begins_with("ok") else 1)
	return true
