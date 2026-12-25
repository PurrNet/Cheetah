class_name Rocket
extends SimulatedRigidBody2D

# A RigidBody2D's simulated code: its place, turn and speeds, Godot's forces and impulses, body_entered and
# body_exited, a layer set from code, and Godot's 2D rays and shape queries

var thrust := 400.0
var ground := 0.0
var seen: Node2D
var touching := 0
var near := 0
var drop := 0.0


func _ready() -> void:
	Simulated.on(tick, _step)
	Simulated.on(body_entered, _entered)
	Simulated.on(body_exited, _exited)


func _step(delta: float) -> void:
	if position.y > 500.0:
		apply_central_impulse(Vector2.UP * thrust * delta)
	apply_impulse(Vector2(10.0, 0.0), Vector2(0.0, -8.0))
	apply_central_force(Vector2(0.0, -thrust))
	apply_force(Vector2(5.0, 0.0), Vector2(0.0, 4.0))
	apply_torque_impulse(2.0)
	apply_torque(-1.0)
	if linear_velocity.length() > 900.0:
		linear_velocity = linear_velocity.normalized() * 900.0
	angular_velocity *= 0.5
	rotation += 0.01
	global_position.x = clampf(global_position.x, 0.0, 1000.0)
	if touching > 3:
		set_collision_mask_value(2, false)
	var space := get_world_2d().direct_space_state
	var down := space.intersect_ray(PhysicsRayQueryParameters2D.create(position, position + Vector2.DOWN * 200.0, 0b101))
	if down:
		ground = down.position.y
		seen = down.collider
	var query := PhysicsRayQueryParameters2D.create(position, position + Vector2(64.0, 0.0))
	query.exclude = [self]
	query.collide_with_areas = true
	var ahead := space.intersect_ray(query)
	if ahead and ahead.normal.x < -0.5:
		seen = ahead["collider"]
	var ball := CircleShape2D.new()
	ball.radius = 48.0
	var around := PhysicsShapeQueryParameters2D.new()
	around.shape = ball
	around.transform = global_transform
	around.exclude = [self]
	var crowd := space.intersect_shape(around)
	for other in crowd:
		near += 1
	var fall := PhysicsShapeQueryParameters2D.new()
	fall.shape = RectangleShape2D.new()
	fall.transform = Transform2D(0.0, position)
	fall.motion = Vector2.DOWN * 100.0
	fall.exclude = [self]
	var moved := space.cast_motion(fall)
	drop = moved[0] * 100.0
	var pill := CapsuleShape2D.new()
	pill.height = 40.0
	var tall := PhysicsShapeQueryParameters2D.new()
	tall.shape = pill
	tall.transform = Transform2D(rotation, position)
	tall.collision_mask = 2
	var stack := space.intersect_shape(tall)
	if stack:
		near += 1


func _entered(_body: Node) -> void:
	touching += 1


func _exited(_body: Node) -> void:
	touching -= 1
