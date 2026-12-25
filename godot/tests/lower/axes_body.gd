class_name Walker
extends SimulatedCharacterBody3D

# Godot's own template for a CharacterBody3D turns its input by `transform.basis`

const SPEED := 5.0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(delta: float) -> void:
	if not is_on_floor():
		velocity.y -= 9.8 * delta
	var input_dir := Input.get_vector("ui_left", "ui_right", "ui_up", "ui_down")
	var direction := (transform.basis * Vector3(input_dir.x, 0, input_dir.y)).normalized()
	if direction:
		velocity.x = direction.x * SPEED
		velocity.z = direction.z * SPEED
	else:
		velocity.x = move_toward(velocity.x, 0, SPEED)
		velocity.z = move_toward(velocity.z, 0, SPEED)
	if Input.is_action_just_pressed("ui_accept"):
		velocity += -global_transform.basis.z
	move_and_slide()
