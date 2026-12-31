## Collision shapes simulated code turns off and on, as the build reads them of a scene and the lowering writes them
## (PurrLowerShape): each case a scene made here of Godot's nodes, walked and lowered as the build
## does its main scene, and the lines the Purr must have, or the problems it must say. Each case's Purr is written to
## the folder given, for purrc to check. Run by purr_godot_lower.
extends SceneTree

const TICKS := "\n\n#@simulate\nfunc _run(_delta: float) -> void:\n"

var failed := 0
var cases := 0
var out := ""


func _initialize() -> void:
	out = OS.get_cmdline_user_args()[0]
	DirAccess.make_dir_recursive_absolute(out)
	_named_here()
	_fields()
	_picked()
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
	_sizes()
	_size_fields()
	_sizes_refused()
	_sizes_shared()
	_sizes_flat()
	_sizes_character()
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
		"var body_0_shape_0 = Spawn(Box3D.Part { of = body_0 }, Box3D.Box { size = float3(1.0, 1.0, 1.0), friction = 1.0 }, Godot.CollisionShape {  }, GodotSource { node = ",
		"var body_0_shape_1 = Spawn(Box3D.Part { of = body_0 }, Box3D.Box { size = float3(1.0, 1.0, 1.0), friction = 1.0, off = true }, Godot.CollisionShape { disabled = true }, GodotSource { node = ",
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


func _picked() -> void:
	var s := _script("extends SimulatedAnimatableBody3D\n\n@onready var both: Array[CollisionShape3D] = [$Door, $Lid]\nvar n := 0" + TICKS + "\tboth[next()].disabled = step() > 0.2\n\tboth[next()].position = Vector3(step(), 0, 0)\n"
		+ "\n\nfunc next() -> int:\n\tn += 1\n\treturn n % 2\n\n\nfunc step() -> float:\n\tn += 1\n\treturn n * 0.1\n")
	_case("a shape that code picks is set by what more code works out", _lower(_root([_node(AnimatableBody3D.new(), "Gate", s, [_shape("Door", BoxShape3D.new()), _shape("Lid", SphereShape3D.new())])]), [s]),
		["Godot.DisableShape(world, node__", "Godot.SetShapePosition(world, node__"], [], ["Godot.SetLocalPositionOf"])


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
	_case("a game that names no shape has none of it", _lower(_root([body]), [s]), ["Box3D.Box { size = float3(1.0, 1.0, 1.0), friction = 1.0 }"], [], ["Godot.CollisionShape", "off = true", "Box3D.Part"])


func _missing() -> void:
	var s := _script("extends SimulatedRigidBody3D" + TICKS + "\t$Dor.disabled = true\n")
	_case("a shape its scene doesn't have is said at its line, with those it has",
		_lower(_root([_node(RigidBody3D.new(), "Crate", s, [_shape("Door", BoxShape3D.new())])]), [s]), [],
		[":5 PGD0121 `$Dor` names no collision shape in res://arena.tscn from Crate. The scene's shapes are Crate/Door."])


func _misused() -> void:
	var s := _script("extends SimulatedRigidBody3D\n\n@onready var door: CollisionShape3D = $Door" + TICKS + "\tdoor.rotation = Vector3.ZERO\n\tdoor.disabled = 3\n\tdoor.set_deferred(\"shape\", null)\n\tdoor.shape = null\n")
	_case("what else a shape has isn't the match's", _lower(_root([_node(RigidBody3D.new(), "Crate", s, [_shape("Door", BoxShape3D.new())])]), [s]), [],
		[":7 PGD0121 `rotation` of a collision shape", ":8 PGD0121 `disabled` is a bool. This is an int.", ":9 PGD0121 Simulated code sets only a shape's `disabled`", ":10 PGD0121 Simulated code can't give a collision shape another `shape`"])


