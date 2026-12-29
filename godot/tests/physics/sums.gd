class_name Sums
extends SimulatedIdentity

# Test-only: GDScript's own math, worked out in the match's first tick. play_physics.gd has Godot work out the same
# method's on a node of its own, for the two to be compared

var done := false
var numbers: Array[float] = []
var flats: Array[Vector2] = []
var solids: Array[Vector3] = []
var answers: Array[bool] = []
var wholes: Array[int] = []


#@simulate
func _step(_delta: float) -> void:
	if not done:
		done = true
		work()


func work() -> void:
	for i in 13:
		var x := -3.0 + i * 0.5
		numbers.append(round(x))
		numbers.append(roundf(x * 1.1))
		wholes.append(roundi(x))
		numbers.append(wrapf(x, -1.0, 1.25))
		numbers.append(fmod(x, 0.7))
		numbers.append(fposmod(x, 0.7))
		numbers.append(fposmod(x, -0.7))
		numbers.append(snappedf(x, 0.4))
		numbers.append(snapped(x * 1.3, 0.25))
		numbers.append(pingpong(x, 1.2))
		numbers.append(angle_difference(x * 3.0, 1.0))
		numbers.append(lerp_angle(x * 2.0, 0.5, 0.3))
		numbers.append(rotate_toward(x, 2.5, 0.4))
		numbers.append(rotate_toward(x, 2.5, -0.4))
		numbers.append(remap(x, -3.0, 3.0, 10.0, 20.0))
		numbers.append(inverse_lerp(-3.0, 5.0, x))
		numbers.append(move_toward(x, 1.0, 0.75))
		numbers.append(acos(x))
		numbers.append(asin(x))
		numbers.append(acos(i))
		for curve: float in [2.4, 0.4, 0.0, -0.5, -3.0]:
			numbers.append(ease(x * 0.4, curve))
		numbers.append(cubic_interpolate(1.0, 4.0, x, 2.0, 0.3))
		numbers.append(bezier_interpolate(1.0, x, 5.0, 2.0, 0.6))
		answers.append(is_equal_approx(x, 0.500001))
		answers.append(is_zero_approx(x * 0.000001))
		wholes.append(wrapi(i, 2, 7))
		wholes.append(posmod(i - 6, 4))
		wholes.append(snappedi(x * 7.0, 5))
		var flat := Vector2(x, 1.5 - x * x)
		var other := Vector2(2.0, -1.0)
		flats.append(flat.direction_to(other))
		flats.append(flat.limit_length(1.5))
		flats.append(flat.limit_length())
		flats.append(flat.rotated(x))
		flats.append(flat.slide(other.normalized()))
		flats.append(flat.reflect(other.normalized()))
		flats.append(flat.bounce(other.normalized()))
		flats.append(flat.project(other))
		flats.append(flat.round())
		flats.append(flat.sign())
		flats.append(flat.orthogonal())
		flats.append(flat.snapped(Vector2(0.5, 0.3)))
		flats.append(flat.clamp(Vector2(-1, -1), Vector2(1, 0.5)))
		flats.append(flat.move_toward(other, 0.5))
		flats.append(flat.min(other) + flat.max(other) * 2.0)
		flats.append(Vector2.from_angle(x))
		flats.append(flat.slerp(other, 0.35))
		flats.append(flat.cubic_interpolate(other, Vector2(1, 1), Vector2(x, 2), 0.7))
		flats.append(flat.bezier_interpolate(Vector2(1, 1), Vector2(x, 2), other, 0.7))
		numbers.append(flat.angle())
		numbers.append(flat.angle_to(other))
		numbers.append(flat.angle_to_point(other))
		numbers.append(flat.cross(other))
		answers.append(flat.is_zero_approx())
		answers.append(flat.is_equal_approx(Vector2(-3.0, -7.5)))
		answers.append(flat.normalized().is_normalized())
		var solid := Vector3(x, 1.0 - x, 0.5 * x)
		var axis := Vector3(0.6, 0.0, 0.8)
		solids.append(solid.direction_to(axis))
		solids.append(solid.slerp(axis, 0.35))
		solids.append(solid.cubic_interpolate(axis, Vector3(1, 1, x), Vector3(x, 2, 0), 0.7))
		solids.append(solid.bezier_interpolate(Vector3(1, 1, x), Vector3(x, 2, 0), axis, 0.7))
		solids.append(solid.limit_length(1.5))
		solids.append(solid.rotated(axis, x))
		solids.append(solid.slide(axis))
		solids.append(solid.reflect(axis))
		solids.append(solid.bounce(axis))
		solids.append(solid.project(Vector3(1, 2, 3)))
		solids.append(solid.round())
		solids.append(solid.sign())
		solids.append(solid.snapped(Vector3(0.5, 0.3, 0.1)))
		solids.append(solid.snappedf(0.4))
		solids.append(solid.clampf(-0.5, 0.75))
		solids.append(solid.maxf(0.2))
		solids.append(solid.minf(0.2))
		solids.append(solid.inverse() if absf(x) > 0.1 and absf(x - 1.0) > 0.1 else Vector3.ZERO)
		numbers.append(solid.angle_to(axis))
		numbers.append(solid.signed_angle_to(axis, Vector3.UP))
		answers.append(solid.is_zero_approx())
		answers.append(solid.is_equal_approx(Vector3(-3.0, 4.0, -1.5)))
		answers.append(axis.is_normalized())
	solids.append(Vector3.ZERO.direction_to(Vector3.ZERO))
	solids.append(Vector3.ZERO.slerp(Vector3.UP, 0.5))
	solids.append(Vector3.LEFT.slerp(Vector3.RIGHT * 3.0, 0.25))   # opposite: no way around
	flats.append(Vector2.ZERO.slerp(Vector2.UP, 0.5))
	solids.append(Vector3.ZERO.limit_length(2.0))
	flats.append(Vector2.ZERO.normalized())
