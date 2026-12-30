## Static bodies, moving platforms and areas under nodes of the match, as the build reads them of a scene and the lowering
## writes them (PurrLowerCarried): which go with the node above them, and which are left as they were, as nothing moves
## them. The scenes are made and checked as shapes_cases.gd's are. What they do when played is tests/carried. Run by
## purr_godot_lower.
extends "res://tests/shapes_cases.gd"

const MOVES := "extends SimulatedIdentity" + TICKS + "\tposition.y += 0.1\n"
const STAYS := "extends SimulatedIdentity\n\nvar seen := 0" + TICKS + "\tseen += 1\n"


func _initialize() -> void:
	out = OS.get_cmdline_user_args()[0]
	DirAccess.make_dir_recursive_absolute(out)
	_goes()
	_stays()
	_one_of_two()
	_inherits()
	_broken()
	_apart()
	_their_own_way()
	_under_a_body()
	_freed()
	_grows()
	_by_a_field()
	_deep_under()
	_heights()
	_flat_ones()
	_made()
	_many()
	print("%d of %d scenes of bodies under nodes as they should be" % [cases - failed, cases])
	quit(1 if failed > 0 else 0)


func _wall(name := "Wall", children := []) -> Node:
	return _node(StaticBody3D.new(), name, {}, [_shape("Shape", BoxShape3D.new())] + children)


func _goes() -> void:
	var s := _script(MOVES)
	_case("a wall under a node that moves itself goes with it", _lower(_root([_node(Node3D.new(), "Pivot", s, [_wall()])]), [s]),
		["GodotCarried", ".SetParent(node_0); // it goes with Pivot", "system Godot_Carry("], [], ["FollowsScale"])


func _stays() -> void:
	var s := _script(STAYS)
	_case("a wall under a node nothing moves is scenery as it was", _lower(_root([_node(Node3D.new(), "Pivot", s, [_wall()])]), [s]),
		["GodotFixed { node = "], [], ["GodotCarried", "SetParent", "FollowsScale"])


func _one_of_two() -> void:
	var goes := _script(MOVES)
	var stays := _script(STAYS)
	_case("of two walls only the one under the node that moves", _lower(_root([_node(Node3D.new(), "Pivot", goes, [_wall()]),
		_node(Node3D.new(), "Post", stays, [_wall()])]), [goes, stays]), ["// it goes with Pivot"], [], ["// it goes with Post"])


func _inherits() -> void:
	var base := _script("class_name CaseMover\n" + MOVES)
	var s := _script("extends SimulatedIdentity\n")
	s.text = "extends CaseMover\n"   # (a class Godot knows once a project's files are read)
	_case("a node moved by the class its script extends", _lower(_root([_node(Node3D.new(), "Pivot", s, [_wall()])]), [base, s]), ["// it goes with Pivot"])


func _broken() -> void:
	var s := _script(MOVES)
	var apart := _wall("Apart")
	apart.top_level = true
	_case("Top Level, or a plain Node between them, and it has its own place", _lower(_root([_node(Node3D.new(), "Pivot", s,
		[apart, _node(Node.new(), "Folder", {}, [_wall()])])]), [s]), [], [], ["GodotCarried"])


func _apart() -> void:
	var s := _script(MOVES)
	var wall := _wall()
	var pivot := _node(Node3D.new(), "Pivot", s, [wall])
	pivot.position = Vector3(100, 0, 0)
	wall.position = Vector3(1, 2, 0)
	wall.top_level = true
	_case("Top Level under a node that's elsewhere: it starts where its own place says", _lower(_root([pivot]), [s]), ["position = float3(1.0, 2.0, 0.0)"])
	s = _script(MOVES.replace("SimulatedIdentity", "SimulatedIdentity2D"))
	var shape := _shape2d("Shape", RectangleShape2D.new())
	var post := _node(StaticBody2D.new(), "Post", {}, [shape])
	pivot = _node(Node2D.new(), "Pivot", s, [post])
	pivot.position = Vector2(100, 0)
	post.position = Vector2(1, 2)
	shape.position = Vector2(5, 0)
	for one: Node2D in [post, shape]:   # (a shape's place is from its body either way)
		one.top_level = true
	_case("...and in 2D", _lower(_root([pivot], true), [s]), ["position = float2(1.0, 2.0)", "offset = float2(5.0, 0.0)"])


