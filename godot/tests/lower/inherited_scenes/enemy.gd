class_name Enemy
extends SimulatedIdentity

@export var health := 3


func _ready() -> void:
	Simulated.on(tick, _grow)


func _grow(_delta: float) -> void:
	health += strength()


func strength() -> int:
	return 1
