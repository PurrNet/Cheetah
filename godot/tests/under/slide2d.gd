class_name RigSlide2D
extends SimulatedIdentity2D

# Test-only: moves, turns and scales itself on the plain node it's under (rig2d.tscn), and says where it is there

var ticks := 0
var at := Vector2.ZERO
var turn := 0.0
var size := Vector2.ZERO
var way := Vector2.ZERO


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks <= 20:
		position += Vector2(1, 0.5)
	if ticks == 5:
		rotation = 0.4
	if ticks == 8:
		scale = Vector2(1, 2)
	if ticks == 10:
		rotation += 0.3
	at = position
	turn = rotation
	size = scale
	way = position.rotated(rotation)
