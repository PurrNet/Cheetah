## Tests off-thread `PurrBuild.invoke_purr` (async editor save/hot-reload), and what a C# game's 2D bodies are written as
## (_body, _beside): Godot's nodes made here, the same as a GDScript game's
## (physics2d_cases.gd has each kind of shape and setting), and a SimulatedComponent child's component on its parent's
## entity, or refused where the match has none (PurrBuildCSharp._read_scene).
extends SceneTree

var _failed := 0


func _initialize() -> void:
	var th := Thread.new()
	var exe := OS.get_executable_path()
	th.start(func() -> Dictionary: return PurrBuild.invoke_purr(exe, PackedStringArray(["--version"])))
	var res: Dictionary = th.wait_to_finish()
	if int(res.get("code", -1)) != 0 or str(res.get("output", "")).strip_edges() == "":
		printerr("FAIL: PurrBuild.invoke_purr on Thread failed: %s" % str(res))
		quit(1)
		return
	print("ok: off-thread PurrBuild.invoke_purr")
	_bodies_2d()
	_cargo_2d()
	_contact_scenery()
	_time_scale()
	_decks_3d()
	_shapes_3d()
	_big_meshes()
	_six_dof()
	_joint_goes_with()
	_one_tree_of_two()
	_spawned_pin()
	_joints_refused()
	_mirrored()
	_scaled_2d()
	_links_kept()
	_floating_character()
	_levels()
	_components()
	_purr_components()
	_keeps()
	_owners()
	_leaves()
	_own_levels()
	_slots()
	_exported_parents()
	_cars()
	_pedals()
	_player_spawners()
	_put_under()
	_frozen_root()
	_plain_roots()
	_plain_places()
	_speeds_3d()
	_settings_3d()
	_scene_pose()
	_spawned_body()
	_rigid_bodies()
	_values_of_scenes()
	_text_lines()
	_lowest_numbers()
	_doubles()
	_assembly_named()
	_static_physics()
	_filters()
	_followed()
	_tick_rate()
	_settings_in_code()
	_baked_ground()
	_nodes_by_path()
	_ground_where_others_move()
	_agents()
	_obstacles()
	_nav_links()
	_tile_layers()
	_said_once()
	_own_rays()
	quit(1 if _failed > 0 else 0)


# NavigationRegion3Ds, which navigation_cases.gd has every kind of, in a C# game: the main scene's own, there before anything of
# it is spawned; one under a body that moves; and one in a scene code makes, whose root the code spawned
func _baked_ground() -> void:
	var region := func(name: String) -> NavigationRegion3D:
		var one := NavigationRegion3D.new()
		one.name = name
		one.navigation_mesh = NavigationMesh.new()
		one.navigation_mesh.vertices = PackedVector3Array([Vector3.ZERO, Vector3(2, 0, 0), Vector3(2, 0, 2), Vector3(0, 0, 2)])
		one.navigation_mesh.add_polygon(PackedInt32Array([0, 1, 2, 3]))
		return one
	var root := Node3D.new()
	root.add_child(region.call("Ground"))
	var ferry := AnimatableBody3D.new()
	ferry.name = "Ferry"
	_shape_3d(ferry, BoxShape3D.new())
	ferry.add_child(region.call("Deck"))
	root.add_child(ferry)
	var raft := RigidBody3D.new()
	_shape_3d(raft, BoxShape3D.new())
	raft.add_child(region.call("Deck"))
	var bake := PurrBuildCSharp.new()
	var nodes := []
	var moves := PurrLowerCarried.moves("")
	var main := PurrLower.main_scene_path()
	bake._read_scene(root, {}, {}, [], nodes, [], [])
	bake._navigation = PurrBuildNavigation.new()
	bake._navigation.asked = true
	bake._navigation.read(root, main, PurrBuild._world_of)
	bake._navigation.read(raft, "res://raft.tscn", PurrBuild._world_of)
	bake._link_rays(root, nodes, [], main)
	bake._settle(nodes, [], {}, moves, main)
	bake._navigation.settle(main, nodes)
	bake._navigation.settle("res://raft.tscn", [], {"class": "Raft", "chain_comps": []})
	var made := _made("res://raft.tscn", false, {"class": "Raft", "body": {"type": "Dynamic", "shapes": []}, "root": {"class": "Raft", "chain_comps": []}})
	var purr := bake._emit_scene_purr("component GodotScene { int scene; }\n", nodes, [], [], [made], [], "3d")
	var row := func(key: String) -> String: return "Navigation.Surfaces { all = [Navigation.Surface { baked = Navigation.Baked.%s }] }" % PurrBuildNavigation._name(key)
	_check("baked ground: the scene's own, before what it spawns", purr.contains("this.Add(%s)" % row.call(main + "|"))
		and purr.find(row.call(main + "|")) < purr.find("Spawn("), purr)
	_check("baked ground: a moving body's", purr.contains("%s, GodotSource" % row.call(main + "|Ferry")), purr)
	var at := purr.find("prefab Scene_raft ")
	_check("baked ground: a made scene's root's, a body given a Transform", at > 0 and purr.find("        Transform { localPosition = float3(0.0, 0.0, 0.0)", at) > at
		and purr.find("        %s;" % row.call("res://raft.tscn|made|."), at) > at and purr.find("Godot.BodyStands;", at) > at and purr.contains("Godot_FollowBody"), purr)
	# What the game's code asks is held to its ground where a node of the match has the class, and anyone's is told apart
	var at_home := OS.get_user_data_dir().path_join("case_navigation_%d" % OS.get_process_id())
	DirAccess.make_dir_recursive_absolute(at_home)
	var asks := [["Guard", 3], ["Absent", 4], [null, 5]].map(func(one: Array) -> Dictionary:
		return {"agent": "", "said": "Navigation.FindPath", "file": "Guard.cs", "line": one[1], "class": one[0]})
	bake._write_navigation({"navigation": asks}, at_home.path_join("scene.purr"), {"Guard": true})
	var file := at_home.path_join(PurrBuildNavigation.FILE)
	var written: Dictionary = JSON.parse_string(FileAccess.get_file_as_string(file)).navmeshes
	var places := FileAccess.get_file_as_string(file + ".map").split("\n")
	_check("baked ground: asked by the match's classes and by anyone", written.asks.size() == 2 and not written.asks[0].anyone and written.asks[1].anyone
		and places.size() == 2 and places[0].ends_with("Guard.cs\t3\t1") and places[1].ends_with("Guard.cs\t5\t1"), "%s %s" % [written.asks, places])
	for left: String in [file, file + ".map", at_home]:
		DirAccess.remove_absolute(left)
	bake._navigation.asked = false
	_check("baked ground: none where no code asks", not bake._emit_scene_purr("", nodes, [], [], [], [], "3d").contains("Navigation"), "")
	var adds := PurrLowerCarried.moves("event(EarlySpawned) A_Go(with A)\n{\n    Entity<B> made = Spawn(B, GodotScene { scene = 0 });\n    Godot.PutUnder(world, made, world.Parent(this));\n}\n")
	var puts := PurrLowerCarried.moves("event(EarlySpawned) A_Go(A a)\n{\n    Entity<B> made = Spawn(B, GodotScene { scene = 0 });\n    a.held.SetParent(made, false);\n}\n")
	var others := func(moves: Dictionary) -> bool: return moves.moved != PurrLowerCarried.nobody()
	_check("a node put under another as it's made moves no other", adds.under and not others.call(adds) and others.call(puts), "%s %s" % [adds, puts])
	var start := "event(EarlySpawned) A_Go(A a, mut World world)\n{\n    Entity<B> made = Spawn(B, GodotScene { scene = 0 });\n    a.held = made;\n"
	var placing := PurrLowerCarried.moves(start + "    world.Edit<Box3D.Body>(made, purrEd)\n    {\n    }\n    Godot.SetPositionOf(world, made, float3(0));\n    made.SetParent(world.Parent(this), false);\n}\n")
	var later := PurrLowerCarried.moves(start + "}\n\nsystem B_Go(A a, mut World world)\n{\n    world.Edit<Transform>(made, purrEd) { }\n}\n")
	var given := PurrLowerCarried.moves(start + "    made = b.held;\n    Godot.SetPositionOf(world, made, float3(0));\n}\n")
	var spawns := "system B_Go(mut B b, mut World world)\n{\n    if (b.held == default)\n    {\n        b.held = Spawn(b.scene);\n%s    }\n%s}\n"
	var puts_it := "    world.Edit<Transform>(b.held, purrEd) { }\n    b.held.SetParent(world.Parent(this), false);\n"
	var in_field := PurrLowerCarried.moves(spawns % [puts_it.indent("    "), ""])
	var past := PurrLowerCarried.moves(spawns % ["", puts_it])
	var maybe := PurrLowerCarried.moves("system B_Go(mut B b, mut World world)\n{\n    if (b.on) b.held = Spawn(b.scene);\n%s}\n" % puts_it)
	var called := PurrLowerCarried.moves(spawns % ["        Swap(b, a);\n" + puts_it.indent("    "), ""])
	var flat := PurrLowerCarried.moves("system B_Go(A a, mut World world)\n{\n    Godot.SetLocalPositionOf2D(world, a.held, float2(0));\n}\n")
	var waited := PurrLowerCarried.moves(start + "    while (true)\n    {\n        Godot.SetPositionOf(world, made, float3(0));\n        await Tick();\n    }\n}\n")
	var under := PurrLowerCarried.moves("system B_Go(B b, mut World world)\n{\n    var made__ent = GodotScenes.SpawnB(0);\n    Godot.PutUnder(world, made__ent, a.held);\n}\n")
	var other := PurrLowerCarried.moves(start + "    foreach (var made in rows)\n    {\n        Godot.SetPositionOf(world, made.entity, float3(0));\n    }\n}\n")
	_check("...nor does one placed on any line of the code that made it", not others.call(placing) and others.call(later) and others.call(given) and others.call(flat) and others.call(waited)
		and not others.call(under) and not under.gives and under.under and others.call(other), "%s %s %s %s %s %s %s" % [placing, later, given, flat, waited, under, other])
	_check("...one in a field too, up to the end of the block that made it, or a call that may give the field another", not others.call(in_field) and not in_field.gives and in_field.under
		and others.call(past) and past.gives and others.call(maybe) and others.call(called), "%s %s %s %s" % [in_field, past, maybe, called])
	bake._navigation = PurrBuildNavigation.new()
	root.free()
	raft.free()


# Nodes that code finds by their paths (PurrLowerNode): from the script's own, in its component's fields, and from the scene's
# root, in GodotReached
func _nodes_by_path() -> void:
	var root := Node3D.new()
	for name: String in ["Lever", "Door", "Mark", "Other"]:
		var node := Node3D.new()
		node.name = name
		root.add_child(node)
	root.get_node("Lever").set_script(_script("res://Lever.cs", "extends Node3D\n"))
	var find := func(name: String, path: String, maybe := false) -> Dictionary: return {"name": name, "path": path, "file": "Lever.cs", "line": 5, "type": "Node3D", "maybe": maybe}
	var lever := {"name": "Lever", "file": "Lever.cs", "requires": [], "fields": [], "found": [find.call("godot_node_0", "../Door"), find.call("godot_node_1", "../Nobody")]}
	var bake := PurrBuildCSharp.new()
	PurrBuildCSharp._reached = [{"path": "Mark", "file": "Lever.cs", "line": 6, "type": "Node3D"}]
	var nodes := []
	var main := PurrLower.main_scene_path()
	bake._read_scene(root, {"res://lever.cs": lever}, {"Lever": lever}, [], nodes, [], [])
	bake._settle(nodes, [], {}, PurrLowerCarried.moves(""), main)
	bake._navigation = PurrBuildNavigation.new()
	var purr := bake._emit_scene_purr("component Lever\n{\n    Entity godot_node_0;\n    Entity godot_node_1;\n}\n", nodes, [], [], [], [], "3d")
	_check("a node found by its path is in the match, and no other", purr.contains("// Door") and purr.contains("// Mark") and not purr.contains("// Other"), purr)
	_check("...its script's, and the scene's root's", purr.contains("godot_node_0 = node_1") and purr.contains("reached.at_Mark = default;") and purr.contains("reached.at_Mark = node_2;"), purr)
	bake._link_rays(root, nodes, [], main)
	_check("...and a path that names none is said", bake.diagnostics.any(func(d: Dictionary) -> bool: return d.code == "PGC0209" and d.line == 5 and "`GetNode(\"../Nobody\")` names no node in" in d.message), str(bake.diagnostics))
	PurrBuildCSharp._reached = []
	root.free()


# A region stays part of the ground around it, though code moves other nodes, as a GDScript game's does (navigation_cases.gd): it
# goes with those the Purr names by their field or their class, in a namespace too, or with any where it doesn't tell which
func _ground_where_others_move() -> void:
	var game := "namespace Game\n{\n    component Crate\n    {\n        int Pushes;\n    }\n\n    component Lever\n    {\n        Entity Way;\n        Entity Door;\n        Entity House;\n        List<Entity> Walls;\n        Entity<Crate> Load;\n        Entity Spare;\n    }\n\n" \
		+ "    [Tick]\n    system Lever_Run(mut Lever lever, mut World world, query (with Crate) everyCrate)\n    {\n        %s\n    }\n}\n"
	var up := "world.Edit<Transform>(%s, purrEd) { purrEd.localPosition += float3(0, 1, 0); }"
	var root := Node3D.new()
	var nodes := {}
	for name: String in ["Way", "Door", "House", "Wall", "Load", "Crate", "Spare", "Lever"]:
		var node := NavigationRegion3D.new() if name == "Way" else Node3D.new()
		nodes[name] = node
		node.name = name
		root.add_child(node)
		var ground: Node = node if name == "Way" else NavigationRegion3D.new() if name in ["House", "Load", "Crate"] else null
		if ground != null:
			ground.navigation_mesh = NavigationMesh.new()
			ground.navigation_mesh.vertices = PackedVector3Array([Vector3.ZERO, Vector3(2, 0, 0), Vector3(2, 0, 2), Vector3(0, 0, 2)])
			ground.navigation_mesh.add_polygon(PackedInt32Array([0, 1, 2, 3]))
		if ground != null and ground != node:
			node.add_child(ground)
	var crate_script := _script("res://Crate.cs", "extends Node3D\n")
	for name: String in ["Load", "Crate"]:
		nodes[name].set_script(crate_script)
	nodes.Lever.set_script(_script("res://Lever.cs", "extends Node3D\n@export var Way: Node3D\n@export var Door: Node3D\n@export var House: Node3D\n@export var Walls: Array[Node]\n@export var Load: Node3D\n@export var Spare: Node3D\n"))
	for field: String in ["Way", "Door", "House", "Load", "Spare"]:
		nodes.Lever.set(field, nodes[field])
	nodes.Lever.Walls = [nodes.Wall] as Array[Node]
	var fields := ["Way", "Door", "House", "Load", "Spare", "Walls"].map(func(field: String) -> Dictionary: return {"name": field, "kind": "state", "serialized": true, "shape": 1 if field == "Walls" else 0})
	var by_path := {"res://lever.cs": {"name": "Game.Lever", "file": "Lever.cs", "requires": [], "fields": fields}, "res://crate.cs": {"name": "Game.Crate", "file": "Crate.cs", "requires": [], "fields": []}}
	var by_name := {"Game.Lever": by_path["res://lever.cs"], "Game.Crate": by_path["res://crate.cs"]}
	var main := PurrLower.main_scene_path()
	for case: Array in [
			[up % "lever.Door", []],
			["lever.Door.SetParent(lever.House);\n        lever.Door.Destroy();", []],
			["Entity one = lever.Door;\n        Godot.SetRotationOf(world, one, quaternion.identity);", []],
			["foreach (var wall in lever.Walls)\n        {\n            %s\n        }\n        %s" % [up % "wall", up % "lever.Walls[0]"], []],
			[up % "lever.Load", ["Load"]],
			["Entity<Crate> one = lever.Load;\n        one.Destroy();", []],
			["foreach (var crate in everyCrate)\n        {\n            %s\n        }" % up % "crate.entity", ["Load", "Crate"]],
			["Crate_Lift() at lever.Load;\n    }\n\n    void Crate_Lift() given (mut Transform transform)\n    {\n        transform.localPosition += float3(0, 1, 0);", ["Load", "Crate"]],
			[up % "lever.House", ["House"]],
			["lever.House.Destroy();", []],
			[up % "lever.Way", ["Way"]],
			["%s\n        lever.Spare = lever.House;" % up % "lever.Spare", ["Way", "House", "Load", "Crate"]],
			["Lever_Raise(lever.House);\n    }\n\n    void Lever_Raise(Entity node) given (mut World world)\n    {\n        %s" % up % "node", ["Way", "House", "Load", "Crate"]]]:
		var bake := PurrBuildCSharp.new()
		var found := []
		bake._read_scene(root, by_path, by_name, [{"form": "entity"}, {"form": "list", "of": 0}], found, [], [])
		bake._navigation = PurrBuildNavigation.new()
		bake._navigation.asked = true
		bake._navigation.classes_on = PurrBuildCSharp._classes_on
		bake._navigation.links_on = PurrBuildCSharp._links_on
		bake._navigation.moves = PurrLowerCarried.moves(game % case[0])
		bake._navigation.read(root, main, PurrBuild._world_of)
		bake._link_rays(root, found, [], main)
		bake._settle(found, [], {}, bake._navigation.moves, main)
		bake._navigation.settle(main, found)
		var apart: Array = bake._navigation._of.keys().map(func(key: String) -> String: return key.trim_prefix(main + "|"))
		_check("ground where code does `%s`" % case[0].c_escape(), apart.size() == case[1].size() + (0 if case[1].size() == 4 else 1) and case[1].all(func(name: String) -> bool: return name in apart), str(apart))
	root.free()


# PurrNavigationAgent3Ds in a C# game: a node's, one of a scene code makes, and one a field holds, which is the entity of the node
# it's under; and what's wrong with the others is said
func _agents() -> void:
	var here := "res://addons/purr/csharp/PurrNavigationAgent3D.cs"
	var script := _script(here, "extends Node\nvar PathDesiredDistance := 1.0\nvar NavigationLayers := 1\n")
	var under := func(node: Node, its: Script, name := "PurrNavigationAgent3D") -> Node:
		var agent := Node.new()
		agent.name = name
		agent.set_script(its)
		node.add_child(agent)
		return agent
	var root := Node3D.new()
	var dog_script := _script("res://Dog.cs", "extends Node3D\nvar Lead: Node\n")
	var sheep_script := _script("res://Sheep.cs", "extends Node3D\n")
	for name in ["Dog", "Sheep", "Lost", "Wrong"]:
		var node := Node3D.new()
		node.name = name
		node.set_script(dog_script if name == "Dog" else sheep_script)
		root.add_child(node)
	var agent: Node = under.call(root.get_node("Sheep"), script)
	agent.PathDesiredDistance = 0.5
	agent.NavigationLayers = 0x80000001
	root.get_node("Dog").Lead = agent
	under.call(root.get_node("Wrong"), load("res://addons/purr/runtime/purr_navigation_agent_3d.gd"))
	var pup := Node3D.new()
	pup.set_script(sheep_script)
	under.call(pup, script)
	var sheep := {"name": "Sheep", "file": "Sheep.cs", "fields": [], "requires": ["Navigation.Follower"]}
	var dog := {"name": "Dog", "file": "Dog.cs", "requires": [], "fields": [{"name": "Lead", "kind": "state", "serialized": true, "shape": 0}]}
	var by_path := {"res://sheep.cs": sheep, "res://dog.cs": dog}
	var by_name := {"Sheep": sheep, "Dog": dog}
	var main := PurrLower.main_scene_path()
	var bake := PurrBuildCSharp.new()
	bake._navigation = PurrBuildNavigation.new()
	bake._navigation.walks = true
	bake._navigation.asked = true
	bake._navigation.classes_on = PurrBuildCSharp._classes_on
	bake._navigation.askers = {"Sheep": "whose code uses its PurrNavigationAgent3D"}
	bake._navigation.read(root, main, PurrBuild._world_of)
	bake._navigation.read(pup, "res://pup.tscn", PurrBuild._world_of)
	var nodes := []
	bake._read_scene(root, by_path, by_name, [{"form": "entity"}], nodes, [], [])
	bake._navigation.settle(main, nodes)
	var its_root := {"class": "Sheep", "chain_comps": [{"class": "Sheep", "fields": {}, "links": {}, "requires": []}]}
	bake._navigation.settle("res://pup.tscn", [], its_root)
	var made := _made("res://pup.tscn", false, {"class": "Sheep", "root": its_root})
	var purr := bake._emit_scene_purr("component GodotScene { int scene; }\ncomponent Dog\n{\n    Entity<Navigation.Follower> Lead;\n}\n", nodes, [], [], [made], [], "none")
	_check("an agent is a component of the node it's under, with its settings",
		purr.contains("Navigation.Follower { way = Navigation.Walker { mask = %d }, pathDesired = 0.5 }" % (0x80000001 - 0x100000000)), purr)
	var at := purr.find("prefab Scene_pup ")
	_check("a scene code makes has its root's agent", at > 0 and purr.find("        Navigation.Follower { way = Navigation.Walker { mask = 1 } };", at) > at, purr)
	var dog_at: Dictionary = nodes.filter(func(n: Dictionary) -> bool: return n.path == "Dog")[0]
	_check("a field's agent is the entity of the node it's under", dog_at.chain_comps[0].links == {"Lead": "Sheep"}, str(dog_at.chain_comps))
	var said := bake._navigation.problems(true).map(func(d: Dictionary) -> String: return "%s %s %s" % [d.severity, d.code, d.message])
	_check("one that's missing and one of GDScript's: each said, with what to do", said.size() == 2
		and said[0].begins_with("error PGC0097 Lost has the class Sheep, whose code uses its PurrNavigationAgent3D, and none is right under it")
		and said[1].begins_with("error PGC0097 Wrong/PurrNavigationAgent3D has the script res://addons/purr/runtime/purr_navigation_agent_3d.gd, which this game's C# can't use. Attach %s" % here), "\n".join(said))
	# How a node goes, which its code says or hears: held to the classes on the node, base classes too
	var on: Array = bake._navigation._on.values().filter(func(classes: Array) -> bool: return "Sheep" in classes)
	_check("the classes on a node with an agent", on.size() == 3, str(bake._navigation._on))
	var unheard := func(says: Array) -> Array:
		bake._navigation.velocities = PurrBuildCSharp._velocities({"agent_velocities": says.map(func(one: Array) -> Dictionary:
			return {"does": one[0], "classes": [one[1]], "name": one[2], "sure": true, "file": "Sheep.cs", "line": 12.0, "col": 9.0})})
		return bake._navigation.problems(true).slice(2)
	var wants: Array = unheard.call([["wants", "Sheep", ""]])
	_check("how it wants to go, where nothing hears how it's to: said once, at the line", wants.size() == 1 and wants[0].severity == "error" and wants[0].code == "PGC0097"
		and wants[0].file == "res://Sheep.cs" and wants[0].line == 12 and wants[0].message.contains("`[On<Events.VelocityComputed>] void Safe(Events.VelocityComputed e)`"), str(wants))
	var hears: Array = unheard.call([["hears", "Sheep", "Safe"]])
	_check("...and a method nothing runs", hears.size() == 1 and hears[0].severity == "warning" and hears[0].message.begins_with("Nothing runs `Safe`: no simulated code"), str(hears))
	_check("...and neither, of both or of another class", unheard.call([["wants", "Sheep", ""], ["hears", "Sheep", "Safe"]]).is_empty() and unheard.call([["wants", "Dog", ""]]).is_empty(), "")
	bake._navigation = PurrBuildNavigation.new()
	root.free()
	pup.free()


