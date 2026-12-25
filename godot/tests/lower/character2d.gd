class_name Runner
extends SimulatedCharacterBody2D

# A CharacterBody2D's simulated code, as Godot's platformer template writes it: gravity while it's in the air, a jump
# from the floor, a run, move_and_slide(); and what its last move met

const SPEED = 300.0
const JUMP_VELOCITY = -400.0

var gravity := 980.0
var jumps := 0
var walled := false
var slope := 0.0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(delta: float) -> void:
	if not is_on_floor():
		velocity.y += gravity * delta
	if Input.is_action_just_pressed("ui_accept") and is_on_floor():
		velocity.y = JUMP_VELOCITY
		jumps += 1
	var direction := Input.get_axis("ui_left", "ui_right")
	if direction != 0.0:
		velocity.x = direction * SPEED
	else:
		velocity.x = 0.0
	var hit := move_and_slide()
	walled = hit and is_on_wall_only()
	if is_on_floor():
		slope = get_floor_normal().x + get_platform_velocity().x
	if is_on_ceiling():
		velocity.y = 0.0
	if get_wall_normal().x > 0.5 and position.x < 0.0:
		position.x = 0.0
