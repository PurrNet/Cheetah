class_name SlidesProblems
extends SimulatedCharacterBody3D

# What's refused of a character's collisions


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(delta: float) -> void:
	var hit := move_and_collide(velocity * delta, velocity.x > 0.0)
	var two := move_and_collide(Vector2.ZERO)
	var last := get_last_slide_collision()
	if last and last.get_collider_velocity().x > 0.0:
		velocity = last.get_normal(1.5)
	if get_slide_collision(0.5):
		velocity = Vector3.ZERO
	hit = move_and_collide(velocity * delta, false, 0.1, false, 2)
	hit = move_and_collide(velocity * delta, false, 0.001, false, 2.5)
	if test_move(Transform3D.IDENTITY, velocity) or test_move(velocity):
		velocity = Vector3.ZERO
