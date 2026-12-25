extends SimulatedCharacterBody3D
var speed := 1.0
func _ready() -> void:
	Simulated.on(Simulated.tick, _run)
func _run() -> void:
	velocity = Vector3(speed, 0, 0)
