## The nodes of 2D scenarios. Lengths are pixels, and y goes down.
extends "res://harness/cases.gd"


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
func body(node: CollisionObject2D, name: String, shape: Shape2D, at: Vector2, turned := 0.0, under: Node = null) -> Node:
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
