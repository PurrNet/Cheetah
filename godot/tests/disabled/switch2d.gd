class_name RigSwitch2D
extends SimulatedIdentity2D

# Test-only: sets the `process_mode` of the rig's other nodes (rig2d.tscn)

@export var above: RigCounter2D
@export var ball: RigidBody2D
@export var eye: RayCast2D   # Under `above`, looking at the ball on its panel
var ticks := 0
var eye_sees := false


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
	eye_sees = eye.is_colliding()
	if ticks == 30:
		above.process_mode = Node.PROCESS_MODE_DISABLED
		ball.process_mode = Node.PROCESS_MODE_DISABLED
	if ticks == 90:
		above.process_mode = Node.PROCESS_MODE_INHERIT
		ball.process_mode = Node.PROCESS_MODE_INHERIT
