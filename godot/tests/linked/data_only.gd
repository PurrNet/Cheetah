## Live Godot C# + GDScript data-only presentation regression test and repeatable small benchmark.
## Exercises the native GDExtension (purr_godot.c), PurrRunner (purr_runner.gd), GDScript Purr.find_all,
## and C# Match.FindAll<Shot>() in a mixed scene with moving data-only entities carrying Transform.
## Optional CLI args after `--`: [shot_count] [frames] (defaults: 2000 120).
extends SceneTree

var shot_count := 2000
var bench_frames := 120
var aiming: Node
var phase := 0
var base_slots := 0
var base_entities := 0
var base_views := 0
var base_mades := 0
var trim_count := 0
var remaining_shots := 0
var checkpoint_bytes := PackedByteArray()
var phase_started_ms := 0
var failures := PackedStringArray()


func _initialize() -> void:
	var args := OS.get_cmdline_user_args()
	if args.size() >= 1:
		shot_count = maxi(100, int(args[0]))
	if args.size() >= 2:
		bench_frames = maxi(30, int(args[1]))
	trim_count = shot_count >> 1
	remaining_shots = shot_count - trim_count + 2
	aiming = load("res://tests/linked/Aiming.cs").new()
	phase_started_ms = Time.get_ticks_msec()
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if not current_scene or not runner or not runner.packet:
		return false
	if runner.error != "":
		return _done("PurrRunner failed: " + runner.error)
	if Time.get_ticks_msec() - phase_started_ms > 45000:
		return _done("timed out in phase %d (tick %d)" % [phase, runner.packet.tick])

	var maker := current_scene.get_node_or_null("Maker")
	if maker == null:
		return false
	var shots := runner.find_all("Shot")
	var positions := PackedVector3Array()

	match phase:
		0:
			# Wait past tick 55 so kit.tscn has finished its tick-40 despawn and the mixed scene is steady.
			if runner.packet.tick < 55:
				return false
			base_slots = runner._slot_node.size()
			base_entities = runner._by_entity.size()
			base_views = runner._view_slots.size()
			base_mades = _count_with("Seen")
			_check(runner._csharp_batch and runner._non_cs_slot.is_empty(), "expected batched C# field updates")
			_check(base_views < runner._cs_slots.size(), "nodes without callbacks should skip view dispatch")
			_check(base_slots > 0 and base_slots < 64, "expected small mixed scene slot table, got %d" % base_slots)
			_check(base_views > 0 and base_views <= base_slots, "expected C# view slots tracked, got %d" % base_views)
			aiming.call("SpawnShots", maker, shot_count)
			phase = 1
			phase_started_ms = Time.get_ticks_msec()

		1:
			# Wait for all data-only moving Shots to arrive.
			if shots.copy_to(positions, "Position") != shot_count + 2:
				return false
			_check(runner._slot_node.size() == base_slots,
				"spawning %d data-only shots grew _slot_node from %d to %d" % [shot_count, base_slots, runner._slot_node.size()])
			_check(runner._by_entity.size() == base_entities,
				"spawning %d data-only shots grew _by_entity from %d to %d" % [shot_count, base_entities, runner._by_entity.size()])
			_check(runner._view_slots.size() == base_views,
				"spawning %d data-only shots grew _view_slots from %d to %d" % [shot_count, base_views, runner._view_slots.size()])
			shots.read(func(bytes: PackedByteArray, stride: int) -> void:
				_check(stride == 16 and bytes.size() == (shot_count + 2) * 16,
					"Purr.find_all('Shot').read() expected %d bytes (stride 16), got %d (stride %d)" % [(shot_count + 2) * 16, bytes.size(), stride])
			)
			var guard := current_scene.get_node("Guard")
			var stun := guard.get_node("Stun")
			var ticks := int(stun.get("Ticks"))
			_measure_steady(runner)
			aiming.call("MeasureReads")
			_check(int(stun.get("Ticks")) > ticks and guard.get("Shown") == stun.get("Ticks"),
				"static views must see current component fields while shots move")
			var moved_cs := int(aiming.call("CountMovingShots", 1.0))
			_check(moved_cs == shot_count, "C# Match.FindAll<Shot>() expected %d moving shots, got %d" % [shot_count, moved_cs])
			aiming.call("TrimShots", maker, 100 + trim_count)
			phase = 2
			phase_started_ms = Time.get_ticks_msec()

		2:
			# Wait for the first half of data-only shots to be destroyed (shifting rows).
			if shots.copy_to(positions, "Position") != remaining_shots:
				return false
			_check(runner._slot_node.size() == base_slots,
				"trimming %d data-only shots changed _slot_node from %d to %d" % [trim_count, base_slots, runner._slot_node.size()])
			_check(runner._by_entity.size() == base_entities,
				"trimming %d data-only shots changed _by_entity from %d to %d" % [trim_count, base_entities, runner._by_entity.size()])
			var guard_stun := current_scene.get_node_or_null("Guard/Stun")
			_check(guard_stun != null and bool(guard_stun.get("SameEntity")), "Guard/Stun must remain bound after data-only trim")
			aiming.call("SpawnExtraMade", maker)
			phase = 3
			phase_started_ms = Time.get_ticks_msec()

		3:
			# Dynamic PackedScene spawn while 1,000+ moving data-only shots are live.
			if _count_with("Seen") != base_mades + 1:
				return false
			_check(runner._slot_node.size() <= base_slots + 2,
				"dynamic Made spawn allocated too many slots: %d (base %d)" % [runner._slot_node.size(), base_slots])
			checkpoint_bytes = runner.save_checkpoint()
			_check(not checkpoint_bytes.is_empty(), "save_checkpoint must return non-empty bytes")
			aiming.call("SpawnShots", maker, 200)
			phase = 4
			phase_started_ms = Time.get_ticks_msec()

		4:
			# Wait for post-checkpoint shots, then restore the checkpoint and verify rollback.
			if shots.copy_to(positions, "Position") != remaining_shots + 200:
				return false
			_check(runner.load_checkpoint(checkpoint_bytes), "load_checkpoint must succeed")
			phase = 5
			phase_started_ms = Time.get_ticks_msec()

		5:
			if shots.copy_to(positions, "Position") != remaining_shots:
				return false
			_check(runner._slot_node.size() <= base_slots + 8,
				"checkpoint restore with %d data-only shots grew _slot_node to %d (base %d)" % [remaining_shots, runner._slot_node.size(), base_slots])
			var moved_after := int(aiming.call("CountMovingShots", 1.0))
			_check(moved_after == shot_count - trim_count,
				"post-checkpoint Match.FindAll<Shot>() expected %d moving shots, got %d" % [shot_count - trim_count, moved_after])
			for count in [1, 17, 257]:
				var allocated := int(aiming.call("PackedWriteBytes", count))
				_check(allocated == 0, "%d packed writes failed or allocated %d bytes" % [count, allocated])
			return _done()

	return false


