class_name RigReach
extends SimulatedArea3D

# Test-only: an area under a character, which throws what comes into it (rig.tscn)


func _ready() -> void:
	Simulated.on(body_entered, _entered)


func _entered(body: Node3D) -> void:
	if body is RigPrize:
		(body as RigPrize).linear_velocity = Vector3(0, 3, 0)
