class_name Surveyor
extends SimulatedIdentity

# GDScript's own math, what Purr has under another rule or not at all (purr_lower_math.gd). godot/tests/physics/sums.gd
# holds what each gives to Godot's

const TURN := 0.25

var aim := 0.0
var flat := Vector2(1, 2)
var solid := Vector3(1, 2, 3)
var steps := 3
var near := false


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(delta: float) -> void:
	aim = lerp_angle(aim, PI, TURN) + round(aim) + wrapf(aim, -PI, PI)
	aim = rotate_toward(aim, 1.0, delta) + fposmod(aim, 2.0) + snapped(aim, 0.5)
	steps = hash(flat) % 6 + hash(solid) + hash(Vector3i(steps, 2, 3)) + hash(steps) + hash(aim) + hash(near)
	steps = wrapi(steps + 1, 0, 8) + roundi(aim) + posmod(-steps, 5) + round(steps) + snapped(steps, 4)
	near = is_equal_approx(aim, 1.0) or is_zero_approx(flat.x - 1.0)
	flat = (flat + Vector2.ONE).direction_to(flat * 2.0).rotated(aim).limit_length()
	flat += Vector2.from_angle(flat.angle_to_point(Vector2.ZERO)) * flat.cross(Vector2(1, 0))
	solid = solid.direction_to(Vector3.ZERO).rotated(Vector3.UP, aim).slide(Vector3.UP).limit_length(2.0)
	solid = solid.round() + solid.snapped(Vector3.ONE) + solid.clampf(0.0, 1.0)
	aim = solid.signed_angle_to(Vector3.RIGHT, Vector3.UP) + solid.angle_to(Vector3.UP)
