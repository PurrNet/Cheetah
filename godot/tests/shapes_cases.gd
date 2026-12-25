## Collision shapes simulated code turns off and on, as the build reads them of a scene and the lowering writes them
## (PurrLowerShape): each case a scene made here of Godot's nodes, walked and lowered as the build
## does its main scene, and the lines the Purr must have, or the problems it must say. Each case's Purr is written to
## the folder given, for purrc to check. Run by purr_godot_lower.
extends SceneTree

const TICKS := "\n\nfunc _ready() -> void:\n\tSimulated.on(tick, _run)\n\n\nfunc _run(_delta: float) -> void:\n"

var failed := 0
var cases := 0
var out := ""


func _initialize() -> void:
	out = OS.get_cmdline_user_args()[0]
	DirAccess.make_dir_recursive_absolute(out)
	_named_here()
	_fields()
	_others()
	_loose()
	_missing()
	_misused()
	_in_a_view()
	_component()
	_system()
	_characters()
	_ground()
	_flat()
	_flat_character()
	_instantiated()
	_layers()
	_early()
	print("%d of %d scenes of switched shapes as they should be" % [cases - failed, cases])
	quit(1 if failed > 0 else 0)


func _lower(root: Node, scripts: Array) -> PurrLower:
	var scene := []
	var build := PurrBuild.new()
	var simulated := {}
	for s in scripts:
		simulated[s.path] = true
	build._walk(root, root, simulated, scene)
	var lower := PurrLower.new()
	lower.scene_reader = func(path: String) -> Dictionary: return build._scene_root(path, simulated)
	lower.lower(scripts, scene, {}, "Test")
	root.free()
	return lower


func _case(name: String, lower: PurrLower, want: Array, problems := [], unwanted := []) -> void:
	cases += 1
	var wrong := PackedStringArray()
	var said := lower.errors.map(func(e: Dictionary) -> String: return "%s:%d %s %s" % [e.file, e.line, e.code, e.message])
	if said.size() != problems.size():
		wrong.append("wanted %d problems, and got %s" % [problems.size(), said])
	for p: String in problems:
		if not said.any(func(s: String) -> bool: return p in s):
			wrong.append("no problem says `%s`: %s" % [p, said])
	for w: String in want:
		if not w in lower.text:
			wrong.append("the Purr has no `%s`" % w)
	for w: String in unwanted:
		if w in lower.text:
			wrong.append("the Purr has `%s`" % w)
	if problems.is_empty():
		var f := FileAccess.open("%s/shapes_%02d.purr" % [out, cases], FileAccess.WRITE)
		f.store_string(lower.text)
		for file: String in lower.mesh_files:
			DirAccess.make_dir_recursive_absolute(out + "/meshes")
			FileAccess.open("%s/meshes/%s" % [out, file], FileAccess.WRITE).store_buffer(lower.mesh_files[file])
	if wrong.is_empty():
		print("ok   %s" % name)
		return
	failed += 1
	printerr("FAIL %s:\n    %s\n%s" % [name, "\n    ".join(wrong), lower.text if problems.is_empty() else ""])


# A script in a file of its own, as Godot keeps the first it read of one
func _script(text: String) -> Dictionary:
	var path := "res://tests/case_shape%d_%d.gd" % [cases, Time.get_ticks_usec()]
	var f := FileAccess.open(path, FileAccess.WRITE)
	f.store_string(text)
	f.close()
	return {"path": path, "text": text}


func _shape(name: String, shape: Shape3D, disabled := false) -> CollisionShape3D:
	var c := CollisionShape3D.new()
	c.name = name
	c.shape = shape
	c.disabled = disabled
	return c


func _shape2d(name: String, shape: Shape2D, disabled := false) -> CollisionShape2D:
	var c := CollisionShape2D.new()
	c.name = name
	c.shape = shape
	c.disabled = disabled
	return c


func _node(node: Node, name: String, script: Dictionary, children: Array) -> Node:
	node.name = name
	if not script.is_empty():
		node.set_script(load(script.path))
	for c: Node in children:
		node.add_child(c)
	return node


func _root(nodes: Array, flat := false) -> Node:
	return _node(Node2D.new() if flat else Node3D.new(), "Main", {}, nodes)


