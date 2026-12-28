class_name RigGrower
extends SimulatedIdentity

# Test-only: grows, a step under it with it, whose shape it makes taller (rig.tscn)

@export var step: CollisionShape3D
var ticks := 0


#@simulate
func _step(delta: float) -> void:
	ticks += 1
	if ticks == 30 and delta > 0.0:
		scale = Vector3(2, 2, 2)
	if ticks == 60:
		(step.shape as BoxShape3D).size.y = 2.0
