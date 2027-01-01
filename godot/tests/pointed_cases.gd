## Plain nodes that simulated fields are set to, as the build reads them of a scene and the lowering writes them: each is in
## the match for its place (PurrBuild._pointed_at), under what it's under there, and one the match can't place is said. The
## scenes are made and checked as shapes_cases.gd's are. A C# game's are read of the same scenes by the same walk
## (csharp_bake.gd). What they do when played is tests/pointed. Run by purr_godot_lower.
extends "res://tests/shapes_cases.gd"

const HOLDS := "extends SimulatedIdentity\n\n@export var spot: Node3D\nvar seen := Vector3.ZERO" + TICKS + "\tif spot != null:\n\t\tseen = spot.global_position\n"
const PUSHES := "extends SimulatedIdentity\n\n@export var spot: Node3D" + TICKS + "\tspot.position.y += 0.1\n"

var said := []   # what the walk of the last scene said


func _initialize() -> void:
	out = OS.get_cmdline_user_args()[0]
	DirAccess.make_dir_recursive_absolute(out)
	_plain()
	_markers()
	_lists()
	_local()
	_only_pointed()
	_under()
	_under_a_body()
	_under_scenery()
	_carries()
	_areas()
	_holders()
	_flat_ones()
	_made_scene()
	_no_place()
	_animated()
	_unplayed()
	_unplayed_settings()
	_unplayed_scripts()
	_top_level()
	_bones()
	_types()
	_asked_kind()
	print("%d of %d scenes of nodes that fields are set to as they should be" % [cases - failed, cases])
	quit(1 if failed > 0 else 0)


func _lower(root: Node, scripts: Array) -> PurrLower:
	var scene := []
	var build := PurrBuild.new()
	var simulated := {}
	for s in scripts:
		simulated[s.path] = "component" if s.text.contains("extends SimulatedComponent") else true
	build._walk(root, root, simulated, scene)
	var lower := PurrLower.new()
	lower.scene_reader = func(path: String) -> Dictionary: return build._scene_root(path, simulated)
	lower.lower(scripts, scene, {}, "Test")
	root.free()
	build._say_warnings(lower)
	said = build.diagnostics
	return lower


func _set_spot(root: Node, on: String, to: String, field := "spot") -> Node:
	root.get_node(on).set(field, root.get_node(to))
	return root


func _says(name: String, want: Array) -> void:
	cases += 1
	var all := said.map(func(d: Dictionary) -> String: return "%s %s" % [d.code, d.message])
	if all.size() == want.size() and want.all(func(w: String) -> bool: return all.any(func(a: String) -> bool: return w in a)):
		print("ok   %s" % name)
		return
	failed += 1
	printerr("FAIL %s: wanted %s, and got %s" % [name, want, all])


func _at(node: Node, x: float, y: float) -> Node:
	node.position = Vector3(x, y, 0) if node is Node3D else Vector2(x, y)
	return node


func _plain() -> void:
	var s := _script(HOLDS)
	_case("an empty node a field is set to is there, where the scene has it", _lower(_set_spot(_root([_node(Node3D.new(), "Gun", s, []),
		_at(_node(Node3D.new(), "Spot", {}, []), 1, 2)]), "Gun", "Spot"), [s]),
		["var node_1 = Spawn(Transform { localPosition = float3(1.0, 2.0, 0.0)", "spot = node_1"])
	_says("...and nothing is said of it", [])


func _markers() -> void:
	var s := _script(HOLDS.replace("spot: Node3D", "spot: Marker3D"))
	_case("a field may be a Marker3D", _lower(_set_spot(_root([_node(Node3D.new(), "Gun", s, [_at(_node(Marker3D.new(), "Spot", {}, []), 0, 1)])]),
		"Gun", "Gun/Spot"), [s]), ["localPosition = float3(0.0, 1.0, 0.0)", "node_1.SetParent(node_0); // where it is, under Gun", "spot = node_1"])


func _lists() -> void:
	var s := _script("extends SimulatedIdentity\n\n@export var spots: Array[Node3D]" + TICKS + "\tfor one in spots:\n\t\tif one != null:\n\t\t\tposition = one.position\n")
	var root := _root([_node(Node3D.new(), "Gun", s, []), _node(Marker3D.new(), "A", {}, []), _node(Marker3D.new(), "B", {}, [])])
	root.get_node("Gun").set("spots", [root.get_node("A"), null, root.get_node("B")] as Array[Node3D])
	_case("each of a list's, and its empty slot stays", _lower(root, [s]), ["spots = [node_1, default, node_2]"])


func _local() -> void:
	var s := _script("extends SimulatedIdentity\n\n@export var _spot: Node3D\n" + TICKS + "\tpass\n")
	_case("a field that starts with _ brings nothing in", _lower(_set_spot(_root([_node(Node3D.new(), "Gun", s, []),
		_node(Marker3D.new(), "Spot", {}, [])]), "Gun", "Spot", "_spot"), [s]), [], [], ["// Spot", "var node_0"])


func _only_pointed() -> void:
	var s := _script(HOLDS)
	_case("a plain node no field is set to stays out", _lower(_set_spot(_root([_node(Node3D.new(), "Gun", s, []), _node(Marker3D.new(), "Spot", {}, []),
		_node(Marker3D.new(), "Other", {}, [])]), "Gun", "Spot"), [s]), ["// Spot"], [], ["// Other"])


