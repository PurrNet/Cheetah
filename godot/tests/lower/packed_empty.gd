class_name Board
extends SimulatedIdentity

# A Packed array emptied and made by its name, as in Godot

var cells := PackedInt32Array()
var heats: PackedFloat32Array = PackedFloat32Array()
var path: PackedVector2Array = []
var spots := PackedVector3Array([Vector3.UP])
var tints: PackedColorArray


#@simulate
func _t(_delta: float) -> void:
	cells = PackedInt32Array()
	cells.append(3)
	heats = PackedFloat32Array()
	var made := PackedVector2Array()
	made.append(Vector2.ONE)
	path = made
	path.append_array(PackedVector2Array())
	spots = PackedVector3Array()
	tints = PackedColorArray()
	tints.append(Color.RED)
	cells = filled(PackedInt32Array(), 2)


func filled(from: PackedInt32Array, count: int) -> PackedInt32Array:
	var more: PackedInt32Array = from.duplicate()
	for i in count:
		more.append(i)
	return more if count > 0 else PackedInt32Array()