# NavigationObstacle3Ds in a C# game: one its class finds by its path beside a region, those of a list, one no code names, and
# one of a scene code makes. A path that finds another node is said at its line
func _obstacles() -> void:
	var obstacle := func(name: String, settings: Dictionary) -> NavigationObstacle3D:
		var one := NavigationObstacle3D.new()
		one.name = name
		for setting: String in settings:
			one.set(setting, settings[setting])
		return one
	var root := Node3D.new()
	var way := NavigationRegion3D.new()
	way.name = "Way"
	way.enabled = false
	way.navigation_mesh = NavigationMesh.new()
	way.navigation_mesh.vertices = PackedVector3Array([Vector3.ZERO, Vector3(2, 0, 0), Vector3(2, 0, 2), Vector3(0, 0, 2)])
	way.navigation_mesh.add_polygon(PackedInt32Array([0, 1, 2, 3]))
	root.add_child(way)
	var door := Node3D.new()
	door.name = "Door"
	door.set_script(_script("res://Door.cs", "extends Node3D\n@export var Walls: Array[Node]\n# GetNode<NavigationRegion3D>(\"../Way\").Enabled = true;\n"))
	root.add_child(door)
	door.add_child(obstacle.call("Wall", {"radius": 1.0, "affect_navigation_mesh": true}))
	var frame: NavigationObstacle3D = obstacle.call("Frame", {})   # (of no size, so in nobody's way)
	door.add_child(frame)
	var sill := StaticBody3D.new()
	sill.name = "Sill"
	sill.add_child(CollisionShape3D.new())
	sill.get_child(0).shape = BoxShape3D.new()
	frame.add_child(sill)
	var post: NavigationObstacle3D = obstacle.call("Post", {"radius": 0.5, "velocity": Vector3.RIGHT})
	root.add_child(post)
	door.Walls = [post, null] as Array[Node]
	var crate: NavigationObstacle3D = obstacle.call("Crate", {"vertices": PackedVector3Array([Vector3.ZERO, Vector3(2, 0, 0), Vector3(2, 0, 1)]), "affect_navigation_mesh": true, "carve_navigation_mesh": true})
	crate.position = Vector3(3, 0, 0)
	root.add_child(crate)
	var made_root := Node3D.new()
	made_root.set_script(_script("res://Crate.cs", "extends Node3D\n# GetNode<NavigationRegion3D>(\"Deck\")\n"))
	made_root.add_child(obstacle.call("Load", {"radius": 0.75, "affect_navigation_mesh": true}))
	var deck := way.duplicate() as NavigationRegion3D
	deck.name = "Deck"
	made_root.add_child(deck)
	var by_path := {"res://door.cs": {"name": "Door", "file": "Door.cs", "requires": [], "fields": [{"name": "Walls", "kind": "state", "serialized": true, "shape": 0}],
		"rays": [{"name": "godot_obstacle_0", "path": "Wall", "file": "Door.cs", "line": 9, "type": "NavigationObstacle3D"}, {"name": "godot_region_0", "path": "../Way", "file": "Door.cs", "line": 10, "type": "NavigationRegion3D"},
			{"name": "godot_obstacle_1", "path": "../Way", "file": "Door.cs", "line": 11, "type": "NavigationObstacle3D"}]},
		"res://crate.cs": {"name": "Crate", "file": "Crate.cs", "fields": [], "requires": [], "rays": [{"name": "godot_region_0", "path": "Deck", "file": "Crate.cs", "line": 5, "type": "NavigationRegion3D"}]}}
	var by_name := {"Door": by_path["res://door.cs"], "Crate": by_path["res://crate.cs"]}
	var main := PurrLower.main_scene_path()
	var bake := PurrBuildCSharp.new()
	bake._navigation = PurrBuildNavigation.new()
	bake._navigation.asked = true
	bake._navigation.walks = true
	bake._navigation.named = {"NavigationObstacle3D": true, "NavigationRegion3D": true}
	bake._navigation.changes = {"Door.godot_obstacle_0": true, "Door.godot_region_0": true}
	bake._navigation.classes_on = PurrBuildCSharp._classes_on
	bake._navigation.links_on = PurrBuildCSharp._links_on
	var before := bake.diagnostics.size()
	var nodes := []
	var fixed := []
	bake._read_scene(root, by_path, by_name, [{"form": "list", "of": 1}, {"form": "entity"}], nodes, fixed, [])
	var frames := func() -> Array: return [nodes.any(func(n: Dictionary) -> bool: return n.path == "Door/Frame")] + fixed.map(PurrLowerCarried.up)
	_check("obstacles: a static body is under one", frames.call() == [true, "Door/Frame"], str(frames.call()))
	bake._link_rays(root, nodes, fixed, main)
	_check("obstacles: ...and under what that was, where it's in nobody's way", frames.call() == [false, "Door"], str(frames.call()))
	bake._navigation.settle(main, nodes)
	var its := {"path": "res://crate.tscn", "class": "Crate", "flat": false, "position": Vector3.ZERO, "rotation": Quaternion.IDENTITY, "scale": Vector3.ONE, "nodes": [], "fixed": [], "joints": [], "shape_parts": {}, "body": {}, "root": {}}
	bake._read_scene(made_root, by_path, by_name, [], its.nodes, [], [])
	bake._from_root(made_root, its)
	bake._link_rays(made_root, its.nodes, [], "res://crate.tscn", its.root.merged({"path": "."}, true))
	bake._navigation.settle("res://crate.tscn", its.nodes, its.root)
	var purr := bake._emit_scene_purr("component GodotScene { int scene; }\ncomponent Door\n{\n    List<Entity> Walls;\n    Entity godot_obstacle_0;\n    Entity godot_region_0;\n    Entity godot_obstacle_1;\n}\n", nodes, [], [], [its], [], "none")
	for one: Array in [["one code finds by its path, a node of its own under the class'", "Godot.Obstacle { radius = 1.0, affect_navigation_mesh = true }"],
			["one of a list", "Godot.Obstacle { radius = 0.5, velocity = float3(1.0, 0.0, 0.0) }"],
			["one no code names", "vertices = [float3(0.0, 0.0, 0.0), float3(2.0, 0.0, 0.0), float3(2.0, 0.0, 1.0)], affect_navigation_mesh = true, carve_navigation_mesh = true }"],
			["a region that's off, by its path", "Godot.NavigationRegion { enabled = false, navigation_layers = 1, on = this, index = 0, area = 0 }"]]:
		_check("obstacles: " + one[0], purr.count(one[1]) == 1, purr)
	var at := purr.find("prefab Scene_crate")
	_check("obstacles: one of a scene code makes", at > 0 and purr.find("Godot.Obstacle { radius = 0.75, affect_navigation_mesh = true }", at) > at, purr)
	_check("obstacles: a region of a scene code makes, whose ground its root has", purr.find("Godot.NavigationRegion { enabled = false, navigation_layers = 1, on = this.root, index = 0, area = 0 }", at) > at, purr)
	_check("obstacles: the class' fields are theirs", purr.contains("godot_obstacle_0 = ") and purr.contains("godot_region_0 = ") and purr.contains("Walls = ["), purr)
	var said := bake.diagnostics.slice(before).map(func(d: Dictionary) -> String: return "%s:%d %s %s" % [d.file, d.line, d.code, d.message])
	var idle := bake._navigation.problems(true).map(func(d: Dictionary) -> String: return d.message)
	_check("obstacles: nobody goes around Post, which code may see to", not idle.any(func(one: String) -> bool: return "Post" in one), "\n".join(idle))
	_check("obstacles: a path that finds a region where an obstacle is asked for", said.size() == 1
		and said[0].begins_with("res://Door.cs:11 PGC0097 `GetNode(\"../Way\")` names no NavigationObstacle3D"), "\n".join(said))
	bake._navigation = PurrBuildNavigation.new()
	root.free()
	made_root.free()


# NavigationLink3Ds in a C# game: one its class finds by its path, one of a list, one no code names, those that nobody goes over
# and those of a scene code makes, each from what it's under, in a root with a scale. How far they reach is the project's setting
func _nav_links() -> void:
	var link := func(name: String, settings: Dictionary) -> NavigationLink3D:
		var one := NavigationLink3D.new()
		one.name = name
		for setting: String in settings:
			one.set(setting, settings[setting])
		return one
	var root := Node3D.new()
	var gate := Node3D.new()
	gate.name = "Gate"
	gate.position = Vector3(5, 0, 0)
	gate.set_script(_script("res://Gate.cs", "extends Node3D\n@export var Ways: Array[Node]\n# GetNode<NavigationLink3D>(\"Over\").Enabled = true;\n"))
	root.add_child(gate)
	gate.add_child(link.call("Over", {"enabled": false, "end_position": Vector3(0, 0, -4)}))
	var side: NavigationLink3D = link.call("Side", {"bidirectional": false, "navigation_layers": 6, "start_position": Vector3(1, 0, 0), "end_position": Vector3(1, 2, 0), "enter_cost": 2.0, "travel_cost": 0.5})
	root.add_child(side)
	gate.Ways = [side, null] as Array[Node]
	root.add_child(link.call("Jump", {"end_position": Vector3(0, 3, 0)}))
	root.add_child(link.call("Off", {"enabled": false, "end_position": Vector3(0, 0, 7)}))
	root.add_child(link.call("Nowhere", {}))
	var bare := Node3D.new()   # (a crate with no ramp)
	bare.set_script(_script("res://Crate.cs", "extends Node3D\n"))
	root.add_child(bare)
	var made_root := Node3D.new()
	made_root.set_script(_script("res://Crate.cs", "extends Node3D\n"))
	made_root.add_child(link.call("Ramp", {"end_position": Vector3(0, 0, 9)}))
	made_root.scale = Vector3(2, 1, 1.5)
	var arm := Node3D.new()
	arm.name = "Arm"
	arm.position = Vector3(1, 0, 2)
	arm.rotation.y = PI / 2
	made_root.add_child(arm)
	var over: NavigationLink3D = link.call("Over", {"end_position": Vector3(0, 0, 8)})
	over.position = Vector3(0, 0, 4)
	arm.add_child(over)
	var block := NavigationObstacle3D.new()
	block.name = "Block"
	block.radius = 0.5
	block.affect_navigation_mesh = true
	arm.add_child(block)
	var by_path := {"res://gate.cs": {"name": "Gate", "file": "Gate.cs", "requires": [], "fields": [{"name": "Ways", "kind": "state", "serialized": true, "shape": 0}],
		"rays": [{"name": "godot_link_0", "path": "Over", "file": "Gate.cs", "line": 9, "type": "NavigationLink3D"}, {"name": "godot_link_1", "path": "../Gone", "file": "Gate.cs", "line": 11, "type": "NavigationLink3D"},
			{"name": "godot_link_2", "path": "../Secret", "file": "Gate.cs", "line": 12, "type": "NavigationLink3D", "maybe": true}]},
		"res://crate.cs": {"name": "Crate", "file": "Crate.cs", "fields": [], "requires": [],
			"rays": [{"name": "godot_link_0", "path": "Ramp", "file": "Crate.cs", "line": 7, "type": "NavigationLink3D", "maybe": true}]}}
	var by_name := {"Gate": by_path["res://gate.cs"], "Crate": by_path["res://crate.cs"]}
	var main := PurrLower.main_scene_path()
	var reach: Variant = ProjectSettings.get_setting(PurrLowerObstacle.REACH)
	ProjectSettings.set_setting(PurrLowerObstacle.REACH, 1.5)
	var bake := PurrBuildCSharp.new()
	bake._navigation = PurrBuildNavigation.new()
	bake._navigation.asked = true
	bake._navigation.walks = true
	bake._navigation.named = {"NavigationLink3D": true, "NavigationObstacle3D": true}
	bake._navigation.classes_on = PurrBuildCSharp._classes_on
	bake._navigation.links_on = PurrBuildCSharp._links_on
	var before := bake.diagnostics.size()
	var nodes := []
	bake._read_scene(root, by_path, by_name, [{"form": "list", "of": 1}, {"form": "entity"}], nodes, [], [])
	bake._link_rays(root, nodes, [], main)
	bake._navigation.settle(main, nodes)
	var its := _made("res://crate.tscn", false, {"class": "Crate", "typed_body": false, "scale": made_root.scale})
	bake._read_scene(made_root, by_path, by_name, [], its.nodes, [], [])
	bake._from_root(made_root, its)
	bake._link_rays(made_root, its.nodes, [], "res://crate.tscn", its.root.merged({"path": "."}, true))
	bake._navigation.settle("res://crate.tscn", its.nodes, its.root)
	bake._say_unmet()
	var purr := bake._emit_scene_purr("component GodotScene { int scene; }\ncomponent Gate\n{\n    List<Entity> Ways;\n    Entity godot_link_0;\n    Entity godot_link_1;\n    Entity godot_link_2;\n}\ncomponent Crate\n{\n    Entity godot_link_0;\n}\n", nodes, [], [], [its], [], "none")
	for one: Array in [["one code finds by its path, off, a node of its own under the class'", "Navigation.LinkInfo { enabled = false, mask = 1, end = float3(0.0, 0.0, -4.0), reach = 1.5 }", 1],
			["one of a list, with each setting", "Navigation.LinkInfo { bothWays = false, mask = 6, start = float3(1.0, 0.0, 0.0), end = float3(1.0, 2.0, 0.0), entering = 2.0, cost = 0.5, reach = 1.5 }", 1],
			["one no code names", "Navigation.LinkInfo { mask = 1, end = float3(0.0, 3.0, 0.0), reach = 1.5 }", 1],
			["one that's off, which no code turns on", "float3(0.0, 0.0, 7.0)", 0],
			["all of them", "Navigation.Link {", 5]]:
		_check("links: " + one[0], purr.count(one[1]) == one[2], purr)
	var crate := purr.substr(maxi(purr.find("prefab Scene_crate"), 0))
	const TURNED := "localRotation = quaternion(0.0, 0.70710677, 0.0, 0.70710677), localScale = float3(1.0, 1.0, 1.0) };"
	for one: Array in [["one of a scene code makes", "// Ramp", "localPosition = float3(0.0, 0.0, 0.0), localRotation = quaternion", "end = float3(0.0, 0.0, 9.0)"],
			["one under a node of it that's turned", "// Arm/Over", "localPosition = float3(5.0, 0.0, 1.9999999), " + TURNED, "end = float3(0.0, 0.0, 8.0)"],
			["what's in the way there", "// Arm/Block", "localPosition = float3(1.0, 0.0, 2.0), " + TURNED, "Godot.Obstacle { radius = 0.5, affect_navigation_mesh = true }"]]:
		var own := crate.get_slice(one[1], 1).get_slice("entity ", 0)
		_check("links: " + one[0], crate.count(one[1]) == 1 and own.contains(one[2]) and own.contains(one[3]), purr)
	_check("links: ...whose root has the scale", crate.contains("Transform { localPosition = float3(0.0, 0.0, 0.0), localRotation = quaternion(0.0, 0.0, 0.0, 1.0), localScale = float3(2.0, 1.0, 1.5) };"), purr)
	_check("links: the class' fields are theirs", purr.contains("godot_link_0 = ") and purr.contains("Ways = ["), purr)
	var said := bake.diagnostics.slice(before).map(func(d: Dictionary) -> String: return "%s:%d %s %s" % [d.file, d.line, d.code, d.message])
	_check("links: a path that finds none", said.size() == 2 and said[0].begins_with("res://Gate.cs:11 PGC0097 `GetNode(\"../Gone\")` names no NavigationLink3D"), "\n".join(said))
	_check("links: GetNodeOrNull finds one in some scene, not in each", said.size() == 2 and said[1].begins_with("res://Gate.cs:12 PGC0097 `GetNodeOrNull(\"../Secret\")` names no NavigationLink3D"), "\n".join(said))
	ProjectSettings.set_setting(PurrLowerObstacle.REACH, reach)
	bake._navigation = PurrBuildNavigation.new()
	root.free()
	made_root.free()


# TileMapLayers whose tiles code changes, which tiles_cases.gd has every kind of, in a C# game: one a field is set to, one it
# finds by its path, one no code names, and one at the root of a scene code makes; and what the code asks of a tile
func _tile_layers() -> void:
	var set := TileSet.new()
	set.tile_size = Vector2i(32, 32)
	set.add_physics_layer()
	set.add_custom_data_layer()
	set.set_custom_data_layer_name(0, "hardness")
	set.set_custom_data_layer_type(0, TYPE_FLOAT)
	var source := TileSetAtlasSource.new()
	source.texture = load("res://addons/purrnet/icons/purricon.png")
	source.texture_region_size = Vector2i(16, 16)
	set.add_source(source, 4)
	source.create_tile(Vector2i.ZERO)
	var stone := source.get_tile_data(Vector2i.ZERO, 0)
	stone.set_custom_data("hardness", 2.5)
	stone.add_collision_polygon(0)
	stone.set_collision_polygon_points(0, 0, PackedVector2Array([Vector2(-16, -16), Vector2(16, -16), Vector2(16, 16), Vector2(-16, 16)]))
	var layer := func(name: String, cells: Array) -> TileMapLayer:
		var one := TileMapLayer.new()
		one.name = name
		one.tile_set = set
		for cell: Vector2i in cells:
			one.set_cell(cell, 4, Vector2i.ZERO)
		return one
	var root := Node2D.new()
	var digger := Node2D.new()
	digger.name = "Digger"
	digger.set_script(_script("res://Digger.cs", "extends Node2D\n@export var Ground: Node\n# GetNode<TileMapLayer>(\"Hoard\").Clear();\n"))
	root.add_child(digger)
	digger.add_child(layer.call("Hoard", [Vector2i(1, 2)]))
	root.add_child(layer.call("Ground", []))
	root.add_child(layer.call("Far", [Vector2i(3, 3), Vector2i(3, 4)]))
	digger.Ground = root.get_node("Ground")
	var made_root: TileMapLayer = layer.call("Chunk", [Vector2i.ZERO])
	var by_path := {"res://digger.cs": {"name": "Digger", "file": "Digger.cs", "requires": [], "fields": [{"name": "Ground", "kind": "state", "serialized": true, "shape": 0}],
		"rays": [{"name": "godot_tilemap_0", "path": "Hoard", "file": "Digger.cs", "line": 9, "type": "TileMapLayer"}, {"name": "godot_tilemap_1", "path": "Lost", "file": "Digger.cs", "line": 10, "type": "TileMapLayer"}]}}
	var by_name := {"Digger": by_path["res://digger.cs"]}
	var main := PurrLower.main_scene_path()
	for used in [true, false]:
		var bake := PurrBuildCSharp.new()
		bake._navigation = PurrBuildNavigation.new()
		bake._tiles = PurrBuildTiles.new()
		bake._tiles.used = used
		if used:
			bake._tiles.ask([{"name": "GodotTile_data_hardness_float", "how": "data", "what": "hardness", "type": "float", "file": "Digger.cs", "line": 4},
				{"name": "GodotTile_data_hardness_int", "how": "data", "what": "hardness", "type": "int", "file": "Digger.cs", "line": 5},
				{"name": "GodotTile_layer_0_bool", "how": "layer", "what": "0", "type": "bool", "file": "Digger.cs", "line": 6},
				{"name": "GodotTile_data_worth_int", "how": "data", "what": "worth", "type": "int", "file": "Digger.cs", "line": 7}], func() -> Array: return [set])
			var asked: Array = bake._tiles.problems.map(func(d: Dictionary) -> String: return "%s:%d %s %s" % [d.file, d.line, d.code, d.message])
			_check("tiles: a layer of custom data read as another type, or that no TileSet has, is said where it's asked", asked.size() == 3
				and asked[0].begins_with("res://Digger.cs:5 PGC0207 The custom data layer `hardness` of a TileSet is a float, and this reads it as an int. Write `(float)data.GetCustomData(\"hardness\")`.")
				and asked[1].begins_with("res://Digger.cs:6 PGC0207 The custom data layer `0`") and asked[1].ends_with("Write `(float)data.GetCustomDataByLayerId(0)`.")
				and asked[2].begins_with("res://Digger.cs:7 PGC0207 No TileSet of the game's has a custom data layer named `worth`"), "\n".join(asked))
			bake._tiles.problems.clear()
			bake._tiles.asked = {"GodotTile_data_hardness_float": bake._tiles.asked["GodotTile_data_hardness_float"]}
		var nodes := []
		var fixed := []
		bake._read_scene(root, by_path, by_name, [{"form": "entity"}], nodes, fixed, [])
		bake._link_rays(root, nodes, fixed, main)
		var its := {"path": "res://chunk.tscn", "class": "Chunk", "flat": true, "position": Vector2.ZERO, "angle": 0.0, "scale": Vector2.ONE, "nodes": [], "fixed": [], "joints": [], "shape_parts": {}, "body": {}, "root": {}}
		bake._read_scene(made_root, by_path, by_name, [], its.nodes, its.fixed, [])
		bake._from_root(made_root, its)
		its.body = its.root.get("body", {})
		bake._link_rays(made_root, its.nodes, its.fixed, "res://chunk.tscn", its.root)
		var purr := bake._emit_scene_purr("component GodotScene { int scene; }\ncomponent Digger\n{\n    Entity Ground;\n    Entity godot_tilemap_0;\n    Entity godot_tilemap_1;\n}\n", nodes, fixed, [], [its], [], "2d")
		var said := bake.diagnostics.map(func(d: Dictionary) -> String: return "%s:%d %s %s" % [d.file, d.line, d.code, d.message])
		if not used:   # The one with no tiles is a place, which the class' field is set to
			_check("tiles: in a game whose code uses none, a layer is scenery", nodes.size() == 1 and fixed.size() == 3 and not purr.contains("Tilemap"), purr)
			continue
		_check("tiles: each layer is the match's own, with its cells", purr.count("Godot.TileMapLayer { tile_set = Godot.TileSet.Set0 }") == 4 and purr.count("baked = Tiles.Cells.Map") == 3 and fixed.is_empty(), purr)
		_check("tiles: the class' fields are theirs", purr.contains("godot_tilemap_0 = ") and purr.contains("Ground = "), purr)
		_check("tiles: each is shown", nodes.map(func(n: Dictionary) -> String: return bake._as_shown(n, -1)["class"]) == ["Digger", "Godot.TileMapLayer", "Godot.TileMapLayer", "Godot.TileMapLayer"], str(nodes.map(func(n: Dictionary) -> String: return n.path)))
		_check("tiles: what the TileSet says of a tile", purr.contains("const List<float> GodotTile_data_hardness_floatOf = [0.0, 2.5];"), purr)
		_check("tiles: a path that finds no layer", said.size() == 1 and said[0].begins_with("res://Digger.cs:10 PGC0207 `GetNode(\"Lost\")` names no TileMapLayer"), "\n".join(said))
	root.free()
	made_root.free()


