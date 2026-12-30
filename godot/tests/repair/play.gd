## Frees what the match shows from this machine's own code, a node at a time, and looks a few frames later: the match
## still has each, so the runner has made it again, where it was in the tree and with the match's values, and as the same
## entity, whose coming isn't heard twice. What the match itself destroys stays gone, and a scene this machine's code
## leaves for another of its own is left alone.
##   godot --headless --fixed-fps 120 --path <project> --script res://tests/repair/play.gd -- [rows|page]
## `rows`: the runner's GDScript places and writes. `page`: ...and the web's reader says what changed.
extends SceneTree


## The web's reader over this process's match: the page's part is the extension's
class Page extends PurrWebSimulation:
	var here: Object

	func _init(simulation: Object) -> void:
		here = simulation
		_running = true

	func _shown_follow(reads: PackedByteArray) -> int:
		return 1 if here._page_follow(here.schema(), reads) else 0

	func _shown_let_go(slot: int) -> void:
		here._page_let_go(slot)

	func _shown_step() -> PackedByteArray:
		return here._page_step(here.view())

	func view() -> PackedByteArray:
		return here.view()

	func schema() -> String:
		var text: String = here.schema()
		if _schema == null and text != "":
			_schema = PurrSchema.parse(text)
		return text

	func status() -> Dictionary:
		return here.status()

	func frame(seconds: float, width: float, height: float) -> float:
		return here.frame(seconds, width, height)

	func request(kind: int, text: String, number: int) -> int:
		return here.request(kind, text, number)

	func input_mouse(_x: float, _y: float, _held: int, _captured: bool) -> void:
		pass

	func travel_status() -> Dictionary:
		return here.travel_status()

	func travel_keep(seconds: float) -> void:
		here.travel_keep(seconds)

	func pause(paused: bool) -> bool:
		return here.pause(paused)

	func show_tick(tick: int) -> bool:
		return here.show_tick(tick)

	func save_checkpoint() -> PackedByteArray:
		return here.save_checkpoint()

	func load_checkpoint(bytes: PackedByteArray) -> bool:
		return here.load_checkpoint(bytes)

	func command(type_id: int, birth: int, lineage: int, value: PackedByteArray) -> bool:
		return here.command(type_id, birth, lineage, value)


const WAIT := 8

var runner: PurrRunner
var csharp := false
var cases := []       # [what is freed, Callable that frees it, Callable that says what is wrong after it, or ""]
var next := 0
var waited := 0
var entities := {}    # name: the entity shown as it
var way := ""
var saved := PackedByteArray()


func _initialize() -> void:
	var args := OS.get_cmdline_user_args()
	way = args[0] if args.size() > 0 else ""
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()
	if way != "":
		_by_another_way.call_deferred()


func _by_another_way() -> void:
	runner = root.get_node("Purr") as PurrRunner
	if runner.simulation == null or not runner._slot_node.is_empty():
		_fail("the match isn't open, or has shown a frame already")
		return
	runner._shown_here = runner.simulation._show_here(false)
	if way == "page":
		runner.simulation = Page.new(runner.simulation)


func _process(_delta: float) -> bool:
	if runner == null:
		runner = root.get_node_or_null("Purr") as PurrRunner
		return false
	if runner.error != "":
		return _fail("the match stopped: " + runner.error)
	if runner.packet == null or runner.packet.tick < 20:
		return false
	if cases.is_empty():
		csharp = current_scene.get_node("Maker").has_method(&"_PurrSetEntity")
		_plan()
		for name: String in ["Tower", "Tower/Shelf/Lamp", "Crate", "Crate/Hinge/Lid", "Crate/Hinge/Lid/Bolt"]:
			entities[name] = _key(_node(name))
	if waited > 0:
		waited -= 1
		if waited > 0:
			return false
		var wrong: String = cases[next][2].call()
		if wrong != "":
			return _fail("%s: %s" % [cases[next][0], wrong])
		next += 1
		if next == cases.size():
			print("repaired: %d cases%s" % [cases.size(), " (%s)" % way if way != "" else ""])
			quit(0)
			return true
	cases[next][1].call()
	waited = WAIT
	return false