func _their_own_way() -> void:
	var s := _script(MOVES)
	var walks := _script("extends SimulatedCharacterBody3D" + TICKS + "\tmove_and_slide()\n")
	_case("a rigid body and a character under it go their own way", _lower(_root([_node(Node3D.new(), "Pivot", s, [
		_node(RigidBody3D.new(), "Ball", {}, [_shape("Shape", SphereShape3D.new())]),
		_node(CharacterBody3D.new(), "Hero", walks, [_shape("Shape", CapsuleShape3D.new())])])]), [s, walks]), [], [], ["GodotCarried"])


func _under_a_body() -> void:
	var s := _script("extends SimulatedArea3D\n\n\n#@on(body_entered)\nfunc _in(_body: Node3D) -> void:\n\tpass\n")
	_case("a wall and an area under a body that falls, and a wall under that one", _lower(_root([_node(RigidBody3D.new(), "Crate", {}, [_shape("Shape", BoxShape3D.new()),
		_wall("Lid", [_wall("Knob")]), _node(Area3D.new(), "Reach", s, [_shape("Shape", BoxShape3D.new())])])]), [s]),
		["body_1.SetParent(node_0); // it goes with Crate", "body_2.SetParent(body_1); // it goes with Crate/Lid", "body_3.SetParent(node_0); // it goes with Crate"])


func _freed() -> void:
	var s := _script("extends SimulatedIdentity" + TICKS + "\tqueue_free()\n")
	_case("a wall under a node that's freed goes too", _lower(_root([_node(Node3D.new(), "Pivot", s, [_wall()])]), [s]), ["// it goes with Pivot"])


func _grows() -> void:
	var s := _script("extends SimulatedIdentity\n\n@export var shape: CollisionShape3D" + TICKS + "\tscale *= 1.01\n\tshape.disabled = true\n")
	var wall := _wall("Wall", [_shape("Other", BoxShape3D.new()), _shape("Ball", SphereShape3D.new())])
	var root := _root([_node(Node3D.new(), "Pivot", s, [wall])])
	root.get_node("Pivot").set("shape", wall.get_node("Ball"))
	_case("...and grows with it, each of its shapes", _lower(root, [s]), [
		"GodotCarried, Box3D.FollowsScale { scale = float3(1.0, 1.0, 1.0) }",
		"Spawn(Box3D.Part { of = body_1 }, Box3D.Box { size = float3(1.0, 1.0, 1.0) }, Box3D.FollowsScale { scale = float3(1.0, 1.0, 1.0), of = body_1 }",
		"Spawn(Box3D.Part { of = body_1 }, Box3D.Sphere { radius = 0.5 }, Box3D.FollowsScale { scale = float3(1.0, 1.0, 1.0), of = body_1 }"])


func _by_a_field() -> void:
	var s := _script("extends SimulatedIdentity\n\n@export var wall: StaticBody3D" + TICKS + "\twall.position.y += 0.1\n")
	var root := _root([_wall("Wall", [_wall("Sill")]), _wall("Still"), _node(Node3D.new(), "Lever", s, [])])
	root.get_node("Lever").set("wall", root.get_node("Wall"))
	_case("a wall code moves by its field is shown where it is, and takes what's under it along", _lower(root, [s]),
		["GodotSource { node = ", ".SetParent(node_0); // it goes with Wall"])


func _deep_under() -> void:
	var goes := _script(MOVES)
	var stays := _script(STAYS)
	_case("the nearest of the match's nodes above it, which goes with one that moves", _lower(_root([_node(Node3D.new(), "Pivot", goes, [
		_node(Node3D.new(), "Arm", {}, [_node(Node3D.new(), "Hand", stays, [_node(Node3D.new(), "Palm", {}, [_wall()])])])])]), [goes, stays]),
		["// it goes with Pivot/Arm/Hand"])


