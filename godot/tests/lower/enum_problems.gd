class_name Lattice
extends SimulatedIdentity

enum Reason { TAKEN, BLOCKED }

var last := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	last = check()
	refuse(Reason.TAKEN)


func check() -> int:
	return Reason.BLOCKED


func refuse(reason: int) -> void:
	last = reason
