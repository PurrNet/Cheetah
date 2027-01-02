class_name Waker
extends SimulatedIdentity2D

# Turns a body off at tick 20, and on again at 40

@export var body: RigidBody2D
var ticks := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 20:
		body.process_mode = Node.PROCESS_MODE_DISABLED
	elif ticks == 40:
		body.process_mode = Node.PROCESS_MODE_INHERIT
