## RayCast nodes that simulated code asks, as the build reads them of a scene and the lowering writes them (PurrLowerRay):
## which are in the match, what each is set to, every way a script names one, and what is said of the rest. The scenes are
## made and checked as shapes_cases.gd's are. What they meet when played is tests/rays. Run by purr_godot_lower.
extends "res://tests/pointed_cases.gd"


func _initialize() -> void:
	out = OS.get_cmdline_user_args()[0]
	DirAccess.make_dir_recursive_absolute(out)
	_named()
	_settings()
	_unnamed()
	_changed()
	_masks()
	_own_place()
	_asked_kind()
	_from_others()
	_by_place()
	_wrong()
	_missing()
	_twice()
	_in_views()
	_early()
	_moved()
	_flat_rays()
	print("%d of %d scenes of RayCast nodes as they should be" % [cases - failed, cases])
	quit(1 if failed > 0 else 0)


func _ray(name: String, target := Vector3(0, -1, 0)) -> RayCast3D:
	var r := RayCast3D.new()
	r.name = name
	r.target_position = target
	return r


func _body(s: Dictionary, children: Array) -> Node:
	return _root([_node(CharacterBody3D.new(), "Hero", s, [_shape("Shape", CapsuleShape3D.new())] + children)])


func _named() -> void:
	var s := _script("extends SimulatedCharacterBody3D\n\n@export var one: RayCast3D\n@export var many: Array[RayCast3D]\n@onready var down: RayCast3D = $Down\n@onready var ahead := %Ahead as RayCast3D\n"
		+ "@onready var sides: Array[RayCast3D] = [$Left, $\"Under/Right\"]\nvar near := false" + TICKS
		+ "\tnear = one.is_colliding() or down.is_colliding() or $Here.is_colliding() or get_node(\"There\").is_colliding() or ($Cast as RayCast3D).enabled\n"
		+ "\tfor r in many + sides:\n\t\tnear = near or r.is_colliding()\n\tif ahead.enabled and sides[0].enabled:\n\t\tnear = $MyRayCast.enabled\n")
	var root := _body(s, [_ray("One"), _ray("Two"), _ray("Down"), _ray("Ahead"), _ray("Left"), _node(Node3D.new(), "Under", {}, [_ray("Right")]),
		_ray("Here"), _ray("There"), _ray("Cast"), _ray("MyRayCast")])
	var hero := root.get_node("Hero")
	hero.set("one", hero.get_node("One"))
	hero.set("many", [hero.get_node("Two"), null] as Array[RayCast3D])
	hero.get_node("Ahead").owner = root
	hero.get_node("Ahead").unique_name_in_owner = true
	_case("a ray is named by the Inspector, a path, a unique name, a list and where it's used", _lower(root, [s]), [
		"one = node_1", "many = [node_2, default]", "down = node_3", "ahead = node_4", "sides = [node_5, node_6]", "godot_ray_0 = node_7",
		"godot_ray_1 = node_8", "godot_ray_2 = node_9", "godot_ray_3 = node_10", "Godot.RayOf(world, "])


func _settings() -> void:
	var s := _script("extends SimulatedCharacterBody3D\n\nvar near := false" + TICKS + "\tnear = $A.is_colliding() or $B.is_colliding()\n")
	var b := _ray("B", Vector3(1, 2, 3))
	b.enabled = false
	b.collide_with_areas = true
	b.collide_with_bodies = false
	b.hit_from_inside = true
	b.exclude_parent = false
	b.position = Vector3(0, 1, 0)
	_case("each setting of the Inspector is the match's", _lower(_body(s, [_ray("A"), b]), [s]), [
		"Godot.RayCast { target = float3(0.0, -1.0, 0.0), parent = body_0 }",
		"localPosition = float3(0.0, 1.0, 0.0)",
		"Godot.RayCast { enabled = false, target = float3(1.0, 2.0, 3.0), areas = true, bodies = false, inside = true, excludeParent = false, parent = body_0 }"])


