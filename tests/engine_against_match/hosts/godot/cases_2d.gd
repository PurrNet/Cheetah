## The nodes of 2D scenarios. Lengths are pixels, and y goes down.
extends "res://harness/cases.gd"

## How far a clip of half a second goes in a tick, as those of animated.gd are
const LOOPS := {"within": 4.0}

## For what lands hard: a ball that comes at 800 px/s is up to 13 px in the floor for a tick or two
const SOFT := {"place": {"within": 15.0, "ticks": 2}}


func _root() -> Node:
	return Node2D.new()


func _unit() -> String:
	return "px"


# The match keeps a body up to half a pixel in or off what it touches: 3 px is what nobody sees. A tick sooner or later is
# the two solvers' order of moving and touching
func _allowed() -> Dictionary:
	return {"place": {"within": 3.0, "ticks": 1}, "turn": {"within": 2.0, "ticks": 1}, "size": {"within": 0.001},
		"number": {"within": 5.0, "ticks": 1}, "flag": {"ticks": 2}, "count": {"ticks": 2}, "word": {"ticks": 1}}


## A body with one shape, `at` where its middle is, turned by `turned` degrees
func body(node: CollisionObject2D, name: String, shape: Shape2D, at: Vector2, turned := 0.0, under: Node = null) -> CollisionObject2D:
	add(node, name, under)
	node.position = at
	node.rotation_degrees = turned
	hold(node, shape)
	return node


## One more shape of a body
func hold(on: CollisionObject2D, shape: Shape2D, at := Vector2.ZERO, turned := 0.0) -> CollisionShape2D:
	var node := CollisionShape2D.new()
	add(node, "Shape%d" % on.get_child_count(), on)
	node.shape = shape
	node.position = at
	node.rotation_degrees = turned
	return node


func box(size: Vector2) -> RectangleShape2D:
	var shape := RectangleShape2D.new()
	shape.size = size
	return shape


func ball(radius: float) -> CircleShape2D:
	var shape := CircleShape2D.new()
	shape.radius = radius
	return shape


func capsule(radius: float, height: float) -> CapsuleShape2D:
	var shape := CapsuleShape2D.new()
	shape.radius = radius
	shape.height = height
	return shape


## A wide floor whose top is at `top`
func ground(top := 0.0) -> StaticBody2D:
	return body(StaticBody2D.new(), "Ground", box(Vector2(8000, 100)), Vector2(0, top + 50))


## A long ramp that begins at `from` and goes up toward +x at `degrees`, its top through `from`
func ramp(from: Vector2, degrees: float, name := "Ramp", length := 6000.0) -> StaticBody2D:
	var along := Vector2(cos(deg_to_rad(degrees)), -sin(deg_to_rad(degrees)))
	var out := Vector2(along.y, -along.x)
	return body(StaticBody2D.new(), name, box(Vector2(length, 100)), from + along * length * 0.5 - out * 50.0, -degrees)


## A character as Godot's Basic Movement template has it (scripts/walker.gd), a capsule 60 px tall whose feet are at `feet`
func walker(feet: Vector2, values := {}, name := "Hero", file := "walker") -> CharacterBody2D:
	var hero := body(CharacterBody2D.new(), name, capsule(14, 60), feet - Vector2(0, 30)) as CharacterBody2D
	return script(hero, file, values)


## A node with a cutout rig, Root at its middle and Tip 100 px over it, that plays `clips` by `tree_root` and has
## the script `file`, `under` a node
func dancer(clips: Dictionary, tree_root: AnimationRootNode, file := "dancer", values := {}, settings := {}, under: Node = null) -> Node2D:
	var node := add(Node2D.new(), "Dancer", under) as Node2D
	var bone := add(Node2D.new(), "Root", node) as Node2D
	var tip := add(Node2D.new(), "Tip", bone) as Node2D
	tip.position = Vector2(0, -100)
	animate(node, clips, tree_root, settings)
	watch(bone, "place")
	return script(node, file, values)


## The Tip's own values too
func watch_tip(what: String, dancer_ := "Dancer") -> void:
	watch(root.get_node(dancer_ + "/Root/Tip"), what)


## A clip in which a node goes along x from `from` to `to` over all of it, in hundreds of pixels. `tip`: the Tip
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
	var track := clip.add_track(Animation.TYPE_VALUE)
	clip.track_set_path(track, ^"Root/Tip:position" if tip else ^"Root:position")
	clip.track_set_interpolation_type(track, interpolation)
	for at: float in keys:
		clip.track_insert_key(track, at, Vector2(keys[at] * 100.0, -100.0 if tip else 0.0))
	return track


## ...and one that turns and grows the Tip, by [second, degrees, how large along y]
func turn_too(clip: Animation, keys: Array) -> void:
	var turning := clip.add_track(Animation.TYPE_VALUE)
	clip.track_set_path(turning, ^"Root/Tip:rotation")
	var growing := clip.add_track(Animation.TYPE_VALUE)
	clip.track_set_path(growing, ^"Root/Tip:scale")
	for key: Array in keys:
		clip.track_insert_key(turning, key[0], deg_to_rad(key[1]))
		clip.track_insert_key(growing, key[0], Vector2(1, key[2]))
