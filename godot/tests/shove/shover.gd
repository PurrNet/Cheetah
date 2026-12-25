## A player: walks, dashes with Space, and shoves whoever it dashes into. Falling off costs half its coins.
class_name Shover
extends SimulatedRigidBody3D

@export var push := 40.0
@export var dash := 9.0
var coins := 0
var falls := 0
var ready_to_play := false
var dash_left := 0.0
var dash_wait := 0.0
var facing := Vector3.FORWARD
var spawn_point := Vector3.ZERO


func _ready() -> void:
	Simulated.on(tick, _control)
	Simulated.on(tick, _fall)
	Simulated.on(body_entered, _on_body_entered)
	Simulated.on(Simulated.player_left, _on_player_left)
	Simulated.command(get_ready).with_ownership()


func _control(delta: float) -> void:
	var input := Input.get_vector("move_left", "move_right", "move_up", "move_down")
	var way := Vector3(input.x, 0.0, input.y)
	if way != Vector3.ZERO:
		facing = way.normalized()
		apply_central_force(facing * push * mass)
	dash_left -= delta
	dash_wait -= delta
	if Input.is_action_just_pressed("dash") and dash_wait <= 0.0:
		apply_central_impulse(facing * dash * mass)
		dash_left = 0.3
		dash_wait = 1.0


func _fall(_delta: float) -> void:
	if position.y > -5.0:
		return
	coins /= 2
	falls += 1
	go_home()


func go_home() -> void:
	position = spawn_point
	linear_velocity = Vector3.ZERO
	dash_left = 0.0


func _on_body_entered(body: Node3D) -> void:
	if body is Shover and dash_left > 0.0:
		var other := body as Shover
		other.apply_central_impulse((other.position - position).normalized() * dash * other.mass)
		if other.coins > 0:
			other.coins -= 1
			coins += 1
		dash_left = 0.0


func get_ready() -> void:
	ready_to_play = true


func _on_player_left(player: int) -> void:
	if owner_id == player:
		queue_free()