# A height map, a body of its own, goes with the body it's of, whether that goes with a node or code moves it
func _heights() -> void:
	var s := _script("extends SimulatedIdentity\n\n@export var hill: StaticBody3D\n@export var ground: CollisionShape3D" + TICKS + "\tscale *= 1.01\n\thill.position.y += 0.1\n\tground.disabled = true\n")
	var map := func(name: String) -> CollisionShape3D:
		var heights := HeightMapShape3D.new()
		heights.map_width = 3
		heights.map_depth = 3
		return _shape(name, heights)
	var root := _root([_node(StaticBody3D.new(), "Hill", {}, [map.call("Top")]), _node(StaticBody3D.new(), "Plain", {}, [map.call("Top")]),
		_node(Node3D.new(), "Lift", s, [_node(StaticBody3D.new(), "Ledge", {}, [map.call("Top"), map.call("Ground")])])])
	root.get_node("Lift").set("hill", root.get_node("Hill"))
	root.get_node("Lift").set("ground", root.get_node("Lift/Ledge/Ground"))
	_case("height maps go with their bodies", _lower(root, [s]), ["heights_0_0.SetParent(body_0); // it goes with Hill",
		"heights_3_0.SetParent(body_3); // it goes with Lift/Ledge", "body_3_shape_0.SetParent(body_3); // it goes with Lift/Ledge",
		"GodotCarried, Box3D.FollowsScale { scale = float3(1.0, 1.0, 1.0) }); // Lift/Ledge's height map"], [], ["heights_1"])


func _flat_ones() -> void:
	var s := _script("extends SimulatedIdentity2D" + TICKS + "\trotation += 0.1\n\tscale *= 1.01\n")
	var tray := _node(AnimatableBody2D.new(), "Tray", {}, [_shape2d("Shape", RectangleShape2D.new()), _shape2d("Other", RectangleShape2D.new())])
	_case("...and in 2D", _lower(_root([_node(Node2D.new(), "Pivot", s, [tray])], true), [s]), [
		"GodotCarried, Box2D.FollowsScale { scale = float3(1.0, 1.0, 1.0) }", "Box2D.FollowsScale { scale = float3(1.0, 1.0, 1.0), of = body_1 }",
		".SetParent(node_0); // it goes with Pivot", "component GodotCarried { float2 position; float angle; }"])


# A scene code makes, whose root code moves
func _made() -> void:
	var cart := _script("class_name CaseCart\nextends SimulatedAnimatableBody3D" + TICKS + "\tposition.x += 0.1\n")
	var made := _node(AnimatableBody3D.new(), "CaseCart", cart, [_shape("Shape", BoxShape3D.new()), _wall("Tray", [])])
	made.get_node("Tray").owner = made
	for path in ["Shape", "Tray/Shape"]:
		made.get_node(path).owner = made
	var packed := PackedScene.new()
	packed.pack(made)
	var path := "res://tests/case_cart%d.tscn" % cases
	ResourceSaver.save(packed, path)
	made.free()
	var s := _script("extends SimulatedIdentity\n\n@export var cart: PackedScene\n")
	var maker := _node(Node3D.new(), "Maker", s, [])
	maker.set("cart", load(path))
	s.text += TICKS + "\tvar one := cart.instantiate() as CaseCart\n\tone.position = Vector3.UP\n\tget_parent().add_child(one)\n"
	_case("a wall in a scene code makes goes with its root", _lower(_root([maker]), [cart, s]),
		["GodotCarried, GodotPart { root = root, node = ", "part_0.SetParent(root, false);"])


# Every body asks whether a component is right under what it's in. Looked for again by each, two thousand walls under one
# node took seconds as a simulated script was saved, with the editor frozen
func _many() -> void:
	var part := _script("extends SimulatedComponent\n")
	var simulated := {part.path: "component"}
	var walls := range(2000).map(func(k: int) -> Node: return _wall("Wall%d" % k))
	var tram := _node(Node3D.new(), "Tram", {}, [_node(Node.new(), "Part", part, []), _wall("Floor")])
	var root := _root(walls + [tram])
	var from := Time.get_ticks_msec()
	var above := walls.map(func(wall: Node) -> String: return PurrLowerCarried.above(root, wall, simulated, {"type": "Static"}))
	var took := Time.get_ticks_msec() - from
	var on_tram := PurrLowerCarried.above(root, tram.get_node("Floor"), simulated, {"type": "Static"})
	root.free()
	cases += 1
	if took < 500 and above.all(func(path: String) -> bool: return path == "") and on_tram == "Tram":
		print("ok   two thousand walls under one node are read at once, and one beside a component goes with its node (%d ms)" % took)
		return
	failed += 1
	printerr("FAIL two thousand walls under one node: read in %d ms, wanted under 500; the first is under `%s`, wanted none; the one beside a component is under `%s`, wanted `Tram`" % [
		took, above[0], on_tram])