func _unnamed() -> void:
	var gun := _script(HOLDS)
	var s := _script("extends SimulatedCharacterBody3D\n\n@onready var _mine: RayCast3D = $Mine\n\n" + TICKS.strip_edges(true, false) + "\tposition.y += 1.0\n\n\nfunc _process(_delta: float) -> void:\n\tif $Shown.is_colliding() and _mine.is_colliding():\n\t\tpass\n")
	var root := _body(s, [_ray("Mine"), _node(_ray("Shown"), "Shown", {}, [_node(Node3D.new(), "Gun", gun, [])])])
	_case("one only this machine's code asks isn't in the match, and what's under it is under the body", _lower(root, [s, gun]),
		["node_1.SetParent(node_0); // where it is, under Hero"], [], ["Godot.RayCast", "Hero/Mine"])
	var plain := _script(HOLDS)
	_case("a game with no such ray has nothing of them", _lower(_root([_node(Node3D.new(), "Gun", plain, []), _ray("Ray")]), [plain]), [], [], ["Godot.RayCast"])


func _changed() -> void:
	var s := _script("extends SimulatedCharacterBody3D\n\nvar at := Vector3.ZERO\nvar on := 0" + TICKS + "\tvar r := $Ray as RayCast3D\n\tr.enabled = not r.enabled\n\tr.target_position = Vector3.UP\n\tr.target_position *= 2\n"
		+ "\tr.target_position.y -= 1\n\t$Ray.exclude_parent = false\n\t$Ray.collide_with_areas = true\n\t$Ray.collide_with_bodies = false\n\t$Ray.hit_from_inside = true\n\tr.position = Vector3.UP\n"
		+ "\tr.force_raycast_update()\n\tat = r.target_position + r.get_collision_point() + r.get_collision_normal() + r.global_position\n\ton = r.collision_mask\n\tif r.get_collider() == self:\n\t\ton = 0\n")
	_case("what the Inspector sets, code does too", _lower(_body(s, [_ray("Ray")]), [s]), [
		"Godot.EnableRay(world, r, ", "edited.target = float3(", "edited.target *= 2;", "edited.target.y -= 1;", "edited.excludeParent = false;",
		"edited.areas = true;", "edited.bodies = false;", "edited.inside = true;", "Godot.UpdateRay(world, physics, r, this, body);",
		"on = int(Godot.RayOf(world, r).mask);", "Godot.ColliderOf(world, r) == this"], [], ["CollisionFilter"])
	var two := _script("extends SimulatedCharacterBody3D\n\n@onready var rays: Array[RayCast3D] = [$A, $B]\nvar n := 0" + TICKS + "\trays[next()].enabled = step() > 0.2\n\trays[next()].target_position.y = step()\n"
		+ "\n\nfunc next() -> int:\n\tn += 1\n\treturn n % 2\n\n\nfunc step() -> float:\n\tn += 1\n\treturn n * 0.1\n")
	_case("...of a ray that code picks, by what more code works out", _lower(_body(two, [_ray("A"), _ray("B")]), [two]), [
		"Godot.EnableRay(world, node__", "edited.target.y = "], [], ["Godot.SetLocalPositionOf"])


func _masks() -> void:
	var asks := _script("extends SimulatedCharacterBody3D\n\nvar near := false" + TICKS + "\tnear = $Ray.is_colliding()\n")
	var ray := func(mask: int) -> RayCast3D:
		var r := _ray("Ray")
		r.collision_mask = mask
		return r
	_case("a mask that leaves out the one layer there is meets nothing", _lower(_body(asks, [ray.call(4)]), [asks]), ["parent = body_0, mask = 0x0 }"])
	_case("...and one that has it meets all", _lower(_body(asks, [ray.call(5)]), [asks]), ["parent = body_0 }"], [], ["CollisionFilter"])
	var root := _body(asks, [ray.call(5)])
	root.get_node("Hero").collision_layer = 4
	_case("a mask is as it is where a body has a layer", _lower(root, [asks]), ["parent = body_0, mask = 0x5 }", "Box3D.CollisionFilter {"])
	var sets := _script("extends SimulatedCharacterBody3D" + TICKS + "\t$Ray.collision_mask = 6\n\t$Ray.collision_mask |= 1 << 3\n")
	_case("code sets a mask, and each body has its layer for it", _lower(_body(sets, [_ray("Ray")]), [sets]), [
		"edited.mask = long(6) & 0xFFFFFFFFL;", "edited.mask = long(int(edited.mask) | (", "Box3D.CollisionFilter {"])


