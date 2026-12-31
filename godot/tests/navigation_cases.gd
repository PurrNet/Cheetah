## The NavigationRegion3Ds of a match, as the build reads them of its scenes and the lowering writes them: which entity has
## which (PurrBuildNavigation), purr's own file of them, and what's wrong with one, or with what the code asks. The scenes are
## made and checked as shapes_cases.gd's are, a case a folder, for purrc to check with the file beside it. A C# game's are read
## the same way (csharp_bake.gd). What they do when played is tests/navigation. Run by purr_godot_lower.
extends "res://tests/shapes_cases.gd"

const ASKS := "extends SimulatedIdentity\n\nvar seen := 0" + TICKS + "\tvar corners: Array[Vector3] = []\n\tseen = int(Navigation.find_path(Vector3.ZERO, position, corners))\n"
const IDLES := "extends SimulatedIdentity\n\nvar seen := 0" + TICKS + "\tseen += 1\n"
const ASKS_WAY := "extends SimulatedIdentity\n\n@onready var agent: PurrNavigationAgent3D = $PurrNavigationAgent3D" + TICKS + "\tagent.target_position = Vector3.ONE\n\tposition = agent.get_next_path_position()\n"
const MAIN := "|"

var build: PurrBuild
var written := {}   # the last case's file, as purr reads it
var last := {}   # the last script made


func _initialize() -> void:
	out = OS.get_cmdline_user_args()[0]
	DirAccess.make_dir_recursive_absolute(out)
	_scenes_own()
	_what_it_asks()
	_not_asked()
	_whose()
	_under_what_moves()
	_under_what_stays()
	_where_code_moves_others()
	_made_scene()
	_level()
	_left_out()
	_the_file()
	_unbaked()
	_areas()
	_flat_one()
	_refused()
	_agents()
	_agents_elsewhere()
	_agents_spawned()
	_agents_apart()
	_ground_of_code()
	_obstacle_nodes()
	_obstacles_of_code()
	_obstacles_for_nothing()
	_baked_around()
	_switched()
	_link_nodes()
	_links_of_code()
	_links_by_path()
	_links_of_a_made_scene()
	_links_for_nothing()
	_of_two_sizes()
	print("%d of %d scenes of baked ground as they should be" % [cases - failed, cases])
	quit(1 if failed > 0 else 0)


# As PurrBuild.lower_project does a game's scenes, `more` the scenes code makes or changes to
func _lower(root: Node, scripts: Array) -> PurrLower:
	var scene := []
	build = PurrBuild.new()
	var simulated := {}
	for s in scripts:
		simulated[s.path] = true
	build._walk(root, root, simulated, scene)
	build._navigation.read(root, PurrLower.main_scene_path(), PurrBuild._world_of)
	var lower := PurrLower.new()
	lower.navigation = build._navigation
	lower.kind_finder = build._kind_in_scenes
	lower.scene_reader = func(path: String) -> Dictionary: return build._scene_root(path, simulated)
	lower.level_reader = func(path: String) -> Variant: return build._scene_nodes(path, simulated)
	lower.lower(scripts, scene, {}, "Test")
	root.free()
	return lower


func _script(text: String) -> Dictionary:
	last = super(text)
	return last


# `problems`: the lowering's and the regions', each as `<code> <what it says>`
func _case(name: String, lower: PurrLower, want: Array, problems := [], unwanted := []) -> void:
	cases += 1
	var wrong := PackedStringArray()
	var found: Array = build._navigation.problems(false, lower.met.get("scenes"))
	var said := (lower.errors + found).map(func(e: Dictionary) -> String: return "%s %s" % [e.code, e.message])
	if said.size() != problems.size() or not range(problems.size()).all(func(i: int) -> bool: return said[i].begins_with(problems[i])):
		wrong.append("wanted the problems %s, and got %s" % [problems, said])
	for w: String in want:
		if not w in lower.text:
			wrong.append("the Purr has no `%s`" % w)
	for w: String in unwanted:
		if w in lower.text:
			wrong.append("the Purr has `%s`" % w)
	written = {}
	var its := "%s/%02d" % [out, cases]
	DirAccess.make_dir_recursive_absolute(its)
	var unwritten: String = build._navigation.write(its, "godot", lower.navigation_asks, lower.met.classes, lower.met.scenes)
	if unwritten != "":
		wrong.append(unwritten)
	if FileAccess.file_exists(its + "/navmeshes.purrbake"):
		written = JSON.parse_string(FileAccess.get_file_as_string(its + "/navmeshes.purrbake")).navmeshes
	if lower.errors.is_empty() and not found.any(func(d: Dictionary) -> bool: return d.severity == "error"):
		var f := FileAccess.open(its + "/game.purr", FileAccess.WRITE)
		f.store_string(lower.text)
		f.close()
	if wrong.is_empty():
		print("ok   %s" % name)
		return
	failed += 1
	printerr("FAIL %s:\n    %s\n%s" % [name, "\n    ".join(wrong), lower.text])


func _held(name: String, held: bool, why: Variant) -> void:
	cases += 1
	if held:
		print("ok   %s" % name)
		return
	failed += 1
	printerr("FAIL %s: %s" % [name, why])


# Flat ground of one square `size` wide, at `at`
func _region(name: String, at := Vector3.ZERO, size := 2.0) -> NavigationRegion3D:
	var region := NavigationRegion3D.new()
	region.navigation_mesh = NavigationMesh.new()
	region.navigation_mesh.vertices = PackedVector3Array([Vector3.ZERO, Vector3(size, 0, 0), Vector3(size, 0, size), Vector3(0, 0, size)])
	region.navigation_mesh.add_polygon(PackedInt32Array([0, 1, 2, 3]))
	region.position = at
	return _node(region, name, {}, []) as NavigationRegion3D


# The row of what goes with the node of a scene at a path
func _row(path := MAIN) -> String:
	return "Navigation.Surfaces { all = [Navigation.Surface { baked = Navigation.Baked.%s }] }" % PurrBuildNavigation._name(
		path if path.begins_with("res://") else PurrLower.main_scene_path() + path)


func _save(name: String, node: Node) -> String:
	for child in node.find_children("*", "", true, false):
		child.owner = node
	node.name = name
	var packed := PackedScene.new()
	packed.pack(node)
	var path := "res://tests/case_nav_%s.tscn" % name.to_lower()
	ResourceSaver.save(packed, path)
	node.free()
	return path


func _scenes_own() -> void:
	var s := _script(ASKS)
	_case("a scene's regions are its own entity's, there before anything of it is spawned", _lower(_root([_region("Ground"), _node(Node3D.new(), "Asker", s, [])]), [s]),
		["{\n    this.Add(%s); // its NavigationRegion3Ds\n" % _row(), "Navigation.BakedPath(\"\", ", "query (with Main) own", "foreach (var row in own) row.entity.Add(%s);" % _row()])
	_held("...one NavMesh, with where the code asks it", written.meshes.size() == 1 and written.asks.size() == 1 and written.asks[0].said == "Navigation.find_path", written)


func _what_it_asks() -> void:
	var s := _script("extends SimulatedIdentity\n\nvar seen := Vector3.ZERO" + TICKS
		+ "\tvar corners: Array[Vector3] = []\n\tif Navigation.find_path(Vector3.ZERO, position, corners, 1 << 3) == Navigation.PathStatus.COMPLETE:\n\t\tseen = corners[1]\n"
		+ "\tvar ray := Navigation.raycast(position, Vector3(1, 0, 1))\n\tif ray.hit:\n\t\tseen = ray.point\n"
		+ "\tvar ground := Navigation.nearest(position, 6)\n\tif ground.found:\n\t\tseen = ground.point\n")
	_case("each of its calls, with a mask and without one", _lower(_root([_region("Ground"), _node(Node3D.new(), "Asker", s, [])]), [s]),
		["Navigation.BakedPath(\"\", ", "Godot.NavBakedRaycast(", ", -1)", "Godot.NavBakedNearest(", ", 6)"])


func _not_asked() -> void:
	var s := _script(IDLES)
	_case("a game that asks nothing has none of it", _lower(_root([_region("Ground"), _node(Node3D.new(), "Idler", s, [])]), [s]), [], [], ["Navigation", "query (with Main) own"])
	_held("...and no file", written.is_empty(), written)


# The scripts lowered are all the project's, and a match may have none of a script's nodes: its main scene is another than theirs
func _whose() -> void:
	var asks := _script(ASKS)
	var idles := _script(IDLES)
	_case("the scripts of nodes the match has none of", _lower(_root([_region("Ground"), _node(Node3D.new(), "Idler", idles, [])]), [asks, idles]), [_row()])
	_held("...ask nothing of its ground", written.meshes.size() == 1 and written.asks.is_empty(), written)
	_case("...nor of none", _lower(_root([_node(Node3D.new(), "Idler", idles, [])]), [asks, idles]), [], [], ["Navigation.Surfaces {"])
	_held("...", written.meshes.is_empty() and written.asks.is_empty(), written)
	var base := _script("class_name CaseNavWalker\n" + ASKS)
	var guard := _script("extends \"%s\"\n\nvar more := 0\n" % base.path)
	_case("one a node's script extends", _lower(_root([_region("Ground"), _node(Node3D.new(), "Guard", guard, [])]), [base, guard]), [_row()])
	_held("...asks as its own", written.asks.size() == 1 and not written.asks[0].anyone, written)
	var acts := _script("class_name CaseNavActor\nextends SimulatedIdentity\n\n@onready var anim: PurrAnimator = $PurrAnimator" + TICKS + "\tanim.set_float(\"speed\", 1.0)\n")
	var actor := _script("extends \"%s\"\n\nvar more := 0\n" % acts.path)
	var names := _lower(_root([_node(Node3D.new(), "Actor", actor, [])]), [acts, actor]).animator_uses
	_held("...where it's written, as it does an animator's names", names.size() > 0 and names.all(func(use: Dictionary) -> bool: return use.at.begins_with(acts.path.trim_prefix("res://"))), names)
	var part := _script(ASKS.replace("SimulatedIdentity", "SimulatedComponent").replace("position", "Vector3.ONE"))
	_case("a component's", _lower(_root([_region("Ground"), _node(Node3D.new(), "Idler", idles, [_node(Node.new(), "Part", part, [])])]), [part, idles]), [_row()])
	_held("...asks as a node's", written.asks.size() == 1 and not written.asks[0].anyone, written)
	var helps := _script("extends SimulatedIdentity\n\nvar seen := false" + TICKS
		+ "\tseen = grounded(position)\n\n\nstatic func grounded(at: Vector3) -> bool:\n\treturn Navigation.nearest(at).found\n")
	_case("a static function's", _lower(_root([_node(Node3D.new(), "Idler", idles, [])]), [helps, idles]), [])
	_held("...is anyone's, whatever nodes there are", written.asks.size() == 1 and written.asks[0].anyone, written)