func _plan() -> void:
	cases.append(["a scene code made", func() -> void: _node("Crate").queue_free(), _all])
	cases.append(["a part of it", func() -> void: _node("Crate/Hinge/Lid").free(), _all])
	cases.append(["the plain node that part is under", func() -> void: _node("Crate/Hinge").free(), _part_alone])
	cases.append(["all of it again", func() -> void: _node("Crate").free(), _all])
	cases.append(["a node of the scene under another", func() -> void: _node("Tower/Shelf/Lamp").queue_free(), _all])
	cases.append(["a node of the scene with one under it", func() -> void: _node("Tower").queue_free(), _all])
	cases.append(["both at once", func() -> void:
		_node("Tower/Shelf/Lamp").free()
		_node("Tower").free()
		_node("Crate/Hinge/Lid").queue_free()
		_node("Crate").queue_free(), _all])
	cases.append(["one taken out of the tree, and freed later", func() -> void:
		var crate := _node("Crate")
		crate.get_parent().remove_child(crate)
		create_timer(0.02).timeout.connect(crate.queue_free), _all])
	cases.append(["one moved in the tree", func() -> void: _node("Tower").reparent(current_scene.get_node("Sign")), _moved])
	cases.append(["a lid taken off before its crate went", func() -> void:
		saved = runner.save_checkpoint()
		_tell("split"), _lid_alone])
	cases.append(["...and the match put back to before that", func() -> void: runner.load_checkpoint(saved), _put_back])
	cases.append(["a lid taken off again", func() -> void:
		var lid := _node("Crate/Hinge/Lid")
		lid.set_meta(&"kept", true)
		lid.get_node("Bolt").set_meta(&"kept", true)
		_tell("split"), func() -> String:
		var lid: Node = current_scene.find_children("Lid*", "", true, false)[0]
		return _lid_alone() if lid.has_meta(&"kept") and lid.get_node("Bolt").has_meta(&"kept") else "the lid is another node than it was"])
	cases.append(["...then freed itself", func() -> void: current_scene.find_children("Lid*", "", true, false)[0].free(), _lid_alone])
	cases.append(["what the match destroys", _tell.bind("clear"), _none])
	cases.append(["the scene", func() -> void: change_scene_to_packed(_menu()), func() -> String:
		return "" if runner._scene_shown == null or not is_instance_valid(runner._scene_shown) else "the match's scene is still there"])


func _menu() -> PackedScene:
	var menu := Node3D.new()
	menu.name = "Menu"
	var packed := PackedScene.new()
	packed.pack(menu)
	menu.free()
	return packed


func _node(path: String) -> Node:
	return current_scene.get_node_or_null(path)


func _key(node: Node) -> String:
	return str(runner._by_entity.find_key(node))


func _value(node: Node, name: String) -> int:
	return int(node.get(name.to_pascal_case() if csharp else name))


func _all() -> String:
	var wrong := _part_alone()
	if wrong != "":
		return wrong
	var lid := _node("Crate/Hinge/Lid") as Node3D
	if lid == null or lid.get_index() != 0:
		return "the lid isn't under its hinge, before the handle"
	return ""