func _in_a_view() -> void:
	var s := _script("extends SimulatedRigidBody3D\n\n@onready var door: CollisionShape3D = $Door" + TICKS + "\tdoor.disabled = true\n\n\nfunc _process(_delta: float) -> void:\n\tdoor.disabled = false\n")
	_case("this machine's code only reads it", _lower(_root([_node(RigidBody3D.new(), "Crate", s, [_shape("Door", BoxShape3D.new())])]), [s]), [],
		[":11 PGD0099"])


func _component() -> void:
	var body := _script("extends SimulatedRigidBody3D" + TICKS + "\tapply_central_impulse(Vector3.UP)\n")
	var s := _script("extends SimulatedComponent" + TICKS + "\t$\"../Door\".disabled = true\n")
	_case("a component names a shape of the body it's under", _lower(_root([_node(RigidBody3D.new(), "Crate", body,
		[_shape("Door", BoxShape3D.new()), _node(Node.new(), "Part", s, [])])]), [body, s]), ["godot_shape_0 = body_0_shape_0"])


func _system() -> void:
	var crate := _script("class_name CaseDoor\nextends SimulatedRigidBody3D\n\n@onready var door: CollisionShape3D = $Door\nvar shut := false\n")
	var s := _script("extends SimulatedSystem\n\n#@simulate\nstatic func _run(_delta: float, crate: CaseDoor) -> void:\n\tcrate.door.disabled = not crate.shut\n")
	_case("a system switches the shapes of the bodies it runs for", _lower(_root([_node(RigidBody3D.new(), "Crate", crate, [_shape("Door", BoxShape3D.new())])]), [crate, s]),
		["Godot.DisableShape(world, "])


func _characters() -> void:
	var s := _script("extends SimulatedCharacterBody3D" + TICKS + "\t$Stand.disabled = true\n\t$Crouch.disabled = false\n\tmove_and_slide()\n")
	var body := _node(CharacterBody3D.new(), "Hero", s, [_shape("Stand", CapsuleShape3D.new()), _shape("Crouch", SphereShape3D.new(), true)])
	_case("a character moves by the first of its shapes that's on", _lower(_root([body]), [s]), [
		"shape = 2, radius = 0.5, height = 2.0", "body_0.Add(Godot.MovesBy { shapes = [body_0_shape_0, body_0_shape_1] });"])
	var walks := "extends SimulatedCharacterBody3D" + TICKS + "%s\tmove_and_slide()\n"
	for of: Array in [["a cylinder", "", [_shape("Can", CylinderShape3D.new())], "PGD0093 Hero moves by Can, a CylinderShape3D"],
			["a convex shape before its capsule", "", [_shape("Rock", _hull()), _shape("Body", CapsuleShape3D.new())], "PGD0093 Hero moves by Rock, a ConvexPolygonShape3D"],
			["a cylinder code resizes", "\t$Can.shape.height = 1.0\n", [_shape("Can", CylinderShape3D.new())], "PGD0093 Hero moves by Can, a CylinderShape3D"],
			["a cylinder alone, which code turns on", "\t$Can.disabled = false\n", [_shape("Can", CylinderShape3D.new(), true)], "PGD0093 Hero moves by Can, a CylinderShape3D"],
			["no shape", "", [], "PGD0093 Hero has no shape. "],
			["none that's on", "", [_shape("Body", CapsuleShape3D.new(), true)], "PGD0093 Hero has no shape that's on"]]:
		var walker := _script(walks % of[1])
		_case("a 3D character with %s is refused" % of[0], _lower(_root([_node(CharacterBody3D.new(), "Hero", walker, of[2])]), [walker]), [], [of[3]])
	for of: Array in [["a capsule and a cylinder after it", "", [_shape("Body", CapsuleShape3D.new()), _shape("Can", CylinderShape3D.new())], "shape = 2, radius = 0.5, height = 2.0"],
			["a cylinder code turns on beside its capsule", "\t$Can.disabled = false\n", [_shape("Body", CapsuleShape3D.new()), _shape("Can", CylinderShape3D.new(), true)], "shape = 2, radius = 0.5, height = 2.0"],
			["a cylinder code swaps for its capsule before it moves", "\t$Can.disabled = true\n\t$Body.disabled = false\n",
				[_shape("Can", CylinderShape3D.new()), _shape("Body", CapsuleShape3D.new(), true)], "Godot.MovesBy { shapes = [body_0_shape_0, body_0_shape_1] }"]]:
		var walker := _script(walks % of[1])
		_case("...and one with %s isn't" % of[0], _lower(_root([_node(CharacterBody3D.new(), "Hero", walker, of[2])]), [walker]), [of[3]])
	var still := _script("extends SimulatedIdentity\n\n@export var rewind := false" + TICKS + "\tpass\n")
	_case("...nor one whose script never moves it, and one with none", _lower(_root([_node(CharacterBody3D.new(), "Post", still, [_shape("Can", CylinderShape3D.new())]),
		_node(CharacterBody3D.new(), "Prop", {}, [])]), [still]), ["Godot.Character3D { "])
	var made := _script("class_name CaseWalker\n" + walks % "")
	var maker := _maker("CaseWalker", _node(CharacterBody3D.new(), "CaseWalker", made, [_shape("Can", CylinderShape3D.new())]))
	_case("...and the root of a scene code makes is said once", _lower(_root([maker[0]]), [made, maker[1]]), [], ["PGD0093 The scene's root moves by Can, a CylinderShape3D"])