func _under_what_moves() -> void:
	var s := _script(ASKS)
	var moves := _script(IDLES.replace("SimulatedIdentity", "SimulatedAnimatableBody3D") + "\tposition.x += 0.1\n")
	var shape := _shape("Shape", BoxShape3D.new())
	var ferry := _node(AnimatableBody3D.new(), "Ferry", moves, [shape, _region("Deck", Vector3(0, 1, 0))])
	_case("one under a body that moves goes with it, by its Transform", _lower(_root([_region("Ground"), ferry, _node(Node3D.new(), "Asker", s, [])]), [s, moves]),
		["this.Add(%s);" % _row(), "Transform { localPosition = float3(0.0, 0.0, 0.0), localRotation = quaternion(0.0, 0.0, 0.0, 1.0), localScale = float3(1.0, 1.0, 1.0) }, Box3D.Target",
		"%s, GodotSource" % _row("|Ferry"), "Godot_FollowBody"])
	_held("...from where that is", written.meshes.size() == 2 and written.meshes.any(func(m: Dictionary) -> bool: return m.vertices.slice(0, 3) == [0.0, 1.0, 0.0]), written)


func _under_what_stays() -> void:
	var s := _script(ASKS)
	var stays := _script(IDLES)
	var house := _node(Node3D.new(), "House", stays, [_region("Floor", Vector3(1, 0, 0))])
	house.position = Vector3(1, 0, 0)
	_case("one under a node nothing moves is the scene's, joined to the rest", _lower(_root([_region("Ground"), house, _node(Node3D.new(), "Asker", s, [])]), [s, stays]),
		["this.Add(%s);" % _row()], [], [_row("|House")])
	_held("...where the scene has it", written.meshes.size() == 1 and written.meshes[0].regions.size() == 2 and 4.0 in written.meshes[0].vertices, written)


# A region stays part of the ground around it, though code moves other nodes: it goes with those that code can move, by the
# field they're in or by their class, or with any where the code doesn't say which
func _where_code_moves_others() -> void:
	var crate := _script("class_name CaseNavCrate\nextends SimulatedIdentity\n\nvar pushes := 0\n")
	var cart := _script("class_name CaseNavCart\nextends SimulatedIdentity\n\nvar pushes := 0\n\n\nfunc lift() -> void:\n\tposition.y += 1.0\n")
	var lever := _script("extends SimulatedIdentity\n\n@onready var way: NavigationRegion3D = $\"../Bridge\"\n@export var door: Node3D\n@export var house: Node3D\n@export var walls: Array[Node3D]\n@export var spare: Node3D\n@export var crate: Node3D\n@export var cart: Node3D\nvar seen := 0\n")
	var text: String = lever.text
	for case: Array in [
			["door.position.y += 1.0", []],
			["door.rotate_y(0.1)\n\tdoor.reparent(house)", []],
			["walls[0].position.y += 1.0\n\tfor one in walls:\n\t\tone.position.y += 1.0", []],
			["var one := door\n\tone.position.y += 1.0", []],
			["door.queue_free()", []],
			["(crate as CaseNavCrate).position.y += 1.0", ["Crate"]],
			["(cart as CaseNavCart).lift()", ["Cart"]],
			["(crate as CaseNavCrate).queue_free()", []],
			["house.position.y += 1.0", ["House"]],
			["var one := house\n\tone.position.y += 1.0", ["House"]],
			["house.queue_free()", []],
			["way.position.y += 1.0", ["Bridge"]],
			["for one in walls:\n\t\tone.position.y += 1.0\n\twalls.append(house)", ["Bridge", "Cart", "Crate", "House"]],
			["spare.position.y += 1.0\n\tspare = house", ["Bridge", "Cart", "Crate", "House"]],
			["raise(house)\n\n\nfunc raise(node: Node3D) -> void:\n\tnode.position.y += 1.0", ["Bridge", "Cart", "Crate", "House"]]]:
		lever.text = text + TICKS.trim_prefix("\n") + "\tvar corners: Array[Vector3] = []\n\tseen = int(Navigation.find_path(Vector3.ZERO, position, corners))\n\tway.enabled = not way.enabled\n\t%s\n" % case[0]
		var by := _node(Node3D.new(), "Lever", lever, [])
		var nodes := {}
		for name: String in ["Door", "Wall", "Spare", "House", "Crate", "Cart"]:
			var script: Dictionary = {"Crate": crate, "Cart": cart}.get(name, {})
			nodes[name] = _node(Node3D.new(), name, script, [_region("Floor", Vector3(0, 0, 2))] if name in ["House", "Crate", "Cart"] else [])
			if name != "Wall":
				by.set(name.to_lower(), nodes[name])
		by.set("walls", [nodes.Wall] as Array[Node3D])
		var scripts := [lever, crate] + ([cart] if "Cart" in case[0] else [])
		if scripts.size() == 2:
			nodes.Cart.set_script(null)
		var lower := _lower(_root([_region("Ground"), _region("Bridge", Vector3(2, 0, 0))] + nodes.values() + [by]), scripts)
		_case("ground where code does `%s`" % case[0].c_escape(), lower, case[1].map(func(name: String) -> String: return _row("|" + name)))
		var joined: Array = written.meshes.map(func(mesh: Dictionary) -> int: return mesh.regions.size())
		joined.sort()
		_held("...is one" + (" but for " + ", ".join(case[1]) if not case[1].is_empty() else ""), joined == range(case[1].size()).map(func(_i: int) -> int: return 1) + [5 - case[1].size()], joined)


func _made_scene() -> void:
	var s := _script("extends SimulatedIdentity\n\n@export var island: PackedScene\nvar seen := 0\n")
	var body := _script("class_name CaseNavRaft\nextends SimulatedRigidBody3D\n\nvar seen := 0" + TICKS + "\tseen += 1\n")
	var raft := _node(RigidBody3D.new(), "Raft", body, [_shape("Shape", BoxShape3D.new()), _region("Deck", Vector3(0, 1, 0))])
	var path := _save("Raft", raft)
	var asker := _node(Node3D.new(), "Asker", s, [])
	asker.set("island", load(path))
	# (what names a class that Godot has not seen yet, for the lowering alone)
	s.text = ASKS.replace("var seen", "@export var island: PackedScene\nvar seen") + "\tif seen == 0:\n\t\tvar made := island.instantiate() as CaseNavRaft\n\t\tget_parent().add_child(made)\n"
	_case("one in a scene code makes is on its root, a body with its Transform", _lower(_root([asker]), [s, body]),
		[_row(path + "|made|."), "Godot.BodyStands;", "Godot_FollowBody"], [], ["this.Add(Navigation.Surfaces"])


func _level() -> void:
	var level := _script(IDLES)
	var path := _save("Level", _root([_region("Yard"), _node(Node3D.new(), "Idler", level, [])]))
	var s := _script(ASKS + "\tif seen == 5:\n\t\tget_tree().change_scene_to_file(\"%s\")\n" % path)
	_case("a scene code changes to has its own", _lower(_root([_region("Ground"), _node(Node3D.new(), "Asker", s, [])]), [s, level]),
		["this.Add(%s);" % _row(), "this.Add(%s);" % _row(path + "|")])


func _left_out() -> void:
	var s := _script(ASKS)
	var off := _region("Off")
	off.enabled = false
	var on_none := _region("OnNone")
	on_none.navigation_layers = 0
	_case("a region that's off, or on no layer, isn't there", _lower(_root([_region("Ground"), off, on_none, _node(Node3D.new(), "Asker", s, [])]), [s]), ["this.Add(%s);" % _row()])
	_held("...", written.meshes[0].regions.size() == 1, written)


func _the_file() -> void:
	var s := _script(ASKS)
	var road := _region("Road", Vector3(2, 0, 0))
	road.travel_cost = 0.5
	road.navigation_layers = 0x80000001
	var gate := _region("Gate", Vector3(4, 0, 0))
	gate.enter_cost = 3
	gate.use_edge_connections = false
	var turned := _region("Turned", Vector3(0, 5, 0))
	turned.rotation.y = PI / 2
	turned.scale = Vector3(3, 1, 1)
	_case("regions with costs and layers of their own", _lower(_root([_region("Ground"), road, _region("More", Vector3(0, 0, 2)), gate, turned, _node(Node3D.new(), "Asker", s, [])]), [s]), [_row()])
	var mesh: Dictionary = written.meshes[0]
	_held("...are areas of one NavMesh, those with the same ones the same", mesh.areas == [0.0, 0.0, 1.0, 1.0, 0.0, 0.0, 2.0, 2.0, 0.0, 0.0] and mesh.costs == [1.0, 0.5, 1.0]
		and mesh.entering == [0.0, 0.0, 3.0] and mesh.layers == [1.0, float(0x80000001 - 0x100000000), 1.0], mesh)
	_held("...joined over the project's margin, but one that keeps apart", mesh.reach == 0.25 and mesh.step == 0.25
		and mesh.regions.map(func(r: Dictionary) -> bool: return r.apart) == [false, false, false, true, false], mesh.regions)
	var at: Array = mesh.vertices.slice(-9, -6)   # (2, 0, 0) of it: 3 wide a metre, a quarter round
	_held("...each where its node is, turned and as big", Vector3(at[0], at[1], at[2]).distance_to(Vector3(0, 5, -6)) < 0.001, at)


func _unbaked() -> void:
	var s := _script(ASKS)
	var bare := _region("Bare")
	bare.navigation_mesh = NavigationMesh.new()
	var none := _region("None")
	none.navigation_mesh = null
	_case("one that isn't baked is said", _lower(_root([_region("Ground"), bare, none, _node(Node3D.new(), "Asker", s, [])]), [s]), [_row()],
		["PGD0206 Bare has no baked NavigationMesh, so simulated code finds no path on it. Select it, press Bake NavigationMesh", "PGD0206 None has no baked NavigationMesh"])


