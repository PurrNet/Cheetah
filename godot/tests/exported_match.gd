## Added to a project's copy as its first autoload (export_players.mjs), since an exported player takes no --script:
## starts the main scene's match with a seed of the test's (with no window its start flags are a server's, which waits for
## a player), and says each tick's world hash from 1 to LAST, then quits. On Android it opens a room at a relay of the
## test's before that, and is stopped by the test, which hears it.
extends Node

const LAST := 120


func _enter_tree() -> void:
	if OS.has_feature("rpc"):   # exported_rpc.gd has these
		set_process(false)
		queue_free()
		return
	RenderingServer.render_loop_enabled = false   # Only the match is looked at, and an emulator draws it all on the CPU
	# A player's input has its screen's size: one for a phone's window and for none, or the matches differ by it
	var window := get_tree().root
	window.content_scale_mode = Window.CONTENT_SCALE_MODE_CANVAS_ITEMS
	window.content_scale_aspect = Window.CONTENT_SCALE_ASPECT_IGNORE
	window.content_scale_size = Vector2i(640, 360)
	get_tree().node_added.connect(func(node: Node) -> void:
		if node is PurrRunner:
			node.arguments = PackedStringArray(["--start", "--seed", "7"]))


func _process(_delta: float) -> void:
	var runner := get_node_or_null("/root/Purr") as PurrRunner
	if runner == null or runner.simulation == null:
		return _stop("the exported game has no Purr autoload running a match")
	if runner.error != "":
		return _stop("the exported game didn't run: " + runner.error)
	if not runner.travel().get("kept", 0):
		runner.set_time_travel(60.0)
	if Time.get_ticks_msec() > 60000:
		return _stop("the exported game's match didn't reach tick %d in a minute" % LAST)
	if runner.packet == null or runner.packet.tick < LAST:
		return
	if not runner.simulation.exported():
		return _stop("the exported game ran the editor's build, not its own")
	runner.pause()
	var first := int(runner.travel().first)
	for tick in range(first, LAST + 1):
		runner.show_tick(tick)
		print("#tick %d %s" % [tick, runner.travel().hash])   # Each on its own: Android's log cuts a long text short
	print("#played on %s from %s" % [OS.get_name(), runner.game_folder()])
	set_process(false)
	if OS.has_feature("android"):
		OS.set_environment("PURR_RELAY", "https://127.0.0.1:47801")
		runner.resume()
		if not Session.open():
			_stop("the exported game couldn't open a room: " + runner.error)
		return
	get_tree().quit(0)


func _stop(why: String) -> void:
	printerr("FAIL: " + why)
	set_process(false)
	get_tree().quit(1)
