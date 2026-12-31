class_name Shelved
extends SimulatedIdentity

# Nodes under plain ones that are moved, turned or scaled in the scene, as the build finds them (plain_parents.plain): each
# place on what a node is under goes through PlainParents, and each in the world stays the Transform's

const SHELVED := preload("res://shelved.tscn")

@export var other: Shelved
@export var to: Shelved
var at := Vector3.ZERO
var turn := Vector3.ZERO
var size := Vector3.ZERO
var way := Vector3.ZERO
var held := Quaternion.IDENTITY
var asked := 0


func next() -> Vector3:
	asked += 1
	return Vector3(asked, 0, 0)


func which() -> Shelved:
	asked += 1
	return other


#@simulate
func _own(delta: float) -> void:
	position += next()
	position.y -= delta
	position = position.lerp(next(), 0.5)
	rotation = Vector3(0, 0.5, 0)
	rotation.y += delta
	quaternion = quaternion * Quaternion(Vector3.UP, 0.1)
	scale *= 1.5
	scale = next()
	rotate_y(delta)
	rotate_object_local(Vector3.UP, delta)
	translate(Vector3.UP * delta)
	translate_object_local(next())
	at = position
	turn = rotation
	size = scale
	held = quaternion
	way = basis * Vector3.FORWARD
	way = transform.origin


# Its place in the world is as it was
#@simulate
func _in_the_world(delta: float) -> void:
	global_position += Vector3.UP * delta
	at = global_position
	turn = global_rotation
	way = global_basis * Vector3.FORWARD


#@simulate
func _others(_delta: float) -> void:
	if other == null:
		return
	other.position += next()
	other.position = next()
	other.rotation = next()
	other.quaternion = quaternion
	other.scale = next()
	which().position = at
	which().position += next()
	at = other.position
	turn = other.rotation
	size = other.scale
	held = other.quaternion
	at = which().position
	at = other.global_position


#@simulate
func _goes(_delta: float) -> void:
	if to == null or other == null:
		return
	if asked == 100:
		reparent(to)
	if asked == 200:
		reparent(to, false)
	if asked == 300:
		which().reparent(to, next().x > 1.0)
	if asked == 350:
		reparent(which(), next().x > 1.0)
	if asked == 370:
		which().reparent(to)
	if asked == 380:
		which().reparent(which(), false)
	if asked == 400:
		other.reparent(null)
	if asked == 500:
		var near := SHELVED.instantiate() as Shelved
		near.position = at
		add_sibling(near)
		var far := SHELVED.instantiate() as Shelved
		add_sibling(far)
		far.global_position = at
	if asked == 600:
		var beside := SHELVED.instantiate() as Shelved
		which().add_sibling(beside)
		beside.global_position = at