func _areas() -> void:
	var s := _script(ASKS)
	var many := []
	for i in 33:
		var one := _region("Region%d" % i, Vector3(i * 2, 0, 0))
		one.travel_cost = 1 + i
		many.append(one)
	_case("more kinds of region than a mask has bits", _lower(_root(many + [_node(Node3D.new(), "Asker", s, [])]), [s]), [],
		["PGD0206 The 33 NavigationRegion3Ds of this scene have 33 different sets of Navigation Layers, Travel Cost and Enter Cost"])
	s = _script(ASKS)
	var free := _region("Free")
	free.travel_cost = 0
	_case("a Travel Cost of nothing", _lower(_root([free, _node(Node3D.new(), "Asker", s, [])]), [s]), [], ["PGD0206 Free has a Travel Cost of 0.0, which is no cost to compare the other regions with."])


func _flat_one() -> void:
	var s := _script("extends SimulatedIdentity2D\n\nvar seen := 0" + TICKS + "\tvar corners: Array[Vector3] = []\n\tseen = int(Navigation.find_path(Vector3.ZERO, Vector3.ONE, corners))\n")
	_case("a 2D region", _lower(_root([_node(NavigationRegion2D.new(), "Ground", {}, []), _node(Node2D.new(), "Asker", s, [])], true), [s]), [],
		["PGD0206 Ground is a NavigationRegion2D, and simulated code finds paths over NavigationRegion3Ds alone. Make a mesh of the floor in code, with y up, and ask that: Navigation.NavMesh.from_mesh."])


func _refused() -> void:
	# (Godot refuses these itself, so no node has them)
	var s := _script("extends SimulatedIdentity\n\nvar seen := Vector3.ZERO" + TICKS + "\tseen = Navigation.nearest(position, 1, 2).point\n")
	_case("a call with too many arguments", _lower(_root([]), [s]), [], ["PGD0022 `Navigation.nearest(point[, mask])` takes 1 or 2 arguments."])
	s = _script("extends SimulatedIdentity\n\nvar seen := Vector3.ZERO" + TICKS + "\tNavigation.find_path(position, seen)\n")
	_case("a path with nowhere to put its corners", _lower(_root([]), [s]), [],
		["PGD0022 `Navigation.find_path(from, to, corners[, mask])` takes 3 or 4 arguments."])
	s = _script("extends SimulatedIdentity" + TICKS + "\tNavigation.bake()\n")
	_case("what it doesn't have", _lower(_root([]), [s]), [], ["PGD0022 `Navigation` has no method `bake`. Use `find_path`, `raycast`, `nearest`, `set_ground`, `set_obstacle`, `remove_obstacle` or `set_links`"])


func _agent(settings := {}, name := "PurrNavigationAgent3D") -> Node:
	var agent := PurrNavigationAgent3D.new()
	for setting: String in settings:
		agent.set(setting, settings[setting])
	return _node(agent, name, {}, [])


func _agents() -> void:
	var s := _script(ASKS_WAY)
	var idles := _script(IDLES)
	_case("an agent is of the node it's under, with Godot's layers", _lower(_root([_region("Ground"), _node(Node3D.new(), "Guard", s, [_agent()])]), [s]),
		["Navigation.Follower { way = Navigation.Walker { mask = 1 } }, GodotSource", "this.Add(%s);" % _row()])
	_held("...which walks the baked ground", written.asks.size() == 1 and written.asks[0].get("walks", false) and written.asks[0].said == "Guard/PurrNavigationAgent3D is a PurrNavigationAgent3D that", written)
	_case("...and its settings, those that are its own", _lower(_root([_region("Ground"), _node(Node3D.new(), "Guard", s, [_agent({"path_desired_distance": 0.5, "target_desired_distance": 2.0,
		"path_max_distance": 5.0, "path_height_offset": -0.25, "navigation_layers": 0x80000002})])]), [s]),
		["Navigation.Follower { way = Navigation.Walker { mask = -2147483646 }, pathDesired = 0.5, targetDesired = 2.0, heightOffset = -0.25 }"])
	var walker := _script("extends SimulatedCharacterBody3D\n\n@onready var agent: PurrNavigationAgent3D = $PurrNavigationAgent3D" + TICKS + "\tvelocity = agent.get_next_path_position() - position\n\tmove_and_slide()\n")
	var body := _node(CharacterBody3D.new(), "Walker", walker, [_shape("Shape", CapsuleShape3D.new()), _agent()])
	_case("a body's", _lower(_root([_region("Ground"), body]), [walker]), ["Navigation.NextPlace(pathAgent, this)", "Navigation.Follower {"])
	var part := _script(ASKS_WAY.replace("SimulatedIdentity", "SimulatedComponent").replace("$PurrNavigationAgent3D", "$\"../PurrNavigationAgent3D\"").replace("position = agent.get", "var _at := agent.get"))
	_case("one that a component of the node asks", _lower(_root([_region("Ground"), _node(Node3D.new(), "Guard", idles, [_agent(), _node(Node.new(), "Legs", part, [])])]), [part, idles]),
		["Navigation.Follower {", "Navigation.NextPlace(pathAgent, this)"])
	var made := _script("class_name CaseNavScout\n" + ASKS_WAY)
	var path := _save("Scout", _node(Node3D.new(), "Scout", made, [_agent({"path_desired_distance": 0.25})]))
	var maker := _script("extends SimulatedIdentity\n\n@export var scout: PackedScene\nvar seen := 0\n")
	var asker := _node(Node3D.new(), "Maker", maker, [])
	asker.set("scout", load(path))
	maker.text = IDLES.replace("var seen", "@export var scout: PackedScene\nvar seen") + "\tif seen == 1:\n\t\tvar one := scout.instantiate() as CaseNavScout\n\t\tget_parent().add_child(one)\n"
	_case("one of a scene code makes, on its root", _lower(_root([_region("Ground"), asker]), [maker, made]), ["Navigation.Follower { way = Navigation.Walker { mask = 1 }, pathDesired = 0.25 }"])


func _agents_elsewhere() -> void:
	var s := _script(ASKS_WAY)
	var idles := _script(IDLES)
	var lost := _script("class_name CaseNavLost\n" + ASKS_WAY)
	_case("a node whose code asks an agent it hasn't got", _lower(_root([_region("Ground"), _node(Node3D.new(), "Guard", lost, [])]), [lost]), [],
		["PGD0206 Guard has the class CaseNavLost, whose `agent` is a PurrNavigationAgent3D, and none is right under it, so that code would never run for it. Add one to it."])
	_case("an agent no code asks", _lower(_root([_region("Ground"), _node(Node3D.new(), "Idler", idles, [_agent()])]), [idles]), [],
		["PGD0206 Idler/PurrNavigationAgent3D is a PurrNavigationAgent3D that no simulated code asks the way, so it isn't in the match. Set its target_position"], ["Navigation"])
	_held("...so there's no file", written.is_empty(), written)
	_case("one under a node that isn't simulated", _lower(_root([_region("Ground"), _node(Node3D.new(), "Rock", {}, [_agent()]), _node(Node3D.new(), "Guard", s, [_agent()])]), [s]), [],
		["PGD0206 Rock/PurrNavigationAgent3D is a PurrNavigationAgent3D that isn't right under a simulated Node3D, so it finds its way from nowhere. Move it right under one."])
	_case("two of one node", _lower(_root([_region("Ground"), _node(Node3D.new(), "Guard", s, [_agent(), _agent({}, "Other")])]), [s]), [],
		["PGD0206 Guard/PurrNavigationAgent3D and Guard/Other are PurrNavigationAgent3Ds of one node, and a node has one in the match. Remove one of them."])
	var flat := _script(ASKS_WAY.replace("SimulatedIdentity", "SimulatedIdentity2D").replace("position = agent.get", "var _at := agent.get"))
	_case("one of a 2D node", _lower(_root([_node(Node2D.new(), "Guard", flat, [_agent()])], true), [flat]), [],
		["PGD0206 Guard/PurrNavigationAgent3D is a PurrNavigationAgent3D that isn't right under a simulated Node3D"])


# Agents that go around each other: their settings, and code that says how a node wants to go where nobody hears, or the other
# way round
func _agents_apart() -> void:
	var wants := "agent.velocity = agent.get_next_path_position() - position\n"
	var hears := "\n\n#@on(agent.velocity_computed)\nfunc _safe(safe_velocity: Vector3) -> void:\n\tposition += safe_velocity\n"
	var says := ASKS_WAY.replace("position = agent.get_next_path_position()\n", wants)
	var guard := func(script: Dictionary, settings := {}) -> Node: return _root([_region("Ground"), _node(Node3D.new(), "Guard", script, [_agent(settings)])])
	var s := _script(says + hears)
	_case("an agent that goes around others", _lower(guard.call(s, {"avoidance_enabled": true, "radius": 0.75, "height": 2.0, "max_speed": 5.0, "avoidance_priority": 0.5,
		"avoidance_layers": 0x80000001, "use_3d_avoidance": true, "keep_y_velocity": false}), [s]),
		["Navigation.Follower { way = Navigation.Walker { mask = 1 }, avoids = true, maxSpeed = 5.0, radius = 0.75, height = 2.0, layers = -2147483647, priority = 0.5, volume = true, keepsHeight = false }"])
	_case("...and who it goes around", _lower(guard.call(s, {"avoidance_enabled": true, "avoidance_mask": 6, "neighbor_distance": 8.0}), [s]),
		["avoids = true, sight = Navigation.Sight { mask = 6, range = 8.0, most = 10, horizon = 1.0, edges = 0.0 } }"])
	s = _script(says)
	_case("how a node wants to go, where nobody hears how it's to", _lower(guard.call(s), [s]), [],
		["PGD0206 This says how the agent's node wants to go, and nothing hears how it's to, so it never moves. Move it in a function for that: `#@on(agent.velocity_computed)` above"])
	var base := _script(says)
	var under := _script("extends \"%s\"" % base.path + hears)
	_case("...heard by a class under it, on this node", _lower(guard.call(under), [base, under]), ["Navigation.Computed(pathAgent)"])
	_case("...and on another one, by nobody", _lower(_root([_region("Ground"), _node(Node3D.new(), "Guard", under, [_agent()]), _node(Node3D.new(), "Other", base, [_agent()])]), [base, under]), [],
		["PGD0206 This says how the agent's node wants to go, and nothing hears how it's to"])
	s = _script(ASKS_WAY + hears)
	_case("a function nothing runs", _lower(guard.call(s), [s]), [],
		["PGD0206 Nothing runs `_safe`: no simulated code says how the agent's node wants to go. Set the agent's `velocity` in a function with #@simulate."])
	s = _script(ASKS_WAY)
	_case("avoidance on, for a node that says nothing of how it goes", _lower(guard.call(s, {"avoidance_enabled": true}), [s]), [],
		["PGD0206 Guard/PurrNavigationAgent3D has Avoidance Enabled, and no simulated code says how it goes, so it goes around nobody"])
	s = _script(ASKS_WAY + "\tagent.set_velocity_forced(Vector3.UP)\n")
	_case("...and for one that other code moves", _lower(guard.call(s, {"avoidance_enabled": true}), [s]), ["Navigation.ForceVelocity(pathAgent, "])


