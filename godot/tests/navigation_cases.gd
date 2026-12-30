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


func _initialize() -> void:
	out = OS.get_cmdline_user_args()[0]
	DirAccess.make_dir_recursive_absolute(out)
	_scenes_own()
	_what_it_asks()
	_not_asked()
	_whose()
	_under_what_moves()
	_under_what_stays()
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
	lower.scene_reader = func(path: String) -> Dictionary: return build._scene_root(path, simulated)
	lower.level_reader = func(path: String) -> Variant: return build._scene_nodes(path, simulated)
	lower.lower(scripts, scene, {}, "Test")
	root.free()
	return lower


# `problems`: the lowering's and the regions', each as `<code> <what it says>`
func _case(name: String, lower: PurrLower, want: Array, problems := [], unwanted := []) -> void:
	cases += 1
	var wrong := PackedStringArray()
	var found: Array = build._navigation.problems(false)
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
		[_row(path + "|made|."), "localPosition = position", "Godot_FollowBody"], [], ["this.Add(Navigation.Surfaces"])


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
	_case("what it doesn't have", _lower(_root([]), [s]), [], ["PGD0022 `Navigation` has no method `bake`. Use `find_path`, `raycast`, `nearest` or `set_ground`"])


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
	_case("ground with no mesh", _lower(_root([]), [s]), [], ["PGD0022 `Navigation.set_ground(node, mesh)` takes a simulated node and a `Navigation.NavMesh`"])
	s = _script("extends SimulatedIdentity2D" + TICKS + "\tNavigation.set_ground(self, Navigation.NavMesh.from_mesh(Geometry.MeshData.new()))\n")
	_case("ground of a 2D node", _lower(_root([], true), [s]), [], ["PGD0022 `Navigation.set_ground` is for a 3D node, as ground lies across x and z with y up."])
