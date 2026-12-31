class_name Ty
extends SimulatedIdentity

# Types the match doesn't hold: what to use in place of each

var start := Transform3D.IDENTITY
var start2: Transform3D
var spin := Basis(Vector3.UP, 1.0)
var spin2 := Basis.from_euler(Vector3.ZERO)
var flat2 := Transform2D.IDENTITY
var door := NodePath("../Door")
var door2: NodePath
var coin := preload("res://coin.tscn")
var tune := preload("res://tune.ogg")
var plane := Plane(Vector3.UP, 0)
var many: Array[Transform3D] = []
var done: Callable
var other := foo()
var drops: Array[Dictionary] = []
var by_place: Dictionary[int, Array] = {}
var tag: StringName
var flags: Dictionary[StringName, bool] = {}


func foo() -> int:
	return 1


func moved(by: Transform3D) -> void:
	pass


#@simulate
func _step(_delta: float) -> void:
	var here := Transform3D.IDENTITY
	var turn: Basis
