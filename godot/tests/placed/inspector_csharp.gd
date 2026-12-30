## The Inspector of a .purr component's node in a C# game: what it lists, starts as, takes, saves and puts
## back, as tests/placed_cases.gd has of a GDScript game's
##   godot --headless --path <project> --script res://tests/placed/inspector_csharp.gd
extends SceneTree

var duel: Script = load("res://purr.generated/Duel/DuelPlayer.cs")
var kinds: Script = load("res://purr.generated/Kinds.cs")
var wrong := 0


func _initialize() -> void:
	_fields()
	_kinds()
	_nodes()
	_scenes()
	print("the Inspector of C# nodes of .purr components: %d wrong" % wrong)
	quit(1 if wrong > 0 else 0)


func _check(what: String, right: bool, got: Variant = "") -> void:
	if not right:
		wrong += 1
		printerr("FAIL: %s: %s" % [what, got])


func _component(script: Script, name: String) -> Node:
	var node: Node = script.new()
	node.name = name
	return node


func _listed(node: Node) -> Dictionary:
	var out := {}
	for p in node.get_property_list():
		if p.usage & PROPERTY_USAGE_EDITOR:
			out[p.name] = p
	return out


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


func _fields() -> void:
	var node := _component(duel, "Player")
	var listed := _listed(node)
	for name in ["health", "team", "target_", "seen_", "stats__armor", "stats__inner__small"]:
		_check("the Inspector has " + name, listed.has(name), listed.keys())
	for name in ["heard", "rounds", "stats", "target", "seen", "_stats__armor"]:
		_check("the Inspector hasn't " + name, not listed.has(name))
	_check("what one starts as", node.health == 100 and node.team == 1 and node.get("stats__armor") == 2.0 and node.get("stats__inner__small") == 6)
	node.set("stats__inner__small", 9)
	node.set("stats__armor", 3.5)
	_check("a struct's fields set in the Inspector, each beside the other", node.get("stats__inner__small") == 9 and node.get("stats__armor") == 3.5, node.get("stats__armor"))
	_check("...and what puts one back", duel.get_property_default_value("stats__inner__small") == 6 and duel.get_property_default_value("stats__armor") == 2.0,
		[duel.get_property_default_value("stats__inner__small"), duel.get_property_default_value("stats__armor")])
	var groups := node.get_property_list().filter(func(p: Dictionary) -> bool: return p.usage & (PROPERTY_USAGE_GROUP | PROPERTY_USAGE_SUBGROUP) and p.hint_string.begins_with("stats"))
	_check("...in the struct's group", groups.map(func(p: Dictionary) -> String: return p.name + " " + p.hint_string) == ["Stats stats__", "Inner stats__inner__"], groups)
	# A class under one lists them too
	var tank := _component(load("res://tests/placed/PlacedTank.cs"), "Tank")
	listed = _listed(tank)
	_check("a script that is one and more", listed.has("Fuel") and listed.has("health") and listed.has("stats__armor") and listed.has("target_"), listed.keys())
	tank.free()
	node.free()


func _kinds() -> void:
	var node := _component(kinds, "Kinds")
	var listed := _listed(node)
	_check("a map, a player and a list as Godot's own", listed.worth_.type == TYPE_DICTIONARY and listed.captain_.type == TYPE_INT and listed.hits_.type == TYPE_ARRAY
		and listed.worth_.hint == PROPERTY_HINT_TYPE_STRING and listed.worth_.hint_string == "2/2:Red,Blue;2/0:" and listed.hits_.hint_string == "2/0:", listed)
	_check("what they start as", node.get("worth_") == {} and node.get("captain_") == 0 and node.get("hits_") == [] and node.tint == Color(1, 0.5, 0)
		and node.cell == Vector2i(1, 2) and node.said == "hi", [node.get("worth_"), node.get("captain_"), node.get("hits_")])
	var set := {"worth_": {1: 40}, "captain_": 2, "hits_": [3, 4], "tint": Color.RED, "cell": Vector2i(5, 6), "said": "you"}
	for name: String in set:
		node.set(name, set[name])
	var root := Node3D.new()
	root.add_child(node)
	node.owner = root
	var saved := _saved(root, "Kinds")
	saved.erase("script")
	_check("each is saved as it's set", saved == set, saved)
	var packed := PackedScene.new()
	packed.pack(root)
	var again := packed.instantiate()
	for name: String in set:
		_check("...and read again: " + name, again.get_node("Kinds").get(name) == set[name], again.get_node("Kinds").get(name))
	again.free()
	root.free()


# An Entity is a node of the scene
func _nodes() -> void:
	var root := Node3D.new()
	var post := Node3D.new()
	post.name = "Post"
	var node := _component(duel, "Player")
	for one: Node in [post, node]:
		root.add_child(one)
		one.owner = root
	node.set("target_", post)
	node.set("seen_", [post, null])
	_check("an Entity is a node", node.get("target_") == post and node.get("seen_") == [post, null], [node.get("target_"), node.get("seen_")])
	var packed := PackedScene.new()
	packed.pack(root)
	ResourceSaver.save(packed, "res://placed_nodes.tscn")
	var again: Node = load("res://placed_nodes.tscn").instantiate()
	var seen: Array = again.get_node("Player").get("seen_")
	_check("...in the scene's file too", again.get_node("Player").get("target_") == again.get_node("Post") and seen.size() == 2 and seen[0] == again.get_node("Post") and seen[1] == null,
		FileAccess.get_file_as_string("res://placed_nodes.tscn"))
	again.free()
	root.free()
	DirAccess.remove_absolute(ProjectSettings.globalize_path("res://placed_nodes.tscn"))


func _scenes() -> void:
	var root := Node3D.new()
	var node := _component(duel, "Player")
	root.add_child(node)
	node.owner = root
	_check("nothing is saved of one that was only placed", _saved(root, "Player").keys() == ["script"], _saved(root, "Player"))
	node.set("stats__inner__small", 9)
	_check("a scene keeps what was set, and none that is what it starts as", _saved(root, "Player").keys() == ["script", "stats__inner__small"], _saved(root, "Player"))
	var packed := PackedScene.new()
	packed.pack(root)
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
	DirAccess.remove_absolute(ProjectSettings.globalize_path("res://placed_base.tscn"))
