## Added to a project's copy as its first autoload (bad_network.mjs), since an exported player takes no --script: plays
## the demo by itself, opening a Consensus room or joining $PURR_BOT_JOIN, and says how it goes twice a second, as
## platform/tests/consensus/bad_match.mjs reads it.
extends Node

const KEYS: Array[Key] = [KEY_A, KEY_D, KEY_W, KEY_S, KEY_SPACE]

var _down := {}
var _random := RandomNumberGenerator.new()
var _asked := false
var _worst := 0.0
var _said := 0
var _press := 0
var _room := ""
var _again := 0   # when it joins the room it lost again


func _enter_tree() -> void:
	_random.seed = int(OS.get_environment("PURR_BOT"))
	get_tree().node_added.connect(func(node: Node) -> void:
		if node is PurrRunner:
			node.hosting_mode = PurrRunner.HostingMode.CONSENSUS
			node.arguments = PackedStringArray(["--start"]))   # Else the start flags put every bot in this computer's test room


func _process(delta: float) -> void:
	var runner := get_node_or_null("/root/Purr") as PurrRunner
	if runner == null or runner.simulation == null or runner.error != "":
		printerr("FAIL: the exported game didn't run: ", runner.error if runner else "it has no Purr autoload")
		set_process(false)
		get_tree().quit(1)
		return
	if not _asked and runner.packet != null:
		_asked = true
		var code := OS.get_environment("PURR_BOT_JOIN")
		if code == "":
			Session.open()
		else:
			Session.join(code)
		Session.disconnected.connect(_lost)
	if _again > 0 and Time.get_ticks_msec() > _again:
		_again = 0
		Session.join(_room)
	_worst = maxf(_worst, delta * 1000.0)
	var now := Time.get_ticks_msec()
	if now >= _press:
		_press = now + _random.randi_range(80, 400)
		var key := KEYS[_random.randi_range(0, KEYS.size() - 1)]
		var event := InputEventKey.new()
		event.physical_keycode = key
		event.keycode = key
		event.pressed = not _down.get(key, false)
		_down[key] = event.pressed
		Input.parse_input_event(event)
	if now < _said + 500:
		return
	_said = now
	var status := runner.status
	if status.get("room", "") != "":
		_room = status.room
	print("#bot ", JSON.stringify({"at": int(Time.get_unix_time_from_system() * 1000.0), "verified": status.get("verified_tick", 0),
		"predicted": status.get("predicted_tick", 0), "state": status.get("state", 0), "room": status.get("room", ""),
		"resyncs": status.get("resyncs", 0), "ping": status.get("ping_ms", 0), "player": status.get("player", -1),
		"bodies": Simulated.find_all(Player).size(), "worst": int(_worst)}))
	_worst = 0.0


# As a game does: the same room again, until it's in
func _lost(reason: Session.Reason, message: String) -> void:
	print("#left ", reason, " ", message)
	if reason == Session.Reason.TIMED_OUT or reason == Session.Reason.FAILED:
		_again = Time.get_ticks_msec() + 1000