func _under() -> void:
	var s := _script(HOLDS)
	var push := _script(PUSHES)
	var hand := _script("extends SimulatedIdentity\n\nvar seen := 0" + TICKS + "\tseen += 1\n")
	var root := _root([_node(Node3D.new(), "Gun", s, []), _node(Node3D.new(), "Pusher", push, []),
		_node(Node3D.new(), "Rail", {}, [_node(Node3D.new(), "Between", {}, [_node(Marker3D.new(), "Spot", {}, []), _node(Node3D.new(), "Hand", hand, [])])])])
	_set_spot(root, "Gun", "Rail/Between/Spot")
	_case("a marker and a simulated node under a plain node code moves go with it", _lower(_set_spot(root, "Pusher", "Rail"), [s, push, hand]),
		[".SetParent(node_2); // where it is, under Rail", "node_4.SetParent(node_2); // where it is, under Rail"])


func _under_a_body() -> void:
	var s := _script(HOLDS)
	_case("a marker under a body with no script goes with it", _lower(_set_spot(_root([_node(Node3D.new(), "Gun", s, []),
		_node(RigidBody3D.new(), "Crate", {}, [_shape("Shape", BoxShape3D.new()), _node(Marker3D.new(), "Spot", {}, [])])]), "Gun", "Crate/Spot"), [s]),
		["// where it is, under Crate", "Godot_FollowBody"])


func _under_scenery() -> void:
	var s := _script(HOLDS)
	var ground := func() -> Node: return _node(StaticBody3D.new(), "Ground", {}, [_shape("Shape", BoxShape3D.new()), _node(Marker3D.new(), "Spot", {}, [])])
	_case("one under scenery is where it is in the world", _lower(_set_spot(_root([_node(Node3D.new(), "Gun", s, []), ground.call()]), "Gun", "Ground/Spot"), [s]),
		["// Ground/Spot", "GodotFixed { node = "], [], ["SetParent"])
	var both := _script(HOLDS.replace("var seen", "@export var ground: StaticBody3D\nvar seen"))
	var root := _set_spot(_root([_node(Node3D.new(), "Gun", both, []), ground.call()]), "Gun", "Ground/Spot")
	_case("...and so where a field is set to the scenery too, and no code moves it", _lower(_set_spot(root, "Gun", "Ground", "ground"), [both]),
		["// Ground/Spot", "GodotFixed { node = "], [], ["SetParent"])
	var moves := _script(both.text + "\tground.position.y += 0.1\n")
	root = _set_spot(_root([_node(Node3D.new(), "Gun", moves, []), ground.call()]), "Gun", "Ground/Spot")
	_case("...and goes with it where code does", _lower(_set_spot(root, "Gun", "Ground", "ground"), [moves]), ["// where it is, under Ground"], [], ["GodotFixed { node = "])


func _carries() -> void:
	var push := _script(PUSHES)
	_case("a wall under a plain node code moves goes with it", _lower(_set_spot(_root([_node(Node3D.new(), "Pusher", push, []),
		_node(Node3D.new(), "Rail", {}, [_node(StaticBody3D.new(), "Wall", {}, [_shape("Shape", BoxShape3D.new())])])]), "Pusher", "Rail"), [push]),
		["// it goes with Rail", "GodotCarried"])


func _areas() -> void:
	var s := _script("extends SimulatedIdentity\n\n@export var zone: Area3D\nvar seen := Vector3.ZERO" + TICKS + "\tseen = zone.global_position\n")
	_case("an area with no script is there, with its body", _lower(_set_spot(_root([_node(Node3D.new(), "Gate", s, []),
		_node(Area3D.new(), "Zone", {}, [_shape("Shape", BoxShape3D.new())])]), "Gate", "Zone", "zone"), [s]), ["// Zone", "sensor = true", "zone = "])


func _holders() -> void:
	var s := _script(HOLDS.replace("SimulatedIdentity", "SimulatedComponent"))
	var body := _script("extends SimulatedIdentity\n\nvar hp := 3" + TICKS + "\thp += 1\n")
	var root := _root([_node(Node3D.new(), "Gun", body, [_node(Node.new(), "Aim", s, []), _node(Marker3D.new(), "Spot", {}, [])])])
	_case("a SimulatedComponent's field too", _lower(_set_spot(root, "Gun/Aim", "Gun/Spot"), [body, s]), ["spot = node_1", "// where it is, under Gun"])


func _flat_ones() -> void:
	var s := _script("extends SimulatedIdentity2D\n\n@export var spot: Marker2D\n@export var other: Node2D" + TICKS + "\tposition = spot.global_position\n\tother.rotation += 0.1\n")
	var root := _root([_node(Node2D.new(), "Gun", s, [_at(_node(Marker2D.new(), "Spot", {}, []), 3, 4)]), _node(Sprite2D.new(), "Other", {}, [])], true)
	_set_spot(root, "Gun", "Gun/Spot")
	_case("...and in 2D", _lower(_set_spot(root, "Gun", "Other", "other"), [s]),
		["localPosition = float3(3.0, 4.0, 0.0)", "node_1.SetParent(node_0); // where it is, under Gun", "spot = node_1", "other = node_2"])


# A scene of its own, of a node and all under it
func _saved(made: Node) -> Resource:
	for under in made.find_children("*", "", true, false):
		under.owner = made
	var packed := PackedScene.new()
	packed.pack(made)
	var path := "res://tests/case_pointed%d.tscn" % cases
	ResourceSaver.save(packed, path)
	made.free()
	return load(path)


# A scene code makes: its nodes are put from its root
func _made_scene() -> void:
	var gun := _script("class_name CasePointedGun\n" + HOLDS)
	var made := _node(Node3D.new(), "CasePointedGun", gun, [_at(_node(Marker3D.new(), "Spot", {}, []), 0, 2)])
	made.set("spot", made.get_node("Spot"))
	var s := _script("extends SimulatedIdentity\n\n@export var gun: PackedScene\n")
	var maker := _node(Node3D.new(), "Maker", s, [])
	maker.set("gun", _saved(made))
	s.text += TICKS + "\tvar one := gun.instantiate() as CasePointedGun\n\tone.position = Vector3.UP\n\tget_parent().add_child(one)\n"
	_case("a marker in a scene code makes is under its root", _lower(_root([maker]), [gun, s]),
		["        entity part_0 // Spot\n        {\n            Transform { localPosition = float3(0.0, 2.0, 0.0)", "spot = part_0 };", "GodotLinks.Give0(value) at made;"])