func _hull() -> ConvexPolygonShape3D:
	var hull := ConvexPolygonShape3D.new()
	hull.points = PackedVector3Array([Vector3.ZERO, Vector3.RIGHT, Vector3.UP, Vector3.BACK])
	return hull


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


# A node whose code instantiates a scene of `made`, a `cls`, and its script
func _maker(cls: String, made: Node) -> Array:
	for c: Node in made.get_children():
		c.owner = made
	var packed := PackedScene.new()
	packed.pack(made)
	var path := "res://tests/case_made%d.tscn" % cases
	ResourceSaver.save(packed, path)
	made.free()
	var s := _script("extends SimulatedIdentity\n\n@export var scene: PackedScene\n")
	var maker := _node(Node3D.new(), "Maker", s, [])
	maker.set("scene", load(path))
	s.text += TICKS + "\tvar one := scene.instantiate() as %s\n\tone.position = Vector3.UP\n\tget_parent().add_child(one)\n" % cls
	return [maker, s]


func _instantiated() -> void:
	var crate := _script("class_name CaseCrate\nextends SimulatedRigidBody3D" + TICKS + "\t$Side.disabled = true\n")
	var maker := _maker("CaseCrate", _node(RigidBody3D.new(), "CaseCrate", crate, [_shape("Side", BoxShape3D.new()), _shape("Top", BoxShape3D.new())]))
	_case("the shapes of a scene code instantiates", _lower(_root([maker[0]]), [crate, maker[1]]), [
		"loose entity shape_0 // Side\n        {\n            Box3D.Part { of = this.root };", "Godot.CollisionShape {  };\n            Godot.ScenePart { root = this.root, node = 0, holder = this.root };",
		"CaseCrate { godot_shape_0 = shape_0 };", "GodotLinks.Give0(value) at made;"], [], ["Godot.BodyRoot"])
	var hatch := _script("class_name CaseHatch\nextends SimulatedIdentity\n\nvar ticks := 0" + TICKS + "\tticks += 1\n")
	maker = _maker("CaseHatch", _node(StaticBody3D.new(), "CaseHatch", hatch, [_shape("Side", BoxShape3D.new())]))
	_case("...and one whose root is a body by its node and not by its script", _lower(_root([maker[0]]), [hatch, maker[1]]), [
		"Godot.BodyRoot", "Godot.PutBeside(world, one__ent, this);"])


