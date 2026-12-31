class_name Shover
extends SimulatedIdentity2D

# Each tick sets or changes a place or a turn of its own, or of `friend`, in the next way of `ways`, by what a function gives
# that moves or turns the same node first

@export var ways: Array[int] = []
@export var by: Array[Vector2] = []
@export var friend: Shover
var ticks := 0
var own := Vector2.ZERO
var angle := 0.0
var its_own := Vector2.ZERO
var its_angle := 0.0


#@simulate
func _step(_delta: float) -> void:
	if ticks < ways.size():
		var v := by[ticks]
		match ways[ticks]:
			0: position.y = shoved(v).x
			1: position.x += shoved(v).y
			2: position = shoved(v)
			3: position += shoved(v)
			4: position = position + shoved(v)
			5: global_position.x = shoved(v).y
			6: global_position.y -= shoved(v).x
			7: global_position += shoved(v)
			8: translate(shoved(v))
			9: global_translate(shoved(v))
			10: rotation = turned(v).x
			11: rotation += turned(v).x
			12: rotation_degrees -= turned(v).y
			13: rotate(turned(v).x)
			14: friend.position.x = friend.shoved(v).y
			15: friend.position += friend.shoved(v)
			16: friend.global_position.y += friend.shoved(v).x
			17: friend.translate(friend.shoved(v))
			18: friend.rotation += friend.turned(v).x
			19: friend.rotate(friend.turned(v).x)
			20: position.y = shoved(v).x + position.x
		ticks += 1
	own = position
	angle = rotation
	if friend != null:
		its_own = friend.position
		its_angle = friend.rotation


func shoved(v: Vector2) -> Vector2:
	position += Vector2(3, 1)
	return v


func turned(v: Vector2) -> Vector2:
	rotation += 0.3
	return v
