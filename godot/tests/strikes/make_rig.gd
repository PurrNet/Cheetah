## How striker.tscn, rig.tscn and those of 2D were made: a striker whose animations turn its fist's shape and its zone on, move and
## size the shape, and set fields of its own, of its Mood (a component of it) and of its Arm. One in the scene by itself, one
## whose tree is Deterministic, one that has a RESET too, and a maker that makes two. Run again in a project with the addon and
## this folder at res://tests/strikes, and commit what it writes:
##   godot --headless --path <project> --script res://tests/strikes/make_rig.gd
## (without the unique_id that a newer Godot gives each node)
extends SceneTree

const HERE := "res://tests/strikes/"
const STEPS := Animation.UPDATE_DISCRETE

var flat := false


func _initialize() -> void:
	for is_flat in [false, true]:
		flat = is_flat
		var end := "2d" if flat else ""
		var striker := PackedScene.new()
		striker.pack(_striker())
		ResourceSaver.save(striker, HERE + "striker%s.tscn" % end)
		striker = load(HERE + "striker%s.tscn" % end)
		var root: Node = Node2D.new() if flat else Node3D.new()
		root.name = "Rig"
		for name: String in ["Plain", "Forced", "Rested"]:
			var one := striker.instantiate(PackedScene.GEN_EDIT_STATE_INSTANCE)
			one.name = name
			one.position = _place(0, 20 * root.get_child_count())
			root.add_child(one)
			one.owner = root
			root.set_editable_instance(one, true)
			if name != "Plain":
				one.get_node("AnimationTree").deterministic = true
			if name == "Rested":
				var library := one.get_node("AnimationPlayer").get_animation_library("").duplicate() as AnimationLibrary
				library.add_animation("RESET", _animation(1.0, [["Fist/Shape:disabled", {0.0: true}, STEPS], [".:power", {0.0: 7.0}], ["Mood:anger", {0.0: 2}, STEPS]]))
				one.get_node("AnimationPlayer").remove_animation_library("")
				one.get_node("AnimationPlayer").add_animation_library("", library)
		var maker := _add(Node2D.new() if flat else Node3D.new(), "Maker", root, "maker")
		maker.set("striker", striker)
		var scene := PackedScene.new()
		scene.pack(root)
		ResourceSaver.save(scene, HERE + "rig%s.tscn" % end)
		root.free()
	quit(0)


func _place(x: float, y: float) -> Variant:
	return Vector2(x, y) * 50.0 if flat else Vector3(x, y, 0)


func _add(node: Node, called: String, under: Node, file := "") -> Node:
	node.name = called
	if file != "":
		node.set_script(load(HERE + file + ("2d.gd" if flat else ".gd")))
	under.add_child(node)
	node.owner = under if under.owner == null else under.owner
	return node


func _ball(under: Node, called: String, at: Variant) -> void:
	var ball := _add(StaticBody2D.new() if flat else StaticBody3D.new(), called, under)
	ball.position = at
	var shape := _add(CollisionShape2D.new() if flat else CollisionShape3D.new(), "Shape", ball)
	shape.shape = CircleShape2D.new() if flat else SphereShape3D.new()


func _animation(length: float, tracks: Array) -> Animation:
	var made := Animation.new()
	made.length = length
	made.loop_mode = Animation.LOOP_LINEAR
	for of: Array in tracks:
		var track := made.add_track(Animation.TYPE_VALUE)
		made.track_set_path(track, NodePath(of[0]))
		made.value_track_set_update_mode(track, of[2] if of.size() > 2 else Animation.UPDATE_CONTINUOUS)
		for at: float in of[1]:
			made.track_insert_key(track, at, of[1][at])
	return made


func _striker() -> Node:
	var striker: Node = Node2D.new() if flat else Node3D.new()
	striker.name = "Striker"
	striker.set_script(load(HERE + ("striker2d.gd" if flat else "striker.gd")))
	var player := _add(AnimationPlayer.new(), "AnimationPlayer", striker) as AnimationPlayer
	var tree := _add(AnimationTree.new(), "AnimationTree", striker) as AnimationTree
	_add(PurrAnimator.new(), "PurrAnimator", striker)
	var fist := _add(AnimatableBody2D.new() if flat else AnimatableBody3D.new(), "Fist", striker)
	fist.position = _place(2, 0)
	fist.sync_to_physics = false
	var shape := _add(CollisionShape2D.new() if flat else CollisionShape3D.new(), "Shape", fist)
	shape.shape = RectangleShape2D.new() if flat else BoxShape3D.new()
	shape.shape.resource_local_to_scene = true
	shape.shape.size = _place(1, 1) if flat else Vector3.ONE
	var zone := _add(Area2D.new() if flat else Area3D.new(), "Zone", striker, "zone")
	zone.position = _place(6, 0)
	var box := _add(CollisionShape2D.new() if flat else CollisionShape3D.new(), "Shape", zone)
	box.shape = RectangleShape2D.new() if flat else BoxShape3D.new()
	_add(Node.new(), "Mood", striker, "mood")
	_add(Node2D.new() if flat else Node3D.new(), "Arm", striker, "arm")
	_ball(striker, "Stands", _place(6, 0))
	var size := func(x: float, y: float) -> Variant: return Vector2(x, y) * 50.0 if flat else Vector3(x, y, 1)
	var library := AnimationLibrary.new()
	library.add_animation("jab", _animation(0.97, [["Fist/Shape:disabled", {0.0: true, 0.243: false, 0.611: true}, STEPS], ["Fist/Shape:position", {0.0: _place(0, 0), 0.97: _place(0, 1)}],
		["Zone:monitoring", {0.0: true, 0.409: false, 0.707: true}, STEPS], [".:power", {0.0: 2.0, 0.97: 5.0}], [".:combo", {0.0: 1, 0.258: 4, 0.543: 2}, STEPS],
		[".:stance", {0.0: 0, 0.342: 2}, STEPS], ["Mood:anger", {0.0: 3, 0.443: 6}, STEPS], [".:aim:x", {0.0: 4.0, 0.97: 6.0}]]))
	library.add_animation("guard", _animation(0.83, [["Fist/Shape:disabled", {0.0: false, 0.309: true, 0.709: false}, STEPS], ["Fist/Shape:shape:size", {0.0: size.call(1, 1), 0.83: size.call(1, 3)}],
		[".:combo", {0.0: 7, 0.442: 9}, STEPS], [".:blocking", {0.0: false, 0.174: true, 0.626: false}, STEPS], [".:tint", {0.0: Color(0, 0, 0), 0.83: Color(1, 0.8, 0.5)}],
		[".:spot", {0.0: Vector2(1, 2), 0.83: Vector2(5, 6)}], ["Arm:reach", {0.0: 1.0, 0.83: 2.5}]]))
	player.add_animation_library("", library)
	var machine := AnimationNodeStateMachine.new()
	for called: String in ["jab", "guard"]:
		var plays := AnimationNodeAnimation.new()
		plays.animation = called
		machine.add_node(called, plays)
	var starts := AnimationNodeStateMachineTransition.new()
	starts.advance_mode = AnimationNodeStateMachineTransition.ADVANCE_MODE_AUTO
	machine.add_transition("Start", "jab", starts)
	tree.tree_root = machine
	tree.anim_player = NodePath("../AnimationPlayer")
	tree.active = false
	tree.deterministic = false
	return striker
