## Finishes the built demo's match by the probe's command (probe/probe.gd) and reads what it came to, as a winner screen
## does: Match.finish() ends it for this machine, and the script's statics have the finishing tick's own changes after it.
extends SceneTree

var probe: Script
var sent := false
var reasons := []
var after := 0


func _initialize() -> void:
	Session.disconnected.connect(func(reason: Session.Reason, _message: String) -> void: reasons.append(reason))
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if current_scene == null or runner == null:
		return false
	if probe == null:
		probe = load("res://tests/probe/probe.gd")
	if Time.get_ticks_msec() > 30000 or runner.error != "":
		return _end("the match should have ended: sent %s, heard %s, runner '%s'" % [sent, reasons, runner.error])
	if not sent:
		if runner.packet == null or runner.packet.tick < 10:
			return false
		if probe.victor != 0 or not probe.points.is_empty() or probe.words != "":
			return _end("the result should start as it's declared, and is %s" % [_result()])
		sent = Simulated.send_command(current_scene.get_node("Probe").finish_match, [41])
		return false
	if reasons.is_empty():
		return false
	after += 1
	if after < 5:
		return false
	if reasons != [Session.Reason.ENDED]:
		return _end("a finished match should be heard once, as ended, and was heard as %s" % [reasons])
	if _result() != [1, {1: 41}, "won with 41"]:
		return _end("once the match is over its result should be [1, {1: 41}, won with 41], and is %s" % [_result()])
	return _end("")


func _result() -> Array:
	return [probe.victor, probe.points, probe.words]


func _end(problem: String) -> bool:
	print("ok: a script reads the match's result once it's over" if problem == "" else "FAILED: " + problem)
	quit(0 if problem == "" else 1)
	return true