# A scene that several classes make is read for each, and what's wrong with its rays is said once
func _said_once() -> void:
	var eye := RayCast3D.new()
	eye.name = "Eye"
	eye.top_level = true
	var gun := Node3D.new()
	gun.name = "Gun"
	gun.set_meta(PurrBuild.MADE_BY_CODE, true)
	gun.set_script(_script("res://Gun.cs", "extends Node3D\n# GetNode<RayCast3D>(\"Eye\")\n"))
	gun.add_child(eye)
	var by_path := {"res://gun.cs": {"name": "Gun", "file": "Gun.cs", "requires": [], "fields": [], "rays": [{"name": "godot_ray_0", "path": "Eye", "file": "Gun.cs", "line": 2},
		{"name": "godot_ray_1", "path": "Nose", "file": "Gun.cs", "line": 3}]}}
	var bake := PurrBuildCSharp.new()
	bake._navigation = PurrBuildNavigation.new()
	for k in 2:
		var its := {"path": "res://gun.tscn", "class": "Gun", "flat": false, "position": Vector3.ZERO, "rotation": Quaternion.IDENTITY, "scale": Vector3.ONE, "nodes": [], "fixed": [], "joints": [], "shape_parts": {}, "body": {}, "root": {}}
		bake._read_scene(gun, by_path, {"Gun": by_path["res://gun.cs"]}, [], its.nodes, [], [])
		bake._from_root(gun, its)
		bake._link_rays(gun, its.nodes, [], its.path, its.root.merged({"path": "."}, true))
	var said := bake.diagnostics.map(func(d: Dictionary) -> String: return "%s %s" % [d.code, d.message])
	_check("a ray's Top Level and a path to none are said once, though two classes make their scene", said.size() == 2
		and "PGD0130 `GetNode(\"Nose\")` names no RayCast" in said[0] and "Eye has Top Level on" in said[1], "\n".join(said))
	gun.free()


# A ray with a class of its own, which code can ask with no path to it (`GetParent<RayCast3D>()` under it): it's one where the
# game asks any, of the main scene or the root of one that code makes, and a node like any other where it asks none
func _own_rays() -> void:
	for asks: bool in [true, false]:
		var bake := PurrBuildCSharp.new()
		bake._navigation = PurrBuildNavigation.new()
		bake._rays_asked = PurrLowerRay.asked_in("near = Godot.RayOf(world, up.parent).colliding;" if asks else "component RayOfLight\n{\n}\n")
		var by_path := {"res://eye.cs": {"name": "Eye", "file": "Eye.cs", "requires": [], "fields": [], "rays": []}}
		var eye := RayCast3D.new()
		eye.name = "Eye"
		eye.set_script(_script("res://Eye.cs", "extends RayCast3D\n"))
		var root := Node3D.new()
		root.add_child(eye)
		var nodes := []
		bake._read_scene(root, by_path, {"Eye": by_path["res://eye.cs"]}, [], nodes, [], [])
		bake._link_rays(root, nodes, [], "res://main.tscn")
		var its := {"path": "res://eye.tscn", "class": "Eye", "flat": false, "position": Vector3.ZERO, "rotation": Quaternion.IDENTITY, "scale": Vector3.ONE, "nodes": [], "fixed": [], "joints": [], "shape_parts": {}, "body": {}, "root": {}}
		root.remove_child(eye)
		eye.set_meta(PurrBuild.MADE_BY_CODE, true)
		eye.top_level = true
		bake._read_scene(eye, by_path, {"Eye": by_path["res://eye.cs"]}, [], its.nodes, [], [])
		bake._from_root(eye, its)
		bake._link_rays(eye, its.nodes, [], its.path, its.root)
		var purr := bake._emit_scene_purr("component GodotScene { int scene; }\ncomponent Eye\n{\n}\n", nodes, [], [], [its], [], "none")
		_check("a ray with a class of its own %s" % ["is one, placed or made by code" if asks else "that no code asks is a node like any other"],
			nodes.size() == 1 and purr.count("Godot.RayCast {") == (2 if asks else 0), purr)
		var said := bake.diagnostics.map(func(d: Dictionary) -> String: return "%s %s" % [d.code, d.message])
		_check("...whose Top Level is said where it's the root of a scene that code makes", said.size() == 1 and "Eye has Top Level on" in said[0], "\n".join(said))
		root.free()
		eye.free()


# A game with no Settings attribute ticks at the project's Physics Ticks per Second, as GDScript's does
func _tick_rate() -> void:
	var before := Engine.physics_ticks_per_second
	Engine.physics_ticks_per_second = 30
	var own := PurrBuildCSharp.new()._emit_scene_purr("", [], [], [], [], [], "none")
	var said := PurrBuildCSharp.new()._emit_scene_purr("settings { tickRate = 50; }\n", [], [], [], [], [], "none")
	Engine.physics_ticks_per_second = before
	_check("Godot's own tick rate, but where the game says one", own.contains("tickRate = 30;") and not said.contains("tickRate"), own + said)


# An attribute is all of a game's settings, whatever it sets (one that only names an authenticator is an empty block), and
# what Project Settings has beside it is said
func _settings_in_code() -> void:
	var empty := "component A\n{\n}\n\nsettings\n{\n}\n"
	var ticks := Engine.physics_ticks_per_second
	Engine.physics_ticks_per_second = 60
	var migrates: Variant = ProjectSettings.get_setting(PurrBuild.HOST_MIGRATION)   # The demo's
	ProjectSettings.set_setting(PurrBuild.HOST_MIGRATION, false)
	var none := PurrBuildCSharp.settings_unused("settings\n{\n}", false)
	var had := {PurrBuild.MAX_PLAYERS: 8, PurrBuild.PROPAGATE_OWNERSHIP: false, PurrBuild.PREDICTION: 2, PurrBuild.EARLY_INPUTS: false, PurrBuild.LATE_JOINERS: 1}
	var before := {}
	for name: String in had:
		before[name] = ProjectSettings.get_setting(name)
		ProjectSettings.set_setting(name, had[name])
	var written := PurrBuildCSharp.new()._emit_scene_purr(empty, [], [], [], [], [], "none")
	_check("settings in code: none of the project's are written", not RegEx.create_from_string("title|tickRate|maxPlayers|propagateOwnership|prediction|earlyInputs|lateJoin").search(written), written)
	var said := PurrBuildCSharp.settings_unused("settings\n{\n}", false)
	_check("settings in code: the project's that do nothing are said", none.is_empty() and said.size() == 1 \
			and said[0].begins_with("Max Players (8), Late Joiners (Always Checked), Propagate Ownership (off), Prediction (Owned), Early Inputs (off) in Project Settings > Cheetah do nothing, because"), str(none) + str(said))
	var agreed := PurrBuildCSharp.settings_unused("settings\n{\n    maxPlayers = 8;\n    propagateOwnership = false;\n    prediction = Prediction.Owned;\n    earlyInputs = false;\n    lateJoiners = LateJoiners.AlwaysChecked;\n}", false)
	var other := PurrBuildCSharp.settings_unused("settings\n{\n    maxPlayers = 4;\n    propagateOwnership = false;\n    prediction = Prediction.Owned;\n    earlyInputs = false;\n    lateJoiners = LateJoiners.AlwaysChecked;\n}", false)
	_check("settings in code: a value the code has too isn't said, and one it has otherwise is", agreed.is_empty() and other.size() == 1 \
			and other[0].begins_with("Max Players (8) in Project Settings > Cheetah does nothing, because"), str(agreed) + str(other))
	for name: String in had:
		ProjectSettings.set_setting(name, before[name])
	var range_before: Variant = ProjectSettings.get_setting(PurrBuild.PREDICTION_RANGE)
	ProjectSettings.set_setting(PurrBuild.PREDICTION_RANGE, 40.5)
	var ranged := PurrBuildCSharp.new()._emit_scene_purr("component A\n{\n}\n", [], [], [], [], [], "none")
	var left := PurrBuildCSharp.settings_unused("settings\n{\n}", false)
	var has := PurrBuildCSharp.settings_unused("settings\n{\n    predictionRange = 40.5;\n}", false)
	ProjectSettings.set_setting(PurrBuild.PREDICTION_RANGE, range_before)
	_check("a prediction range is the game's, and one that settings in code put out of use is said", ranged.contains(" predictionRange = 40.5;") and left.size() == 1 \
			and left[0].begins_with("Prediction Range (40.5) in Project Settings > Cheetah does nothing, because") and has.is_empty(), ranged + str(left) + str(has))
	Engine.physics_ticks_per_second = 30
	var slower := PurrBuildCSharp.settings_unused("settings\n{\n    maxPlayers = 4;\n}", false)
	var same := PurrBuildCSharp.settings_unused("settings\n{\n    tickRate = 60;\n}", false)
	Engine.physics_ticks_per_second = ticks
	ProjectSettings.set_setting(PurrBuild.HOST_MIGRATION, migrates)
	_check("settings in code: a match that doesn't tick at Godot's rate is said, but where the game says its own", slower.size() == 1 \
			and slower[0].contains("60 ticks a second") and slower[0].contains("`tickRate = 30`") and same.is_empty(), str(slower) + str(same))
	var naming := RegEx.create_from_string(PurrServerAuth.NAMES)
	_check("an authenticator named in a comment is none", naming.search("[assembly: Settings(\n    title = \"http://a\", authenticator = typeof(A))]") != null \
			and naming.search("// [assembly: Settings(authenticator = typeof(A))]") == null, "")


func _static_physics() -> void:
	var plain := {"body": {}, "flat": false}
	var wall := {"body": {"type": "static"}, "flat": false}
	var floor_2d := {"body": {"type": "static"}, "flat": true}
	_check("ray against main scene wall", PurrBuildCSharp._body_physics([plain], [], [wall]) == "3d", "")
	_check("only prefab scenery", PurrBuildCSharp._body_physics([], [{"body": {}, "fixed": [floor_2d]}], []) == "2d", "")
	_check("no physics bodies", PurrBuildCSharp._body_physics([plain], [], []) == "none", "")
	var ray_2d := {"body": {}, "flat": true, "ray": {}}
	_check("a ray where there's no body", PurrBuildCSharp._body_physics([plain, ray_2d], [], []) == "2d" and PurrBuildCSharp._body_physics([], [{"body": {}, "flat": true, "fixed": [], "root": ray_2d}], []) == "2d", "")
	_check("...and beside bodies of the other kind", PurrBuildCSharp._body_physics([ray_2d], [{"body": {}, "fixed": [wall]}], []) == "3d", "")


# A body with a simulated node under it: its Transform is written by the step's last system, so that a tick after the step
# reads the place the step left
func _followed() -> void:
	for flat in [false, true]:
		var root: Node = Node2D.new() if flat else Node3D.new()
		for body: Node in [RigidBody2D.new(), RigidBody2D.new()] if flat else [RigidBody3D.new(), RigidBody3D.new()]:
			if flat:
				var box := CollisionShape2D.new()
				box.shape = RectangleShape2D.new()
				body.add_child(box)
			else:
				_shape_3d(body, BoxShape3D.new())
			root.add_child(body, true)
		var bake := PurrBuildCSharp.new()
		var nodes := []
		bake._read_scene(root, {}, {}, [], nodes, [], [])
		nodes[1].merge({"body": {}, "parent": nodes[0].path}, true)
		var dim := "2D" if flat else "3D"
		var text := bake._emit_scene_purr("", nodes, [], [], [], [], dim.to_lower())
		_check("a %s body's Transform follows it at the step's end" % dim,
			text.contains("[Stage(Box%s.PhysicsStages.Step, 1000)]\nsystem Godot_FollowBody(" % dim), text)
		root.free()


# Collision layers and masks as Godot has them (PurrLowerLayers, for both languages): two bodies meet where the mask of one
# that physics moves has the other's layer, an Area and a body where the Area's mask has the body's layer, and a query finds what its own mask
# has. Box3D's and Box2D's shapes meet where each one's category is in the other's mask, so every pair of these bodies and
# every query is asked of the filters written.
func _filters() -> void:
	var all := func(layers: Array, masks: Array) -> Array:
		var bodies := []
		for layer in layers:
			for mask in masks:
				for type in ["Dynamic", "Static", "Kinematic", "Character", "Area"]:
					bodies.append({"layer": layer, "mask": mask, "type": type})
		return bodies
	var top := 1 << 31
	var few: Array = all.call([0, 1, 4, 5, 1 << 30], [0, 1, 4, 5, 1 << 30, top, 0xFFFFFFFF])
	_check_filters("bodies on some layers", few)
	_check_filters("bodies on some layers, set by code", few, {"kept": true, "tagged": true})
	_check_filters("a body on layer 32", few + all.call([top, top | 1], [0, 1, top]))
	_check_filters("bodies on every layer", all.call([0, 1, 4, 5, top, 0xFFFFFFFF], [0, 1, 4, 5, top, 0xFFFFFFFF]))
	var ghost := {"layer": 1, "mask": 0, "type": "Area"}
	# As Godot's bodies are at first, nothing is written, a query of layer 1 included; with one that isn't, each has its own
	var plain := PurrLowerLayers.body({"layer": 1, "mask": 1})
	var casts := "Cast(a%s); Godot.Character2D { snap = 1.0, %s } Box3D.Wheel { rotation = b, %s }" % [
		PurrLowerLayers.ray(1), PurrLowerLayers.character(1), PurrLowerLayers.wheel(1)]
	var bare := _resolved("    %s;\n    Spawn(X, %s, Y);\n%s" % [plain, plain, casts])
	_check("every body on layer 1 with mask 1: no filter", bare == "    Spawn(X, Y);\nCast(a); Godot.Character2D { snap = 1.0 } Box3D.Wheel { rotation = b }", bare)
	var other := "Cast(a%s); Godot.Character3D { snap = 1.0%s } Box3D.Wheel { rotation = b%s }"
	bare = _resolved("Spawn(X, %s, Y); " % plain + other % [PurrLowerLayers.ray(2), ", " + PurrLowerLayers.character(6), ", " + PurrLowerLayers.wheel(4)])
	_check("...and a ray, a character and a wheel that look on other layers meet nothing", bare == "Spawn(X, Y); " + other % [", Box3D.QueryFilter { category = -1, mask = 0x0 }", ", meets = 0x0", ", category = -1, mask = 0x0"], bare)
	for flat in [false, true]:
		bare = _resolved("Spawn(X, %s, Y)" % plain, flat, {"masked": true})
		_check("a query whose mask is worked out has each body on its layer, as a shape of Box2D is by itself", bare.contains("CollisionFilter { category = 0x100000001, mask = 0x100000001 }") != flat, bare)
	var own := _resolved("    %s;\n    Spawn(X, %s);\n%s" % [PurrLowerLayers.body({"layer": 0x80000000, "mask": 0xFFFFFFFF}), PurrLowerLayers.part(ghost), casts], true, {"kept": true})
	_check("code that sets layers: each body keeps its own, and a part goes by its body's", own ==
		"    Box2D.CollisionFilter { category = ((0xffffffffL << 32) | 0x80000000L), mask = ((0x80000000L << 32) | 0xffffffffL) };\n"
		+ "    Godot.Layers { layer = 0x80000000L, mask = 0xffffffffL };\n"
		+ "    Spawn(X, Box2D.CollisionFilter { category = 0x1, mask = 0x0 }, Box2D.FiltersAsBody);\n"
		+ "Cast(a, Box2D.QueryFilter { category = -1, mask = 0x1 }); Godot.Character2D { snap = 1.0, meets = 0x1 } Box3D.Wheel { rotation = b, category = -1, mask = 0x1 }", own)
	# What purr-cs says of a C# game's code
	var code := "// @layers masks\nGodot.Layers Godot.SetMask("
	_check("a C# game's layers in code", PurrBuildCSharp._layers_in_code(code) == {"kept": true, "masked": true, "tagged": true}
		and PurrBuildCSharp._layers_in_code("scene Main { }") == {"kept": false, "masked": false, "tagged": false}, str(PurrBuildCSharp._layers_in_code(code)))


# `text` with the marks of its layers written, as each bake ends (PurrLowerLayers.resolve)
func _resolved(text: String, flat := false, code := {}) -> String:
	var lower := PurrLower.new()
	lower.flat = flat
	return PurrLowerLayers.resolve(lower, text, code)


func _check_filters(what: String, bodies: Array, code := {}) -> void:
	var lower := PurrLower.new()
	var queries := [0, 1, 2, 4, 6, 1 << 31, 0xFFFFFFFF]
	var text := PurrLowerLayers.resolve(lower, "\n".join(bodies.map(func(b: Dictionary) -> String: return "Spawn(X, %s)" % PurrLowerLayers.body(b))
		+ queries.map(func(mask: int) -> String: return "Cast(a%s)" % PurrLowerLayers.ray(mask))), code)
	var number := "((?:\\(\\(0x\\w+ << 32\\) \\| )?-?\\w+\\)?)"
	var got := RegEx.create_from_string("category = %s, mask = %s" % [number, number]).search_all(text).map(
		func(m: RegExMatch) -> Array: return [_number(m.get_string(1)), _number(m.get_string(2))])
	var wrong := PackedStringArray()
	if got.size() != bodies.size() + queries.size() or not lower.errors.is_empty():
		wrong.append("%d filters of %d: %s" % [got.size(), bodies.size() + queries.size(), lower.errors])
	else:
		for i in bodies.size():
			for j in range(i, bodies.size()):
				var a: Dictionary = bodies[i]
				var b: Dictionary = bodies[j]
				if a.type == "Area" and b.type == "Area":
					continue   # Box never has two sensors meet, nor Godot
				var asks := ["Dynamic", "Area"]
				if not (a.type in asks or b.type in asks):
					continue   # Nor two that physics doesn't move
				var godot: bool = (a.mask & b.layer) != 0 and a.type in asks and b.type != "Area" \
					or (b.mask & a.layer) != 0 and b.type in asks and a.type != "Area"
				if ((got[i][0] & got[j][1]) != 0 and (got[j][0] & got[i][1]) != 0) != godot:
					wrong.append("%s and %s should %s" % [a, b, "meet" if godot else "not meet"])
			for k in queries.size():
				var q: Array = got[bodies.size() + k]   # Of every category, which asks nothing of a shape's mask
				if (q[0] == -1 and (got[i][0] & q[1]) != 0) != ((bodies[i].layer & queries[k]) != 0):
					wrong.append("a query of mask %x and %s" % [queries[k], bodies[i]])
	_check("%s meet as Godot's do (%d)" % [what, bodies.size()], wrong.is_empty(), "\n    ".join(wrong.slice(0, 5)))


