class_name Archer
extends SimulatedRigidBody2D

# Historical 2D collider queries: opting this body into rewind history, rewinding to the owning player's view time,
# checking availability, and casting rays and shapes against the rewound 2D space state.

var hit_y := 0.0
var seen: Node2D
var near := 0
var drop := 0.0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	rewind = true
	var space := Simulated.rewind_2d()
	if not space:
		return
	var shot := space.intersect_ray(PhysicsRayQueryParameters2D.create(position, position + Vector2.RIGHT * 200.0))
	if shot:
		hit_y = shot.position.y
		seen = shot.collider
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
