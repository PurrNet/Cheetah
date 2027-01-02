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
	_leaves()
	_kept()
	_made_leaves()
	_grows()
	_by_a_field()
	_deep_under()
	_heights()
	_flat_ones()
	_made()
	_made_larger()
	_made_larger_2d()
	_named_apart()
	_plain_between()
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


# What stands in the world in the match leaves it with the node it's under in Godot, and with no other
func _leaves() -> void:
	var frees := _script("extends SimulatedIdentity" + TICKS + "\tqueue_free()\n")
	var ball := func(name: String) -> Node: return _node(RigidBody3D.new(), name, {}, [_shape("Shape", SphereShape3D.new())])
	var goes := _script(MOVES)
	var pin := func() -> Node:
		var joint := PinJoint3D.new()
		joint.name = "Pin"
		joint.node_a = NodePath("..")
		return joint
	_case("a body, one under that and its joint leave with a node that's freed, and none with one that only moves", _lower(_root([
		_node(Node3D.new(), "Pivot", frees, [_node(ball.call("Ball"), "Ball", {}, [ball.call("Egg"), pin.call()])]),
		_node(Node3D.new(), "Lift", goes, [ball.call("Load")])]), [frees, goes]), [
		"node_0.Add(Godot.TakesAlong { });\n", ".Add(Godot.GoesWith { node = node_0 }); // it leaves with Pivot\n", "// it leaves with Pivot/Ball\n",
		"    joint_3.Add(Godot.GoesWith { node = body_1 });", "    world_3.Add(Godot.GoesWith { node = body_1 });"], [], ["it leaves with Lift"])
	var others := _script("extends SimulatedIdentity\n\n@export var post: Node3D" + TICKS + "\tpost.queue_free()\n")
	var root := _root([_node(Node3D.new(), "Post", {}, [ball.call("Ball")]), _node(Node3D.new(), "Lever", others, [])])
	root.get_node("Lever").set("post", root.get_node("Post"))
	_case("...with one another's code frees", _lower(root, [others]), ["// it leaves with Post\n"])
	var flat := _script("extends SimulatedIdentity2D" + TICKS + "\tqueue_free()\n")
	_case("...in 2D", _lower(_root([_node(Node2D.new(), "Pivot", flat, [
		_node(RigidBody2D.new(), "Ball", {}, [_shape2d("Shape", CircleShape2D.new())])])], true), [flat]), ["// it leaves with Pivot\n"])
	var heights := HeightMapShape3D.new()
	heights.map_width = 3
	heights.map_depth = 3
	root = _root([_node(StaticBody3D.new(), "Post", {}, [_shape("Top", heights)]), _node(Node3D.new(), "Lever", others, [])])
	root.get_node("Lever").set("post", root.get_node("Post"))
	_case("a height map leaves with its body", _lower(root, [others]),
		["var heights_0_0 = Spawn(", "heights_0_0.Add(Godot.GoesWith { node = node_0 }); // it leaves with Post\n"], [], ["GodotCarried"])


# ...and is kept with it when the scene changes
func _kept() -> void:
	var s := _script("extends SimulatedIdentity\n\n@export var next: PackedScene\n")
	var path := "res://tests/case_next%d.tscn" % cases
	_saved(_node(Node3D.new(), "Next", {}, [_wall()]), path)
	var keeper := _node(Node3D.new(), "Keeper", s, [_node(RigidBody3D.new(), "Ball", {}, [_shape("Shape", SphereShape3D.new())])])
	keeper.set("next", load(path))
	s.text += TICKS + "\treparent(get_tree().root)\n\tget_tree().change_scene_to_packed(next)\n"
	_case("a body under a node that's kept when the scene changes is kept too", _lower(_root([keeper]), [s]),
		["Godot.KeepParts(this);", "// it leaves with Keeper\n"])


# ...in a scene that code makes, with the node there that it's under
func _made_leaves() -> void:
	var rig := _script("class_name CaseFreeRig\nextends SimulatedIdentity\n")
	var arm := _script("extends SimulatedIdentity" + TICKS + "\tqueue_free()\n")
	var ball := func() -> Node: return _node(RigidBody3D.new(), "Ball", {}, [_shape("Shape", SphereShape3D.new()), _shape("Other", SphereShape3D.new())])
	var path := "res://tests/case_free_rig.tscn"
	_saved(_node(Node3D.new(), "CaseFreeRig", rig, [_node(Node3D.new(), "Arm", arm, [ball.call()])]), path)
	var by := _makes("CaseFreeRig", [path])
	_case("a body in a scene code makes leaves with the node there that it's under", _lower(_root([by[0]]), [rig, arm, by[1]]), [
		"holder = part_0 };", "holder = part_1 };", "Godot.TakesParts { parts = [], further = [part_1, part_1.more_0] };", "Godot.TakesParts { parts = [part_1] };", "Godot.TakesParts { parts = [part_1.more_0] };"])