func _named_here() -> void:
	var s := _script("extends SimulatedRigidBody3D" + TICKS + "\t$CollisionShape3D.disabled = true\n\tif $CollisionShape3D.disabled:\n\t\tget_node(\"Lid\").set_deferred(\"disabled\", false)\n")
	var body := _node(RigidBody3D.new(), "Crate", s, [_shape("CollisionShape3D", BoxShape3D.new()), _shape("Lid", BoxShape3D.new(), true), _shape("Foot", SphereShape3D.new())])
	_case("a shape named where it's used is a part of its own, and what no code names stays its body's", _lower(_root([body]), [s]), [
		"Box3D.Sphere { radius = 0.5",
		"var body_0_shape_0 = Spawn(Box3D.Part { of = body_0 }, Box3D.Box { size = float3(1.0, 1.0, 1.0) }, Godot.CollisionShape {  }, GodotSource { node = ",
		"var body_0_shape_1 = Spawn(Box3D.Part { of = body_0 }, Box3D.Box { size = float3(1.0, 1.0, 1.0), off = true }, Godot.CollisionShape { disabled = true }, GodotSource { node = ",
		"godot_shape_0 = body_0_shape_0", "godot_shape_1 = body_0_shape_1",
		".godot_shape_0, true);"], [], ["Box3D.Capsule { }", "Godot.ShapePiece", "Godot.MovesBy"])


func _fields() -> void:
	var s := _script("extends SimulatedAnimatableBody3D\n\n@onready var door: CollisionShape3D = $Door\n@onready var lid := %Lid as CollisionShape3D\n@onready var both: Array[CollisionShape3D] = [$Door, $\"Lid\"]" + TICKS +
		"\tdoor.disabled = not door.disabled\n\tfor one in both:\n\t\tone.disabled = lid.disabled\n\tboth[0].disabled = true\n")
	var body := _node(AnimatableBody3D.new(), "Gate", s, [_shape("Door", BoxShape3D.new()), _shape("Lid", SphereShape3D.new())])
	var root := _root([body])
	body.get_node("Lid").owner = root
	body.get_node("Lid").unique_name_in_owner = true
	_case("fields hold shapes: by `$Path`, by `%Name`, and a list of them", _lower(root, [s]),
		["{ door = body_0_shape_0, lid = body_0_shape_1, both = [body_0_shape_0, body_0_shape_1] }"])


func _others() -> void:
	var s := _script("extends SimulatedIdentity\n\n@export var bridge: CollisionShape3D\n@export var spans: Array[CollisionShape3D]" + TICKS + "\tbridge.disabled = true\n\tfor s in spans:\n\t\ts.disabled = bridge.disabled\n")
	var lever := _node(Node3D.new(), "Lever", s, [])
	var bridge := _node(StaticBody3D.new(), "Bridge", {}, [_shape("Deck", BoxShape3D.new()), _shape("Rail", BoxShape3D.new())])
	lever.set("bridge", bridge.get_node("Deck"))
	lever.set("spans", [bridge.get_node("Rail"), bridge.get_node("Deck")] as Array[CollisionShape3D])
	_case("another body's shape, by the Inspector", _lower(_root([lever, bridge]), [s]),
		["{ bridge = body_1_shape_0, spans = [body_1_shape_1, body_1_shape_0] }"])


func _loose() -> void:
	var s := _script("extends SimulatedRigidBody3D" + TICKS + "\tapply_central_impulse(Vector3.UP)\n")
	var body := _node(RigidBody3D.new(), "Crate", s, [_shape("On", BoxShape3D.new()), _shape("Off", BoxShape3D.new(), true)])
	_case("a game that names no shape has none of it", _lower(_root([body]), [s]), ["Box3D.Box { size = float3(1.0, 1.0, 1.0) }"], [], ["Godot.CollisionShape", "off = true", "Box3D.Part"])


func _missing() -> void:
	var s := _script("extends SimulatedRigidBody3D" + TICKS + "\t$Dor.disabled = true\n")
	_case("a shape its scene doesn't have is said at its line, with those it has",
		_lower(_root([_node(RigidBody3D.new(), "Crate", s, [_shape("Door", BoxShape3D.new())])]), [s]), [],
		[":8 PGD0121 `$Dor` names no collision shape in res://arena.tscn from Crate. The scene's shapes are Crate/Door."])


