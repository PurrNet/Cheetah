## Run the same rewind through PurrRunner and through the C# Session API in their respective demos.
extends SceneTree

var helper: Node
var saved := PackedByteArray()
var saved_at := 0
var rewinding := false
var passes := 0
var joins := []   # Each join this machine heard: whether the player was in the match before
var threaded := false # A frame ran on the simulation's own thread
var players := [] # ...and who, heard by a function that takes the player alone


func _initialize() -> void:
	# Checkpoint admission reads argv again long after open returned. Exercise that read under sanitizers too.
	var runner := root.get_node("Purr") as PurrRunner
	runner.arguments = PackedStringArray(["--seed", "42"])
	Simulated.verified(Simulated.player_joined, func(_player: int, rejoined: bool) -> void: joins.append(rejoined))
	Simulated.verified(Simulated.player_joined, func(player: int) -> void: players.append(player))
	if OS.get_cmdline_user_args().has("csharp"):
		helper = Node.new()
		helper.set_script(load("res://tests/csharp/CSharpTestHelper.cs"))
		root.add_child(helper)
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func _save(runner: PurrRunner) -> PackedByteArray:
	return helper.call("SaveCheckpoint") if helper else runner.save_checkpoint()


func _restore(runner: PurrRunner, bytes: PackedByteArray) -> bool:
	return helper.call("LoadCheckpoint", bytes) if helper else runner.load_checkpoint(bytes)


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	var tick: int = runner.packet.tick if runner and runner.packet else 0
	if Time.get_ticks_msec() > 90000:
		return _fail("timeout at tick %d after %d restores" % [tick, passes])
	if runner and runner.error != "":
		return _fail(runner.error)
	threaded = threaded or runner._stepping
	if tick < 10:
		return false
	if saved.is_empty():
		if helper:
			helper.call("SetDesyncCheck", true)
		else:
			runner.set_desync_check(true)
		if runner.correction_smoothing != 1.0 or runner.simulation.has_method("correction_smoothing") == false:
			return _fail("correction smoothing isn't 1 to begin with, or the extension has none")
		if helper:
			helper.call("SetCorrectionSmoothing", 0.5)
			if helper.call("GetCorrectionSmoothing") != 0.5:
				return _fail("Session.CorrectionSmoothing isn't what it was set to")
		else:
			runner.correction_smoothing = 0.5
		if runner.correction_smoothing != 0.5:
			return _fail("the runner's correction smoothing isn't what it was set to")
		saved_at = tick
		saved = _save(runner)
		if saved.is_empty():
			return _fail("save returned no bytes")
	elif rewinding:
		if tick < saved_at + 60:
			passes += 1
			rewinding = false
			# The second restore and the ticks after it on the simulation's own thread, the third on Godot's again
			if threaded != (passes > 1):
				return _fail("frames ran on the simulation's own thread: %s, with separate_thread %s" % [threaded, runner.separate_thread])
			if helper:
				helper.call("SetSeparateThread", passes == 1)
			else:
				runner.separate_thread = passes == 1
	elif tick >= saved_at + 60:
		if passes == 3:
			if helper:
				helper.call("SetDesyncCheck", false)
			else:
				runner.set_desync_check(false)
			# New as the match began. Whoever saved a match goes on in it, so they join no restored one
			if joins != [false] or players.size() != 1:
				return _fail("joins heard with rejoined %s of players %s, for one new player who saved the match" % [str(joins), str(players)])
			print("ok: restored and advanced the match three times")
			quit(0)
			return true
		if _restore(runner, PackedByteArray()) or _restore(runner, PackedByteArray([1])):
			return _fail("accepted an empty or truncated checkpoint")
		if _save(runner).is_empty() or not _restore(runner, saved):
			return _fail("could not save again and restore the original checkpoint")
		rewinding = true
	return false


func _fail(reason: String) -> bool:
	printerr("checkpoint: " + reason)
	quit(1)
	return true
