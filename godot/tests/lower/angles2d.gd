class_name Hand2D
extends SimulatedIdentity2D

# A Node2D's own angle, of one that isn't a body

var seen := 0.0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(delta: float) -> void:
	rotation = 1.5
	rotation += delta
	rotation_degrees -= 10.0
	global_rotation = seen
	seen = rotation + self.rotation_degrees + global_rotation
