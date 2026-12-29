class_name Blank
extends SimulatedIdentity

# A vector's, a color's or a rotation's name with nothing in its brackets is its zero, as in Godot

const START := Vector2()

@export var tint := Color()
var place := Vector3()
var turned := Quaternion()
var whole: Vector4 = Vector4()
var cell := Vector2i()
var block := Vector3i()


#@simulate
func _t(_delta: float) -> void:
	var motion := Vector2()
	motion.x += 1.0
	if place == Vector3():
		place = Vector3(motion.x, START.y, 0)
	tint = Color()
	turned = Quaternion()
	whole = Vector4()
	cell = Vector2i() if motion == Vector2() else Vector2i(1, 2)
	block = far(Vector3i())


func far(from: Vector3i) -> Vector3i:
	return from + Vector3i.ONE
