class_name RigReach2D
extends SimulatedArea2D

# Test-only: an area under a character, which throws what comes into it (rig2d.tscn)


func _ready() -> void:
	Simulated.on(body_entered, _entered)


func _entered(body: Node2D) -> void:
	if body is RigPrize2D:
		(body as RigPrize2D).linear_velocity = Vector2(0, 300)