func _own_place() -> void:
	var s := _script("extends SimulatedIdentity\n\nvar near := false" + TICKS + "\tposition.y += 1.0\n\tlook()\n\n\nfunc look() -> void:\n\t$Ray.force_raycast_update()\n\tnear = $Ray.is_colliding()\n")
	_case("a helper looks from where the code put its node", _lower(_root([_node(Node3D.new(), "Gun", s, [_ray("Ray")])]), [s]), ["Godot.UpdateRay(world, physics, ", ", me, transform);"])
	var body := _script("extends SimulatedRigidBody3D" + TICKS + "\tapply_central_impulse(Vector3.UP)\n")
	var part := _script("extends SimulatedComponent\n\nvar near := false" + TICKS + "\t$\"../Ray\".force_raycast_update()\n\tnear = $\"../Ray\".is_colliding()\n")
	_case("a component names a ray of the body it's under", _lower(_root([_node(RigidBody3D.new(), "Crate", body,
		[_shape("Shape", BoxShape3D.new()), _ray("Ray"), _node(Node.new(), "Part", part, [])])]), [body, part]), ["godot_ray_0 = node_1"])
	var crate := _script("class_name CaseRayed\nextends SimulatedRigidBody3D\n\n@onready var ray: RayCast3D = $Ray\nvar near := false\n")
	var sys := _script("extends SimulatedSystem\n\n#@simulate\nstatic func _run(_delta: float, crate: CaseRayed) -> void:\n\tcrate.position.y += 1.0\n\tcrate.ray.force_raycast_update()\n\tcrate.near = crate.ray.is_colliding()\n")
	_case("a system looks from where it put the body it runs for", _lower(_root([_node(RigidBody3D.new(), "Crate", crate, [_shape("Shape", BoxShape3D.new()), _ray("Ray")])]), [crate, sys]),
		["Godot.UpdateRay(world, physics, ", ", this, body);"])


func _asked_kind() -> void:
	var s := _script("extends SimulatedIdentity\n\n@export var spot: Node3D\nvar near := false" + TICKS + "\tif spot is RayCast3D:\n\t\tnear = (spot as RayCast3D).is_colliding()\n")
	_case("`is` and `as` know a ray", _lower(_set_spot(_root([_node(Node3D.new(), "Gun", s, []), _ray("Ray")]), "Gun", "Ray"), [s]),
		["world.Has<Godot.RayCast>(", "Godot.RayCast { target = "])


func _from_others() -> void:
	var base := _script("class_name CaseLooker\nextends SimulatedCharacterBody3D\n\nvar near := false\n\n#@simulate\nfunc _run(_delta: float) -> void:\n\tnear = $Ray.is_colliding()\n")
	var s := _script("extends \"%s\"\n\nvar more := 0\n" % base.path)
	_case("a ray an ancestor's code names", _lower(_body(s, [_ray("Ray")]), [base, s]), ["godot_ray_0 = node_1"])


# One that no field and no path of the code names, but where it is does: what its own script asks, or one under it
func _by_place() -> void:
	var there := ["Godot.RayCast { target = float3(0.0, -1.0, 0.0) }"]
	for how: String in ["near = (get_parent() as RayCast3D).is_colliding()", "var ray: RayCast3D = get_parent()\n\tnear = ray.is_colliding()",
			"near = $\"..\".is_colliding()", "near = get_parent() is RayCast3D"]:
		var under := _script("extends SimulatedComponent\n\nvar near := false" + TICKS + "\t%s\n" % how)
		_case("a component asks the ray it's under: `%s`" % how, _lower(_root([_node(_ray("Eye"), "Eye", {}, [_node(Node.new(), "Own", under, [])])]), [under]), there)
	var own := _script("class_name CaseEye\nextends SimulatedIdentity\n\nvar near := false" + TICKS + "\tnear = ((self as Node) as RayCast3D).is_colliding()\n")
	_case("a ray's own script asks it", _lower(_root([_node(_ray("Eye"), "Eye", own, [])]), [own]), there)
	var maker := _maker("CaseEye", _node(_ray("CaseEye"), "CaseEye", own, []))
	_case("...and is the root of a scene code makes", _lower(_root([maker[0]]), [own, maker[1]]), there)
	var idle := _script("class_name CaseIdle\nextends SimulatedIdentity\n\nvar age := 0" + TICKS + "\tage += 1\n")
	var part := _script("extends SimulatedComponent\n\nvar near := false" + TICKS + "\tnear = $\"..\".is_colliding()\n")
	maker = _maker("CaseIdle", _node(_ray("CaseIdle"), "CaseIdle", idle, [_node(Node.new(), "Part", part, [])]))
	_case("...or a component under that root, by its path", _lower(_root([maker[0]]), [idle, part, maker[1]]), there)
	maker = _maker("CaseIdle", _node(_ray("CaseIdle"), "CaseIdle", idle, []))
	_case("one whose script asks nothing of it is a node like any other", _lower(_root([_node(_ray("Idle"), "Idle", idle, []), maker[0]]), [idle, maker[1]]),
		["CaseIdle { age = 0 }, GodotSource {", "return CaseIdle { age = 0 };"], [], ["Godot.RayCast"])


