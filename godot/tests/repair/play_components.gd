## Plays what takes a SimulatedComponent off its node (burning.gd frees itself, ogre.gd frees one of its own): the node it
## was on stays and only it was hurt, not what that is under; the component's node leaves the tree with what is under it, as
## a freed one does; an earlier tick shown, or the match put back to one, has it again where it was; and a node made again
## hasn't it.
##   godot --headless --fixed-fps 120 --path <project> --script res://tests/repair/play_components.gd -- [rows|page]
extends "res://tests/repair/play.gd"

## The node, the component on it, the health the node is left with, and how many children it had
const HURT := [["King/Guard", "Burning", 70, 2], ["Captain", "Blaze", 80, 1], ["Scout", "Burning", 70, 2]]

var steps := [_before, _after, _earlier, _later, _back, _after, _made_again]
var parts := {}   # a component's path: its node
var at_step := 0
var frames := 0
var first := 0   # the tick looked at first, and the last one played
var last := 0


func _process(_delta: float) -> bool:
	if runner == null:
		runner = root.get_node_or_null("Purr") as PurrRunner
		return false
	if runner.error != "":
		return _fail("the match stopped: " + runner.error)
	frames += 1
	if frames > 2000:
		return _fail("step %d waits at tick %d" % [at_step, runner.packet.tick if runner.packet else -1])
	if runner.packet == null or runner.packet.tick < 6:
		return false
	csharp = current_scene.get_node("Maker").has_method(&"_PurrSetEntity")
	var said: Variant = steps[at_step].call()
	if said == null:   # not yet
		return false
	if said != "":
		return _fail("step %d, tick %d: %s" % [at_step, runner.packet.tick, said])
	at_step += 1
	if at_step == steps.size():
		print("components taken off their nodes: %d steps%s" % [steps.size(), " (%s)" % way if way != "" else ""])
		quit(0)
	return at_step == steps.size()


func _alive(node: Node) -> bool:
	return node.get("Alive" if csharp else "alive")


func _on() -> String:
	for one: Array in HURT + [["King", "Dazed", 100, 2]]:
		var node := _node(one[0])
		var part := node.get_node_or_null(NodePath(one[1])) if node != null else null
		if part == null or not _alive(part) or part.get_index() != 0 or node.get_child_count() != one[3]:
			return "%s has no %s where it was" % [one[0], one[1]]
		if part != parts.get_or_add(one[0], part):
			return "%s's %s is another node" % [one[0], one[1]]
		if one[2] < 100 and (_value(part, "ticks") == 0 or _value(node, "health") != 100 - _value(part, "ticks") or not node.get("Lit" if csharp else "lit")):
			return "%s has health %d, burning for %d ticks" % [one[0], _value(node, "health"), _value(part, "ticks")]
	return "" if _node("King/Guard/Burning/Flame") != null else "the flame isn't on what burns"


func _before() -> Variant:
	if not runner.travel().get("kept", 0):
		runner.set_time_travel(10.0)
		return null
	first = runner.packet.tick
	saved = runner.save_checkpoint()
	return _on()


func _after() -> Variant:
	if runner.packet.tick < 50:
		return null
	for one: Array in HURT + [["King", "Dazed", 100, 2]]:
		var node := _node(one[0])
		if node == null or not (node as Node3D).visible or not _alive(node):
			return "%s went with its %s" % [one[0], one[1]]
		if _value(node, "health") != one[2]:
			return "%s has health %d, not %d" % [one[0], _value(node, "health"), one[2]]
		if node.has_node(NodePath(one[1])) or node.get_child_count() != one[3] - 1:
			return "%s still has its %s" % [one[0], one[1]]
		if node.get("Lit" if csharp else "lit"):
			return "%s still sees its %s" % [one[0], one[1]]
		var part: Node = parts[one[0]]
		if is_instance_valid(part) and (part.is_inside_tree() or _alive(part)):
			return "%s's %s is still in the match" % [one[0], one[1]]
	if at_step == 1:
		last = runner.packet.tick
		runner.pause()
		runner.show_tick(first)
	elif at_step == 3:
		runner.resume()
		parts.clear()   # (a checkpoint is another match: what code made is made again)
		runner.load_checkpoint(saved)
	else:
		_node("King/Guard").free()
		_node("Scout").free()
		frames = 0
	return ""


func _earlier() -> Variant:
	if runner.packet.tick != first:
		return null
	var wrong := _on()
	runner.show_tick(last)
	return wrong


func _later() -> Variant:
	return null if runner.packet.tick != last else _after()


func _back() -> Variant:
	return null if runner.packet.tick > 40 else _on()


func _made_again() -> Variant:
	if frames < 8:
		return null
	for name: String in ["King/Guard", "Scout"]:
		var node := _node(name)
		if node == null or not _alive(node) or _value(node, "health") != 70:
			return "%s wasn't made again" % name
		if node.has_node("Burning"):
			return "%s was made again with what the match took off it" % name
	return ""
