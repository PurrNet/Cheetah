## Added to a project's copy as its first autoload (export_players.mjs), since an exported player takes no --script:
## starts the main scene's match with a seed of the test's (with no window its start flags are a server's, which waits for
## a player), and says each tick's world hash from 1 to LAST, then quits.
extends Node

const LAST := 120

var _hashes := PackedStringArray()


func _enter_tree() -> void:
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
		_hashes.append("#tick %d %s" % [tick, runner.travel().hash])
	print("\n".join(_hashes))
	print("#played on %s from %s" % [OS.get_name(), runner.game_folder()])
	set_process(false)
	get_tree().quit(0)


func _stop(why: String) -> void:
	printerr("FAIL: " + why)
	set_process(false)
	get_tree().quit(1)
