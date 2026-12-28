## Time travel & inspect (Session.set_time_travel, pause, step, show_tick, continue_from_here, recording, replay,
## inspect_packet): runs on the live Demo2D match with the real C embed and verifies pause, single-tick step,
## scrubbing back to an earlier tick, non-empty inspect snapshot, .purrrec recording + bit-identical replay check,
## continue from a past tick, and resume.
extends SceneTree

var phase := 0
var start_tick := 0
var paused_tick := 0
var scrub_tick := 0
var scrub_hash := ""
var rec_bytes := PackedByteArray()


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	var tick: int = runner.packet.tick if runner and runner.packet else 0
	if Time.get_ticks_msec() > 90000:
		return _finish("FAIL: time travel test timed out at phase %d, tick %d" % [phase, tick])
	if runner and runner.error != "":
		return _finish("FAIL: " + runner.error)
	if runner == null or tick < 5:
		return false
	match phase:
		0:
			Session.set_time_travel(10.0)
			start_tick = tick
			phase = 1
		1:
			if tick < start_tick + 30:
				return false
			if not Session.pause():
				return _finish("FAIL: Session.pause() returned false: " + str(Session.travel()))
			phase = 2
		2:
			var tr := Session.travel()
			if not tr.get("paused", false):
				return _finish("FAIL: expected paused=true after Session.pause(), got " + str(tr))
			paused_tick = int(tr.get("shown", 0))
			var first_t := int(tr.get("first", 0))
			if paused_tick <= first_t + 2:
				return _finish("FAIL: expected kept ticks (first=%d, shown=%d)" % [first_t, paused_tick])
			if not Session.step():
				return _finish("FAIL: Session.step() returned false")
			phase = 3
		3:
			var tr := Session.travel()
			var after_step := int(tr.get("shown", 0))
			if after_step != paused_tick + 1:
				return _finish("FAIL: expected shown=%d after step(), got %d" % [paused_tick + 1, after_step])
			scrub_tick = int(tr.get("first", 0)) + 2
			if not Session.show_tick(scrub_tick):
				return _finish("FAIL: Session.show_tick(%d) returned false" % scrub_tick)
			phase = 4
		4:
			var tr := Session.travel()
			if int(tr.get("shown", 0)) != scrub_tick:
				return _finish("FAIL: expected shown=%d after show_tick, got %d" % [scrub_tick, int(tr.get("shown", 0))])
			# The selection changes before the view packet. Check the first packet of the selected
			# tick, without waiting for a Godot physics step or a fixed settling interval.
			if tick != scrub_tick:
				return false
			var bodies := 0
			for row in runner.packet.entities:
				var body := runner._node_of(row) as RigidBody2D
				if body == null or not row.components.has("Box2D.Body"):
					continue
				var at: Vector2 = row.components["Box2D.Body"].position
				if not body.global_position.is_equal_approx(at):
					return _finish("FAIL: tick %d shows %s at %s, packet has %s" % [tick, body.name, body.global_position, at])
				bodies += 1
			if bodies == 0:
				return _finish("FAIL: no rigid bodies found in the paused 2D packet")
			scrub_hash = str(tr.get("hash", ""))
			if scrub_hash == "" or scrub_hash == "0000000000000000":
				return _finish("FAIL: expected non-zero world hash at shown tick, got " + scrub_hash)
			var snap := Session.inspect_packet()
			if snap.size() < 48:
				return _finish("FAIL: expected non-empty inspect_packet(), got %d bytes" % snap.size())
			rec_bytes = Session.recording()
			if rec_bytes.size() < 32:
				return _finish("FAIL: expected non-empty recording(), got %d bytes" % rec_bytes.size())
			if not Session.replay(rec_bytes):
				return _finish("FAIL: Session.replay() failed: " + str(Session.travel().get("refused", "")))
			if not Session.show_tick(scrub_tick):
				return _finish("FAIL: Session.show_tick(%d) during replay failed" % scrub_tick)
			phase = 5
		5:
			var tr := Session.travel()
			if not tr.get("replaying", false):
				return _finish("FAIL: expected replaying=true, got " + str(tr))
			if int(tr.get("differs", 0)) != 0:
				return _finish("FAIL: replay differed at tick %d (expected %s, got %s)" % [
					int(tr.get("differs", 0)), str(tr.get("expected", "")), str(tr.get("got", ""))])
			if str(tr.get("hash", "")) != scrub_hash:
				return _finish("FAIL: replay hash %s != live hash %s at tick %d" % [str(tr.get("hash", "")), scrub_hash, scrub_tick])
			Session.end_replay()
			if not Session.continue_from_here():
				return _finish("FAIL: Session.continue_from_here() failed")
			if not Session.resume():
				return _finish("FAIL: Session.resume() failed")
			phase = 6
		6:
			var tr := Session.travel()
			if tr.get("paused", true):
				return _finish("FAIL: expected resumed live match, got " + str(tr))
			print("--- time travel: paused=%d stepped=%d scrubbed=%d hash=%s rec=%dB inspect=%dB replay=exact" % [
				paused_tick, paused_tick + 1, scrub_tick, scrub_hash, rec_bytes.size(), Session.inspect_packet().size()])
			Session.set_time_travel(0.0)
			return _finish("")
	return false


func _finish(failure: String) -> bool:
	if failure != "":
		printerr(failure)
	quit(1 if failure != "" else 0)
	return true
