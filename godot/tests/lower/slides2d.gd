class_name Slides2D
extends SimulatedCharacterBody2D

# What a CharacterBody2D's moves met: move_and_collide's alone, so nothing is kept of move_and_slide's

var hits := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(delta: float) -> void:
	var hit := move_and_collide(velocity * delta)
	if hit == null:
		return
	hits += 1
	velocity = velocity.bounce(hit.get_normal())
	if hit.get_angle() < 0.5:
		move_and_collide(hit.get_remainder())