# An agent in a scene that code makes is held to the match's ground where a node of the match has that code
func _agents_spawned() -> void:
	var idles := _script(IDLES)
	var walks := _script("class_name CaseNavStray\n" + ASKS_WAY.replace(TICKS, "\nvar seen := 0" + TICKS) + "\tseen = int(Navigation.nearest(position).found)\n")
	var path := _save("Stray", _node(Node3D.new(), "Stray", walks, [_agent()]))
	var makes := "\tif seen == 1:\n\t\tvar one := preload(\"%s\").instantiate() as CaseNavStray\n\t\tget_parent().add_child(one)\n" % path
	var nest := _script(IDLES)
	var nests := _root([_region("Ground"), _node(Node3D.new(), "Nest", nest, [])])
	nest.text += makes   # (which names a class that Godot has not seen yet, for the lowering alone)
	var way := func(anyone: bool) -> bool: return written.asks.any(func(ask: Dictionary) -> bool: return ask.get("walks", false) and ask.anyone == anyone)
	_case("an agent that a script on no node spawns", _lower(_root([_node(Node3D.new(), "Idler", idles, [])]), [idles, nest, walks]), [])
	_held("...needs no ground, nor does what its own code asks", written.asks.is_empty(), written)
	_case("one that a node's spawns", _lower(nests, [idles, nest, walks]), [])
	_held("...does, as its code does", written.asks.size() == 2 and written.asks.all(func(ask: Dictionary) -> bool: return not ask.anyone), written)
	var queen := _script("class_name CaseNavQueen\n" + IDLES)
	var hive := _save("Queen", _node(Node3D.new(), "Queen", queen, []))
	queen.text += makes
	var keeper := _script("extends SimulatedIdentity\n\n@export var hives: Array[PackedScene]\nvar seen := 0\n")
	var keeps := _node(Node3D.new(), "Keeper", keeper, [])
	var hives: Array[PackedScene] = [load(hive)]
	keeps.set("hives", hives)
	_case("one that a scene a node names spawns", _lower(_root([_region("Ground"), keeps]), [idles, keeper, queen, walks]), [])
	_held("...does too", way.call(false), written)
	var helps := _script(IDLES + "\n\nstatic func hatch(under: Node3D) -> void:\n\tvar one := preload(\"%s\").instantiate() as CaseNavStray\n\tunder.add_child(one)\n" % path)
	_case("one that a static function spawns", _lower(_root([_node(Node3D.new(), "Idler", idles, [])]), [idles, helps, walks]), [])
	_held("...may be there, whatever nodes there are", way.call(true) and not way.call(false), written)


func _ground_of_code() -> void:
	var s := _script(ASKS_WAY)
	var makes := _script("extends SimulatedIdentity\n\nvar ready_ := false" + TICKS + "\tif not ready_:\n\t\tready_ = true\n\t\tvar floor_ := Geometry.MeshData.new()\n\t\tNavigation.set_ground(self, Navigation.NavMesh.from_mesh(floor_))\n")
	_case("ground code gives a node, for who walks", _lower(_root([_node(Node3D.new(), "Floor", makes, []), _node(Node3D.new(), "Guard", s, [_agent()])]), [makes, s]),
		["Navigation.SetGround(this, Navigation.FromMesh("])
	_held("...so no baked one has to be there", written.meshes.is_empty() and written.get("ground", false), written)
	var asks := _script(ASKS)
	_case("...and for who asks a path over it", _lower(_root([_node(Node3D.new(), "Floor", makes, []), _node(Node3D.new(), "Asker", asks, [])]), [makes, asks]), ["Navigation.BakedPath(\"\", "])
	_held("...with none baked", written.meshes.is_empty() and written.get("ground", false), written)
	_case("ground of a script the match has no node of", _lower(_root([_region("Ground"), _node(Node3D.new(), "Asker", asks, [])]), [makes, asks]), [])
	_held("...is none", written.asks.size() == 1 and not written.has("ground"), written)
	s = _script("extends SimulatedIdentity" + TICKS + "\tNavigation.set_ground(self)\n")
	_case("ground with no mesh", _lower(_root([]), [s]), [], ["PGD0022 `Navigation.set_ground(node, mesh[, radius])` takes a simulated node, a `Navigation.NavMesh` and how wide those are who walk it"])
	s = _script("extends SimulatedIdentity2D" + TICKS + "\tNavigation.set_ground(self, Navigation.NavMesh.from_mesh(Geometry.MeshData.new()))\n")
	_case("ground of a 2D node", _lower(_root([], true), [s]), [], ["PGD0022 `Navigation.set_ground` is for a 3D node, as ground lies across x and z with y up."])


func _obstacle(settings := {}, name := "NavigationObstacle3D", at := Vector3.ZERO) -> NavigationObstacle3D:
	var obstacle := NavigationObstacle3D.new()
	for setting: String in settings:
		obstacle.set(setting, settings[setting])
	obstacle.position = at
	return _node(obstacle, name, {}, []) as NavigationObstacle3D


const DOOR := "extends SimulatedIdentity\n\n@onready var door: NavigationObstacle3D = $NavigationObstacle3D\nvar open := false" + TICKS
const CUTS := {"radius": 1.5, "affect_navigation_mesh": true, "avoidance_enabled": false}


# NavigationObstacle3D nodes, as the scenes have them
func _obstacle_nodes() -> void:
	var asks := _script(ASKS)
	var asker := func() -> Node: return _node(Node3D.new(), "Asker", asks, [])
	var crate := _obstacle({"radius": 0.75, "height": 2.0, "velocity": Vector3(0, 0, 1), "avoidance_layers": 0x80000002, "affect_navigation_mesh": true, "carve_navigation_mesh": true}, "Crate", Vector3(1, 0, 3))
	_case("an obstacle that no code names is there all the same", _lower(_root([_region("Ground"), crate, asker.call()]), [asks]),
		["Transform { localPosition = float3(1.0, 0.0, 3.0)", "Godot.NavigationObstacle { shape = Godot.Obstacle { radius = 0.75, height = 2.0, velocity = float3(0.0, 0.0, 1.0), avoidance_layers = -2147483646, affect_navigation_mesh = true, carve_navigation_mesh = true } }"])
	var walls := _obstacle({"vertices": PackedVector3Array([Vector3.ZERO, Vector3(2, 0, 0), Vector3(2, 0, 1)]), "use_3d_avoidance": true, "affect_navigation_mesh": true}, "Walls")
	_case("...with its Vertices", _lower(_root([_region("Ground"), walls, asker.call()]), [asks]),
		["shape = Godot.Obstacle { vertices = [float3(0.0, 0.0, 0.0), float3(2.0, 0.0, 0.0), float3(2.0, 0.0, 1.0)], use_3d_avoidance = true, affect_navigation_mesh = true }"])
	var moves := _script(IDLES.replace("SimulatedIdentity", "SimulatedAnimatableBody3D") + "\tposition.x += 0.1\n")
	var cart := _node(AnimatableBody3D.new(), "Cart", moves, [_shape("Shape", BoxShape3D.new()), _node(Node3D.new(), "Back", {}, [_obstacle(CUTS, "Load", Vector3(0, 0, 2))])])
	_case("one on what moves goes with it", _lower(_root([_region("Ground"), cart, asker.call()]), [asks, moves]),
		["Transform { localPosition = float3(0.0, 0.0, 2.0)", "Godot.NavigationObstacle { shape = Godot.Obstacle { radius = 1.5, avoidance_enabled = false, affect_navigation_mesh = true } }", ".SetParent("])
	var guard := _script(ASKS_WAY)
	_case("one that agents go around, with how far ahead they look for it", _lower(_root([_region("Ground"), _obstacle({"radius": 1.0}), _node(Node3D.new(), "Guard", _script(ASKS_WAY.replace("position = agent.get_next_path_position()\n", "agent.velocity = agent.get_next_path_position() - position\n")
		+ "\n\n#@on(agent.velocity_computed)\nfunc _safe(safe_velocity: Vector3) -> void:\n\tposition += safe_velocity\n"), [_agent({"avoidance_enabled": true, "time_horizon_obstacles": 0.5})])]), [last]),
		["Godot.Obstacle { radius = 1.0 }", "horizon = 1.0, edges = 0.0, obstacles = 0.5 }"])
	_case("a game that asks nothing has none", _lower(_root([_region("Ground"), _obstacle(CUTS), _node(Node3D.new(), "Idler", _script(IDLES), [])]), [last]), [], [], ["NavigationObstacle", "GodotWalks"])
	_case("...nor has one whose agents avoid nobody, of one that only they'd go around", _lower(_root([_region("Ground"), _obstacle({"radius": 1.0, "avoidance_enabled": false}), _node(Node3D.new(), "Guard", guard, [_agent()])]), [guard]), [], [], ["NavigationObstacle"])
	# (as a node like any other: with nothing asking for obstacles and regions, the package that has them may not be there)
	var turns := _script("class_name CaseNavTurns\n" + IDLES)
	for its: Array in [["one", _obstacle.bind({"avoidance_enabled": false}, "Turns", Vector3(7, 0, 5))], ["a region", _region.bind("Turns", Vector3(7, 0, 5))],
			["a link", _link.bind({"enabled": false}, "Turns", Vector3(7, 0, 5))]]:
		for asked: bool in [true, false]:
			_case("...but %s with a script of its own is there for that%s" % [its[0], "" if asked else ", also in a game that asks nothing"],
				_lower(_root([_region("Ground"), _node(its[1].call(), "Turns", turns, [])] + ([asker.call()] if asked else [])), [asks, turns] if asked else [turns]),
				["Transform { localPosition = float3(7.0, 0.0, 5.0)", "CaseNavTurns {"], [], ["Godot.NavigationObstacle", "Godot.NavigationRegion", "Navigation.Link"])
	# (the scene's own root too, where a field is set to it)
	for its: Array in [["an obstacle", _obstacle(CUTS), "affect_navigation_mesh", "Godot.NavigationObstacle { shape = Godot.Obstacle { radius = 1.5,"], ["a region", _region("Main"), "enabled", "Godot.NavigationRegion {"],
			["a link", _link({"enabled": false}), "enabled", "Navigation.Link { info = "]]:
		var shuts := _script("extends SimulatedIdentity\n\n@export var way: %s" % its[1].get_class() + TICKS + "\tway.%s = false\n" % its[2])
		var door := _node(Node3D.new(), "Door", shuts, [])
		its[1].add_child(door)
		its[1].add_child(asker.call())
		if not its[1] is NavigationRegion3D:
			its[1].add_child(_region("Ground"))
		door.set("way", its[1])
		_case("...and %s that is the scene's root is there for the field that holds it" % its[0], _lower(its[1], [asks, shuts]), [its[3]])
	var made := _script("class_name CaseNavBarrel\n" + IDLES)
	var path := _save("Barrel", _node(Node3D.new(), "Barrel", made, [_obstacle(CUTS)]))
	var maker := _script("extends SimulatedIdentity\n\n@export var barrel: PackedScene\nvar seen := 0\n")
	var by := _node(Node3D.new(), "Maker", maker, [])
	by.set("barrel", load(path))
	maker.text = ASKS.replace("var seen", "@export var barrel: PackedScene\nvar seen") + "\tif seen == 1:\n\t\tvar one := barrel.instantiate() as CaseNavBarrel\n\t\tget_parent().add_child(one)\n"
	_case("one of a scene code makes, under its root", _lower(_root([_region("Ground"), by]), [maker, made]), ["Godot.NavigationObstacle { shape = Godot.Obstacle { radius = 1.5,"])