# What PurrLowerLayers.literal writes, or a plain number
func _number(text: String) -> int:
	var parts := text.replace("(", "").replace(")", "").replace("L", "").split(" ")
	if parts.size() == 5:   # 0x<high> << 32 | 0x<low>
		return (parts[0].hex_to_int() << 32) | parts[4].hex_to_int()
	return parts[0].hex_to_int() if parts[0].begins_with("0x") else parts[0].to_int()


func _time_scale() -> void:
	var bake := PurrBuildCSharp.new()
	var deck := AnimatableBody2D.new()
	_shape(deck, Vector2(120, 10))
	var root := Node2D.new()
	root.add_child(deck)
	var fixed := [{"body": PurrBuild2D._body(root, deck), "flat": true}]
	var moving := bake._emit_scene_purr("", [], fixed, [], [], [], "2d")
	_check("a deck moves through a fixed step only", moving.contains("[FixedStep, ") and moving.contains("system Godot_Animate2D(")
		and moving.contains("body.position = body.stepPosition;"), moving)
	root.free()


func _cargo_2d() -> void:
	var root := Node2D.new()
	var cargo := RigidBody2D.new()
	cargo.mass = 5.0
	cargo.physics_material_override = PhysicsMaterial.new()
	cargo.physics_material_override.friction = 0.8
	for body in [cargo, AnimatableBody2D.new(), StaticBody2D.new()]:
		_shape(body, Vector2(40, 40))
		root.add_child(body, true)
	var bake := PurrBuildCSharp.new()
	var nodes := []
	var fixed := []
	bake._read_scene(root, {}, {}, [], nodes, fixed, [])
	var text := bake._emit_scene_purr("", nodes, fixed, [], [], [], "2d")
	_check("scriptless cargo and deck bind to the match, only the floor stays fixed",
		text.count("GodotSource { node = ") == 2 and text.count("GodotFixed { node = ") == 1
		and text.count("Box2D.BodyType.Dynamic") == 1 and text.count(", Box2D.Target,") == 1
		and text.contains("density = 0.003125") and text.contains("friction = 0.8"), text)
	root.free()


func _contact_scenery() -> void:
	for flat in [true, false]:
		var root := Node.new()
		var floor_body: Node = StaticBody2D.new() if flat else StaticBody3D.new()
		var ball: Node = RigidBody2D.new() if flat else RigidBody3D.new()
		ball.name = "Ball"
		root.add_child(ball)
		floor_body.name = "Floor"
		root.add_child(floor_body)
		if flat:
			_shape(ball, Vector2(10, 10))
			_shape(floor_body, Vector2(100, 10))
		else:
			_shape_3d(ball, BoxShape3D.new())
			_shape_3d(floor_body, BoxShape3D.new())
		var bake := PurrBuildCSharp.new()
		var nodes := []
		var fixed := []
		bake._read_scene(root, {}, {}, [], nodes, fixed, [])
		var mode := "2d" if flat else "3d"
		var shown := bake._nodes_shown(nodes)
		bake._bind_contact_bodies(shown, fixed, ["PurrNet.Cheetah.Events+Touched" if flat else "PurrNet.Cheetah.Events+Touched2D"])
		_check(mode + " scenery stays fixed without matching listeners", shown.size() == 1, str(shown))
		var heard := ["PurrNet.Cheetah.Events+Parted2D" if flat else "PurrNet.Cheetah.Events+Touched"]
		bake._bind_contact_bodies(shown, fixed, heard)
		var text := bake._emit_scene_purr("", nodes, fixed, [], [], heard, mode)
		_check(mode + " local contacts resolve the scriptless floor by source id",
			shown.size() == 2 and shown[1].path == "Floor" and text.contains("GodotSource { node = %d }" % shown[1].id), text)
		var parts := "\n".join(bake._prefab(0, _made("arena.tscn", flat, {"nodes": nodes, "fixed": fixed})))
		_check(mode + " spawned floor uses its appended part index without inheriting ownership",
			parts.contains("Godot.ScenePart { root = this.root, node = 1, holder = this.root };") and not parts.contains("Owner"), parts)
		root.free()


func _bodies_2d() -> void:
	var deck := AnimatableBody2D.new()
	_shape(deck, Vector2(120, 10))
	_has("an animatable deck moves through the step", deck, ["Box2D.BodyType.Kinematic", "Box2D.Target"])
	var held := RigidBody2D.new()
	held.name = "Held"
	held.freeze = true
	held.freeze_mode = RigidBody2D.FREEZE_MODE_KINEMATIC
	_has("a frozen body whose Freeze Mode is Kinematic does too, and says how fast", held, ["Box2D.BodyType.Kinematic", "Box2D.Target", "Godot.Frozen2D"])
	var crate := RigidBody2D.new()
	crate.mass = 4.0
	crate.linear_velocity = Vector2(30, -560)
	crate.angular_velocity = 2.5
	crate.can_sleep = false
	crate.continuous_cd = RigidBody2D.CCD_MODE_CAST_SHAPE
	_shape(crate, Vector2(40, 10))
	_has("a RigidBody2D: its mass, its starting speeds, its sleep and its continuous collision", crate,
		["velocity = float2(30.0, -560.0), spin = 2.5", "sleepSpeed = 0.0", "bullet = true", "density = 0.01"])
	var ledge := StaticBody2D.new()
	_shape(ledge, Vector2(100, 10)).one_way_collision = true
	_has("a one-way shape: solid from above only", ledge, ["Box2D.OneWay { angle = 3.1415927, arc = 3.1 }"])
	var mixed := StaticBody2D.new()
	_shape(mixed, Vector2(100, 10))
	_shape(mixed, Vector2(50, 10), Vector2(0, -50)).one_way_collision = true
	_has("a one-way shape beside a solid one: a part of its own", mixed, [], ["Box2D.OneWay { angle = 3.1415927, arc = 3.1 }"])
	var hero := CharacterBody2D.new()
	hero.floor_snap_length = 4.0
	hero.platform_on_leave = CharacterBody2D.PLATFORM_ON_LEAVE_DO_NOTHING
	hero.collision_mask = 61
	_shape(hero, Vector2(20, 40), Vector2(0, -20))
	_has("a CharacterBody2D: its settings of MoveAndSlide and the shape it moves by", hero,
		["Godot.Character2D { up = float2(0.0, -1.0)", "snap = 4.0", "onLeave = 2", "meets = 0x3d, shape = 0, size = float2(20.0, 40.0), offset = float2(0.0, -20.0)"])
	# A 3D one's, as PurrBuild describes it
	var b := {"type": "Character", "layer": 1, "mask": 5, "shapes": [{"kind": "Box", "size": Vector3(1, 2, 3), "offset": Vector3(0, 1, 0), "rotation": Quaternion.IDENTITY, "scale": Vector3.ONE}],
		"character": {"up": Vector3.UP, "floor_max_angle": 0.5, "snap": 0.4, "margin": 0.01, "slides": 3, "stop_on_slope": false, "on_leave": 1}}
	var own := _resolved(", ".join(_body({"flat": false, "position": Vector3.ZERO, "rotation": Quaternion.IDENTITY, "scale": Vector3.ONE, "body": b})))
	var wanted := "Godot.Character3D { up = float3(0.0, 1.0, 0.0), floorMaxAngle = 0.5, snap = 0.4, margin = 0.01, slides = 3, meets = 0x5, stopOnSlope = false, onLeave = 1, shape = 0, size = float3(1.0, 2.0, 3.0), offset = float3(0.0, 1.0, 0.0) }"
	if own.contains(wanted):
		print("ok: a CharacterBody3D: its settings of MoveAndSlide, its mask and the shape it moves by")
	else:
		_failed += 1
		printerr("FAIL: a CharacterBody3D should be written as\n    %s\n    and it's %s" % [wanted, own])


# Both lanes need a match body for the unscripted cargo, even when friction is explicitly zero.
func _decks_3d() -> void:
	var root := Node3D.new()
	for grip in [0.0, 1.0]:
		var material := PhysicsMaterial.new()
		material.friction = grip
		for body in [AnimatableBody3D.new(), RigidBody3D.new()]:
			body.physics_material_override = material
			_shape_3d(body, BoxShape3D.new())
			root.add_child(body, true)
	var bake := PurrBuildCSharp.new()
	var nodes := []
	bake._read_scene(root, {}, {}, [], nodes, [], [])
	var text := bake._emit_scene_purr("", nodes, [], [], [], [], "3d")
	_check("both decks and both loose crates are bound to the match", nodes.size() == 4
		and text.count("GodotSource { node = ") == 4 and text.count("Box3D.BodyType.Dynamic") == 2
		and text.count("friction = 0.0") == 2 and text.count("friction = 1.0") == 2, text)
	_check("only decks move through the fixed step", text.count(", Box3D.Target,") == 2
		and text.count("system Godot_Animate3D(") == 1 and text.contains("[FixedStep, ")
		and text.contains("body.position = body.stepPosition;") and text.contains("body.rotation = body.stepRotation;"), text)
	if not nodes.is_empty():
		var spawned := bake._emit_scene_purr("", [], [], [], [_made("res://deck.tscn", false, {"root": nodes[0], "body": nodes[0].body})], [], "3d")
		_check("a spawned deck also moves through the step",
			spawned.contains("        Box3D.Target;") and spawned.contains("[FixedStep, ") and spawned.contains("system Godot_Animate3D("), spawned)
	root.free()


# A 3D body keeps every shape, the second of a kind as a part beside it, and one the match has no shape for is said
func _shapes_3d() -> void:
	var table := RigidBody3D.new()
	for at in [Vector3(-1, 0, 0), Vector3(1, 0, 0)]:
		_shape_3d(table, BoxShape3D.new(), at)
	_shape_3d(table, CylinderShape3D.new())
	var b := PurrBuild._body(table)
	var n := {"name": "Table", "path": "Table", "class": "Table", "flat": false, "position": Vector3.ZERO, "rotation": Quaternion.IDENTITY, "scale": Vector3(2, 1, 1), "body": b}
	var own := ", ".join(_body(n))
	var beside := "\n".join(_beside(n))
	_check("a RigidBody3D: its first box, its cylinder and its second box, scaled as its node is",
		own.contains("Box3D.Box { size = float3(2.0, 1.0, 1.0), offset = float3(-2.0, 0.0, 0.0)") and own.contains("Box3D.Hull")
			and beside.contains("Box3D.Part { of = %s }, Box3D.Box { size = float3(2.0, 1.0, 1.0), offset = float3(2.0, 0.0, 0.0)"),
		"it's %s\n    beside it %s" % [own, beside])
	_check("shapes the match has: no problem", PurrBuildCSharp.shape_problems([n], "").is_empty(), "there is one")
	_shape_3d(table, WorldBoundaryShape3D.new()).name = "Edge"
	_shape_3d(table, ConcavePolygonShape3D.new())
	n.body = PurrBuild._body(table)
	# (a script as a C# one is read, whose own property is `Rewind`)
	var moves := GDScript.new()
	moves.source_code = "extends CharacterBody3D\n@export var Rewind := false\n"
	moves.reload()
	var walker := CharacterBody3D.new()
	walker.set_script(moves)
	var can := CollisionShape3D.new()
	can.name = "Can"
	can.shape = CylinderShape3D.new()
	walker.add_child(can)
	for by: Array in [["Walker moves by Can, a CylinderShape3D", 1], ["Walker has no shape.", 0]]:
		if by[1] == 0:
			walker.remove_child(can)
			can.free()
		var bad := PurrBuildCSharp.shape_problems([{"path": "Walker", "class": "Walker", "flat": false, "body": PurrBuild._body(walker)}], "res://walker.tscn")
		_check("a 3D character with a wrong shape, or none, is refused", bad.size() == 1 and bad[0].code == "PGD0093" and bad[0].message.begins_with(by[0]), str(bad))
		_check("...but not one its animation's root motion walks", PurrBuildCSharp.shape_problems([{"path": "Walker", "class": "Walker", "flat": false,
			"body": PurrBuild._body(walker), "animator_desc": {"apply_root_motion": true}}], "").is_empty(), "it is")
	walker.free()
	var said := PurrBuildCSharp.shape_problems([n], "res://table.tscn").map(func(p): return "%s %s %s" % [p.code, p.file, p.message])
	_check("a WorldBoundaryShape3D and a moving triangle mesh: refused, by name", said.size() == 2
		and said[0].begins_with("PGD0087 res://table.tscn Table's ") and said[0].contains("WorldBoundaryShape3D") and said[1].begins_with("PGD0088"), str(said))
	table.free()


# Two bodies of one big triangle mesh: it is one file, and each collider names it
func _big_meshes() -> void:
	var faces := PackedVector3Array()
	for z in 16:
		for x in 16:
			faces.append_array([Vector3(x, 0, z), Vector3(x + 1, 0, z), Vector3(x, 0, z + 1), Vector3(x + 1, 0, z), Vector3(x + 1, 0, z + 1), Vector3(x, 0, z + 1)])
	var root := Node3D.new()
	for i in 2:
		var ground := StaticBody3D.new()
		var mesh := ConcavePolygonShape3D.new()
		mesh.set_faces(faces)
		_shape_3d(ground, mesh)
		root.add_child(ground, true)
	var crate := RigidBody3D.new()
	_shape_3d(crate, BoxShape3D.new())
	root.add_child(crate, true)
	var bake := PurrBuildCSharp.new()
	var nodes := []
	var fixed := []
	bake._read_scene(root, {}, {}, [], nodes, fixed, [])
	root.free()
	var text := bake._emit_scene_purr("", nodes, fixed, [], [], [], "3d")
	var had := [text.count("asset List<byte> GodotMesh_"), PurrBuildCSharp._mesh_files.size(), text.count("{ baked = GodotMesh_")]
	_check("two bodies of one big mesh: one file", had[0] == 1 and had[1] == 1 and had[2] >= 2, str(had))


# A joint's entities, a line each
func _joint_text(build: PurrBuildCSharp, j: Dictionary, bodies: Dictionary) -> PackedStringArray:
	return PackedStringArray(build._joint(j, bodies, "world_0").map(func(one: Dictionary) -> String: return PurrLowerScene._spawn(one.name, one.parts, one.note)))


func _six_dof() -> void:
	var bob := RigidBody3D.new()
	_shape_3d(bob, BoxShape3D.new())
	var joint := Generic6DOFJoint3D.new()
	joint.name = "Pivot"
	bob.add_child(joint)
	joint.node_a = NodePath("..")
	joint.set_flag_x(Generic6DOFJoint3D.FLAG_ENABLE_ANGULAR_LIMIT, false)
	var build := PurrBuildCSharp.new()
	var bodies := {".": {"name": "bob", "node": {"position": Vector3.ZERO, "rotation": Quaternion.IDENTITY, "body": PurrBuild._body(bob)}}}
	var lines := _joint_text(build, PurrBuild._joint(bob, joint), bodies)
	var text := "\n".join(lines)
	var axis := PurrLower._quat(Quaternion(Vector3.UP, PI / 2.0))
	_check("a 6DOF free to turn about X joins the body to the world with a hinge",
		text.contains("Box3D.Joint { a = bob, b = world_0") and text.contains("Box3D.RevoluteJoint")
			and text.contains("rotationA = " + axis) and text.contains("rotationB = " + axis), text)
	# Turning, Godot's numbers are Box3D's turned over; a joint of one body has it as A in GodotPhysics and as B in Jolt
	joint.set_flag_x(Generic6DOFJoint3D.FLAG_ENABLE_ANGULAR_SPRING, true)
	joint.set_param_x(Generic6DOFJoint3D.PARAM_ANGULAR_SPRING_STIFFNESS, 20.0)
	joint.set_param_x(Generic6DOFJoint3D.PARAM_ANGULAR_SPRING_EQUILIBRIUM_POINT, 0.5)
	joint.set_flag_x(Generic6DOFJoint3D.FLAG_ENABLE_MOTOR, true)
	joint.set_param_x(Generic6DOFJoint3D.PARAM_ANGULAR_MOTOR_TARGET_VELOCITY, 2.0)
	var engine = ProjectSettings.get_setting("physics/3d/physics_engine")
	for way in [["DEFAULT", "a = bob, b = world_0"], ["Jolt Physics", "a = world_0, b = bob"]]:
		ProjectSettings.set_setting("physics/3d/physics_engine", way[0])
		text = "\n".join(_joint_text(build, PurrBuild._joint(bob, joint), bodies))
		_check("a turning spring and motor go Godot's way with the physics engine %s" % way[0],
			text.contains(way[1]) and text.contains("targetAngle = -0.5") and text.contains("motorSpeed = -2.0"), text)
	ProjectSettings.set_setting("physics/3d/physics_engine", engine)
	joint.set_flag_x(Generic6DOFJoint3D.FLAG_ENABLE_ANGULAR_SPRING, false)
	joint.set_flag_x(Generic6DOFJoint3D.FLAG_ENABLE_MOTOR, false)
	joint.set_flag_x(Generic6DOFJoint3D.FLAG_ENABLE_ANGULAR_LIMIT, true)
	joint.set_flag_y(Generic6DOFJoint3D.FLAG_ENABLE_LINEAR_LIMIT, false)
	joint.set_flag_y(Generic6DOFJoint3D.FLAG_ENABLE_LINEAR_SPRING, true)
	joint.set_param_y(Generic6DOFJoint3D.PARAM_LINEAR_SPRING_STIFFNESS, 100.0)
	joint.set_param_y(Generic6DOFJoint3D.PARAM_LINEAR_SPRING_DAMPING, 20.0)
	lines = _joint_text(build, PurrBuild._joint(bob, joint), bodies)
	text = "\n".join(lines)
	_check("a 6DOF spring along Y keeps its stiffness and its damping",
		text.contains("Box3D.PrismaticJoint { targetTranslation = 0.0 }, Box3D.JointDrive { stiffness = 100.0, damping = 20.0 }")
			and build.diagnostics.is_empty(), text)
	joint.set_flag_x(Generic6DOFJoint3D.FLAG_ENABLE_ANGULAR_LIMIT, false)
	var invalid := PurrBuild._joint(bob, joint)
	invalid["scene"] = "res://crane.tscn"
	lines = _joint_text(build, invalid, bodies)
	_check("a 6DOF that both moves and turns names the scene, joint and fix",
		lines.is_empty() and build.diagnostics.size() == 1 and build.diagnostics[0].code == "PGD0075"
			and build.diagnostics[0].file == "res://crane.tscn" and build.diagnostics[0].message.contains("Pivot")
			and build.diagnostics[0].message.contains("Lock extra axes"), str(build.diagnostics))
	build.diagnostics.clear()
	invalid.joint.a = "?MissingBody"
	lines = _joint_text(build, invalid, bodies)
	_check("a 6DOF with a missing body reports the broken path",
		lines.is_empty() and build.diagnostics.size() == 1 and build.diagnostics[0].code == "PGD0076"
			and build.diagnostics[0].message.contains("MissingBody"), str(build.diagnostics))
	bob.free()


# Two of one name that share an AnimationTree and have other clips each play their own
func _one_tree_of_two() -> void:
	var root := Node3D.new()
	var tree := AnimationNodeStateMachine.new()
	var walk := AnimationNodeAnimation.new()
	walk.animation = "walk"
	tree.add_node("Walk", walk)
	tree.resource_path = "res://guards.tres"
	for length: float in [1.0, 2.0]:
		var side := Node3D.new()
		side.name = "Side%d" % length
		root.add_child(side)
		var guard := AnimatableBody3D.new()
		guard.name = "Guard"
		_shape_3d(guard, BoxShape3D.new())
		side.add_child(guard)
		var clips := AnimationLibrary.new()
		clips.add_animation("walk", Animation.new())
		clips.get_animation("walk").length = length
		var player := AnimationPlayer.new()
		player.add_animation_library("", clips)
		var plays := AnimationTree.new()
		plays.active = false
		plays.tree_root = tree
		for child: Node in [Skeleton3D.new(), player, plays, PurrAnimator.new()]:
			guard.add_child(child)
	var bake := PurrBuildCSharp.new()
	var nodes := []
	bake._read_scene(root, {}, {}, [], nodes, [], [])
	var names := nodes.map(func(n: Dictionary) -> String: return n.animator_desc.get("purr_name", ""))
	var lengths := nodes.map(func(n: Dictionary) -> Array: return n.animator_desc.get("clips", []).map(func(clip: Dictionary) -> float: return clip.length))
	_check("two of one name that share an AnimationTree have a controller each", names.size() == 2 and names[0] != "" and names[1] == names[0] + "_2" and lengths == [[1.0], [2.0]], str([names, lengths]))
	root.free()


# What a joint goes with has a variable for it, and one that nothing uses is a warning about a game that is right
func _joint_goes_with() -> void:
	var root := Node3D.new()
	var rope := Node3D.new()
	rope.name = "Rope"
	rope.set_script(_script("res://Rope.cs", "extends Node3D\n"))
	root.add_child(rope)
	var crate := RigidBody3D.new()
	crate.name = "Crate"
	_shape_3d(crate, BoxShape3D.new())
	root.add_child(crate)
	var pin := PinJoint3D.new()
	pin.name = "Pin"
	rope.add_child(pin)
	var shards := "settings\n{\n    shards = true;\n    reach = 4;\n}\n"
	for made: Array in [["a joint goes with the node it's under", "", "../../Crate", [1, 1]],
			["...but not in a sharded match, where that may be on another server than the joint's bodies", shards, "../../Crate", [1, 0]],
			["...and one that joins nothing isn't there", "", "", [0, 0]]]:
		pin.node_a = NodePath(made[2])
		var bake := PurrBuildCSharp.new()
		var nodes := []
		var joints := []
		bake._read_scene(root, {"res://rope.cs": {"name": "Rope", "fields": []}}, {}, [], nodes, [], joints)
		var text := bake._emit_scene_purr(made[1], nodes, [], joints, [], [], "3d")
		var once := RegEx.create_from_string("var (\\w+) = ").search_all(text).map(func(m: RegExMatch) -> String: return m.get_string(1)).filter(
			func(name: String) -> bool: return RegEx.create_from_string("\\b%s\\b" % name).search_all(text).size() == 1)
		_check(made[0], [text.count("Box3D.Joint {"), text.count(".SetParent(node_0, false);")] == made[3] and once.is_empty(), "%s is never used in %s" % [once, text])
	root.free()