func _misused() -> void:
	var s := _script("extends SimulatedRigidBody3D\n\n@onready var door: CollisionShape3D = $Door" + TICKS + "\tdoor.position = Vector3.ZERO\n\tdoor.disabled = 3\n\tdoor.set_deferred(\"shape\", null)\n\tvar s = door.shape\n")
	_case("what else a shape has isn't the match's", _lower(_root([_node(RigidBody3D.new(), "Crate", s, [_shape("Door", BoxShape3D.new())])]), [s]), [],
		[":10 PGD0121 `position` of a collision shape", ":11 PGD0121 `disabled` is a bool. This is an int.", ":12 PGD0121 Simulated code sets only a shape's `disabled`", ":13 PGD0121 `shape` of a collision shape"])


func _in_a_view() -> void:
	var s := _script("extends SimulatedRigidBody3D\n\n@onready var door: CollisionShape3D = $Door" + TICKS + "\tdoor.disabled = true\n\n\nfunc _process(_delta: float) -> void:\n\tdoor.disabled = false\n")
	_case("this machine's code only reads it", _lower(_root([_node(RigidBody3D.new(), "Crate", s, [_shape("Door", BoxShape3D.new())])]), [s]), [],
		[":14 PGD0099"])


func _component() -> void:
	var body := _script("extends SimulatedRigidBody3D" + TICKS + "\tapply_central_impulse(Vector3.UP)\n")
	var s := _script("extends SimulatedComponent" + TICKS.replace("(tick", "(Simulated.tick") + "\t$\"../Door\".disabled = true\n")
	_case("a component names a shape of the body it's under", _lower(_root([_node(RigidBody3D.new(), "Crate", body,
		[_shape("Door", BoxShape3D.new()), _node(Node.new(), "Part", s, [])])]), [body, s]), ["godot_shape_0 = body_0_shape_0"])


func _system() -> void:
	var crate := _script("class_name CaseDoor\nextends SimulatedRigidBody3D\n\n@onready var door: CollisionShape3D = $Door\nvar shut := false\n")
	var s := _script("extends SimulatedSystem\n\nstatic func _ready() -> void:\n\tSimulated.on(Simulated.tick, _run)\n\n\nstatic func _run(_delta: float, crate: CaseDoor) -> void:\n\tcrate.door.disabled = not crate.shut\n")
	_case("a system switches the shapes of the bodies it runs for", _lower(_root([_node(RigidBody3D.new(), "Crate", crate, [_shape("Door", BoxShape3D.new())])]), [crate, s]),
		["Godot.DisableShape(world, "])


func _characters() -> void:
	var s := _script("extends SimulatedCharacterBody3D" + TICKS + "\t$Stand.disabled = true\n\t$Crouch.disabled = false\n\tmove_and_slide()\n")
	var body := _node(CharacterBody3D.new(), "Hero", s, [_shape("Stand", CapsuleShape3D.new()), _shape("Crouch", SphereShape3D.new(), true)])
	_case("a character moves by the first of its shapes that's on", _lower(_root([body]), [s]), [
		"shape = 2, radius = 0.5, height = 2.0", "body_0.Add(Godot.MovesBy { shapes = [body_0_shape_0, body_0_shape_1] });"])


func _ground() -> void:
	var s := _script("extends SimulatedIdentity\n\n@export var ground: CollisionShape3D\n@export var rock: CollisionShape3D" + TICKS + "\tground.disabled = true\n\trock.disabled = true\n")
	var map := HeightMapShape3D.new()
	var mesh := ConcavePolygonShape3D.new()
	mesh.set_faces(PackedVector3Array([Vector3.ZERO, Vector3.RIGHT, Vector3.BACK]))
	var land := _node(StaticBody3D.new(), "Land", {}, [_shape("Map", map), _shape("Rock", mesh)])
	var lever := _node(Node3D.new(), "Lever", s, [])
	lever.set("ground", land.get_node("Map"))
	lever.set("rock", land.get_node("Rock"))
	_case("a height map and a mesh go off too", _lower(_root([land, lever]), [s]),
		["Box3D.HeightFieldCollider { baked = ", "{ ground = body_0_shape_0, rock = body_0_shape_1 }"])


