class_name RigPull
extends SimulatedIdentity

# Test-only: moves and turns another node on the plain one that is under (rig.tscn), and says where that is there

@export var ball: RigBall
var ticks := 0
var at := Vector3.ZERO
var turn := Vector3.ZERO


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ball == null:
		return
	if ticks <= 20:
		ball.position += Vector3(0, 0.1, 0.05)
	if ticks == 5:
		ball.rotation = Vector3(0.2, 0.4, 0)
	at = ball.position
	turn = ball.rotation