func _spawned_pin() -> void:
	var balloon := RigidBody3D.new()
	balloon.position.y = 3
	var tether := PinJoint3D.new()
	tether.name = "Tether"
	balloon.add_child(tether)
	tether.position.y = -3
	tether.node_a = NodePath("..")
	var anchor := StaticBody3D.new()
	anchor.name = "Anchor"
	balloon.add_child(anchor)
	anchor.position.y = -2
	var rope := Node3D.new()
	rope.name = "Rope"
	rope.set_script(_script("res://Rope.cs", "extends Node3D\n"))
	balloon.add_child(rope)
	var knot := PinJoint3D.new()
	knot.name = "Knot"
	rope.add_child(knot)
	for sharded in [false, true]:
		knot.node_a = NodePath("../../Anchor")
		var bake := PurrBuildCSharp.new()
		var scene := _made("Balloon.tscn", false, {"body": PurrBuild._body(balloon)})
		bake._read_scene(balloon, {"res://rope.cs": {"name": "Rope", "fields": []}}, {}, [], scene.nodes, scene.fixed, scene.joints)
		bake._from_root(balloon, scene)
		PurrBuildCSharp._sharded = sharded
		var code := "\n".join(bake._prefab(0, scene))
		PurrBuildCSharp._sharded = false
		var part := RegEx.create_from_string("(?m)^( *)(loose )?entity joint_\\d+ // (Rope/)?Knot").search(code)
		_check("a spawned scene's joint goes with the node it's under, or in a sharded match with the scene (%s)" % sharded,
			part != null and part.get_string(1).length() == (4 if sharded else 8) and (part.get_string(2) != "") == sharded, code)
	knot.node_a = NodePath("")
	for explicit in [false, true]:
		if explicit:
			tether.node_b = NodePath("../Anchor")
		var bake := PurrBuildCSharp.new()
		var scene := _made("Balloon.tscn", false, {"body": PurrBuild._body(balloon)})
		bake._read_scene(balloon, {}, {}, [], scene.nodes, scene.fixed, scene.joints)
		bake._from_root(balloon, scene)
		var code := "\n".join(bake._prefab(0, scene))
		_check("a spawned pin keeps its endpoint and its root (explicit %s)" % explicit,
			code.contains("Box3D.SphericalJoint") and code.contains("Box3D.Joint { a = this.root, b = ")
			and code.contains("Godot.ScenePart { root = this.root, node = -1, holder = this.root };") and
			(code.contains("b = part_0") and code.contains("anchorB = float3(0.0, -1.0, 0.0)") if explicit
			else scene.fixed.is_empty() and code.contains("b = world_0") and code.contains("loose entity world_0")), code)
	balloon.free()


# A joint the match can't hold is said in a C# game's build as in a GDScript game's, never left out (PurrLowerJoints)
func _joints_refused() -> void:
	var root := Node3D.new()
	var bob := RigidBody3D.new()
	bob.name = "Bob"
	_shape_3d(bob, BoxShape3D.new())
	var plain := Node3D.new()
	plain.name = "Plain"
	for n in [bob, plain]:
		root.add_child(n)
	var slider := SliderJoint3D.new()
	slider.name = "Rail"
	slider.node_a = NodePath("../Bob")
	slider.set_param(SliderJoint3D.PARAM_ANGULAR_LIMIT_LOWER, -0.5)
	slider.set_param(SliderJoint3D.PARAM_ANGULAR_LIMIT_UPPER, 0.5)
	var pin := PinJoint3D.new()
	pin.name = "Hook"
	pin.node_a = NodePath("../Bob")
	pin.node_b = NodePath("../Plain")
	var root_2d := Node2D.new()
	var weight := RigidBody2D.new()
	weight.name = "Weight"
	var shape := CollisionShape2D.new()
	shape.shape = CircleShape2D.new()
	weight.add_child(shape)
	var plain_2d := Node2D.new()
	plain_2d.name = "Plain"
	for n in [weight, plain_2d]:
		root_2d.add_child(n)
	var limp := DampedSpringJoint2D.new()
	limp.name = "Limp"
	limp.node_a = NodePath("../Weight")
	limp.stiffness = 0.0
	var pin_2d := PinJoint2D.new()
	pin_2d.name = "Hook"
	pin_2d.node_a = NodePath("../Weight")
	pin_2d.node_b = NodePath("../Plain")
	# A lower limit above the upper limits nothing in Godot 3D, and held the joint or limited it between the two here
	var hinge := HingeJoint3D.new()
	hinge.name = "Door"
	hinge.node_a = NodePath("../Bob")
	hinge.set_flag(HingeJoint3D.FLAG_USE_LIMIT, true)
	hinge.set_param(HingeJoint3D.PARAM_LIMIT_LOWER, 0.5)
	hinge.set_param(HingeJoint3D.PARAM_LIMIT_UPPER, -0.5)
	var six := Generic6DOFJoint3D.new()
	six.name = "Crane"
	six.node_a = NodePath("../Bob")
	six.set_param_z(Generic6DOFJoint3D.PARAM_ANGULAR_LOWER_LIMIT, 0.5)
	six.set_param_z(Generic6DOFJoint3D.PARAM_ANGULAR_UPPER_LIMIT, -0.5)
	var swing := PinJoint2D.new()
	swing.name = "Swing"
	swing.node_a = NodePath("../Weight")
	swing.angular_limit_enabled = true
	swing.angular_limit_lower = 0.5
	swing.angular_limit_upper = -0.5
	for made: Array in [["a slider that may turn", slider, root, "PGD0075", "Rail"], ["a pin to a node with no body", pin, root, "PGD0076", "Plain"],
			["a 2D spring with no stiffness", limp, root_2d, "PGD0075", "Limp"], ["a 2D pin to a node with no body", pin_2d, root_2d, "PGD0076", "Plain"],
			["a hinge whose limits are crossed", hinge, root, "PGD0075", "Door's lower limit, 28.65, is above its upper limit, -28.65"],
			["a 6DOF whose limits are crossed", six, root, "PGD0075", "Crane's lower angular limit on z, 28.65, is above its upper limit, -28.65"],
			["a 2D pin whose limits are crossed", swing, root_2d, "PGD0075", "Swing's lower limit, 28.65, is above its upper limit, -28.65"]]:
		(made[2] as Node).add_child(made[1])
		var bake := PurrBuildCSharp.new()
		var nodes := []
		var fixed := []
		var joints := []
		bake._read_scene(made[2], {}, {}, [], nodes, fixed, joints)
		bake._emit_scene_purr("", nodes, fixed, joints, [], [], "2d" if made[2] is Node2D else "3d")
		_check("%s is refused, by name" % made[0], bake.diagnostics.size() == 1 and bake.diagnostics[0].code == made[3]
			and bake.diagnostics[0].message.contains(made[4]) and bake.diagnostics[0].severity == "error", str(bake.diagnostics))
		(made[2] as Node).remove_child(made[1])
		(made[1] as Node).free()
	root.free()
	root_2d.free()


# A node mirrored by a negative scale (Godot's basis of one has every axis' scale below zero, and a half turn) has its
# shapes as big as they're shown, on the side they're shown
func _mirrored() -> void:
	var root := Node3D.new()
	var wall := StaticBody3D.new()
	wall.name = "Wall"
	wall.transform = Transform3D(Basis.from_scale(Vector3(-2, 1, 1)), Vector3.ZERO)
	_shape_3d(wall, BoxShape3D.new(), Vector3(1, 0, 0))
	_shape_3d(wall, SphereShape3D.new())
	_shape_3d(wall, CapsuleShape3D.new())
	root.add_child(wall)
	# The CollisionShape3D itself mirrored, on a node that isn't
	var post := StaticBody3D.new()
	post.name = "Post"
	_shape_3d(post, BoxShape3D.new(), Vector3(1, 0, 0)).scale = Vector3(-3, 1, 1)
	root.add_child(post)
	var hill := StaticBody3D.new()
	hill.name = "Hill"
	hill.transform = Transform3D(Basis.from_scale(Vector3(-1, 1, 1)), Vector3.ZERO)
	var map := HeightMapShape3D.new()
	map.map_width = 3
	map.map_depth = 2
	map.map_data = PackedFloat32Array([0, 1, 2, 3, 4, 5])
	_shape_3d(hill, map)
	root.add_child(hill)
	var crate := RigidBody3D.new()   # The scene has a node of the match in it
	_shape_3d(crate, BoxShape3D.new())
	root.add_child(crate)
	var bake := PurrBuildCSharp.new()
	var nodes := []
	var fixed := []
	bake._read_scene(root, {}, {}, [], nodes, fixed, [])
	var text := bake._emit_scene_purr("", nodes, fixed, [], [], [], "3d")
	var line := func(name: String) -> String:
		for l in text.split("\n"):
			if l.contains("// " + name):
				return l
		return ""
	_check("a mirrored box, sphere and capsule are as big as they're shown", line.call("Wall").contains("Box3D.Box { size = float3(2.0, 1.0, 1.0), offset = float3(-2.0, 0.0, 0.0)")
		and line.call("Wall").contains("Box3D.Sphere { radius = 1.0") and line.call("Wall").contains("Box3D.Capsule { radius = 1.0, height = 2.0"), line.call("Wall"))
	_check("a mirrored CollisionShape3D is as big as it's shown", line.call("Post").contains("Box3D.Box { size = float3(3.0, 1.0, 1.0), offset = float3(1.0, 0.0, 0.0)"), line.call("Post"))
	# The map's points the other way along x, its up still up, and each square cut along its other diagonal
	var hill_line: String = line.call("Hill")
	var asset := ""
	for file: String in PurrBuildCSharp._mesh_files:
		if file.begins_with("GodotTerrain"):
			asset = file
	var bytes: PackedByteArray = PurrBuildCSharp._mesh_files.get(asset, PackedByteArray())
	var heights := bytes.slice(8 + 16 + 12, 8 + 16 + 12 + 24).to_float32_array() if bytes.size() >= 60 else PackedFloat32Array()
	_check("a mirrored height map's points are where they're shown", not hill_line.contains("scale = float3(-") and hill_line.contains("rotation = quaternion(0.0, 0.0, 0.0, ")
		and heights == PackedFloat32Array([2, 1, 0, 5, 4, 3]), "%s %s" % [hill_line, heights])
	root.free()


# A 2D node under scaled ones is shown as big as in its scene, mirrored ones too: its place, turn and scale are the
# world's, as a GDScript game's (PurrBuild2D.place_of), since the runner puts it in the world by them
func _scaled_2d() -> void:
	var crate := _script("res://Crate2D.cs", "extends Node2D\n")
	var by_path := {"res://crate2d.cs": {"name": "Crate2D", "fields": []}}
	for scale in [Vector2(2, 2), Vector2(-1, 1)]:
		var root := Node2D.new()
		var holder := Node2D.new()
		holder.name = "Holder"
		holder.scale = scale
		holder.position = Vector2(30, 0)
		root.add_child(holder)
		for made in [Node2D.new(), RigidBody2D.new(), StaticBody2D.new()]:
			made.name = made.get_class()
			made.position = Vector2(3, 4)
			made.rotation = 0.5
			if made is Node2D and not made is CollisionObject2D:
				made.set_script(crate)
			else:
				_shape(made, Vector2(2, 1))
			holder.add_child(made)
		var nodes := []
		var fixed := []
		PurrBuildCSharp.new()._read_scene(root, by_path, {}, [], nodes, fixed, [])
		for n in nodes + fixed:
			var put := Transform2D(n.angle, n.scale, 0.0, n.position)
			var shown := PurrBuild2D.world_of(root, root.get_node(n.path))
			_check("a %s under a node scaled %s is as big as it's shown" % [n.name, scale], put.is_equal_approx(shown), "it's put at %s, and shown at %s" % [put, shown])
		_check("...each of the three", nodes.size() == 2 and fixed.size() == 1, "%s and %s" % [nodes, fixed])
		root.free()


# A node dragged into an [Export] field: what its class's EarlySpawned wrote at its birth stays, as only the fields that
# hold nodes are written once all are spawned
func _links_kept() -> void:
	var bake := PurrBuildCSharp.new()
	var gun := {"class": "Gun", "fields": {"ammo": "3"}, "links": {"mount": "Car", "wheels": ["Car", ""]}}
	var nodes := []
	for name in ["Car", "Gun"]:
		nodes.append({"id": 1, "path": name, "name": name, "class": name, "chain_comps": [gun] if name == "Gun" else [], "components": [], "behavior_agent": false, "animator": false,
			"animator_desc": {}, "flat": false, "position": Vector3.ZERO, "rotation": Quaternion.IDENTITY, "scale": Vector3.ONE, "body": {}, "parent": ""})
	var text := bake._emit_scene_purr("", nodes, [], [], [], [], "none")
	_check("the nodes in a component's fields are sent to it, not written over it whole", text.count("Gun { ") == 1 and text.contains(".Send(GodotLinks.Set0 { mount = ")
		and text.contains("if (linked.mount == default) linked.mount = e.mount;") and text.contains("if (linked.wheels.count == 0) linked.wheels = e.wheels;"), text)
	var made := _made("res://gun.tscn", false, {"root": {"chain_comps": [gun], "components": []}, "nodes": [nodes[0].merged({"chain_comps": [gun]}, true)]})
	made.nodes[0].path = "Car"
	text = "\n".join(bake._prefab(0, made))
	_check("...and in the prefab of a scene code makes", text.count("Gun { ammo = 3, mount = part_0, wheels = [part_0, default] };") == 2, text)

	# A C# field says which class its node has, by a name its own namespace may leave out
	var game := """component Loose
{
    Entity<Arena.Parts.Gun> Weapon;
    int seen;
}

namespace Arena.Parts
{
    component Gun
    {
        int Rounds = 1;
        Entity<Arena.Kit> Holder;
        [Owner] Entity<Gun> Twin;
        Entity<Kit> Near;
        List<Entity<Gun>> Pair;
        List<Entity<Gun>> Four = [default, default];
        Entity Heavy;
    }

    system Gun_Step(Gun gun)
    {
        Entity<Gun> other = gun.Twin;
    }
}

namespace Arena
{
    component Kit
    {
        Entity<Arena.Parts.Gun> Weapon;
    }
}
"""
	var types := PurrBuildCSharp._node_field_types(game)
	_check("a field's class is read from the game's text, by its whole name", types == {"Loose": {"Weapon": "Entity<Arena.Parts.Gun>"},
		"Arena.Parts.Gun": {"Holder": "Entity<Arena.Kit>", "Twin": "Entity<Arena.Parts.Gun>", "Near": "Entity<Arena.Kit>", "Pair": "List<Entity<Arena.Parts.Gun>>",
			"Four": "List<Entity<Arena.Parts.Gun>>", "Heavy": "Entity"}, "Arena.Kit": {"Weapon": "Entity<Arena.Parts.Gun>"}}, str(types))
	var typed := {"class": "Arena.Parts.Gun", "fields": {}, "links": {"Holder": "Car", "Pair": ["Car", ""], "Heavy": "Car"}}
	for n in nodes:
		n.chain_comps = [typed] if n.name == "Gun" else []
	text = bake._emit_scene_purr(game, nodes, [], [], [], [], "none")
	_check("...and the event that brings its node has the field's own type",
		text.contains("event Set0 { Entity<Arena.Kit> Holder; List<Entity<Arena.Parts.Gun>> Pair; Entity Heavy; }")
		and RegEx.create_from_string("Set0 \\{ Holder = Entity<Arena\\.Kit>\\((node_\\d+)\\), Pair = \\[Entity<Arena\\.Parts\\.Gun>\\(\\1\\), default\\], Heavy = \\1 \\}").search(text) != null, text)


func _shape_3d(body: Node3D, shape: Shape3D, at := Vector3.ZERO) -> CollisionShape3D:
	var c := CollisionShape3D.new()
	c.shape = shape
	c.position = at
	body.add_child(c)
	return c


# A C# game's scene changes (PurrBuildCSharp._levels_of, _emit_scene_purr): each scene a constant path names or a value may be is
# a level, numbered after the main scene; the calls to a path become SceneLoads.To(k), a value is told by the prefab it is, one with
# nothing in it where code makes none of it, and a missing scene is an error.
func _levels() -> void:
	var enemy := PackedScene.new()
	var its_root := Node3D.new()
	enemy.pack(its_root)
	its_root.free()
	ResourceSaver.save(enemy, "res://tests/enemy.tscn")
	var b := PurrBuildCSharp.new()
	var text := "command() A_Next(PlayerID sender)\n{\n    Godot.Levels.Named(\"res://bullet.tscn\");\n" \
		+ "    Godot.Levels.Packed(portal.NextLevel);\n    Godot.Levels.Named(\"res://main.tscn\");\n    SceneLoads.Again();\n}\n"
	var levels := b._levels_of(text, "res://main.tscn", ["res://main.tscn", "res://bullet.tscn", "res://tests/enemy.tscn"], {}, {}, [])
	_check("levels: the main scene, the one a path names and the one a value may be", levels.map(func(l: Dictionary) -> String: return l.path) \
		== ["res://main.tscn", "res://bullet.tscn", "res://tests/enemy.tscn"], str(levels.map(func(l: Dictionary) -> String: return l.path)))
	_check("levels: calls numbered", b._level_text.count("SceneLoads.To(1)") == 1 and b._level_text.contains("Godot.Levels.Packed(portal.NextLevel)") and b._level_text.contains("SceneLoads.To(0)") \
		and b._level_text.contains("SceneLoads.Again()") and not b._level_text.contains("Named("), b._level_text)
	var purr := b._emit_scene_purr("component GodotSource { int node; }\n", [], [], [], [], [], "none", levels)
	_check("levels: scenes declared", purr.contains("[SceneNumber(1, \"") and purr.contains(", \"res://bullet.tscn\")] scene GodotLevel1 { }") and purr.contains("this.Add(GodotSource { node = -2 })") \
		and purr.contains("this.Add(GodotSource { node = -3 })"), purr)
	_check("levels: a value is told by its prefab", purr.contains("    int OfScene(Prefab scene)\n    {\n        if (scene == GodotScenes.Scene_main) return 0;\n"
		+ "        if (scene == GodotScenes.Scene_bullet) return 1;\n        if (scene == GodotScenes.Scene_tests__enemy) return 2;\n        return -1;") and purr.contains("void Packed(Prefab scene)")
		and purr.contains("Purr: ChangeSceneToPacked was given no scene") and ["main", "bullet", "tests__enemy"].all(func(n: String) -> bool: return purr.contains("    prefab Scene_%s { }" % n))
		and not purr.contains("void Join("), purr)
	var made := b._emit_scene_purr("component GodotSource { int node; }\n", [], [], [], [_made("res://bullet.tscn", false)], [], "none", levels)
	_check("levels: one code makes too is the prefab it is", not made.contains("prefab Scene_bullet { }") and made.contains("prefab Scene_bullet") and made.contains("prefab Scene_tests__enemy { }")
		and made.contains("if (scene == GodotScenes.Scene_bullet) return 1;"), made)
	b._level_text = "void A() { Godot.Levels.Join(made, loadedScenes); }"
	var joins := b._emit_scene_purr("component GodotSource { int node; }\nscene Arena { }\n", [], [], [], [], [], "none", levels)
	_check("levels: a node joins the current scene", joins.contains("void Join(Entity node, SceneLoads.Scenes scenes)") and joins.contains("event(EarlySpawned) Begun(with Arena, ")
		and not joins.contains("int OfScene("), joins)
	var bad := PurrBuildCSharp.new()
	var none := bad._levels_of("x\n    Godot.Levels.Named(\"res://tests/scenes/missing.tscn\");\n    Godot.Levels.Packed(GodotScenes.Scene_nope);\n",
		"res://main.tscn", ["res://nope.tscn", "res://tests/scenes/missing.tscn"], {}, {}, [])
	var said := " | ".join(bad.diagnostics.map(func(d: Dictionary) -> String: return str(d.message)))
	_check("levels: a missing scene refused, by a path and as a value", none.is_empty() and bad.diagnostics.size() == 2 and said.contains("no scene at `res://tests/scenes/missing.tscn` to change to") \
		and said.contains("no scene at `res://nope.tscn` to change to"), said)
	var plain := PurrBuildCSharp.new()
	_check("levels: a game changing no scene has none", plain._levels_of("command() A_Go(PlayerID sender) { }", "res://main.tscn", [], {}, {}, []).is_empty() \
		and plain._emit_scene_purr("component GodotSource { int node; }\n", [], [], [], [], [], "none").find("Godot.Levels") < 0, "")
	# Match.TimeSinceLevelLoad read in a game that changes no scene: the main scene is the one level, and SceneLoads keeps
	# the match's time as a scene opens, which follows its scale
	var since := PurrBuildCSharp.new()
	var read := "system A_Tick(SceneLoads.Scenes loadedScenes, Time time)\n{\n    var s = (time.now - loadedScenes.loadedAt);\n}\n"
	var one := since._levels_of(read, "res://main.tscn", [], {}, {}, [])
	var read_purr := since._emit_scene_purr("component GodotSource { int node; }\n", [], [], [], [], [], "none", one)
	_check("levels: Match.TimeSinceLevelLoad reads SceneLoads'", one.size() == 1 and read_purr.contains("string SceneName(SceneLoads.Scenes scenes)") \
		and not read_purr.contains("loadedAt"), read_purr)