func _no_place() -> void:
	var s := _script("extends SimulatedIdentity\n\n@export var thing: Node" + TICKS + "\tif thing != null:\n\t\tposition.y += 1.0\n")
	for node: Node in [Node.new(), Label.new()]:
		_case("a %s has no place to be in the match for" % node.get_class(), _lower(_set_spot(_root([_node(Node3D.new(), "Gun", s, []), _node(node, "Thing", {}, [])]),
			"Gun", "Thing", "thing"), [s]), [], ["PGD0106 `thing` of Gun is set to Thing, which has no place in the match. Use a Node3D or a Node2D"])


func _player(track: String, kind := Animation.TYPE_VALUE) -> AnimationPlayer:
	var animation := Animation.new()
	var t := animation.add_track(kind)
	animation.track_set_path(t, track)
	var library := AnimationLibrary.new()
	library.add_animation("sway", animation)
	var player := AnimationPlayer.new()
	player.name = "Player"
	player.add_animation_library("", library)
	return player


# What of a body Godot does and the match doesn't: said as a warning, once a node, in 3D and in 2D
func _unplayed() -> void:
	var tiles := TileMapLayer.new()
	tiles.tile_set = TileSet.new()
	tiles.tile_set.add_physics_layer()
	var atlas := TileSetAtlasSource.new()
	atlas.texture = PlaceholderTexture2D.new()
	atlas.texture.size = Vector2(16, 16)
	atlas.create_tile(Vector2i.ZERO)
	tiles.tile_set.add_source(atlas)
	var tile := atlas.get_tile_data(Vector2i.ZERO, 0)
	tile.add_collision_polygon(0)
	tile.set_collision_polygon_points(0, 0, [Vector2(-8, -8), Vector2(8, -8), Vector2(8, 8), Vector2(-8, 8)])
	tile.set_constant_angular_velocity(0, 1)
	tiles.set_cell(Vector2i.ZERO, 0, Vector2i.ZERO)
	_lower(_root([tiles]), [])
	_says("tiles with an Angular Velocity", ["PGD0092 Tiles of a TileSet have Angular Velocity set, which does nothing in the match. Set it back to 0.0."])
	for flat: bool in [false, true]:
		var d := "2D" if flat else "3D"
		var made := func(kind: String, name: String, set := {}, children := []) -> Node:
			var node: Node = ClassDB.instantiate(kind + d)
			for p: String in set:
				node.set(p, set[p])
			var shape: Node = ClassDB.instantiate("CollisionShape" + d)
			shape.set("shape", RectangleShape2D.new() if flat else BoxShape3D.new())
			return _node(node, name, {}, [shape] + children)
		var along: Variant = Vector2(100, 0) if flat else Vector3(1, 0, 0)
		var lower := _lower(_root([made.call("StaticBody", "Belt", {"constant_linear_velocity": along}), made.call("StaticBody", "Floor"),
			made.call("AnimatableBody", "Disc", {"constant_angular_velocity": 2.0 if flat else Vector3(0, 2, 0)})]), [])
		_says("%s: a body with a Constant Linear or Angular Velocity" % d, [])   # (each is written once more, for a match begun before it was there)
		var belts := Array(lower.text.split("\n")).filter(func(l: String) -> bool: return ".Belt" in l).map(func(l: String) -> String: return l.substr(l.find("Box%s.Belt" % d)).get_slice("}", 0))
		cases += 1
		var as_said := belts.slice(0, belts.size() / 2) == (["Box2D.Belt { velocity = float2(100.0, 0.0), spin = 0.0 ", "Box2D.Belt { velocity = float2(0.0, 0.0), spin = 2.0 "] if flat
			else ["Box3D.Belt { velocity = float3(1.0, 0.0, 0.0), spin = float3(0.0, 0.0, 0.0) ", "Box3D.Belt { velocity = float3(0.0, 0.0, 0.0), spin = float3(0.0, 2.0, 0.0) "])
		failed += int(not as_said)
		print("%s   %s: ...is a belt, and one without isn't%s" % ["ok" if as_said else "FAIL", d, "" if as_said else ": " + str(belts)])
		lower = _lower(_root([made.call("Area", "Moon", {"gravity_space_override": 3}), made.call("Area", "Mud", {"linear_damp_space_override": 1}),
			made.call("Area", "Door")]), [])
		_says("%s: an area's Space Override" % d, ["PGD0092 Moon has a Gravity or Damp Space Override, which the match doesn't apply", "PGD0092 Mud has "])
		lower = _lower(_root([made.call("CharacterBody", "Hero", {"platform_on_leave": 2, "floor_snap_length": 0.5}), made.call("CharacterBody", "Fast", {"floor_constant_speed": true}),
			made.call("CharacterBody", "Odd", {"floor_block_on_wall": false, "slide_on_ceiling": false, "wall_min_slide_angle": 1.0, "platform_floor_layers": 1, "platform_wall_layers": 1}),
			made.call("CharacterBody", "Ship", {"motion_mode": 1, "wall_min_slide_angle": 1.0, "slide_on_ceiling": false})]), [])
		_says("%s: a character's settings the match hasn't, and not those it has" % d, ["PGD0092 Fast's Constant Speed does nothing in the match.",
			"PGD0092 Odd's Block On Wall, Slide On Ceiling, Wall Min Slide Angle, Platform Floor Layers and Platform Wall Layers do nothing in the match."])
		_lower(_root([made.call("AnimatableBody", "Lift", {}, [made.call("AnimatableBody", "Rail")]), made.call("StaticBody", "Wall"), _player("Lift:position")]), [])
		_says("%s: a body an animation moves, once for what goes with it" % d, ["PGD0092 Lift is moved by the animations of Player, which the match doesn't play"])
		_lower(_root([made.call("AnimatableBody", "Lift"), made.call("RigidBody", "Ball"), _player("Lift:visible")]), [])
		_says("%s: ...and not one it only shows" % d, [])
		_lower(_root([_node(ClassDB.instantiate("Node" + d), "Arm", {}, [made.call("StaticBody", "Deck")]), _player("Arm:position")]), [])
		_says("%s: ...and one under a node it moves" % d, ["PGD0092 Arm/Deck is moved by the animations of Player with Arm, "])
	assert(said.is_empty() or said[0].severity == "warning")