func _wrong() -> void:
	for of: Array in [["$Ray.add_exception(self)", "PGD0130 `add_exception()` of a RayCast isn't part of the match. "],
			["$Ray.clear_exceptions()", "give it a collision layer that the ray's `collision_mask` leaves out"],
			["$Ray.hit_back_faces = false", "PGD0130 `hit_back_faces` of a RayCast isn't part of the match. "],
			["near = $Ray.get_collider_shape() == 0", "PGD0130 `get_collider_shape()` of a RayCast"],
			["$Ray.enabled = 1", "PGD0130 `enabled` is a bool. This is an int."],
			["$Ray.target_position = Vector2.ONE", "PGD0130 `target_position` is a Vector3. This is a Vector2."],
			["$Ray.target_position.w = 1.0", "PGD0130 `target_position` is a Vector3, which has no `w`."],
			["$Ray.collision_mask = 1.5", "PGD0130 `collision_mask` is a int. This is a float."],
			["$Ray.is_colliding(1)", "PGD0130 `is_colliding()` takes no arguments."]]:
		var s := _script("extends SimulatedCharacterBody3D\n\nvar near := false" + TICKS + "\t%s\n\tif $Ray.is_colliding():\n\t\tnear = true\n" % of[0])
		_case("`%s` is said" % of[0], _lower(_body(s, [_ray("Ray")]), [s]), [], [of[1]])


func _missing() -> void:
	var s := _script("extends SimulatedCharacterBody3D\n\n@onready var down: RayCast3D = $Dwon\nvar near := false" + TICKS + "\tnear = down.is_colliding()\n")
	_case("a path to no ray says which there are", _lower(_body(s, [_ray("Down")]), [s]), [], [":3 PGD0130 `$Dwon` names no RayCast in "])


# What's said of a ray is said once, also in a game that's lowered twice: one where an `int` turns out to hold a player
func _twice() -> void:
	var own := _script("extends SimulatedIdentity\n\nvar age := 0" + TICKS + "\tage += 1\n")
	for more: String in ["", "\twho = owner_id\n"]:
		var gun := _script("extends SimulatedIdentity\n\nvar who := -1" + TICKS + "\tposition.x += 1.0\n" + more)
		var eye := _node(_ray("Eye"), "Eye", own, [])
		eye.top_level = true
		_lower(_root([_node(Node3D.new(), "Gun", gun, [eye])]), [gun, own])
		_says("Top Level on a ray%s" % ("" if more == "" else ", in a game that's lowered twice"), ["PGD0092 Gun/Eye has Top Level on"])


func _in_views() -> void:
	var s := _script("extends SimulatedCharacterBody3D\n\n@onready var down: RayCast3D = $Down\nvar near := false" + TICKS + "\tnear = down.is_colliding()\n\n\nfunc _process(_delta: float) -> void:\n\tif down.is_colliding():\n\t\tdown.enabled = false\n")
	_case("this machine's code reads what the match saved, and sets nothing", _lower(_body(s, [_ray("Down")]), [s]), [], [
		"PGD0115 `is_colliding` asks Godot's own RayCast here", "PGD0099"])