func _measure_steady(runner: PurrRunner) -> void:
	runner.set_process(false)
	var size := runner.get_viewport().get_visible_rect().size
	var game := PackedInt64Array()
	var read := PackedInt64Array()
	var show := PackedInt64Array()
	var presentation := PackedInt64Array()
	var max_tr_batch := 0
	var steady_spawns := 0
	var steady_gone := 0
	var steady_parents := 0
	var packed_frames := 0
	var first_tick := runner.packet.tick
	for i in bench_frames:
		var t0 := Time.get_ticks_usec()
		runner.simulation.frame(1.0 / 60.0, size.x, size.y)
		var t1 := Time.get_ticks_usec()
		runner._status_dirty = true
		var step: Array = runner.simulation.view_step()
		var t2 := Time.get_ticks_usec()
		if step.is_empty() or not bool(step[0]):
			_check(false, "view_step failed during steady measurement: " + runner.simulation.last_error())
			break
		if step[19] != null:
			runner._drain_log_records(step[19])
		runner.packet._set_header(runner.simulation, runner.schema, int(step[2]), int(step[3]), float(step[4]), bool(step[5]))
		if bool(step[1]):
			if step[8] != null:
				steady_gone += (step[8] as PackedInt32Array).size()
			if step[9] != null:
				steady_spawns += (step[9] as PackedInt64Array).size() >> 3
			if step[14] != null:
				max_tr_batch = maxi(max_tr_batch, (step[14] as PackedInt32Array).size())
			if step[22] != null:
				steady_parents += (step[22] as PackedInt32Array).size() >> 1
			runner._apply_step(step)
		var t3 := Time.get_ticks_usec()
		if step[17] != null and step[17][0] is PackedInt32Array:
			packed_frames += 1
		game.append(t1 - t0)
		read.append(t2 - t1)
		show.append(t3 - t2)
		presentation.append(t3 - t1)
	runner.set_process(true)
	_check(packed_frames > 0, "expected packed C# field updates on steady frames")
	_check(runner.packet.tick > first_tick, "steady benchmark made no tick progress")
	_check(steady_gone == 0 and steady_spawns == 0 and steady_parents == 0,
		"steady frames with %d moving data-only shots emitted gone=%d spawned=%d parents=%d" % [shot_count, steady_gone, steady_spawns, steady_parents])
	_check(max_tr_batch <= base_slots,
		"moving data-only Transforms leaked into tr_slots: max batch %d (shown slots %d)" % [max_tr_batch, base_slots])
	game.sort()
	read.sort()
	show.sort()
	presentation.sort()
	var p50 := ceili(bench_frames * 0.50) - 1
	var p95 := ceili(bench_frames * 0.95) - 1
	print("[measured] godot mixed %d data-only shots: presentation P50=%d us P95=%d us, read P50=%d us, show P50=%d us, game P50=%d us (%d frames, slots=%d)" % [
		shot_count, presentation[p50], presentation[p95], read[p50], show[p50], game[p50], bench_frames, runner._slot_node.size()])


func _count_with(field: String) -> int:
	return root.find_children("*", "", true, false).filter(func(n: Node) -> bool: return n.get(field) != null).size()


func _check(cond: bool, msg: String) -> void:
	if not cond:
		failures.append(msg)


func _done(fatal := "") -> bool:
	if fatal != "":
		failures.append(fatal)
	if aiming != null:
		aiming.free()
		aiming = null
	if failures.is_empty():
		print("passed: live mixed scene with %d moving data-only shots, trim, dynamic spawn, and checkpoint restore" % shot_count)
		quit(0)
	else:
		for f in failures:
			printerr("FAIL: " + f)
		quit(1)
	return true
