class_name Hero3D
extends SimulatedCharacterBody3D

var speed: float = 5.0
var jump_speed: float = 6.0
var jumped: int = 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(delta: float) -> void:
	var dir := Input.get_axis("ui_left", "ui_right")
	velocity.x = dir * speed
	if is_on_floor():
		if Input.is_action_just_pressed("ui_accept"):
			velocity.y = jump_speed
			jumped += 1
	else:
		velocity.y -= 9.8 * delta
	move_and_slide()
	if is_on_wall():
		var wn := get_wall_normal()
		if wn.x != 0.0 and get_platform_velocity().x == 0.0:
			velocity.x = 0.0