# The whole of a game's scenes, from what purr-cs says of its fields and paths: two nodes that change to a scene each, one that a level
# in turn has a node change to, one that code instantiates too, and one named in the code
func _own_levels() -> void:
	var script := _script("res://Portal.cs", "extends Node3D\n@export var NextLevel: PackedScene\n@export var Both: PackedScene\n")
	var by_path := {}
	var save := func(name: String, next: Array) -> void:
		var root := Node3D.new()
		root.name = name.to_pascal_case()
		for held: Array in next:
			var portal := Node3D.new()
			portal.name = "Portal"
			portal.set_script(script)
			portal.NextLevel = by_path.get(held[0])
			portal.Both = by_path.get(held[1])
			root.add_child(portal, true)
			portal.owner = root
		var packed := PackedScene.new()
		packed.pack(root)
		root.free()
		packed.take_over_path("res://%s.tscn" % name)
		by_path[name] = packed
	save.call("last", [])
	save.call("crate", [])
	save.call("lava", [["last", ""]])
	save.call("ice", [])
	save.call("bonus", [])
	save.call("lobby", [["lava", ""], ["ice", "crate"]])
	var main: Variant = ProjectSettings.get_setting("application/run/main_scene", "")
	ProjectSettings.set_setting("application/run/main_scene", "res://lobby.tscn")
	var manifest := {"loaded": [], "levels": ["res://bonus.tscn"], "loadedAs": [], "prefabFields": [
		{"class": "Portal", "field": "NextLevel", "of": "", "shape": "one", "needed": true, "level": "only", "made": "GetTree().ChangeSceneToPacked(NextLevel)", "file": "Portal.cs", "line": 9},
		{"class": "Portal", "field": "Both", "of": "", "shape": "one", "level": "too", "made": "Both.Instantiate()", "file": "Portal.cs", "line": 12}],
		"identities": {"identities": [{"name": "Portal", "file": "Portal.cs", "fields": [{"name": "NextLevel", "kind": "prefab", "shape": 0}, {"name": "Both", "kind": "prefab", "shape": 0}]}], "shapes": [{"form": "prefab"}]}}
	var game := "component Portal { Prefab NextLevel; Prefab Both; }\nvoid Go(Portal portal) { Godot.Levels.Packed(portal.NextLevel); Godot.Levels.Packed(GodotScenes.Scene_bonus); }\n"
	var bake := PurrBuildCSharp.new()
	var shown := bake._bake_scenes(manifest, game, "res://tests/own_levels.purr")
	ProjectSettings.set_setting("application/run/main_scene", main)
	var text := FileAccess.get_file_as_string("res://tests/own_levels.purr")
	DirAccess.remove_absolute("res://tests/own_levels.purr")
	_check("own levels: each scene a node, a level's or the code may change to is one", shown.get("levels", []).map(func(l: Dictionary) -> String: return l.path)
		== ["res://lobby.tscn", "res://bonus.tscn", "res://lava.tscn", "res://ice.tscn", "res://crate.tscn", "res://last.tscn"] and bake.diagnostics.is_empty(), "%s %s" % [shown.get("levels"), bake.diagnostics])
	_check("own levels: each node has its own", text.contains("Portal { NextLevel = GodotScenes.Scene_lava, Both = default }") and text.contains("Portal { NextLevel = GodotScenes.Scene_ice, Both = GodotScenes.Scene_crate }")
		and text.contains("Portal { NextLevel = GodotScenes.Scene_last, Both = default }"), text)
	_check("own levels: each is a prefab, a whole one where code makes it", ["bonus", "lava", "ice", "last"].all(func(n: String) -> bool: return text.contains("prefab Scene_%s { }" % n))
		and not text.contains("prefab Scene_crate { }") and text.contains("prefab Scene_crate") and text.contains("if (scene == GodotScenes.Scene_ice) return 3;"), text)


# The root of the scene each node was placed in (Godot's `Owner`), said in a game that adds nodes to one: a scene placed in another
# owns its own nodes, and the root of one owns its SimulatedComponents, in a scene of the match and in one that code makes
func _owners() -> void:
	var script := _script("res://Gun.cs", "extends Node3D\n")
	var motor := _script("res://Motor.cs", "extends Node\n")
	var by_path := {"res://gun.cs": {"name": "Gun", "fields": []}, "res://motor.cs": {"name": "Motor", "fields": []}}
	var root := Node3D.new()
	var place := func(name: String, node: Node, its: Script, under: Node, owner: Node) -> Node:
		node.name = name
		node.set_script(its)
		under.add_child(node)
		node.owner = owner
		return node
	var room: Node = place.call("Room", Node3D.new(), script, root, root)
	room.scene_file_path = "res://room.tscn"
	var gun: Node = place.call("Gun", Node3D.new(), script, room, room)
	place.call("Motor", Node.new(), motor, room, room)
	place.call("Motor", Node.new(), motor, gun, room)
	place.call("Loose", Node3D.new(), script, root, root)
	var bake := PurrBuildCSharp.new()
	var nodes := []
	bake._read_scene(root, by_path, {}, [], nodes, [], [])
	root.free()
	var game := "component GodotSource { int node; }\nvoid A(World world) { Godot.PutOwned(world, made, this); }\n"
	var text := bake._emit_scene_purr(game, nodes, [], [], [], [], "none")
	var line := func(path: String) -> String:
		var its := Array(text.split("\n")).filter(func(l: String) -> bool: return l.ends_with("// " + path))
		return its[0] if its.size() == 1 else ""
	var named := RegEx.create_from_string("var (node_\\d+) = Spawn").search(line.call("Room"))
	_check("a node's owner is the scene it was placed in, where the match has its root", named != null and line.call("Room/Gun").contains("Godot.SceneOwner { root = %s }" % (named.get_string(1) if named != null else ""))
		and line.call("Room").contains("Godot.SceneOwner { parts = true }") and not line.call("Loose").contains("SceneOwner"), text)
	var made := _made("res://room.tscn", false, {"root": nodes[0]})
	text = bake._emit_scene_purr(game, [], [], [], [made], [], "none")
	_check("...and in a scene code makes", text.contains("Godot.SceneOwner { parts = true };"), text)
	var beside := "component GodotSource { int node; }\nvoid A(World world) { Godot.KeepBesideOwner(world, made, this); }\n"
	text = bake._emit_scene_purr(beside, nodes, [], [], [], [], "none")
	_check("a game that adds nodes beside one, too: what the scene the match has owns itself is marked", text.count("placed = true") == 2
		and RegEx.create_from_string("SceneOwner { parts = true, placed = true }.*// Room\n").search(text) != null and RegEx.create_from_string("SceneOwner { placed = true }.*// Loose\n").search(text) != null, text)
	var top := Node3D.new()
	top.set_script(script)
	place.call("Motor", Node.new(), motor, top, top)
	var tops := []
	bake._read_scene(top, by_path, {}, [], tops, [], [])
	top.free()
	text = bake._emit_scene_purr(beside, tops, [], [], [], [], "none")
	_check("...its root's own nodes too", text.contains("Godot.SceneOwner { parts = true, partsPlaced = true }"), text)
	text = bake._emit_scene_purr(beside, [], [], [], [made], [], "none")
	_check("...and nothing of a scene that code makes", text.contains("Godot.SceneOwner { parts = true };") and not text.to_lower().contains("placed = true"), text)
	text = bake._emit_scene_purr("component GodotSource { int node; }\n", nodes, [], [], [made], [], "none")
	_check("...said in no game that adds none to one", not text.contains("SceneOwner"), text)


# A body stands in the world in the match, under nothing: it's freed and kept with the node it's under in Godot, as a
# GDScript game's is (carried_cases.gd), and says nothing where no code does either to that node
func _leaves() -> void:
	var by_path := {"res://gun.cs": {"name": "Gun", "fields": []}}
	var root := Node3D.new()
	var gun := Node3D.new()
	gun.name = "Gun"
	gun.set_script(_script("res://Gun.cs", "extends Node3D\n"))
	root.add_child(gun)
	var ball := RigidBody3D.new()
	ball.name = "Ball"
	_shape_3d(ball, SphereShape3D.new())
	gun.add_child(ball)
	var bake := PurrBuildCSharp.new()
	var before := "component GodotSource { int node; }\nsystem Gun_End(with Gun)\n{\n    "
	for code: Array in [["this.Destroy();", true], ["Scene.Keep(this);\n    Godot.KeepParts(this);", true], ["Debug.Log(\"\");", false]]:
		var nodes := []
		var fixed := []
		var game: String = before + code[0] + "\n}\n"
		bake._read_scene(root, by_path, {}, [], nodes, fixed, [])
		bake._settle(nodes, fixed, {}, PurrLowerCarried.moves(game), "main.tscn")
		var text := bake._emit_scene_purr(game, nodes, fixed, [], [], [], "none")
		_check("a body under a node of the scene leaves with it (%s)" % code[0].replace("\n    ", " "),
			text.contains(".Add(Godot.GoesWith { node = ") == code[1] and text.contains(".Add(Godot.TakesAlong { });") == code[1] and text.contains("// it leaves with Gun\n") == code[1], text)
	root.free()


# A node whose C# keeps it when the scene changes (`Reparent(GetTree().Root)`, its identity's `keeps`, or its base's),
# under another in its scene file or in a scene code instantiates: the build says so, in C#'s words; one at the top is kept
func _keeps() -> void:
	var by_name := {"Score": {"name": "Score", "keeps": {"file": "Score.cs", "line": 31}}, "Bonus": {"name": "Bonus", "base": "Score"},
		"Label": {"name": "Label"}}
	var nodes := [{"path": "Hud/Score", "class": "Score"}, {"path": "Score", "class": "Score"}, {"path": "Hud/Bonus", "class": "Bonus"},
		{"path": "Hud/Label", "class": "Label"}]
	var said := PurrBuildCSharp.keep_problems(nodes, "res://main.tscn", by_name).map(func(d: Dictionary) -> String: return "%s %s %s" % [d.file, d.code, d.message])
	_check("keeps: a nested node and its subclass refused, in C#'s words", said.size() == 2 and said[0].begins_with("res://main.tscn PGD0114 Hud/Score has Score") \
		and said[0].contains("`Reparent(GetTree().Root)` (Score.cs:31)") and said[0].contains("it is under Hud") and said[1].contains("Hud/Bonus has Bonus"), "\n    ".join(said))
	var made := PurrBuildCSharp.keep_problems([{"path": "Gun", "class": "Score"}], "res://enemy.tscn", by_name, true)
	_check("keeps: one nested in a scene code instantiates refused", made.size() == 1 and str(made[0].message).contains("under this scene's root"), str(made))


# What puts a body at `position` and `rotation` in the match, and the shapes past its first of a kind, each a Part of "%s"
func _body(n: Dictionary) -> PackedStringArray:
	return PackedStringArray(PurrBuildCSharp._writer()._place(n, "position", "rotation"))


func _beside(n: Dictionary) -> Array:
	return PurrBuildCSharp._writer()._parts(n).map(func(part: Array) -> String: return "Box%s.Part { of = %%s }, %s" % ["2D" if n.flat else "3D", ", ".join(part)])


# A scene code makes as the bake describes one (PurrBuildCSharp._made_scene), with `its` own
func _made(path: String, flat: bool, its := {}) -> Dictionary:
	var out := {"path": path, "class": "", "flat": flat, "body": {}, "root": {}, "nodes": [], "fixed": [], "joints": [], "shape_parts": {},
		"scale": Vector2.ONE if flat else Vector3.ONE, "position": Vector2.ZERO if flat else Vector3.ZERO, "rotation": Quaternion.IDENTITY, "angle": 0.0}
	return out.merged(its, true)


func _check(what: String, held: bool, why: String) -> void:
	if held:
		print("ok: " + what)
	else:
		_failed += 1
		printerr("FAIL: %s:\n    %s" % [what, why])


func _floating_character() -> void:
	var adrift := CharacterBody2D.new()
	adrift.motion_mode = CharacterBody2D.MOTION_MODE_FLOATING
	_shape(adrift, Vector2(20, 40))
	_has("a floating CharacterBody2D: its motion mode and its Wall Min Slide Angle", adrift, ["floating = true, wallMinSlide = 0.2617"])


func _shape(body: Node2D, size: Vector2, at := Vector2.ZERO) -> CollisionShape2D:
	var box := RectangleShape2D.new()
	box.size = size
	var c := CollisionShape2D.new()
	c.shape = box
	c.position = at
	body.add_child(c)
	return c


# What `body` is written as has each of `wanted`, and the parts beside it each of `parts`
func _has(what: String, body: Node2D, wanted: Array, parts: Array = []) -> void:
	var root := Node2D.new()
	root.add_child(body)
	var b := PurrBuild2D._body(root, body)
	var n := {"name": "Body", "class": "Thing", "flat": true, "position": Vector2.ZERO, "angle": 0.0, "scale": Vector2.ONE, "body": b}
	var own := _resolved(", ".join(_body(n)), true)
	var beside := "\n".join(_beside(n))
	var missing := wanted.filter(func(w): return not own.contains(w)) + parts.filter(func(w): return not beside.contains(w))
	if missing.is_empty():
		print("ok: " + what)
	else:
		_failed += 1
		printerr("FAIL: %s:\n    no %s\n    it's %s\n    beside it %s" % [what, "\n    no ".join(missing), own, beside])
	root.free()


# A SimulatedComponent child (a plain Node with a simulated class's script) is no entity of its own: its component, with
# what the Inspector set on it, is on its parent's. A plain Node3D or Node2D with one is an entity where it is, with no
# class's component, as a GDScript game's; one under a node the match has no entity for (a plain Node) is said, as
# PurrBuild._stray_component says a GDScript game's. The scripts here stand for C# ones (a script is found by its path,
# as purr-cs's manifest names its file)
func _components() -> void:
	var guard := _script("res://Guard.cs", "extends Node3D\nvar Strength := 1\nvar Clue: Node\n")
	var stun := _script("res://Stunnable.cs", "extends Node\nvar Hits := 1\n")
	var by_path := {"res://guard.cs": {"name": "Guard", "fields": [{"name": "Strength", "kind": "state", "shape": -1}]},
		"res://stunnable.cs": {"name": "Stunnable", "fields": [{"name": "Hits", "kind": "state", "shape": -1}]}}
	var root := Node3D.new()
	var g := Node3D.new()
	g.name = "Guard"
	g.set_script(guard)
	g.set("Strength", 3)
	root.add_child(g)
	_stun(g, "Stun", stun, 4)
	var post := Node3D.new()
	post.name = "Post"
	post.position = Vector3(1, 2, 3)
	root.add_child(post)
	_stun(post, "Stun", stun, 6)
	var holder := Node.new()
	holder.name = "Holder"
	root.add_child(holder)
	_stun(holder, "Lost", stun, 1)
	var flat := Node2D.new()
	flat.name = "Flat"
	root.add_child(flat)
	flat.position = Vector2(40, 50)
	_stun(flat, "Stun", stun, 1)
	var build := PurrBuildCSharp.new()
	var nodes := []
	build._read_scene(root, by_path, {}, [], nodes, [], [])
	var written := build._emit_scene_purr("", nodes, [], [], [], [], "3d")
	_check("a SimulatedComponent child: its component, with its Inspector's value, on its parent's entity",
		nodes.size() == 3 and written.contains("Guard { Strength = 3 }, Stunnable { Hits = 4 }") and nodes[0].components[0].path == "Guard/Stun", written)
	_check("a plain Node3D with a SimulatedComponent child: an entity where it is, with only the component",
		nodes.size() == 3 and written.contains("    Spawn(Transform { localPosition = float3(1.0, 2.0, 3.0), localRotation = quaternion(0.0, 0.0, 0.0, 1.0), localScale = float3(1.0, 1.0, 1.0) }, Stunnable { Hits = 6 }, GodotSource { ")
			and nodes[1]["class"] == "" and nodes[1].get("parent", "") == "", written)
	var said := build.diagnostics.map(func(d): return d.message)
	var wanted := "Purr: %s (Stunnable.cs, a SimulatedComponent) isn't right under a simulated node, whose entity its fields go on. Move it under the simulated node or body it belongs to, in "
	_check("a plain Node2D with one: an entity where it is, with only the component",
		nodes.size() == 3 and written.contains("localScale = float3(1.0, 1.0, 1.0) }, Stunnable { Hits = 1 }, GodotSource { ") and nodes[2]["class"] == "" and nodes[2].flat, written)
	_check("a SimulatedComponent under a plain Node: said, with where it goes, as a GDScript game's",
		said.size() == 1 and said[0].begins_with(wanted % "Holder/Lost"), str(said))
	# In a scene that code makes, a root whose field holds a SimulatedComponent child: both are on the root's entity
	g.set("Clue", g.get_node("Stun"))
	by_path["res://guard.cs"].fields.append({"name": "Clue", "kind": "state", "shape": -1})
	var prefab := PurrBuildCSharp.new()
	prefab._link_types = {"Guard": {"Clue": "Entity<Stunnable>"}}
	var parts := []
	prefab._read_scene(g, by_path, {}, [], parts, [], [])
	var made := "\n".join(prefab._prefab(0, _made("res://guard.tscn", false, {"class": "Guard", "root": parts[0]})))
	_check("a spawned root's field that holds its own component is its entity",
		prefab.diagnostics.is_empty() and made.contains("Clue = this.root }") and made.contains("    Stunnable { Hits = 4 };"), str(prefab.diagnostics) + made)
	root.free()


# A .purr component's node in a C# game: the component by its .purr name, with each kind of value the Inspector sets, a
# struct's by its fields' own properties
func _purr_components() -> void:
	var player := _script(PurrSchema.NODES.path_join("Duel/DuelPlayer.cs"), """extends Node
var health := 7
var owned_ := 2
var nobody_ := 0
var at := Vector2i(1, 2)
var cell := Vector3i(3, 4, 5)
var weights := Vector4(1, 2, 3, 4)
var tint := Color(1, 0.5, 0)
var hits_: Array = [1, 2]
var none_: Array = []
var worth_ := {2: 0.5}
var stats__armor := 3.5
var stats__inner__small := 8
var spare_ := 5
var stats__own := 6
""")
	var shapes := [{"form": "struct", "type": "Duel.Stats", "fields": [{"name": "armor", "shape": -1}, {"name": "inner", "shape": 1}, {"name": "own", "shape": -1}]},
		{"form": "struct", "type": "Duel.Inner", "fields": [{"name": "small", "shape": -1}]}, {"form": "enum", "type": "Duel.Team"},
		{"form": "list", "element": -1}, {"form": "map", "key": 2, "element": -1}, {"form": "value", "type": "PlayerID"}]
	var fields := []
	for f in [["health", -1], ["owned", 5], ["nobody", 5], ["at", -1], ["cell", -1], ["weights", -1], ["tint", -1], ["hits", 3], ["none", 3], ["worth", 4], ["stats", 0],
			["spare", -1], ["spare_", -1], ["stats__own", -1]]:   # (its own by the names the Inspector's have)
		fields.append({"name": f[0], "kind": "state", "shape": f[1]})
	var file := PurrSchema.NODES.trim_prefix("res://").path_join("Duel/DuelPlayer.cs")
	var by_path := {("res://" + file).to_lower(): {"name": "Duel.Player", "file": file, "component": true, "fields": fields}}
	var root := Node3D.new()
	var post := Node3D.new()
	post.name = "Post"
	root.add_child(post)
	var own := Node.new()
	own.name = "Player"
	own.set_script(player)
	post.add_child(own)
	var build := PurrBuildCSharp.new()
	var nodes := []
	build._read_scene(root, by_path, {}, shapes, nodes, [], [])
	var written := build._emit_scene_purr("", nodes, [], [], [], [], "3d")
	var wanted := "Duel.Player { health = 7, owned = PlayerID(1), nobody = default, at = int2(1, 2), cell = int3(3, 4, 5), " \
		+ "weights = float4(1.0, 2.0, 3.0, 4.0), tint = Color(1.0, 0.5, 0.0, 1.0), hits = [1, 2], none = [], " \
		+ "worth = [Duel.Team(2): 0.5], stats = Duel.Stats { armor = 3.5, inner = Duel.Inner { small = 8 } }, spare_ = 5, stats__own = 6 }"
	_check("a .purr component's node in a C# game: its component, with every kind of value the Inspector set",
		build.diagnostics.is_empty() and nodes.size() == 1 and written.contains(wanted), str(build.diagnostics) + written)
	var held: Dictionary = PurrBuildCSharp._read_chain(root, own, by_path.values()[0], by_path, {}, shapes, {})[0]
	_check("...and what an animation can set of it, the fields of a struct each by its own name", held.typed.get("stats__inner__small") == ["stats.inner.small", "", false]
		and held.typed.get("stats__own") == ["stats__own", "", false] and held.typed.get("at") == ["at", "", false] and not held.typed.has("stats"), str(held.typed))
	root.free()


# A 3D body's speed set in the Inspector starts it moving, as a GDScript game's (PurrLower._place)
func _speeds_3d() -> void:
	var rock := _script("res://Rock.cs", "extends RigidBody3D\n")
	var by_path := {"res://rock.cs": {"name": "Rock", "fields": []}}
	var root := Node3D.new()
	var r := RigidBody3D.new()
	r.name = "Rock"
	r.set_script(rock)
	r.linear_velocity = Vector3(1, 2, 3)
	r.angular_velocity = Vector3(0, 1, 0)
	_shape_3d(r, SphereShape3D.new())
	root.add_child(r)
	var build := PurrBuildCSharp.new()
	var nodes := []
	build._read_scene(root, by_path, {}, [], nodes, [], [])
	var written := build._emit_scene_purr("", nodes, [], [], [], [], "3d")
	_check("a 3D body's Inspector velocity and spin are where it starts",
		written.contains("velocity = float3(1.0, 2.0, 3.0)") and written.contains("angularVelocity = float3(0.0, 1.0, 0.0)"), written)
	root.free()