func _unplayed_settings() -> void:
	var hero := func(name: String, set: Dictionary) -> Node:
		var node := _node(CharacterBody3D.new(), name, {}, [_shape("Shape", BoxShape3D.new())])
		for p: String in set:
			node.set(p, set[p])
		return node
	_lower(_root([hero.call("Hero", {"axis_lock_linear_z": true, "floor_block_on_wall": false}), hero.call("Turns", {"axis_lock_angular_y": true}),
		hero.call("Ship", {"motion_mode": CharacterBody3D.MOTION_MODE_FLOATING, "axis_lock_linear_x": true})]), [])
	_says("a character's Axis Lock, in Floating too", ["PGD0092 Hero's Axis Lock and Block On Wall do nothing in the match.",
		"PGD0092 Ship's Axis Lock does nothing in the match. Set it back to Godot's default, and change its velocity in its script instead. To keep it in line, set that axis of its velocity to 0 and of its position back to the line, each tick before move_and_slide()."])
	var body := func(node: Node, name: String) -> Node: return _node(node, name, {}, [_shape2d("Shape", CircleShape2D.new())])
	for flat: bool in [false, true]:   # (one that's frozen, nothing moves in either)
		var made := []
		for name: String in ["Moon", "Frozen", "Plain"]:
			var rigid := _node(RigidBody2D.new() if flat else RigidBody3D.new(), name, {}, [_shape2d("Shape", CircleShape2D.new()) if flat else _shape("Shape", BoxShape3D.new())])
			rigid.custom_integrator = name != "Plain"
			rigid.freeze = name == "Frozen"
			made.append(rigid)
		_lower(_root(made, flat), [])
		_says("a %s body's Custom Integrator" % ("2D" if flat else "3D"), ["PGD0092 Moon has Custom Integrator on, which does nothing in the match: gravity and damping move it all the same. Turn it off, and if its script does those, set its Gravity Scale to 0 and its Damp Modes to Replace."])
	# A mesh that's solid from behind too: once a scene, with how many there are
	var deck := func(name: String, both: bool) -> Node:
		var mesh := ConcavePolygonShape3D.new()
		mesh.set_faces(PackedVector3Array([Vector3(-1, 0, -1), Vector3(1, 0, -1), Vector3(1, 0, 1)]))
		mesh.backface_collision = both
		return _node(StaticBody3D.new(), name, {}, [_shape("Shape", mesh)])
	_lower(_root([deck.call("Floor", false), deck.call("Wall", true)]), [])
	_says("a mesh's Backface Collision", ["PGD0092 Wall/Shape has Backface Collision on, which does nothing in the match. Turn it off."])
	_lower(_root([deck.call("Wall", true), deck.call("Roof", true), deck.call("Floor", false), deck.call("Deck", true)]), [])
	_says("...of three", ["PGD0092 Wall/Shape and 2 more have Backface Collision on, which does nothing in the match. Turn it off."])
	var pin := func(name: String, softness: float) -> Node:
		var joint := PinJoint2D.new()
		joint.node_a = ^"../Hook"
		joint.node_b = ^"../Rope"
		joint.softness = softness
		return _node(joint, name, {}, [])
	_lower(_root([body.call(StaticBody2D.new(), "Hook"), body.call(RigidBody2D.new(), "Rope"), pin.call("Stiff", 0.0), pin.call("Soft", 16.0)], true), [])
	_says("a pin's Softness", ["PGD0092 Soft has Softness set, which does nothing in the match. Use a DampedSpringJoint2D for a soft one."])
	_lower(_root([_node(PurrRunner.new(), "Runner", {}, [])]), [])
	_says("a PurrRunner in a scene", ["PGD0092 Runner does nothing: the `Purr` autoload already runs the match. Delete the node from the scene."])


