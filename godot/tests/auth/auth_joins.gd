## Joins a match whose host checks who joins, with each word that isn't let in, and reads why; then with the one that
## is, twice, as one player. The project's authenticator is door_auth.gd, or DoorAuth.cs in the C# demo's copy. What
## auth_client.gd (a match another Godot hosts) and auth_server.gd (a dedicated server) share.
extends SceneTree

const SCRIPT := "res://tests/auth/door_auth.gd"

static var _csharp: Object   # DoorHelper.cs, which reaches the C# one

## What is said at the door, and what this player reads then: "" for let in
var words: Array = [["sesame", "Not with “sesame”."], ["crash", ""], ["none", "The store isn't running: start it, then join."],
	["open", ""], ["open", ""]]
var crash := ""       # What "crash" reads: who couldn't check it
var at := -1
var began := 0
var player := 0
var heard := []       # Each Session.disconnected since the join: [reason, message]
var leaving := false
var recovering := false
var confirmed := 0
var starts_until := 0 # The server may still be starting until then (Time.get_ticks_msec)


func join(_runner: PurrRunner) -> bool:
	return false


## Every frame, once the runner runs: true once all were tried
func joins(runner: PurrRunner) -> bool:
	var status: Dictionary = runner.status
	if at < 0:
		Session.disconnected.connect(func(reason: int, message: String) -> void: heard.append([reason, message]))
		if not ResourceLoader.exists(SCRIPT):
			csharp().call(&"Listen")
		if words[1][0] == "crash":
			words[1][1] = crash
		return _next(runner)
	var word: String = words[at][0]
	var why: String = words[at][1]
	if Time.get_ticks_msec() - began > 20000:
		return fail("'%s' came to nothing in 20 s: heard %s, status %s" % [word, heard, status])
	if why != "":
		if int(status.get("state", 0)) == 2 and not bool(status.get("server", false)):
			return fail("'%s' was let in" % word)
		if heard.is_empty() or heard[-1][0] == Session.Reason.LEFT:
			return false
		# A server that is still starting (a container, beside other builds) answers nobody: asked again until it does
		if starts_until > Time.get_ticks_msec() and heard[-1][0] == Session.Reason.TIMED_OUT:
			heard.clear()
			if not ResourceLoader.exists(SCRIPT):
				csharp().call(&"Heard")
			began = Time.get_ticks_msec()
			return false if join(runner) else fail("couldn't ask to join again: the error above says why")
		starts_until = 0
		# The match this machine played by itself, left for the join, says nothing: the refusal alone is heard
		if heard != [[Session.Reason.DENIED, why]]:
			return fail("'%s' should hear DENIED and \"%s\", and heard %s" % [word, why, heard])
		# C#'s simulated class keeps it for plain C#, in the frame's statics
		if not recovering and not ResourceLoader.exists(SCRIPT) and String(csharp().call(&"Kept")) != "%d %s" % [Session.Reason.DENIED, why]:
			return false
		if not recovering:
			if status.state != 0 or status.reason != Session.Reason.DENIED or Session.room != "":
				return fail("expected offline after refusal, got %s" % status)
			recovering = Session.start() if ResourceLoader.exists(SCRIPT) else bool(csharp().call(&"StartMatch"))
			if not recovering:
				return fail("couldn't start solo after refusal")
			return false
		if status.state != 2 or not status.server or status.verified_tick < 2:
			return false
		if status.open or Session.room != "" or status.player == 0:
			return fail("expected solo after restarting, got %s" % status)
		print("auth: '%s' read why after %d ms" % [word, Time.get_ticks_msec() - began])
		return _next(runner)
	if leaving:
		if heard.is_empty():
			return false
		if heard != [[Session.Reason.LEFT, ""]]:
			return fail("leaving should be heard once, as LEFT, and what was heard is %s" % str(heard))
		if status.state != 0 or Session.room != "" or not Session.players.is_empty():
			return fail("expected no match after leave, got %s" % status)
		return _next(runner)
	if not heard.is_empty():
		return fail("'%s' should be let in, and heard %s" % [word, heard])
	if int(status.get("state", 0)) != 2 or bool(status.get("server", false)):
		return false
	if confirmed == 0:
		confirmed = int(status.get("verified_tick", 0))
		return false
	if int(status.get("verified_tick", 0)) < confirmed + 20:
		return false
	# A joined guest cannot save the host's world, even after reconnecting with the same account.
	if not runner.save_checkpoint().is_empty():
		return fail("the guest received a checkpoint of the host's world")
	if not ResourceLoader.exists(SCRIPT) and not bool(csharp().call(&"CheckpointUnavailable")):
		return fail("Session.SaveCheckpoint should return null on the guest")
	if player != 0 and int(status.player) != player:
		return fail("the same account should be the same player again: %d was %d" % [status.player, player])
	player = int(status.player)
	leaving = true
	var left := Session.leave() if ResourceLoader.exists(SCRIPT) else bool(csharp().call(&"LeaveMatch"))
	if not left:
		return fail("couldn't leave: the error above says why")
	if runner.status.room != "" or Session.room != "":
		return fail("leave kept the guest's room until the next frame: %s" % runner.status)
	return false


func _next(runner: PurrRunner) -> bool:
	if not ResourceLoader.exists(SCRIPT):
		var told := heard.map(func(gone: Array) -> String: return "%d %s" % gone)
		var csharp_heard := Array(csharp().call(&"Heard"))
		if csharp_heard != told:
			return fail("C#'s Session.Disconnected should hear %s, and heard %s" % [told, csharp_heard])
	at += 1
	heard.clear()
	leaving = false
	recovering = false
	confirmed = 0
	began = Time.get_ticks_msec()
	if at == words.size():
		return true
	say(words[at][0])
	if not join(runner):
		return fail("couldn't ask to join: the error above says why")
	return false


## What this machine's player says at the door
static func say(word: String, account := "ann") -> void:
	if ResourceLoader.exists(SCRIPT):
		load(SCRIPT).account = account
		load(SCRIPT).word = word
	else:
		csharp().call(&"Say", word, account)


## What was said at this machine's
static func asked() -> Array:
	return Array(load(SCRIPT).asked) if ResourceLoader.exists(SCRIPT) else Array(csharp().call(&"Asked"))


static func csharp() -> Object:
	if _csharp == null:
		_csharp = load("res://tests/auth/DoorHelper.cs").new()
	return _csharp


func fail(_message: String) -> bool:
	return true
