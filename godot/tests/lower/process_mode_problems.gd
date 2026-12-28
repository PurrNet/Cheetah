class_name Lamp
extends SimulatedIdentity

@export var other: Lamp
var on := false


func _ready() -> void:
	Simulated.on(tick, _burn)


func _burn(_delta: float) -> void:
	process_mode += 1
	other.process_mode = true
	other.process_mode = Node.PROCESS_MODE_WHEN_PAUSED
	on = other.can_process(1)
