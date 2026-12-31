class_name Wanderer
extends SimulatedIdentity2D

# A 2D node put, sized and turned by what a call gives: x and y are of the one answer, and the call runs once

var spots: Array[Vector2] = [Vector2(100, 1), Vector2(200, 2)]
var path: Array[Vector2] = [Vector2(8, 9)]
var calls := 0
var growth := 1.5


func next_spot() -> Vector2:
	calls += 1
	return Vector2(calls, -calls)


func grown() -> float:
	calls += 1
	return 1.5


#@simulate
func _step(_delta: float) -> void:
	position = spots.pick_random()
	global_position = next_spot()
	position += next_spot()
	if not path.is_empty():
		position = path.pop_front()
	scale = next_spot()
	scale *= grown()
	scale *= growth
	position = spots[0] + Vector2.ONE * growth
	look_at(next_spot())
	look_at(spots[0])
	global_translate(next_spot())
	global_translate(Vector2(3, 0))