# A RigidBody3D's Inspector settings, in a C# game's bake and a GDScript game's: the project's default damping added to
# the body's (Combine) or not (Replace), its own center of mass, Continuous CD, Can Sleep off, Sleeping, Freeze by its
# mode; a custom inertia and a constant force refused, in 2D too; and the project's gravity, which way it points
func _settings_3d() -> void:
	var root := Node3D.new()
	var r := RigidBody3D.new()
	r.name = "Rock"
	r.mass = 3.0
	r.linear_damp = 0.4
	r.angular_damp_mode = RigidBody3D.DAMP_MODE_REPLACE
	r.angular_damp = 2.0
	r.center_of_mass_mode = RigidBody3D.CENTER_OF_MASS_MODE_CUSTOM
	r.center_of_mass = Vector3(0, -0.5, 0)
	r.continuous_cd = true
	r.can_sleep = false
	r.axis_lock_angular_x = true
	_shape_3d(r, SphereShape3D.new())
	root.add_child(r)
	var napping := RigidBody3D.new()
	napping.name = "Napping"
	napping.sleeping = true
	_shape_3d(napping, SphereShape3D.new())
	root.add_child(napping)
	for mode in [RigidBody3D.FREEZE_MODE_STATIC, RigidBody3D.FREEZE_MODE_KINEMATIC]:
		var frozen := RigidBody3D.new()
		frozen.name = "Frozen%d" % mode
		frozen.freeze_mode = mode
		frozen.freeze = true
		_shape_3d(frozen, SphereShape3D.new())
		root.add_child(frozen)
	var rock := "mass = 3.0, automaticCenterOfMass = false, centerOfMass = float3(0.0, -0.5, 0.0), linearDamping = 0.5, angularDamping = 2.0, bullet = true }"
	var napped := "mass = 1.0, linearDamping = 0.1, angularDamping = 0.1, asleep = true }"
	var cs := []
	for body in root.get_children():
		cs.append(", ".join(_body({"body": PurrBuild._body(body), "flat": false, "position": Vector3.ZERO, "rotation": Quaternion.IDENTITY, "scale": Vector3.ONE})))
	_check("a 3D body's Inspector settings, baked for C#", rock in cs[0] and "Box3D.BodySettings { lockRotationX = true, sleeping = false }" in cs[0], cs[0])
	_check("a sleeping 3D body starts asleep, with the project's damping", napped in cs[1], cs[1])
	_check("a frozen 3D body is static or kinematic by its Freeze Mode",
		"BodyType.Static, position" in cs[2] and not "mass" in cs[2] and "BodyType.Kinematic, position" in cs[3] and "Box3D.Target" in cs[3], cs[2] + "\n" + cs[3])
	var gravity := {"physics/3d/default_gravity_vector": Vector3(0, 0, 1), "physics/3d/default_gravity": 5.0}
	var was := {}
	for key in gravity:
		was[key] = ProjectSettings.get_setting(key)
		ProjectSettings.set_setting(key, gravity[key])
	var lower := _lowered(root)
	for key in gravity:
		ProjectSettings.set_setting(key, was[key])
	_check("the same settings, and the project's gravity its way, in a GDScript game",
		lower.errors.is_empty() and rock in lower.text and "Box3D.BodySettings { lockRotationX = true, sleeping = false }" in lower.text
		and napped in lower.text and "physics.gravity = float3(0.0, 0.0, 5.0);" in lower.text, "%s\n%s" % [lower.errors, lower.text])
	# How fast a body spins at most is a setting of Jolt's, in radians, and GodotPhysics has none
	const ENGINE := "physics/3d/physics_engine"
	const LIMIT := "physics/jolt_physics_3d/limits/max_angular_velocity"
	var before := [ProjectSettings.get_setting(ENGINE), ProjectSettings.get_setting(LIMIT)]
	for way: Array in [["Jolt Physics", 7.0, "Box3D.SetSpinLimit(physics, 7.0);"], ["Jolt Physics", before[1], "Box3D.SetSpinLimit(physics, 47.1238"], ["DEFAULT", 7.0, ""], ["GodotPhysics3D", 7.0, ""]]:
		ProjectSettings.set_setting(ENGINE, way[0])
		ProjectSettings.set_setting(LIMIT, way[1])
		var gd := _lowered(root).text
		var cs_world := "\n".join(PurrLowerScene.world(PurrLower.new(), PurrBuild.gravity_3d(), PurrBuild.top_spin_3d()))
		_check("a body spins as fast as %s lets it, with its limit at %s" % [way[0], way[1]],
			(way[2] in gd and way[2] in cs_world) if way[2] != "" else not ("SetSpinLimit" in gd or "SetSpinLimit" in cs_world), gd)
	ProjectSettings.set_setting(ENGINE, before[0])
	ProjectSettings.set_setting(LIMIT, before[1])
	r.inertia = Vector3(1, 1, 1)
	r.constant_torque = Vector3.UP
	var flat := RigidBody2D.new()
	flat.constant_force = Vector2.ONE
	var refused := _lowered(root).errors.map(func(e: Dictionary) -> String: return e.code)
	_check("a custom inertia and a constant torque are refused", refused == ["PGD0092", "PGD0092"], str(refused))
	_check("a constant force is refused in 2D", PurrLower._settings_held(PurrBuild2D._body(flat, flat), "Flat").size() == 1, "")
	flat.free()
	root.free()


# A scene of nodes with no script, lowered as a GDScript game's main scene
func _lowered(root: Node3D) -> PurrLower:
	var scene := []
	PurrBuild.new()._walk(root, root, {}, scene)
	var lower := PurrLower.new()
	lower.gravity = PurrBuild.gravity_3d()
	lower.top_spin = PurrBuild.top_spin_3d()
	lower.lower([], scene, {}, "Test")
	return lower


# With no assembly name in project.godot, the one .csproj's <AssemblyName> is the assembly's, before its file name
func _assembly_named() -> void:
	var dir := OS.get_user_data_dir().path_join("assembly_named")
	DirAccess.make_dir_recursive_absolute(dir)
	var f := FileAccess.open(dir.path_join("Game.csproj"), FileAccess.WRITE)
	f.store_string("<Project Sdk=\"Godot.NET.Sdk/4.4.1\">\n  <PropertyGroup>\n    <TargetFramework>net8.0</TargetFramework>\n" +
		"    <AssemblyName>Hollow Knights</AssemblyName>\n  </PropertyGroup>\n</Project>\n")
	f.close()
	var was = ProjectSettings.get_setting("dotnet/project/assembly_name", "")
	ProjectSettings.set_setting("dotnet/project/assembly_name", "")
	var named := PurrBuildCSharp.assembly_name(dir)
	ProjectSettings.set_setting("dotnet/project/assembly_name", was)
	DirAccess.remove_absolute(dir.path_join("Game.csproj"))
	_check("the .csproj's <AssemblyName> names the assembly", named == "Hollow Knights", named)


# A scene code makes has its root where the scene does, from its parent, which the code may set over
func _scene_pose() -> void:
	var bake := PurrBuildCSharp.new()
	var room := "\n".join(bake._prefab(0, _made("res://a room.tscn", false, {"class": "Room", "position": Vector3(10, 0, 5), "rotation": Quaternion(0, 1, 0, 0), "scale": Vector3(2, 2, 2)})))
	_check("a scene's root keeps its place, its turn and its size", room.begins_with("prefab Scene_a_x20_room // res://a room.tscn") and room.contains(
		"Transform { localPosition = float3(10.0, 0.0, 5.0), localRotation = quaternion(0.0, 1.0, 0.0, 0.0), localScale = float3(2.0, 2.0, 2.0) };"), room)
	var tile := "\n".join(bake._prefab(1, _made("res://tile.tscn", true, {"position": Vector2(-4, 3), "angle": 0.5, "body": {"type": "Dynamic", "shapes": []}})))
	_check("...and a 2D body's", tile.contains("position = float2(-4.0, 3.0), angle = 0.5"), tile)
	_check("a body whose script isn't one's says so", tile.contains("Godot.BodyRoot;"), tile)
	var slab := "\n".join(bake._prefab(1, _made("res://slab.tscn", true, {"class": "Slab", "body": {"type": "Dynamic", "shapes": []},
		"root": {"class": "Slab", "chain_comps": [{"class": "Slab", "fields": {}, "links": {}, "requires": [], "of_body": true}]}})))
	_check("...and one whose script is has no need to", slab.contains("Slab;") and not slab.contains("Godot.BodyRoot"), slab)


# What the root of a scene code makes is given: its body's settings, its layers and every shape, its mode, and of its class what the
# Inspector set, the class it extends too
func _spawned_body() -> void:
	for flat in [false, true]:
		var dim := "2D" if flat else "3D"
		var root: Node = RigidBody2D.new() if flat else RigidBody3D.new()
		root.mass = 7.0
		root.collision_layer = 4
		if flat:
			for i in 2:
				var c := CollisionShape2D.new()
				c.shape = CircleShape2D.new()
				root.add_child(c)
		else:
			_shape_3d(root, SphereShape3D.new())
			_shape_3d(root, SphereShape3D.new())
		var bake := PurrBuildCSharp.new()
		var nodes := []
		bake._read_scene(root, {}, {}, [], nodes, [], [])
		var chain := [{"class": "Game.Enemy", "fields": {}, "links": {}}, {"class": "Game.Ghost", "fields": {"Fades": "4"}, "links": {}}]
		var made := _made("res://ball.tscn", flat, {"body": nodes[0].body, "root": {"off": {"mode": 4}, "chain_comps": chain}})
		bake._turns = true
		var text := bake._emit_scene_purr("", [], [], [], [made], [], dim.to_lower())
		var body := text.get_slice("prefab Scene_ball", 1).get_slice("loose entity more_0", 0)
		_check("a made %s body's settings, its layers and its first shape are its root's, with its mode" % dim, body.contains("type = Box%s.BodyType.Dynamic" % dim)
			and (flat or body.contains("mass = 7.0")) and body.contains("        Box%s.CollisionFilter { category = 0x100000004, " % dim)
			and body.count("Box%s.%s {" % [dim, "Circle" if flat else "Sphere"]) == 1 and body.contains("Godot.ProcessMode { process_mode = 4 };"), text)
		_check("...its class's component, and that of the one it extends", body.contains("        Game.Enemy;") and body.contains("        Game.Ghost { Fades = 4 };"), text)
		_check("...and its second shape is beside it", text.count("Box%s.Part { of = this.root };" % dim) == 1 and text.contains("loose entity more_0"), text)
		root.free()


# Where the code asks `is RigidBody3D` or `is RigidBody2D` the bodies that are one say so, frozen ones and cars too, and no
# character, platform or floor. In a game that doesn't ask none does
func _rigid_bodies() -> void:
	for flat in [false, true]:
		var dim := "2D" if flat else "3D"
		var root: Node = ClassDB.instantiate("Node" + dim)
		for kind in ["RigidBody", "CharacterBody", "AnimatableBody", "StaticBody"] + ([] if flat else ["VehicleBody"]):
			for frozen in [false, true] if kind == "RigidBody" else [false]:
				var body: Node = ClassDB.instantiate(kind + dim)
				body.name = "Frozen" if frozen else kind
				if frozen:
					body.freeze = true
				if flat:
					_shape(body, Vector2(10, 10))
				else:
					_shape_3d(body, BoxShape3D.new())
				root.add_child(body)
		var bake := PurrBuildCSharp.new()
		var nodes := []
		var fixed := []
		bake._read_scene(root, {}, {}, [], nodes, fixed, [])
		var all := nodes + fixed
		var crate: Dictionary = all.filter(func(n: Dictionary) -> bool: return n.path == "RigidBody")[0]
		var rigid := "Godot.RigidBody" + dim
		for asks in ["namespace Godot\n{\n    component RigidBody%s { }\n}\n" % dim, ""]:
			var made := _made("res://crate.tscn", flat, {"body": crate.body})
			var text := bake._emit_scene_purr(asks, nodes, fixed, [], [made], [], dim.to_lower())
			var its := all.filter(func(n: Dictionary) -> bool: return _body(n).has(rigid)).map(func(n: Dictionary) -> String: return n.path)
			its.sort()
			var said := "where the code asks" if asks != "" else "where it doesn't"
			_check("the bodies that are a RigidBody%s say so %s" % [dim, said], all.size() == (5 if flat else 6) and its == ([] if asks == "" else ["Frozen", "RigidBody"] if flat else ["Frozen", "RigidBody", "VehicleBody"]), str(its))
			_check("...and one in a scene code makes", text.get_slice("prefab Scene_crate", 1).get_slice("\n}", 0).contains(rigid) == (asks != ""), text)
		root.free()


# The scenes in a class's fields are the prefabs they are, one, a list's or none; and what is wrong with a field code makes a scene
# from is said: no node has one in it, or its root isn't of the class the code asks
func _values_of_scenes() -> void:
	var shapes := [{"form": "prefab"}, {"form": "list", "element": 0}]
	var saved := []
	for name: String in ["ball", "crate-2"]:
		var node := Node3D.new()
		var packed := PackedScene.new()
		packed.pack(node)
		node.free()
		var path := "res://tests/%s.tscn" % name
		ResourceSaver.save(packed, path)
		saved.append(load(path))
	var says := [PurrBuildCSharp._purr_literal(saved[1], 0, shapes), PurrBuildCSharp._purr_literal(null, 0, shapes), PurrBuildCSharp._purr_literal([saved[0], null], 1, shapes)]
	_check("a PackedScene is its prefab", says == ["GodotScenes.Scene_tests__crate_x2d_2", "default", "[GodotScenes.Scene_tests__ball, default]"], str(says))
	var maker := Node3D.new()
	maker.name = "Maker"
	maker.set_script(_script("res://Maker.cs", "extends Node3D\nvar BallScene: PackedScene\nvar More: Array = []\nvar Spare: PackedScene\n"))
	maker.set("BallScene", saved[0])
	maker.set("More", [saved[1], saved[0]])
	var by_path := {"res://maker.cs": {"name": "Maker", "fields": [{"name": "BallScene", "kind": "prefab", "shape": 0}, {"name": "More", "kind": "prefab", "shape": 1}, {"name": "Spare", "kind": "prefab", "shape": 0}]}}
	var root := Node3D.new()
	root.add_child(maker)
	var bake := PurrBuildCSharp.new()
	var nodes := []
	bake._read_scene(root, by_path, {}, shapes, nodes, [], [])
	var changed := {}
	var made := {}
	var holds := {}
	bake._scenes_held(root, nodes, changed, made, holds)
	_check("the scenes code makes are those its fields hold, in their order", made.keys() == ["res://tests/ball.tscn", "res://tests/crate-2.tscn"] and changed.is_empty(), "%s %s" % [made, changed])
	bake._level_fields = {"Maker.BallScene": "only", "Maker.More": "too"}
	made.clear()
	bake._scenes_held(root, nodes, changed, made, {})
	_check("...those it changes to are theirs, and made only where code makes them too", changed.keys() == ["res://tests/ball.tscn", "res://tests/crate-2.tscn"]
		and made.keys() == ["res://tests/crate-2.tscn", "res://tests/ball.tscn"], "%s %s" % [made, changed])
	_check("...each in its field", nodes[0].chain_comps[0].fields == {"BallScene": "GodotScenes.Scene_tests__ball", "More": "[GodotScenes.Scene_tests__crate_x2d_2, GodotScenes.Scene_tests__ball]", "Spare": "default"}, str(nodes[0].chain_comps))
	var ball := _made("res://tests/ball.tscn", false, {"root": {"chain_comps": [{"class": "Ball", "fields": {}, "links": {}}]}})
	var crate := _made("res://tests/crate-2.tscn", false)
	var none := func() -> String: return ""
	bake._check_made([{"class": "Maker", "field": "BallScene", "of": "Ball"}, {"class": "Maker", "field": "Spare", "of": "Ball", "set": true, "needed": true}, {"class": "Maker", "field": "Spare", "of": "Ball", "made": "Spare.Instantiate()"},
		{"class": "Absent", "field": "Its", "of": "Ball", "needed": true}], holds, [ball, crate], none)
	_check("...with nothing to say of one code assigns, of an empty one it asks about first, and of a class no node has", bake.diagnostics.is_empty(), str(bake.diagnostics))
	bake._check_made([{"class": "Maker", "field": "Spare", "of": "Ball", "needed": true, "made": "Spare.Instantiate()", "file": "Maker.cs", "line": 7}, {"class": "Maker", "field": "More", "of": "Ball", "made": "More[i].Instantiate()"}], holds, [ball, crate], none)
	var said := bake.diagnostics.map(func(d: Dictionary) -> String: return "%s:%d %s" % [d.file, d.line, d.message])
	bake.diagnostics.clear()
	bake._check_made([{"class": "Maker", "field": "Spare", "of": "", "needed": true, "level": "only", "made": "GetTree().ChangeSceneToPacked(Spare)", "file": "Maker.cs", "line": 8}], holds, [ball, crate], none)
	_check("an empty field that code changes the scene to", bake.diagnostics.size() == 1 and str(bake.diagnostics[0].message).begins_with("Purr: `GetTree().ChangeSceneToPacked(Spare)` has no scene: the Spare field is empty on Maker in ")
		and str(bake.diagnostics[0].message).ends_with("Drag the .tscn it changes to into that field in the Inspector, and build again."), str(bake.diagnostics))
	bake.diagnostics.clear()
	bake._check_loaded([{"path": "res://tests/ball.tscn", "of": "Ball", "made": "Loaded.Instantiate<Ball>()", "file": "Maker.cs", "line": 9},
		{"path": "res://tests/crate-2.tscn", "of": "Ball", "made": "Loaded.Instantiate<Ball>()", "file": "Maker.cs", "line": 10}], [ball, crate])
	var loaded := bake.diagnostics.map(func(d: Dictionary) -> String: return "%s:%d %s" % [d.file, d.line, d.message])
	_check("a scene loaded by its path whose root is another class", loaded.size() == 1
		and loaded[0].begins_with("res://Maker.cs:10 Purr: the root of res://tests/crate-2.tscn isn't a Ball, which `Loaded.Instantiate<Ball>()` asks for."), "\n    ".join(loaded))
	_check("an empty field, and a scene whose root is another class", said.size() == 2 and said[0].begins_with("res://Maker.cs:7 Purr: `Spare.Instantiate()` has no scene: the Spare field is empty on Maker in ")
		and said[1].contains("More on Maker holds res://tests/crate-2.tscn, whose root isn't a Ball, which `More[i].Instantiate()` asks for."), "\n    ".join(said))
	root.free()


# In a C# game that turns nodes off, one put under another is looked at again, and one a call gives is asked for once
func _put_under() -> void:
	var fitted := PurrLowerOff.into("    gate.other.SetParent(this);\n    if (on) Gate_Pick(gate, (1)).SetParent(Gate_Pick(gate, 2), false);", [])
	_check("a node put under another is looked at again", fitted.get_slice("\n", 0) == "    { gate.other.SetParent(this); Godot.ProcessMoved(gate.other); }", fitted)
	_check("...and one a call gives is asked for once", fitted.get_slice("\n", 1)
		== "    if (on) { mut Entity moved__ = Gate_Pick(gate, (1)); moved__.SetParent(Gate_Pick(gate, 2), false); Godot.ProcessMoved(moved__); }", fitted)


# Inspector text of several lines is written as Purr text takes it (as a GDScript game's: PurrLower._escape_str)
func _text_lines() -> void:
	var lit := PurrBuildCSharp._purr_literal("Hello,\n\tworld\r", -1)
	_check("Inspector text with a newline, a tab and a return is escaped", lit == "\"Hello,\\n\\tworld\\r\"", lit)


# The lowest int and the lowest long are their bits, as Purr's `-2147483648` is a long (as a GDScript game's: PurrLower._whole)
func _lowest_numbers() -> void:
	var modes := [{"form": "enum", "type": "Mode"}, {"form": "list", "element": 0}]
	for one: Array in [[-2147483648, -1, "0x80000000"], [-2147483647, -1, "-2147483647"], [-9223372036854775807 - 1, -1, "0x8000000000000000"],
			[Vector2i(-2147483648, 3), -1, "int2(0x80000000, 3)"], [-2147483648, 0, "Mode(0x80000000)"], [[-2147483648, 4], 1, "[Mode(0x80000000), Mode(4)]"]]:
		var said := PurrBuildCSharp._purr_literal(one[0], one[1], modes)
		_check("Inspector number %s is %s" % [one[0], one[2]], said == one[2], said)


# A `double` is all its digits with a `d`, without which Purr reads a float. Infinity is the largest float, as in code
func _doubles() -> void:
	var shapes := [{"form": "number", "type": "double"}, {"form": "array", "element": 0, "length": 2}, {"form": "number", "type": "float"}]
	var one_float: float = PackedFloat32Array([0.123456789])[0]
	for one: Array in [[0.1, 0, "0.1d"], [3.0, 0, "3d"], [0.1 + 0.2, 0, "0.30000000000000004d"], [-1e+300, 0, "-1e+300d"], [INF, 0, "3.4028235E+38"], [1e-300, 0, "1e-300d"],
			[[0.1, 2.0], 1, "[0.1d, 2d]"], [0.5, 2, "0.5"], [PackedFloat32Array([6.6743e-11])[0], 2, "6.6743e-11"], [3.0, 2, "3.0"], [INF, 2, "3.4028235E+38"], [-INF, 2, "-3.4028235E+38"], [NAN, 2, "0.0"],
			[1e+39, 2, "3.4028235E+38"], [Vector3(INF, 0.5, -INF), -1, "float3(3.4028235E+38, 0.5, -3.4028235E+38)"]]:
		var said := PurrBuildCSharp._purr_literal(one[0], one[1], shapes)
		_check("Inspector number %s is %s" % [one[0], one[2]], said == one[2], said)
	var full := PurrBuildCSharp._purr_literal(one_float, 0, shapes)
	_check("a double that a float holds too keeps its digits", full == "0.12345679104328156d", full)


