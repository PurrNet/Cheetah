class_name Lift
extends SimulatedIdentity

# Another node's place, set: one axis of it, whole, and one axis of a vector it keeps

var other: Lift
var aim := Vector3.ZERO


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(delta: float) -> void:
	other.position.y = 1.0
	other.global_position.x += aim.x * delta
	other.position = aim
	other.aim.z -= 2.0
	for l: Lift in Simulated.find_all(Lift):
		l.position.z *= 0.5