# What simulated code does with one, and `Navigation.set_obstacle`
func _obstacles_of_code() -> void:
	var its := func(code: String, more := []) -> Array:
		var s := _script(DOOR + code)
		return [_lower(_root([_region("Ground"), _node(Node3D.new(), "Gate", s, [_obstacle({"radius": 1.0, "avoidance_enabled": false})] + more), _node(Node3D.new(), "Asker", _script(ASKS), [])]), [s, last])]
	_case("a door that code shuts", its.call("\topen = not open\n\tdoor.affect_navigation_mesh = not open\n")[0],
		["world.Edit<Godot.NavigationObstacle>(", "edited.shape.affect_navigation_mesh = !", "Godot.NavigationObstacle { shape = Godot.Obstacle { radius = 1.0, avoidance_enabled = false } }", "const int GodotWalks"])
	_case("each of its members, read and set", its.call("\tdoor.radius += 0.5\n\tdoor.height = door.radius * 2\n\tdoor.velocity.x = 2\n\tdoor.velocity = Vector3.ONE * door.height\n\tdoor.vertices = [Vector3.ZERO, Vector3.RIGHT, Vector3.ONE]\n\tdoor.vertices[1].z = door.vertices[0].x\n"
		+ "\tdoor.avoidance_enabled = not door.use_3d_avoidance\n\tdoor.use_3d_avoidance = false\n\tdoor.carve_navigation_mesh = door.affect_navigation_mesh\n\tdoor.avoidance_layers |= 4\n\tdoor.set_avoidance_layer_value(3, not door.get_avoidance_layer_value(1))\n\tdoor.global_position.y = door.position.x\n")[0],
		["edited.shape.radius += 0.5;", "edited.shape.velocity.x = 2;", "edited.shape.vertices[1].z = ", "edited.shape.avoidance_layers |= 4;", "Godot.SetAvoidanceLayer(world, ", "Godot.OnAvoidanceLayer(world, ", "Godot.ObstacleOf(world, "])
	var where := _script("extends SimulatedIdentity" + TICKS + "\t$NavigationObstacle3D.velocity = Vector3.RIGHT\n\t%Bar.affect_navigation_mesh = $NavigationObstacle3D.radius > 1.0\n")
	var bar := _obstacle(CUTS, "Bar")
	bar.unique_name_in_owner = true
	_case("...by its path, where it's used", _lower(_root([_region("Ground"), _node(Node3D.new(), "Gate", where, [_obstacle(CUTS), bar]), _node(Node3D.new(), "Asker", _script(ASKS), [])]), [where, last]), ["edited.shape.velocity = ", "edited.shape.affect_navigation_mesh = "])
	var gives := _script("class_name CaseNavCrate\nextends SimulatedIdentity\n\nvar seen := 0" + TICKS + "\tseen += 1\n\tif seen == 1:\n\t\tvar shape := Navigation.Obstacle.new()\n\t\tshape.radius = 1.0\n\t\tshape.affect_navigation_mesh = true\n\t\tshape.height *= 2\n\t\tNavigation.set_obstacle(self, shape)\n\telif seen == 9:\n\t\tNavigation.remove_obstacle(self)\n")
	_case("one that code gives a node", _lower(_root([_region("Ground"), _node(Node3D.new(), "Crate", gives, []), _node(Node3D.new(), "Asker", _script(ASKS), [])]), [gives, last]),
		["Godot.Obstacle shape = Godot.Obstacle { };", "shape.radius = 1.0;", "shape.height *= 2;", "Godot.SetObstacle(this, shape);", "Godot.RemoveObstacle(this);"])
	var refused := func(line: String, says: String) -> void: _case("`%s`" % line.strip_edges(), its.call("\t%s\n" % line)[0], [], [says])
	refused.call("door.radius = Vector3.ONE", "PGD0206 `radius` is a float. This is a Vector3.")
	refused.call("open = door.get_rid().is_valid()", "PGD0206 `get_rid()` of a NavigationObstacle3D isn't part of the match. The match has no maps and no RIDs: each obstacle is in the way on every ground it stands on.")
	refused.call("door.set_navigation_map(RID())", "PGD0206 `set_navigation_map()` of a NavigationObstacle3D isn't part of the match. The match has no maps")
	refused.call("door.set_radius()", "PGD0206 `set_radius()` of a NavigationObstacle3D takes one value. Write `door.radius = ...`.")
	refused.call("var made := NavigationObstacle3D.new()", "PGD0206 `NavigationObstacle3D.new()` makes a node that the match hasn't got. For an obstacle that code makes, write `Navigation.set_obstacle(self, shape)`")
	refused.call("Navigation.set_obstacle(self, 1.0)", "PGD0022 `Navigation.set_obstacle(node, shape)` takes a simulated node and a `Navigation.Obstacle`")
	refused.call("Navigation.remove_obstacle()", "PGD0022 `Navigation.remove_obstacle(node)` takes the node that")
	var none := _script(DOOR + "\topen = door.avoidance_enabled\n")
	_case("a path that names none", _lower(_root([_region("Ground"), _obstacle(CUTS, "Wall"), _node(Node3D.new(), "Gate", none, []), _node(Node3D.new(), "Asker", _script(ASKS), [])]), [none, last]), [],
		["PGD0206 `$NavigationObstacle3D` names no NavigationObstacle3D in"])
	var early := _script(DOOR.replace(TICKS, "\n\n\n#@on(early_spawned)\nfunc _made() -> void:\n") + "\tdoor.radius = 2.0\n")
	_case("one used before it's there", _lower(_root([_region("Ground"), _node(Node3D.new(), "Gate", early, [_obstacle(CUTS)]), _node(Node3D.new(), "Asker", _script(ASKS), [])]), [early, last]), [],
		["PGD0206 The NavigationObstacle3D nodes code reaches are made after `early_spawned`, so `_made` would have none of them."])


# What's said of one that does nothing here, or not all it says
func _obstacles_for_nothing() -> void:
	var asks := _script(ASKS)
	var walks := _script(ASKS_WAY)
	var apart := _script(ASKS_WAY.replace("position = agent.get_next_path_position()\n", "agent.velocity = agent.get_next_path_position() - position\n") + "\n\n#@on(agent.velocity_computed)\nfunc _safe(safe_velocity: Vector3) -> void:\n\tposition += safe_velocity\n")
	var of := func(name: String, settings: Dictionary, problems: Array, script := asks, agent := {}) -> void:
		_case(name, _lower(_root([_region("Ground"), _obstacle(settings, "Crate"), _node(Node3D.new(), "Other", script, [] if script == asks else [_agent(agent)])]), [script]), [], problems)
	of.call("an obstacle of no size", {"affect_navigation_mesh": true}, ["PGD0206 Crate has no Radius and no three Vertices, so it's in nobody's way. Give it a Radius, or Vertices that go round something."])
	of.call("a hole that isn't cut", {"radius": 1.0, "carve_navigation_mesh": true, "avoidance_enabled": false}, ["PGD0206 Crate has Carve Navigation Mesh, which only says how the hole of Affect Navigation Mesh is cut, and that is off."])
	of.call("one to avoid, where code only asks for paths", {"radius": 1.0}, ["PGD0206 Nobody goes around Crate: paths that code asks for go round holes in the ground alone. Turn on its Affect Navigation Mesh, which cuts one."])
	of.call("...where no agent avoids", {"radius": 1.0}, ["PGD0206 Nobody goes around Crate: no agent of the match has Avoidance Enabled."], walks)
	of.call("...in 3D, where agents avoid level", {"radius": 1.0, "use_3d_avoidance": true}, ["PGD0206 Nobody goes around Crate: it has Use 3D Avoidance on, and every agent that avoids has it off. Give both the same"], apart, {"avoidance_enabled": true})
	of.call("...on a layer nobody minds", {"radius": 1.0, "avoidance_layers": 4}, ["PGD0206 Nobody goes around Crate: no agent has one of its Avoidance Layers in its Avoidance Mask. Give them one"], apart, {"avoidance_enabled": true})
	of.call("Vertices in 3D", {"vertices": PackedVector3Array([Vector3.ZERO, Vector3(2, 0, 0), Vector3(2, 0, 1)]), "use_3d_avoidance": true},
		["PGD0206 Crate has Vertices and Use 3D Avoidance, and only a Radius is gone around in 3D. Turn Use 3D Avoidance off, or give it a Radius."], apart, {"avoidance_enabled": true, "use_3d_avoidance": true})
	of.call("one that does something is not spoken of", {"radius": 1.0}, [], apart, {"avoidance_enabled": true})
	of.call("...nor one that's all off", {"radius": 1.0, "avoidance_enabled": false}, [])
	# One that goes with an agent's own node, whose hole is then under that
	var carries := func(name: String, settings: Dictionary, problems: Array, at := Vector3.ZERO, script := walks, agent := {}) -> void:
		_case(name, _lower(_root([_region("Ground"), _node(Node3D.new(), "Boss", script, [_agent(agent), _node(Node3D.new(), "Shell", {}, [_obstacle(CUTS.merged(settings, true), "Hull", at)])])]), [script]), [], problems)
	var own := "PGD0206 Boss/Shell/Hull cuts its hole in the ground that Boss stands on, so the paths of the agent there start at the edge of that hole and lead around it. Turn its Affect Navigation Mesh off%s: agents that avoid go around it then, and its own doesn't. Or turn it on in simulated code while Boss stands still."
	carries.call("a hole under its own agent", {}, [own % " and its Avoidance Enabled on"])
	carries.call("...of one that's gone around too", {"avoidance_enabled": true}, [own % ""])
	carries.call("...as far off as those who walk are wide", {"radius": 1.0}, [own % " and its Avoidance Enabled on"], Vector3(0, 0, 1.4))
	carries.call("...further off", {"radius": 1.0}, [], Vector3(0, 0, 1.6))
	carries.call("...above its head", {}, [], Vector3(0, 2, 0))
	carries.call("...in ground that others walk", {}, [], Vector3.ZERO, walks, {"navigation_layers": 2})
	carries.call("...no hole", {"affect_navigation_mesh": false, "avoidance_enabled": true}, [], Vector3.ZERO, apart, {"avoidance_enabled": true})
	var stops := _script(ASKS_WAY.replace(TICKS, "\n@onready var hull: NavigationObstacle3D = $Shell/Hull" + TICKS + "\thull.affect_navigation_mesh = agent.is_navigation_finished()\n"))
	carries.call("...that code turns on", {}, [], Vector3.ZERO, stops)
	# ...nor one of a scene that nothing here spawns, as it's there for another scene's agents
	var crate := _script("class_name CaseNavBox\n" + IDLES)
	var path := _save("Box", _node(Node3D.new(), "Box", crate, [_obstacle({"radius": 1.0})]))
	var makes := _script(IDLES + "\tif seen == 1:\n\t\tvar one := preload(\"%s\").instantiate() as CaseNavBox\n\t\tget_parent().add_child(one)\n" % path)
	var idles := _script(IDLES)
	for there: bool in [false, true]:
		_case("...nor one of a scene that nothing here spawns" if not there else "one of a scene that a node here spawns", _lower(_root([_region("Ground"),
			_node(Node3D.new(), "Nest", idles, []), _node(Node3D.new(), "Asker", asks, [])]), [idles, asks, crate, makes] if not there else [idles.merged({"text": makes.text}, true), asks, crate]),
			[], [] if not there else ["PGD0206 Nobody goes around NavigationObstacle3D: paths that code asks for go round holes in the ground alone."])