func _layers() -> void:
	var s := _script("extends SimulatedCharacterBody3D" + TICKS + "\t$Shield.disabled = true\n\tset_collision_mask_value(2, true)\n\tmove_and_slide()\n")
	var body := _node(CharacterBody3D.new(), "Hero", s, [_shape("CollisionShape3D", CapsuleShape3D.new()), _shape("Shield", BoxShape3D.new(), true)])
	var wall := _node(StaticBody3D.new(), "Wall", {}, [_shape("CollisionShape3D", BoxShape3D.new())])
	wall.collision_layer = 2
	_case("a mask code sets reaches a body's parts, and what a character's moves meet", _lower(_root([body, wall]), [s]), [
		"Box3D.FiltersAsBody", "character.meets = layers.mask;", "Godot.SetFilter(filter, layers.layer, 0, false);"])


func _early() -> void:
	var s := _script("extends SimulatedRigidBody3D\n\n#@on(early_spawned)\nfunc _made() -> void:\n\t$Door.disabled = true\n")
	_case("`early_spawned` has no shapes yet", _lower(_root([_node(RigidBody3D.new(), "Crate", s, [_shape("Door", BoxShape3D.new())])]), [s]), [],
		[":5 PGD0121 The collision shapes code reaches are made after `early_spawned`"])


func _sizes() -> void:
	var s := _script("extends SimulatedRigidBody3D\n\nvar tall := 0.0" + TICKS + "\t$CollisionShape3D.shape.size = Vector3(1, 0.5, 1)\n\t$CollisionShape3D.shape.size.y *= 0.5\n\t$CollisionShape3D.position.y -= 0.25\n" +
		"\t$Foot.shape.radius += 1\n\ttall = $CollisionShape3D.shape.size.y + $Foot.shape.radius + $CollisionShape3D.position.length()\n" +
		"\tvar can := $Can.shape as CylinderShape3D\n\tif can:\n\t\tcan.height = 2.0\n\tif $Foot.shape is SphereShape3D:\n\t\t($Foot.shape as SphereShape3D).radius = 0.25\n\t$Foot.shape.set_deferred(\"radius\", 0.5)\n\t$Foot.set_deferred(\"position\", Vector3.UP)\n")
	var body := _node(RigidBody3D.new(), "Crate", s, [_shape("CollisionShape3D", BoxShape3D.new()), _shape("Foot", SphereShape3D.new()), _shape("Can", CylinderShape3D.new())])
	body.get_node("CollisionShape3D").scale = Vector3(2, 1, 1)
	_case("a shape's size and place set in every way GDScript has", _lower(_root([body]), [s]), [
		"Godot.CollisionShape { position = float3(0.0, 0.0, 0.0), size = float3(1.0, 1.0, 1.0) }, Godot.ShapeSize { kind = 1, scale = float3(1.0, 1.0, 1.0), grown = float3(2.0, 1.0, 1.0) }",
		"Godot.CollisionShape { position = float3(0.0, 0.0, 0.0), radius = 0.5, height = 2.0 }, Godot.ShapeSize { kind = 4,", "made = float2(0.5, 2.0)",
		"godot_shape_0, float3(1", ".y *= 0.5; Godot.SetShapeSize(world, ", ".y -= 0.25; Godot.SetShapePosition(world, ", "+= 1; Godot.SetShapeRadius(world, ",
		"Godot.ShapeAs(world, ", "Godot.SetShapeHeight(world, can, 2.0);"], [], ["Godot.SharedSize"])


func _size_fields() -> void:
	var s := _script("extends SimulatedAnimatableBody3D\n\n@onready var door: CollisionShape3D = $Door\n@onready var box: BoxShape3D = $Door.shape\n@onready var ball := $Lid.shape as SphereShape3D" + TICKS +
		"\tvar slab: BoxShape3D = door.shape\n\tslab.size = box.size / 2.0\n\tball.radius = slab.size.x\n\tdoor.shape.size += Vector3.ONE\n")
	var body := _node(AnimatableBody3D.new(), "Gate", s, [_shape("Door", BoxShape3D.new()), _shape("Lid", SphereShape3D.new())])
	_case("fields and locals hold a node's Shape", _lower(_root([body]), [s]),
		["{ door = body_0_shape_0, box = body_0_shape_0, ball = body_0_shape_1 }", "Entity slab = "])


