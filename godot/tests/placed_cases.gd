## The components of a project's .purr files as nodes of its scenes: the script each has, which the Inspector sets the
## fields of, what a scene with them is lowered to, in 3D and in 2D, and what simulated GDScript may do with one. What
## they do when played is tests/placed. Run by purr_godot_lower, with purr's own path, in a project that was opened with
## placed/Duel.purr and placed/Spin.purr, as Godot knows the classes of what it has read before.
##   godot --headless --path <project> --script res://tests/placed_cases.gd -- <purr>
extends SceneTree

const FIGHTER := """class_name PlacedFighter
extends SimulatedIdentity

@export var foe: Duel.Player
var all: Array[DuelPlayer] = []
var left := 0
var living := false
signal struck(by: Duel.Player, now: Duel.Stats)

#@simulate
func _tick(_delta: float) -> void:
	living = Duel.alive(foe) and foe is Duel.Player
	Duel.harden(foe, 1.5)
	left = Duel.heal(foe, 2, Duel.Team.Red) + Simulated.find_all(Duel.Player).size()
	foe.health -= 1
	foe.stats.armor += 1.0
	for one: Duel.Player in Simulated.find_all(DuelPlayer):
		all.append(one)
	struck.emit(foe, foe.stats)
	foe.hit.emit(left, self, foe.stats)
	Duel.round_over.emit(4, [left])

#@on(Duel.round_over)
func _on_over(number: int, scores: Array[int]) -> void:
	left = number + scores[0]
"""
const TANK := """class_name PlacedTank
extends DuelPlayer

@export var fuel := 10

#@simulate
func _tick(_delta: float) -> void:
	fuel -= 1
	stats.armor += 0.5
"""
const HEARS := """class_name PlacedCalls
extends SimulatedSystem

#@on_changed(health) @local
static func _hurt(old: int, now: int, p: Duel.Player) -> void:
	print(old, now, p)

#@on(Duel.Player.hit)
static func _hit(damage: int, by: Node, worn: Duel.Stats, p: Duel.Player) -> void:
	p.struck += damage if by != null and worn.armor > 0.0 else 0
"""
# What simulated code can't do with a .purr file's events and commands: a line, or a function's mark, and what it's told
const WRONG := {
	"foe.mend(3)": "PGD0071 `mend` is a command, which a player's machine sends the match: `Simulated.send_command(target.mend, [...])`",
	"foe.hit.emit(3)": "PGD0073 `Duel.hit` has 3 parameters (damage: int, by: Node, worn: Duel.Stats)",
	"Duel.hit.emit()": "PGD0073 `Duel.hit` has 3 parameters",
	"Duel.rounds.emit()": "PGD",
	"pass\n\n#@on(hit)\nfunc _hit(damage: int, by: Node, worn: Duel.Stats) -> void:\n\tleft = damage": "PGD0097 `hit` is a signal of Duel.Player, which PlacedWrong isn't. Hear each of the match with `#@on(Duel.hit)`, or a component's own in a static function of a script that extends SimulatedSystem: `#@on(Duel.Player.hit)`.",
	"pass\n\n#@on(Duel.hit)\nfunc _hit(damage: int) -> void:\n\tleft = damage": "PGD0053 `_hit` must take 3 parameters to match its signal: damage: int, by: Node, worn: Duel.Stats.",
}

var exe := ""
var source := FileAccess.get_file_as_string("res://Duel.purr")
var shared: PurrBuild.Shared
var wrong := 0


func _initialize() -> void:
	exe = OS.get_cmdline_user_args()[0]
	_check("the .purr files are read", _read(), shared.error)
	if wrong == 0:
		_scripts()
		_inspector()
		_in_3d()
		_in_2d()
		_simulated()
		_refused()
	_kept()
	print("placed components: %d wrong" % wrong)
	quit(1 if wrong > 0 else 0)


func _put(path: String, text: String) -> void:
	var f := FileAccess.open(path, FileAccess.WRITE)
	f.store_string(text)
	f.close()


func _check(what: String, right: bool, got: Variant = "") -> void:
	if not right:
		wrong += 1
		printerr("FAIL: %s: %s" % [what, got])


func _read() -> bool:
	shared = PurrBuild.Shared.new()
	return shared.prepare(exe, false)


func _component(called: String, name: String, fields := {}) -> Node:
	var node := Node.new()
	node.name = name
	node.set_script(load("res://purr.generated/%s.gd" % called))
	for field: String in fields:
		node.set(field, fields[field])
	return node


