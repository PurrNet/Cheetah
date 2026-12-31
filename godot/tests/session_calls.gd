## Session's events, its players, and its calls that say how they went (Session.open_async, join_async, connect_to_async),
## on one machine, on Godot's own UDP at 127.0.0.1: none till it starts one of its own, which it opens; a join that can't start; one that
## another takes the place of; and a match of its own again.
extends SceneTree

const Telemetry := preload("res://addons/purr/runtime/purr_telemetry.gd")
const PORT := 45876
const NOBODY := "127.0.0.1:45877"

var told := []   # What Session's events said, in order
var problem := ""


func _initialize() -> void:
	Session.connected.connect(func() -> void: told.append("connected %s" % [Session.players]))
	Session.disconnected.connect(func(reason: Session.Reason, message: String) -> void: told.append("gone %d %s" % [reason, message]))
	Session.room_changed.connect(func(room: String) -> void: told.append("room " + room))
	Session.player_joined.connect(func(player: int) -> void: told.append("joined %d" % player))
	Session.player_left.connect(func(player: int) -> void: told.append("left %d" % player))
	Session.host_changed.connect(func(here: bool) -> void: told.append("host %s" % here))
	Telemetry.tested = true
	Telemetry.keeps = true
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	_play()


func _process(_delta: float) -> bool:
	if Time.get_ticks_msec() > 45000 and problem == "":
		problem = "it waited for good: told %s" % [told]
	if problem == "":
		return false
	print("ok: Session says how each call went, and who comes and goes" if problem == "ok" else "FAILED: " + problem)
	quit(0 if problem == "ok" else 1)
	return true


func _play() -> void:
	var runner := root.get_node("Purr") as PurrRunner
	runner.bind_address = "127.0.0.1"
	runner.godot_network = true
	for i in 30:
		await process_frame
	_is("no match, as nothing started one", [told, Session.players, Match.tick], [[], [], 0])

	var second_runner := PurrRunner.new()
	second_runner.name = "Runner"
	var refused_runner := []
	second_runner.failed.connect(func(why: String) -> void: refused_runner.append(why))
	current_scene.add_child(second_runner)
	_is("a PurrRunner in the scene says what to do", refused_runner,
		["Purr: the `Purr` autoload already runs the match. Delete the PurrRunner node from your scene (%s)." % second_runner.get_path()])
	second_runner.free()

	Session.start()
	while told.is_empty():
		await process_frame
	_is("a match of its own", told, ["connected [1]"])
	_is("who is in it", Session.players, [1])
	_is("one played alone isn't counted", Telemetry.kept, [])

	var empty := await Session.join_async("  ")
	_is("a join with no code", [empty.ok, empty.reason, empty.message, empty.room], [false, Session.Reason.FAILED, "Enter the match's code.", ""])
	_is("...which leaves the match alone", told, ["connected [1]"])

	told.clear()
	var opened := await Session.open_async(PORT)
	var room := "127.0.0.1:%d" % PORT
	_is("a match opened", [opened.ok, opened.message, opened.room], [true, "", room])
	_is("...whose room is told", told, ["room " + room])
	_is("...and read", [Session.room, Session.region], [room, ""])
	_is("...and is counted once", Telemetry.kept.map(func(e: Dictionary) -> Array: return [e.event_type, e.metadata.transport, e.metadata.player_count]), [["cheetah_connection", "Godot", 1]])

	told.clear()
	var failed := await Session.join_async("127.0.0.1:0")
	_is("a join that can't start", [failed.ok, failed.reason, failed.room], [false, Session.Reason.FAILED, ""])
	_is("...says why", failed.message.begins_with("Can't join \"127.0.0.1:0\""), true)
	_is("...as disconnected does", told, ["room ", "gone 4 " + failed.message])
	_is("...and nobody is in no match", Session.players, [])

	told.clear()
	var first := []
	_join(NOBODY, first)
	await process_frame
	await process_frame
	_is("a join on its way", first, [])
	var refused := await Session.connect_to_async("127.0.0.1", 0)
	_is("a call that's refused", [refused.ok, refused.message.contains("0 is no port")], [false, true])
	_is("...leaves the join on its way", first, [])
	var second := await Session.join_async("127.0.0.1:0")
	_is("a join another call takes the place of", [first[0].ok, first[0].reason, first[0].message] if first.size() == 1 else first,
		[false, Session.Reason.LEFT, "Another call took its place."])
	_is("...and that one's own end", [second.ok, second.message != first[0].message], [false, true])

	told.clear()
	Session.start()
	while told.is_empty():
		await process_frame
	_is("a match of its own again", told, ["connected [1]"])
	_is("nothing else was counted", Telemetry.kept.size(), 1)

	await Session.open_async(PORT)
	_is("the next match opened is counted too", Telemetry.kept.size(), 2)
	told.clear()
	Session.leave()
	while not "room " in told:
		await process_frame
	_is("...and leaving it isn't one", Telemetry.kept.map(func(e: Dictionary) -> int: return e.metadata.player_count), [1, 1])
	if problem == "":
		problem = "ok"


func _join(address: String, into: Array) -> void:
	into.append(await Session.join_async(address))


func _is(what: String, is_: Variant, should: Variant) -> void:
	if is_ != should and problem == "":
		problem = "%s: %s, and should be %s" % [what, is_, should]
