class_name Player
extends SimulatedIdentity

var x := 0.0


func _ready() -> void:
	Simulated.on(tick, _move)
	Simulated.on(spawned, _arm).before(Wolf)


func _move(delta: float) -> void:
	x += delta


func _arm() -> void:
	x = 1.0
