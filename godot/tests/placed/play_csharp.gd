## play.gd of a C# game: PlacedHud.cs says what is wrong in each tick shown, in C#, as a game's own plain script reads it.
## GDScript beside it hears the match's events too, a struct as the object GDScript has of it
##   godot --headless --fixed-fps 120 --path <project> --script res://tests/placed/play_csharp.gd
extends SceneTree

var runner: PurrRunner
var frames := 0
var right := 0
var seen := -1
var over := []
var worn: Array[Duel.Stats] = []


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()
	Simulated.verified(Duel.round_over, func(number: int, scores: Array[int]) -> void: over.append([number, scores]))
	Simulated.local(Duel.hit, func(_damage: int, _by: Node, its: Duel.Stats) -> void: worn.append(its))


func _process(_delta: float) -> bool:
	if runner == null:
		runner = root.get_node_or_null("Purr") as PurrRunner
		return false
	if runner.error != "":
		return _fail("the match stopped: " + runner.error)
	frames += 1
	if frames > 600:
		return _fail("only %d ticks were shown" % right)
	if runner.packet == null or runner.packet.tick < 5 or current_scene.get_node("Knight").Ticks == seen:
		return false
	seen = current_scene.get_node("Knight").Ticks
	var wrong: String = current_scene.get_node("Hud").Wrong()
	if wrong != "":
		return _fail("tick %d: %s" % [seen, wrong])
	right += 1
	if right < 60:
		return false
	if not [8, [1, 2]] in over or not [7, [7, 5]] in over or over.size() != 2:
		return _fail("GDScript heard of the rounds %s" % [over])
	if worn.size() < 120 or not worn.all(func(its: Duel.Stats) -> bool: return its.armor >= 2.0 and its.inner.small in [6, 8]):
		return _fail("GDScript heard %d blows, the first with %s" % [worn.size(), worn.slice(0, 1).map(func(its: Duel.Stats) -> float: return its.armor)])
	print("ok: .purr components on nodes of a C# game, %d ticks" % right)
	quit(0)
	return true


func _fail(why: String) -> bool:
	printerr("FAIL: " + why)
	quit(1)
	return true
