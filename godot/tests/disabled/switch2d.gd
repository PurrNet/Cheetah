class_name RigSwitch2D
extends SimulatedIdentity2D

# Test-only: sets the `process_mode` of the rig's other nodes (rig2d.tscn)

@export var above: RigCounter2D
@export var ball: RigidBody2D
@export var trap: RigTrap2D         # Saved with its Monitoring off
@export var eye: RayCast2D   # Under `above`, looking at the ball on its panel
var ticks := 0
var eye_sees := false
var trap_was := true   # Its `monitoring` as its scene has it, and once it's set
var trap_is := false


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 30:
		trap_was = trap.monitoring
		trap.monitoring = true
		trap_is = trap.monitoring
	if ticks == 60:
		trap.set_deferred("monitoring", false)
	if ticks == 70:
		trap.set_collision_mask_value(2, true)   # Which it's deaf to while its Monitoring is off
	if ticks == 90:
		trap.monitoring = not trap.monitoring
	eye_sees = eye.is_colliding()
	if ticks == 30:
		above.process_mode = Node.PROCESS_MODE_DISABLED
		ball.process_mode = Node.PROCESS_MODE_DISABLED
	if ticks == 90:
		above.process_mode = Node.PROCESS_MODE_INHERIT
		ball.process_mode = Node.PROCESS_MODE_INHERIT
