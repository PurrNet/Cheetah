## The NavigationRegion3Ds of a match, as the build reads them of its scenes and the lowering writes them: which entity has
## which (PurrBuildNavigation), purr's own file of them, and what's wrong with one, or with what the code asks. The scenes are
## made and checked as shapes_cases.gd's are, a case a folder, for purrc to check with the file beside it. A C# game's are read
## the same way (csharp_bake.gd). What they do when played is tests/navigation. Run by purr_godot_lower.
extends "res://tests/shapes_cases.gd"

const ASKS := "extends SimulatedIdentity\n\nvar seen := 0" + TICKS + "\tvar corners: Array[Vector3] = []\n\tseen = int(Navigation.find_path(Vector3.ZERO, position, corners))\n"
const IDLES := "extends SimulatedIdentity\n\nvar seen := 0" + TICKS + "\tseen += 1\n"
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
	var unwritten: String = build._navigation.write(its, "godot", lower.navigation_asks, lower.classes_met)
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
	_case("what it doesn't have", _lower(_root([]), [s]), [], ["PGD0022 `Navigation` has no method `bake`. Use `find_path`, `raycast` or `nearest`"])