# As _all, but for where the lid is: with its hinge gone it's under the crate itself
func _part_alone() -> String:
	var tick: int = runner.packet.tick
	for name: String in ["Tower", "Crate"]:
		var node := _node(name) as Node3D
		if node == null:
			return "there is no %s" % name
		if current_scene.find_children(name + "*", "", false, false).size() != 1:
			return "there are more than one %s" % name
		if _key(node) != entities[name]:
			return "%s shows %s, and showed %s" % [name, _key(node), entities[name]]
		var ticks := _value(node, "ticks")
		if ticks < tick - 8 or absf(node.position.z - ticks * 0.01) > 0.02 or absf(node.position.x) != 10.0:
			return "%s is at %s, having counted %d of %d ticks" % [name, node.position, ticks, tick]
		var health := node.get_node_or_null("Health")
		if health == null or _value(health, "points") < (tick - 8) * 2:
			return "%s's component doesn't show the match's points" % name
		if name == "Crate" and next > 0 and int(node.get("Came" if csharp else "_came")) != 0:
			return "a node made again heard its object come"
	var lids := current_scene.find_children("Lid*", "", true, false)
	if lids.size() != 1 or _key(lids[0]) != entities["Crate/Hinge/Lid"] or _value(lids[0], "ticks") < tick - 8:
		return "%d lids, and the match has one" % lids.size()
	var lamp := _node("Tower/Shelf/Lamp") as Node3D
	if lamp == null or lamp.get_index() != 0 or _key(lamp) != entities["Tower/Shelf/Lamp"] or _value(lamp, "ticks") < tick - 8:
		return "the lamp isn't on its shelf, before the book, with the match's ticks"
	if absf(lamp.global_position.y - 4.0) > 0.001 or absf(lamp.global_position.z - (_node("Tower") as Node3D).position.z) > 0.001:
		return "the lamp is at %s" % lamp.global_position
	var points_at: Node = lamp.get_node("Glow").points_at
	if points_at != _node("Sign"):
		return "the lamp's glow points at %s, not the scene's sign" % points_at
	return ""


func _moved() -> String:
	return "" if _node("Sign/Tower") != null and _node("Tower") == null else "one that is still there was made again"


# The crate is gone, and its lid is where it was with what is on it, as the match has it
func _lid_alone() -> String:
	if _node("Crate") != null:
		return "the crate is still there"
	var tick: int = runner.packet.tick
	for name: String in ["Lid", "Lid/Bolt"]:
		var there := current_scene.find_children(name.get_file() + "*", "", true, false)
		if there.size() != 1:
			return "there are %d of %s, and the match has one" % [there.size(), name]
		if _key(there[0]) != entities["Crate/Hinge/" + name] or _value(there[0], "ticks") < tick - 8:
			return "%s shows %s, having counted %d of %d ticks" % [name, _key(there[0]), _value(there[0], "ticks"), tick]
	var lid := current_scene.find_children("Lid*", "", true, false)[0] as Node3D
	var bolt := lid.get_node_or_null("Bolt") as Node3D
	if bolt == null or not bolt.position.is_equal_approx(Vector3(1.0, 0.0, 0.0)):
		return "the bolt isn't on its lid"
	if not is_equal_approx(lid.position.x, -10.0) or not is_equal_approx(lid.position.y, 3.0) or lid.position.z < 0.1:
		return "the lid is at %s" % lid.position
	if _value(lid.get_node("Points"), "points") < (tick - 8) * 2:
		return "the lid's component doesn't show the match's points"
	return ""


func _put_back() -> String:
	for name: String in ["Crate", "Crate/Hinge/Lid", "Crate/Hinge/Lid/Bolt"]:
		var there := current_scene.find_children(name.get_file() + "*", "", true, false).filter(func(n: Node) -> bool: return not n.is_queued_for_deletion())
		if there.size() != 1 or there[0] != _node(name) or _key(there[0]) != entities[name]:
			return "%s isn't back, once: %s" % [name, there.map(func(n: Node) -> String: return str(current_scene.get_path_to(n)))]
		if _value(there[0], "ticks") < runner.packet.tick - 8:
			return "%s counted %d of %d ticks" % [name, _value(there[0], "ticks"), runner.packet.tick]
	return ""


func _tell(what: String) -> void:
	var maker := _node("Maker")
	var ids := _key(maker).split(":")
	if not runner.command_raw("RepairMaker_" + (what.to_pascal_case() if csharp else what), int(ids[0]), int(ids[1])):
		_fail("the maker didn't take the command")


func _none() -> String:
	for tower: Node3D in current_scene.find_children("*", "Node3D", true, false):
		if tower.name in [&"Tower", &"Crate"] and tower.visible:
			return "%s is still shown, and the match destroyed it" % tower.name
	return ""


func _fail(why: String) -> bool:
	printerr("FAIL: " + why)
	quit(1)
	return true
