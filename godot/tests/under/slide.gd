class_name RigSlide
extends SimulatedIdentity

# Test-only: moves, turns and scales itself on the plain node it's under (rig.tscn), and says where it is there

var ticks := 0
var at := Vector3.ZERO
var turn := Vector3.ZERO
var size := Vector3.ZERO
var way := Vector3.ZERO


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks <= 20:
		position += Vector3(0.1, 0, 0.05)
	if ticks == 5:
		rotation = Vector3(0.2, 0.4, 0)
	if ticks == 8:
		scale = Vector3(1, 2, 1)
	if ticks == 10:
		rotation += Vector3(0, 0.3, 0)
	at = position
	turn = rotation
	size = scale
	way = basis * Vector3.RIGHT