func _sizes_refused() -> void:
	var s := _script("extends SimulatedRigidBody3D\n\n@onready var ball: SphereShape3D = $Door.shape\n@export var loose: BoxShape3D" + TICKS +
		"\tball.size = Vector3.ONE\n\t$Door.shape.margin = 0.1\n\t$Door.shape.size = 1.0\n\t$Door.shape.size.w = 1.0\n")
	_case("what a Shape doesn't have is said", _lower(_root([_node(RigidBody3D.new(), "Crate", s, [_shape("Door", BoxShape3D.new())])]), [s]), [],
		[":4 PGD0121 `loose` holds no node's Shape.", ":8 PGD0121 A SphereShape3D has no `size`.", ":9 PGD0121 `margin` of a Shape3D isn't part of the match", ":10 PGD0121 `size` is a Vector3. This is a float.", ":11 PGD0121 `size` is a Vector3, which has no `w`."])


func _sizes_shared() -> void:
	var s := _script("extends SimulatedRigidBody3D" + TICKS + "\t$Left.shape.size.x = 2.0\n\t$Right.disabled = true\n")
	var one := BoxShape3D.new()
	_case("two nodes with the one Shape are resized together", _lower(_root([_node(RigidBody3D.new(), "Crate", s, [_shape("Left", one), _shape("Right", one)])]), [s]),
		["Godot.SharedSize { resource = 0 }", "Godot.SharedSize { resource = 0, whose = body_0_shape_0 }"])


func _sizes_flat() -> void:
	var s := _script("extends SimulatedRigidBody2D" + TICKS + "\t$CollisionShape2D.shape.size = Vector2(40, 10)\n\t$CollisionShape2D.position.y += 5.0\n\t$Pill.shape.height = 60\n\t$Line.shape.b = Vector2(0, 30)\n\t$Hull.disabled = true\n\t$Hull.position = Vector2(1, 2)\n")
	var hull := CollisionPolygon2D.new()
	hull.name = "Hull"
	hull.polygon = PackedVector2Array([Vector2(0, 0), Vector2(40, 0), Vector2(40, 10), Vector2(10, 10), Vector2(10, 40), Vector2(0, 40)])
	var pill := CapsuleShape2D.new()
	pill.radius = 10.0
	pill.height = 20.0
	var tilted := _shape2d("CollisionShape2D", RectangleShape2D.new())
	tilted.rotation = 0.5
	_case("2D's, a tilted rectangle, a capsule that starts round and a polygon moved among them", _lower(_root([_node(RigidBody2D.new(), "Boat", s, [tilted, _shape2d("Pill", pill), _shape2d("Line", SegmentShape2D.new()), hull])], true), [s]),
		["Box2D.Capsule { a = float2(0.0, 0.0), b = float2(0.0, 0.0), radius = 10.0", "Godot.SetShapeEndB(world, ", "kind = 0, ", "Godot.SetShapeSize(world, "])


func _sizes_character() -> void:
	var s := _script("extends SimulatedCharacterBody3D" + TICKS + "\t$CollisionShape3D.shape.height = 1.0\n\t$CollisionShape3D.position.y = -0.5\n\tmove_and_slide()\n")
	var body := _node(CharacterBody3D.new(), "Hero", s, [_shape("CollisionShape3D", CapsuleShape3D.new())])
	_case("a character crouches", _lower(_root([body]), [s]), ["Godot.MovesBy { shapes = [body_0_shape_0] }", "Godot.SetShapeHeight(world, "])