func _flat() -> void:
	var s := _script("extends SimulatedRigidBody2D" + TICKS + "\t$Hull.disabled = true\n\t$Ledge.set_deferred(\"disabled\", true)\n")
	var hull := CollisionPolygon2D.new()
	hull.name = "Hull"
	hull.polygon = PackedVector2Array([Vector2(0, 0), Vector2(40, 0), Vector2(40, 10), Vector2(10, 10), Vector2(10, 40), Vector2(0, 40)])
	var ledge := _shape2d("Ledge", RectangleShape2D.new())
	ledge.one_way_collision = true
	var body := _node(RigidBody2D.new(), "Boat", s, [_shape2d("Keel", CircleShape2D.new()), hull, ledge])
	body.mass = 3.0
	_case("a concave polygon's pieces go off together, and a body weighs what it did", _lower(_root([body], true), [s]), [
		"Box2D.Weight { mass = 3.0 }", "Godot.ShapePiece { next = body_0_shape_0_1 }",
		"Box2D.OneWay { angle = 3.1415927, arc = 3.1 }, Godot.CollisionShape {  }"], [], ["Box2D.Circle { radius = 10.0, density = 0.0, friction = 1.0 }, Box2D.OneWay"])


func _flat_character() -> void:
	var text := "extends SimulatedCharacterBody2D" + TICKS + "\t$Stand.disabled = true\n\t$Crouch.disabled = false\n\tmove_and_slide()\n"
	var s := _script(text)
	_case("a 2D character swaps its shapes", _lower(_root([_node(CharacterBody2D.new(), "Hero", s,
		[_shape2d("Stand", CapsuleShape2D.new()), _shape2d("Crouch", CircleShape2D.new(), true)])], true), [s]),
		["body_0.Add(Godot.MovesBy { shapes = [body_0_shape_0, body_0_shape_1] });"])
	var both := _script(text)
	_case("...one at a time", _lower(_root([_node(CharacterBody2D.new(), "Hero", both,
		[_shape2d("Stand", CapsuleShape2D.new()), _shape2d("Crouch", CircleShape2D.new())])], true), [both]), [],
		["PGD0093 Hero starts with 2 shapes on."])


func _instantiated() -> void:
	var crate := _script("class_name CaseCrate\nextends SimulatedRigidBody3D" + TICKS + "\t$Side.disabled = true\n")
	var made := _node(RigidBody3D.new(), "CaseCrate", crate, [_shape("Side", BoxShape3D.new()), _shape("Top", BoxShape3D.new())])
	for c: Node in made.get_children():
		c.owner = made
	var packed := PackedScene.new()
	packed.pack(made)
	var path := "res://tests/case_crate%d.tscn" % cases
	ResourceSaver.save(packed, path)
	made.free()
	var s := _script("extends SimulatedIdentity\n\n@export var crate: PackedScene\n")
	var maker := _node(Node3D.new(), "Maker", s, [])
	maker.set("crate", load(path))
	s.text += TICKS + "\tvar made := crate.instantiate() as CaseCrate\n\tmade.position = Vector3.UP\n\tget_parent().add_child(made)\n"
	_case("the shapes of a scene code instantiates", _lower(_root([maker]), [crate, s]), [
		"var root_shape_0 = Spawn(Box3D.Part { of = root }", "Godot.CollisionShape {  }, GodotPart { root = root, node = 0 }", "root.Send(", "godot_shape_0 = root_shape_0"])


func _layers() -> void:
	var s := _script("extends SimulatedCharacterBody3D" + TICKS + "\t$Shield.disabled = true\n\tset_collision_mask_value(2, true)\n\tmove_and_slide()\n")
	var body := _node(CharacterBody3D.new(), "Hero", s, [_shape("CollisionShape3D", CapsuleShape3D.new()), _shape("Shield", BoxShape3D.new(), true)])
	var wall := _node(StaticBody3D.new(), "Wall", {}, [_shape("CollisionShape3D", BoxShape3D.new())])
	wall.collision_layer = 2
	_case("a mask code sets reaches a body's parts, and what a character's moves meet", _lower(_root([body, wall]), [s]), [
		"Box3D.FiltersAsBody", "character.meets = layers.mask;", "Godot.SetFilter(filter, layers.layer, layers.mask, false);"])


func _early() -> void:
	var s := _script("extends SimulatedRigidBody3D\n\nfunc _ready() -> void:\n\tSimulated.on(early_spawned, _made)\n\n\nfunc _made() -> void:\n\t$Door.disabled = true\n")
	_case("`early_spawned` has no shapes yet", _lower(_root([_node(RigidBody3D.new(), "Crate", s, [_shape("Door", BoxShape3D.new())])]), [s]), [],
		[":8 PGD0121 The collision shapes code reaches are made after `early_spawned`"])
