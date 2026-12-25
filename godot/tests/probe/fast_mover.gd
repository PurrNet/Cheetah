class_name FastMover
extends Mover

# Test-only: Mover's _tick through `super`, then as much again, so it slides twice as fast as a Mover.

var steps := 0


func _step(delta: float, steer: Steer) -> void:
	super(delta, steer)
	position.x += delta
	steps += 1