# A link from the ground at 0 to the one at 6, over a gap of 4 m
func _link(settings := {}, name := "NavigationLink3D", at := Vector3(4, 0, 1)) -> NavigationLink3D:
	var link := NavigationLink3D.new()
	link.start_position = Vector3(-2.5, 0, 0)
	link.end_position = Vector3(2.5, 0, 0)
	for setting: String in settings:
		link.set(setting, settings[setting])
	link.position = at
	return _node(link, name, {}, []) as NavigationLink3D


const WAY := "extends SimulatedIdentity\n\n@onready var way: NavigationLink3D = $NavigationLink3D\nvar open := false" + TICKS


# NavigationLink3D nodes, as the scenes have them
func _link_nodes() -> void:
	var asks := _script(ASKS)
	var lower_ := func(nodes: Array, scripts := []) -> PurrLower: return _lower(_root([_region("Ground"), _region("Far", Vector3(6, 0, 0)), _node(Node3D.new(), "Asker", asks, [])] + nodes), [asks] + scripts)
	var jump := {"bidirectional": false, "navigation_layers": 0x80000001, "enter_cost": 2.5, "travel_cost": 0.5}
	_case("a link that no code names is there all the same, with all it's set to", lower_.call([_link(jump, "Jump")]), ["Transform { localPosition = float3(4.0, 0.0, 1.0)",
		"Navigation.Link { info = Navigation.LinkInfo { bothWays = false, mask = -2147483647, start = float3(-2.5, 0.0, 0.0), end = float3(2.5, 0.0, 0.0), entering = 2.5, cost = 0.5 } }"], [], ["NavigationLink", "GodotWalks", "reach ="])
	_case("one as it's made", lower_.call([_link()]), ["Navigation.Link { info = Navigation.LinkInfo { mask = 1, start = float3(-2.5, 0.0, 0.0), end = float3(2.5, 0.0, 0.0) } }"])
	ProjectSettings.set_setting(PurrLowerObstacle.REACH, 2.5)
	_case("...in a project whose links reach further", lower_.call([_link({"end_position": Vector3(0, 0, 0)})]), ["start = float3(-2.5, 0.0, 0.0), reach = 2.5 } }"])
	ProjectSettings.set_setting(PurrLowerObstacle.REACH, 1.0)
	_case("one that's off", lower_.call([_link({"enabled": false})]), [], [], ["Navigation.Link"])
	var moves := _script(IDLES.replace("SimulatedIdentity", "SimulatedAnimatableBody3D") + "\tposition.x += 0.1\n")
	_case("one on what moves goes with it, and may come to ground there", lower_.call([_node(AnimatableBody3D.new(), "Ferry", moves, [_shape("Shape", BoxShape3D.new()), _node(Node3D.new(), "Bow", {}, [_link({}, "Plank", Vector3(40, 0, 0))])])], [moves]),
		["Transform { localPosition = float3(40.0, 0.0, 0.0)", "Navigation.Link { info = ", ".SetParent("])
	var idles := _script(IDLES)
	_case("a game that asks nothing has none", _lower(_root([_region("Ground"), _link(), _node(Node3D.new(), "Idler", idles, [])]), [idles]), [], [], ["Navigation.Link", "GodotWalks"])
	var made := _script("class_name CaseNavBridge\n" + IDLES)
	var path := _save("Bridge", _node(Node3D.new(), "Bridge", made, [_link({}, "Over", Vector3(0, 40, 0))]))
	var makes := _script(ASKS + "\tif seen == 1:\n\t\tvar one := preload(\"%s\").instantiate() as CaseNavBridge\n\t\tget_parent().add_child(one)\n" % path)
	_case("one of a scene code makes, under its root", _lower(_root([_region("Ground"), _node(Node3D.new(), "Maker", makes, [])]), [makes, made]), ["Navigation.Link { info = Navigation.LinkInfo { mask = 1, start = float3(-2.5"])


# What simulated code does with one, and `Navigation.set_links`
func _links_of_code() -> void:
	var asks := _script(ASKS)
	var its := func(code: String, link := {}, text := WAY) -> PurrLower:
		var s := _script(text + code)
		return _lower(_root([_region("Ground"), _region("Far", Vector3(6, 0, 0)), _node(Node3D.new(), "Gate", s, [_link(link)]), _node(Node3D.new(), "Asker", asks, [])]), [s, asks])
	_case("a way that code opens is there though it's off", its.call("\topen = not open\n\tway.enabled = open\n", {"enabled": false}),
		["edited.info.enabled = ", "Navigation.LinkInfo { enabled = false, mask = 1,", "have Link where a game's own Purr says so"])
	_case("each of its members, read and set", its.call("\tway.bidirectional = not way.enabled\n\tway.navigation_layers |= 4\n\tway.set_navigation_layer_value(2, not way.get_navigation_layer_value(1))\n\tway.start_position.y = way.end_position.y\n"
		+ "\tway.set_global_start_position(way.get_global_end_position())\n\tway.enter_cost += way.travel_cost\n\tway.global_position = way.position\n"),
		["edited.info.bothWays = ", "edited.info.mask |= 4;", "Godot.SetLinkLayer(world, ", "Godot.OnLinkLayer(world, ", "edited.info.start.y = ", "Godot.SetLinkStart(world, ", "Godot.LinkEnd(world, ", "edited.info.entering += "])
	# `$Way`, whose scene says what it is
	var gate := _script("class_name CaseNavGate\nextends SimulatedIdentity\n\nvar open := false\nvar wide := 0.0" + TICKS + "\t$Way.enabled = open\n\t$Ground/Bank.navigation_layers = 2\n\twide = $Step.travel_cost\n")
	var step := _save("Step", _link({}, "Step"))
	var way := _node(Node3D.new(), "Gate", gate, [_link({"enabled": false}, "Way"), _node(Node3D.new(), "Ground", {}, [_region("Bank", Vector3(20, 0, 0))]), load(step).instantiate()])
	var path := _save("Gate", way)
	var makes := _script(ASKS + "\tif seen == 1:\n\t\tvar one := preload(\"%s\").instantiate() as CaseNavGate\n\t\tget_parent().add_child(one)\n" % path)
	_case("one named by its path alone", _lower(_root([_region("Ground"), _node(Node3D.new(), "Asker", makes, [])]), [makes, gate]), ["world.Edit<Navigation.Link>(", "edited.info.enabled = ", "world.Edit<Godot.NavigationRegion>(", ".cost;"])
	var gives := "\tvar over := Navigation.Link.new()\n\tover.end_position = Vector3(0, 0, 4)\n\tover.travel_cost = 2.0\n\tNavigation.set_links(self, [over])\n\tif open:\n\t\tNavigation.set_links(self, [])\n"
	_case("those that code gives a node", its.call(gives), ["Navigation.LinkInfo over = Navigation.LinkInfo { mask = 1 };", "over.end = float3(0, 0, 4);", "over.cost = 2.0;", "Navigation.SetLinks(this, [over]);", "Navigation.SetLinks(this, []);"])
	ProjectSettings.set_setting(PurrLowerObstacle.REACH, 0.5)
	_case("...that reach as far as the scene's", its.call(gives), ["Navigation.LinkInfo { mask = 1, reach = 0.5 };"])
	ProjectSettings.set_setting(PurrLowerObstacle.REACH, 1.0)
	_case("a path that names none", its.call("\topen = way.enabled\n", {}, WAY.replace("$Navi", "$Other")), [], ["PGD0206 `$OthergationLink3D` names no NavigationLink3D in"])
	_case("one used before it's there", its.call("\tway.enabled = true\n", {}, WAY.replace(TICKS, "\n\n\n#@on(early_spawned)\nfunc _made() -> void:\n")), [],
		["PGD0206 The NavigationLink3D nodes code reaches are made after `early_spawned`, so `_made` would have none of them."])


