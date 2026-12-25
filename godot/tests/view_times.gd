## Time the demo's normal runner first. In a separate pass call the local match and
## host synchronization directly so instrumentation stays outside the shipped runner.
extends RefCounted


static func measure(runner: PurrRunner, frames: int) -> Dictionary:
	if frames < 1:
		return {}
	runner.set_process(false)
	var first := runner.packet.tick
	var total := PackedInt64Array()
	for i in frames:
		var began := Time.get_ticks_usec()
		runner._process(1.0 / 60.0)
		total.append(Time.get_ticks_usec() - began)
		if runner.error != "":
			return {}
	if runner.packet.tick <= first:
		return {}
	var tick := runner.packet.tick
	var game := PackedInt64Array()
	var read := PackedInt64Array()
	var show := PackedInt64Array()
	var presentation := PackedInt64Array()
	var size := runner.get_viewport().get_visible_rect().size
	var applied := 0
	for i in frames:
		var began := Time.get_ticks_usec()
		runner.simulation.frame(1.0 / 60.0, size.x, size.y)
		var framed := Time.get_ticks_usec()
		runner._status_dirty = true
		var step: Array = runner.simulation.view_step()
		var decoded := Time.get_ticks_usec()
		if step.is_empty() or not bool(step[0]) or bool(step[7]):
			return {}
		if step[19] != null:
			runner._drain_log_records(step[19])
		runner.packet._set_header(runner.simulation, runner.schema, int(step[2]), int(step[3]), float(step[4]), bool(step[5]))
		if bool(step[1]):
			runner._apply_step(step)
			applied += 1
		var shown := Time.get_ticks_usec()
		game.append(framed - began)
		read.append(decoded - framed)
		show.append(shown - decoded)
		presentation.append(shown - framed)
	if applied == 0 or runner.packet.tick <= tick or runner.error != "":
		return {}
	total.sort()
	var result := {"leastUs": total[0], "quarterUs": total[frames / 4], "medianUs": total[frames / 2], "applied": applied, "frames": frames}
	_report(result, "runner", total)
	_report(result, "game", game)
	_report(result, "read", read)
	_report(result, "show", show)
	_report(result, "presentation", presentation)
	return result


static func _report(result: Dictionary, label: String, values: PackedInt64Array) -> void:
	values.sort()
	for p in [50, 95, 99]:
		result[label + "P%dUs" % p] = values[ceili(values.size() * p / 100.0) - 1]