func _grows() -> void:
	var s := _script("extends SimulatedIdentity\n\n@export var shape: CollisionShape3D" + TICKS + "\tscale *= 1.01\n\tshape.disabled = true\n")
	var wall := _wall("Wall", [_shape("Other", BoxShape3D.new()), _shape("Ball", SphereShape3D.new())])
	var root := _root([_node(Node3D.new(), "Pivot", s, [wall])])
	root.get_node("Pivot").set("shape", wall.get_node("Ball"))
	_case("...and grows with it, each of its shapes", _lower(root, [s]), [
		"GodotCarried, Box3D.FollowsScale { scale = float3(1.0, 1.0, 1.0) }",
		"Spawn(Box3D.Part { of = body_1 }, Box3D.Box { size = float3(1.0, 1.0, 1.0), friction = 1.0 }, Box3D.FollowsScale { scale = float3(1.0, 1.0, 1.0), of = body_1 }",
		"Spawn(Box3D.Part { of = body_1 }, Box3D.Sphere { radius = 0.5, friction = 1.0 }, Box3D.FollowsScale { scale = float3(1.0, 1.0, 1.0), of = body_1 }"])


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
		["    entity part_0 // Tray\n", "GodotCarried;\n            Godot.ScenePart { root = this.root, node = ", "Godot.BodyStands;"])


# A scene in a file, all of it, and a node with it in its `scene`, which code makes as a `cls`
func _saved(made: Node, path: String) -> void:
	for under in made.find_children("*", "", true, false):
		under.owner = made
	var packed := PackedScene.new()
	packed.pack(made)
	ResourceSaver.save(packed, path)
	made.free()


func _makes(cls: String, paths: Array) -> Array:
	var text := "extends SimulatedIdentity\n"
	for i in paths.size():
		text += "\n@export var scene%d: PackedScene" % i
	var s := _script(text + "\n")
	var maker := _node(Node3D.new(), "Maker", s, [])
	s.text = text + TICKS
	for i in paths.size():
		maker.set("scene%d" % i, load(paths[i]))
		s.text += "\tvar one%d := scene%d.instantiate() as %s\n\tadd_child(one%d)\n" % [i, i, cls, i]
	return [maker, s]


# A scene code makes whose root is twice as large: what stands in the world is as far from the root as where that isn't, as the
# root's scale is code's to change, and a joint of it goes along
func _made_larger() -> void:
	var tower := _script("class_name CaseTower\nextends SimulatedIdentity\n")
	var lamp := _script("extends SimulatedIdentity\n")
	var side := _wall("Side")
	side.position = Vector3(3, 0, 0)
	side.scale = Vector3(1, 3, 1)
	var ball := _node(RigidBody3D.new(), "Ball", {}, [_shape("Shape", SphereShape3D.new()), _node(Node3D.new(), "Lamp", lamp, [])])
	ball.position = Vector3(0, 5, 0)
	ball.scale = Vector3(3, 3, 3)
	ball.get_node("Lamp").position = Vector3(0, 1, 0)
	var pin := PinJoint3D.new()
	pin.position = Vector3(0, 6, 0)
	pin.node_a = NodePath("../Ball")
	var knot := PinJoint3D.new()   # (one under a node goes with that)
	knot.node_a = NodePath("../../Ball")
	var made := _node(Node3D.new(), "CaseTower", tower, [side, ball, _node(pin, "Pin", {}, []), _node(Node3D.new(), "Brace", lamp, [_node(knot, "Knot", {}, [])])])
	made.scale = Vector3(2, 2, 2)
	var path := "res://tests/case_tower.tscn"
	_saved(made, path)
	var by := _makes("CaseTower", [path])
	_case("a scene with a larger root: its bodies from where a root of no scale has them, and its joints", _lower(_root([by[0]]), [tower, lamp, by[1]]), [
		"localScale = float3(2.0, 2.0, 2.0) };", "localPosition = float3(3.0, 0.0, 0.0)", "Godot.BodyStands { scale = float3(3.0, 3.0, 3.0) };",
		"Transform { localPosition = float3(0.0, 1.0, 0.0)", "position = float3(0.0, 5.0, 0.0)", "position = float3(0.0, 6.0, 0.0)",
		"anchorA = float3(0.0, 1.0, 0.0)", "Godot.PartJoint;", "Godot.HoldsBodies { first = part_0 };", "Godot.HeldBody { next = joint_",
		"\n        loose entity joint_3 // Pin\n", "\n            entity joint_5 // Brace/Knot\n", "next = part_4.joint_5 }"], [], ["float3(6.0, 0.0, 0.0)", "float3(0.0, 10.0, 0.0)"])