# The link an agent got to, compared with a node by its path
func _links_by_path() -> void:
	var there := func(code: String, field := "") -> PurrLower:
		var text := "class_name CaseNavWho\nextends SimulatedIdentity\n\n@onready var agent: PurrNavigationAgent3D = $PurrNavigationAgent3D\n%svar n := 0%s\tagent.target_position = Vector3.ONE\n\tposition = agent.get_next_path_position()\n\n\n#@on(agent.link_reached)\nfunc _met(details: Dictionary) -> void:\n\t%s\n"
		var s := _script(text % [field, TICKS, code])
		var who := _node(Node3D.new(), "Who", s, [_agent({}), _link({}, "Ladder"), _node(Node3D.new(), "Rig", {}, [_link({}, "Jump", Vector3(40, 0, 0))]), _node(Node3D.new(), "Other", {}, []), _region("Bank", Vector3(20, 0, 0))])
		who.get_node("Ladder").unique_name_in_owner = true
		var path := _save("Who", who)
		return _lower(_root([_region("Ground"), load(path).instantiate()]), [s])
	for path: String in ["$Ladder", "%Ladder", "get_node(\"Ladder\")", "self.get_node(\"Ladder\")", "get_node_or_null(\"Ladder\")", "$Rig/Jump", "($Ladder as NavigationLink3D)", "($Ladder as Node3D)"]:
		_case("the link compared with `%s`" % path, there.call("if details.owner == %s:\n\t\tn += 1" % path), ["if (told.overLink.link == ", "Entity godot_nav_0;", "{ godot_nav_0 = node_"])
	_case("...the other way round, and not", there.call("if $Ladder == details[\"owner\"] or details.owner != $Rig/Jump:\n\t\tn += 1"), ["if (caseNavWho.godot_nav_0 == told.overLink.link || told.overLink.link != caseNavWho.godot_nav_1)"])
	_case("...one of several", there.call("n += int(details.owner in [$Ladder, $Rig/Jump])"), ["[caseNavWho.godot_nav_0, caseNavWho.godot_nav_1].Contains(told.overLink.link)"])
	_case("...a local that holds it", there.call("var way := $Ladder  # up\n\tvar who = details.owner\n\tif who == way:\n\t\tway.enabled = false"), ["Entity way = caseNavWho.godot_nav_0;", "if (who == way)", "world.Edit<Navigation.Link>(way, "])
	_case("...where it is", there.call("if $Rig/Jump.global_position.y > details.position.y:\n\t\tn += 1"), ["Godot.PositionOf(world, caseNavWho.godot_nav_0).y"])
	for its: String in ["ladder := $Ladder", "ladder = $Ladder", "ladder: Node3D = $Ladder", "ladder = get_node_or_null(\"Ladder\")"]:
		_case("...`@onready var %s`" % its, there.call("if details.owner == ladder:\n\t\tladder.enabled = false", "@onready var %s\n" % its), ["    Entity ladder;", "if (told.overLink.link == caseNavWho.ladder)", "{ ladder = node_"])
	_case("...a list of them", there.call("if details.owner in ways:\n\t\tn += 1", "@onready var ways := [$Ladder, $Rig/Jump]\n"), ["caseNavWho.ways.Contains(told.overLink.link)"])
	_case("...in a view, which reads the node itself", there.call("Simulated.view(func(): print($Ladder))"), [], [], ["godot_nav_"])
	_case("a path of no node", there.call("if details.owner == $Nobody:\n\t\tn += 1"), [], ["PGD0206 No .tscn of the project has a node at `$Nobody`. Name a NavigationLink3D by its path from this node."])
	_case("...that a local is to hold", there.call("var way := get_node(\"Rig/Nobody\")\n\tif details.owner == way:\n\t\tn += 1"), [], ["PGD0021 No .tscn of the project has a node at `get_node(\"Rig/Nobody\")`. Cannot call "])
	_case("...of a node that's no link", there.call("if details.owner in [$Ladder, $Other]:\n\t\tn += 1"), [], ["PGD0206 `$Other` is no NavigationLink3D, and `details.owner` is one. Name the link by its path from this node."])
	_case("...of a region", there.call("if details.owner == $Bank:\n\t\tn += 1"), [], ["PGD0206 `$Bank` is a NavigationRegion3D, and `details.owner` is a NavigationLink3D, so they are never the same node."])
	for path: String in ["$Jump", "get_node_or_null(\"Jump\")"]:
		_case("...where that link isn't, `%s`" % path, there.call("if details.owner == %s:\n\t\tn += 1" % path), [], ["PGD0206 `%s` names no NavigationLink3D in res://arena.tscn from Who. The scene has Who/Ladder, Who/Rig/Jump." % path])
	# In a scene with none, `get_node_or_null` is null: another has it
	var s := _script(ASKS_WAY + "\tvar way := get_node_or_null(\"Over\")\n\tif way != null:\n\t\tway.enabled = false\n")
	var both := func(of: Array) -> PurrLower:
		var nodes := of.map(func(name: String) -> Node: return _node(Node3D.new(), name, s, [_agent({})] + ([_link({}, "Over")] if name == "With" else [])))
		return _lower(_root([_region("Ground"), _region("Far", Vector3(6, 0, 0))] + nodes), [s])
	_case("one that only one of two has", both.call(["With", "Without"]), ["if (world.Exists(way))", "{ godot_nav_0 = node_"])


# Those of a scene that code makes, each from what it's under, in a root with a scale: on a plain node, under one that's turned,
# and on a body that code moves, named by a field. What's in the way there has its place the same way
func _links_of_a_made_scene() -> void:
	var sails := _script("class_name CaseNavFerry\n" + IDLES.replace("SimulatedIdentity", "SimulatedAnimatableBody3D") + "\tposition.x += 0.1\n")
	var gate := _script("class_name CaseNavPier\nextends SimulatedIdentity\n\n@export var plank: NavigationLink3D\nvar open := false" + TICKS + "\topen = not open\n\t$Way.enabled = open\n\tplank.enabled = not open\n")
	var arm := _node(Node3D.new(), "Arm", {}, [_link({}, "Over", Vector3(0, 0, 4)), _obstacle(CUTS, "Block")])
	arm.position = Vector3(1, 0, 2)
	arm.rotation.y = PI / 2
	var ferry := _node(AnimatableBody3D.new(), "Ferry", sails, [_shape("Shape", BoxShape3D.new()), _link({"enabled": false}, "Plank")])
	ferry.position = Vector3(0, 0, 9)
	var pier := _node(Node3D.new(), "Pier", gate, [_link({"enabled": false}, "Way"), arm, ferry]) as Node3D
	pier.scale = Vector3(2, 1, 1.5)
	pier.plank = ferry.get_node("Plank")
	var makes := _script(ASKS + "\tif seen == 1:\n\t\tvar one := preload(\"%s\").instantiate() as CaseNavPier\n\t\tone.position = Vector3(9, 0, 0)\n\t\tget_parent().add_child(one)\n" % _save("Pier", pier))
	const HERE := "localRotation = quaternion(0.0, 0.0, 0.0, 1.0), localScale = float3(1.0, 1.0, 1.0) };\n"
	const TURNED := "localRotation = quaternion(0.0, 0.70710677, 0.0, 0.70710677), localScale = float3(1.0, 1.0, 1.0) };\n"
	const ENDS := "mask = 1, start = float3(-2.5, 0.0, 0.0), end = float3(2.5, 0.0, 0.0) } };\n"
	_case("those of a scene code makes, by what each is under", _lower(_root([_region("Ground"), _node(Node3D.new(), "Maker", makes, [])]), [makes, gate, sails]), [
		"    prefab Scene_tests__case_nav_pier // res://tests/case_nav_pier.tscn\n    {\n        Transform { localPosition = float3(0.0, 0.0, 0.0), localRotation = quaternion.identity, localScale = float3(2.0, 1.0, 1.5) };\n"
			+ "        CaseNavPier { open = false, plank = part_3.part_4, godot_nav_0 = part_0 };\n",
		"\n        entity part_0 // Way\n        {\n            Transform { localPosition = float3(4.0, 0.0, 1.0), " + HERE + "            Navigation.Link { info = Navigation.LinkInfo { enabled = false, " + ENDS,
		"\n        entity part_1 // Arm/Over\n        {\n            Transform { localPosition = float3(5.0, 0.0, 1.9999999), " + TURNED + "            Navigation.Link { info = Navigation.LinkInfo { " + ENDS,
		"\n        entity part_2 // Arm/Block\n        {\n            Transform { localPosition = float3(1.0, 0.0, 2.0), " + TURNED + "            Godot.NavigationObstacle { shape = ",
		"\n            entity part_4 // Ferry/Plank\n            {\n                Transform { localPosition = float3(4.0, 0.0, 1.0), " + HERE + "                Navigation.Link { info = Navigation.LinkInfo { enabled = false, " + ENDS,
		"GodotLinks.Give0(value) at made;"])


