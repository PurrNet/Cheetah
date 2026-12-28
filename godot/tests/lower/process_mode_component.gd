class_name Wick
extends SimulatedComponent

var on := false


func _ready() -> void:
	Simulated.on(Simulated.tick, _burn)


func _burn(_delta: float) -> void:
	process_mode = Node.PROCESS_MODE_DISABLED
	on = can_process()
