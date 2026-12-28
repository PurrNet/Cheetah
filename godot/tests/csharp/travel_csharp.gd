## Live time-travel & inspect test on DemoCSharp exercising the C# PurrNet.Cheetah.Session API
## (SetTimeTravel, Pause, Step, ShowTick, ContinueFromHere, Resume, Recording, Replay, EndReplay,
## InspectPacket, Travel) via CSharpTestHelper against the live PurrRunner + C embed.
extends SceneTree

var phase := 0
var start_tick := 0
var paused_tick := 0
var scrub_tick := 0
var scrub_hash := ""
var rec_bytes := PackedByteArray()
var helper: Node


func _initialize() -> void:
	var hscript = load("res://tests/csharp/CSharpTestHelper.cs")
	if hscript != null:
		helper = Node.new()
		helper.set_script(hscript)
		root.add_child(helper)
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	var tick: int = runner.packet.tick if runner and runner.packet else 0
	if Time.get_ticks_msec() > 90000:
		return _finish("FAIL: C# time travel timed out at phase %d, tick %d" % [phase, tick])
	if runner and runner.error != "":
		return _finish("FAIL: " + runner.error)
	if helper == null:
		return _finish("FAIL: CSharpTestHelper.cs failed to load")
	if runner == null or tick < 5:
		return false

	match phase:
		0:
			helper.call("SetTimeTravel", 10.0)
			start_tick = tick
			phase = 1
		1:
			if tick < start_tick + 30:
				return false
			if not bool(helper.call("Pause")):
				return _finish("FAIL: C# Session.Pause() returned false: " + str(helper.call("TravelDict")))
			phase = 2
		2:
			var tr: Dictionary = helper.call("TravelDict")
			if not bool(tr.get("paused", false)):
				return _finish("FAIL: expected Paused=true after C# Session.Pause(), got " + str(tr))
			paused_tick = int(tr.get("shown", 0))
			var first_t := int(tr.get("first", 0))
			if paused_tick <= first_t + 2:
				return _finish("FAIL: expected kept ticks (first=%d, shown=%d)" % [first_t, paused_tick])
			if not bool(helper.call("Step")):
				return _finish("FAIL: C# Session.Step() returned false")
			phase = 3
		3:
			var tr: Dictionary = helper.call("TravelDict")
			var after_step := int(tr.get("shown", 0))
			if after_step != paused_tick + 1:
				return _finish("FAIL: expected Shown=%d after C# Session.Step(), got %d" % [paused_tick + 1, after_step])
			scrub_tick = int(tr.get("first", 0)) + 2
			if not bool(helper.call("ShowTick", scrub_tick)):
				return _finish("FAIL: C# Session.ShowTick(%d) returned false" % scrub_tick)
			phase = 4
		4:
			var tr: Dictionary = helper.call("TravelDict")
			if int(tr.get("shown", 0)) != scrub_tick:
				return _finish("FAIL: expected Shown=%d after ShowTick, got %d" % [scrub_tick, int(tr.get("shown", 0))])
			if tick != scrub_tick:
				return false
			var targets := 0
			for row in runner.packet.entities:
				var target := runner._node_of(row) as AnimatableBody3D
				if target == null or not row.components.has("Box3D.Body"):
					continue
				var at: Vector3 = row.components["Box3D.Body"].position
				if not target.global_position.is_equal_approx(at):
					return _finish("FAIL: tick %d shows %s at %s, packet has %s" % [tick, target.name, target.global_position, at])
				targets += 1
			if targets < 3:
				return _finish("FAIL: expected the three targets in the first paused packet, got %d" % targets)
			scrub_hash = str(tr.get("hash", ""))
			if scrub_hash == "" or scrub_hash == "0000000000000000":
				return _finish("FAIL: expected non-zero world hash at shown tick, got " + scrub_hash)
			var snap: PackedByteArray = helper.call("InspectPacket")
			if snap.size() < 48:
				return _finish("FAIL: expected non-empty C# Session.InspectPacket(), got %d bytes" % snap.size())
			rec_bytes = helper.call("Recording")
			if rec_bytes.size() < 32:
				return _finish("FAIL: expected non-empty C# Session.Recording(), got %d bytes" % rec_bytes.size())
			if not bool(helper.call("Replay", rec_bytes)):
				return _finish("FAIL: C# Session.Replay() failed: " + str((helper.call("TravelDict") as Dictionary).get("refused", "")))
			if not bool(helper.call("ShowTick", scrub_tick)):
				return _finish("FAIL: C# Session.ShowTick(%d) during replay failed" % scrub_tick)
			phase = 5
		5:
			var tr: Dictionary = helper.call("TravelDict")
			if not bool(tr.get("replaying", false)):
				return _finish("FAIL: expected Replaying=true, got " + str(tr))
			if int(tr.get("differs", 0)) != 0:
				return _finish("FAIL: replay differed at tick %d (expected %s, got %s)" % [
					int(tr.get("differs", 0)), str(tr.get("expected", "")), str(tr.get("got", ""))])
			if str(tr.get("hash", "")) != scrub_hash:
				return _finish("FAIL: replay hash %s != live hash %s at tick %d" % [str(tr.get("hash", "")), scrub_hash, scrub_tick])
			helper.call("EndReplay")
			if not bool(helper.call("ContinueFromHere")):
				return _finish("FAIL: C# Session.ContinueFromHere() failed")
			if not bool(helper.call("Resume")):
				return _finish("FAIL: C# Session.Resume() failed")
			phase = 6
		6:
			var tr: Dictionary = helper.call("TravelDict")
			if bool(tr.get("paused", true)):
				return _finish("FAIL: expected resumed live match, got " + str(tr))
			var snap_sz := (helper.call("InspectPacket") as PackedByteArray).size()
			print("ok: C# time travel: paused=%d stepped=%d scrubbed=%d hash=%s rec=%dB inspect=%dB replay=exact" % [
				paused_tick, paused_tick + 1, scrub_tick, scrub_hash, rec_bytes.size(), snap_sz])
			helper.call("SetTimeTravel", 0.0)
			return _finish("")
	return false


func _finish(failure: String) -> bool:
	if failure != "":
		printerr(failure)
	quit(1 if failure != "" else 0)
	return true