# Nodes dragged into an array field: an empty slot is the null entity, and the others keep their index (as
# PurrBuild.links does for a GDScript game)
func _slots() -> void:
	var keeper := _script("res://Keeper.cs", "extends Node3D\nvar Doors: Array = []\n")
	var door := _script("res://Door.cs", "extends Node3D\nvar Open := false\n")
	var by_path := {"res://keeper.cs": {"name": "Keeper", "fields": [{"name": "Doors", "kind": "state", "shape": -1}]},
		"res://door.cs": {"name": "Door", "fields": [{"name": "Open", "kind": "state", "shape": -1}]}}
	var root := Node3D.new()
	var made := {}
	for name in ["Keeper", "DoorA", "DoorC"]:
		var n := Node3D.new()
		n.name = name
		n.set_script(keeper if name == "Keeper" else door)
		root.add_child(n)
		made[name] = n
	made.Keeper.set("Doors", [made.DoorA, null, made.DoorC])
	var build := PurrBuildCSharp.new()
	var nodes := []
	build._read_scene(root, by_path, {}, [], nodes, [], [])
	var kept: Array = nodes.filter(func(n: Dictionary) -> bool: return n.path == "Keeper")
	var links = kept[0].chain_comps[0].links if not kept.is_empty() and not kept[0].chain_comps.is_empty() else {}
	var given = build._linked_fields({"fields": {}, "links": links}, {"DoorA": "node_1", "DoorC": "node_2"}, true) if links.has("Doors") else {}
	_check("an array field's empty slot is the null entity, and the slots after it keep their index",
		given.get("Doors", "") == "[node_1, default, node_2]", "links %s, given %s" % [links, given])
	root.free()


# A VehicleBody3D and its wheels, in the main scene and in one code makes: each wheel is an entity after its car's, a
# part of its body, which fields hold as any node; one under no car is Godot's own; and what the Inspector gives a car
# that moves none of its wheels is a warning, not an error
func _cars() -> void:
	var car := _script("res://Car.cs", "extends VehicleBody3D\nvar Steers: VehicleWheel3D\nvar Rear: Array = []\n")
	var stun := _script("res://Stunnable.cs", "extends Node\nvar Hits := 1\n")
	var by_path := {"res://car.cs": {"name": "Car", "fields": [{"name": "Steers", "kind": "state"}, {"name": "Rear", "kind": "state"}]},
		"res://stunnable.cs": {"name": "Stunnable", "fields": [{"name": "Hits", "kind": "state", "shape": -1}]}}
	var root := Node3D.new()
	var bodies := []
	for name in ["Car", "Truck"]:
		var body := VehicleBody3D.new()
		body.name = name
		body.position = Vector3(3, 1, 0)
		body.collision_mask = 5
		if name == "Car":
			body.set_script(car)
		else:
			body.engine_force = 40.0
		_shape_3d(body, BoxShape3D.new())
		root.add_child(body)
		bodies.append(body)
		for at in [Vector3(1, 0, 2), Vector3(1, 0, -2)]:
			var wheel := VehicleWheel3D.new()
			wheel.name = "Front" if at.z > 0 else "Back"
			wheel.position = at
			wheel.wheel_radius = 0.4
			wheel.use_as_steering = at.z > 0
			body.add_child(wheel)
	var made: VehicleBody3D = bodies[0]
	made.set("Steers", made.get_node("Front"))
	made.set("Rear", [made.get_node("Back")])
	_stun(made.get_node("Back"), "Stun", stun, 4)
	var stray := VehicleWheel3D.new()
	stray.name = "Stray"
	root.add_child(stray)
	var bake := PurrBuildCSharp.new()
	var nodes := []
	bake._read_scene(root, by_path, {}, [], nodes, [], [])
	var code := bake._emit_scene_purr("", nodes, [], [], [], [], "3d")
	var front := "Box3D.Wheel { rotation = quaternion(0.0, 0.0, 0.0, 1.0), category = -1, mask = 0x5 }, Vehicles.VehicleWheel { position = float3(1.0, 0.0, 2.0), radius = 0.4"
	_check("a car's wheels: each an entity after its car's, on its body, and a wheel under no car none",
		nodes.map(func(n: Dictionary) -> String: return n.path) == ["Car", "Car/Front", "Car/Back", "Truck", "Truck/Front", "Truck/Back"]
			and code.contains("var body_0 = Spawn(Box3D.Body {") and code.count(", Vehicles.Vehicle, ") == 2
			and code.contains("var wheel_1 = Spawn(Box3D.Part { of = body_0 }, " + front) and code.contains("steers = true")
			and code.count("Box3D.Part { of = body_3 }") == 2 and code.count("GodotSource { node = ") == 6, code)
	_check("...its fields hold them, a SimulatedComponent under one is its own, and each is shown",
		code.contains("body_0.Send(GodotLinks.Set0 { Steers = wheel_1, Rear = [wheel_2] });") and code.contains("GodotWheel {  }, Stunnable { Hits = 4 }")
			and code.count("view Godot_ShowWheel(") == 1 and not code.contains("@@"), code)
	var said := PurrBuildCSharp.shape_problems(nodes, "res://track.tscn")
	_check("an Engine Force set on a car in the Inspector is a warning", said.size() == 1 and said[0].severity == "warning"
		and said[0].code == "PGD0119" and said[0].message.begins_with("Truck's Engine Force"), str(said))
	var scene := _made("res://car.tscn", false, {"body": PurrBuild._body(made)})
	bake._read_scene(made, by_path, {}, [], scene.nodes, scene.fixed, scene.joints)
	bake._from_root(made, scene)
	var parts := _resolved("\n".join(bake._prefab(0, scene)))
	_check("a car code makes: its wheels are parts of its body, under no parent, and its fields hold them", scene.nodes.size() == 2
		and parts.contains("loose entity part_0 // Front\n    {\n        Box3D.Part { of = this.root };\n        " + front.replace(" }, ", " };\n        "))
		and parts.contains("Godot.ScenePart { root = this.root, node = 1, holder = this.root };") and parts.contains("Steers = part_0, Rear = [part_1] };"), parts)
	root.free()


# The addon's PurrCar in a C# game: its systems by C#'s names, and where one drives nothing
func _pedals() -> void:
	var pedals := _script("res://PurrCar.cs", "extends Node\nvar TopSpeed := 40.0\nvar Hits := 0\n")
	var by_path := {"res://purrcar.cs": {"name": PurrLowerVehicle.PEDALS_CSHARP, "fields": [{"name": "TopSpeed", "kind": "state", "shape": -1}]}}
	var root := Node3D.new()
	var car := VehicleBody3D.new()
	car.name = "Car"
	_shape_3d(car, BoxShape3D.new())
	root.add_child(car)
	_stun(car, "PurrCar", pedals, 0)
	car.get_node("PurrCar").set("TopSpeed", 20.0)
	var bake := PurrBuildCSharp.new()
	var nodes := []
	bake._read_scene(root, by_path, {}, [], nodes, [], [])
	var code := bake._emit_scene_purr("namespace PurrNet.Cheetah\n{\n    component PurrCar\n    {\n    }\n}\n", nodes, [], [], [], [], "3d")
	_check("a PurrCar's settings are its car's, and its systems come with the class", bake.diagnostics.is_empty()
		and code.contains("PurrNet.Cheetah.PurrCar { TopSpeed = 20.0") and code.contains("query (PurrNet.Cheetah.PurrCar car, with Vehicles.Vehicle) cars")
		and code.contains("topSpeed = row.car.TopSpeed") and code.contains("world.Edit<PurrNet.Cheetah.PurrCar>(row.entity, driven) { driven.Speed = speed; }"), code + str(bake.diagnostics))
	_check("a game with none has none of them", not bake._emit_scene_purr("", nodes, [], [], [], [], "3d").contains("Godot_DriveCars"), "")
	_stun(car, "Other", pedals, 0)
	var post := Node3D.new()
	post.name = "Post"
	root.add_child(post)
	_stun(post, "PurrCar", pedals, 0)
	var plain := VehicleBody3D.new()
	plain.name = "Plain"
	_shape_3d(plain, BoxShape3D.new())
	root.add_child(plain)
	var gdscript := Node.new()
	gdscript.name = "PurrCar"
	gdscript.set_script(load(PurrLowerVehicle.PEDALS_SCRIPT))
	plain.add_child(gdscript)
	bake = PurrBuildCSharp.new()
	bake._read_scene(root, by_path, {}, [], [], [], [])
	var said := bake.diagnostics.map(func(d: Dictionary) -> String: return "%s %s" % [d.code, d.message])
	_check("two on one car, one under no car, and GDScript's: each said, with what to do", said.size() == 3
		and said[0].begins_with("PGD0128 Car/PurrCar and Car/Other are on the same car") and said[1].begins_with("PGD0128 Post/PurrCar drives the VehicleBody3D it is right under, and Post isn't one.")
		and said[2].begins_with("PGD0128 Plain/PurrCar is a GDScript PurrCar, which C# can't drive. Attach res://addons/purr/csharp/PurrCar.cs"), "\n".join(said))
	root.free()


# The addon's player spawners (spawner_cases.gd has where each puts the players): the scenes they make come after those the
# code does, each root made as code makes one, in the main scene and in a level; and what is wrong with one is said
func _player_spawners() -> void:
	var root := Node2D.new()
	var spawner := Node2D.new()
	spawner.name = "Spawner"
	spawner.set_script(load("res://addons/purr/runtime/purr_player_spawner_2d.gd"))
	root.add_child(spawner)
	var bake := PurrBuildCSharp.new()
	var nodes := []
	bake._read_scene(root, {}, {}, [], nodes, [], [])
	root.free()
	_check("a player spawner with no Player Scene is an entity, and a warning", bake._spawners(nodes, "res://main.tscn", []).is_empty()
		and bake.diagnostics.size() == 1 and bake.diagnostics[0].severity == "warning" and bake.diagnostics[0].message.begins_with("Spawner has no Player Scene"), str(bake.diagnostics))
	nodes[0].spawner.path = "res://bug.tscn"
	var scenes := {"res://bullet.tscn": true}
	var level_root := Node2D.new()
	bake._scenes_held(level_root, nodes + nodes, {}, scenes, {})
	level_root.free()
	_check("its scene comes after those the code makes, once", scenes.keys() == ["res://bullet.tscn", "res://bug.tscn"], str(scenes))
	var bug := _made("res://bug.tscn", true, {"class": "Bug",
		"body": {"type": "Character", "shapes": [], "layer": 1, "mask": 1, "character": {"velocity": Vector2.ZERO, "up": Vector2.UP,
			"floor_max_angle": 0.785398, "snap": 1.0, "margin": 0.08, "slides": 4, "stop_on_slope": true}}, "root": {"class": "Bug", "chain_comps": [{"class": "Bug", "fields": {"Mark": "3"}, "links": {}, "requires": []}]}})
	var made := bug.merged({"path": "res://bullet.tscn", "body": {}}, true)
	var numbers := bake._spawners(nodes, "res://main.tscn", [made, bug])
	var code := bake._emit_scene_purr("", [], [], [], [made, bug], [], "none", [{"path": "res://main.tscn", "nodes": []},
		{"path": "res://level.tscn", "nodes": nodes, "fixed": [], "joints": []}], numbers)
	_check("a level's spawner makes a 2D character as code does", numbers == {1: true} and code.contains("GodotPlayerSpawner { scene = 1 }") and code.contains(
		"return Spawn(GodotScenes.Scene_bug, Box2D.Body { position = flatPosition, angle = flatRotation }, Owner { player = owner });")
		and code.contains("        Bug { Mark = 3 };") and code.contains("Godot.Character2D { up = "), code)
	var plain := [PurrBuildCSharp._spawned_root(bug.merged({"flat": false}, true)), PurrBuildCSharp._spawned_root(made)]
	_check("a 3D body, and a plain node", plain[0].contains("Box3D.Body { position = position, rotation = rotation }") and plain[1].contains("Scene_bullet, Transform { localPosition = position, localRotation = rotation }, Owner"), str(plain))
	bug.root = {}
	bake._spawners(nodes, "res://main.tscn", [made, bug])
	_check("a scene with no simulated class on its root refused", bake.diagnostics[-1].severity == "error"
		and bake.diagnostics[-1].message.begins_with("Spawner spawns res://bug.tscn, whose root has no simulated script."), str(bake.diagnostics))


# A scene code makes whose root is a RigidBody3D frozen Static, with a simulated node under it: its class gives it its
# body, so what's under it is placed by that
func _frozen_root() -> void:
	var crate := _script("res://Crate.cs", "extends RigidBody3D\n")
	var by_path := {"res://crate.cs": {"name": "Crate", "fields": []}, "res://lamp.cs": {"name": "Lamp", "fields": []}}
	var root := RigidBody3D.new()
	root.set_script(crate)
	root.freeze = true
	_shape_3d(root, BoxShape3D.new())
	var lamp := Node3D.new()
	lamp.name = "Lamp"
	lamp.set_script(_script("res://Lamp.cs", "extends Node3D\n"))
	root.add_child(lamp)
	var bake := PurrBuildCSharp.new()
	var scene := _made("res://crate.tscn", false, {"body": PurrBuild._body(root)})
	bake._read_scene(root, by_path, {}, [], scene.nodes, scene.fixed, scene.joints)
	bake._from_root(root, scene)
	var code := "\n".join(bake._prefab(0, scene))
	_check("a frozen body code makes has what's under it", scene.body.type == "Static" and code.contains("Box3D.Body { type = Box3D.BodyType.Static")
		and code.contains("Godot.BodyStands;") and code.contains("    entity part_0 // Lamp\n    {\n        Transform"), code)
	root.free()


# A scene code makes whose root is a body with a plain node's class (SimulatedIdentity) has that body, and a Transform where
# a simulated node is under it
func _plain_roots() -> void:
	for flat in [false, true]:
		var base := "Node2D" if flat else "Node3D"
		var parcel := _script("res://Parcel.cs", "extends %s\n" % base)
		var by_path := {"res://parcel.cs": {"name": "Parcel", "fields": []}}
		for nested in [false, true]:
			var root: Node = RigidBody2D.new() if flat else RigidBody3D.new()
			root.set_script(parcel)
			if nested:
				var tag: Node = ClassDB.instantiate(base)
				tag.name = "Tag"
				tag.set_script(parcel)
				root.add_child(tag)
			var body: Dictionary = PurrBuild2D.describe(root, root, {}).get("body", {}) if flat else PurrBuild._body(root)
			var bake := PurrBuildCSharp.new()
			var scene := _made("res://parcel.tscn", flat, {"body": body})
			bake._read_scene(root, by_path, {}, [], scene.nodes, scene.fixed, scene.joints)
			bake._from_root(root, scene)
			var code := "\n".join(bake._prefab(2, scene))
			var its := code.get_slice("    entity part_0", 0)
			_check("%s's body with a plain node's class%s" % [base, ", a node under it" if nested else ""], its.contains("Box%s.Body { type = Box%s.BodyType.Dynamic" % (["2D", "2D"] if flat else ["3D", "3D"]))
				and its.contains("Transform {") == nested and its.contains("Godot.BodyStands;") == nested and code.contains("    entity part_0 // Tag") == nested and scene.carried == nested, code)
			root.free()


# A plain node's class whose code has its place (its identity's `place`, or its base's), on a body: refused at the line, as
# GDScript's is; one on a plain node, one that never has it and a body's own class aren't
func _plain_places() -> void:
	var by_name := {"Crate": {"name": "Crate", "place": {"file": "Crate.cs", "line": 12}}, "Sub": {"name": "Sub", "base": "Crate"}, "Coin": {"name": "Coin"}}
	var body := {"type": "Dynamic", "native_class": "RigidBody3D"}
	var nodes := [{"path": "A", "class": "Crate", "flat": false, "body": body}, {"path": "B", "class": "Crate", "flat": false, "body": {}},
		{"path": "C", "class": "Coin", "flat": false, "body": body}, {"path": "D", "class": "Sub", "flat": false, "body": {"type": "Static", "native_class": "StaticBody3D"}}]
	var said := PurrBuildCSharp.place_problems(nodes, "res://main.tscn", by_name).map(func(d: Dictionary) -> String: return "%s:%d %s %s" % [d.file, d.line, d.code, d.message])
	_check("a plain node's place on a body is refused where the code has it", said.size() == 2 and said[0].begins_with("Crate.cs:12 PGD0120 ")
		and said[0].contains("A in res://main.tscn, which has Crate, is a RigidBody3D") and said[0].contains("Make Crate extend SimulatedRigidBody3D instead of SimulatedIdentity.")
		and said[1].contains("D in res://main.tscn, which has Sub, is a StaticBody3D") and said[1].contains("Make Crate extend SimulatedStaticBody3D"), "\n    ".join(said))
	var based := PurrBuildCSharp.place_problems([nodes[3]], "res://main.tscn", by_name).map(func(d: Dictionary) -> String: return "%s:%d %s %s" % [d.file, d.line, d.code, d.message])
	_check("...and where only the class under it is in the scene", based.size() == 1 and based[0].begins_with("Crate.cs:12 PGD0120 ") and based[0].contains("Make Crate extend SimulatedStaticBody3D"), "\n    ".join(based))
	var root := Node3D.new()
	var car := VehicleBody3D.new()
	car.name = "Car"
	root.add_child(car)
	var coin := _script("res://Coin.cs", "extends Node3D\n")
	for made: Array in [[VehicleWheel3D.new(), "Wheel", car], [PinJoint3D.new(), "Hook", root]]:
		made[0].name = made[1]
		made[0].set_script(coin)
		made[2].add_child(made[0])
	var bake := PurrBuildCSharp.new()
	var walked := []
	bake._read_scene(root, {"res://coin.cs": by_name.Coin}, by_name, [], walked, [], [])
	var lost := bake.diagnostics.map(func(d: Dictionary) -> String: return "%s %s" % [d.code, d.message])
	_check("a simulated script on a car's wheel or a joint is refused", lost.size() == 2 and lost[0].begins_with("PGD0120 Car/Wheel has the simulated script Coin, and a car's wheel has none")
		and lost[1].begins_with("PGD0120 Hook has the simulated script Coin, and a joint has none"), "\n    ".join(lost))
	root.free()


# What a C# class's fields are set to: a plain node is in the match where a field of its simulated code is, and one with no
# place is refused
func _exported_parents() -> void:
	for flat in [false, true]:
		var base := "Node2D" if flat else "Node3D"
		var root := Node.new()
		root.scene_file_path = "res://quay.tscn"
		var controller: Node = ClassDB.instantiate(base)
		controller.name = "Controller"
		controller.set_script(_script("res://Lift.cs", "extends %s\nvar Parent: Node\nvar Targets: Array\nvar Shown: Node\n" % base))
		root.add_child(controller)
		var parent: Node = ClassDB.instantiate(base)
		parent.name = "LiftBRoot"
		root.add_child(parent)
		var deck: Node = AnimatableBody2D.new() if flat else AnimatableBody3D.new()
		deck.name = "Deck"
		parent.add_child(deck)
		var music := Node.new()
		music.name = "Music"
		root.add_child(music)
		var by_path := {"res://lift.cs": {"name": "Lift", "fields": [
			{"name": "Parent", "kind": "state"}, {"name": "Targets", "kind": "state"}, {"name": "Shown", "kind": "plain"}]}}
		controller.set("Shown", parent)
		for target in [parent, deck, music]:
			controller.set("Parent", target)
			controller.set("Targets", [deck, null, target])
			var bake := PurrBuildCSharp.new()
			var nodes := []
			bake._read_scene(root, by_path, {}, [], nodes, [], [])
			var code := bake._emit_scene_purr("", nodes, [], [], [], [], "2d" if flat else "3d")
			var errors := str(bake.diagnostics)
			if target == music:
				_check("unbound %s exports name the fields, node and fix" % base, bake.diagnostics.size() == 2
					and bake.diagnostics[0].file == root.scene_file_path and bake.diagnostics[0].severity == "error"
					and errors.contains("Lift.Parent") and errors.contains("Lift.Targets[2]")
					and errors.contains("Music") and errors.contains("Marker3D"), errors)
			elif target == parent:
				_check("a plain %s a field is set to is in the match, and what's under it with it" % base, bake.diagnostics.is_empty()
					and code.contains("Parent = node_1") and code.contains("Targets = [body_2, default, node_1]"), errors + code)
			else:
				_check("a scriptless deck under a plain %s binds" % base, bake.diagnostics.is_empty()
					and code.contains("Parent = node_1") and code.contains("Targets = [node_1, default, node_1]")
					and not nodes.any(func(n: Dictionary) -> bool: return n.path == "LiftBRoot"), errors + code)
		root.free()


func _stun(parent: Node, name: String, script: GDScript, hits: int) -> void:
	var s := Node.new()
	s.name = name
	s.set_script(script)
	s.set("Hits", hits)
	parent.add_child(s)


func _script(path: String, source: String) -> GDScript:
	var script := GDScript.new()
	script.source_code = source
	script.reload()
	script.take_over_path(path)
	return script