# Lowers `scripts` with `root` as the main scene
func _lower(root: Node, scripts: Array, build := PurrBuild.new()) -> PurrLower:
	var simulated := {}
	for s: Dictionary in scripts:
		simulated[s.path] = true
	for name: String in shared.components:
		simulated["res://purr.generated/%s.gd" % name] = "component"
	var scene := []
	build._walk(root, root, simulated, scene)
	var lower := PurrLower.new()
	lower.shared_types = shared.types
	lower.shared_helpers = shared.helpers
	lower.shared_components = shared.components
	lower.shared_events = shared.events
	lower.shared_without = shared.without
	lower.lower(scripts, scene, {}, "Test")
	root.free()
	return lower


func _has(what: String, lower: PurrLower, lines: Array) -> void:
	_check(what + " is lowered", lower.errors.is_empty(), lower.errors)
	for line: String in lines:
		_check("%s has `%s`" % [what, line], lower.text.contains(line), lower.text)


# A script for each, named for its component in every checkout by the same id
func _scripts() -> void:
	var space: Dictionary = load("res://Duel.purr.gd").get_script_constant_map()
	var player: Script = load("res://purr.generated/Duel.Player.gd")
	_check("`Duel.Player` is the node's script", space.get("Player") == player, space)
	_check("the node's class", player.get_global_name() == &"DuelPlayer" and player.get_base_script() == SimulatedComponent, player.get_global_name())
	_check("a component of no namespace", load("res://purr.generated/Spin.gd").get_global_name() == &"Spin")
	var id := FileAccess.get_file_as_string("res://purr.generated/Duel.Player.gd.uid")
	DirAccess.remove_absolute(ProjectSettings.globalize_path("res://purr.generated/Duel.Player.gd.uid"))
	_check("read again", _read(), shared.error)
	_check("its id is its name's", id.begins_with("uid://") and FileAccess.get_file_as_string("res://purr.generated/Duel.Player.gd.uid") == id, id)
	_check("what a node has for itself is left out", shared.without.has("Duel.Player.name"), shared.without)


func _inspector() -> void:
	var node := _component("Duel.Player", "Player")
	var listed := {}
	for p in node.get_property_list():
		if p.usage & PROPERTY_USAGE_EDITOR:
			listed[p.name] = true
	for name in ["health", "team", "target", "seen", "stats__armor", "stats__inner__small"]:
		_check("the Inspector has " + name, listed.has(name), listed.keys())
	for name in ["heard", "rounds", "stats"]:
		_check("the Inspector hasn't " + name, not listed.has(name))
	_check("what one starts as", node.health == 100 and node.team == 1 and node.get("stats__armor") == 2.0 and node.get("stats__inner__small") == 6)
	node.set("stats__inner__small", 9)
	_check("a struct's field set in the Inspector", node.stats.inner.small == 9 and node.stats.armor == 2.0, node.stats.inner.small)
	_check("...and what puts it back", node.get_script().get_property_default_value("stats__inner__small") == 6, node.get_script().get_property_default_value("stats__inner__small"))
	var groups := node.get_property_list().filter(func(p: Dictionary) -> bool: return p.usage & (PROPERTY_USAGE_GROUP | PROPERTY_USAGE_SUBGROUP) and p.hint_string.begins_with("stats"))
	_check("...in the struct's group", groups.map(func(p: Dictionary) -> String: return p.name + " " + p.hint_string) == ["Stats stats__", "Inner stats__inner__"], groups)
	# ...and saved in a scene, as the Inspector's own are
	var root := Node3D.new()
	root.add_child(node)
	node.owner = root
	var packed := PackedScene.new()
	packed.pack(root)
	var again := packed.instantiate()
	_check("a scene keeps it", again.get_node("Player").stats.inner.small == 9, again.get_node("Player").stats.inner.small)
	_check("...and none that is what it starts as, which the library may change", _saved(root, "Player").keys() == ["script", "stats__inner__small"], _saved(root, "Player"))
	again.free()
	ResourceSaver.save(packed, "res://placed_base.tscn")
	root.free()
	# One put back to its start in a scene that has this one in it is a change of it
	var outer := Node3D.new()
	var inside: Node = load("res://placed_base.tscn").instantiate(PackedScene.GEN_EDIT_STATE_INSTANCE)
	outer.add_child(inside)
	inside.owner = outer
	outer.set_editable_instance(inside, true)
	var path := str(outer.get_path_to(inside.get_node("Player")))
	_check("an instance says nothing of its own", _saved(outer, path).is_empty(), _saved(outer, path))
	inside.get_node("Player").set("stats__inner__small", 6)
	_check("...until it's put back to the start", _saved(outer, path) == {"stats__inner__small": 6}, _saved(outer, path))
	outer.free()


