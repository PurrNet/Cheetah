class_name Gate
extends SimulatedRigidBody3D
# A call that changes something, wherever it's written: it runs once, in GDScript's order

const GATE := preload("res://gate.tscn")

var age := 0
var shots := 0
var marks: Array[int] = [6, 5, 4]
var other: Gate
var made: Dictionary[int, int] = {1: 2}
var corners: PackedVector3Array
var turn: Quaternion
var text := ""


func bump(n: int) -> int:
	shots = shots * 10 + n
	return n


func pick(n: int) -> Gate:
	bump(n)
	return self


#@simulate
func make(_delta: float) -> void:
	var first := GATE.instantiate() as Gate
	first.age = shots
	add_child(first, bump(1) > 0)
	first.age += bump(2)
	var next := GATE.instantiate() as Gate
	add_sibling(next, bump(3) > 0)
	var last := GATE.instantiate() as Gate
	pick(5).add_child(last, bump(4) > 0)
	var one := GATE.instantiate() as Gate
	add_child(one, marks.any(func(x: int) -> bool: return bump(x) > 5))


#@simulate
func look(_delta: float) -> void:
	var space := get_world_3d().direct_space_state
	var query := PhysicsShapeQueryParameters3D.new()
	var ball := SphereShape3D.new()
	ball.radius = bump(1)
	query.shape = ball
	query.motion = Vector3.RIGHT * bump(2)
	var near := space.intersect_shape(query, bump(4))
	age = near.size()
	if age > 2:
		query.motion = Vector3.UP
	var above := space.intersect_shape(query)
	age += above.size()
	marks.append(1 if above.size() > 0 else 0)
	if above.is_empty() or age > max(shots, above.size()):
		age = 0


# The arguments are worked out before what they're given to, and a place after the value that goes in it
#@simulate
func turns(_delta: float) -> void:
	pick(1).bump(bump(2))
	marks[bump(3) % 3] = bump(4)
	pick(5).marks[bump(6) % 3] += bump(7)
	pick(8).marks.append(bump(9))
	bump(1) + bump(2)
	for i in range(bump(1), bump(20), bump(3)):
		age += i


# What comes to nothing in the match is done all the same
#@simulate
func unused(_delta: float) -> void:
	var seen: Dictionary[int, int] = {}
	age = seen.get(bump(1), bump(2))
	if other != null and other.bump(bump(3)) > 2 or bump(4) > 3 and bump(5) > 4:
		age = 0
	age = bump(6) if bump(7) > 6 else bump(8)


# Whose field it is may be one of two, the rest of a line is read as Godot reads it, and a branch's `when` is only asked
# where its value is
#@simulate
func either(_delta: float) -> void:
	(self if age > 1 else other).age = 4
	(self if age > 1 else other).age += bump(2)
	pick(1).marks[age % 3] = age
	marks = [age, bump(1)]
	var made := {"a": age, "b": bump(1) - marks.find(age, bump(2) % 2)}
	age = max(age * 2, {bump(1): bump(2)}.size()) + made.size()
	match age:
		1 when bump(1) in [bump(2), age]:
			age = 2
		2, 3 when age > 1 or marks.is_empty():
			age = 3
	match age:
		1 when turned() > 100:
			shots = 1
		_:
			shots = 2
		4 when bump(1) > 0:
			shots = 3


func turned() -> int:
	other = self if other != self else null
	age += 100
	return age


# Which node it is comes before the value that may put another there, but for one named alone, which Godot reads last
#@simulate
func whose(_delta: float) -> void:
	(self if age > 1 else other).age += turned()
	pick(1).other.age += turned()
	self.other.age = turned()
	other.age += turned()
	age = shots + marks.filter(func(x: int) -> bool: return bump(x) > 1).size()


# What a call is asked of comes after what it's given, and what is looked in after what is looked for
#@simulate
func after(_delta: float) -> void:
	age = int(Vector3(shots, 0, 0).dot(Vector3.UP * bump(1)))
	if bump(2) in [shots, age] or bump(3) in marks:
		age = 0


# An empty text is in none, and splits one into its letters
#@simulate
func texts(_delta: float) -> void:
	var said := str(age)
	if said in "123" or "2" in said or "123".contains(said):
		age = "123".find(said)
	for letter in "abc".split(said):
		age += letter.length()


# The array a path fills is found where it's written, and which way a node's front is, is what it's given
#@simulate
func ways(_delta: float) -> void:
	Navigation.find_path(Vector3.UP * bump(1), Vector3.UP * bump(2), pick(3).corners, bump(4))
	Navigation.find_path(Vector3.ZERO, Vector3.ONE, way(), 1)
	turn = Quaternion(Basis.looking_at(Vector3.UP * bump(1), Vector3.RIGHT * bump(2), bump(3) > 2))
	turn = Quaternion(Basis.looking_at(Vector3.FORWARD, Vector3.UP, true))


func way() -> Array[Vector3]:
	bump(5)
	return corners


# A line that leaves what Godot's method gives still does what it's given
#@simulate
func leaves(_delta: float) -> void:
	marks.has(bump(1))
	max(bump(2), 3)
	made.has(bump(3))
	Vector3(bump(4), 1, 2).normalized()
	pick(5).marks.has(6)
	marks.filter(func(x: int) -> bool: return bump(x) > 1)
	marks.size()
	randi()


# No text is taken for what the lowering marks a call by
#@simulate
func marked(_delta: float) -> void:
	text = "\uFDD0" + str(bump(1)) + "\uFDD1"


# A loop's end is worked out after its start, whose call may change what the end reads
#@simulate
func along(_delta: float) -> void:
	for i in range(bump(1) % 5, shots % 4 + 5):
		age += i
