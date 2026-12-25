class_name Keeper
extends SimulatedIdentity

var hp := 3
var history: Array[int] = []


func hurt() -> void:
	hp -= 1


func lose() -> int:
	hp -= 1
	return hp


func shout() -> void:
	print(hp)


func worth() -> int:
	return hp


func _mend() -> void:
	hp += 1
