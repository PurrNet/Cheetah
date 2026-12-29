## The nodes of 3D scenarios. Lengths are meters.
extends "res://harness/cases.gd"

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
func body(node: CollisionObject3D, name: String, shape: Shape3D, at: Vector3, turned := Vector3.ZERO, under: Node = null) -> Node:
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