func _early() -> void:
	var s := _script("extends SimulatedCharacterBody3D\n\n#@on(early_spawned)\nfunc _made() -> void:\n\t$Ray.enabled = false\n")
	_case("`early_spawned` has no rays yet", _lower(_body(s, [_ray("Ray")]), [s]), [], [":5 PGD0130 The RayCast nodes code asks are made after `early_spawned`"])


func _moved() -> void:
	var s := _script("extends SimulatedIdentity\n\nvar near := false" + TICKS + "\tnear = $Ray.is_colliding()\n")
	var scene := func(track: String) -> Node: return _root([_node(Node3D.new(), "Gun", s, [_ray("Ray"), _ray("Other")]), _player(track)])
	_case("one an animation moves is said", _lower(scene.call("Gun/Ray:position"), [s]), [], ["PGD0106 A field of simulated code is set to Gun/Ray, which the animations of Player move. "])
	_case("...and not one no code names", _lower(scene.call("Gun/Other:position"), [s]), ["Godot.RayCast"])


func _flat_rays() -> void:
	var s := _script("extends SimulatedCharacterBody2D\n\n@onready var down: RayCast2D = $Down\nvar at := Vector2.ZERO" + TICKS
		+ "\tdown.target_position.x = 3.0\n\tdown.collision_mask = 2\n\tdown.force_raycast_update()\n\tif down.is_colliding():\n\t\tat = down.get_collision_point() + down.get_collision_normal() + down.target_position\n")
	var hero := _node(CharacterBody2D.new(), "Hero", s, [_shape2d("Shape", RectangleShape2D.new()), _flat_ray()])
	_case("a RayCast2D of a 2D game", _lower(_root([hero], true), [s]), ["Godot.RayCast { target = float2(0.0, 50.0), parent = body_0 }", "edited.target.x = 3.0;",
		"Godot.UpdateRay(world, physics, ", ", this, body);"])
	var looks := _script("extends SimulatedIdentity2D\n\nvar near := false" + TICKS + "\tnear = $Down.is_colliding()\n")
	_case("...and of one with no body in it yet", _lower(_root([_node(Node2D.new(), "Hero", looks, [RayCast2D.new(), _flat_ray()])], true), [looks]), ["Godot.RayCast { target = float2(0.0, 50.0) }"])
	var own := _script("extends SimulatedIdentity2D\n\nvar near := false" + TICKS + "\tnear = ((self as Node) as RayCast2D).is_colliding()\n")
	_case("...that its own script asks", _lower(_root([_node(_flat_ray(), "Down", own, [])], true), [own]), ["Godot.RayCast { target = float2(0.0, 50.0) }"])
	var turns := _script("extends SimulatedIdentity2D" + TICKS + "\trotation += 0.1   # (Down turns)\n")
	_case("...and one that no code asks is a node like any other", _lower(_root([_node(_flat_ray(), "Down", turns, [])], true), [turns]), ["mut Transform transform)", "GodotSource {"], [], ["Godot.RayCast"])
	# A 2D node or a RayCast2D that's only written about makes no 2D game of one that asks 3D rays
	var asks := _script("extends SimulatedComponent\n\n@export var eye: RayCast3D\nvar near := false" + TICKS + "\tnear = eye.is_colliding() or $\"../Eye\".is_colliding()   # RayCast2D\n")
	var gun := _node(Node3D.new(), "Gun", {}, [_ray("Eye"), _node(Node.new(), "Own", asks, [])])
	gun.get_node("Own").set("eye", gun.get_node("Eye"))
	_case("a RayCast3D beside a node of 2D", _lower(_root([gun, _node(Node2D.new(), "Score", turns, [])]), [asks, turns]), ["Godot.RayCast { target = float3(0.0, -1.0, 0.0)"], [], ["Box2D"])
	var says := _script("extends SimulatedIdentity2D\n\n@export var other: Node2D" + TICKS + "\tprint(\"RayCast2D\")\n\tother.global_position += Vector2.ONE\n")
	var by := _node(Node2D.new(), "By", says, [])
	var foe := _node(Node2D.new(), "Foe", turns, [])
	by.set("other", foe)
	_case("a text that names RayCast2D brings no physics", _lower(_root([by, foe], true), [says, turns]), ["Godot.SetPositionOf"], [], ["Box2D"])


func _flat_ray() -> RayCast2D:
	var ray := RayCast2D.new()
	ray.name = "Down"
	return ray