func _made_larger_2d() -> void:
	var tower := _script("class_name CaseTower2D\nextends SimulatedIdentity2D\n")
	var ball := _node(RigidBody2D.new(), "Ball", {}, [_shape2d("Shape", CircleShape2D.new())])
	ball.position = Vector2(0, 50)
	var pin := PinJoint2D.new()
	pin.position = Vector2(0, 60)
	pin.node_a = NodePath("../Ball")
	var made := _node(Node2D.new(), "CaseTower2D", tower, [ball, _node(pin, "Pin", {}, [])])
	made.scale = Vector2(2, 2)
	var path := "res://tests/case_tower2d.tscn"
	_saved(made, path)
	var by := _makes("CaseTower2D", [path])
	_case("...and in 2D", _lower(_root([by[0]]), [tower, by[1]]), ["localScale = float3(2.0, 2.0, 1.0) };", "position = float2(0.0, 50.0)", "position = float2(0.0, 60.0)",
		"anchorA = float2(0.0, 10.0)", "Godot.PartJoint;", "Godot.HoldsBodies { first = part_0 };"], [], ["float2(0.0, 100.0)"])


# Two files never make prefabs of one name
func _named_apart() -> void:
	var names := {"res://tests/made/post.tscn": "Scene_tests__made__post", "res://tests__made__post.tscn": "Scene_tests_x5f__x5f_made_x5f__x5f_post",
		"res://coin-2.tscn": "Scene_coin_x2d_2", "res://coin_2.tscn": "Scene_coin_2", "res://a_x2d.tscn": "Scene_a_x5f_x2d", "res://player_x.tscn": "Scene_player_x",
		"res://unit.scn": "Scene_unit_x2e_scn", "res://_unit.tscn": "Scene__x5f_unit",
		"res://_%s/%s.tscn" % [char(0xe9), char(0x1d11e)]: "Scene__x5f__xe9____x1d11e_"}
	for path: String in names:
		cases += 1
		if PurrLowerScene.prefab_of(path) == names[path]:
			print("ok   %s's prefab" % path)
			continue
		failed += 1
		printerr("FAIL the prefab of %s is %s, wanted %s" % [path, PurrLowerScene.prefab_of(path), names[path]])
	var post := _script("class_name CasePost\nextends SimulatedIdentity\n")
	var part := _script("extends SimulatedIdentity\n")
	var paths := ["res://tests/case_post.tscn", "res://tests__case_post.tscn"]
	for path: String in paths:
		_saved(_node(Node3D.new(), "CasePost", post, [_node(Node3D.new(), "Part", part, [])]), path)
	var by := _makes("CasePost", paths)
	_case("two scenes whose files differ by a folder", _lower(_root([by[0]]), [post, part, by[1]]), ["prefab Scene_tests__case_post", "prefab Scene_tests_x5f__x5f_case_post"])
	DirAccess.remove_absolute(paths[1])


# What a plain Node keeps where it is in Godot goes along in the match, and the build says so: once a plain Node, and of a
# scene the match opens where what's above it moves
func _plain_between() -> void:
	var rig := _script("class_name CaseRig\nextends SimulatedIdentity\n")
	var part := _script("extends SimulatedIdentity\n")
	var alone := _node(Node3D.new(), "Alone", part, []) as Node3D
	alone.top_level = true
	var path := "res://tests/case_rig.tscn"
	_saved(_node(Node3D.new(), "CaseRig", rig, [_node(Node.new(), "Folder", {}, [_node(Node3D.new(), "One", part, []), _wall("Two")]), alone,
		_node(Node3D.new(), "Arm", part, [_node(Node3D.new(), "Hand", part, [])]),
		_node(Node.new(), "Shelf", {}, [_node(NavigationObstacle3D.new(), "Fence", {}, [_node(Node3D.new(), "Three", part, [])])])]), path)   # (an obstacle in nobody's way, so it isn't there)
	var by := _makes("CaseRig", [path])
	_warned("a scene code makes with a plain Node in it", _lower(_root([by[0]]), [rig, part, by[1]]), [
		"In Godot, what's under Folder doesn't move with the scene's root, as Folder is a plain Node. In the match it does. Make Folder a Node3D.",
		"In Godot, what's under Shelf doesn't move with the scene's root, as Shelf is a plain Node. In the match it does. Make Shelf a Node3D."])   # (Alone's Top Level is said as the scene is read: pointed_cases.gd)
	var goes := _script(MOVES)
	var stays := _script(STAYS)
	var under := func(script: Dictionary, name: String) -> Node:
		return _node(Node3D.new(), name, script, [_node(Node.new(), "Folder", {}, [_node(Node3D.new(), "One", part, [])])])
	_warned("one the match opens, with nodes that move and that stay", _lower(_root([under.call(goes, "Lift"), under.call(stays, "Post")]), [goes, stays, part]), [
		"In Godot, what's under Lift/Folder doesn't move with Lift, as Lift/Folder is a plain Node. In the match it does. Make Lift/Folder a Node3D."])


func _warned(name: String, lower: PurrLower, wanted: Array) -> void:
	cases += 1
	var said := lower.warnings.map(func(w: Dictionary) -> String: return w.message)
	if lower.errors.is_empty() and said == wanted:
		print("ok   %s" % name)
		return
	failed += 1
	printerr("FAIL %s: it's warned %s, wanted %s; %s" % [name, said, wanted, lower.errors])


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
