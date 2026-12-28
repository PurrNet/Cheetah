## Two machines, on Godot's own UDP and 127.0.0.1: this one hosts, and the game's authenticator (door_auth.gd) checks
## whoever joins here. A second Godot (auth_client.gd) joins with words that aren't let in, then with the one that is.
extends SceneTree

const Joins := preload("auth_joins.gd")
const PORT := 45953
const RESULT := "user://auth_client.json"
const LIMIT_MS := 120000

var solo_tick := -1
var solo_player := 0
var heard := []
var retried := false
var client := -1
var joined := []
var over := false


func _initialize() -> void:
	Simulated.verified(Simulated.player_joined, func(p: int) -> void: joined.append(p))
	if FileAccess.file_exists(RESULT):
		DirAccess.remove_absolute(ProjectSettings.globalize_path(RESULT))
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if over or runner == null or current_scene == null:
		return over
	if runner.error != "":
		return _finish("the host's runner failed: " + runner.error)
	if Time.get_ticks_msec() > LIMIT_MS:
		return _finish("the client said nothing in %d s (asked: %s)" % [LIMIT_MS / 1000, Joins.asked()])
	if solo_tick < 0 and runner.packet and runner.packet.tick > 5:
		runner.bind_address = "127.0.0.1"
		runner.godot_network = true
		solo_tick = runner.status.verified_tick
		solo_player = runner.status.player
		Session.disconnected.connect(func(reason: int, message: String) -> void: heard.append([reason, message]))
		if not ResourceLoader.exists(Joins.SCRIPT):
			Joins.csharp().call(&"Listen")
		if not _open("sesame"):
			return _finish("the host couldn't ask to open its match")
	if solo_tick < 0:
		return false
	if not retried:
		var status := runner.status
		if status.state != 2 or not status.server or status.open or Session.room != "" \
				or status.player != solo_player or status.verified_tick < solo_tick:
			return _finish("expected the original solo match while refusing the host, got %s" % status)
		if heard.is_empty() or status.verified_tick == solo_tick:
			return false
		var why := "Not with “sesame”."
		if heard != [[Session.Reason.DENIED, why]]:
			return _finish("the host should hear DENIED and its explanation, heard %s" % str(heard))
		if not ResourceLoader.exists(Joins.SCRIPT):
			var told := Array(Joins.csharp().call(&"Heard"))
			if told != ["%d %s" % [Session.Reason.DENIED, why]]:
				return _finish("C#'s Session.Disconnected heard %s" % str(told))
		if not _open("open"):
			return _finish("the host couldn't retry opening its match")
		retried = true
	if heard.size() != 1:
		return _finish("unexpected host disconnects: %s" % str(heard))
	if client < 0 and runner.status.get("open", false) and Session.room != "":
		if runner.status.player != solo_player or runner.status.verified_tick <= solo_tick:
			return _finish("opening replaced the solo match")
		client = OS.create_process(OS.get_executable_path(), ["--headless", "--path", ProjectSettings.globalize_path("res://"),
			"--script", "res://tests/auth/auth_client.gd", "--", Session.room])
		if client < 0:
			return _finish("couldn't start the second Godot")
	if not FileAccess.file_exists(RESULT) or FileAccess.get_file_as_string(RESULT) == "":   # (made, and not written yet)
		return false
	var said: Dictionary = JSON.parse_string(FileAccess.get_file_as_string(RESULT))
	if said.failure != "":
		return _finish("the client: " + said.failure)
	if Joins.asked() != ["sesame", "open", "sesame", "crash", "open", "open"]:
		return _finish("each join should be asked about once, and what was asked is %s" % str(Joins.asked()))
	var me := int(runner.status.player)
	var others := joined.filter(func(p: int) -> bool: return p != me)
	if others != [int(said.player), int(said.player)]:
		return _finish("only the player let in joins, once each time (%d): joined %s" % [said.player, str(joined)])
	return _finish("")


func _open(word: String) -> bool:
	Joins.say(word, "host")
	return Session.open(PORT) if ResourceLoader.exists(Joins.SCRIPT) else bool(Joins.csharp().call(&"OpenMatch", PORT))


func _finish(failure: String) -> bool:
	over = true
	if failure != "":
		if client > 0:
			OS.kill(client)
		printerr("FAIL: " + failure)
	else:
		print("ok: the host's check let in who it should, as one player, and the others read why")
	quit(1 if failure != "" else 0)
	return true
