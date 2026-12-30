class_name Bouncer
extends SimulatedCharacterBody3D

# A shot that goes off what it meets, by move_and_collide

@export var speed := Vector3.ZERO
var hits := 0


#@simulate
func _step(delta: float) -> void:
	var hit := move_and_collide(speed * delta)
	if hit:
		hits += 1
		speed = speed.bounce(hit.get_normal())
