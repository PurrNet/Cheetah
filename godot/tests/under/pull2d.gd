class_name RigPull2D
extends SimulatedIdentity2D

# Test-only: moves and turns another node on the plain one that is under (rig2d.tscn), and says where that is there

@export var ball: RigBall2D
var ticks := 0
var at := Vector2.ZERO
var turn := 0.0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ball == null:
		return
	if ticks <= 20:
		ball.position += Vector2(0, 1.5)
	if ticks == 5:
		ball.rotation = 0.4
	at = ball.position
	turn = ball.rotation