# A script that moves its node and isn't simulated: said where the match has the body, as it doesn't run the script
func _unplayed_scripts() -> void:
	for flat: bool in [false, true]:
		var d := "2D" if flat else "3D"
		var made := func(kind: String, name: String, code := "", children := []) -> Node:
			var shape: Array = [] if kind == "Node" else [_shape2d("Shape", RectangleShape2D.new()) if flat else _shape("Shape", BoxShape3D.new())]
			return _node(ClassDB.instantiate(kind + d), name, {} if code == "" else _script("extends %s\n\n%s\n" % [kind + d, code]), shape + children)
		var told := "PGD0092 Lift's script can't move it: the match has the body, and the script isn't simulated. "
		var tick := "func _physics_process(delta: float) -> void:\n\t"
		for one: Array in [["RigidBody", tick + "linear_velocity.x = delta"], ["RigidBody", tick + "if delta > 0.0: apply_central_impulse(Vector%s.ONE)" % d.left(1)],
				["RigidBody", "func _integrate_forces(state: PhysicsDirectBodyState%s) -> void:\n\tstate.linear_velocity *= 0.5" % d],
				["CharacterBody", tick + "var stopped := move_and_slide() and delta > 0.0"], ["AnimatableBody", tick + "self.position.y += delta"],
				["AnimatableBody", tick + "rotate%s(delta)" % ("" if flat else "_y")], ["AnimatableBody", tick + "if delta > 0.0: set_global_position(position)"],
				["AnimatableBody", "func _ready() -> void:\n\tcreate_tween().tween_property(self, \"position:y\", 2.0, 1.0)"]]:
			_lower(_root([made.call(one[0], "Lift", one[1])], flat), [])
			_says("%s: a script that moves its %s and isn't simulated: %s" % [d, one[0], one[1].get_slice("\t", 1)], [told + "Move it from the tick of a script that extends Simulated%s%s." % [one[0], d]])
		_lower(_root([made.call("StaticBody", "Lift", tick + "position.x += delta")], flat), [])
		_says("%s: ...and a StaticBody, which the match never moves" % d, [told + "Change the node to an AnimatableBody%s, and move it from the tick of a script that extends SimulatedAnimatableBody%s." % [d, d]])
		_lower(_root([made.call("RigidBody", "Lift", """var velocity := 0.0
var rotation_speed := 1.0
@export var target: Node%s

# position = target.position
func _process(delta: float) -> void:
	velocity = rotation_speed
	if position == target.position:
		target.position = position
		target.look_at(position)
	$Shape.position.x += delta
	print("here: position = ", {position = position}, {"rotation": rotation}, "
	rotation = 2")
""" % d)], flat), [])
		_says("%s: ...and not one that only reads where it is, and moves others" % d, [])
		_lower(_root([made.call("Node", "Arm", """class Shot:
	var rotation := 0.0
	func rotate(by: float) -> void:
		rotation = by
	func turn() -> void:
		rotate(1.0)

func _process(delta: float) -> void:
	var position := Vector%s.ZERO
	position.y = delta
	put(self, position)

func put(it: Node%s, global_position := Vector%s.ZERO) -> void:
	global_position.y += 1.0
	it.position = global_position
""" % [d.left(1), d, d.left(1)], [made.call("StaticBody", "Deck")])], flat), [])
		_says("%s: ...nor one that gives names of its node's to things of its own" % d, [])
		var base := _script("extends AnimatableBody%s\n\n%sposition.x += delta\n" % [d, tick])
		var lift: Node = made.call("AnimatableBody", "Lift")
		lift.set_script(load(_script("extends \"%s\"\n" % base.path).path))
		_lower(_root([lift], flat), [])
		_says("%s: ...and one whose base does" % d, [told + "Move it from the tick of a script that extends SimulatedAnimatableBody%s." % d])

		# What's under a node goes along with it, a rigid body and a character aside
		var arm := tick + "position.x += delta"
		_lower(_root([made.call("Node", "Arm", arm, [made.call("Node", "Hand", "", [made.call("StaticBody", "Deck")]), made.call("AnimatableBody", "Rail"), made.call("RigidBody", "Ball")])], flat), [])
		_says("%s: a script that moves what bodies are under, once" % d, ["PGD0092 Arm's script isn't simulated, so in the match the bodies under Arm don't go along with it. Move it from the tick of a script that extends SimulatedIdentity%s." % ("2D" if flat else "")])
		var frozen: Node = made.call("RigidBody", "Crate", "", [made.call("StaticBody", "Lid")])
		frozen.freeze = true
		_lower(_root([made.call("Node", "Arm", arm, [made.call("RigidBody", "Ball"), frozen, made.call("CharacterBody", "Rider", "", [made.call("Area", "Reach")]),
			_node(Node.new(), "Loose", {}, [made.call("StaticBody", "Deck")])])], flat), [])
		_says("%s: ...and not where none goes along" % d, [])

		# What's to be done is in the script, so it's said once for each
		var other := _script("extends AnimatableBody%s\n\n%srotation%s += delta\n" % [d, tick, "" if flat else ".y"])
		var many := [made.call("AnimatableBody", "Lift"), made.call("AnimatableBody", "Lift2"), made.call("AnimatableBody", "Fan"), made.call("AnimatableBody", "Fan2")]
		for i in 4:
			many[i].set_script(load((base if i < 2 else other).path))
		_lower(_root(many, flat), [])
		_says("%s: ...once of the nodes with the same script" % d, [told, told.replace("Lift", "Fan")])

	# A 3D node doesn't go along with a 2D one, nor the other way
	_lower(_root([_node(Node2D.new(), "Sign", _script("extends Node2D\n\nfunc _process(delta: float) -> void:\n\tposition.x += delta\n"), [
		_node(StaticBody3D.new(), "Deck", {}, [_shape("Shape", BoxShape3D.new())])])]), [])
	_says("...and not of a 3D body under a 2D node that moves", [])
	_lower(_root([_node(PathFollow3D.new(), "Cart", _script("extends PathFollow3D\n\nfunc _process(delta: float) -> void:\n\tprogress += delta\n"), [
		_node(AnimatableBody3D.new(), "Deck", {}, [_shape("Shape", BoxShape3D.new())])])]), [])
	_says("a script that follows a path with a body under it", ["PGD0092 Cart's script isn't simulated, so in the match the bodies under Cart don't go along with it. Move it from the tick of a script that extends SimulatedIdentity, by its position: the match has no path to follow."])
	for one: Array in [["VehicleBody3D", "VehicleBody3D", "func _process(delta: float) -> void:\n\tengine_force = 100.0"],
			["PhysicalBone2D", "RigidBody2D", "func _process(delta: float) -> void:\n\tapply_central_force(Vector2.UP)"]]:
		var of_2d: bool = one[0].ends_with("2D")
		_lower(_root([_node(ClassDB.instantiate(one[0]), "Lift", _script("extends %s\n\n%s\n" % [one[0], one[2]]),
			[_shape2d("Shape", RectangleShape2D.new()) if of_2d else _shape("Shape", BoxShape3D.new())])], of_2d), [])
		_says("a %s's script" % one[0], ["Lift's script can't move it: the match has the body, and the script isn't simulated. Move it from the tick of a script that extends Simulated%s." % one[1]])

	# C#'s, by the text alone, as nothing here runs it
	for one: Array in [["void Go() => LinearVelocity = new Vector3(3f, 0f, 0f);", true], ["void Go() { if (On) ApplyCentralForce(Up); }", true], ["void Go() { if (On) return; else this.GlobalPosition += Up; }", true],
			["public new void Go() { foreach (var a in new List<int>()) { base.ApplyCentralForce(Up); } }", true], ["void Go() => SetDeferred(\"position\", Up);", true],
			["void Go() { Rotate(2.0); Go(Up); } void Rotate(double by) { Other.Position = Up; }", false], ["struct Shot { public Vector3 Position; public Shot(Vector3 at) { Position = at; } }", false],
			["public override void _IntegrateForces(PhysicsDirectBodyState3D state) => state.LinearVelocity *= 0.5f;", true], ["void Go() => CreateTween().TweenProperty(this, \"position:y\", 2f, 1f);", true],
			["void Go() { AddChild(new Label3D { Text = \"Hi\", Position = Up, Mesh = new global::Godot.Mesh { Rotation = Up } }); }", false], ["Pool<Spot>.Entry spot = new Pool<Spot>.Entry { Position = Up };", false], ["void Go() { Other.Position = Position; /* Position = Up; */ }", false],
			["enum Part { Position = 1, Rotation }", false], ["string At = @$\"C:\\\"; bool Is() { return Name == \"at;\\nPosition = 2\"; }", false], ["void Go() { if (Position == Up) GD.Print($\"at; Position = {Position}\"); } // ; Position = Up", false], ["new Vector3 Rotation => Up;", false]]:
		var script := GDScript.new()
		script.source_code = "public partial class Enemy : RigidBody3D\n{\n    %s\n}\n" % one[0]
		script.take_over_path("res://tests/case_enemy.cs")
		cases += 1
		if PurrBuild._has_moves(script, "RigidBody3D") == one[1]:
			print("ok   C#: %s %s its node" % [one[0], "moves" if one[1] else "doesn't move"])
			continue
		failed += 1
		printerr("FAIL C#: %s should%s be said to move its node" % [one[0], "" if one[1] else "n't"])