# What a scene's file has of one of its nodes
func _saved(root: Node, path: String) -> Dictionary:
	var packed := PackedScene.new()
	packed.pack(root)
	var state := packed.get_state()
	var out := {}
	for i in state.get_node_count():
		if state.get_node_path(i) == NodePath("./" + path):
			for k in state.get_node_property_count(i):
				out[String(state.get_node_property_name(i, k))] = state.get_node_property_value(i, k)
	return out


func _place(node: Node, name: String, under: Node, at: Variant, components: Array) -> Node:
	node.name = name
	node.position = at
	for one: Node in components:
		node.add_child(one)
	if under != null:
		under.add_child(node)
	return node


func _in_3d() -> void:
	var root := Node3D.new()
	root.name = "Main"
	var post := _place(Node3D.new(), "Post", root, Vector3(0, 1, 0), [_component("Spin", "Spin", {"speed": 0.25})])
	var player := _component("Duel.Player", "Player", {"health": 40, "team": 0, "stats__armor": 3.5, "target": post})
	var knight := _place(Node3D.new(), "Knight", root, Vector3(1, 2, 3), [player])
	player.seen.assign([post, post.get_node("Spin")])
	_place(Node3D.new(), "Arm", knight, Vector3(0, 0, 1), [_component("Spin", "Spin")])
	_place(Node3D.new(), "Scenery", root, Vector3.ZERO, [])
	var lower := _lower(root, [])
	_has("a 3D scene with no simulated script", lower, ["Transform { localPosition = float3(1.0, 2.0, 3.0)",
		"Duel.Player { health = 40, team = Duel.Team(0), stats = Duel.Stats { armor = 3.5, inner = Duel.Inner { small = 6 } }", "Spin { speed = 0.25 }",
		"node_1.Send(Godot.Links.Set0 { target = node_0, seen = [node_0, node_0] });", "Spin { speed = 1.0 }", "// Knight/Arm"])
	_check("a node goes with the one above it, for its component alone", lower.text.contains(".SetParent(") and lower.text.contains("under Knight"), lower.text)
	_check("scenery stays out of the match", not lower.text.contains("// Scenery"), lower.text)
	_check("the runner is told of each component's node", lower.components.map(func(c: Dictionary) -> String: return c.path + " " + c["class"])
		== ["Post/Spin Spin", "Knight/Player Duel.Player", "Knight/Arm/Spin Spin"], lower.components)


func _in_2d() -> void:
	var root := Node2D.new()
	root.name = "Main"
	var knight := _place(Node2D.new(), "Knight", root, Vector2(10, 20), [_component("Duel.Player", "Player")])
	_place(Sprite2D.new(), "Arm", knight, Vector2(5, 0), [_component("Spin", "Spin")])
	var lower := _lower(root, [])
	_has("a 2D scene with no simulated script", lower, ["Transform { localPosition = float3(10.0, 20.0, 0.0)", "Transform { localPosition = float3(15.0, 20.0, 0.0)",
		"Duel.Player { health = 100", "Spin { speed = 1.0 }", "under Knight"])
	_check("its places are 2D's", lower.flat_places and not lower.flat)


