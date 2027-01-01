## The nodes of 3D scenarios. Lengths are meters.
extends "res://harness/cases.gd"

## How far a clip of half a second goes in a tick, as those of animated.gd are
const LOOPS := {"within": 0.04}

## For what lands hard: the match's contacts are soft, and a ball that comes at 8 m/s is 9 cm in the floor for a tick or two
const SOFT := {"place": {"within": 0.12, "ticks": 2}}


func _root() -> Node:
	return Node3D.new()


func _unit() -> String:
	return "m"


# The match keeps a character up to 8 mm off what it touches and a body 5 mm in it, and Godot 1 mm: 3 cm is what nobody
# sees. A tick sooner or later is the two solvers' order of moving and touching
func _allowed() -> Dictionary:
	return {"place": {"within": 0.03, "ticks": 1}, "turn": {"within": 2.0, "ticks": 1}, "size": {"within": 0.001},
		"number": {"within": 0.05, "ticks": 1}, "flag": {"ticks": 2}, "count": {"ticks": 2}, "word": {"ticks": 1}}


## A body with one shape, `at` where its middle is, turned by `turned` degrees
func body(node: CollisionObject3D, name: String, shape: Shape3D, at: Vector3, turned := Vector3.ZERO, under: Node = null) -> CollisionObject3D:
	add(node, name, under)
	node.position = at
	node.rotation_degrees = turned
	hold(node, shape)
	return node


## One more shape of a body
func hold(on: CollisionObject3D, shape: Shape3D, at := Vector3.ZERO, turned := Vector3.ZERO) -> CollisionShape3D:
	var node := CollisionShape3D.new()
	add(node, "Shape%d" % on.get_child_count(), on)
	node.shape = shape
	node.position = at
	node.rotation_degrees = turned
	return node


func box(size: Vector3) -> BoxShape3D:
	var shape := BoxShape3D.new()
	shape.size = size
	return shape


func ball(radius: float) -> SphereShape3D:
	var shape := SphereShape3D.new()
	shape.radius = radius
	return shape


func capsule(radius: float, height: float) -> CapsuleShape3D:
	var shape := CapsuleShape3D.new()
	shape.radius = radius
	shape.height = height
	return shape


## A wide floor whose top is at `top`
func ground(top := 0.0) -> StaticBody3D:
	return body(StaticBody3D.new(), "Ground", box(Vector3(80, 1, 40)), Vector3(0, top - 0.5, 0))


## A long ramp that begins at `from` and goes up toward +x at `degrees`, its top through `from`
func ramp(from: Vector3, degrees: float, name := "Ramp", length := 60.0) -> StaticBody3D:
	var along := Vector3(cos(deg_to_rad(degrees)), sin(deg_to_rad(degrees)), 0)
	var out := Vector3(-along.y, along.x, 0)
	return body(StaticBody3D.new(), name, box(Vector3(length, 1, 20)), from + along * length * 0.5 - out * 0.5, Vector3(0, 0, degrees))


## A character as Godot's Basic Movement template has it (scripts/walker.gd), a capsule 1.8 m tall whose feet are at `feet`
func walker(feet: Vector3, values := {}, name := "Hero", file := "walker") -> CharacterBody3D:
	var hero := body(CharacterBody3D.new(), name, capsule(0.4, 1.8), feet + Vector3(0, 0.9, 0)) as CharacterBody3D
	return script(hero, file, values)


## A node with a rig of two bones, Root at its middle and Tip 1 m over it, that plays `clips` by `tree_root` and has
## the script `file`, `under` a node
func dancer(clips: Dictionary, tree_root: AnimationRootNode, file := "dancer", values := {}, settings := {}, under: Node = null) -> Node3D:
	var node := add(Node3D.new(), "Dancer", under) as Node3D
	var rig := add(Skeleton3D.new(), "Rig", node) as Skeleton3D
	for bone in ["Root", "Tip"]:
		rig.add_bone(bone)
	rig.set_bone_parent(1, 0)
	rig.set_bone_rest(1, Transform3D(Basis(), Vector3.UP))
	rig.reset_bone_poses()
	animate(node, clips, tree_root, settings)
	watch_bone(rig, "Root", "place")
	return script(node, file, values)


## The bone Tip's own values too
func watch_tip(what: String, dancer_ := "Dancer") -> void:
	watch_bone(root.get_node(dancer_ + "/Rig"), "Tip", what)


## A clip in which a bone goes along x from `from` to `to` over all of it. `tip`: the bone Tip, which keeps its height
func slide(length: float, loop: int, from: float, to: float, tip := false) -> Animation:
	return keyed(length, loop, {0.0: from, length: to}, tip)


## ...from key to key: { second: x }
func keyed(length: float, loop: int, keys: Dictionary, tip := false, interpolation := Animation.INTERPOLATION_LINEAR) -> Animation:
	var clip := Animation.new()
	clip.length = length
	clip.loop_mode = loop
	slide_too(clip, keys, tip, interpolation)
	return clip


func slide_too(clip: Animation, keys: Dictionary, tip := false, interpolation := Animation.INTERPOLATION_LINEAR) -> int:
	var track := clip.add_track(Animation.TYPE_POSITION_3D)
	clip.track_set_path(track, ^"Rig:Tip" if tip else ^"Rig:Root")
	clip.track_set_interpolation_type(track, interpolation)
	for at: float in keys:
		clip.position_track_insert_key(track, at, Vector3(keys[at], 1.0 if tip else 0.0, 0))
	return track


## ...and one that turns and grows the Tip, by [second, degrees about z, how large along y]
func turn_too(clip: Animation, keys: Array) -> void:
	var turning := clip.add_track(Animation.TYPE_ROTATION_3D)
	clip.track_set_path(turning, ^"Rig:Tip")
	var growing := clip.add_track(Animation.TYPE_SCALE_3D)
	clip.track_set_path(growing, ^"Rig:Tip")
	for key: Array in keys:
		clip.rotation_track_insert_key(turning, key[0], Quaternion(Vector3.BACK, deg_to_rad(key[1])))
		clip.scale_track_insert_key(growing, key[0], Vector3(1, key[2], 1))