# What's said of one that nobody goes over
func _links_for_nothing() -> void:
	var asks := _script(ASKS)
	var walks := _script(ASKS_WAY)
	var of := func(name: String, settings: Dictionary, problems: Array, script := asks, agent := {}, more := []) -> void:
		_case(name, _lower(_root([_region("Ground"), _region("Far", Vector3(6, 0, 0)), _link(settings, "Jump"), _node(Node3D.new(), "Other", script, [] if script == asks else [_agent(agent)])] + more), [script]), [], problems)
	of.call("a link whose end is 2 m off", {"end_position": Vector3(0, 0, 0)}, ["PGD0206 Nobody goes over Jump: its End Position is 2.00 m from the nearest ground. An end joins ground within 1.0 m of it (Navigation > 3D > Default Link Connection Radius in the Project Settings). Move it there."])
	of.call("...both, one of them above it", {"start_position": Vector3(-2.5, 3, 0), "end_position": Vector3(2.5, 0, 4)},
		["PGD0206 Nobody goes over Jump: its Start Position is 3.00 m from the nearest ground and its End Position is 3.00 m from the nearest ground."])
	of.call("...as near as it takes", {"start_position": Vector3(-2.5, 0.99, 0)}, [])
	of.call("one that leads nowhere", {"start_position": Vector3.ZERO, "end_position": Vector3.ZERO}, ["PGD0206 Jump has its Start Position and its End Position at the same place, so it leads nowhere."])
	of.call("one on no layer", {"navigation_layers": 0}, ["PGD0206 Jump has no Navigation Layers, so nobody goes over it. Give it one, or turn its Enabled off."])
	var gives := _script(WAY + "\tway.navigation_layers = 1\n")
	_case("...that code gives one", _lower(_root([_region("Ground"), _region("Far", Vector3(6, 0, 0)), _node(Node3D.new(), "Gate", gives, [_link({"navigation_layers": 0})]), _node(Node3D.new(), "Asker", asks, [])]), [asks, gives]), ["edited.info.mask = "])
	of.call("one on a layer that no agent has", {"navigation_layers": 2}, ["PGD0206 Nobody goes over Jump: no agent has one of its Navigation Layers. Give both the same one."], walks)
	of.call("...that one has", {"navigation_layers": 2}, [], walks, {"navigation_layers": 3})
	of.call("...that code may ask for", {"navigation_layers": 2}, [])
	of.call("...that code gives an agent", {"navigation_layers": 2}, [], _script(ASKS_WAY + "\tagent.navigation_layers = 2\n"))
	of.call("one that's off", {"enabled": false, "end_position": Vector3(0, 0, 0)}, [])
	var places := _script("extends SimulatedIdentity\n\n@export var ways: Array[NavigationLink3D]\nvar seen := 0" + TICKS + "\tseen += 1\n\tfor one in ways:\n\t\tone.end_position = Vector3(2.5, 0, 0)\n\t\tone.enabled = seen > 3\n")
	for its: Array in [["at one place", {"start_position": Vector3.ZERO, "end_position": Vector3.ZERO}], ["2 m off", {"end_position": Vector3.ZERO}]]:
		var way := _link(its[1].merged({"enabled": false}), "Way")
		var gate := _node(Node3D.new(), "Gate", places, [way])
		gate.set("ways", [way] as Array[NavigationLink3D])
		_case("...with its ends %s, till code places it" % its[0], _lower(_root([_region("Ground"), _region("Far", Vector3(6, 0, 0)), gate, _node(Node3D.new(), "Asker", asks, [])]), [asks, places]), ["Navigation.LinkInfo { enabled = false, "])
	var makes := _script("extends SimulatedIdentity\n\nvar ready_ := false" + TICKS + "\tif not ready_:\n\t\tready_ = true\n\t\tNavigation.set_ground(self, Navigation.NavMesh.from_mesh(Geometry.MeshData.new()))\n")
	_case("one over ground that code makes", _lower(_root([_region("Ground"), _link({}, "Jump"), _node(Node3D.new(), "Floor", makes, []), _node(Node3D.new(), "Asker", asks, [])]), [asks, makes]), ["Navigation.Link { "])
	var opens := func(line: String) -> Dictionary: return _script(WAY + "\t%s\n" % line)
	for line: Array in [["way.enabled = open", true], ["way.end_position = Vector3(2.5, 0, 0)", false], ["way.set_global_end_position(Vector3.ONE)", false], ["way.position.x += 0.1", false]]:
		var s: Dictionary = opens.call(line[0])
		_case("...or that `%s` %s" % [line[0], "leaves where it is" if line[1] else "moves"], _lower(_root([_region("Ground"), _region("Far", Vector3(6, 0, 0)), _node(Node3D.new(), "Gate", s, [_link({"end_position": Vector3.ZERO})]), _node(Node3D.new(), "Asker", asks, [])]), [s, asks]), [],
			["PGD0206 Nobody goes over Gate/NavigationLink3D: its End Position is 2.00 m from the nearest ground."] if line[1] else [])


# An obstacle that was there as its region was baked, whose hole that has for good
func _baked_around() -> void:
	var asks := _script(ASKS)
	var opens := _script(DOOR + "\topen = not open\n\tdoor.affect_navigation_mesh = not open\n")
	var stays := _script(DOOR + "\topen = door.affect_navigation_mesh\n")
	var goes := _script(IDLES + "\tif seen > 9:\n\t\tqueue_free()\n")
	var of := func(name: String, script: Dictionary, problems: Array, baked := true, under := true) -> void:
		var region := _floor_with_hole("Ground", 2.0) if baked else _region("Ground", Vector3(-4, 0, -4), 8.0)
		var gate := _node(Node3D.new(), "Gate", script, [_obstacle(CUTS.merged({"radius": 1.0}, true))])
		if under:
			region.add_child(gate)
		_case(name, _lower(_root([region, _node(Node3D.new(), "Asker", asks, [])] + ([] if under else [gate])), [script, asks]), [], problems)
	var says := "PGD0206 Ground/Gate/NavigationObstacle3D was there when Ground was baked, so the hole it cut is part of that ground, and stays when %s. The match cuts the hole itself: turn its Affect Navigation Mesh off, bake Ground again and turn it back on."
	of.call("a door that opens, whose hole was baked", opens, [says % "code changes the obstacle"])
	of.call("...one on what goes", goes, [says % "Ground/Gate moves or goes"])
	of.call("...one that stays as it is", stays, [])
	of.call("a door that opens, in ground that was baked without it", opens, [], false)
	of.call("...or by a region that doesn't read it", opens, [], true, false)


# Ground of 8 by 8 around the middle, with nothing in the `hole` wide middle of it, as Godot bakes it
func _floor_with_hole(name: String, hole: float) -> NavigationRegion3D:
	var region := _region(name)
	var far := 4.0
	var near := hole * 0.5 + 0.5
	region.navigation_mesh.clear_polygons()
	region.navigation_mesh.vertices = PackedVector3Array([Vector3(-far, 0, -far), Vector3(far, 0, -far), Vector3(far, 0, far), Vector3(-far, 0, far),
		Vector3(-near, 0, -near), Vector3(near, 0, -near), Vector3(near, 0, near), Vector3(-near, 0, near)])
	for i in 4:
		region.navigation_mesh.add_polygon(PackedInt32Array([i, (i + 1) % 4, 4 + (i + 1) % 4, 4 + i]))
	return region


# NavigationRegion3Ds that code turns on and off
func _switched() -> void:
	var opens := _script("extends SimulatedIdentity\n\n@onready var way: NavigationRegion3D = $\"../Bridge\"\n@export var other: NavigationRegion3D\nvar seen := 0" + TICKS
		+ "\tvar corners: Array[Vector3] = []\n\tseen = int(Navigation.find_path(Vector3.ZERO, position, corners))\n\tway.enabled = not way.enabled\n\tother.navigation_layers = 6\n\tother.set_navigation_layer_value(1, way.get_navigation_layer_value(2))\n")
	var bridge := _region("Bridge", Vector3(2, 0, 0))
	bridge.enabled = false
	var far := _region("Far", Vector3(4, 0, 0))
	far.navigation_layers = 3
	var lever := _node(Node3D.new(), "Lever", opens, [])
	lever.set("other", far)
	var level := [_region("Ground"), bridge, far, lever]
	var again := level.map(func(n: Node) -> Node: return n.duplicate())
	again[3].set("other", again[2])
	var areas := ["Godot.NavigationRegion { enabled = false, navigation_layers = 1, on = this, index = 0, area = 1 }", "Godot.NavigationRegion { navigation_layers = 3, on = this, index = 0, area = 2 }"]
	_case("regions that code switches", _lower(_root(level), [opens]),
		areas + ["edited.enabled = ", "edited.navigation_layers = 6;", "Godot.SetNavigationLayer(world, ", "Godot.OnNavigationLayer(world, ", "SetLayers"])
	var apart := func() -> bool: return written.meshes.size() == 1 and written.meshes[0].layers == [1.0, 0.0, 3.0] and written.meshes[0].areas == [0.0, 0.0, 1.0, 1.0, 2.0, 2.0]
	_held("...are areas of their own, one that starts off closed", apart.call(), written)
	var frees := _script("extends SimulatedIdentity\n\n@export var other: NavigationRegion3D\nvar seen := 0" + TICKS + "\tseen += 1\n\tif seen == 9:\n\t\tother.queue_free()\n")
	var ends := _node(Node3D.new(), "Ends", frees, [])
	ends.set("other", again[2])
	_case("...of the same ground where code may free one", _lower(_root(again + [ends]), [opens, frees]), areas + [".Destroy();"])
	_held("...", apart.call(), written)
	var raft := _script("class_name CaseNavRaft\nextends SimulatedIdentity\n\n@onready var deck: NavigationRegion3D = $Deck" + TICKS + "\tdeck.enabled = not deck.enabled\n")
	var path := _save("Raft", _node(Node3D.new(), "Raft", raft, [_region("Deck")]))
	var maker := _script("extends SimulatedIdentity\n\n@export var raft: PackedScene\nvar seen := 0\n")
	var by := _node(Node3D.new(), "Maker", maker, [])
	by.set("raft", load(path))
	maker.text = ASKS.replace("var seen", "@export var raft: PackedScene\nvar seen") + "\tif seen == 1:\n\t\tvar one := raft.instantiate() as CaseNavRaft\n\t\tget_parent().add_child(one)\n"
	_case("one of a scene code makes, which has its ground itself, as it can move in there", _lower(_root([_region("Ground"), by]), [maker, raft]),
		["CaseNavRaft { deck = part_0 };", "Godot.NavigationRegion { navigation_layers = 1, index = 0, area = 0 };"])
	var mesh := _script("extends SimulatedIdentity" + TICKS + "\t$\"../Bridge\".bake_navigation_mesh()\n")
	_case("baking in the match", _lower(_root([_region("Bridge"), _node(Node3D.new(), "Lever", mesh, [])]), [mesh]), [],
		["PGD0206 `bake_navigation_mesh()` of a NavigationRegion3D isn't part of the match. The match has the region as it was baked in the editor, and code can set its `enabled` and `navigation_layers`. For ground that code makes, write `Navigation.set_ground("])


# Ground for walkers of two sizes: what's in the way of each is as much wider as they are
func _of_two_sizes() -> void:
	var asks := _script(ASKS)
	var big := func() -> NavigationRegion3D:
		var region := _region("Big")
		region.navigation_mesh.agent_radius = 1.5
		region.navigation_layers = 2
		return region
	_case("ground baked for two sizes of agent, in a game with an obstacle", _lower(_root([_region("Ground"), big.call(), _obstacle(CUTS), _node(Node3D.new(), "Asker", asks, [])]), [asks]),
		["Navigation.Surface { baked = Navigation.Baked.%s }, Navigation.Surface { baked = Navigation.Baked.%s }" % [PurrBuildNavigation._name(PurrLower.main_scene_path() + MAIN), PurrBuildNavigation._name(PurrLower.main_scene_path() + MAIN, 1)]])
	_held("...is two, each with who walks it", written.meshes.map(func(m: Dictionary) -> float: return m.radius) == [0.5, 1.5], written)
	_case("...and in one with none", _lower(_root([_region("Ground"), big.call(), _node(Node3D.new(), "Asker", asks, [])]), [asks]), [_row()])
	_held("...is one", written.meshes.size() == 1, written)