func _simulated() -> void:
	var fighter := {"path": "res://placed_fighter.gd", "text": FIGHTER}
	var tank := {"path": "res://placed_tank.gd", "text": TANK}
	var calls := {"path": "res://placed_calls.gd", "text": HEARS}
	for s: Dictionary in [fighter, tank, calls]:
		_put(s.path, s.text)
	var root := Node3D.new()
	root.name = "Main"
	var post := _place(Node3D.new(), "Post", root, Vector3.ZERO, [_component("Duel.Player", "Player")])
	var own := Node3D.new()
	own.set_script(load(fighter.path))
	own.foe = post.get_node("Player")
	_place(own, "Fighter", root, Vector3.ZERO, [])
	var its := Node.new()
	its.name = "Tank"
	its.set_script(load(tank.path))
	its.fuel = 33
	its.set("stats__armor", 7.0)
	_place(Node3D.new(), "Yard", root, Vector3.ZERO, [its])
	var lower := _lower(root, [fighter, tank, calls])
	_has("simulated code that uses one", lower, [
		"placedFighter.living = Duel.Alive(world.Get<Duel.Player>(placedFighter.foe)) && world.Has<Duel.Player>(placedFighter.foe);",
		"Godot.Shared_Duel_Harden(world, placedFighter.foe, 1.5);", "Godot.CountDuel_Player(everyDuel_Player)",
		"world.Edit<Duel.Player>(given_p, edited_p) { Duel.Harden(edited_p, given_by); }",
		"world.Edit<Duel.Player>(given_p, edited_p) { result = Duel.Heal(edited_p, given_by, given_side); }",
		"world.Edit<Duel.Player>(placedFighter.foe, edited) { edited.health -= 1; }", "edited.stats.armor += 1.0;", "query (with Duel.Player) everyDuel_Player",
		"system PlacedTank__tick(mut PlacedTank placedTank, mut Duel.Player duel_Player)", "duel_Player.stats.armor += 0.5;",
		"Duel.Player { health = 100, team = Duel.Team(1), stats = Duel.Stats { armor = 7.0", "PlacedTank { fuel = 33 }",
		"local event(Changed<Duel.Player.health> heard) PurrEmbed_Changed_Duel_Player_health_PlacedCalls(with Duel.Player)",
		"placedFighter.foe.Send(Duel.Hit { damage = placedFighter.left, by = this, worn = world.Get<Duel.Player>(placedFighter.foe).stats });",
		"\n    Send(Duel.RoundOver { number = 4, scores = [placedFighter.left] });", "[Each]\nevent(Duel.RoundOver e) PlacedFighter__on_over(mut PlacedFighter placedFighter)",
		"event(Duel.Hit e) PlacedCalls__hit("])
	_check("the match has the .purr events already", not lower.text.contains("event Hit") and not lower.text.contains("event Duel"), lower.text)
	# What the runner gives this machine's code for an entity: the component, not the node it's under
	var shown := lower.data.shown(lower.nobody)
	_check("a field, a list and a signal's value hold the component", shown.held.get(fighter.path) == {"foe": "Entity:Duel.Player", "all": "Array[Entity:Duel.Player]"}
		and shown.signals.get("struck") == {"0": "Entity:Duel.Player", "1": "Duel.Stats"}, shown)
	_check("...found by its script", shown.classes.get("Entity:Duel.Player") == {"path": "res://purr.generated/Duel.Player.gd", "name": ""}
		and shown.classes.get("Duel.Stats") == {"path": "res://Duel.purr.gd", "name": "Stats"}, shown)
	for s: Dictionary in [fighter, tank, calls]:
		DirAccess.remove_absolute(ProjectSettings.globalize_path(s.path))


func _refused() -> void:
	for line: String in WRONG:
		var its := _lower(Node3D.new(), [{"path": "res://placed_wrong.gd", "text": "class_name PlacedWrong\nextends SimulatedIdentity\n\n@export var foe: Duel.Player\nvar left := 0\n\n#@simulate\nfunc _tick(_delta: float) -> void:\n\t" + line + "\n"}])
		_check("`%s` is refused" % line, its.errors.size() == 1 and ("%s %s" % [its.errors[0].code, its.errors[0].message]).begins_with(WRONG[line]), its.errors)
	var root := Node3D.new()
	root.name = "Main"
	var menu := Node.new()
	menu.name = "Menu"
	menu.add_child(_component("Duel.Player", "Player"))
	root.add_child(menu)
	var build := PurrBuild.new()
	_lower(root, [], build)
	_check("one under a node with no place is said", build.diagnostics.size() == 1 and build.diagnostics[0].message.contains("Menu/Player (DuelPlayer"), build.diagnostics)


# What purr wrote goes with its component, and a file of the project's own is let be
func _kept() -> void:
	_put("res://purr.generated/mine.gd", "extends Node\n")
	_put("res://Duel.purr", source.replace("component Player", "component Fighter").replace("Player p", "Fighter p"))
	_check("read with another name", _read(), shared.error)
	_check("the script of a renamed one", Array(DirAccess.get_files_at("res://purr.generated")) == ["Duel.Fighter.gd", "Duel.Fighter.gd.uid", "Duel.Shield.gd", "Duel.Shield.gd.uid", "Spin.gd", "Spin.gd.uid", "mine.gd"],
		DirAccess.get_files_at("res://purr.generated"))
	_put("res://purr.generated/Duel.Player.gd", "extends Node\n")
	_put("res://Duel.purr", source)
	_check("one in the way is said, and kept", not _read() and shared.error.contains("Purr: move res://purr.generated/Duel.Player.gd")
		and FileAccess.get_file_as_string("res://purr.generated/Duel.Player.gd") == "extends Node\n", shared.error)
	for path in ["res://Duel.purr", "res://Spin.purr", "res://purr.generated/mine.gd", "res://purr.generated/Duel.Player.gd"]:
		DirAccess.remove_absolute(ProjectSettings.globalize_path(path))
	_check("read with none", _read(), shared.error)
	_check("the folder goes with the last", not DirAccess.dir_exists_absolute(ProjectSettings.globalize_path("res://purr.generated")))