# Top Level on a node that isn't a body: the match has it under the simulated node above it all the same, from where Godot has it start
func _top_level() -> void:
	for flat: bool in [false, true]:
		var d := "2D" if flat else "3D"
		var s := _script("extends SimulatedIdentity%s\n\n@export var spot: Node%s%s\tposition.x += 1.0\n" % ["2D" if flat else "", d, TICKS])
		var node := func(name: String, script: Dictionary, x: float, top: bool, children := []) -> Node:
			var made := _node(ClassDB.instantiate("Node" + d), name, script, children)
			made.position.x = x
			made.top_level = top
			return made
		var root := _root([node.call("Cart", s, 100.0, false, [node.call("Flag", s, 3.0, true), node.call("Seat", s, 4.0, false), node.call("Spot", {}, 5.0, true)]),
			node.call("Post", s, 6.0, true)], flat)
		_case("%s: Top Level starts a node where its own place says" % d, _lower(_set_spot(root, "Cart", "Cart/Spot"), [s]),
			["localPosition = float3(3.0, 0.0, 0.0)", "localPosition = float3(104.0, 0.0, 0.0)", "localPosition = float3(5.0, 0.0, 0.0)", "localPosition = float3(6.0, 0.0, 0.0)"])
		_says("%s: ...and is said of one that goes along with another all the same" % d, ["PGD0092 Cart/Flag has Top Level on, which the match does for bodies only: there it goes along with Cart. "])
		_lower(_root([node.call("Cart", s, 0.0, false, [node.call("Rack", {}, 10.0, true, [node.call("Flag", s, 3.0, false)])])], flat), [s])
		_says("%s: ...and of a plain node between the two" % d, ["PGD0092 Cart/Rack has Top Level on, which the match does for bodies only: there Cart/Rack/Flag, which is under it, goes along with Cart. Move Flag out from under Cart."])
		_lower(node.call("Main", s, 0.0, false, [node.call("Flag", s, 3.0, true)]), [s])
		_says("%s: ...and of one under a simulated root" % d, ["PGD0092 Flag has Top Level on, which the match does for bodies only: there it goes along with Main. Turn Top Level off, and give the scene a plain root, with both under that."])

		# In a scene that code makes: its root goes along with what that adds it to, and a body begins from the root
		var solid := func(kind: String, name: String) -> Node:
			var body := _node(ClassDB.instantiate(kind + d), name, {}, [_shape2d("Shape", RectangleShape2D.new()) if flat else _shape("Shape", BoxShape3D.new())])
			body.top_level = true
			return body
		var bullet := _script("class_name CasePointedBullet%s\n%s" % [d, s.text])
		var made := func(scene: Node, of := bullet) -> void:
			var cls := PurrSchema.class_of(scene.get_script())
			var makes := _script("extends SimulatedIdentity%s\n\n@export var scene: PackedScene\n" % ("2D" if flat else ""))
			var gun: Node = node.call("Gun", makes, 0.0, false)
			gun.set("scene", _saved(scene))
			makes.text += TICKS + "\tvar one := scene.instantiate() as %s\n\tadd_child(one)\n" % cls
			_lower(_root([gun], flat), [of, s, makes])
		made.call(node.call("Bullet", bullet, 7.0, true))
		_says("%s: ...and of a made scene's root" % d, ["PGD0092 Bullet has Top Level on, which the match does for bodies only: there it goes along with any simulated node that code adds it to. "])
		made.call(node.call("Bullet", bullet, 0.0, false, [node.call("Flag", s, 3.0, true), solid.call("StaticBody", "Wall"), solid.call("RigidBody", "Crate")]))
		_says("%s: ...and of what is under it, a body too" % d, [
			"PGD0092 Flag has Top Level on, which the match does for bodies only: there it goes along with Bullet. Turn Top Level off, and make it a scene of its own, which code adds beside Bullet.",
			"PGD0092 Wall has Top Level on, but in a scene that code makes, the match places it from where Bullet is put, and turned as Bullet is. Keep Top Level on, and set its `global_position` and `global_rotation` in code.",
			"PGD0092 Crate has Top Level on, but in a scene that code makes, the match places it from where Bullet is put, and turned as Bullet is. Keep Top Level on, and set its `global_position` and `global_rotation` in code."])
		made.call(_set_spot(node.call("Bullet", bullet, 0.0, false, [node.call("Spot", {}, 5.0, true)]), ".", "Spot"))
		_says("%s: ...and of a node with no script, which can't be a scene of its own" % d, [
			"PGD0092 Spot has Top Level on, which the match does for bodies only: there it goes along with Bullet. Turn Top Level off, and set its `global_position` and `global_rotation` each tick."])

		# What's under one is taken out from under it, as the bodies there need it on
		var wall: Node = solid.call("StaticBody", "Wall")
		wall.top_level = false
		made.call(_set_spot(node.call("Bullet", bullet, 0.0, false, [node.call("Rack", {}, 3.0, true, [node.call("Spot", {}, 5.0, false), node.call("Flag", s, 1.0, false), wall])]), ".", "Rack/Spot"))
		_says("%s: ...and of all that's under one node, with nothing that goes against the rest" % d, [
			"PGD0092 Rack has Top Level on, which the match does for bodies only: there Rack/Spot, which is under it, goes along with Bullet. Move Spot out from under Rack, and set its `global_position` and `global_rotation` each tick.",
			"PGD0092 Rack has Top Level on, which the match does for bodies only: there Rack/Flag, which is under it, goes along with Bullet. Make Flag a scene of its own, which code adds beside Bullet.",
			"PGD0092 Rack has Top Level on, but in a scene that code makes, the match places Rack/Wall, which is under it, from where Bullet is put, and turned as Bullet is. Turn on Wall's own Top Level, and set its `global_position` and `global_rotation` in code."])

		# A ray is in the match where code of the match asks it, and only then is it said of one
		for asks: bool in [true, false]:
			var looks := _script("class_name CasePointed%s%s\n%s\tvar near: bool = %s\n" % ["Looks" if asks else "Blind", d, s.text, "$Eye.is_colliding()" if asks else "false   # (Eye shows it)"])
			var eye := _node(ClassDB.instantiate("RayCast" + d), "Eye", {}, [])
			eye.top_level = true
			made.call(node.call("Bullet", looks, 0.0, false, [eye]), looks)
			_says("%s: ...and of a ray that code %s" % [d, "asks" if asks else "only names"], ["PGD0092 Eye has Top Level on, which the match does for bodies only: there it goes along with Bullet. "] if asks else [])

		# An obstacle in nobody's way isn't there, but what's under it is, and goes along all the same
		for under: String in ["Flag", "Rail", ""] if not flat else []:
			var fence := _node(NavigationObstacle3D.new(), "Fence", {}, [] if under == "" else [_node(NavigationObstacle3D.new(), "Rail", {}, []) if under == "Rail" else node.call("Flag", s, 1.0, false)])
			fence.top_level = true
			made.call(node.call("Bullet", bullet, 0.0, false, [fence]))
			_says("...and of an obstacle that isn't there, %s" % ("for what's under it" if under == "Flag" else "not with %s under it" % ("nothing" if under == "" else "only another like it")),
				["PGD0092 Fence has Top Level on, which the match does for bodies only: there it goes along with Bullet. "] if under == "Flag" else [])


