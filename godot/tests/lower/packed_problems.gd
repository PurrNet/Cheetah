class_name Names
extends SimulatedIdentity

# The Packed arrays the match has no list for, each with the Array to write

var names: PackedStringArray = []
var bytes := PackedByteArray()
@export var ids: PackedInt64Array
var sums: PackedFloat64Array
var planes: PackedVector4Array


#@simulate
func _t(_delta: float) -> void:
	var said := PackedStringArray()
	var kept: PackedStringArray = []
	names = PackedStringArray(["a"])


func far(of: PackedByteArray) -> void:
	pass
