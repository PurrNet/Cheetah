## The debugger's Cheetah tab, from the game's side (purr_profile.gd): nothing is timed until the profiler is turned on,
## as Record does; then each tick's systems are, the Player's _step among them, by its name and at its line of player.gd;
## turned off, nothing more.
extends SceneTree

var phase := 0
var at := 0          # the tick a phase began at
var off_seconds := 0.0   # the seconds measured when it was turned off


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	var tick: int = runner.packet.tick if runner and runner.packet else 0
	if Time.get_ticks_msec() > 90000:
		return _finish("FAIL: the profiler test didn't finish in 90 s: phase %d, tick %d" % [phase, tick])
	if runner and runner.error != "":
		return _finish("FAIL: " + runner.error)
	if runner == null or tick < 10:
		return false
	var all := PurrProfile.read(runner.simulation.profile_window(0.0))   # since it was turned on
	match phase:
		0:
			if not all.is_empty():
				return _finish("FAIL: %d ticks were timed before the profiler was turned on" % all.ticks)
			var profiler := PurrProfile.Profiler.new(runner)
			profiler._toggle(true, [])   # as the debugger does when Record is on
			phase = 1
			at = tick
		1:
			if tick < at + 90 or all.is_empty():
				return false
			var read := PurrProfile.read(runner.simulation.profile_window(1.0))
			var ticks := int(read.get("ticks", 0))
			if ticks < 50 or ticks > 70 or absf(float(read.seconds) - 1.0) > 0.2:
				return _finish("FAIL: %d ticks timed in the last %.2f s, on" % [ticks, read.get("seconds", 0.0)])
			if not String(read.summary).contains(" ticks a second, "):
				return _finish("FAIL: the summary says: %s" % read.summary)
			var row := {}
			for r in read.systems:
				if r.name == "Player._step":
					row = r
			if row.is_empty():
				return _finish("FAIL: no Player._step among the timed systems: %s" % [read.systems.map(func(r): return r.name)])
			if row.words[4] != "1.00" or float(row.ms) <= 0.0:
				return _finish("FAIL: Player._step ran %s times a tick, %.4f ms" % [row.words[4], row.ms])
			# Every system is there, one that ran in no tick of the second too, and a view's time is a frame's
			if read.systems.size() < PurrSchedule.of().systems.size():
				return _finish("FAIL: %d systems timed of the schedule's %d" % [read.systems.size(), PurrSchedule.of().systems.size()])
			var gd := FileAccess.get_file_as_string("res://player.gd").split("\n")
			var tick_line := 0
			for i in gd.size():
				if gd[i].strip_edges().begins_with("func _step("):
					tick_line = i + 1
			var path := PurrLineMap.res_path(row.file)
			if path != "res://player.gd" or int(row.line) != tick_line:
				return _finish("FAIL: Player._step should be at res://player.gd:%d, and is at %s:%d" % [tick_line, path, row.line])
			print("--- profiler: %s; Player._step %s ms a tick, at %s:%d" % [read.summary, row.words[0], path, row.line])
			# Debugger > Monitors: the last quarter second while it records, and the match's own counts
			if int(read.ticks_again) > ticks:
				return _finish("FAIL: the profile says %s ticks ran again of %d" % [read.ticks_again, ticks])
			if int(read.rollbacks) > int(read.ticks_again) or float(read.rollback_ms) < float(read.again_ms) or not read.cost.begins_with("Rollbacks: "):
				return _finish("FAIL: the profile says %s rollbacks took %s ms, for %s ticks run again: %s" % [read.rollbacks, read.rollback_ms, read.ticks_again, read.cost])
			for id in [PurrProfile.TICK_MONITOR, PurrProfile.SYSTEMS_MONITOR, PurrProfile.AGAIN_MONITOR,
					"Purr/Ticks ahead", "Purr/Ping (ms)"]:
				if not Performance.has_custom_monitor(id):
					return _finish("FAIL: no %s monitor" % id)
			var tick_ms := float(Performance.get_custom_monitor(PurrProfile.TICK_MONITOR))
			var systems_ms := float(Performance.get_custom_monitor(PurrProfile.SYSTEMS_MONITOR))
			if tick_ms <= 0.0 or systems_ms <= 0.0 or systems_ms > tick_ms:
				return _finish("FAIL: while recording, the monitors say %.4f ms a tick and %.4f in systems" % [tick_ms, systems_ms])
			print("--- monitors: %.4f ms a tick, %.4f in systems" % [tick_ms, systems_ms])
			runner.simulation.profile(false)
			off_seconds = all.seconds
			phase = 2
			at = tick
		2:
			if tick < at + 30:
				return false
			if all.seconds > off_seconds + 0.3 or int(all.state) != 2:
				return _finish("FAIL: %.2f s timed after it was turned off (%.2f when it was)" % [all.seconds, off_seconds])
			if float(Performance.get_custom_monitor(PurrProfile.TICK_MONITOR)) != 0.0:
				return _finish("FAIL: the tick monitor says %s with nothing timed" % Performance.get_custom_monitor(PurrProfile.TICK_MONITOR))
			return _finish("")
	return false


func _finish(failure: String) -> bool:
	if failure != "":
		printerr(failure)
	quit(1 if failure != "" else 0)
	return true
