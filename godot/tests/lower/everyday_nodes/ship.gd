class_name Ship
extends SimulatedIdentity
# A ship others ask: a property read, a default left out and an array filled from another node

var hp := 3
var afloat: bool:
	get:
		return hp > 0


func hit(by := 1, scale: float = 0.5) -> void:
	hp -= int(by * scale)


func report(into: Array[int], from := 2) -> void:
	into.append(hp + from)


static func worth(hp_left: int) -> int:
	return hp_left * 10
