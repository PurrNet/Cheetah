class_name RigShrinker2D
extends SimulatedAnimatableBody2D

# Test-only: a tilted plate that shrinks from under a ball, a pill that grows under another, and a hull that goes down (rig2d.tscn)

@onready var pill := $Pill.shape as CapsuleShape2D
@onready var hull: CollisionPolygon2D = $Hull
var ticks := 0


#@simulate
func _step(delta: float) -> void:
	ticks += 1
	if ticks == 60 and delta > 0.0:
		$Plate.shape.size.x = 20.0
		pill.height = 80.0
		hull.position.y += 50.0