func _animated() -> void:
	var s := _script(HOLDS)
	var scene := func(track: String, kind: int) -> Node: return _set_spot(_root([_node(Node3D.new(), "Gun", s, [
		_node(Node3D.new(), "Arm", {}, [_node(Marker3D.new(), "Spot", {}, [])])]), _player(track, kind)]), "Gun", "Gun/Arm/Spot")
	_lower(scene.call("Gun/Arm/Spot:position", Animation.TYPE_VALUE), [s])
	_says("one an animation moves is said", ["PGD0106 `spot` of Gun is set to Gun/Arm/Spot, which the animations of Player move. "])
	_lower(scene.call("Gun/Arm", Animation.TYPE_ROTATION_3D), [s])
	_says("...and one under what it moves", ["which the animations of Player move with Gun/Arm. "])
	_lower(scene.call("Gun/Arm/Spot:visible", Animation.TYPE_VALUE), [s])
	_says("...and not one it only shows", [])
	_lower(scene.call("Gun:position:y", Animation.TYPE_BEZIER), [s])
	_says("...nor one under a simulated node it moves, which the match has the place of", [])


func _bones() -> void:
	var s := _script(HOLDS)
	var skeleton := Skeleton3D.new()
	skeleton.add_bone("hand")
	var hand := BoneAttachment3D.new()
	_node(skeleton, "Skeleton", {}, [_node(hand, "Hand", {}, [_node(Marker3D.new(), "Spot", {}, [])])])
	hand.bone_name = "hand"
	_lower(_set_spot(_root([_node(Node3D.new(), "Gun", s, [skeleton])]), "Gun", "Gun/Skeleton/Hand/Spot"), [s])
	_says("one on a bone of a skeleton the match doesn't play is said, with what to give it", ["is on the bone \"hand\", and the match doesn't play that skeleton's animations. Give the simulated node over the skeleton a PurrAnimator"])

	# What's on a bone the match does play goes with it, whatever is between the two
	skeleton = Skeleton3D.new()
	skeleton.add_bone("hand")
	hand = BoneAttachment3D.new()
	_node(skeleton, "Skeleton", {}, [_node(hand, "Hand", {}, [_node(Marker3D.new(), "Spot", {}, []), _node(AnimatableBody3D.new(), "Fist", {}, [_shape("Shape", BoxShape3D.new())])])])
	hand.bone_name = "hand"
	skeleton.top_level = true
	_lower(_set_spot(_root([_node(Node3D.new(), "Hero", s, [PurrAnimator.new(), skeleton])]), "Hero", "Hero/Skeleton/Hand/Spot"), [s])
	_says("Top Level over a bone is said, once for all that's on it", ["PGD0092 Hero/Skeleton has Top Level on, which the match doesn't do for what's on a bone: that still goes along with Hero. Turn Top Level off."])

	# ...rays too, which have theirs said once it's known that code asks them
	var asks := _script("extends SimulatedIdentity\n\nvar met := false" + TICKS + "\tmet = $Skeleton/Hand/Eye.is_colliding() or $Skeleton/Hand/Ear.is_colliding()\n")
	skeleton = Skeleton3D.new()
	skeleton.add_bone("hand")
	hand = BoneAttachment3D.new()
	_node(skeleton, "Skeleton", {}, [_node(hand, "Hand", {}, [_node(RayCast3D.new(), "Eye", {}, []), _node(RayCast3D.new(), "Ear", {}, []),
		_node(AnimatableBody3D.new(), "Fist", {}, [_shape("Shape", BoxShape3D.new())])])])
	hand.bone_name = "hand"
	skeleton.top_level = true
	_lower(_root([_node(Node3D.new(), "Hero", asks, [PurrAnimator.new(), skeleton])]), [asks])
	_says("...once for two rays and a body", ["PGD0092 Hero/Skeleton has Top Level on, which the match doesn't do for what's on a bone: that still goes along with Hero. Turn Top Level off."])

	# ...and on the BoneAttachment3D itself, but not on one that Godot puts on its bone all the same
	for external: bool in [false, true]:
		skeleton = Skeleton3D.new()
		skeleton.add_bone("hand")
		hand = BoneAttachment3D.new()
		_node(skeleton, "Skeleton", {}, [_node(hand, "Hand", {}, [])])
		hand.bone_name = "hand"
		hand.top_level = true
		hand.set_use_external_skeleton(external)
		hand.set_external_skeleton(^"..")
		_lower(_set_spot(_root([_node(Node3D.new(), "Hero", s, [PurrAnimator.new(), skeleton])]), "Hero", "Hero/Skeleton/Hand"), [s])
		_says("...on the BoneAttachment3D%s" % (" with an external skeleton" if external else ""), [] if external else [
			"PGD0092 Hero/Skeleton/Hand has Top Level on, which the match doesn't do for what's on a bone: that still goes along with Hero. Turn Top Level off."])

	# ...over the bone, not over what's on it, where the BoneAttachment3D isn't under its skeleton
	for loose: String in ["Hand", "Gear", "Model"]:
		skeleton = Skeleton3D.new()
		skeleton.add_bone("hand")
		hand = BoneAttachment3D.new()
		_node(hand, "Hand", {}, [_node(Marker3D.new(), "Spot", {}, [])])
		hand.bone_name = "hand"
		var model := _node(Node3D.new(), "Model", {}, [_node(skeleton, "Skeleton", {}, [])])
		var hero := _node(Node3D.new(), "Hero", s, [PurrAnimator.new(), model, _node(Node3D.new(), "Gear", {}, [hand])])
		hand.set_use_external_skeleton(true)
		hand.set_external_skeleton(^"../../Model/Skeleton")
		(hero.find_child(loose, true, false) as Node3D).top_level = true
		_lower(_set_spot(_root([hero]), "Hero", "Hero/Gear/Hand/Spot"), [s])
		_says("...with Top Level on %s" % loose, ["PGD0092 Hero/Model has Top Level on, which the match doesn't do for what's on a bone: that still goes along with Hero. Turn Top Level off."] if loose == "Model" else [])


func _types() -> void:
	var s := _script("extends SimulatedIdentity\n\n@export var one: MeshInstance3D\n@export var many: Array[Sprite2D]\n@export var eye: Camera3D" + TICKS + "\tpass\n")
	_case("a field of what a node shows says how to have its place", _lower(_root([_node(Node3D.new(), "Gun", s, [])]), [s]), [], [
		"`one` can't have type `MeshInstance3D` in the match, which has a node's place and nothing else of it. Write `Node3D` for its place",
		"`many` can't have type `Array[Sprite2D]` in the match, which has a node's place and nothing else of it. Write `Array[Node2D]`", "`eye` needs a supported simulation type"])


func _asked_kind() -> void:
	var s := _script(HOLDS + "\tif spot is Marker3D:\n\t\tseen = Vector3.ZERO\n")
	_case("whether a node is a marker is nothing the match has", _lower(_root([_node(Node3D.new(), "Gun", s, [])]), [s]), [], ["PGD0067"])
